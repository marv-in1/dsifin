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
#include "json.h"

#include <limits.h>
#include <string.h>

#define JSON_MAX_DEPTH 32

static const char *skip_ws(const char *p, const char *end) {
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) {
        ++p;
    }
    return p;
}

/* Scan a string and return its unescaped source span (without quotes). */
static bool scan_string(const char **cursor, const char *end,
                        const char **start, size_t *length) {
    const char *p = *cursor;
    const char *s;
    if (p >= end || *p != '"') return false;
    s = ++p;
    while (p < end) {
        unsigned char c = (unsigned char)*p;
        if (c == '"') {
            *start = s;
            *length = (size_t)(p - s);
            *cursor = p + 1;
            return true;
        }
        if (c < 0x20) return false;
        if (c == '\\') {
            ++p;
            if (p >= end) return false;
            if (*p == 'u') {
                int i;
                for (i = 0; i < 4; ++i) {
                    ++p;
                    if (p >= end) return false;
                    char h = *p;
                    if (!((h >= '0' && h <= '9') || (h >= 'a' && h <= 'f') ||
                          (h >= 'A' && h <= 'F'))) return false;
                }
            } else if (*p != '"' && *p != '\\' && *p != '/' && *p != 'b' &&
                       *p != 'f' && *p != 'n' && *p != 'r' && *p != 't') {
                return false;
            }
        }
        ++p;
    }
    return false;
}

static const char *skip_value(const char *p, const char *end, unsigned depth);

static const char *skip_object(const char *p, const char *end, unsigned depth) {
    if (depth > JSON_MAX_DEPTH || p >= end || *p != '{') return NULL;
    p = skip_ws(p + 1, end);
    if (p < end && *p == '}') return p + 1;
    while (p < end) {
        const char *key;
        size_t key_len;
        if (!scan_string(&p, end, &key, &key_len)) return NULL;
        (void)key;
        (void)key_len;
        p = skip_ws(p, end);
        if (p >= end || *p != ':') return NULL;
        p = skip_ws(p + 1, end);
        p = skip_value(p, end, depth + 1);
        if (p == NULL) return NULL;
        p = skip_ws(p, end);
        if (p < end && *p == ',') {
            p = skip_ws(p + 1, end);
            continue;
        }
        if (p < end && *p == '}') return p + 1;
        return NULL;
    }
    return NULL;
}

static const char *skip_array(const char *p, const char *end, unsigned depth) {
    if (depth > JSON_MAX_DEPTH || p >= end || *p != '[') return NULL;
    p = skip_ws(p + 1, end);
    if (p < end && *p == ']') return p + 1;
    while (p < end) {
        p = skip_value(p, end, depth + 1);
        if (p == NULL) return NULL;
        p = skip_ws(p, end);
        if (p < end && *p == ',') {
            p = skip_ws(p + 1, end);
            continue;
        }
        if (p < end && *p == ']') return p + 1;
        return NULL;
    }
    return NULL;
}

static bool value_delimiter(const char *p, const char *end) {
    if (p == end) return true;
    return *p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' ||
           *p == ',' || *p == ']' || *p == '}';
}

static const char *skip_number(const char *p, const char *end) {
    if (p < end && *p == '-') ++p;
    if (p >= end) return NULL;
    if (*p == '0') {
        ++p;
    } else {
        if (*p < '1' || *p > '9') return NULL;
        while (p < end && *p >= '0' && *p <= '9') ++p;
    }
    if (p < end && *p == '.') {
        ++p;
        if (p >= end || *p < '0' || *p > '9') return NULL;
        while (p < end && *p >= '0' && *p <= '9') ++p;
    }
    if (p < end && (*p == 'e' || *p == 'E')) {
        ++p;
        if (p < end && (*p == '+' || *p == '-')) ++p;
        if (p >= end || *p < '0' || *p > '9') return NULL;
        while (p < end && *p >= '0' && *p <= '9') ++p;
    }
    return value_delimiter(p, end) ? p : NULL;
}

static const char *skip_value(const char *p, const char *end, unsigned depth) {
    const char *start;
    size_t length;
    if (depth > JSON_MAX_DEPTH) return NULL;
    p = skip_ws(p, end);
    if (p >= end) return NULL;
    if (*p == '{') return skip_object(p, end, depth);
    if (*p == '[') return skip_array(p, end, depth);
    if (*p == '"') {
        if (!scan_string(&p, end, &start, &length)) return NULL;
        (void)start;
        (void)length;
        return p;
    }
    if ((size_t)(end - p) >= 4 && memcmp(p, "true", 4) == 0 &&
        value_delimiter(p + 4, end)) return p + 4;
    if ((size_t)(end - p) >= 5 && memcmp(p, "false", 5) == 0 &&
        value_delimiter(p + 5, end)) return p + 5;
    if ((size_t)(end - p) >= 4 && memcmp(p, "null", 4) == 0 &&
        value_delimiter(p + 4, end)) return p + 4;
    return skip_number(p, end);
}

