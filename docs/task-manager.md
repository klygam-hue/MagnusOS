# Task Manager

Sign in as an administrator and run `taskmgr` in the MagnusOS terminal.

| At the `tasks>` prompt | Action |
| --- | --- |
| `1` | Opens the system and process overview. |
| `2` | Lists process IDs, states, CPU share and mapped memory. |
| `3` | Lists supported services and protected system components. |
| `4` | Shows CPU time used by user tasks, managed RAM and uptime. |
| `sort cpu`, `sort memory`, `sort pid` | Sorts the process view. |
| `r`, `watch` | Refreshes once or every second until the next keystroke. |
| `help`, `q` | Shows available commands or closes the manager. |

Use `start <ELF path> [arguments]` to start a supported program and
`info <PID>` to inspect it. `log` shows recent output, and `fg` brings a
ready process into the foreground. Other controls include `pause`,
`resume`, `priority`, `limit`, `restart`, `stop` and `kill`. The same
operations are available from the standard shell with the `proc` prefix.
`info taskmgr` lists the arguments for each operation.

Use `info <service>`, `start <service>` and `stop <service>` to inspect
and control supported services. Core components such as the kernel, memory
manager and timer are protected. Use `taskmgr reboot` where reset is available
or `taskmgr shutdown` to halt the kernel. See the [kernel administration guide](kernel.md).

Before a disruptive action, the manager displays its effect and a
confirmation number. Enter `confirm <number>` within 30 seconds or use
`cancel` or Ctrl+C. Locking or signing out clears the request.
`kill all` records the affected PIDs when it displays the warning.
Processes started afterward are excluded.

CPU share is estimated from the scheduler's time accounting between
samples. Memory figures cover RAM managed by MagnusOS. The ARM64 build
provides the manager interface and system inventory. Execution of
user ELF programs remains an x86-64 feature.
