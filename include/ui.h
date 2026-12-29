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
#ifndef DSIFIN_UI_H
#define DSIFIN_UI_H

#include <nds.h>

typedef struct {
    PrintConsole top;
    PrintConsole bottom;
} DsifinUi;

void ui_init(DsifinUi *ui);
void ui_top(DsifinUi *ui, const char *title, const char *line1, const char *line2);
void ui_bottom(DsifinUi *ui, const char *text);

#endif
