#include <tonc.h>

#include "audio.hpp"
#include "editor.hpp"

static EWRAM_BSS nano::Editor editor;

int main() {
    REG_WAITCNT = 0x4303; // Game Pak prefetch with standard 4/2-cycle ROM access.
    nano::draw::init();
    nano::initAudio();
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