static bool key_equals(const char *key, size_t key_len, const char *wanted);

/* Find a key only in the object pointed to by object_start. */
static bool find_in_object(const char *object_start, const char *end,
                           const char *wanted, JsonSlice *out, unsigned depth,
                           const char **object_end) {
    const char *p;
    JsonSlice found_value;
    bool found = false;
    if (depth > JSON_MAX_DEPTH || object_start >= end || *object_start != '{') {
        return false;
    }
    p = skip_ws(object_start + 1, end);
    if (p < end && *p == '}') return false;
    while (p < end) {
        const char *key;
        size_t key_len;
        const char *value;
        const char *value_end;
        bool matches;
        if (!scan_string(&p, end, &key, &key_len)) return false;
        p = skip_ws(p, end);
        if (p >= end || *p != ':') return false;
        value = skip_ws(p + 1, end);
        value_end = skip_value(value, end, depth + 1);
        if (value_end == NULL) return false;
        matches = key_equals(key, key_len, wanted);
        p = skip_ws(value_end, end);
        if (matches && !found) {
            found = true;
            found_value.data = value;
            found_value.length = (size_t)(value_end - value);
        }
        if (p < end && *p == ',') {
            p = skip_ws(p + 1, end);
            continue;
        }
        if (p < end && *p == '}') {
            if (!found) return false;
            if (object_end != NULL) *object_end = p + 1;
            *out = found_value;
            return true;
        }
        return false;
    }
    return false;
}

bool json_find_key(const char *json, size_t length, const char *key, JsonSlice *out) {
    const char *end;
    const char *start;
    const char *object_end = NULL;
    bool found;
    if (json == NULL || key == NULL || out == NULL || length == 0) return false;
    end = json + length;
    start = skip_ws(json, end);
    found = find_in_object(start, end, key, out, 0, &object_end);
    return found && object_end != NULL && skip_ws(object_end, end) == end;
}

static int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool read_hex4(const char *p, unsigned *value) {
    int i;
    unsigned v = 0;
    for (i = 0; i < 4; ++i) {
        int h = hex_value(p[i]);
        if (h < 0) return false;
        v = (v << 4) | (unsigned)h;
    }
    *value = v;
    return true;
}

static bool append_utf8(char *out, size_t out_size, size_t *used, unsigned code);

static bool key_equals(const char *key, size_t key_len, const char *wanted) {
    size_t key_pos = 0;
    size_t wanted_pos = 0;
    while (key_pos < key_len) {
        unsigned char c = (unsigned char)key[key_pos++];
        if (c == '\\') {
            if (key_pos >= key_len) return false;
            c = (unsigned char)key[key_pos++];
            switch (c) {
                case '"': case '\\': case '/': break;
                case 'b': c = '\b'; break;
                case 'f': c = '\f'; break;
                case 'n': c = '\n'; break;
                case 'r': c = '\r'; break;
                case 't': c = '\t'; break;
                case 'u': {
                    unsigned code;
                    char encoded[5];
                    size_t encoded_length = 0;
                    if (key_len - key_pos < 4 || !read_hex4(key + key_pos, &code)) return false;
                    key_pos += 4;
                    if (code >= 0xD800 && code <= 0xDBFF && key_len - key_pos >= 6 &&
                        key[key_pos] == '\\' && key[key_pos + 1] == 'u') {
                        unsigned low;
                        if (read_hex4(key + key_pos + 2, &low) &&
                            low >= 0xDC00 && low <= 0xDFFF) {
                            code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                            key_pos += 6;
                        }
                    }
                    if (!append_utf8(encoded, sizeof(encoded), &encoded_length, code)) return false;
                    if (strlen(wanted + wanted_pos) < encoded_length ||
                        memcmp(wanted + wanted_pos, encoded, encoded_length) != 0) return false;
                    wanted_pos += encoded_length;
                    continue;
                }
                default: return false;
            }
        }
        if (wanted[wanted_pos] == '\0' || c != (unsigned char)wanted[wanted_pos]) return false;
        ++wanted_pos;
    }
    return wanted[wanted_pos] == '\0';
}

static bool append_byte(char *out, size_t out_size, size_t *used, unsigned char c) {
    if (*used + 1 >= out_size) return false;
    out[(*used)++] = (char)c;
    return true;
}

