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
#include "dsifin_config.h"
#include "dsifin_log.h"
#include "http_client.h"
#include "jellyfin.h"
#include "network.h"
#include "ui.h"

#include <nds.h>
#include <stdio.h>
#include <string.h>

typedef enum {
    SCREEN_MENU = 0,
    SCREEN_DEMO,
    SCREEN_NETWORK_TEST,
    SCREEN_LOGIN,
    SCREEN_INPUT,
    SCREEN_LOG
} AppScreen;

typedef enum {
    FIELD_SERVER = 0,
    FIELD_USERNAME,
    FIELD_PASSWORD
} InputField;

typedef struct {
    DsifinUi ui;
    AppScreen screen;
    int menu_index;
    int demo_index;
    int login_index;
    InputField input_field;
    char server[256];
    char username[64];
    char password[64];
    char input[256];
    size_t input_length;
    bool keyboard_shift;
    bool touch_was_down;
    bool authenticated;
    char status[192];
    JellyfinAuth auth;
} App;

static const char *demo_items[] = {
    "Film: Nachtzug",
    "Musik: Ambient",
    "Serie: Demo-Folge"
};

static void copy_text(char *out, size_t out_size, const char *text) {
    size_t length;
    if (out_size == 0) return;
    if (text == NULL) text = "";
    length = strlen(text);
    if (length >= out_size) length = out_size - 1;
    memmove(out, text, length);
    out[length] = '\0';
}

static void normalized_server(const App *app, char *out, size_t out_size) {
    size_t length;
    if (out_size == 0) return;
    if (strstr(app->server, "://") == NULL) {
        length = strlen(app->server);
        if (length + 7 >= out_size) {
            out[0] = '\0';
            return;
        }
        memcpy(out, "http://", 7);
        memcpy(out + 7, app->server, length + 1);
    } else {
        copy_text(out, out_size, app->server);
    }
    length = strlen(out);
    while (length > 0 && out[length - 1] == '/') out[--length] = '\0';
}

static void draw_menu(App *app) {
    char bottom[640];
    snprintf(bottom, sizeof(bottom),
        "DSiFin %s\n\n"
        "%c Demo-Mediathek\n"
        "%c Netzwerk-Test\n"
        "%c Server + Login\n"
        "%c Log / Info\n\n"
        "A: waehlen  START: Ende",
        DSIFIN_VERSION,
        app->menu_index == 0 ? '>' : ' ', app->menu_index == 1 ? '>' : ' ',
        app->menu_index == 2 ? '>' : ' ', app->menu_index == 3 ? '>' : ' ');
    ui_top(&app->ui, "DSiFin - Jellyfin", app->status, network_state_string());
    ui_bottom(&app->ui, bottom);
}

static void draw_demo(App *app) {
    char bottom[512];
    size_t i;
    size_t count = sizeof(demo_items) / sizeof(demo_items[0]);
    bottom[0] = '\0';
    snprintf(bottom, sizeof(bottom), "Demo-Mediathek (offline)\n\n");
    for (i = 0; i < count; ++i) {
        char line[96];
        snprintf(line, sizeof(line), "%c %s\n", i == (size_t)app->demo_index ? '>' : ' ', demo_items[i]);
        strncat(bottom, line, sizeof(bottom) - strlen(bottom) - 1);
    }
    strncat(bottom, "\nA: Details  B: Menü", sizeof(bottom) - strlen(bottom) - 1);
    ui_top(&app->ui, "DSiFin - Now Playing / Details", demo_items[app->demo_index],
           "Lokale Demo - keine Mediendatei geladen");
    ui_bottom(&app->ui, bottom);
}

static void draw_network_test(App *app) {
    ui_top(&app->ui, "DSiFin - Netzwerk-Test", app->status, network_state_string());
    ui_bottom(&app->ui,
        "Netzwerk-Test\n\n"
        "WLAN und HTTP werden nur nach\n"
        "expliziter Auswahl gestartet.\n\n"
        "B: Zurueck\n\n"
        "Im Emulator ist WLAN meist\n"
        "nicht verfuegbar. Demo bleibt\n"
        "unabhaengig davon nutzbar.");
}

