# Decision history

2026-12-22 · Khamani authorized a two-repository pilot. Use GitHub Actions for repeatable checks and request one Capy review on opening each pilot repository PR. Automatic reviews across all repositories would expand access and consume review credits before accuracy is measured.

Keep acceptance with the owner. Revisit if missed defects, false alarms or cost outweigh useful findings. Stop requesting reviews or revert the pilot changes to roll back. No wider rollout approved.

## AYA-FOUNDATION-01 · proposed 2026-12-22
Use read-only Actions to detect missing records. Reviewers assess meaning and freshness against the revision. This preserves human acceptance and avoids treating agent consensus as proof. Revert the workflow change if it interferes with the existing checks.

Ptah proposal. Define a declarative language for typed claims with source spans and explicit evidence dependencies. Lower to a C++20 scalar reference on AMD CPUs. Compare NVIDIA CUDA batches against it. Z3 checks bounded obligations and Lean checks proof terms. Missing authority, stale revision, timeout and unsupported constructs defer. A fast result cannot authorize effects.

## Protected main and edge integration · approved 2026-12-23 UTC

Use `edge` for integration and development; run the existing CI jobs and clean-merge gates on its pushes. Promote reviewed changes to `main` via a pull request with current-head/current-base successful checks. The owner approved protected main, including no direct pushes, force-push or deletion; verify the actual repository rules and CI after setup. A CI verdict establishes readiness only, not merge authorization. Routine sanitized documentation may be merged autonomously after independent review and current-head CI; code, configuration, permissions, deployments and other changes require task-specific acceptance. Capy comments remain advisory. Do not grant blanket automation or expand to unrelated repositories.

## PTAH-19 · 2026-12-23
Export verified text in checkpoint format 1 from an isolated CognitiveSDK
executable. Use separate install prefixes for Ptah and CognitiveSDK. No
changes to existing SDK headers, library ABI or legacy executable names.

PTAH-25 adds an opt-in exporter and header-only syntax predicate. No legacy CLI or ABI changes. Verify the separately installed Ptah binary using tests/ptah_bridge.py.

## VERIFY-DISPATCH-02 · proposed
Prefer a bounded reset-per-query persistent solver process. Optional LRU reuse requires matching registry, formula, source/scope, epoch, request and backend pins and fresh native agreement. Unknown, timeout, inconsistent assumptions, drift and disagreement defer. No solver or model can authorize effects. Preserve the dependency-free C++ core; revert the optional tools independently if their host contract changes.

## LANG-21 / PTAH-33 · proposed

Add a header-only receipt mirror linked to the existing SHA-256 provider.
No changes to existing exported types, CLI behavior, or core library ABI.
Require independent host pins and a complete digest recomputation before
replacing the active map. Keep Ptah separate from this consumer. The
smaller wire format does not imply sublinear host verification. Revert
the optional header, test and associated CI requirement together.


## SDK-FORMULA-BINDING-01 · local integration candidate

Bind the three known version-1 registry formulas to implemented algorithms, require a unique current row for the ID, and reject unsupported versions/changed text before evaluating or caching. Keep original registry digest, request/receipt format and native core ABI. A new semantic version requires both algorithm review and registry update.
