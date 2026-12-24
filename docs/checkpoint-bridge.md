# Exporting evidence to standalone Ptah

Use separate build and install prefixes. Both projects ship adi/ptah.hpp
and ptah-verify with different content. Never overlay these prefixes or
link their verifier implementations into the same executable.
The installed adi-cog-checkpoint executable links only CognitiveSDK::core.
The host chooses the two executables by absolute path.

    printf 'case.A 2 blue blue\n' | "$sdk/bin/adi-cog-checkpoint" 2 "$registry"
    python3 -I tests/ptah_bridge.py "$sdk/bin/adi-cog-checkpoint" "$ptah/bin/ptah"

Supply the current positive epoch and a host-owned lowercase SHA-256
registry identity. Each line has four whitespace-separated fields, stable
Ptah ID, observed epoch, independently expected text and observed text.
Use short tokens from the Ptah text alphabet or canonical content digests.
At most 8192 rows and 8 MiB input. Collect observations outside the
candidate. This adapter accepts direct settled text evidence only.

The SDK verifies each observation at the supplied epoch. A mismatch,
unknown, or stale row withholds the entire checkpoint (exit 2). Malformed
data exits 1. Check the exit status and consume stdout only on success.
Persist successful files under fresh names. Format 1 output is compatible
with the standalone Ptah retain and rollback instructions. Ptah must still
compare the whole set against a trusted reference. Equal observations
alone cannot establish source authority or coverage. The bridge transports
values and IDs, not the SDK's internal per-claim receipt chain. No changes
to the existing library ABI or legacy CLI.
