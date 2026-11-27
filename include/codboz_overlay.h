#ifndef CODBOZ_OVERLAY_H
#define CODBOZ_OVERLAY_H

#include <stdint.h>

enum {
    CODBOZ_OVERLAY_LX,
    CODBOZ_OVERLAY_LY,
    CODBOZ_OVERLAY_RX,
    CODBOZ_OVERLAY_RY,
    CODBOZ_OVERLAY_LT,
    CODBOZ_OVERLAY_RT,
    CODBOZ_OVERLAY_AXIS_COUNT
};

/* buttons: bit n is SDL_GameControllerButton n. Returns nonzero while the overlay owns input. */
int codboz_overlay_input(uint32_t buttons, uint8_t hat_mask,
                         const int32_t axes[CODBOZ_OVERLAY_AXIS_COUNT]);
void codboz_overlay_input_lost(void);
/* Applies the overlay's "Face buttons" option to an SDL_GameControllerButton number. */
int codboz_overlay_face_button(int button);
/* With the game's context current and the default framebuffer bound. */
void codboz_overlay_present(uint32_t width, uint32_t height);
/* With the game's context current, before it is destroyed. */
void codboz_overlay_shutdown(void);
/* When the context is already gone: frees the overlay without GL calls. */
void codboz_overlay_shutdown_lost(void);

#endif
