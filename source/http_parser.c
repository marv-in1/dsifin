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
#include "http_parser.h"

#include <stdio.h>
#include <string.h>

static void set_error(char *error, size_t error_size, const char *message) {
    if (error != NULL && error_size > 0) {
        snprintf(error, error_size, "%s", message);
    }
}

static bool ascii_equal_ci(char a, char b) {
    if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
    if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
    return a == b;
}

static bool name_equal_ci(const char *start, size_t length, const char *wanted) {
    size_t i;
    if (strlen(wanted) != length) return false;
    for (i = 0; i < length; ++i) {
        if (!ascii_equal_ci(start[i], wanted[i])) return false;
    }
    return true;
}

static bool value_has_token_ci(const char *value, size_t length, const char *wanted) {
    size_t wanted_len = strlen(wanted);
    size_t i = 0;
    while (i < length) {
        size_t start;
        size_t n;
        while (i < length && (value[i] == ' ' || value[i] == '\t' || value[i] == ',')) ++i;
        start = i;
        while (i < length && value[i] != ',' && value[i] != ' ' && value[i] != '\t') ++i;
        n = i - start;
        if (n == wanted_len && name_equal_ci(value + start, n, wanted)) return true;
        while (i < length && value[i] != ',') ++i;
    }
    return false;
}

static bool url_char_valid(char c) {
    unsigned char u = (unsigned char)c;
    return u >= 0x21 && u != 0x7F;
}

static bool host_char_valid(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_';
}

int http_url_parse(const char *url, HttpUrl *out, char *error, size_t error_size) {
    const char *p;
    const char *authority;
    const char *authority_end;
    const char *colon = NULL;
    const char *path_start;
    const char *path_end;
    const char *q;
    size_t host_len;
    size_t path_len;
    unsigned port = 80;
    if (error != NULL && error_size > 0) error[0] = '\0';
    if (out == NULL || url == NULL) {
        set_error(error, error_size, "Missing URL");
        return HTTP_ERR_INVALID;
    }
    memset(out, 0, sizeof(*out));
    if (strlen(url) < 7 || !ascii_equal_ci(url[0], 'h') ||
        !ascii_equal_ci(url[1], 't') || !ascii_equal_ci(url[2], 't') ||
        !ascii_equal_ci(url[3], 'p') || !ascii_equal_ci(url[4], ':') ||
        url[5] != '/' || url[6] != '/') {
        if (strlen(url) >= 8 && ascii_equal_ci(url[0], 'h') &&
            ascii_equal_ci(url[1], 't') && ascii_equal_ci(url[2], 't') &&
            ascii_equal_ci(url[3], 'p') && ascii_equal_ci(url[4], 's')) {
            set_error(error, error_size, "HTTPS is not supported; use HTTP");
        } else {
            set_error(error, error_size, "Only http:// URLs are supported");
        }
        return HTTP_ERR_INVALID;
    }
    for (p = url; *p != '\0'; ++p) {
        if (!url_char_valid(*p)) {
            set_error(error, error_size, "URL contains a control character or space");
            return HTTP_ERR_INVALID;
        }
    }
    authority = url + 7;
    authority_end = authority;
    while (*authority_end != '\0' && *authority_end != '/' &&
           *authority_end != '?' && *authority_end != '#') ++authority_end;
    if (authority_end == authority) {
        set_error(error, error_size, "URL has no host");
        return HTTP_ERR_INVALID;
    }
    for (q = authority; q < authority_end; ++q) {
        if (*q == '@') {
            set_error(error, error_size, "URL userinfo is not supported");
            return HTTP_ERR_INVALID;
        }
        if (*q == ':') {
            if (colon != NULL) {
                set_error(error, error_size, "IPv6 URLs are not supported");
                return HTTP_ERR_INVALID;
            }
            colon = q;
        }
    }
    host_len = colon != NULL ? (size_t)(colon - authority) : (size_t)(authority_end - authority);
    for (q = authority; q < authority + host_len; ++q) {
        if (!host_char_valid(*q)) {
            set_error(error, error_size, "Invalid host name");
            return HTTP_ERR_INVALID;
        }
    }
    if (host_len == 0 || host_len >= sizeof(out->host)) {
        set_error(error, error_size, "Host name is empty or too long");
        return HTTP_ERR_OVERFLOW;
    }
    if (colon != NULL) {
        const char *port_start = colon + 1;
        if (port_start == authority_end) {
            set_error(error, error_size, "Missing port");
            return HTTP_ERR_INVALID;
        }
        port = 0;
        for (q = port_start; q < authority_end; ++q) {
            if (*q < '0' || *q > '9') {
                set_error(error, error_size, "Invalid port");
                return HTTP_ERR_INVALID;
            }
            port = port * 10U + (unsigned)(*q - '0');
            if (port > 65535U) {
                set_error(error, error_size, "Port is out of range");
                return HTTP_ERR_INVALID;
            }
        }
        if (port == 0) {
            set_error(error, error_size, "Port must be greater than zero");
            return HTTP_ERR_INVALID;
        }
    }
    memcpy(out->host, authority, host_len);
    out->host[host_len] = '\0';
    out->port = (uint16_t)port;

    path_start = authority_end;
    path_end = path_start + strlen(path_start);
    for (q = path_start; q < path_end; ++q) {
        if (*q == '#') {
            path_end = q;
            break;
        }
    }
    if (path_start >= path_end || *path_start == '#') {
        out->path[0] = '/';
        out->path[1] = '\0';
        return HTTP_OK;
    }
    if (*path_start == '?') {
        size_t needed = (size_t)(path_end - path_start) + 2;
        if (needed > sizeof(out->path)) {
            set_error(error, error_size, "URL path is too long");
            return HTTP_ERR_OVERFLOW;
        }
        out->path[0] = '/';
        memcpy(out->path + 1, path_start, (size_t)(path_end - path_start));
        out->path[needed - 1] = '\0';
        return HTTP_OK;
    }
    if (*path_start != '/') {
        set_error(error, error_size, "Invalid URL path");
        return HTTP_ERR_INVALID;
    }
    path_len = (size_t)(path_end - path_start);
    if (path_len >= sizeof(out->path)) {
        set_error(error, error_size, "URL path is too long");
        return HTTP_ERR_OVERFLOW;
    }
    memcpy(out->path, path_start, path_len);
    out->path[path_len] = '\0';
    return HTTP_OK;
}

