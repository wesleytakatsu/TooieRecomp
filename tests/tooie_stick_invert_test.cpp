// Settings > General > Invert First Person View / Invert Flying & Swimming: flip policy and scope nesting.
#include "tooie_stick_invert.h"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>

using namespace tooie_stick_invert;

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static void defaults_are_native() {
    // InvertY (2) is the original control for both options: nothing is negated.
    for (Context c : {Context::None, Context::FlyingSwimming, Context::FirstPerson}) CHECK(flip_mask(c) == 0);
    Scope fly(Context::FlyingSwimming);
    CHECK(filter_x(0.5f) == 0.5f && filter_y(-0.25f) == -0.25f);
}

static void modes_flip_relative_to_native() {
    set_mode(Context::FlyingSwimming, 0); // None: push up = nose up, the opposite of native
    CHECK(flip_mask(Context::FlyingSwimming) == 2 && flip_mask(Context::FirstPerson) == 0);
    set_mode(Context::FlyingSwimming, 1); // Invert X: native Y undone, X flipped
    CHECK(flip_mask(Context::FlyingSwimming) == 3);
    set_mode(Context::FlyingSwimming, 3); // Invert Both: native Y kept, X flipped
    CHECK(flip_mask(Context::FlyingSwimming) == 1);
    set_mode(Context::FirstPerson, 0);
    CHECK(flip_mask(Context::FirstPerson) == 2 && flip_mask(Context::FlyingSwimming) == 1);
    set_mode(Context::None, 0); // ignored
    CHECK(flip_mask(Context::None) == 0);
    set_mode(Context::FlyingSwimming, 2);
    set_mode(Context::FirstPerson, 2);
}

static void scopes_nest_and_restore() {
    set_mode(Context::FlyingSwimming, 1); // flip X and Y
    set_mode(Context::FirstPerson, 0);    // flip Y only
    CHECK(current() == Context::None && filter_x(1.0f) == 1.0f && filter_y(1.0f) == 1.0f);
    {
        Scope fly(Context::FlyingSwimming);
        CHECK(filter_x(1.0f) == -1.0f && filter_y(1.0f) == -1.0f);
        {
            Scope aim(Context::FirstPerson); // aiming inside a flight state uses the first-person option
            CHECK(filter_x(1.0f) == 1.0f && filter_y(1.0f) == -1.0f);
            {
                Scope native(Context::None); // core reader kept native
                CHECK(filter_x(1.0f) == 1.0f && filter_y(1.0f) == 1.0f);
            }
            CHECK(current() == Context::FirstPerson);
        }
        CHECK(current() == Context::FlyingSwimming);
    }
    CHECK(current() == Context::None && filter_y(1.0f) == 1.0f);
    set_mode(Context::FlyingSwimming, 2);
    set_mode(Context::FirstPerson, 2);
}

int main() {
    defaults_are_native();
    modes_flip_relative_to_native();
    scopes_nest_and_restore();
    if (failures) return EXIT_FAILURE;
    std::puts("PASS: stick inversion defaults, per-option flips and scope nesting.");
    return EXIT_SUCCESS;
}
