# Native CUDA validation — 2026-12-03

Branch `phase2a/cuda-validation`, based on solver `9918275`.
**Partial qualification: native reduced correctness passes; sanitizer gate blocked.**
The authoritative positive mainnet fixture gate remains open. No 29-bit graph,
live mining, public pool connection or optimization benchmark was executed.

## Environment and installation

RTX 3080 12 GB, compute capability 8.6; Windows 11 Pro N 25H2 (build 26200),
existing NVIDIA driver 621.01. CUDA 13.5.37, Compute Sanitizer 2026.4.0.0,
Visual Studio 2026 Build Tools 18.12.1 (x64 MSVC toolset 14.52.37025),
Windows SDK 10.0.26100 and CMake 4.5.1. No IDE or driver update. Process-local
vcvars64/CUDA environment; independent project workspace. Installation requested
a reboot (3010); none performed. Compilation and execution worked without it.

The failed cached installer OPC was truncated (23,166,976 bytes). Fresh Microsoft
OPC: 68,642,905 bytes, SHA-256
`4b9c785857b036c66a1b808cc92d92b40ee1598c629516738b177e602aade311`,
matching the official download URL digest. ZIP integrity passed. Its signer
required the absent Microsoft Windows Code Signing PCA 2024; Windows reported
PartialChain. Root CA 2010/2011 were already trusted. Date was within validity
periods; a small clock offset was not an expiry cause and no clock change was made.

The intermediate came from the certificate URL linked by
[Microsoft's troubleshooting procedure](https://learn.microsoft.com/en-us/troubleshoot/developer/visualstudio/installation/install-failure-2017-later-versions).
SHA-256 fingerprint:
`fe229efc927f6d77b738896752a21803a59736baa17bf5be9a50c72e219cbcd2`.
Its signature verified against the official Root CA 2010, whose fingerprint matched
Atlas's existing trusted root. Imported with Microsoft's documented `certutil
-addstore CA` command into Local Machine Intermediate Certification Authorities;
no intermediate was promoted to a root. Fresh OPC package signature and the
bootstrapper's subsequent package verification both succeeded. No security checks
were disabled. See also [Microsoft's offline certificate instructions](https://learn.microsoft.com/en-us/visualstudio/install/install-certificates-for-visual-studio-offline).

A temporary account/loopback-port-restricted SSH proxy downloaded the minimal
C++/SDK layout. Telemetry/unrelated destinations stayed denied. Installation used
`--noweb`. Original SSH configuration was restored byte-for-byte, validated, and
fresh SSH connectivity checked; proxy settings/tunnel/listener removed, WinHTTP
and system proxy direct. The required intermediate remains installed. Driver,
clocks, power settings, routing, existing projects and suspended node preserved.

## Essential results

- Minimal SM 8.6 CUDA allocation/kernel/copy test: passed.
- Complete native Release build: passed. Fixed Windows min/max macro collision
  using NOMINMAX; supplied an MSVC-x64-only endian-constant shim for the unchanged
  official oracle's POSIX header dependency. No consensus algorithm changed.
- Seven focused CTest checks: passed (CPU solver/CLI, PTX embedding, CUDA host
  pipeline/resource interfaces/help, Stratum protocol). Full fixture-gated CTest
  was not represented as passed.
- Native 10-bit seed 0/nonce 18 and 12-bit seed 0/nonce 0 results match CPU reference;
  the positive 32-edge reduced proof passes the official modified reduced oracle.
  Eight native assertions include allocation-budget enforcement, resource cleanup
  and stale cancellation after an actual generation kernel. Cancelled work emits
  no candidates/completion.
- One 10-bit CLI graph: complete, one proof, 1,024 edges, 46 survivors, 16 trim
  passes. Solver elapsed **0.1438858 s**, **6.949956 reduced graphs/s**, including
  setup/teardown. Generation 0.0001027 s; trimming 0.0010545 s; recovery 0.00012 s.
  Device payload 25,604 bytes; combined payload high-water 30,152 bytes. These are
  tiny synthetic results, not mainnet throughput or total physical VRAM figures.
- Watchdog sampling during native validation observed peak **196 MiB** total GPU
  memory, baseline/after **0 MiB**, peak temperature 28.25°C. This is a sampled
  high-water observation, not an exact peak or a full-size memory requirement.

## Confirmed remaining blocker

Compute Sanitizer memcheck could not initialize its WDDM debugger interface:
exit 99 with eight initialization errors. Its leak summary is **not a successful
memory-safety result**. NVIDIA's supplied EnableDebuggerInterface.bat writes
`HKLM\SOFTWARE\NVIDIA Corporation\GPUDebugger\EnableInterface=1`. That driver-debug
configuration was not changed under the no-driver-changes constraint. No retry
without new authorization/evidence. Native tests passed, but Phase 2A-Test
acceptance remains open until instrumentation works and memcheck passes.
No further GPU jobs were run after this blocker. Full-size, Windows release,
performance/stability and authoritative mainnet consensus qualification remain open.
