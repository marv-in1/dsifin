/*
 * DSiFin - Jellyfin client for Nintendo DSi
 * Copyright (C) 2026 DSiFin contributors
 * licensed under the GNU GPL v3; see COPYING.
 */
#include "jellyfin.h"
#include "dsifin_log.h"
#include "http_client.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "CHECK failed at line %d: %s\n", __LINE__, #condition); \
        return 1; \
    } \
} while (0)

/* URL construction tests do not perform network I/O. */
int http_request_to_buffer(const char *url, const char *method,
                           const char *access_token, const char *content_type,
                           const char *request_body, char *response_body,
                           size_t response_capacity, HttpResult *result,
                           char *error, size_t error_size) {
    (void)url; (void)method; (void)access_token; (void)content_type;
    (void)request_body; (void)response_body; (void)response_capacity;
    (void)result; (void)error; (void)error_size;
    return HTTP_ERR_INVALID;
}

void dsifin_log_write(DsifinLogLevel level, const char *module, const char *fmt, ...) {
    (void)level; (void)module; (void)fmt;
}

int main(void) {
    char url[1024];
    char long_server[300];
    CHECK(jellyfin_video_url(url, sizeof(url), "http://server:8096/", "a b", "token") == HTTP_OK);
    CHECK(strcmp(url, "http://server:8096/Videos/a%20b/master?videoCodec=mjpeg&audioCodec=mp3&maxWidth=256&maxHeight=192&maxFps=15&videoBitRate=1200000&ApiKey=token") == 0);
    CHECK(jellyfin_audio_url(url, sizeof(url), "http://server", "id", "token") == HTTP_OK);
    CHECK(strcmp(url, "http://server/Audio/id/universal?codec=mp3&maxStreamingBitrate=128000&ApiKey=token") == 0);
    CHECK(jellyfin_image_url(url, sizeof(url), "http://server", "id", "token") == HTTP_OK);
    CHECK(strcmp(url, "http://server/Items/id/Images/Primary?maxWidth=128&maxHeight=128&quality=80&ApiKey=token") == 0);
    memset(long_server, 'a', sizeof(long_server) - 1);
    long_server[sizeof(long_server) - 1] = '\0';
    CHECK(jellyfin_video_url(url, sizeof(url), long_server, "id", "token") == HTTP_ERR_OVERFLOW);
    puts("jellyfin URLs: all tests passed");
    return 0;
}
