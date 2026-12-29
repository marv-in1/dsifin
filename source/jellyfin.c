/*
 * DSiFin - Jellyfin client for Nintendo DSi
 * Copyright (C) 2026 DSiFin contributors
 * licensed under the GNU GPL v3; see COPYING.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, version 3 of the License.
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */
#include "jellyfin.h"
#include "dsifin_config.h"
#include "dsifin_log.h"
#include "http_client.h"
#include "json.h"

#include <stdio.h>
#include <string.h>

#define JELLYFIN_ERROR_AUTH -30
#define JELLYFIN_ERROR_ITEMS -31

/* Login is synchronous and single-threaded; keep the large buffer off the stack. */
static char s_auth_response[DSIFIN_HTTP_BODY_CAP];

static void set_error(char *error, size_t error_size, const char *message) {
    if (error != NULL && error_size > 0) snprintf(error, error_size, "%s", message);
}

static void set_http_error(char *error, size_t error_size, int rc,
                           const char *fallback) {
    if (error != NULL && error_size > 0 && error[0] == '\0') {
        snprintf(error, error_size, "%s (%d)", fallback, rc);
    }
}

static bool server_base(char *out, size_t out_size, const char *server_url) {
    size_t length;
    if (out == NULL || out_size == 0) return false;
    if (server_url == NULL) server_url = "";
    length = strlen(server_url);
    while (length > 0 && server_url[length - 1] == '/') --length;
    if (length >= out_size) return false;
    memcpy(out, server_url, length);
    out[length] = '\0';
    return true;
}

static bool valid_access_token(const char *token) {
    const unsigned char *p = (const unsigned char *)token;
    if (p == NULL || *p == '\0') return false;
    while (*p != '\0') {
        unsigned char c = *p++;
        if (c <= 0x20 || c >= 0x7F || c == '"' || c == '\\') return false;
    }
    return true;
}

static bool json_escape(char *out, size_t out_size, const char *input) {
    size_t used = 0;
    const unsigned char *p = (const unsigned char *)input;
    if (out == NULL || out_size == 0 || input == NULL) return false;
    while (*p != '\0') {
        unsigned char c = *p++;
        char escape[7];
        const char *text = NULL;
        switch (c) {
            case '"': text = "\\\""; break;
            case '\\': text = "\\\\"; break;
            case '\n': text = "\\n"; break;
            case '\r': text = "\\r"; break;
            case '\t': text = "\\t"; break;
            default:
                if (c < 0x20) {
                    snprintf(escape, sizeof(escape), "\\u%04x", (unsigned)c);
                    text = escape;
                } else {
                    if (used + 2 > out_size) return false;
                    out[used++] = (char)c;
                    continue;
                }
                break;
        }
        {
            size_t n = strlen(text);
            if (used + n + 1 > out_size) return false;
            memcpy(out + used, text, n);
            used += n;
        }
    }
    out[used] = '\0';
    return true;
}

static bool url_encode(char *out, size_t out_size, const char *input) {
    static const char hex[] = "0123456789ABCDEF";
    size_t used = 0;
    const unsigned char *p = (const unsigned char *)input;
    if (out == NULL || out_size == 0 || input == NULL) return false;
    while (*p != '\0') {
        unsigned char c = *p++;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            if (used + 2 > out_size) return false;
            out[used++] = (char)c;
        } else {
            if (used + 4 > out_size) return false;
            out[used++] = '%';
            out[used++] = hex[c >> 4];
            out[used++] = hex[c & 0x0F];
        }
    }
    out[used] = '\0';
    return true;
}

int jellyfin_authenticate(const char *server_url, const char *username,
                          const char *password, JellyfinAuth *out,
                          char *error, size_t error_size) {
    char base[256];
    char url[384];
    char escaped_user[128];
    char escaped_password[256];
    char request[512];
    HttpResult result;
    int rc;
    int written;
    if (error != NULL && error_size > 0) error[0] = '\0';
    if (out == NULL || username == NULL || password == NULL) {
        set_error(error, error_size, "Missing login argument");
        return HTTP_ERR_INVALID;
    }
    memset(out, 0, sizeof(*out));
    if (!server_base(base, sizeof(base), server_url)) {
        set_error(error, error_size, "Server URL is too long");
        return HTTP_ERR_OVERFLOW;
    }
    if (base[0] == '\0' || !json_escape(escaped_user, sizeof(escaped_user), username) ||
        !json_escape(escaped_password, sizeof(escaped_password), password)) {
        set_error(error, error_size, "Invalid server or login string");
        return HTTP_ERR_INVALID;
    }
    written = snprintf(url, sizeof(url), "%s/Users/AuthenticateByName", base);
    if (written < 0 || (size_t)written >= sizeof(url)) {
        set_error(error, error_size, "Login URL is too long");
        return HTTP_ERR_OVERFLOW;
    }
    written = snprintf(request, sizeof(request),
                       "{\"Username\":\"%s\",\"Pw\":\"%s\"}",
                       escaped_user, escaped_password);
    if (written < 0 || (size_t)written >= sizeof(request)) {
        set_error(error, error_size, "Login request is too large");
        return HTTP_ERR_OVERFLOW;
    }
    dsifin_log_write(DSIFIN_LOG_INFO, "jellyfin", "POST /Users/AuthenticateByName");
    rc = http_request_to_buffer(url, "POST", NULL, "application/json", request,
                                s_auth_response, sizeof(s_auth_response), &result, error, error_size);
    if (rc != HTTP_OK) {
        set_http_error(error, error_size, rc, "Authentication request failed");
        return rc;
    }
    dsifin_log_write(DSIFIN_LOG_INFO, "jellyfin", "Authentication HTTP %d", result.status);
    if (result.status != 200) {
        set_error(error, error_size, "Jellyfin rejected username or password");
        return JELLYFIN_ERROR_AUTH;
    }
    if (!json_get_string(s_auth_response, result.body_length, "AccessToken",
                         out->access_token, sizeof(out->access_token)) ||
        !valid_access_token(out->access_token)) {
        set_error(error, error_size, "AccessToken missing or invalid in login response");
        return JELLYFIN_ERROR_AUTH;
    }
    {
        JsonSlice user;
        bool have_user = json_find_key(s_auth_response, result.body_length, "User", &user) &&
                         user.length > 0 && user.data[0] == '{';
        const char *json = have_user ? user.data : s_auth_response;
        size_t length = have_user ? user.length : result.body_length;
        if (!json_get_string(json, length, "Id", out->user_id, sizeof(out->user_id)) &&
            !json_get_string(json, length, "UserId", out->user_id, sizeof(out->user_id))) {
            set_error(error, error_size, "User Id missing in login response");
            return JELLYFIN_ERROR_AUTH;
        }
        (void)json_get_string(json, length, "Name", out->user_name, sizeof(out->user_name));
    }
    dsifin_log_write(DSIFIN_LOG_INFO, "jellyfin", "Login successful");
    return HTTP_OK;
}

