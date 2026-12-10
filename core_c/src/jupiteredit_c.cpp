#include <jupiteredit_c.h>

#include <jupiteredit/version.hpp>

#include <cstring>

namespace {

constexpr uint32_t abiVersion = 1;
thread_local const char* lastError = "";

jupiteredit_status fail(jupiteredit_status status, const char* message) noexcept
{
    lastError = message;
    return status;
}

}

jupiteredit_status JUPITEREDIT_CALL jupiteredit_get_abi_version(uint32_t* version) noexcept
{
    lastError = "";
    if (!version) {
        return fail(JUPITEREDIT_INVALID_ARGUMENT, "An ABI version output is required.");
    }
    *version = abiVersion;
    return JUPITEREDIT_OK;
}

jupiteredit_status JUPITEREDIT_CALL jupiteredit_get_version(char* buffer, size_t capacity, size_t* required) noexcept
{
    lastError = "";
    if (!required || (!buffer && capacity != 0)) {
        return fail(JUPITEREDIT_INVALID_ARGUMENT, "Provide a size output and a valid buffer or zero capacity.");
    }

    const auto version = jupiteredit::version();
    *required = version.size() + 1;
    if (!buffer) {
        return JUPITEREDIT_OK;
    }
    if (capacity < *required) {
        return fail(JUPITEREDIT_BUFFER_TOO_SMALL, "The version buffer is too small.");
    }

    std::memcpy(buffer, version.data(), version.size());
    buffer[version.size()] = '\0';
    return JUPITEREDIT_OK;
}

const char* JUPITEREDIT_CALL jupiteredit_last_error(void) noexcept
{
    return lastError;
}
