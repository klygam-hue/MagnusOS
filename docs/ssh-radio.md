# SSH, Bluetooth LE and cellular modems

These features target the x86-64 BIOS build. COM1, COM2 and COM3 are separate
ports and use 115200 baud, 8N1. Use the electrical interface specified by
each device.

## SSH console

The gateway runs on a separate Windows or Linux host connected to the
MagnusOS COM1 serial console. Use the host's serial port name, such as
`COM5` or `/dev/ttyUSB0`. OpenSSH clients connect to the gateway. The
MagnusOS kernel exposes a serial console and has no TCP-based SSH listener.

1. Make a Python virtual environment and activate it. Run
   `python -m pip install -r scripts/requirements-ssh.txt`.
2. Keep the keys outside the source tree. On the host, create a persistent
   Ed25519 host key with `ssh-keygen -t ed25519 -f /path/to/host_key`.
   Use an empty passphrase for this service key and restrict access to
   its private file. Put the **public** Ed25519 client keys in a separate
   `authorized_keys` file, one per line.
3. Start the gateway. With the default listen address, only clients on
   the gateway host can connect. For another machine, specify the
   gateway's intended IP address with `--listen`.

   ```text
   python scripts/ssh_gateway.py --serial COM5 --host-key /path/to/host_key --authorized-keys /path/to/authorized_keys
   ```

4. Verify the advertised host-key fingerprint and connect.

   ```text
   ssh -t -p 2222 -i ~/.ssh/id_ed25519 magnus@127.0.0.1
   ```

The `magnus` SSH identity admits one interactive session at a time.
The operating system prompts for its own username and password. A fresh
SSH connection starts a fresh MagnusOS serial sign-in and preserves a
local keyboard session. Gateway logins require an authorized public key.
Exec requests, SFTP and forwarding are disabled. Use `logout` to sign
out of MagnusOS and `~.` at the start of a line to close OpenSSH.

## Bluetooth LE

Attach a controller with firmware already loaded and HCI H4 UART enabled
to legacy COM3 (`0x3e8`, IRQ4). RTS/CTS is used by default. Append
`no-flow` only if the controller is configured to run without RTS/CTS.

```text
bluetooth attach com3
bluetooth scan 5
bluetooth devices
bluetooth detach
```

Passive scans display the address, address type and signal strength of
up to 16 devices. The driver receives legacy BLE advertisements.
Pairing, Classic Bluetooth, USB dongles and Bluetooth audio are outside
the current driver scope.

## LTE and 5G

Connect a 3GPP AT-compatible modem to legacy COM2 (`0x2f8`, IRQ3).
Use `modem attach com2`, followed by `modem query sim`, `modem query lte`,
`modem query 5g` or `modem query operator`. Check the modem's supported AT
commands and consult `info modem` for APN and data-context operations.
`modem query ip` shows addresses assigned to the modem. For IP traffic
from MagnusOS, connect an external cellular router over supported Ethernet
and use `net up` and `net dhcp`.

[Bluetooth SIG HCI UART transport](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core-62/out/en/host-controller-interface/uart-transport-layer.html) ·
[ETSI TS 127 007 AT commands](https://www.etsi.org/deliver/etsi_TS/127000_127099/127007/18.08.00_60/ts_127007v180800p.pdf)