static void draw_login(App *app) {
    char bottom[1024];
    char password[64];
    size_t password_length = strlen(app->password);
    size_t i;
    if (password_length == 0) {
        copy_text(password, sizeof(password), "(leer)");
    } else {
        if (password_length >= sizeof(password)) password_length = sizeof(password) - 1;
        for (i = 0; i < password_length; ++i) password[i] = '*';
        password[password_length] = '\0';
    }
    snprintf(bottom, sizeof(bottom),
        "Server + Login\n\n"
        "Server: %s\n"
        "Benutzer: %s\n"
        "Passwort: %s\n\n"
        "%c Server bearbeiten\n"
        "%c Benutzer bearbeiten\n"
        "%c Passwort bearbeiten\n"
        "%c Anmelden\n\n"
        "B: Zurueck",
        app->server, app->username, password,
        app->login_index == 0 ? '>' : ' ', app->login_index == 1 ? '>' : ' ',
        app->login_index == 2 ? '>' : ' ', app->login_index == 3 ? '>' : ' ');
    ui_top(&app->ui, "DSiFin - Server / Login", app->status,
           app->authenticated ? "Token nur im RAM" : "Noch nicht angemeldet");
    ui_bottom(&app->ui, bottom);
}

static const char *field_title(InputField field) {
    switch (field) {
        case FIELD_SERVER: return "Server (http://IP:Port)";
        case FIELD_USERNAME: return "Jellyfin-Benutzername";
        case FIELD_PASSWORD: return "Jellyfin-Passwort";
        default: return "Eingabe";
    }
}

static void draw_input(App *app) {
    char bottom[1024];
    const char *shown = app->input;
    char password[256];
    if (app->input_field == FIELD_PASSWORD) {
        size_t i;
        for (i = 0; i < app->input_length && i + 1 < sizeof(password); ++i) password[i] = '*';
        password[i] = '\0';
        shown = password;
    }
    snprintf(bottom, sizeof(bottom),
        "%s\n\n%s\n\n"
        "1 2 3 4 5 6 7 8 9 0\n"
        "q w e r t y u i o p\n"
        "a s d f g h j k l -\n"
        "z x c v b n m : / .\n\n"
        "Shift   Space   Del     OK\n"
        "Touch: Taste antippen  B: Abbrechen",
        field_title(app->input_field), shown);
    ui_top(&app->ui, "DSiFin - Touch-Tastatur", field_title(app->input_field),
           app->keyboard_shift ? "Shift an" : "Shift aus");
    ui_bottom(&app->ui, bottom);
}

static void draw_log(App *app) {
    char bottom[1024];
    size_t used;
    size_t i;
    size_t count;
    bottom[0] = '\0';
    used = snprintf(bottom, sizeof(bottom), "Log / Info\nSD: %s\n\n",
                    dsifin_log_sd_ready() ? "bereit" : "nicht verfuegbar");
    count = dsifin_log_recent_count();
    for (i = 0; i < count && used < sizeof(bottom) - 1; ++i) {
        int n = snprintf(bottom + used, sizeof(bottom) - used, "%s\n", dsifin_log_recent(i));
        if (n < 0) break;
        used += (size_t)n;
        if (used >= sizeof(bottom)) used = sizeof(bottom) - 1;
    }
    strncat(bottom, "\nB: Zurueck", sizeof(bottom) - strlen(bottom) - 1);
    ui_top(&app->ui, "DSiFin - Diagnose", app->status, DSIFIN_LOG_PATH);
    ui_bottom(&app->ui, bottom);
}

static void draw_app(App *app) {
    switch (app->screen) {
        case SCREEN_MENU: draw_menu(app); break;
        case SCREEN_DEMO: draw_demo(app); break;
        case SCREEN_NETWORK_TEST: draw_network_test(app); break;
        case SCREEN_LOGIN: draw_login(app); break;
        case SCREEN_INPUT: draw_input(app); break;
        case SCREEN_LOG: draw_log(app); break;
    }
}

static void run_network_test(App *app) {
    char error[192] = {0};
    static char response[4096];
    char server[256];
    char url[320];
    HttpResult result;
    int rc;
    copy_text(app->status, sizeof(app->status), "WLAN/HTTP-Test laeuft ...");
    draw_app(app);
    if (!network_init(error, sizeof(error))) {
        copy_text(app->status, sizeof(app->status), error);
        return;
    }
    normalized_server(app, server, sizeof(server));
    snprintf(url, sizeof(url), "%s/", server);
    rc = http_request_to_buffer(url, "GET", NULL, NULL, NULL,
                                response, sizeof(response), &result, error, sizeof(error));
    if (rc != HTTP_OK) {
        copy_text(app->status, sizeof(app->status), error);
        dsifin_log_write(DSIFIN_LOG_ERROR, "net", "HTTP test: %s", error);
    } else {
        snprintf(app->status, sizeof(app->status), "HTTP %d vom Server erhalten", result.status);
        dsifin_log_write(DSIFIN_LOG_INFO, "net", "HTTP test status %d", result.status);
    }
}

