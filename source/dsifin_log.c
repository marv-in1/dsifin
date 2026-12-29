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
#include "dsifin_log.h"
#include "dsifin_config.h"

#include <fat.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define RECENT_ENTRIES 8
#define RECENT_LENGTH 160

static FILE *s_log_file;
static bool s_init_attempted;
static char s_recent[RECENT_ENTRIES][RECENT_LENGTH];
static size_t s_recent_next;
static size_t s_recent_total;

static void recent_add(const char *line) {
    snprintf(s_recent[s_recent_next], RECENT_LENGTH, "%s", line);
    s_recent_next = (s_recent_next + 1) % RECENT_ENTRIES;
    if (s_recent_total < RECENT_ENTRIES) ++s_recent_total;
}

void dsifin_log_init(void) {
    if (s_init_attempted) return;
    s_init_attempted = true;
    if (fatInitDefault()) {
        s_log_file = fopen(DSIFIN_LOG_PATH, "a");
        /* Some libfat versions mount the default volume without the sd: alias. */
        if (s_log_file == NULL) s_log_file = fopen("jellyfin_log.txt", "a");
    }
    recent_add(s_log_file != NULL ? "Log: SD ready" : "Log: SD unavailable; RAM only");
}

void dsifin_log_write(DsifinLogLevel level, const char *module, const char *fmt, ...) {
    char message[112];
    char line[RECENT_LENGTH];
    const char *level_text = level == DSIFIN_LOG_ERROR ? "E" :
                             level == DSIFIN_LOG_WARNING ? "W" : "I";
    va_list args;
    dsifin_log_init();
    va_start(args, fmt);
    vsnprintf(message, sizeof(message), fmt, args);
    va_end(args);
    snprintf(line, sizeof(line), "[%s] %s: %s", level_text,
             module != NULL ? module : "app", message);
    recent_add(line);
    if (s_log_file != NULL) {
        fprintf(s_log_file, "%s\n", line);
        fflush(s_log_file);
    }
}

bool dsifin_log_sd_ready(void) {
    dsifin_log_init();
    return s_log_file != NULL;
}

const char *dsifin_log_recent(size_t index) {
    size_t oldest;
    dsifin_log_init();
    if (index >= s_recent_total) return "";
    oldest = s_recent_total < RECENT_ENTRIES ? 0 : s_recent_next;
    return s_recent[(oldest + index) % RECENT_ENTRIES];
}

size_t dsifin_log_recent_count(void) {
    dsifin_log_init();
    return s_recent_total;
}
