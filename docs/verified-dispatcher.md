# Optional bounded verification host (review candidate)

Run the separate C++20 worker and Python host; the SDK core and ABI do not change.
The host accepts typed M002 budget, M030 bounded implication and M031 snapshot
owner/epoch/cancel requests, checks the exact loaded registry, and compares native
checked computation to Z3's two-phase result. No general equation execution,
authority, raw SMT from users, network, training, or solver dependency in core.
The host only supports version 1 of the three equations. For the selected ID,
require exactly one current catalog row and exact UTF-8 formula bytes:

- M002: `spent + proposed <= limit`
- M030: `SAT(A) AND UNSAT(A AND NOT C)`
- M031: `commit permitted iff token.owner=current_owner AND token.epoch=current_epoch AND not cancelled`

A different version, ambiguous row or altered formula defers before any native,
solver or cache operation. The M031 result is only a checked predicate, never
permission to commit. The equation identifier is matched with exact binary text equality, not
SQLite's registry-defined case or trailing-space collation. A reviewed semantic version must change alongside the
independently qualified implementations and catalog; do not treat a new digest
alone as such a review.

The single-threaded subprocess is reset for every query; timeout, unknown,
inconsistent assumptions or disagreement defer. Cache is disabled by default.
Opt-in bounded cache keys include registry, formula, source and scope digests,
epoch, native/solver/dispatcher binary fingerprints, exact request and version;
always recheck current native result. Pin files independently; native/solver/dispatcher bytes are hashed at session start and their filesystem identity is rechecked per request, so drift defers and clears the cache. This does not
authenticate a host or prevent concurrent file mutation/ABA. An atomic commit
freshness/authority gate is still mandatory. Model-guided verification is not
part of this candidate.

Run real synthetic tests (existing Z3 CLI required; no downloads):
```sh
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Werror tools/verified_dispatch_native.cpp -o /tmp/aya-verification-native
python3 tests/test_verified_dispatcher.py --native /tmp/aya-verification-native --z3 /absolute/path/to/z3
```
The fixture creates a synthetic SQLite registry and uses separately supplied pins.
The existing core CTest self-test and unit/adversarial suite must still pass.
No private catalog, measurements, receipts or trained weights are bundled.
