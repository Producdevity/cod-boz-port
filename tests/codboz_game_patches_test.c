#include "codboz_game_patches.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    WRAP_WHEN_FULL_OFFSET = 0xd2922,
    WRAP_AT_READER_OFFSET = 0xd293e,
    IMAGE_SIZE = WRAP_AT_READER_OFFSET + 2,
};

static const uint8_t compare_with_64[] = {0x40, 0x2c};
static const uint8_t compare_with_63[] = {0x3f, 0x2c};

static uint8_t *create_image(void) {
    uint8_t *image = calloc(1, IMAGE_SIZE);
    assert(image);
    memcpy(image + WRAP_WHEN_FULL_OFFSET, compare_with_64, sizeof(compare_with_64));
    memcpy(image + WRAP_AT_READER_OFFSET, compare_with_64, sizeof(compare_with_64));
    return image;
}

static void test_known_image_is_patched(void) {
    uint8_t *image = create_image();
    uint8_t *expected = create_image();
    memcpy(expected + WRAP_WHEN_FULL_OFFSET, compare_with_63, sizeof(compare_with_63));
    memcpy(expected + WRAP_AT_READER_OFFSET, compare_with_63, sizeof(compare_with_63));

    struct s3e_loaded_image loaded = {.base = image, .map_size = IMAGE_SIZE};
    assert(codboz_apply_game_patches(&loaded));
    assert(memcmp(image, expected, IMAGE_SIZE) == 0);

    free(expected);
    free(image);
}

static void test_unknown_image_is_left_alone(void) {
    static const uint32_t patched_offsets[] = {WRAP_WHEN_FULL_OFFSET, WRAP_AT_READER_OFFSET};
    for (size_t i = 0; i < sizeof(patched_offsets) / sizeof(patched_offsets[0]); ++i) {
        uint8_t *image = create_image();
        image[patched_offsets[i]] ^= 1;
        uint8_t *original = malloc(IMAGE_SIZE);
        assert(original);
        memcpy(original, image, IMAGE_SIZE);

        struct s3e_loaded_image loaded = {.base = image, .map_size = IMAGE_SIZE};
        assert(!codboz_apply_game_patches(&loaded));
        assert(memcmp(image, original, IMAGE_SIZE) == 0);

        free(original);
        free(image);
    }
}

static void test_short_image_is_rejected(void) {
    uint8_t *image = create_image();
    struct s3e_loaded_image loaded = {.base = image, .map_size = IMAGE_SIZE - 1};
    assert(!codboz_apply_game_patches(&loaded));
    loaded.map_size = 0;
    assert(!codboz_apply_game_patches(&loaded));
    free(image);

    loaded.base = NULL;
    assert(!codboz_apply_game_patches(&loaded));
    assert(!codboz_apply_game_patches(NULL));
}

int main(void) {
    test_known_image_is_patched();
    test_unknown_image_is_left_alone();
    test_short_image_is_rejected();
    puts("game patch tests passed");
    return 0;
}