/* Return the next line without its LF and optional preceding CR. */
static int next_line(const char *data, size_t length, size_t *position,
                     const char **line, size_t *line_length) {
    size_t start = *position;
    size_t i;
    for (i = start; i < length; ++i) {
        if (data[i] == '\n') {
            size_t end = i;
            if (end > start && data[end - 1] == '\r') --end;
            *line = data + start;
            *line_length = end - start;
            *position = i + 1;
            return HTTP_OK;
        }
    }
    return HTTP_INCOMPLETE;
}

static bool parse_content_length(const char *value, size_t length, size_t *out) {
    size_t i;
    size_t result = 0;
    if (length == 0) return false;
    for (i = 0; i < length; ++i) {
        unsigned digit;
        if (value[i] < '0' || value[i] > '9') return false;
        digit = (unsigned)(value[i] - '0');
        if (result > (HTTP_CONTENT_LENGTH_UNKNOWN - digit) / 10U) return false;
        result = result * 10U + digit;
    }
    *out = result;
    return true;
}

int http_header_parse(const char *data, size_t length, HttpHeader *out,
                      char *error, size_t error_size) {
    size_t position = 0;
    const char *line;
    size_t line_length;
    int rc;
    if (error != NULL && error_size > 0) error[0] = '\0';
    if (data == NULL || out == NULL) {
        set_error(error, error_size, "Missing HTTP header buffer");
        return HTTP_ERR_INVALID;
    }
    memset(out, 0, sizeof(*out));
    out->content_length = HTTP_CONTENT_LENGTH_UNKNOWN;
    rc = next_line(data, length, &position, &line, &line_length);
    if (rc == HTTP_INCOMPLETE) return HTTP_INCOMPLETE;
    if (line_length < 12 || memcmp(line, "HTTP/", 5) != 0) {
        set_error(error, error_size, "Invalid HTTP status line");
        return HTTP_ERR_PROTOCOL;
    }
    {
        size_t i = 0;
        while (i < line_length && line[i] != ' ') ++i;
        if (i >= line_length || i + 4 > line_length ||
            line[i + 1] < '0' || line[i + 1] > '9' ||
            line[i + 2] < '0' || line[i + 2] > '9' ||
            line[i + 3] < '0' || line[i + 3] > '9') {
            set_error(error, error_size, "Invalid HTTP status code");
            return HTTP_ERR_PROTOCOL;
        }
        if (i + 4 < line_length && line[i + 4] != ' ' && line[i + 4] != '\t') {
            set_error(error, error_size, "Invalid HTTP status line suffix");
            return HTTP_ERR_PROTOCOL;
        }
        out->status = (line[i + 1] - '0') * 100 + (line[i + 2] - '0') * 10 +
                      (line[i + 3] - '0');
        if (out->status < 100 || out->status > 599) {
            set_error(error, error_size, "HTTP status code is out of range");
            return HTTP_ERR_PROTOCOL;
        }
    }
    for (;;) {
        const char *colon;
        const char *value;
        size_t value_length;
        rc = next_line(data, length, &position, &line, &line_length);
        if (rc == HTTP_INCOMPLETE) return HTTP_INCOMPLETE;
        if (line_length == 0) {
            out->header_size = position;
            return HTTP_OK;
        }
        colon = memchr(line, ':', line_length);
        if (colon == NULL || colon == line) {
            set_error(error, error_size, "Malformed HTTP header line");
            return HTTP_ERR_PROTOCOL;
        }
        value = colon + 1;
        value_length = line_length - (size_t)(value - line);
        while (value_length > 0 && (*value == ' ' || *value == '\t')) {
            ++value;
            --value_length;
        }
        while (value_length > 0 &&
               (value[value_length - 1] == ' ' || value[value_length - 1] == '\t')) {
            --value_length;
        }
        if (name_equal_ci(line, (size_t)(colon - line), "content-length")) {
            size_t parsed;
            if (!parse_content_length(value, value_length, &parsed) ||
                (out->content_length != HTTP_CONTENT_LENGTH_UNKNOWN &&
                 out->content_length != parsed)) {
                set_error(error, error_size, "Invalid Content-Length");
                return HTTP_ERR_PROTOCOL;
            }
            out->content_length = parsed;
        } else if (name_equal_ci(line, (size_t)(colon - line), "transfer-encoding")) {
            if (value_has_token_ci(value, value_length, "chunked")) out->chunked = true;
        } else if (name_equal_ci(line, (size_t)(colon - line), "location")) {
            if (value_length >= sizeof(out->location)) {
                set_error(error, error_size, "Redirect location is too long");
                return HTTP_ERR_OVERFLOW;
            }
            memcpy(out->location, value, value_length);
            out->location[value_length] = '\0';
        } else if (name_equal_ci(line, (size_t)(colon - line), "connection")) {
            if (value_has_token_ci(value, value_length, "close")) out->close = true;
        }
    }
}

