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

## PTAH-04 frontend proposal
Aya prepared an isolated review branch based on 911d597a, adding the bounded Ptah frontend candidate and regression suite. Candidate not accepted or deployed. See docs/ptah-language.md and branch CI receipts. Test-only Python 3 dependency; existing verifier and host runtime unchanged. Owner reviews code and CI before any protected-main integration.

## PTAH-06 host-bound output candidate
Aya extends the draft PTAH-04 branch with externally supplied contracts, bounded expected derivations, explicit scoped blocker diagnostics and atomic release of contracted values. No implicit permission, source authentication, live memory or runtime changes. New adversarial suite required in the same CPU CI; independent review and current-head owner acceptance remain pending.
