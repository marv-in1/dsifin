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
#include "http_client.h"
#include "dsifin_config.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>

#define CLIENT_ERROR_NETWORK -20
#define CLIENT_ERROR_REDIRECT -21
#define CLIENT_ERROR_REQUEST -22

/* Single-threaded homebrew client: fixed workspaces avoid large stack use. */
static char s_request[1536];
static uint8_t s_header[DSIFIN_HTTP_HEADER_CAP + 256];

static void set_error(char *error, size_t error_size, const char *message) {
    if (error != NULL && error_size > 0) snprintf(error, error_size, "%s", message);
}

static void set_errorf(char *error, size_t error_size, const char *prefix, int value) {
    if (error != NULL && error_size > 0) {
        snprintf(error, error_size, "%s (%d)", prefix, value);
    }
}

static bool method_valid(const char *method) {
    const unsigned char *p = (const unsigned char *)method;
    if (p == NULL || *p == '\0') return false;
    while (*p != '\0') {
        unsigned char c = *p++;
        if (c <= 0x20 || c >= 0x7F || strchr("()<>@,;:\"/[]?={}\\", c) != NULL) return false;
    }
    return true;
}

static bool header_value_valid(const char *value, bool token) {
    const unsigned char *p = (const unsigned char *)value;
    if (p == NULL) return false;
    while (*p != '\0') {
        unsigned char c = *p++;
        if ((c < 0x20 && c != '\t') || c > 0x7E) return false;
        if (token && (c <= 0x20 || c == '"' || c == '\\')) return false;
    }
    return true;
}

static bool host_equal_ci(const char *a, const char *b) {
    while (*a != '\0' && *b != '\0') {
        char ca = *a++;
        char cb = *b++;
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
        if (ca != cb) return false;
    }
    return *a == *b;
}

static bool same_origin(const HttpUrl *a, const HttpUrl *b) {
    return a->port == b->port && host_equal_ci(a->host, b->host);
}

static int send_all(int fd, const void *data, size_t length,
                    char *error, size_t error_size) {
    const uint8_t *p = (const uint8_t *)data;
    while (length > 0) {
        int sent = (int)send(fd, p, length, 0);
        if (sent <= 0) {
            set_errorf(error, error_size, "TCP send failed", errno);
            return CLIENT_ERROR_NETWORK;
        }
        p += sent;
        length -= (size_t)sent;
    }
    return HTTP_OK;
}

static int open_connection(const HttpUrl *url, char *error, size_t error_size) {
    int fd;
    struct sockaddr_in address;
    struct hostent *host = NULL;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(url->port);
    address.sin_addr.s_addr = inet_addr(url->host);
    if (address.sin_addr.s_addr == INADDR_NONE) {
        host = gethostbyname(url->host);
        if (host == NULL || host->h_addr_list == NULL || host->h_addr_list[0] == NULL) {
            set_error(error, error_size, "DNS resolution failed");
            return CLIENT_ERROR_NETWORK;
        }
        memcpy(&address.sin_addr, host->h_addr_list[0], sizeof(address.sin_addr));
    }
    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        set_errorf(error, error_size, "socket failed", errno);
        return CLIENT_ERROR_NETWORK;
    }
#ifdef SO_RCVTIMEO
    /* dswifi releases differ in timeout support; failure is non-fatal. */
    {
        struct timeval timeout;
        timeout.tv_sec = 15;
        timeout.tv_usec = 0;
        (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    }
#endif
    if (connect(fd, (struct sockaddr *)&address, sizeof(address)) != 0) {
        int saved_errno = errno;
        closesocket(fd);
        set_errorf(error, error_size, "TCP connect failed", saved_errno);
        return CLIENT_ERROR_NETWORK;
    }
    return fd;
}

typedef struct {
    HttpBodySink downstream;
    void *downstream_context;
    size_t *count;
} CountingSink;

static int counting_sink(void *context, const uint8_t *data, size_t length) {
    CountingSink *sink = (CountingSink *)context;
    if (sink->downstream != NULL && sink->downstream(sink->downstream_context, data, length) != 0) {
        return -1;
    }
    *sink->count += length;
    return 0;
}

