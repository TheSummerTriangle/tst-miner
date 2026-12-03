# Swap protocol client and offline lifecycle

Phase 1C implements native Swap pool framing/state handling, a loopback-only
socket runner and a bounded test mock. It builds on Phase 1B's solver interface.
**All executed jobs are explicitly reduced and synthetic.** No daemon is queried,
no public mining endpoint is contacted and no mainnet proof acceptance is claimed.
Phase 1A's authoritative historical fixture gate remains unchanged and open.

## Protocol contract and source evidence

Reuse the [Phase 0 findings](UPSTREAM.md#pool-protocol-and-job-contract), especially
the pinned [micropool](https://github.com/swap-dev/micropool-gui/blob/3988c3ed5fed52f3b07dbd3b5bdfc7f774bb5500/main.js),
[public pool](https://github.com/swap-dev/cryptonote-swap-pool/blob/4733293df81a76ed74c5f71a89346e5d5ca19ec8/lib/pool.js)
and [reference messages](https://github.com/swap-dev/SwapReferenceMiner/blob/bb215d694d45a4312e5420b2acae0c020429f8d7/src/SharedSerialization/Comm.cs).
These establish Swap's newline-delimited JSON-RPC dialect; it is not Bitcoin's
`mining.subscribe` protocol or generic Grin's 42-edge job format.

| Exchange | Implemented representation |
| --- | --- |
| Authentication | `login` with `login`, `pass`, `agent`; accept correlated `ok`/`OK`, or a correlated initial `getjobtemplate` result containing the job |
| Work request/update | `getjobtemplate` result or pushed `job` params; also accept pushed `getjobtemplate` results after authentication |
| Job | `pre_pow`, exact `height`, opaque numeric/string `job_id`, positive unsigned 128-bit `difficulty`; Swap defaults/validation for `algo=cuckaroo`, `edgebits=29`, `proofsize=32`, `noncebytes=4` |
| Submission | `submit` with original `height`/`job_id`, numeric uint32 `nonce`, sorted 32-integer `pow` array and `edge_bits`; correlate the request ID to its original local generation |
| Outcome | `ok`/`OK` accepted; literal `stale` classified separately; RPC errors rejected. Unknown response IDs cannot acknowledge an outstanding proof |
| Heartbeat | Bounded idle `keepalive` request and correlated `ok`/`OK` response |

Optional older job descriptors default to the reviewed Swap values. Unknown or
incompatible graph/proof/nonce parameters fail closed. `pre_pow` is decoded
exactly and retains its pool-supplied nonce8; the client does not replace it or
reinterpret it as a generic Grin header. The worker's uint32 nonce is preserved
on submission. Pools that reject nonce zero because of legacy truthiness bugs
will produce a rejection; the client does not silently change a proof's nonce.

Numbers are parsed as exact lexemes. Job IDs retain their original JSON number
or string type; opaque strings remain opaque, and heights retain uint64 precision.
Difficulty is checked with Phase 1A's decimal-to-128-bit parser. Fractional or
exponent numeric job/difficulty values are refused instead of rounded. Decimal
strings are accepted for numeric fields because historical JavaScript servers
sometimes stringify wide integers. There is no floating-point target handling.

For the synthetic mock only, `tst_synthetic: true`, `tst_seed`, `tst_nonce` and
reduced `edgebits` describe a deterministic development job. The pre_pow must
match the established synthetic domain/seed exactly. These fields are **test
extensions, not Swap mainnet protocol requirements**. A mainnet-looking job
cannot be relabeled as reduced work by changing its graph size alone.

## Interfaces and lifecycle

Public API: [`tst/stratum.hpp`](../include/tst/stratum.hpp), target `tst_stratum`.
`Protocol` is transport-independent: `connected`, `receive`, `tick`, `submit`,
`disconnected`, `outgoing` and `current` permit deterministic timestamped tests
without any socket. It stores only one active job, bounded pending requests and
bounded outgoing frames. `PoolJob` retains wire identity, height and difficulty,
while its `solver::Job` receives a monotonic local ID/generation.

Authentication precedes work. The reviewed public pool may push a login notice
with a miner-session ID before replying to the original login with a job; the
unmatched notice is ignored and the correlated initial job completes login.
Request IDs remain unique across reconnects. Jobs before authenticated/correlated
login, contradictory method/ID pairs, duplicate JSON keys and malformed result/
error bodies are rejected.

A byte-for-byte equivalent job update is a duplicate. Any changed job ID/type,
header bytes, height, difficulty, nonce or graph/provenance creates a new local
generation, even at the same height. The socket runner requests cancellation of
the previous solver worker before starting replacement work. Unsent old candidates
are discarded; candidates must retain their original job/generation/nonce.
Pending old submissions remain correlated: late replies are counted as late,
not assigned to a newer job. Disconnect invalidates work/authentication and marks
unanswered submissions lost. It never blindly resends a potentially accepted
proof after reconnect. A bounded session-level ledger also skips already submitted
nonces for identical pre_pow/graph parameters, preventing a lost acknowledgment
from triggering recomputation and duplicate submission after reauthentication.

`run_local` adds one event-loop thread and at most one cooperative solver worker.
For each job, it advances unique uint32 nonces from the supplied synthetic start,
with no wraparound, until replaced or a graph/submission limit is reached.
The existing `Solver`, `Job`, `Candidate` and `Limits` are used directly; no GPU
or GUI dependency crosses the boundary. Candidates are host-verified before
serialization. For real 29-bit protocol jobs, `Protocol::submit` also calls the
existing target verifier, but this path is not exercised by reduced simulation
and does not establish mainnet compatibility. The runner **refuses all mainnet
work** before invoking a solver, and only executes synthetic 6–12-bit graphs.
A future backend must honor the stop token promptly; cancellation joins that
worker rather than detaching abandoned mining work.

## Bounds and security

- TCP transport uses literal IPv4 `127.0.0.1`, never a hostname, DNS lookup,
  redirect, proxy or public address. Explicit nonprivileged pool port required;
  standard Swap node ports 19949–19951 are refused. The mock binds only loopback.
- Frames are at most 16 KiB; partial TCP frames and multiple frames per packet are
  handled. The JSON reader has a 256 KiB fixed arena, at most 16 nested levels,
  1024 values and 64 fields per object. UTF-8 and strict JSON syntax are validated.
- At most 8 outstanding RPC requests, 16 queued outgoing frames and one active
  job. Job IDs/credentials/agent fields are bounded; pre_pow retains Phase 1A's
  safety limit. There is no unbounded response or job history.
- Connect, send and request-response timeouts are bounded. The event loop checks
  cancellation at short I/O intervals. Reconnect delay doubles from the configured
  initial value up to a fixed cap; attempt count and session duration are finite.
  Reconnect reauthenticates; authentication rejection ends the session immediately.
- Default limits: 2-second session, 300 ms connect, 500 ms response, 25–200 ms
  backoff, two reconnects, one submission outcome, at most four graphs, one MiB
  workspace, 100000 work steps and four candidate slots per graph. Hard caps
  refuse duration above 5 seconds, more than three reconnects, eight graphs,
  four submission outcomes or one MiB workspace. No automatic work on startup.
- Credentials stay in memory and are not included in session reports/transcripts.
  No wallet keys, seeds, node RPC credentials, fee destinations or telemetry.
  The mock's `offline` / `test-only` values are public test strings, not secrets.

This phase deliberately provides no public-pool connector, TLS transport,
service installation, wallet payouts or hosting controls. Before future public
use, add verified TLS/certificate behavior, endpoint policy, current pool-dialect
interoperability and the missing mainnet correctness evidence. Do not use the
local mock as a real pool or interpret its reduced acceptance as network shares.

## Explicit CLI and standalone mock

Build through the existing CMake project (Python standard library for tests/mock):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel 1
ctest --test-dir build -E authoritative-positive-fixtures --output-on-failure
./build/tst-session --help
```

For a manual, short simulation, start the mock in one terminal. It prints its
chosen ephemeral port and exits after a bounded lifetime:

```sh
python3 tools/mock_pool.py --scenario accept --lifetime 10
```

Then explicitly run the client in another terminal with that printed port:

```text
tst-session --run --port PORT
```

`--duration-ms`, `--max-reconnects`, `--shares`, `--response-timeout-ms`,
`--connect-timeout-ms`, `--max-graphs` and mock `--login` provide bounded controls. SIGINT/SIGTERM
request cooperative cancellation. Without arguments/with `--help`, no socket or
solver is started. Use low priority (`nice -n 19` on this shared Linux host).
Do not point the client at the node or any unrelated local service.

The JSON session report includes `offline: true`, `mainnet_validation: false`,
termination reason, duration, connection attempts/reconnects, authentication/job
counts, submissions, accepted/rejected/remote-stale/local-stale/lost/late counts,
protocol errors/timeouts/keepalives and solver graph/workspace counts. It contains
no password, raw pool error or wallet identity. `connections` counts attempts,
including refused attempts. Exit 0 means the requested submission **outcomes**
were handled (including explicit rejection); inspect counters for acceptance.
Exit 2 is invalid configuration/internal failure, 3 is a bounded non-success
end such as timeout/auth rejection/disabled mainnet work, and 130 is cancellation.

## Validation and remaining blockers

Pure state-machine tests exercise exact integers/opaque IDs, both job forms,
authentication/job-on-login, replacement at the same height, duplicate jobs,
stale candidates and late responses, lost acknowledgments without replay,
malformed/deep/oversize messages, deadlines, keepalives and backoff bounds.
Actual loopback tests use the retained reduced fixture for accepted/rejected/
stale submissions, fragmented/coalesced messages, replacement, disconnect,
reconnect (including lost acknowledgments without proof replay), auth rejection,
timeout, cancellation and mainnet execution refusal.
The mock validates identity/height/nonce/parameters and exact membership in the
known reduced fixture; it is not a full consensus/pool implementation.

Windows socket source support is provided but not executed/qualified in this
phase. No live pool handshake or TLS qualification, mainnet proof/job/target
interoperability or mainnet solver execution is established. The historical
mainnet gate remains open, and this branch is not merged into main. The running
local Swap daemon is outside this test's endpoints and was not inspected or changed.

The proof-count cap bounds queued submissions across the entire session,
including lost ones. A test that continues after one lost acknowledgment uses a
two-submission budget; it still verifies that only one proof was transmitted
when the subsequent bounded nonce range contains no new cycles. This is an
at-most-once session policy, not a promise of exactly-once delivery to a pool.
