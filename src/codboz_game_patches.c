#include "codboz_game_patches.h"

#include <stdio.h>
#include <string.h>

enum { THUMB_INSTRUCTION_SIZE = 2 };

struct game_patch {
    const char *name;
    uint32_t offset;
    uint8_t original[THUMB_INSTRUCTION_SIZE];
    uint8_t replacement[THUMB_INSTRUCTION_SIZE];
};

#define CMP_R4_IMMEDIATE(value) {(value), 0x2c}

/* The loopback queue holds 64 buffers. The game wraps its write index after 64 instead of 63 and
 * then writes through whatever follows the queue in memory. */
static const struct game_patch GAME_PATCHES[] = {
    {
        .name = "loopback queue: wrap the write index when the buffer is full",
        .offset = 0xd2922,
        .original = CMP_R4_IMMEDIATE(64),
        .replacement = CMP_R4_IMMEDIATE(63),
    },
    {
        .name = "loopback queue: wrap the write index when it reaches the reader",
        .offset = 0xd293e,
        .original = CMP_R4_IMMEDIATE(64),
        .replacement = CMP_R4_IMMEDIATE(63),
    },
};

static bool patch_matches(const struct s3e_loaded_image *loaded, const struct game_patch *patch) {
    return patch->offset <= loaded->map_size &&
           sizeof(patch->original) <= loaded->map_size - patch->offset &&
           memcmp(loaded->base + patch->offset, patch->original, sizeof(patch->original)) == 0;
}

bool codboz_apply_game_patches(struct s3e_loaded_image *loaded) {
    if (!loaded || !loaded->base) {
        return false;
    }

    const size_t count = sizeof(GAME_PATCHES) / sizeof(GAME_PATCHES[0]);
    for (size_t i = 0; i < count; ++i) {
        if (!patch_matches(loaded, &GAME_PATCHES[i])) {
            fprintf(stderr, "game patch does not match: %s\n", GAME_PATCHES[i].name);
            return false;
        }
    }

    for (size_t i = 0; i < count; ++i) {
        uint8_t *target = loaded->base + GAME_PATCHES[i].offset;
        memcpy(target, GAME_PATCHES[i].replacement, sizeof(GAME_PATCHES[i].replacement));
        __builtin___clear_cache((char *)target, (char *)target + THUMB_INSTRUCTION_SIZE);
    }
    return true;
}
