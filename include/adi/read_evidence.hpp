#pragma once

#include "adi/json.hpp"

namespace adi {
// Capture watched values during execution. A trace is valid for one program
// and environment fingerprint. The caller authenticates and seals evidence.
struct ReadAudit {
    bool comparable{false};
    std::vector<std::string> different;

    [[nodiscard]] bool reopen() const { return !comparable || !different.empty(); }
};

// Unknown trace coverage, a different program or an unavailable key requires
// a recheck. Values are compared by their exact tagged JSON representation.
[[nodiscard]] ReadAudit audit_reads(const JsonValue& crystal,
                                    const JsonObject& current,
                                    std::string_view basis);
}  // namespace adi
