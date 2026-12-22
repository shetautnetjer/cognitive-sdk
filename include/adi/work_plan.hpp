#pragma once

#include "adi/json.hpp"

namespace adi {

// Decide one wave against the supplied snapshot. Malformed boards return "invalid".
[[nodiscard]] JsonValue plan_work(const JsonValue& board);

}  // namespace adi
