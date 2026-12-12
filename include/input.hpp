#pragma once

#include <cstdint>

namespace nano {

enum Key : uint16_t {
    A=1, B=2, Select=4, Start=8, Right=16, Left=32, Up=64, Down=128, R=256, L=512,
    Directions=Right|Left|Up|Down
};

struct Input {
    unsigned held, pressed, released, repeat, age, elapsed, time, modifiers;
    bool additivePick;
    bool hit(Key key) const { return pressed&key; }
    bool step(Key key) const { return repeat&key; }
};

void initInput();
Input pollInput();
void nextVBlank();

} // namespace nano
