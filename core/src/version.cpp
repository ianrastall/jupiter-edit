#include <jupiteredit/version.hpp>

#include "version_config.hpp"

std::string_view jupiteredit::version() noexcept
{
    return JUPITEREDIT_PROJECT_VERSION;
}
