#pragma once

#include <string_view>

namespace jupiteredit {

// The release version from the CMake project.
[[nodiscard]] std::string_view version() noexcept;

}
