#pragma once

#include <cstdint>

// Settings > General > Invert First Person View / Invert Flying & Swimming.
// The native readers of the control stick (bastick_getX 8009EF28 / bastick_getY 8009EF34) are filtered only
// while a flight, swimming or first-person routine runs (Scope); every other stick read stays native.
namespace tooie_stick_invert {
enum class Context : uint8_t { None, FlyingSwimming, FirstPerson };

// CameraInvertMode values: bit 0 = X, bit 1 = Y. The original game pitches flight, swimming and first-person
// view with the stick's Y axis inverted, so InvertY is the native control and the default of both options.
constexpr unsigned kNativeMode = 2;

void set_mode(Context context, unsigned mode);
// Axes to negate relative to the native read (bit 0 = X, bit 1 = Y); 0 with the native mode or no context.
unsigned flip_mask(Context context);
Context current();

// Innermost scope wins; the previous context is restored on exit.
class Scope {
public:
    explicit Scope(Context context);
    ~Scope();
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
private:
    Context previous;
};

float filter_x(float value);
float filter_y(float value);

// Registers the stick and scope wrappers in the function lookup (tooie_stick_invert_hook.cpp).
void install_hooks();
}
