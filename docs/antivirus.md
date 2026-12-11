# Built-in antivirus

MagnusOS checks RAMFS writes before changing a file. A rejected write leaves the previous contents intact. The kernel checks embedded initfs files at boot. Once a read-only initfs file has passed, opening it for reading can reuse that result. The cache uses one bit per file and eight bytes in total. Starting a program, inspecting an ELF and running a manual scan recompute SHA-256.

The scanner uses whole-file SHA-256 matches against the local `config/antivirus.json` catalog. It also recognizes the [standard uncompressed EICAR test sample](https://www.eicar.org/download-anti-malware-testfile/). File names do not affect the verdict. The scanner has no background process or heuristic rules. Unknown samples and archives fall outside its detection scope.

| Command | Action |
| --- | --- |
| `av status` | Shows signature matches, integrity errors, invalid inputs, hash workload and cache hits. |
| `av scan [file]` | Scans a selected file or all accessible RAMFS and initfs files. |
| `av log` | Shows the latest security events for the current session. |
| `av test` | Runs an in-memory self-test without writing a file or adding a log event. |
