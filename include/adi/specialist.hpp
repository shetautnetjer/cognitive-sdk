#pragma once
#include "adi/json.hpp"
namespace adi {
// Evaluate a closed window of observed binary outcomes. Advisory only.
// The coordinator binds every row to a build and checks chronological splits.
[[nodiscard]] JsonValue assess_specialist(const JsonValue& window);
}
