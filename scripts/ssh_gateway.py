"""Serve one interactive MagnusOS COM1 console over SSH."""

import argparse
import base64
import hmac
import ipaddress
import os
from pathlib import Path
import secrets
import socket
import sys
import threading
import time

import paramiko
import serial


OPEN_CONSOLE = b"\x1e"
CLOSE_CONSOLE = b"\x1f"
START_TIMEOUT = 10
IDLE_TIMEOUT = 600


def load_keys(path):
    keys = []
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        fields = line.split()
        if not fields or fields[0].startswith("#"):
            continue
        if len(fields) < 2 or fields[0] != "ssh-ed25519":
            raise ValueError("Expected OpenSSH Ed25519 public keys, one per line")
        key = paramiko.PKey.from_type_string(fields[0], base64.b64decode(fields[1], validate=True))
        keys.append(key.asbytes())
    if not keys:
        raise ValueError("The authorized keys file is empty")
    return keys


class ConsoleLogin(paramiko.ServerInterface):
    def __init__(self, keys):
        self.keys = keys
        self.channel_id = None
        self.has_pty = False
        self.ready = threading.Event()

    def get_allowed_auths(self, username):
        return "publickey"

    def check_auth_publickey(self, username, key):
        if username == "magnus" and key.get_name() == "ssh-ed25519":
            if any(hmac.compare_digest(key.asbytes(), known) for known in self.keys):
                return paramiko.AUTH_SUCCESSFUL
        return paramiko.AUTH_FAILED

    def check_channel_request(self, kind, chanid):
        if kind != "session" or self.channel_id is not None:
            return paramiko.OPEN_FAILED_ADMINISTRATIVELY_PROHIBITED
        self.channel_id = chanid
        return paramiko.OPEN_SUCCEEDED

    def check_channel_pty_request(self, channel, term, width, height, pixelwidth, pixelheight, modes):
        self.has_pty = True
        return True

    def check_channel_shell_request(self, channel):
        if not self.has_pty or self.ready.is_set():
            return False
        self.ready.set()
        return True


def paced_write(port, data):
    # COM1 is polled by the guest. Keep pastes within the receiving UART FIFO.
    for byte in data:
        if port.write(bytes((byte,))) != 1:
            raise OSError("Incomplete serial write")
        time.sleep(0.004)


def start_console(port):
    challenge = secrets.token_hex(16).encode("ascii")
    marker = b"MAGNUS-SSH/1 " + challenge + b"\r\n"
    port.reset_input_buffer()
    # The first marker interrupts a foreground serial program, if there is one.
    paced_write(port, OPEN_CONSOLE)
    time.sleep(0.1)
    paced_write(port, OPEN_CONSOLE + challenge)
    pending = b""
    deadline = time.monotonic() + START_TIMEOUT
    while time.monotonic() < deadline:
        pending += port.read(min(max(port.in_waiting, 1), 4096))
        marker_at = pending.find(marker)
        if marker_at >= 0:
            return pending[marker_at + len(marker):]
        pending = pending[-(len(marker) - 1):]
    raise TimeoutError("MagnusOS COM1 did not confirm a fresh sign-in session")


def stop_console(port):
    # The first marker can be consumed when it interrupts a foreground program.
    paced_write(port, CLOSE_CONSOLE)
    time.sleep(0.1)
    paced_write(port, CLOSE_CONSOLE)


def relay(channel, port):
    initial = start_console(port)
    try:
        if initial:
            channel.sendall(initial)
        last_input = time.monotonic()
        while channel.active and not channel.closed and not channel.eof_received:
            if time.monotonic() - last_input >= IDLE_TIMEOUT:
                return
            data = port.read(min(max(port.in_waiting, 1), 4096))
            if data:
                channel.sendall(data)
            if channel.recv_ready():
                data = channel.recv(32)
                if not data:
                    return
                paced_write(port, data.translate(None, b"\x1d\x1e\x1f"))
                last_input = time.monotonic()
    finally:
        try:
            stop_console(port)
        except OSError:
            print("Could not close the MagnusOS session over COM1", file=sys.stderr)


def serve_connection(connection, host_key, authorized, open_port):
    login = ConsoleLogin(authorized)
    with paramiko.Transport(connection, default_window_size=32768, strict_kex=True) as transport:
        security = transport.get_security_options()
        security.kex = ("curve25519-sha256@libssh.org",)
        security.key_types = ("ssh-ed25519",)
        security.ciphers = ("aes256-gcm@openssh.com", "aes128-gcm@openssh.com")
        security.digests = ("hmac-sha2-256-etm@openssh.com",)
        transport.add_server_key(host_key)
        transport.banner_timeout = transport.auth_timeout = START_TIMEOUT
        transport.start_server(event=threading.Event(), server=login)
        channel = transport.accept(START_TIMEOUT)
        if channel is None:
            return
        with channel:
            deadline = time.monotonic() + START_TIMEOUT
            while not login.ready.wait(0.1):
                if channel.closed or not transport.is_active() or time.monotonic() >= deadline:
                    return
            channel.settimeout(3)
            try:
                with open_port() as port:
                    relay(channel, port)
                channel.send_exit_status(0)
            except (OSError, EOFError) as error:
                if not channel.closed:
                    channel.send_stderr((f"MagnusOS console: {error}\r\n").encode())
                    channel.send_exit_status(1)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--serial", required=True, help="host port connected to guest COM1")
    parser.add_argument("--host-key", required=True, help="persistent OpenSSH Ed25519 private host key")
    parser.add_argument("--authorized-keys", required=True, help="file of allowed Ed25519 public keys")
    parser.add_argument("--listen", type=ipaddress.ip_address, default="127.0.0.1",
                        help="host IP address (default: 127.0.0.1)")
    parser.add_argument("--port", type=int, default=2222)
    options = parser.parse_args(argv)
    if not 1 <= options.port <= 65535:
        parser.error("--port must be 1..65535")
    try:
        host_key = paramiko.Ed25519Key.from_private_key_file(options.host_key)
        authorized = load_keys(options.authorized_keys)
        family = socket.AF_INET6 if options.listen.version == 6 else socket.AF_INET

        def open_port():
            exclusive = True if os.name == "posix" else None
            return serial.Serial(options.serial, 115200, timeout=0.05, write_timeout=1, exclusive=exclusive)

        with socket.create_server((str(options.listen), options.port), family=family, backlog=1) as listener:
            fingerprint = host_key.fingerprint
            print(f"MagnusOS SSH on [{options.listen}]:{options.port}, Ed25519 host key {fingerprint}",
                  flush=True)
            while True:
                connection, _ = listener.accept()
                with connection:
                    try:
                        serve_connection(connection, host_key, authorized, open_port)
                    except (OSError, EOFError, paramiko.SSHException) as error:
                        print(f"SSH connection ended: {error}", file=sys.stderr)
    except KeyboardInterrupt:
        return 0
    except (OSError, ValueError, paramiko.SSHException) as error:
        parser.exit(1, f"MagnusOS SSH: {error}\n")


if __name__ == "__main__":
    raise SystemExit(main())