enum {
    CHUNK_SIZE = 0,
    CHUNK_DATA,
    CHUNK_DATA_CR,
    CHUNK_DATA_LF,
    CHUNK_TRAILER,
    CHUNK_DONE
};

void http_chunk_decoder_init(HttpChunkDecoder *decoder) {
    if (decoder == NULL) return;
    memset(decoder, 0, sizeof(*decoder));
    decoder->state = CHUNK_SIZE;
}

static int parse_chunk_size(const char *line, size_t length, uint32_t *size) {
    size_t i = 0;
    uint32_t value = 0;
    bool have_digit = false;
    while (i < length && (line[i] == ' ' || line[i] == '\t')) ++i;
    while (i < length) {
        int digit;
        char c = line[i];
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        else break;
        have_digit = true;
        if (value > (UINT32_MAX - (uint32_t)digit) / 16U) return HTTP_ERR_OVERFLOW;
        value = value * 16U + (uint32_t)digit;
        ++i;
    }
    if (!have_digit) return HTTP_ERR_PROTOCOL;
    while (i < length && (line[i] == ' ' || line[i] == '\t')) ++i;
    if (i < length && line[i] != ';') return HTTP_ERR_PROTOCOL;
    *size = value;
    return HTTP_OK;
}

int http_chunk_decoder_write(HttpChunkDecoder *decoder,
                             const uint8_t *data, size_t length,
                             HttpBodySink sink, void *sink_context,
                             size_t *consumed, bool *complete,
                             char *error, size_t error_size) {
    size_t offset = 0;
    if (consumed != NULL) *consumed = 0;
    if (complete != NULL) *complete = false;
    if (error != NULL && error_size > 0) error[0] = '\0';
    if (decoder == NULL || (data == NULL && length != 0)) {
        set_error(error, error_size, "Missing chunk decoder input");
        return HTTP_ERR_INVALID;
    }
    while (offset < length || decoder->state == CHUNK_DONE) {
        if (decoder->state == CHUNK_DONE) {
            if (complete != NULL) *complete = true;
            if (consumed != NULL) *consumed = offset;
            return HTTP_OK;
        }
        if (decoder->state == CHUNK_SIZE || decoder->state == CHUNK_TRAILER) {
            uint8_t c = data[offset++];
            if (c == '\n') {
                size_t line_length = decoder->line_length;
                if (line_length > 0 && decoder->line[line_length - 1] == '\r') {
                    --line_length;
                }
                decoder->line[line_length] = '\0';
                if (decoder->state == CHUNK_SIZE) {
                    uint32_t size;
                    int rc = parse_chunk_size(decoder->line, line_length, &size);
                    if (rc != HTTP_OK) {
                        set_error(error, error_size, "Invalid chunk size");
                        if (consumed != NULL) *consumed = offset;
                        return rc;
                    }
                    decoder->remaining = size;
                    decoder->state = size == 0 ? CHUNK_TRAILER : CHUNK_DATA;
                } else if (line_length == 0) {
                    decoder->state = CHUNK_DONE;
                    if (complete != NULL) *complete = true;
                    if (consumed != NULL) *consumed = offset;
                    return HTTP_OK;
                }
                decoder->line_length = 0;
                continue;
            }
            if (decoder->line_length + 1 >= sizeof(decoder->line)) {
                set_error(error, error_size, "Chunk header line is too long");
                if (consumed != NULL) *consumed = offset;
                return HTTP_ERR_OVERFLOW;
            }
            decoder->line[decoder->line_length++] = (char)c;
            continue;
        }
        if (decoder->state == CHUNK_DATA) {
            size_t available = length - offset;
            size_t n = decoder->remaining < available ? (size_t)decoder->remaining : available;
            if (n > 0) {
                if (sink != NULL && sink(sink_context, data + offset, n) != 0) {
                    set_error(error, error_size, "HTTP body sink failed");
                    if (consumed != NULL) *consumed = offset;
                    return HTTP_ERR_SINK;
                }
                offset += n;
                decoder->remaining -= (uint32_t)n;
            }
            if (decoder->remaining == 0) decoder->state = CHUNK_DATA_CR;
            continue;
        }
        if (decoder->state == CHUNK_DATA_CR) {
            uint8_t c = data[offset++];
            if (c == '\r') decoder->state = CHUNK_DATA_LF;
            else if (c == '\n') decoder->state = CHUNK_SIZE;
            else {
                set_error(error, error_size, "Missing chunk data terminator");
                if (consumed != NULL) *consumed = offset;
                return HTTP_ERR_PROTOCOL;
            }
            continue;
        }
        if (decoder->state == CHUNK_DATA_LF) {
            if (data[offset++] != '\n') {
                set_error(error, error_size, "Missing chunk data LF");
                if (consumed != NULL) *consumed = offset;
                return HTTP_ERR_PROTOCOL;
            }
            decoder->state = CHUNK_SIZE;
            continue;
        }
        set_error(error, error_size, "Invalid chunk decoder state");
        return HTTP_ERR_PROTOCOL;
    }
    if (consumed != NULL) *consumed = offset;
    return HTTP_INCOMPLETE;
}

