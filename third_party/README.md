# Dependency admission

No third-party implementation or binary is vendored by Phase 0. Research clones
are outside this repository and are not build inputs.

Before admission, record component, source URL and immutable revision, exact
files, copyright holders, license texts and selected alternative, modifications,
dependency licenses, redistribution/source obligations and the decision. Preserve
all required notices and review generated artifacts as well as source.

See [upstream findings](../docs/UPSTREAM.md). Metadata-only or conflicting licenses
remain blocked. No bundled fee miner, opaque PTX/WASM solver or automatically
fetched unpinned dependency may bypass this gate.
