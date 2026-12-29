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
#ifndef DSIFIN_JELLYFIN_H
#define DSIFIN_JELLYFIN_H

#include <stddef.h>

typedef struct {
    char access_token[128];
    char user_id[64];
    char user_name[64];
} JellyfinAuth;

int jellyfin_authenticate(const char *server_url, const char *username,
                          const char *password, JellyfinAuth *out,
                          char *error, size_t error_size);
int jellyfin_get_items(const char *server_url, const char *access_token,
                       const char *parent_id, char *response_body,
                       size_t response_capacity, char *error, size_t error_size);

int jellyfin_video_url(char *out, size_t out_size, const char *server_url,
                       const char *item_id, const char *access_token);
int jellyfin_audio_url(char *out, size_t out_size, const char *server_url,
                       const char *item_id, const char *access_token);
int jellyfin_image_url(char *out, size_t out_size, const char *server_url,
                       const char *item_id, const char *access_token);

#endif