static bool append_utf8(char *out, size_t out_size, size_t *used, unsigned code) {
    if (code == 0 || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) {
        return false;
    }
    if (code <= 0x7F) return append_byte(out, out_size, used, (unsigned char)code);
    if (code <= 0x7FF) {
        return append_byte(out, out_size, used, (unsigned char)(0xC0 | (code >> 6))) &&
               append_byte(out, out_size, used, (unsigned char)(0x80 | (code & 0x3F)));
    }
    if (code <= 0xFFFF) {
        return append_byte(out, out_size, used, (unsigned char)(0xE0 | (code >> 12))) &&
               append_byte(out, out_size, used, (unsigned char)(0x80 | ((code >> 6) & 0x3F))) &&
               append_byte(out, out_size, used, (unsigned char)(0x80 | (code & 0x3F)));
    }
    return append_byte(out, out_size, used, (unsigned char)(0xF0 | (code >> 18))) &&
           append_byte(out, out_size, used, (unsigned char)(0x80 | ((code >> 12) & 0x3F))) &&
           append_byte(out, out_size, used, (unsigned char)(0x80 | ((code >> 6) & 0x3F))) &&
           append_byte(out, out_size, used, (unsigned char)(0x80 | (code & 0x3F)));
}

bool json_get_string(const char *json, size_t length, const char *key,
                     char *out, size_t out_size) {
    JsonSlice value;
    const char *p;
    const char *end;
    const char *raw;
    size_t raw_len;
    size_t used = 0;
    if (out == NULL || out_size == 0 || !json_find_key(json, length, key, &value)) {
        return false;
    }
    p = value.data;
    end = value.data + value.length;
    if (p >= end || *p != '"' || !scan_string(&p, end, &raw, &raw_len)) return false;
    p = raw;
    end = raw + raw_len;
    while (p < end) {
        unsigned char c = (unsigned char)*p++;
        if (c != '\\') {
            if (!append_byte(out, out_size, &used, c)) return false;
            continue;
        }
        if (p >= end) return false;
        c = (unsigned char)*p++;
        switch (c) {
            case '"': case '\\': case '/':
                if (!append_byte(out, out_size, &used, c)) return false;
                break;
            case 'b': if (!append_byte(out, out_size, &used, '\b')) return false; break;
            case 'f': if (!append_byte(out, out_size, &used, '\f')) return false; break;
            case 'n': if (!append_byte(out, out_size, &used, '\n')) return false; break;
            case 'r': if (!append_byte(out, out_size, &used, '\r')) return false; break;
            case 't': if (!append_byte(out, out_size, &used, '\t')) return false; break;
            case 'u': {
                unsigned code;
                if ((size_t)(end - p) < 4 || !read_hex4(p, &code)) return false;
                p += 4;
                if (code >= 0xD800 && code <= 0xDBFF && (size_t)(end - p) >= 6 &&
                    p[0] == '\\' && p[1] == 'u') {
                    unsigned low;
                    if (read_hex4(p + 2, &low) && low >= 0xDC00 && low <= 0xDFFF) {
                        code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                        p += 6;
                    }
                }
                if (!append_utf8(out, out_size, &used, code)) return false;
                break;
            }
            default: return false;
        }
    }
    out[used] = '\0';
    return true;
}

bool json_get_int(const char *json, size_t length, const char *key, long *out) {
    JsonSlice value;
    const char *p;
    const char *end;
    bool negative = false;
    unsigned long value_out = 0;
    unsigned long limit;
    if (out == NULL || !json_find_key(json, length, key, &value)) return false;
    p = value.data;
    end = p + value.length;
    p = skip_ws(p, end);
    if (p < end && *p == '-') {
        negative = true;
        ++p;
    }
    if (p >= end || *p < '0' || *p > '9') return false;
    limit = negative ? (unsigned long)LONG_MAX + 1UL : (unsigned long)LONG_MAX;
    while (p < end && *p >= '0' && *p <= '9') {
        unsigned digit = (unsigned)(*p - '0');
        if (value_out > (limit - digit) / 10UL) return false;
        value_out = value_out * 10UL + digit;
        ++p;
    }
    p = skip_ws(p, end);
    if (p != end) return false;
    if (negative) {
        *out = (value_out == (unsigned long)LONG_MAX + 1UL) ? LONG_MIN : -(long)value_out;
    } else {
        *out = (long)value_out;
    }
    return true;
}

bool json_array_next(JsonSlice array, size_t *index, JsonSlice *element) {
    const char *p;
    const char *end;
    const char *value_end;
    if (array.data == NULL || index == NULL || element == NULL || array.length < 2 ||
        array.data[0] != '[') return false;
    end = array.data + array.length;
    p = array.data + *index;
    if (p <= array.data) p = array.data + 1;
    p = skip_ws(p, end);
    if (p < end && *p == ',') p = skip_ws(p + 1, end);
    if (p >= end || *p == ']') return false;
    value_end = skip_value(p, end, 0);
    if (value_end == NULL) return false;
    element->data = p;
    element->length = (size_t)(value_end - p);
    *index = (size_t)(value_end - array.data);
    return true;
}
