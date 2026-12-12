#pragma once

#include <cstdint>

namespace nano {

enum class Sound : uint8_t { Navigate, Confirm, Back, Reject };

void initAudio();
void updateAudio();
void playSound(Sound sound);
bool soundEnabled();
void setSoundEnabled(bool enabled);
bool musicEnabled();
void setMusicEnabled(bool enabled);

} // namespace nano
