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
#include "network.h"
#include "dsifin_log.h"

#include <arpa/inet.h>
#include <dswifi9.h>
#include <nds.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>

static NetworkState s_state = NETWORK_OFF;

static void set_error(char *error, size_t error_size, const char *message) {
    if (error != NULL && error_size > 0) snprintf(error, error_size, "%s", message);
}

bool network_init(char *error, size_t error_size) {
    int status;
    int wait;
    struct in_addr gateway;
    struct in_addr mask;
    struct in_addr dns1;
    struct in_addr dns2;
    struct in_addr ip;
    if (error != NULL && error_size > 0) error[0] = '\0';
    if (s_state == NETWORK_READY) return true;
    s_state = NETWORK_CONNECTING;
    dsifin_log_write(DSIFIN_LOG_INFO, "net", "WLAN init via libdswifi");
    if (!Wifi_InitDefault(WFC_CONNECT)) {
        s_state = NETWORK_ERROR;
        set_error(error, error_size, "Wifi_InitDefault failed");
        dsifin_log_write(DSIFIN_LOG_ERROR, "net", "WLAN init failed");
        return false;
    }
    /* DHCP/association can take several seconds on WLAN b. */
    for (wait = 0; wait < 600; ++wait) {
        status = Wifi_AssocStatus();
        if (status == ASSOCSTATUS_ASSOCIATED) break;
        swiWaitForVBlank();
    }
    status = Wifi_AssocStatus();
    if (status != ASSOCSTATUS_ASSOCIATED) {
        s_state = NETWORK_ERROR;
        set_error(error, error_size, "WLAN association/DHCP timed out");
        dsifin_log_write(DSIFIN_LOG_ERROR, "net", "association status %d", status);
        return false;
    }
    ip = Wifi_GetIPInfo(&gateway, &mask, &dns1, &dns2);
    if (ip.s_addr == 0 || ip.s_addr == INADDR_NONE) {
        s_state = NETWORK_ERROR;
        set_error(error, error_size, "WLAN has no valid IP address");
        dsifin_log_write(DSIFIN_LOG_ERROR, "net", "invalid IP address");
        return false;
    }
    s_state = NETWORK_READY;
    dsifin_log_write(DSIFIN_LOG_INFO, "net", "WLAN ready: %s", inet_ntoa(ip));
    return true;
}

NetworkState network_state(void) {
    return s_state;
}

const char *network_state_string(void) {
    switch (s_state) {
        case NETWORK_OFF: return "WLAN aus";
        case NETWORK_CONNECTING: return "WLAN verbindet";
        case NETWORK_READY: return "WLAN bereit";
        case NETWORK_ERROR: return "WLAN Fehler";
        default: return "WLAN unbekannt";
    }
}

void network_shutdown(void) {
    if (s_state != NETWORK_OFF) {
        (void)Wifi_DisconnectAP();
        dsifin_log_write(DSIFIN_LOG_INFO, "net", "WLAN disconnected");
    }
    s_state = NETWORK_OFF;
}
