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
#ifndef DSIFIN_HTTP_PARSER_H
#define DSIFIN_HTTP_PARSER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HTTP_URL_HOST_CAP 128
#define HTTP_URL_PATH_CAP 512
#define HTTP_LOCATION_CAP 512
#define HTTP_CONTENT_LENGTH_UNKNOWN ((size_t)-1)

/* All functions return HTTP_OK, HTTP_INCOMPLETE, or a negative HTTP error. */
#define HTTP_OK 0
#define HTTP_INCOMPLETE 1
#define HTTP_ERR_INVALID -1
#define HTTP_ERR_OVERFLOW -2
#define HTTP_ERR_SINK -3
#define HTTP_ERR_PROTOCOL -4

typedef struct {
    char host[HTTP_URL_HOST_CAP];
    uint16_t port;
    char path[HTTP_URL_PATH_CAP];
} HttpUrl;

typedef struct {
    int status;
    bool chunked;
    bool close;
    size_t content_length;
    char location[HTTP_LOCATION_CAP];
    size_t header_size;
} HttpHeader;

typedef int (*HttpBodySink)(void *context, const uint8_t *data, size_t length);

typedef struct {
    int state;
    uint32_t remaining;
    char line[80];
    size_t line_length;
} HttpChunkDecoder;

int http_url_parse(const char *url, HttpUrl *out, char *error, size_t error_size);
int http_header_parse(const char *data, size_t length, HttpHeader *out,
                      char *error, size_t error_size);
void http_chunk_decoder_init(HttpChunkDecoder *decoder);
int http_chunk_decoder_write(HttpChunkDecoder *decoder,
                             const uint8_t *data, size_t length,
                             HttpBodySink sink, void *sink_context,
                             size_t *consumed, bool *complete,
                             char *error, size_t error_size);
int http_redirect_url(const char *base_url, const char *location,
                      char *out, size_t out_size, char *error, size_t error_size);
const char *http_error_string(int error);

#endif
