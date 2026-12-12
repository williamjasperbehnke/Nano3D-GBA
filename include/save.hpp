#pragma once

#include "model.hpp"

namespace nano {

constexpr int ProjectSlots = 3;
unsigned previewProjects(void (*drawProject)(int,Scene*));
void previewBundledProjects(void (*drawProject)(int,Scene*));
bool saveScene(const Scene& scene, int project);
bool loadScene(Scene& scene, int project);
bool loadLatestScene(Scene& scene, int& project);

} // namespace nano
