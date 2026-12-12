# Built-in antivirus

With automatic checks enabled, MagnusOS checks RAMFS writes before changing a file. A rejected write leaves the previous contents intact. The kernel checks embedded initfs files at boot. Once a read-only initfs file has passed, opening it for reading can reuse that result. The cache uses one bit per file and eight bytes in total. ELF launches recompute SHA-256 while the execution check is enabled. ELF inspection and manual scans always recompute it.

The scanner uses whole-file SHA-256 matches against the local `config/antivirus.json` catalog. It also recognizes the [standard uncompressed EICAR test sample](https://www.eicar.org/download-anti-malware-testfile/). File names do not affect the verdict. The scanner has no background process or heuristic rules. Unknown samples and archives fall outside its detection scope.

| Command | Action |
| --- | --- |
| `av status` | Shows signature matches, integrity errors, invalid inputs, hash workload and cache hits. |
| `av scan [file]` | Scans a selected file or all accessible RAMFS and initfs files. |
| `av log` | Shows the latest security events for the current session. |
| `av test` | Runs an in-memory self-test without writing a file or adding a log event. |

## Automatic checks

| Command | Effect |
| --- | --- |
| `av off` | Request that all automatic checks be disabled. |
| `av off ramfs` | Skip automatic checks before writing to RAMFS. |
| `av off initfs` | Skip automatic checks when opening initfs files for reading. |
| `av off exec` | Skip the antivirus check at ELF launch. Format and memory checks still apply. |
| `av on` | Restore all automatic checks immediately. |
| `av on ramfs`, `av on initfs`, `av on exec` | Restore a single automatic check. |

These controls require administrator access. Enter the displayed `confirm <number>` within 30 seconds to disable checks. Use `cancel` or Ctrl+C to cancel. Locking, signing out or rebooting restores all checks. Changing the policy clears the initfs cache. The terminal shows an indicator while checks are disabled. Use `av scan` to inspect files saved while protection was off.