/* RFC 3986 dot-segment removal, preserving empty path segments. */
static void remove_last_segment(char *output) {
    char *slash = strrchr(output, '/');
    if (slash != NULL) *slash = '\0';
    else output[0] = '\0';
}

static int normalize_url_path(const char *path, char *out, size_t out_size) {
    char input[HTTP_URL_PATH_CAP];
    char output[HTTP_URL_PATH_CAP];
    char suffix[HTTP_URL_PATH_CAP];
    size_t input_length;
    size_t path_length;
    size_t suffix_length = 0;
    size_t output_length = 0;
    size_t i;
    if (path == NULL || out == NULL || out_size == 0 || path[0] != '/') return HTTP_ERR_INVALID;
    input_length = strlen(path);
    if (input_length >= sizeof(input)) return HTTP_ERR_OVERFLOW;
    path_length = input_length;
    for (i = 0; i < input_length; ++i) {
        if (path[i] == '?' || path[i] == '#') {
            path_length = i;
            suffix_length = input_length - i;
            memcpy(suffix, path + i, suffix_length + 1);
            break;
        }
    }
    if (path_length >= sizeof(input)) return HTTP_ERR_OVERFLOW;
    memcpy(input, path, path_length);
    input[path_length] = '\0';
    output[0] = '\0';
    while (input[0] != '\0') {
        if (strncmp(input, "../", 3) == 0) {
            memmove(input, input + 3, strlen(input + 3) + 1);
        } else if (strncmp(input, "./", 2) == 0) {
            memmove(input, input + 2, strlen(input + 2) + 1);
        } else if (strncmp(input, "/./", 3) == 0) {
            memmove(input + 1, input + 3, strlen(input + 3) + 1);
        } else if (strcmp(input, "/.") == 0) {
            input[1] = '\0';
        } else if (strncmp(input, "/../", 4) == 0) {
            memmove(input + 1, input + 4, strlen(input + 4) + 1);
            remove_last_segment(output);
            output_length = strlen(output);
        } else if (strcmp(input, "/..") == 0) {
            input[1] = '\0';
            remove_last_segment(output);
            output_length = strlen(output);
        } else if (strcmp(input, ".") == 0 || strcmp(input, "..") == 0) {
            input[0] = '\0';
        } else {
            const char *slash;
            size_t segment_length;
            if (input[0] == '/') slash = strchr(input + 1, '/');
            else slash = strchr(input, '/');
            segment_length = slash != NULL ? (size_t)(slash - input) : strlen(input);
            if (segment_length == 0 || output_length + segment_length + 1 > sizeof(output)) {
                return HTTP_ERR_PROTOCOL;
            }
            memcpy(output + output_length, input, segment_length);
            output_length += segment_length;
            output[output_length] = '\0';
            memmove(input, input + segment_length, strlen(input + segment_length) + 1);
        }
    }
    if (output_length + suffix_length + 1 > out_size) return HTTP_ERR_OVERFLOW;
    memcpy(out, output, output_length);
    if (suffix_length > 0) memcpy(out + output_length, suffix, suffix_length);
    out[output_length + suffix_length] = '\0';
    return HTTP_OK;
}

