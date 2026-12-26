#include "codboz_rank_popup.h"
#include "s3e_host_internal.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#if defined(NDEBUG)
#error "codboz_rank_popup_test requires assertions"
#endif

enum {
    IMAGE_BASE = 0x60000000,
    IMAGE_SIZE = 0x400000,
    TICK_SLOT_OFFSET = 0x3fc4bc,
    TICK_OFFSET = 0x1a3d80,
    DISMISS_OFFSET = 0x1a2684,
    POPUP_VISIBLE_OFFSET = 0x1bc,
    RESULTS_SIZE = 0x1d8,
    KEY_A = 78,
    KEY_HELD = 1,
    KEY_PRESSED = 2,
    KEY_RELEASED = 4,
};

typedef void(S3E_SOFTFP *results_handler_fn)(uint8_t *results);

static const uint8_t tick_signature[] = {
    0xf7, 0xb5, 0x04, 0x46, 0xff, 0xf7, 0x9c, 0xf9, 0x31, 0x4b, 0x7b, 0x44, 0x1b, 0x68, 0x93, 0xf8,
};
static const uint8_t dismiss_signature[] = {
    0x08, 0x4b, 0x00, 0x22, 0x08, 0x49, 0x7b, 0x44, 0x10, 0xb5, 0x79, 0x44,
    0x04, 0x46, 0x18, 0x68, 0x6d, 0xf0, 0x1e, 0xfc, 0x10, 0xb1, 0x00, 0x21,
    0x5e, 0xf1, 0x36, 0xec, 0x00, 0x23, 0x84, 0xf8, 0xbc, 0x31,
};

static int32_t g_key_state;
static uint32_t g_tick_calls;
static uint32_t g_dismiss_calls;

int32_t s3eKeyboardGetState(uint32_t key) {
    assert(key == KEY_A);
    return g_key_state;
}

static S3E_SOFTFP void tick_stub(uint8_t *results) {
    assert(results);
    ++g_tick_calls;
}

static S3E_SOFTFP void dismiss_stub(uint8_t *results) {
    results[POPUP_VISIBLE_OFFSET] = 0;
    ++g_dismiss_calls;
}

static void initialize_image(uint8_t *base) {
    const uint32_t tick = (uint32_t)(uintptr_t)base + TICK_OFFSET + 1;
    memset(base, 0, IMAGE_SIZE);
    memcpy(base + TICK_OFFSET, tick_signature, sizeof(tick_signature));
    memcpy(base + DISMISS_OFFSET, dismiss_signature, sizeof(dismiss_signature));
    memcpy(base + TICK_SLOT_OFFSET, &tick, sizeof(tick));
}

static void redirect(uint8_t *code, results_handler_fn target) {
    static const uint8_t load_and_jump[] = {0xdf, 0xf8, 0x04, 0xc0, 0x60, 0x47, 0x00, 0xbf};
    const uint32_t address = (uint32_t)(uintptr_t)target;
    memcpy(code, load_and_jump, sizeof(load_and_jump));
    memcpy(code + sizeof(load_and_jump), &address, sizeof(address));
    __builtin___clear_cache((char *)code, (char *)code + sizeof(load_and_jump) + sizeof(address));
}

static void test_unknown_images_are_rejected(uint8_t *base) {
    struct s3e_loaded_image loaded = {.base = base, .map_size = IMAGE_SIZE};
    assert(!codboz_install_rank_popup_button(NULL));

    static const size_t checked_offsets[] = {TICK_OFFSET, DISMISS_OFFSET, TICK_SLOT_OFFSET};
    for (size_t i = 0; i < sizeof(checked_offsets) / sizeof(checked_offsets[0]); ++i) {
        initialize_image(base);
        base[checked_offsets[i]] ^= 0xff;
        assert(!codboz_install_rank_popup_button(&loaded));
    }

    initialize_image(base);
    loaded.map_size = TICK_SLOT_OFFSET + sizeof(uint32_t) - 1;
    assert(!codboz_install_rank_popup_button(&loaded));
}

static void test_button_closes_only_a_visible_popup(uint8_t *base) {
    struct s3e_loaded_image loaded = {.base = base, .map_size = IMAGE_SIZE};
    initialize_image(base);
    assert(codboz_install_rank_popup_button(&loaded));
    redirect(base + TICK_OFFSET, tick_stub);
    redirect(base + DISMISS_OFFSET, dismiss_stub);

    results_handler_fn tick;
    memcpy(&tick, base + TICK_SLOT_OFFSET, sizeof(tick));
    uint8_t results[RESULTS_SIZE] = {0};

    g_key_state = KEY_HELD | KEY_PRESSED;
    tick(results);
    assert(g_tick_calls == 1 && g_dismiss_calls == 0);

    results[POPUP_VISIBLE_OFFSET] = 1;
    g_key_state = KEY_HELD;
    tick(results);
    g_key_state = KEY_RELEASED;
    tick(results);
    assert(g_tick_calls == 3 && g_dismiss_calls == 0);

    g_key_state = KEY_HELD | KEY_PRESSED;
    tick(results);
    tick(results);
    assert(g_tick_calls == 5 && g_dismiss_calls == 1);
}

int main(void) {
    uint8_t *base =
        mmap((void *)(uintptr_t)IMAGE_BASE, IMAGE_SIZE, PROT_READ | PROT_WRITE | PROT_EXEC,
             MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    assert(base == (void *)(uintptr_t)IMAGE_BASE);
    test_unknown_images_are_rejected(base);
    test_button_closes_only_a_visible_popup(base);
    munmap(base, IMAGE_SIZE);
    puts("rank popup tests passed");
    return 0;
}
