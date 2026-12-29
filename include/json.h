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
#ifndef DSIFIN_JSON_H
#define DSIFIN_JSON_H

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    const char *data;
    size_t length;
} JsonSlice;

/* Find a key in the root object. The returned slice points into json. */
bool json_find_key(const char *json, size_t length, const char *key, JsonSlice *out);
bool json_get_string(const char *json, size_t length, const char *key,
                     char *out, size_t out_size);
bool json_get_int(const char *json, size_t length, const char *key, long *out);

/* Iterate over the elements of a JSON array slice. Initialize index to 0. */
bool json_array_next(JsonSlice array, size_t *index, JsonSlice *element);

#endif
