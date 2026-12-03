# Correctness fixtures and missing positive gate

**No authoritative full-size positive Cuckaroo29s proof is established yet.**
Do not substitute a Grin 42-edge proof, arbitrary 32-edge list, reduced graph or
synthetic endpoint cycle. Phase 1A acceptance is blocked on this input.

Current deterministic tests are in `tests/consensus_tests.cpp` and
`tests/check_cli.py`: BLAKE2b known values/Python hashlib, synthetic byte/header
boundaries, topology-only endpoint graphs, invalid 29-bit edge lists and exact
integer arithmetic cases. They are explicitly component tests, not valid PoW.
The full-size graph key/edge/invalid-proof and hashing-blob outputs are compared
against the admitted official Swap v3.4.1 code, with its original license notices.
Python's exact integer model checks the full 128-bit target formula and the
64-bit sentinel distinction independently of the C++ limb arithmetic.

A bounded source check found no complete 32-edge positive vector in the reviewed
Swap/reference-miner tests. The official portability testcase contains a Grin
42-edge vector, which is unsuitable. Public explorer requests failed (HTTP 502
or unavailable host); attempted official public RPC requests failed TLS hostname
verification or timed out. Verification was not weakened, no credentials were
used and no live miner/solver/node was launched. Do not repeat this search as an
automatic recovery action; obtain a known-good fixture or reachable public RPC.

## Required next fixture

Provide the exact hex `pre_pow` (node hashing blob, including nonce8 where
applicable), unsigned 32-bit search nonce, 32 sorted edge indices, and a known
positive difficulty. Record immutable upstream origin or historical block
height/hash, source URL, retrieval date, the raw public evidence needed to
reconstruct the hashing blob, and independent official verifier results. If the
root/count came from an external source, document how they were checked.

After provenance review, put these four lines in `swap-positive.txt`:

1. Hex `pre_pow` (without the 4-byte search nonce).
2. Decimal search nonce.
3. Exactly 32 comma-separated decimal edge indices.
4. Decimal positive difficulty.

This file does not exist yet. Its CTest gate deliberately fails rather than
marking the whole foundation qualified. The gate runs the official verifier,
compares the cycle hash, verifies the requested target and tests incorrect nonce,
edge mutation and insufficient difficulty. Add the provenance receipt alongside
it and exercise successful CLI verification before claiming acceptance. Existing
component tests do not cover the successful end-to-end proof path.

## Separate Phase 1B reduced fixture

`reduced-10-v1.txt` is an actually generated synthetic 10-bit, 32-edge cycle.
[Its provenance](reduced-10-v1.md) records the deterministic job and reduced-only
oracle checks. It is deliberately rejected by the untouched 29-bit verifier.
It does not replace the missing `swap-positive.txt` and cannot close that gate.