typedef struct {
    char *data;
    size_t capacity;
    size_t length;
    bool truncated;
} BufferSink;

static int buffer_sink(void *context, const uint8_t *data, size_t length) {
    BufferSink *sink = (BufferSink *)context;
    if (sink->capacity == 0 || length > sink->capacity - 1 - sink->length) {
        sink->truncated = true;
        return -1;
    }
    memcpy(sink->data + sink->length, data, length);
    sink->length += length;
    return 0;
}

static int is_redirect(int status) {
    return status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
}

static int receive_header(int fd, HttpHeader *header,
                          size_t *body_offset, size_t *body_length,
                          char *error, size_t error_size) {
    size_t used = 0;
    for (;;) {
        int rc = http_header_parse((const char *)s_header, used, header, error, error_size);
        if (rc == HTTP_OK) {
            *body_offset = header->header_size;
            *body_length = used - header->header_size;
            return HTTP_OK;
        }
        if (rc != HTTP_INCOMPLETE) return rc;
        if (used == sizeof(s_header)) {
            set_error(error, error_size, "HTTP response headers are too large");
            return HTTP_ERR_OVERFLOW;
        }
        {
            size_t available = sizeof(s_header) - used;
            int received = (int)recv(fd, s_header + used, available, 0);
            if (received <= 0) {
                set_errorf(error, error_size, "Failed while reading HTTP headers", errno);
                return CLIENT_ERROR_NETWORK;
            }
            used += (size_t)received;
        }
    }
}

static int feed_identity_body(int fd, HttpBodySink sink, void *sink_context,
                              const uint8_t *initial, size_t initial_length,
                              const HttpHeader *header, size_t *body_count,
                              char *error, size_t error_size) {
    size_t remaining = header->content_length;
    bool limited = header->content_length != HTTP_CONTENT_LENGTH_UNKNOWN;
    uint8_t buffer[256];
    if (limited && initial_length > remaining) {
        set_error(error, error_size, "HTTP body exceeds Content-Length");
        return HTTP_ERR_PROTOCOL;
    }
    if (initial_length > 0) {
        if (sink != NULL && sink(sink_context, initial, initial_length) != 0) {
            set_error(error, error_size, "HTTP body sink failed");
            return HTTP_ERR_SINK;
        }
        *body_count += initial_length;
        if (limited) remaining -= initial_length;
    }
    while (!limited || remaining > 0) {
        size_t wanted = sizeof(buffer);
        int received;
        if (limited && remaining < wanted) wanted = remaining;
        received = (int)recv(fd, buffer, wanted, 0);
        if (received < 0) {
            set_errorf(error, error_size, "TCP receive failed", errno);
            return CLIENT_ERROR_NETWORK;
        }
        if (received == 0) {
            if (limited && remaining != 0) {
                set_error(error, error_size, "Connection closed before Content-Length");
                return HTTP_ERR_PROTOCOL;
            }
            break;
        }
        if (sink != NULL && sink(sink_context, buffer, (size_t)received) != 0) {
            set_error(error, error_size, "HTTP body sink failed");
            return HTTP_ERR_SINK;
        }
        *body_count += (size_t)received;
        if (limited) remaining -= (size_t)received;
    }
    return HTTP_OK;
}

static int feed_chunked_body(int fd, HttpBodySink sink, void *sink_context,
                             const uint8_t *initial, size_t initial_length,
                             size_t *body_count, char *error, size_t error_size) {
    HttpChunkDecoder decoder;
    CountingSink counting;
    uint8_t buffer[256];
    size_t consumed = 0;
    bool complete = false;
    int rc;
    http_chunk_decoder_init(&decoder);
    counting.downstream = sink;
    counting.downstream_context = sink_context;
    counting.count = body_count;
    rc = http_chunk_decoder_write(&decoder, initial, initial_length,
                                  counting_sink, &counting, &consumed, &complete,
                                  error, error_size);
    if (rc != HTTP_OK && rc != HTTP_INCOMPLETE) return rc;
    while (!complete) {
        int received = (int)recv(fd, buffer, sizeof(buffer), 0);
        if (received < 0) {
            set_errorf(error, error_size, "TCP receive failed", errno);
            return CLIENT_ERROR_NETWORK;
        }
        if (received == 0) {
            set_error(error, error_size, "Connection closed during chunked body");
            return HTTP_ERR_PROTOCOL;
        }
        rc = http_chunk_decoder_write(&decoder, buffer, (size_t)received,
                                      counting_sink, &counting, &consumed, &complete,
                                      error, error_size);
        if (rc != HTTP_OK && rc != HTTP_INCOMPLETE) return rc;
    }
    return HTTP_OK;
}

