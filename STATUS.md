# CI pilot · 2026-12-22

Owner: Aya (implementation). Reviewer: Khamani.

Omarchy baseline at 79d7fc2 with SDK 79d7fc2: CMake build succeeded, CTest 2/2 passed. See [commands](AGENTS.md). This evidence covers the baseline only.

Next: inspect the pilot PR checks and Capy comments against the exact revision. Hosted checks and reviewer accuracy remain unverified at baseline. Branch rule inspection returned HTTP 403.
Calibration on 8f4346d selected only the unit tests locally. Removed that filter. Check the latest PR run separately. Capy reviewed the corrected command and confirmed both required suites.

Pilot follow-up: Capy reported no issue at 84dc371. SDK replay #3 at 8f4346d passed CI with one test and Capy flagged the missing CLI suite. Local validation of the new JUnit check rejected the unit-only filter and accepted the full run. Next: confirm hosted coverage before merge. No broader rollout.