static void invalidate_auth(App *app) {
    app->authenticated = false;
    memset(&app->auth, 0, sizeof(app->auth));
}

static void run_login(App *app) {
    char error[192] = {0};
    char server[256];
    int rc;
    invalidate_auth(app);
    if (!network_init(error, sizeof(error))) {
        copy_text(app->status, sizeof(app->status), error);
        return;
    }
    normalized_server(app, server, sizeof(server));
    copy_text(app->status, sizeof(app->status), "Melde am Jellyfin-Server an ...");
    draw_app(app);
    rc = jellyfin_authenticate(server, app->username, app->password, &app->auth,
                               error, sizeof(error));
    if (rc == HTTP_OK) {
        app->authenticated = true;
        snprintf(app->status, sizeof(app->status), "Login OK: %s", app->auth.user_name);
        dsifin_log_write(DSIFIN_LOG_INFO, "app", "Jellyfin login succeeded");
    } else {
        invalidate_auth(app);
        copy_text(app->status, sizeof(app->status), error);
        dsifin_log_write(DSIFIN_LOG_ERROR, "app", "Jellyfin login failed: %s", error);
    }
}

static void begin_input(App *app, InputField field) {
    app->input_field = field;
    app->input_length = 0;
    app->input[0] = '\0';
    if (field == FIELD_SERVER) copy_text(app->input, sizeof(app->input), app->server);
    else if (field == FIELD_USERNAME) copy_text(app->input, sizeof(app->input), app->username);
    else copy_text(app->input, sizeof(app->input), app->password);
    app->input_length = strlen(app->input);
    app->keyboard_shift = false;
    app->screen = SCREEN_INPUT;
}

static void finish_input(App *app) {
    bool changed = false;
    if (app->input_field == FIELD_SERVER) {
        changed = strcmp(app->server, app->input) != 0;
        copy_text(app->server, sizeof(app->server), app->input);
    } else if (app->input_field == FIELD_USERNAME) {
        changed = strcmp(app->username, app->input) != 0;
        copy_text(app->username, sizeof(app->username), app->input);
    } else {
        changed = strcmp(app->password, app->input) != 0;
        copy_text(app->password, sizeof(app->password), app->input);
    }
    if (changed) invalidate_auth(app);
    app->screen = SCREEN_LOGIN;
    app->login_index = app->input_field;
}

static void activate_login(App *app) {
    if (app->login_index == 0) begin_input(app, FIELD_SERVER);
    else if (app->login_index == 1) begin_input(app, FIELD_USERNAME);
    else if (app->login_index == 2) begin_input(app, FIELD_PASSWORD);
    else if (app->login_index == 3) run_login(app);
}

static void activate_menu(App *app) {
    switch (app->menu_index) {
        case 0: app->screen = SCREEN_DEMO; break;
        case 1: app->screen = SCREEN_NETWORK_TEST; run_network_test(app); break;
        case 2: app->screen = SCREEN_LOGIN; app->login_index = 0; break;
        case 3: app->screen = SCREEN_LOG; break;
    }
}

static void keyboard_action(App *app, int action) {
    size_t capacity = app->input_field == FIELD_SERVER ? sizeof(app->server) :
                      app->input_field == FIELD_USERNAME ? sizeof(app->username) : sizeof(app->password);
    if (action == 0) {
        app->keyboard_shift = !app->keyboard_shift;
    } else if (action == 1) {
        if (app->input_length + 1 < capacity && app->input_length + 1 < sizeof(app->input)) {
            app->input[app->input_length++] = ' ';
            app->input[app->input_length] = '\0';
        }
    } else if (action == 2) {
        if (app->input_length > 0) app->input[--app->input_length] = '\0';
    } else if (action == 3) {
        finish_input(app);
    }
}

static void keyboard_character(App *app, char c) {
    size_t capacity = app->input_field == FIELD_SERVER ? sizeof(app->server) :
                      app->input_field == FIELD_USERNAME ? sizeof(app->username) : sizeof(app->password);
    if (app->keyboard_shift) {
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        if (c == '-') c = '_';
    }
    if (app->input_length + 1 < capacity && app->input_length + 1 < sizeof(app->input)) {
        app->input[app->input_length++] = c;
        app->input[app->input_length] = '\0';
    }
}

