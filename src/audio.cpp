#include <tonc.h>

#include "audio.hpp"

extern "C" {
extern const uint32_t audioMusic[], audioMusicEnd[];
extern const uint32_t audioNavigate[], audioNavigateEnd[];
extern const uint32_t audioConfirm[], audioConfirmEnd[];
extern const uint32_t audioBack[], audioBackEnd[];
extern const uint32_t audioReject[], audioRejectEnd[];
}

namespace nano {

namespace {

struct Clip {
    const uint32_t* first;
    const uint32_t* end;

    unsigned samples() const {
        return reinterpret_cast<uintptr_t>(end)-reinterpret_cast<uintptr_t>(first);
    }
};

constexpr Clip Music{audioMusic,audioMusicEnd};
constexpr Clip Effects[] = {{audioNavigate,audioNavigateEnd},{audioConfirm,audioConfirmEnd},
                            {audioBack,audioBackEnd},{audioReject,audioRejectEnd}};
constexpr unsigned FifoDma = DMA_ENABLE | DMA_AT_FIFO | DMA_REPEAT | DMA_32 | DMA_DST_FIXED;
constexpr unsigned MusicRoute = SDS_AL | SDS_AR;  // 50% music, 100% effects.
constexpr unsigned EffectsRoute = SDS_BL | SDS_BR | SDS_B100;
static bool effectsOn, musicOn, effectPlaying;
static uint16_t effectEnd, musicClock;
static unsigned musicRemaining;

void routing(unsigned reset = 0) {
    REG_SNDDSCNT = (musicOn ? MusicRoute : 0) | (effectPlaying ? EffectsRoute : 0) | reset;
}

void start(Clip clip, volatile uint32_t& fifo, volatile uint32_t& source,
           volatile uint32_t& destination, volatile uint32_t& control, unsigned reset) {
    control = 0;
    routing(reset);
    // Prime all 32 bytes so Timer 0 can start pulling samples immediately.
    for (int i=0; i<8; ++i) fifo = clip.first[i];
    source = reinterpret_cast<uint32_t>(clip.first+8);
    destination = reinterpret_cast<uint32_t>(&fifo);
    control = FifoDma;
}

void restartMusic() {
    start(Music,REG_FIFO_A,REG_DMA1SAD,REG_DMA1DAD,REG_DMA1CNT,SDS_ARESET);
    musicClock = REG_TM1D;
    musicRemaining = Music.samples();
}

void stopEffect() {
    REG_DMA2CNT = 0;
    effectPlaying = false;
    routing(SDS_BRESET);
}

} // namespace

void initAudio() {
    REG_SNDSTAT = SSTAT_ENABLE;
    REG_SNDBIAS = 0x0200;
    REG_SNDDMGCNT = 0;
    REG_TM0CNT = REG_TM1CNT = 0;
    REG_TM1D = 0;
    REG_TM1CNT = TM_ENABLE | TM_CASCADE;
    REG_TM0D = 65536-1024;  // 16,384 PCM samples per second.
    effectsOn = musicOn = true;
    restartMusic();
    REG_TM0CNT = TM_ENABLE;
}

// The VBlank IRQ services both streams even while the editor is drawing.
void updateAudio() {
    const uint16_t now = REG_TM1D;
    if (musicOn) {
        const unsigned elapsed = uint16_t(now-musicClock);
        musicClock = now;
        if (elapsed >= musicRemaining) restartMusic();
        else musicRemaining -= elapsed;
    }
    if (effectPlaying && int16_t(now-effectEnd) >= 0) stopEffect();
}

bool soundEnabled() { return effectsOn; }
bool musicEnabled() { return musicOn; }

void setSoundEnabled(bool on) {
    const unsigned ime = REG_IME;
    REG_IME = 0;
    effectsOn = on;
    if (!on) stopEffect();
    REG_IME = ime;
}

void setMusicEnabled(bool on) {
    if (on == musicOn) return;
    const unsigned ime = REG_IME;
    REG_IME = 0;
    musicOn = on;
    if (on) restartMusic();
    else {
        REG_DMA1CNT = 0;
        routing(SDS_ARESET);
    }
    REG_IME = ime;
}

void playSound(Sound sound) {
    if (!effectsOn) return;
    const unsigned ime = REG_IME;
    REG_IME = 0;
    const Clip clip = Effects[int(sound)];
    effectPlaying = true;
    start(clip,REG_FIFO_B,REG_DMA2SAD,REG_DMA2DAD,REG_DMA2CNT,SDS_BRESET);
    effectEnd = REG_TM1D+clip.samples();
    REG_IME = ime;
}

} // namespace nano
