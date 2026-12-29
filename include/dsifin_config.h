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
#ifndef DSIFIN_CONFIG_H
#define DSIFIN_CONFIG_H

#define DSIFIN_VERSION "0.1.0"
#define DSIFIN_DEVICE_ID "dsifin-dsi"
#define DSIFIN_DEFAULT_SERVER "192.168.1.10"
#define DSIFIN_LOG_PATH "sd:/jellyfin_log.txt"
#define DSIFIN_HTTP_HEADER_CAP 4096
#define DSIFIN_HTTP_BODY_CAP (24U * 1024U)
#define DSIFIN_MAX_REDIRECTS 5

#endif