int http_request_stream(const char *url, const char *method,
                        const char *access_token, const char *content_type,
                        const char *request_body, HttpBodySink sink,
                        void *sink_context, HttpResult *result,
                        char *error, size_t error_size) {
    char current_url[HTTP_URL_PATH_CAP + HTTP_URL_HOST_CAP + 8];
    const char *current_method = method;
    const char *current_body = request_body;
    const char *current_content_type = content_type;
    const char *current_token = access_token;
    unsigned redirect_count = 0;
    size_t body_count = 0;
    if (error != NULL && error_size > 0) error[0] = '\0';
    if (result != NULL) memset(result, 0, sizeof(*result));
    if (url == NULL || result == NULL || !method_valid(method) ||
        (request_body != NULL && content_type == NULL) ||
        (access_token != NULL && !header_value_valid(access_token, true)) ||
        (content_type != NULL && !header_value_valid(content_type, false))) {
        set_error(error, error_size, "Invalid HTTP request argument or header value");
        return HTTP_ERR_INVALID;
    }
    if (strlen(url) >= sizeof(current_url)) {
        set_error(error, error_size, "Request URL is too long");
        return HTTP_ERR_OVERFLOW;
    }
    strcpy(current_url, url);
    for (;;) {
        HttpUrl parsed;
        HttpHeader header;
        char host_header[HTTP_URL_HOST_CAP + 8];
        char auth_header[384];
        char content_header[160];
        const char *body = current_body != NULL ? current_body : "";
        size_t body_length = strlen(body);
        int fd;
        int rc;
        int request_length;
        int host_length;
        int auth_length;
        int content_length;
        size_t body_offset = 0;
        size_t initial_length = 0;
        if (http_url_parse(current_url, &parsed, error, error_size) != HTTP_OK) {
            return HTTP_ERR_INVALID;
        }
        if (parsed.port == 80) host_length = snprintf(host_header, sizeof(host_header), "%s", parsed.host);
        else host_length = snprintf(host_header, sizeof(host_header), "%s:%u", parsed.host, (unsigned)parsed.port);
        if (host_length < 0 || (size_t)host_length >= sizeof(host_header)) {
            set_error(error, error_size, "HTTP Host header is too long");
            return HTTP_ERR_OVERFLOW;
        }
        if (current_token != NULL && current_token[0] != '\0') {
            auth_length = snprintf(auth_header, sizeof(auth_header),
                "Authorization: MediaBrowser Client=\"DSiFin\", Device=\"Nintendo DSi\", "
                "DeviceId=\"" DSIFIN_DEVICE_ID "\", Version=\"" DSIFIN_VERSION "\", Token=\"%s\"\r\n",
                current_token);
        } else {
            auth_length = 0;
            auth_header[0] = '\0';
        }
        if (auth_length < 0 || (size_t)auth_length >= sizeof(auth_header)) {
            set_error(error, error_size, "Authorization header is too long");
            return HTTP_ERR_OVERFLOW;
        }
        if (current_content_type != NULL) {
            content_length = snprintf(content_header, sizeof(content_header), "Content-Type: %s\r\n", current_content_type);
        } else {
            content_length = 0;
            content_header[0] = '\0';
        }
        if (content_length < 0 || (size_t)content_length >= sizeof(content_header)) {
            set_error(error, error_size, "Content-Type header is too long");
            return HTTP_ERR_OVERFLOW;
        }
        request_length = snprintf(s_request, sizeof(s_request),
            "%s %s HTTP/1.1\r\n"
            "Host: %s\r\n"
            "User-Agent: DSiFin/%s\r\n"
            "Accept: */*\r\n"
            "Connection: close\r\n"
            "%s%s"
            "Content-Length: %lu\r\n"
            "\r\n",
            current_method, parsed.path, host_header, DSIFIN_VERSION,
            auth_header, content_header, (unsigned long)body_length);
        if (request_length < 0 || (size_t)request_length >= sizeof(s_request)) {
            set_error(error, error_size, "HTTP request headers are too large");
            return HTTP_ERR_OVERFLOW;
        }
        fd = open_connection(&parsed, error, error_size);
        if (fd < 0) return fd;
        rc = send_all(fd, s_request, (size_t)request_length, error, error_size);
        if (rc == HTTP_OK && body_length > 0) {
            rc = send_all(fd, body, body_length, error, error_size);
        }
        if (rc != HTTP_OK) {
            closesocket(fd);
            return rc;
        }
        rc = receive_header(fd, &header, &body_offset, &initial_length, error, error_size);
        if (rc != HTTP_OK) {
            closesocket(fd);
            return rc;
        }
        result->status = header.status;
        if (is_redirect(header.status) && header.location[0] != '\0') {
            char next_url[sizeof(current_url)];
            HttpUrl next_parsed;
            closesocket(fd);
            if (++redirect_count > DSIFIN_MAX_REDIRECTS) {
                set_error(error, error_size, "Too many HTTP redirects");
                return CLIENT_ERROR_REDIRECT;
            }
            rc = http_redirect_url(current_url, header.location, next_url,
                                   sizeof(next_url), error, error_size);
            if (rc != HTTP_OK) return rc;
            if (http_url_parse(next_url, &next_parsed, error, error_size) != HTTP_OK) {
                return HTTP_ERR_INVALID;
            }
            {
                bool becomes_get = header.status == 303 ||
                    ((header.status == 301 || header.status == 302) &&
                     strcmp(current_method, "POST") == 0);
                if (!same_origin(&parsed, &next_parsed)) {
                    current_token = NULL;
                    /* Do not disclose a non-empty body on an unsafe cross-origin redirect. */
                    if (body_length > 0 && current_body != NULL && !becomes_get &&
                        strcmp(current_method, "GET") != 0 && strcmp(current_method, "HEAD") != 0) {
                        set_error(error, error_size,
                                  "Refused cross-origin redirect with a request body");
                        return CLIENT_ERROR_REDIRECT;
                    }
                    current_body = NULL;
                    current_content_type = NULL;
                }
                /* RFC 7231: 303 and common 301/302 POST redirects become GET. */
                if (becomes_get) {
                    if (strcmp(current_method, "HEAD") != 0) current_method = "GET";
                    current_body = NULL;
                    current_content_type = NULL;
                }
            }
            strcpy(current_url, next_url);
            body_count = 0;
            continue;
        }
        if (header.chunked) {
            rc = feed_chunked_body(fd, sink, sink_context,
                                   s_header + body_offset, initial_length,
                                   &body_count, error, error_size);
        } else {
            rc = feed_identity_body(fd, sink, sink_context,
                                    s_header + body_offset, initial_length,
                                    &header, &body_count, error, error_size);
        }
        closesocket(fd);
        if (rc != HTTP_OK) return rc;
        snprintf(result->final_url, sizeof(result->final_url), "%s", current_url);
        result->body_length = body_count;
        return HTTP_OK;
    }
}

int http_request_to_buffer(const char *url, const char *method,
                           const char *access_token, const char *content_type,
                           const char *request_body, char *response_body,
                           size_t response_capacity, HttpResult *result,
                           char *error, size_t error_size) {
    BufferSink buffer;
    int rc;
    if (response_body == NULL || response_capacity == 0) {
        set_error(error, error_size, "Missing response buffer");
        return HTTP_ERR_INVALID;
    }
    buffer.data = response_body;
    buffer.capacity = response_capacity;
    buffer.length = 0;
    buffer.truncated = false;
    response_body[0] = '\0';
    rc = http_request_stream(url, method, access_token, content_type, request_body,
                             buffer_sink, &buffer, result, error, error_size);
    response_body[buffer.length] = '\0';
    if (buffer.truncated) {
        if (result != NULL) result->truncated = true;
        set_error(error, error_size, "HTTP response body exceeds buffer");
        return HTTP_ERR_OVERFLOW;
    }
    return rc;
}
