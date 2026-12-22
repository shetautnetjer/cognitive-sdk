#include "adi/read_evidence.hpp"
namespace adi {
ReadAudit audit_reads(const JsonValue& crystal, const JsonObject& current,
                      std::string_view basis) {
    const auto* reads = crystal.get("reads");
    if (basis.empty() || crystal.get_string("basis") != basis ||
        !crystal.get_bool("complete",false) || !reads || !reads->as_object()) return {};
    ReadAudit audit{true,{}};
    for (const auto& [key, old] : *reads->as_object()) {
        const auto now = current.find(key);
        if (key.empty() || now == current.end()) return {};
        if (old != now->second) audit.different.emplace_back(key);
    }
    return audit;
}
}  // namespace adi
