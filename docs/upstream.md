# Upstream contribution strategy

This is an independent research and staging repository. The canonical AROS
kernel and Exec stay in [aros-development-team/AROS](https://github.com/aros-development-team/AROS).
No fork of the whole operating system, duplicated scheduler or private
Sapience-specific kernel ABI is intended.

Read [CONTRIBUTING.md](https://github.com/aros-development-team/AROS/blob/master/CONTRIBUTING.md)
and [PULL_REQUESTS.md](https://github.com/aros-development-team/AROS/blob/master/PULL_REQUESTS.md)
before implementation. Significant changes should be discussed with the
upstream team. No PR has been opened and no maintainer endorsement is claimed.

Candidate sequencing for independent, focused patches (subject to upstream
review and evidence): portable contract extraction where necessary; hosted
CPU-local lifecycle foundations; hosted IRQ/IPI and scheduler integration;
hosted boundary/driver fixes; opt-in target variant and qualification. A
dependency chain should wait for prerequisites to be accepted rather than
opening stacked dependent PRs. Inseparable changes belong together. Preserve
existing normal builds and other native ports. Do not publish draft PRs under
the current upstream guidance.

Use AROS Public License and standard upstream copyright notice for
upstream-bound contributions as required by its rules. Preserve original
notices and licenses for any externally derived code and document provenance
and compatibility. No external code has been imported; no independent license
has been chosen for this planning repository. Do not make licensing promises
on the owner's behalf beyond applicable upstream contribution terms.

Before submission: focused diff, independent build and tests, actual target
coverage, limitations, relevant version/documentation updates, configure.in
and regenerated configure together where applicable, explicit rationale and
reproduction. Shared-code changes must consider 32/64-bit and LE/BE targets.
No claim of complete SMP or isolation unless explicitly proven.

Follow [aros-sdk POLICY](https://github.com/JJDSNT/aros-sdk/blob/main/POLICY.md)
and [WORKFLOW](https://github.com/JJDSNT/aros-sdk/blob/main/WORKFLOW.md).
Experimental guest images and toolchains must not replace the central active
pair without its prescribed qualification and explicit user approval.
