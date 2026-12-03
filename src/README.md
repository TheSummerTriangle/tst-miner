# Native code

`consensus/` implements the C++20 CPU verifier and byte/text codecs; `solver/`
contains the bounded CPU graph-search reference; `cli/` contains offline
`tst-verify` and synthetic-only `tst-solve`. Public APIs: `include/tst/`.
See [VERIFIER.md](../docs/VERIFIER.md) and [CPU-SOLVER.md](../docs/CPU-SOLVER.md).
The mainnet positive-fixture gate remains open. No live job source, scheduler or
GPU backend exists.
