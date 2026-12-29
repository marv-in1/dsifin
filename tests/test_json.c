/*
 * DSiFin - Jellyfin client for Nintendo DSi
 * Copyright (C) 2026 DSiFin contributors
 * licensed under the GNU GPL v3; see COPYING.
 */
#include "json.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "CHECK failed at line %d: %s\n", __LINE__, #condition); \
        return 1; \
    } \
} while (0)

int main(void) {
    const char *auth =
        "{\"AccessToken\":\"token-123\",\"User\":{\"Id\":\"user-1\",\"Name\":\"Marv\"}}";
    const char *items =
        "{\"Items\":[{\"Id\":\"a\",\"Name\":\"First\"},{\"Id\":\"b\",\"Name\":\"Second\"}]}";
    const char *escaped = "{\"Name\":\"A\\nB\\u00DF\"}";
    const char *escaped_key = "{\"N\\u0061me\":\"x\"}";
    const char *unicode_key = "{\"Caf\\u00E9\":1}";
    const char *unicode_pair_key = "{\"\\uD83D\\uDE00\":1}";
    JsonSlice slice;
    JsonSlice element;
    size_t cursor = 0;
    char text[64];
    long number = 0;
    CHECK(json_get_string(auth, strlen(auth), "AccessToken", text, sizeof(text)));
    CHECK(strcmp(text, "token-123") == 0);
    CHECK(json_find_key(auth, strlen(auth), "User", &slice));
    CHECK(json_get_string(slice.data, slice.length, "Id", text, sizeof(text)));
    CHECK(strcmp(text, "user-1") == 0);
    CHECK(json_get_string(slice.data, slice.length, "Name", text, sizeof(text)));
    CHECK(strcmp(text, "Marv") == 0);
    CHECK(json_get_string(escaped, strlen(escaped), "Name", text, sizeof(text)));
    CHECK(strcmp(text, "A\nB\xC3\x9F") == 0);
    CHECK(json_get_string(escaped_key, strlen(escaped_key), "Name", text, sizeof(text)));
    CHECK(strcmp(text, "x") == 0);
    CHECK(json_get_int(unicode_key, strlen(unicode_key), "Caf\xC3\xA9", &number));
    CHECK(number == 1);
    CHECK(json_get_int(unicode_pair_key, strlen(unicode_pair_key), "\xF0\x9F\x98\x80", &number));
    CHECK(number == 1);
    CHECK(json_find_key(items, strlen(items), "Items", &slice));
    CHECK(json_array_next(slice, &cursor, &element));
    CHECK(json_get_string(element.data, element.length, "Name", text, sizeof(text)));
    CHECK(strcmp(text, "First") == 0);
    CHECK(json_array_next(slice, &cursor, &element));
    CHECK(json_get_string(element.data, element.length, "Id", text, sizeof(text)));
    CHECK(strcmp(text, "b") == 0);
    CHECK(!json_array_next(slice, &cursor, &element));
    CHECK(json_get_int("{\"Position\":-42}", strlen("{\"Position\":-42}"), "Position", &number));
    CHECK(number == -42);
    CHECK(!json_get_int("{\"Position\":01}", strlen("{\"Position\":01}"), "Position", &number));
    CHECK(!json_get_int("{\"Position\":1x}", strlen("{\"Position\":1x}"), "Position", &number));
    CHECK(!json_get_int("{\"Position\":1]", strlen("{\"Position\":1]}"), "Position", &number));
    CHECK(!json_get_int("{\"Position\":1", strlen("{\"Position\":1"), "Position", &number));
    CHECK(!json_get_int("{\"Position\":1} trailing", strlen("{\"Position\":1} trailing"), "Position", &number));
    CHECK(!json_get_string("{broken", 7, "Name", text, sizeof(text)));
    CHECK(!json_get_string("{\"Name\":\"ok\",\"Bad\":\"\\q\"}", strlen("{\"Name\":\"ok\",\"Bad\":\"\\q\"}"), "Name", text, sizeof(text)));
    puts("json: all tests passed");
    return 0;
}
