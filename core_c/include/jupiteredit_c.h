#ifndef JUPITEREDIT_C_H
#define JUPITEREDIT_C_H

/* JupiterEdit C ABI. Strings are UTF-8. Every function returns a status and never throws. */

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
#if defined(JUPITEREDIT_C_BUILD)
#define JUPITEREDIT_API __declspec(dllexport)
#else
#define JUPITEREDIT_API __declspec(dllimport)
#endif
#define JUPITEREDIT_CALL __cdecl
#else
#define JUPITEREDIT_API __attribute__((visibility("default")))
#define JUPITEREDIT_CALL
#endif

#ifdef __cplusplus
#define JUPITEREDIT_NOEXCEPT noexcept
extern "C" {
#else
#define JUPITEREDIT_NOEXCEPT
#endif

/* Status codes never change meaning. */
typedef int32_t jupiteredit_status;
enum {
    JUPITEREDIT_OK = 0,
    JUPITEREDIT_INVALID_ARGUMENT = 1,
    JUPITEREDIT_BUFFER_TOO_SMALL = 2,
    JUPITEREDIT_INTERNAL_ERROR = 3
};

/* Increases with every incompatible change to this header. */
JUPITEREDIT_API jupiteredit_status JUPITEREDIT_CALL jupiteredit_get_abi_version(uint32_t* version) JUPITEREDIT_NOEXCEPT;

/* required receives the byte count including the NUL. Pass NULL and zero to query it. */
JUPITEREDIT_API jupiteredit_status JUPITEREDIT_CALL jupiteredit_get_version(char* buffer, size_t capacity, size_t* required) JUPITEREDIT_NOEXCEPT;

/* The UTF-8 message for the most recent failed call on this thread, or an empty string.
   Valid until the next call on this thread. */
JUPITEREDIT_API const char* JUPITEREDIT_CALL jupiteredit_last_error(void) JUPITEREDIT_NOEXCEPT;

#ifdef __cplusplus
}
#endif

#endif