int http_redirect_url(const char *base_url, const char *location,
                      char *out, size_t out_size, char *error, size_t error_size) {
    HttpUrl base;
    HttpUrl absolute;
    const char *p;
    int written;
    if (error != NULL && error_size > 0) error[0] = '\0';
    if (out == NULL || out_size == 0 || location == NULL || location[0] == '\0') {
        set_error(error, error_size, "Empty redirect location");
        return HTTP_ERR_INVALID;
    }
    for (p = location; *p != '\0'; ++p) {
        if (!url_char_valid(*p)) {
            set_error(error, error_size, "Redirect contains a control character");
            return HTTP_ERR_INVALID;
        }
    }
    if (http_url_parse(base_url, &base, error, error_size) != HTTP_OK) return HTTP_ERR_INVALID;
    if ((strlen(location) >= 7 && ascii_equal_ci(location[0], 'h') &&
         ascii_equal_ci(location[1], 't') && ascii_equal_ci(location[2], 't') &&
         ascii_equal_ci(location[3], 'p') && ascii_equal_ci(location[4], ':')) ||
        (strlen(location) >= 8 && ascii_equal_ci(location[0], 'h') &&
         ascii_equal_ci(location[1], 't') && ascii_equal_ci(location[2], 't') &&
         ascii_equal_ci(location[3], 'p') && ascii_equal_ci(location[4], 's'))) {
        if (http_url_parse(location, &absolute, error, error_size) != HTTP_OK) {
            return HTTP_ERR_INVALID;
        }
        written = snprintf(out, out_size, "%s", location);
    } else if (location[0] == '/' && location[1] == '/') {
        written = snprintf(out, out_size, "http:%s", location);
        if (written >= 0 && (size_t)written < out_size) {
            if (http_url_parse(out, &absolute, error, error_size) != HTTP_OK) return HTTP_ERR_INVALID;
        }
    } else {
        char authority[HTTP_URL_HOST_CAP + 8];
        char directory[HTTP_URL_PATH_CAP];
        const char *query;
        const char *slash;
        size_t directory_length;
        if (base.port == 80) snprintf(authority, sizeof(authority), "%s", base.host);
        else snprintf(authority, sizeof(authority), "%s:%u", base.host, (unsigned)base.port);
        if (location[0] == '/') {
            written = snprintf(out, out_size, "http://%s%s", authority, location);
        } else if (location[0] == '#') {
            written = snprintf(out, out_size, "http://%s%s%s", authority, base.path, location);
        } else if (location[0] == '?') {
            query = strchr(base.path, '?');
            directory_length = query != NULL ? (size_t)(query - base.path) : strlen(base.path);
            if (directory_length >= sizeof(directory)) return HTTP_ERR_OVERFLOW;
            memcpy(directory, base.path, directory_length);
            directory[directory_length] = '\0';
            written = snprintf(out, out_size, "http://%s%s%s", authority, directory, location);
        } else {
            const char *path_end;
            query = strchr(base.path, '?');
            path_end = query != NULL ? query : base.path + strlen(base.path);
            slash = NULL;
            for (p = base.path; p < path_end; ++p) {
                if (*p == '/') slash = p;
            }
            if (slash == NULL) {
                directory[0] = '/';
                directory[1] = '\0';
            } else {
                directory_length = (size_t)(slash - base.path) + 1;
                if (directory_length >= sizeof(directory)) return HTTP_ERR_OVERFLOW;
                memcpy(directory, base.path, directory_length);
                directory[directory_length] = '\0';
            }
            written = snprintf(out, out_size, "http://%s%s%s", authority, directory, location);
        }
    }
    if (written < 0 || (size_t)written >= out_size) {
        set_error(error, error_size, "Redirect URL is too long");
        return HTTP_ERR_OVERFLOW;
    }
    {
        HttpUrl normalized;
        char normalized_path[HTTP_URL_PATH_CAP];
        int normalize_rc;
        if (http_url_parse(out, &normalized, error, error_size) != HTTP_OK) {
            return HTTP_ERR_INVALID;
        }
        normalize_rc = normalize_url_path(normalized.path, normalized_path, sizeof(normalized_path));
        if (normalize_rc != HTTP_OK) return normalize_rc;
        if (normalized.port == 80) {
            written = snprintf(out, out_size, "http://%s%s", normalized.host, normalized_path);
        } else {
            written = snprintf(out, out_size, "http://%s:%u%s", normalized.host,
                               (unsigned)normalized.port, normalized_path);
        }
        if (written < 0 || (size_t)written >= out_size) {
            set_error(error, error_size, "Normalized redirect URL is too long");
            return HTTP_ERR_OVERFLOW;
        }
    }
    return HTTP_OK;
}

const char *http_error_string(int error) {
    switch (error) {
        case HTTP_OK: return "ok";
        case HTTP_INCOMPLETE: return "incomplete";
        case HTTP_ERR_INVALID: return "invalid argument or URL";
        case HTTP_ERR_OVERFLOW: return "buffer overflow";
        case HTTP_ERR_SINK: return "body sink failed";
        case HTTP_ERR_PROTOCOL: return "HTTP protocol error";
        default: return "network or HTTP error";
    }
}
