#include "codboz_overlay.h"

#include <stdio.h>
#include <string.h>

#include "s3e_host_internal.h"
#include "spo.h"

#ifndef CODBOZ_VERSION
#define CODBOZ_VERSION NULL
#endif

enum { SDL_BUTTON_MAPPED = 15 };

static const spo_button SDL_TO_SPO[SDL_BUTTON_MAPPED] = {
    SPO_SOUTH, SPO_EAST, SPO_WEST, SPO_NORTH, SPO_SELECT, SPO_GUIDE, SPO_START, SPO_L3,
    SPO_R3,    SPO_L1,   SPO_R1,   SPO_UP,    SPO_DOWN,   SPO_LEFT,  SPO_RIGHT,
};

enum { HAT_UP = 0x01, HAT_RIGHT = 0x02, HAT_DOWN = 0x04, HAT_LEFT = 0x08 };

static int g_ready;
static int g_failed;
static int g_synced;
static uint32_t g_buttons;
static int32_t g_axes[SPO_AXIS_COUNT];
static char g_config_path[1100];

static void *overlay_get_proc(const char *name, void *user) {
    (void)user;
    return lookup_gl(name);
}

static void overlay_init(void) {
    spo_config config;
    memset(&config, 0, sizeof(config));
    config.struct_size = sizeof(config);
    config.abi_version = SPO_ABI_VERSION;
    config.get_proc_address = overlay_get_proc;
    config.port_name = "Call of Duty: Black Ops Zombies";
    config.port_version = CODBOZ_VERSION;
    config.port_author = "Producdevity";
    if (g_root[0] && snprintf(g_config_path, sizeof(g_config_path), "%s/overlay.ini", g_root) <
                         (int)sizeof(g_config_path)) {
        config.config_path = g_config_path;
    }
    spo_result result = spo_init(&config);
    if (result != SPO_OK) {
        fprintf(stderr, "[overlay] init failed: %d\n", (int)result);
        g_failed = 1;
        return;
    }
    g_ready = 1;
    g_synced = 0;
}

static uint32_t overlay_buttons(uint32_t sdl_buttons, uint8_t hat_mask) {
    uint32_t buttons = 0;
    for (int i = 0; i < SDL_BUTTON_MAPPED; i++) {
        if (sdl_buttons & (1u << i)) {
            buttons |= 1u << SDL_TO_SPO[i];
        }
    }
    if (hat_mask & HAT_UP) {
        buttons |= 1u << SPO_UP;
    }
    if (hat_mask & HAT_DOWN) {
        buttons |= 1u << SPO_DOWN;
    }
    if (hat_mask & HAT_LEFT) {
        buttons |= 1u << SPO_LEFT;
    }
    if (hat_mask & HAT_RIGHT) {
        buttons |= 1u << SPO_RIGHT;
    }
    return buttons;
}

int codboz_overlay_input(uint32_t sdl_buttons, uint8_t hat_mask,
                         const int32_t axes[CODBOZ_OVERLAY_AXIS_COUNT]) {
    if (!g_ready) {
        return 0;
    }
    uint32_t buttons = overlay_buttons(sdl_buttons, hat_mask);
    if (!g_synced) {
        memcpy(g_axes, axes, sizeof(g_axes));
        g_buttons = buttons;
        g_synced = spo_input_sync(0, buttons, g_axes) == SPO_OK;
        return spo_input_captured() != 0;
    }
    uint32_t changed = buttons ^ g_buttons;
    g_buttons = buttons;
    for (spo_button button = 0; changed; button++, changed >>= 1) {
        if (changed & 1u) {
            spo_handle_input(0, button, (buttons >> button) & 1u);
        }
    }
    for (int i = 0; i < SPO_AXIS_COUNT; i++) {
        if (axes[i] != g_axes[i]) {
            g_axes[i] = axes[i];
            spo_handle_axis(0, (spo_axis)i, axes[i]);
        }
    }
    return spo_input_captured() != 0;
}

void codboz_overlay_input_lost(void) {
    if (g_ready && g_synced) {
        spo_input_reset(0);
        g_synced = 0;
    }
}

int codboz_overlay_face_button(int button) {
    if (!g_ready || button < 0) {
        return button;
    }
    return (int)spo_face_button((uint32_t)button);
}

void codboz_overlay_present(uint32_t width, uint32_t height) {
    if (!g_ready && !g_failed) {
        overlay_init();
    }
    if (g_ready && width && height) {
        spo_frame(width, height);
    }
}

void codboz_overlay_shutdown(void) {
    if (g_ready) {
        spo_shutdown();
        g_ready = 0;
    }
}

void codboz_overlay_shutdown_lost(void) {
    if (g_ready) {
        spo_context_lost();
        codboz_overlay_shutdown();
    }
}
