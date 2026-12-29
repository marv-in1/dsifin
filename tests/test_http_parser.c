/*
 * DSiFin - Jellyfin client for Nintendo DSi
 * Copyright (C) 2026 DSiFin contributors
 * licensed under the GNU GPL v3; see COPYING.
 */
#include "http_parser.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "CHECK failed at line %d: %s\n", __LINE__, #condition); \
        return 1; \
    } \
} while (0)

typedef struct {
    char data[256];
    size_t length;
} Capture;

static int capture_sink(void *context, const uint8_t *data, size_t length) {
    Capture *capture = (Capture *)context;
    if (capture->length + length >= sizeof(capture->data)) return -1;
    memcpy(capture->data + capture->length, data, length);
    capture->length += length;
    capture->data[capture->length] = '\0';
    return 0;
}

static int test_urls(void) {
    HttpUrl url;
    char error[128];
    char redirect[512];
    CHECK(http_url_parse("http://192.168.1.20:8096/Items?parentId=abc", &url, error, sizeof(error)) == HTTP_OK);
    CHECK(strcmp(url.host, "192.168.1.20") == 0);
    CHECK(url.port == 8096);
    CHECK(strcmp(url.path, "/Items?parentId=abc") == 0);
    CHECK(http_url_parse("http://example.com?x=1", &url, error, sizeof(error)) == HTTP_OK);
    CHECK(strcmp(url.path, "/?x=1") == 0);
    CHECK(http_url_parse("https://example.com/x", &url, error, sizeof(error)) == HTTP_ERR_INVALID);
    CHECK(http_redirect_url("http://example.com:8080/a/b?old=1", "next",
                            redirect, sizeof(redirect), error, sizeof(error)) == HTTP_OK);
    CHECK(strcmp(redirect, "http://example.com:8080/a/next") == 0);
    CHECK(http_redirect_url("http://example.com/a/b", "/next",
                            redirect, sizeof(redirect), error, sizeof(error)) == HTTP_OK);
    CHECK(strcmp(redirect, "http://example.com/next") == 0);
    CHECK(http_redirect_url("http://example.com/a/b?old=1", "?new=1",
                            redirect, sizeof(redirect), error, sizeof(error)) == HTTP_OK);
    CHECK(strcmp(redirect, "http://example.com/a/b?new=1") == 0);
    CHECK(http_redirect_url("http://example.com/a/b/c?old=1", "../next",
                            redirect, sizeof(redirect), error, sizeof(error)) == HTTP_OK);
    CHECK(strcmp(redirect, "http://example.com/a/next") == 0);
    CHECK(http_redirect_url("http://example.com/a/b/c", "../../next",
                            redirect, sizeof(redirect), error, sizeof(error)) == HTTP_OK);
    CHECK(strcmp(redirect, "http://example.com/next") == 0);
    CHECK(http_redirect_url("http://example.com/a/b/c", "./next? x=1",
                            redirect, sizeof(redirect), error, sizeof(error)) == HTTP_ERR_INVALID);
    CHECK(http_redirect_url("http://example.com/a/b/c", "./next?x=1",
                            redirect, sizeof(redirect), error, sizeof(error)) == HTTP_OK);
    CHECK(strcmp(redirect, "http://example.com/a/b/next?x=1") == 0);
    CHECK(http_redirect_url("http://example.com/a/b?old=1", "#fragment",
                            redirect, sizeof(redirect), error, sizeof(error)) == HTTP_OK);
    CHECK(strcmp(redirect, "http://example.com/a/b?old=1") == 0);
    CHECK(http_redirect_url("http://example.com/a", "http://other/a/../b",
                            redirect, sizeof(redirect), error, sizeof(error)) == HTTP_OK);
    CHECK(strcmp(redirect, "http://other/b") == 0);
    CHECK(http_redirect_url("http://example.com/a/b", "/a//b",
                            redirect, sizeof(redirect), error, sizeof(error)) == HTTP_OK);
    CHECK(strcmp(redirect, "http://example.com/a//b") == 0);
    CHECK(http_redirect_url("http://example.com/a/b", "/a//../b",
                            redirect, sizeof(redirect), error, sizeof(error)) == HTTP_OK);
    CHECK(strcmp(redirect, "http://example.com/a/b") == 0);
    CHECK(http_redirect_url("http://example.com/a", "http://other(x",
                            redirect, sizeof(redirect), error, sizeof(error)) == HTTP_ERR_INVALID);
    return 0;
}

static int test_headers(void) {
    const char *raw = "HTTP/1.1 302 Found\r\n"
                      "Location: /next\r\n"
                      "Transfer-Encoding: chunked\r\n"
                      "Connection: close\r\n\r\n";
    HttpHeader header;
    char error[128];
    CHECK(http_header_parse(raw, strlen(raw), &header, error, sizeof(error)) == HTTP_OK);
    CHECK(header.status == 302);
    CHECK(header.chunked);
    CHECK(header.close);
    CHECK(strcmp(header.location, "/next") == 0);
    CHECK(header.header_size == strlen(raw));
    CHECK(http_header_parse(raw, 20, &header, error, sizeof(error)) == HTTP_INCOMPLETE);
    {
        const char *bad_status = "HTTP/1.1 000 Bad\r\n\r\n";
        CHECK(http_header_parse(bad_status, strlen(bad_status), &header, error, sizeof(error)) == HTTP_ERR_PROTOCOL);
    }
    return 0;
}

static int test_chunks(void) {
    const char *raw = "4\r\nWiki\r\n5;foo=bar\r\npedia\r\n0\r\nX-T: y\r\n\r\n";
    HttpChunkDecoder decoder;
    Capture capture = {{0}, 0};
    size_t consumed = 0;
    bool complete = false;
    char error[128];
    size_t i;
    http_chunk_decoder_init(&decoder);
    for (i = 0; i < strlen(raw) && !complete; ++i) {
        int rc = http_chunk_decoder_write(&decoder, (const uint8_t *)raw + i, 1,
                                          capture_sink, &capture, &consumed, &complete,
                                          error, sizeof(error));
        CHECK(rc == HTTP_OK || rc == HTTP_INCOMPLETE);
        CHECK(consumed == 1);
    }
    CHECK(complete);
    CHECK(capture.length == 9);
    CHECK(strcmp(capture.data, "Wikipedia") == 0);
    return 0;
}

int main(void) {
    CHECK(test_urls() == 0);
    CHECK(test_headers() == 0);
    CHECK(test_chunks() == 0);
    puts("http_parser: all tests passed");
    return 0;
}
