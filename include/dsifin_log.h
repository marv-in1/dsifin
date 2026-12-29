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
#ifndef DSIFIN_LOG_H
#define DSIFIN_LOG_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    DSIFIN_LOG_INFO = 0,
    DSIFIN_LOG_WARNING,
    DSIFIN_LOG_ERROR
} DsifinLogLevel;

void dsifin_log_init(void);
void dsifin_log_write(DsifinLogLevel level, const char *module, const char *fmt, ...);
bool dsifin_log_sd_ready(void);
const char *dsifin_log_recent(size_t index);
size_t dsifin_log_recent_count(void);

#endif
