# numkit/os

[![License: 0BSD](https://img.shields.io/badge/License-0BSD-blue.svg)](LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](https://en.wikipedia.org/wiki/C%2B%2B20)

Pure Layer 1 cross-platform operating system, virtual filesystem (VFS), process, hardware bus, and network diagnostics module for **[NumKit](https://github.com/numkit/numkit)**, backed by [`keel`](https://github.com/keelcpp/keel), [`keel::hwinfo`](https://github.com/keelcpp/hwinfo), [`keel::crypto`](https://github.com/keelcpp/crypto), and [`keel::regex`](https://github.com/keelcpp/regex) with zero STL and full sandbox isolation via `numkit::VirtualFS` and `numkit::sys::SystemProvider`.

---

## SAST Tools

[![PVS-Studio](https://img.shields.io/badge/PVS--Studio-SAST%20Verified-01a8e5?style=for-the-badge)](https://pvs-studio.com/pvs-studio/?utm_source=website&utm_medium=github&utm_campaign=open_source)

[PVS-Studio](https://pvs-studio.com/pvs-studio/?utm_source=website&utm_medium=github&utm_campaign=open_source) - static code analyzer for Enterprise (C, C++, C#, Go, and Java) and Web (JS and TS) development.

---

## Features

- **Unified Console & Functional Duals (`include/numkit/os.hpp`)**: Every inspection command prints an aligned human-readable console table when invoked interactively with `nargout == 0`, and returns typed `struct` / `Nx1 struct` / `cellstr` values when `nargout > 0`.
- **Paths & Temporary Locations**: `filesep`, `pathsep`, `fullfile` (with `char`, `string`, and `cell` array broadcasting), `fileparts`, `tempdir`, `tempname`, `genpath`.
- **VFS Navigation & Metadata**: `pwd`, `cd` (including `~` expansion), `ls` and `dir` (with `*` and `?` wildcard globbing), `stat`, `isfile`, `isfolder`.
- **Filesystem Mutations & Disk Capacity**: `mkdir` (`-p` and `mkdir(parent, child)`), `rmdir` (`'s'`), `copyfile` / `cp` (`-r`, `-f`, wildcard globs), `movefile` / `mv` (`-f`, wildcard globs), `rm` (`-r`, `-f`, `-rf`, wildcard globs), `touch`, `writefile`, `df` / `disks`, `du`.
- **Text Viewing, Regex Search & Streaming Digests**: `type`, `fhead`, `ftail`, `grep` (powered by `keel::regex`), `findfiles`, `sha256sum` (streaming `keel::crypto::Sha256`), `crc32sum`.
- **System, CPU, Memory, Power & Processes**: `uname` (`-a`, `-s`, `-r`, `-m`, `-n`, `-p`), `sysinfo`, `hostname`, `uptime`, `uptimems`, `cputemp`, `lscpu` (core topology, cache sizes, SIMD flags), `mem`, `powerinfo`, `env`, `ps`, `kill`.
- **Hardware Buses, Kernel & Network Diagnostics**: `lspci`, `lsusb`, `lsgpu`, `lsdrv`, `dmesg`, `ifconfig`, `netstat`, `nslookup`, `ping` (with per-packet `rttMs` vector).
- **Pluggable Sandbox Architecture**: Routes all file operations through `FsContext` / `VirtualFS` and all OS/hardware queries through `sys::SystemProvider` (defaulting to `defaultNativeSystemProvider()` on desktop OSes, or custom microkernel/WASM providers such as `cmdeck`).

---

## Building & Testing

CMake target: `numkit_os` (alias `numkit::os`), test binary: `numkit_os_test` (`tests/cpp_api_test.cpp`).

```bash
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

---

## License

This software is released under the **[BSD Zero Clause License (0BSD)](LICENSE)**.
