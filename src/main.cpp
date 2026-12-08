#include <tonc.h>

#include "editor.hpp"

static EWRAM_BSS nano::Editor editor;

int main() {
    REG_WAITCNT = 0x4317; // Game Pak prefetch with 3/1-cycle ROM access.
    nano::draw::init();
    nano::initInput();
    nano::initEditor(editor);
    unsigned frames = 0, measuredAt = 0;
    for (;;) {
        const nano::Input input = nano::pollInput();
        if (input.time-measuredAt >= 60) {
            editor.fps = frames*60/(input.time-measuredAt);
            frames = 0;
            measuredAt = input.time;
        }
        nano::update(editor,input);
        nano::draw::begin();
        nano::paint(editor);
        nano::nextVBlank();
        nano::draw::present();
        ++frames;
    }
}
