#include "codboz_rank_popup.h"
#include "s3e_host_internal.h"

#include <string.h>

enum {
    RESULTS_TICK_SLOT_OFFSET = 0x3fc4bc,
    RESULTS_TICK_OFFSET = 0x1a3d81,
    DISMISS_POPUP_OFFSET = 0x1a2685,
    RESULTS_POPUP_VISIBLE_OFFSET = 0x1bc,
    XPERIA_KEY_A = 78,
    KEY_STATE_PRESSED = 2,
};

typedef void(S3E_SOFTFP *results_handler_fn)(uint8_t *results);

static results_handler_fn g_original_tick;
static results_handler_fn g_dismiss_popup;

static bool image_matches(const struct s3e_loaded_image *loaded, size_t offset,
                          const uint8_t *expected, size_t size) {
    return offset <= loaded->map_size && size <= loaded->map_size - offset &&
           memcmp(loaded->base + offset, expected, size) == 0;
}

/* The game closes this popup on a touch only, although its other Xperia Play screens poll a key. */
static S3E_SOFTFP void results_tick(uint8_t *results) {
    if (results[RESULTS_POPUP_VISIBLE_OFFSET] &&
        (s3eKeyboardGetState(XPERIA_KEY_A) & KEY_STATE_PRESSED)) {
        g_dismiss_popup(results);
    }
    g_original_tick(results);
}

bool codboz_install_rank_popup_button(struct s3e_loaded_image *loaded) {
    static const uint8_t tick_signature[] = {
        0xf7, 0xb5, 0x04, 0x46, 0xff, 0xf7, 0x9c, 0xf9,
        0x31, 0x4b, 0x7b, 0x44, 0x1b, 0x68, 0x93, 0xf8,
    };
    static const uint8_t dismiss_signature[] = {
        0x08, 0x4b, 0x00, 0x22, 0x08, 0x49, 0x7b, 0x44, 0x10, 0xb5, 0x79, 0x44,
        0x04, 0x46, 0x18, 0x68, 0x6d, 0xf0, 0x1e, 0xfc, 0x10, 0xb1, 0x00, 0x21,
        0x5e, 0xf1, 0x36, 0xec, 0x00, 0x23, 0x84, 0xf8, 0xbc, 0x31,
    };

    if (!loaded || !loaded->base ||
        !image_matches(loaded, RESULTS_TICK_OFFSET & ~1u, tick_signature, sizeof(tick_signature)) ||
        !image_matches(loaded, DISMISS_POPUP_OFFSET & ~1u, dismiss_signature,
                       sizeof(dismiss_signature))) {
        return false;
    }

    const uintptr_t image_base = (uintptr_t)loaded->base;
    const uint32_t original_slot = (uint32_t)image_base + RESULTS_TICK_OFFSET;
    const uint32_t hooked_slot = (uint32_t)(uintptr_t)results_tick;
    if (!image_matches(loaded, RESULTS_TICK_SLOT_OFFSET, (const uint8_t *)&original_slot,
                       sizeof(original_slot))) {
        return false;
    }

    g_original_tick = (results_handler_fn)(image_base + RESULTS_TICK_OFFSET);
    g_dismiss_popup = (results_handler_fn)(image_base + DISMISS_POPUP_OFFSET);
    memcpy(loaded->base + RESULTS_TICK_SLOT_OFFSET, &hooked_slot, sizeof(hooked_slot));
    return true;
}
