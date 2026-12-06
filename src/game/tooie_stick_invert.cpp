#include "tooie_stick_invert.h"

#include <atomic>

namespace tooie_stick_invert {
namespace {
// Byte 0: flying and swimming, byte 1: first person. Published by the config thread, read on the game thread.
std::atomic_uint32_t modes{kNativeMode | (kNativeMode << 8)};
thread_local Context active = Context::None;

unsigned shift(Context context) { return context == Context::FirstPerson ? 8 : 0; }
}

void set_mode(Context context, unsigned mode) {
    if (context == Context::None) return;
    const uint32_t mask = 3u << shift(context);
    const uint32_t value = (mode & 3u) << shift(context);
    uint32_t previous = modes.load();
    while (!modes.compare_exchange_weak(previous, (previous & ~mask) | value)) {}
}

unsigned flip_mask(Context context) {
    if (context == Context::None) return 0;
    return ((modes.load() >> shift(context)) & 3u) ^ kNativeMode;
}

Context current() { return active; }

Scope::Scope(Context context) : previous(active) { active = context; }
Scope::~Scope() { active = previous; }

float filter_x(float value) { return (flip_mask(active) & 1u) ? -value : value; }
float filter_y(float value) { return (flip_mask(active) & 2u) ? -value : value; }
}
