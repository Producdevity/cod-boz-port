#include "codboz_crossplay.h"
#include "codboz_frame_interpolation.h"
#include "codboz_game_patches.h"
#include "codboz_rank_popup.h"
#include "codboz_version.h"
#include "s3e_host.h"
#include "s3e_image.h"

#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ucontext.h>

static uintptr_t g_game_base;
static size_t g_game_size;

static void usage(const char *argv0) {
    fprintf(stderr,
            "usage: %s [--run] [--root DIR] [--display-size WIDTHxHEIGHT] "
            "IMAGE.s3e.unpacked\n",
            argv0);
}

static bool parse_display_size(const char *value, uint32_t *width, uint32_t *height) {
    char *width_end = NULL;
    char *height_end = NULL;
    unsigned long parsed_width = strtoul(value, &width_end, 10);
    if (width_end == value || (*width_end != 'x' && *width_end != 'X')) {
        return false;
    }
    unsigned long parsed_height = strtoul(width_end + 1, &height_end, 10);
    if (height_end == width_end + 1 || *height_end != '\0' || !parsed_width || !parsed_height ||
        parsed_width > UINT16_MAX || parsed_height > UINT16_MAX) {
        return false;
    }
    *width = (uint32_t)parsed_width;
    *height = (uint32_t)parsed_height;
    return true;
}

static void print_game_offset(const char *name, uintptr_t address) {
    if (address - g_game_base < g_game_size) {
        fprintf(stderr, " %s=game+0x%lx", name, (unsigned long)(address - g_game_base));
    }
}

static void crash_handler(int sig, siginfo_t *info, void *context) {
    const mcontext_t *registers = &((ucontext_t *)context)->uc_mcontext;
    fprintf(stderr,
            "signal %d addr=%p pc=0x%08lx lr=0x%08lx sp=0x%08lx r0=0x%08lx r1=0x%08lx r2=0x%08lx "
            "r3=0x%08lx",
            sig, info ? info->si_addr : NULL, registers->arm_pc, registers->arm_lr,
            registers->arm_sp, registers->arm_r0, registers->arm_r1, registers->arm_r2,
            registers->arm_r3);
    print_game_offset("pc", registers->arm_pc);
    print_game_offset("lr", registers->arm_lr);

    const uint32_t *stack = (const uint32_t *)(uintptr_t)registers->arm_sp;
    fprintf(stderr, "\nstack:");
    for (int i = 0; i < 32; ++i) {
        fprintf(stderr, " %08x", stack[i]);
    }
    fprintf(stderr, "\n");
    _Exit(128 + sig);
}

static void install_crash_handlers(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = crash_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGILL, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
    sigaction(SIGABRT, &sa, NULL);
}

static void terminate_handler(int sig) {
    (void)sig;
    _Exit(0);
}

static void install_terminate_handlers(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = terminate_handler;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);
}

int main(int argc, char **argv) {
    fprintf(stderr, "COD BOZ port version %s\n", codboz_version);

    bool run = false;
    const char *root = NULL;
    const char *image_path = NULL;
    uint32_t display_width = 640;
    uint32_t display_height = 480;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--run") == 0) {
            run = true;
        } else if (strcmp(argv[i], "--root") == 0) {
            if (i + 1 >= argc) {
                usage(argv[0]);
                return 2;
            }
            root = argv[++i];
        } else if (strcmp(argv[i], "--display-size") == 0) {
            if (i + 1 >= argc) {
                usage(argv[0]);
                return 2;
            }
            if (!parse_display_size(argv[++i], &display_width, &display_height)) {
                fprintf(stderr, "invalid display size: %s\n", argv[i]);
                return 2;
            }
        } else if (argv[i][0] == '-') {
            usage(argv[0]);
            return 2;
        } else if (!image_path) {
            image_path = argv[i];
        } else {
            usage(argv[0]);
            return 2;
        }
    }

    if (!image_path) {
        usage(argv[0]);
        return 2;
    }

    if (!s3e_host_set_display_size(display_width, display_height)) {
        fprintf(stderr, "unable to allocate display surface: %ux%u\n", display_width,
                display_height);
        return 1;
    }

    install_crash_handlers();
    install_terminate_handlers();

    struct s3e_image image;
    if (!s3e_image_load(image_path, &image)) {
        return 1;
    }
    if (!s3e_image_parse_symbols(&image)) {
        s3e_image_free(&image);
        return 1;
    }

    fprintf(stderr, "S3E version=0x%x arch=0x%x symbols=%zu code=0x%x mem=0x%x\n",
            image.header.version, image.header.arch, image.symbols.count,
            image.header.code_file_size, image.header.code_mem_size);

    if (!s3e_host_init(root)) {
        s3e_image_free(&image);
        return 1;
    }
    s3e_host_set_config(image.file_data + image.header.config_offset, image.header.config_size);

    struct s3e_loaded_image loaded;
    if (!s3e_image_map_and_relocate(&image, s3e_host_resolve, &loaded)) {
        s3e_host_shutdown();
        s3e_image_free(&image);
        return 1;
    }
    if (!codboz_apply_game_patches(&loaded) || !codboz_install_frame_interpolation(&loaded) ||
        !codboz_install_rank_popup_button(&loaded) || !codboz_install_crossplay(&loaded)) {
        fprintf(stderr, "unsupported game executable\n");
        s3e_loaded_image_unmap(&loaded);
        s3e_host_shutdown();
        s3e_image_free(&image);
        return 1;
    }

    uintptr_t player_name_address = (uintptr_t)s3e_host_player_name();
    if (player_name_address > UINT32_MAX ||
        !codboz_override_player_name(&loaded, (uint32_t)player_name_address)) {
        fprintf(stderr, "unable to apply configured player name\n");
    }

    fprintf(stderr, "mapped S3E at %p, entry=%p\n", (void *)loaded.base,
            (void *)(loaded.base + loaded.entry_offset));
    g_game_base = (uintptr_t)loaded.base;
    g_game_size = loaded.map_size;
    if (run) {
        int (*entry)(void) = (int (*)(void))(uintptr_t)(loaded.base + loaded.entry_offset);
        int rc = entry();
        fprintf(stderr, "S3E entry returned %d\n", rc);
    }

    s3e_loaded_image_unmap(&loaded);
    s3e_host_shutdown();
    s3e_image_free(&image);
    return 0;
}
