# PTAH-33 · Applying deltas to a pinned receipt set

Link CognitiveSDK::core and include `adi/receipt_delta.hpp`. The SDK only
needs its existing SHA-256 implementation. Keep a separate mirror per
trusted scope and serialize access to it.

```cpp
adi::replay::ReceiptMirror mirror;
mirror.apply(frame, scope_from_host, epoch_from_host, root_from_host);
auto current = mirror.receipts(); // copy if retaining across calls
```

The host must pin the target scope, epoch and digest independently of the
delta. A caller who accepts these three values from an untrusted sender
loses that protection. A successful apply means the resulting map matches
the supplied digest. It does not prove the underlying claims or authorize
effects. Rejected frames throw std::invalid_argument and leave the last
accepted map intact. Treat that map as historical evidence until a current
frame succeeds. After restart use a complete frame from a fresh trusted
snapshot. No implicit persistence, thread synchronization or freshness
across restarts is provided.

## Wire format

ASCII only, single spaces between fields, LF after each line including
the last. The first line is `ptah33 SCOPE EPOCH PREV ROOT N`. Follow it
with exactly N rows of `put ID SHA` or `drop ID` and then a single
`end` line. Row IDs are strictly increasing by ASCII byte. SCOPE and ID
match `[A-Za-z0-9_]{1,64}`. SHA and ROOT are lowercase hexadecimal SHA-256.
EPOCH and N use canonical unsigned decimal without leading zeros. Epochs
are positive uint64 values and must increase. N and the resulting map
size each have a limit of 100,000. PREV must be the last accepted root,
or `-` for the first frame. Reject redundant puts and absent drops.

Compute ROOT over `ptah33 SCOPE EPOCH` followed by LF and then a line
`ID SHA` followed by LF for **every active ID** in ascending ASCII order.
No PREV, count, operation names or terminator are hashed. A new epoch
requires a new root even if no receipts change.

The wire carries only differences. The reader stages a copy and hashes the
full result on every call, so the total CPU cost and temporary memory scale
with the active set. Tests in tests/test_receipt_delta.cpp include fixed
hashlib vectors, rollback, field corruption and framing controls.

The staged map can temporarily hold up to the previous active set plus all
new puts (at most 200,000 entries), even though the committed map is capped
at 100,000. Budget and malformed-frame refusal preserve the last committed
map. This does not promise recovery from allocator/OS exhaustion: the
existing SHA provider formats its digest in a noexcept allocating function
and process termination remains possible on allocation failure.
