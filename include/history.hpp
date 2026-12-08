#pragma once

#include "model.hpp"

namespace nano {

struct EditState {
    Selection selection;
    int8_t active;
    Mode mode;
    ObjectMask objects;
};

constexpr int HistoryCapacity = 24;
void clearHistory();
void remember(int slot, const Object& before, EditState state);
void remember(const Scene& scene, ObjectMask slots, EditState state);
bool undo(Scene& scene, EditState& state);
bool redo(Scene& scene, EditState& state);
int historyBytes();

} // namespace nano
