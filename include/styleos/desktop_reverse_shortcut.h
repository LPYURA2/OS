#ifndef STYLEOS_DESKTOP_REVERSE_SHORTCUT_H
#define STYLEOS_DESKTOP_REVERSE_SHORTCUT_H
#include <styleos/desktop_v0.h>

/* PS/2 make/break filter for the reserved system chord. Keep the usual
 * repeat behavior of plain Z and Ctrl+Z, but never turn typematic repeats
 * (including changing modifiers while Z is held) into further global undo. */
struct desk_reverse_key_state {
    bool z_down, reserved_press;
};

static inline bool desk_reverse_shortcut(unsigned key, unsigned modifiers)
{
    return key == 0x2cu && modifiers == (DESK_CTRL | DESK_ALT);
}

static inline bool desk_reverse_key_emit(struct desk_reverse_key_state *state,
                                        unsigned key, unsigned modifiers, bool down)
{
    if (key != 0x2cu) return down;
    if (!down) {
        *state = (struct desk_reverse_key_state){0};
        return false;
    }
    const bool chord = desk_reverse_shortcut(key, modifiers);
    if (state->z_down) return !state->reserved_press && !chord;
    state->z_down = true;
    state->reserved_press = chord;
    return true;
}
#endif