static void handle_keyboard_touch(App *app, const touchPosition *touch) {
    static const char keys[4][10] = {
        {'1','2','3','4','5','6','7','8','9','0'},
        {'q','w','e','r','t','y','u','i','o','p'},
        {'a','s','d','f','g','h','j','k','l','-'},
        {'z','x','c','v','b','n','m',':','/','.'}
    };
    /* The bottom console uses 8-pixel rows: keys are rows 4..7, actions row 9. */
    if (touch->py >= 32 && touch->py < 64 && touch->px < 160) {
        int row = (touch->py - 32) / 8;
        int column = touch->px / 16;
        if (row >= 0 && row < 4 && column >= 0 && column < 10) {
            keyboard_character(app, keys[row][column]);
        }
    } else if (touch->py >= 72 && touch->py < 80) {
        int action = touch->px / 64;
        if (action > 3) action = 3;
        keyboard_action(app, action);
    }
}

static void handle_touch(App *app, const touchPosition *touch) {
    int row = touch->py / 8;
    if (app->screen == SCREEN_INPUT) {
        handle_keyboard_touch(app, touch);
    } else if (app->screen == SCREEN_MENU && row >= 2 && row <= 5) {
        app->menu_index = row - 2;
        activate_menu(app);
    } else if (app->screen == SCREEN_DEMO && row >= 2 && row <= 4) {
        app->demo_index = row - 2;
    } else if (app->screen == SCREEN_LOGIN) {
        if (row >= 2 && row <= 4) begin_input(app, (InputField)(row - 2));
        else if (row >= 6 && row <= 9) {
            app->login_index = row - 6;
            activate_login(app);
        }
    }
}

int main(void) {
    App app;
    bool running = true;
    memset(&app, 0, sizeof(app));
    ui_init(&app.ui);
    dsifin_log_init();
    copy_text(app.server, sizeof(app.server), "http://" DSIFIN_DEFAULT_SERVER);
    copy_text(app.status, sizeof(app.status),
              "Demo-Modus: kein Server noetig");
    app.screen = SCREEN_MENU;
    draw_app(&app);
    while (running && pmMainLoop()) {
        touchPosition touch;
        bool touched;
        uint32_t down;
        uint32_t repeat;
        bool redraw = false;
        swiWaitForVBlank();
        scanKeys();
        down = keysDown();
        repeat = keysDownRepeat();
        if (down & KEY_START) running = false;
        touched = touchRead(&touch);
        if (touched && !app.touch_was_down) {
            handle_touch(&app, &touch);
            redraw = true;
        }
        app.touch_was_down = touched;
        if (down & KEY_B) {
            if (app.screen == SCREEN_INPUT) {
                app.screen = SCREEN_LOGIN;
                redraw = true;
            } else if (app.screen == SCREEN_LOGIN || app.screen == SCREEN_DEMO ||
                       app.screen == SCREEN_NETWORK_TEST || app.screen == SCREEN_LOG) {
                app.screen = SCREEN_MENU;
                redraw = true;
            }
        } else if (app.screen == SCREEN_INPUT && (down & KEY_A)) {
            keyboard_action(&app, 3);
            redraw = true;
        } else if (app.screen == SCREEN_MENU) {
            if (repeat & KEY_UP) {
                app.menu_index = (app.menu_index + 3) % 4;
                redraw = true;
            }
            if (repeat & KEY_DOWN) {
                app.menu_index = (app.menu_index + 1) % 4;
                redraw = true;
            }
            if (down & KEY_A) {
                activate_menu(&app);
                redraw = true;
            }
        } else if (app.screen == SCREEN_DEMO) {
            if (repeat & KEY_UP) {
                app.demo_index = (app.demo_index + 2) % 3;
                redraw = true;
            }
            if (repeat & KEY_DOWN) {
                app.demo_index = (app.demo_index + 1) % 3;
                redraw = true;
            }
        } else if (app.screen == SCREEN_LOGIN) {
            if (repeat & KEY_UP) {
                app.login_index = (app.login_index + 3) % 4;
                redraw = true;
            }
            if (repeat & KEY_DOWN) {
                app.login_index = (app.login_index + 1) % 4;
                redraw = true;
            }
            if (down & KEY_A) {
                activate_login(&app);
                redraw = true;
            }
        }
        if (redraw) draw_app(&app);
    }
    network_shutdown();
    return 0;
}
