#include <tonc.h>

#include "input.hpp"

namespace nano {

static volatile unsigned ticks, pressed, repeated, held, directionAge, modifiers;
static volatile bool additivePick;
static unsigned previous;

static void onVBlank() {
    ++ticks;
    const unsigned keys = (~REG_KEYINPUT)&0x3FF;
    const unsigned edges = keys&~held;
    pressed |= edges;
    repeated |= edges;
    if (edges&A) additivePick = keys&R;
    held = keys;
    if (keys&Directions) modifiers = keys&(L|R);
    if (!(keys&Directions) || (edges&Directions)) directionAge = 0;
    else if (++directionAge >= 11 && directionAge%3 == 2) repeated |= keys&Directions;
}

void initInput() {
    irq_init(nullptr);
    irq_add(II_VBLANK,onVBlank);
}

Input pollInput() {
    REG_IME = 0;
    const unsigned now = ticks;
    const Input state{held,pressed,repeated,directionAge,now-previous,now,modifiers,additivePick};
    previous = now;
    pressed = repeated = 0;
    REG_IME = 1;
    return state;
}

void nextVBlank() { VBlankIntrWait(); }

} // namespace nano
