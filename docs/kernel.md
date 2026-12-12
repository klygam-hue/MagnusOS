# Kernel administration

Run `kernel status` as an administrator to see the platform, memory, uptime, account and antivirus status. Use `info kernel`, `info proc` and `info av` for argument details.

| Command | Action |
| --- | --- |
| `kernel check` | Run kernel and antivirus self-tests. |
| `kernel devices` | Show available hardware information. |
| `kernel services` | Show component state and service availability. |
| `kernel info <service or PID>` | Inspect a component or task. |
| `kernel processes`, `kernel performance` | List processes or show resource usage. |
| `kernel start <service or path>` | Start a service or supported ELF program. |
| `kernel pause <PID>`, `kernel resume <PID>` | Pause or resume a task. |
| `kernel stop <service or PID>` | Stop a service or task. |
| `kernel kill all` | Request termination of the currently selected live tasks. |
| `kernel priority <PID> <1..4>` | Adjust the task's CPU slice. |
| `kernel limit <PID> <0..3600>` | Change the task's CPU time limit. Zero removes the limit. |
| `kernel log <PID>` | Read recent process output. |
| `kernel reboot`, `kernel shutdown` | Request a restart where supported or halt the system. |

Use the displayed `confirm <number>` within 30 seconds for an operation that requires confirmation. `cancel` and Ctrl+C clear the pending action. Locking or signing out also clears it. Core components such as the memory allocator and timer remain protected. Halting the kernel can leave the machine powered.

`kernel stop antivirus` requests that all automatic checks be disabled. `kernel start antivirus` restores them. See the [antivirus guide](antivirus.md) for per-module controls and their lifetime.
