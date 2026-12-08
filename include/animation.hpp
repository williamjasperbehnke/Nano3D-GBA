#pragma once

#include "model.hpp"

namespace nano {

int findKey(const Object& object, int frame);
bool hasKeySpace(const Object& object, int frame);
void setKey(Object& object, int frame, Pose pose);
void removeKey(Object& object, int index);
Pose animatedPose(const Object& object, int frame);
void animateShowcase(Scene& scene);

} // namespace nano
