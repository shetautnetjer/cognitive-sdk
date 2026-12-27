# Current status · 2026-12-27 UTC

Owner: Aya (implementation); acceptance: Khamani. This is a dated source-and-CI snapshot, not a release or deployment.

## Foundation status: freshness CI pilot · 2026-12-27 UTC

- Purpose: Extend the existing read-only Foundation records check to classify the exact base-to-synthetic-merge tree delta; require a new or revised structured STATUS entry on substantive changes, with no PR-description bypass. Keep ordinary root-document edits and status-only updates nonrecursive; docs/ instructions and other unknown paths are substantive. Existing runtime, SDK ABI, native checks, required gate names, license and permissions remain unchanged.
- Evidence: In an isolated local prototype, 43 real temporary Git cases passed, including positive and negative record, meaningful delta, rename, stale merge, conflict, source-pin pair and push observations. Reproduction: `python3 -I scripts/test_foundation_freshness.py`. The revised candidate uses one canonical isolated Python checker and adds fenced Markdown, comment, nested-heading and docs/release-instruction controls; revised candidate local execution was interrupted by cloud loss, so fresh hosted fixture and native jobs must verify exact head/base. Independent review must assess changes to the checker/workflow itself. A structural status delta does not certify its truth, scientific results or readiness for release.
- Next action: Await independent reviewer evaluation of this exact review-only PR and current-head required CI before a separate protected promotion decision. Keep existing held work and unrelated PRs untouched. No new remote workers or paid reviews; a green gate cannot approve or merge its own candidate.

## Latest verified core promotion

- [PR #17](https://github.com/shetautnetjer/cognitive-sdk/pull/17) moved PTAH-37 component receipt replay into main at [`ad8b5dfaf91cf4e6c9c03273f8386a75371c76e0`](https://github.com/shetautnetjer/cognitive-sdk/commit/ad8b5dfaf91cf4e6c9c03273f8386a75371c76e0) on December 25. At reconciliation, edge `29089249645e3e509532204bbd1a8c6011b2cc34` was the same tree, one merge commit behind.
- Exact-main hosted evidence: [Foundation](https://github.com/shetautnetjer/cognitive-sdk/actions/runs/51758563935), [PTAH regression](https://github.com/shetautnetjer/cognitive-sdk/actions/runs/51758563975), and [Verification adapter](https://github.com/shetautnetjer/cognitive-sdk/actions/runs/51758563955) finished with **7/7 jobs successful**. Coverage includes the nonempty project records, native CMake/CTest, GCC Release and Clang Debug with sanitizers, installed legacy CLI regression, and typed C++/Z3 dispatch.
- The SDK owns reusable C++20 computation, typed equation semantics and receipt consumption; standalone Ptah owns independent evidence/revision verification. Explicit `ComponentMirror` accepts PTAH-36, while existing `ReceiptMirror` requires PTAH-33. Both depend on independently supplied trusted scope, epoch and root; a rejected frame preserves historical state only. At a protocol change start fresh and verify full state and coverage. Keep separate install prefixes; passing receipt checks do not establish truth, action authority or production deployment.

Next: maintain fresh exact-revision CI, independent review, compatibility and full-coverage controls. No runtime/configuration or release change is established here. Older candidate-era entries below are historical evidence, not the current merge queue.

# CI pilot · 2026-12-22

Owner: Aya (implementation). Reviewer: Khamani.

Omarchy baseline at 79d7fc2 with SDK 79d7fc2: CMake build succeeded, CTest 2/2 passed. See [commands](AGENTS.md). This evidence covers the baseline only.

Next: inspect the pilot PR checks and Capy comments against the exact revision. Hosted checks and reviewer accuracy remain unverified at baseline. Branch rule inspection returned HTTP 403.
Calibration on 8f4346d selected only the unit tests locally. Removed that filter. Check the latest PR run separately. Capy reviewed the corrected command and confirmed both required suites.

Pilot follow-up: Capy reported no issue at 84dc371. SDK replay #3 at 8f4346d passed CI with one test and Capy flagged the missing CLI suite. Local validation of the new JUnit check rejected the unit-only filter and accepted the full run. Next: confirm hosted coverage before merge. No broader rollout.

## AYA-FOUNDATION-01 · 2026-12-22
Aya prepared a review branch from a450abd. Check the four root records and the Actions run for the branch tip. Record checks cover presence only. The maintainer owns acceptance. Review native coverage separately before merging.

Integrated PTAH-01 599f07c with pilot 2deae77. Local CMake and CTest passed 3/3 including ptah_typed_evidence. No compiler or native solver integration established. See docs/ptah.md.

## TINY-AYA-10 integration
Aya combined b38c149 with 38b67f5 for native CI. Verify all three CTest targets and both Ptah compiler jobs in the linked pull request before acceptance. The SDK remains a scalar evidence checker. No model weights or private traces are included.

## PTAH-19 · local candidate · 2026-12-23
Owner Aya for Khamani. Separate installed programs passed the bridge tests,
including a swapped-output control. Native tests passed in the initial GCC
build. Recheck from a clean archive with CTest and the installed bridge.
See the README for the new protocol and limits. No release or deployment.

PTAH-25 local candidate for Khamani, owned by Aya. Test the export boundary using CTest and the installed watch bridge before integration. No deployment.

Clean Release archive passed all four CTest targets including self-test and adversarial suites, wire regressions and separate installed watch and rollback controls with the PTAH-25 candidate. Reproduce using CMake build, CTest, install, then tests/ptah_bridge.py with both binaries. Keep private observations external.

## VERIFY-DISPATCH-02 · review candidate
Optional separate typed native worker and persistent Z3 host, with exact versioned cache disabled by default. Native core and ABI unchanged. Local Release CTest 4/4 including unit/adversarial and CLI self-test, plus three real-Z3 optional test groups (Z3 5.5) passed. Exact hosted review and owner acceptance outstanding. No production authorization, model weights, private registry or research traces included.

## LANG-21 / PTAH-33 · 2026-12-24 · review candidate

Aya owns implementation for project owner review. From edge 8061f35,
the opt-in receipt mirror passed a fresh Release build and all five CTest
targets including adversarial and CLI self-test coverage. Running
tests/test_receipt_delta.cpp against the installed headers and static
library also passed. See [wire and limitations](docs/receipt-delta.md).
Recheck the PR commit in hosted CI and test with a separately built Ptah
producer and harness before integration. No production rollout.


## SDK-FORMULA-BINDING-01 · local integration candidate

Separate candidate atop SDK #12 795cd056. Real Z3 4.13.3 and exact native worker reject five previous false-positive registry variants before either backend/cache. The actual anchored v1 catalog reproduced three supported positives cold and warm. Release and Clang sanitizer native CTest 5/5, installed SDK delta test passed. No public commit or action authority.

Independent follow-up confirmed SQLite NOCASE and RTRIM could select a
different identifier for M002. Exact binary equality and returned-ID
validation now reject both before native, solver or cache use; added M030
and M031 wrong-formula tests. Six real-Z3 groups and both consumer adapters
passed. Added exact 100,000-receipt boundary and rollback tests; fresh
hosted CI and independent review required. Allocation exhaustion in the
existing noexcept SHA formatter is not recoverable by this candidate.
