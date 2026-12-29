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
#ifndef DSIFIN_HTTP_CLIENT_H
#define DSIFIN_HTTP_CLIENT_H

#include "http_parser.h"

#include <stddef.h>

typedef struct {
    int status;
    size_t body_length;
    bool truncated;
    char final_url[HTTP_URL_PATH_CAP + HTTP_URL_HOST_CAP + 8];
} HttpResult;

/* The caller must initialize dswifi before calling this function. */
int http_request_to_buffer(const char *url, const char *method,
                           const char *access_token, const char *content_type,
                           const char *request_body, char *response_body,
                           size_t response_capacity, HttpResult *result,
                           char *error, size_t error_size);

/* Streaming variant for media work. The sink receives decoded body bytes. */
int http_request_stream(const char *url, const char *method,
                        const char *access_token, const char *content_type,
                        const char *request_body, HttpBodySink sink,
                        void *sink_context, HttpResult *result,
                        char *error, size_t error_size);

#endif
