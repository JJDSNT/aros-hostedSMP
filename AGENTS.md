# Development guidance

Read README.md, docs/roadmap.md, docs/architecture.md, docs/source-audit.md and
AI_context/current_state.md before work. Record revisions, alternatives,
requirements, reproductions, negative controls, results and remaining risks.
Write documentation and commits in English. Research is not implementation
or acceptance. Do not claim SMP based on host thread tests, compilation, or
the existence of CPU identifiers.

The owner controls scope and acceptance. Keep a minimal Linux x86_64 two-vCPU
experimental path and the ordinary uniprocessor build intact. Prefer shared
upstream contracts to a duplicate kernel. Do not expand into other ports or
consumer projects without evidence and coordination. Keep drivers and native
services safe; do not mask races with optimistic claims or affinity alone.
No user-visible ABI changes without review.

Follow [aros-sdk POLICY](https://github.com/JJDSNT/aros-sdk/blob/main/POLICY.md)
and [WORKFLOW](https://github.com/JJDSNT/aros-sdk/blob/main/WORKFLOW.md),
including WORKSPACES.md ownership, pinned toolchain/image pairs, disk checks,
read-only lower image layers and recoverable evidence. Do not promote a pair
without explicit approval. Do not modify other agents' workspaces or shared
host resources. Use isolated registered workspaces.

Endianness independence is mandatory: shared code must not rely on native
byte order, pointer width or alignment; explicit binary conversions at format
boundaries. The initial Linux x86_64 target is LE; report unqualified BE and
other targets separately. Do not infer native runtime qualification from
cross-compilation.

Read [upstream contribution guidance](docs/upstream.md). Discuss substantial
changes with upstream; do not open PRs automatically. Keep focused, independently
reviewable patches, license provenance and regression evidence. Update the
tracker before pausing; never leave recoverability dependent on chat.
