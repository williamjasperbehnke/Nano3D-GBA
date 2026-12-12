#pragma once

#include "model.hpp"

namespace nano {

constexpr int BundledProjectCount = 3;

struct BundledProject {
    const char* name;
    const char* detail;
    void (*open)(Scene&);
};

extern const BundledProject BundledProjects[BundledProjectCount];

} // namespace nano
