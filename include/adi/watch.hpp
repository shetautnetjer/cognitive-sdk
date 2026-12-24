#pragma once

#include <string_view>

namespace adi::ptah {

// Format 1 text payload. Absence requires a positive observation by the host.
[[nodiscard]] inline bool valid_watch_state(std::string_view value) noexcept {
    if (value.starts_with("file:")) value.remove_prefix(5);
    else if (value.starts_with("env:")) value.remove_prefix(4);
    else return false;
    return value == "absent" ||
        (value.size() == 65 && value.front() == 'v' &&
         value.find_first_not_of("0123456789abcdef", 1) == std::string_view::npos);
}

} // namespace adi::ptah
