# Native code

`consensus/` implements the C++20 CPU verifier and strict text codecs; `cli/`
contains the offline `tst-verify` executable. Public API: `include/tst/`.
See [VERIFIER.md](../docs/VERIFIER.md) for build, interface and the unresolved
positive-fixture acceptance gate. No engine scheduler or GPU backend exists.
