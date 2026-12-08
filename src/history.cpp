#include <tonc.h>

#include "history.hpp"

namespace nano {

struct Entry {
    Object object;
    EditState state;
    uint8_t slot;
    bool first;
};

static EWRAM_BSS Entry entries[HistoryCapacity];
static int start, count, cursor;

void clearHistory() { start = count = cursor = 0; }

static Entry& at(int index) { return entries[(start+index)%HistoryCapacity]; }

static void reserve(int size) {
    count = cursor;
    while (count+size > HistoryCapacity) {
        int oldest = 1;
        while (oldest < count && !at(oldest).first) ++oldest;
        start = (start+oldest)%HistoryCapacity;
        count -= oldest;
    }
}

static void append(int slot, const Object& before, EditState state, bool first) {
    Entry& entry = at(count);
    entry.object = before;
    entry.state = state;
    entry.slot = slot;
    entry.first = first;
    cursor = ++count;
}

void remember(int slot, const Object& before, EditState state) {
    reserve(1);
    append(slot,before,state,true);
}

void remember(const Scene& scene, ObjectMask slots, EditState state) {
    if (!slots) return;
    reserve(objectCount(slots));
    bool first = true;
    for (int i=0; i<MaxObjects; ++i) {
        if (!(slots&objectBit(i))) continue;
        append(i,scene.objects[i],state,first);
        first = false;
    }
}

static void exchange(Entry& entry, Scene& scene) {
    Object& live = scene.objects[entry.slot];
    // Swap the object representation in place to keep the system stack small.
    auto* a = reinterpret_cast<unsigned char*>(&live);
    auto* b = reinterpret_cast<unsigned char*>(&entry.object);
    for (unsigned i=0; i<sizeof(Object); ++i) {
        const unsigned char previous = a[i];
        a[i] = b[i];
        b[i] = previous;
    }
}

static void exchangeState(Entry& entry, Scene& scene, EditState& state) {
    const EditState previous = state;
    state = entry.state;
    entry.state = previous;
    scene.active = state.active;
}

bool undo(Scene& scene, EditState& state) {
    if (cursor == 0) return false;
    do {
        exchange(at(--cursor),scene);
    } while (!at(cursor).first);
    exchangeState(at(cursor),scene,state);
    return true;
}

bool redo(Scene& scene, EditState& state) {
    if (cursor == count) return false;
    exchangeState(at(cursor),scene,state);
    do {
        exchange(at(cursor++),scene);
    } while (cursor < count && !at(cursor).first);
    return true;
}

int historyBytes() { return sizeof(entries); }

} // namespace nano
