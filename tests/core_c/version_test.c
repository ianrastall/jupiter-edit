#include <jupiteredit_c.h>

#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "Line %d: %s (%s)\n", __LINE__, #condition, jupiteredit_last_error()); \
        return 1; \
    } \
} while (0)

int main(void)
{
    uint32_t abi_version = 0;
    size_t required = 0;
    char version[64] = "";

    CHECK(jupiteredit_get_abi_version(NULL) == JUPITEREDIT_INVALID_ARGUMENT);
    CHECK(jupiteredit_last_error()[0] != '\0');
    CHECK(jupiteredit_get_abi_version(&abi_version) == JUPITEREDIT_OK);
    CHECK(abi_version >= 1 && jupiteredit_last_error()[0] == '\0');

    CHECK(jupiteredit_get_version(NULL, 0, &required) == JUPITEREDIT_OK);
    CHECK(required > 1 && required <= sizeof(version));
    CHECK(jupiteredit_get_version(version, required - 1, &required) == JUPITEREDIT_BUFFER_TOO_SMALL);
    CHECK(version[0] == '\0' && jupiteredit_last_error()[0] != '\0');
    CHECK(jupiteredit_get_version(version, required, &required) == JUPITEREDIT_OK);
    CHECK(strlen(version) + 1 == required && jupiteredit_last_error()[0] == '\0');
    return 0;
}