int jellyfin_get_items(const char *server_url, const char *access_token,
                       const char *parent_id, char *response_body,
                       size_t response_capacity, char *error, size_t error_size) {
    char base[256];
    char url[512];
    char encoded_parent[128];
    HttpResult result;
    int written;
    int rc;
    if (error != NULL && error_size > 0) error[0] = '\0';
    if (response_body == NULL || response_capacity == 0) {
        set_error(error, error_size, "Missing items response buffer");
        return HTTP_ERR_INVALID;
    }
    if (!server_base(base, sizeof(base), server_url) || base[0] == '\0') {
        set_error(error, error_size, "Server URL is empty or too long");
        return HTTP_ERR_OVERFLOW;
    }
    if (parent_id != NULL && parent_id[0] != '\0' &&
        !url_encode(encoded_parent, sizeof(encoded_parent), parent_id)) {
        set_error(error, error_size, "Parent Id is too long");
        return HTTP_ERR_OVERFLOW;
    }
    if (parent_id != NULL && parent_id[0] != '\0') {
        written = snprintf(url, sizeof(url), "%s/Items?parentId=%s&SortBy=SortName",
                           base, encoded_parent);
    } else {
        written = snprintf(url, sizeof(url), "%s/Items?SortBy=SortName", base);
    }
    if (written < 0 || (size_t)written >= sizeof(url)) {
        set_error(error, error_size, "Items URL is too long");
        return HTTP_ERR_OVERFLOW;
    }
    rc = http_request_to_buffer(url, "GET", access_token, NULL, NULL,
                                response_body, response_capacity, &result, error, error_size);
    if (rc != HTTP_OK) {
        set_http_error(error, error_size, rc, "Items request failed");
        return rc;
    }
    dsifin_log_write(DSIFIN_LOG_INFO, "jellyfin", "Items HTTP %d", result.status);
    if (result.status != 200) {
        set_error(error, error_size, "Jellyfin items request returned an error");
        return result.status > 0 ? -result.status : JELLYFIN_ERROR_ITEMS;
    }
    return HTTP_OK;
}

static int stream_url(char *out, size_t out_size, const char *server_url,
                      const char *kind, const char *item_id, const char *access_token,
                      const char *middle, const char *parameters) {
    char base[256];
    char encoded_id[128];
    char encoded_token[256];
    int written;
    if (out == NULL || out_size == 0 || item_id == NULL || access_token == NULL) {
        return HTTP_ERR_INVALID;
    }
    if (!server_base(base, sizeof(base), server_url)) return HTTP_ERR_OVERFLOW;
    if (base[0] == '\0') return HTTP_ERR_INVALID;
    if (!url_encode(encoded_id, sizeof(encoded_id), item_id) ||
        !url_encode(encoded_token, sizeof(encoded_token), access_token)) {
        return HTTP_ERR_OVERFLOW;
    }
    written = snprintf(out, out_size, "%s/%s/%s%s?%s&ApiKey=%s",
                       base, kind, encoded_id, middle, parameters, encoded_token);
    return written < 0 || (size_t)written >= out_size ? HTTP_ERR_OVERFLOW : HTTP_OK;
}

int jellyfin_video_url(char *out, size_t out_size, const char *server_url,
                       const char *item_id, const char *access_token) {
    return stream_url(out, out_size, server_url, "Videos", item_id, access_token,
        "/master", "videoCodec=mjpeg&audioCodec=mp3&maxWidth=256&maxHeight=192&maxFps=15&videoBitRate=1200000");
}

int jellyfin_audio_url(char *out, size_t out_size, const char *server_url,
                       const char *item_id, const char *access_token) {
    return stream_url(out, out_size, server_url, "Audio", item_id, access_token,
        "/universal", "codec=mp3&maxStreamingBitrate=128000");
}

int jellyfin_image_url(char *out, size_t out_size, const char *server_url,
                       const char *item_id, const char *access_token) {
    return stream_url(out, out_size, server_url, "Items", item_id, access_token,
        "/Images/Primary", "maxWidth=128&maxHeight=128&quality=80");
}
