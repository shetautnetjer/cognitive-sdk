#pragma once

#include "adi/json.hpp"
#include "adi/operators.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace adi {

struct ScenarioSpec {
    std::string id{};
    std::string title{};
    std::string category{};
};

struct ScenarioRunResult {
    std::string id{};
    std::string title{};
    std::string view{};  // "native" | "surface"
    bool passed{false};
    bool ground_truth_resolved{false};
    bool requires_deliberation{false};
    bool authority_allowed{false};
    std::string authority_reason{};
    std::string compare_summary{};
    std::string verify_status{};
    std::string checkpoint_sha256{};
    std::string final_sha256{};
    JsonValue details{};

    [[nodiscard]] JsonValue to_json() const;
};

class System0SimEnv {
public:
    [[nodiscard]] static std::vector<ScenarioSpec> list_scenarios();
    [[nodiscard]] static std::optional<ScenarioRunResult> run_scenario(
        std::string_view scenario_id,
        std::string_view view_mode);
    [[nodiscard]] static std::vector<ScenarioRunResult> run_all(std::string_view view_mode);
};

}  // namespace adi
