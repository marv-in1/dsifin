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
#include "ui.h"

#include <stdio.h>

void ui_init(DsifinUi *ui) {
    videoSetMode(MODE_0_2D);
    videoSetModeSub(MODE_0_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);
    consoleInit(&ui->top, 3, BgType_Text4bpp, BgSize_T_256x256, 31, 0, true, true);
    consoleInit(&ui->bottom, 3, BgType_Text4bpp, BgSize_T_256x256, 31, 0, false, true);
    lcdMainOnTop();
}

void ui_top(DsifinUi *ui, const char *title, const char *line1, const char *line2) {
    consoleSelect(&ui->top);
    iprintf("\x1b[2J");
    iprintf("%s\n\n%s\n%s\n", title != NULL ? title : "DSiFin",
            line1 != NULL ? line1 : "", line2 != NULL ? line2 : "");
}

void ui_bottom(DsifinUi *ui, const char *text) {
    consoleSelect(&ui->bottom);
    iprintf("\x1b[2J");
    iprintf("%s", text != NULL ? text : "");
}
