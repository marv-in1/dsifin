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
#ifndef DSIFIN_NETWORK_H
#define DSIFIN_NETWORK_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    NETWORK_OFF = 0,
    NETWORK_CONNECTING,
    NETWORK_READY,
    NETWORK_ERROR
} NetworkState;

bool network_init(char *error, size_t error_size);
NetworkState network_state(void);
const char *network_state_string(void);
void network_shutdown(void);

#endif
