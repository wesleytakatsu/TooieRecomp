#include "tooie_stick_invert.h"

#include <cstddef>
#include <iterator>
#include <utility>

#include "recomp.h"
#include "funcs.h"
#include "librecomp/overlays.hpp"

// Who reads the stick axes (all calls go through the function lookup, PROVEN from RecompiledFuncs):
// - flight: bafly entrypoints 9 (X -> yaw) and 10 (Y -> pitch), shared by bsbfly, bskazfly, bskazglide and
//   bsbeefly; bsbeefly 80800480 (bee yaw); bsbfly 80800C38 and bskazfly 80800BDC (X and -Y into a
//   camera-relative direction, role UNKNOWN, only reached from flight states);
// - swimming: baswim entrypoints 11 (X -> yaw) and 12 (Y -> pitch), shared by bsbswim and bsbanswim;
//   bskaztorpedo 8080016C/8080024C and bssub 80800634/80800768 (their own X/Y steering);
// - first person: bafpctrl 808002A4, bsfirstp 80804848 and baeggaim 808000B4 (X and Y).
// Overlay-local readers are covered by scoping every entrypoint of their overlay; the core thunks are resident
// (8 bytes apart from entrypoint 0). The only core reader, func_8009CFE8 via func_8009D088, is kept native.
namespace {
using tooie_stick_invert::Context;
using tooie_stick_invert::Scope;

#define EP(ovl, n) _##ovl##_entrypoint_##n
constexpr recomp_func_t* kBsbfly[] = {
    EP(bsbfly, 0), EP(bsbfly, 1), EP(bsbfly, 2), EP(bsbfly, 3), EP(bsbfly, 4),
    EP(bsbfly, 5), EP(bsbfly, 6), EP(bsbfly, 7), EP(bsbfly, 8), EP(bsbfly, 9)};
constexpr recomp_func_t* kBskazfly[] = {
    EP(bskazfly, 0), EP(bskazfly, 1), EP(bskazfly, 2), EP(bskazfly, 3), EP(bskazfly, 4),
    EP(bskazfly, 5), EP(bskazfly, 6), EP(bskazfly, 7), EP(bskazfly, 8), EP(bskazfly, 9)};
constexpr recomp_func_t* kBsbeefly[] = {
    EP(bsbeefly, 0), EP(bsbeefly, 1), EP(bsbeefly, 2), EP(bsbeefly, 3), EP(bsbeefly, 4)};
constexpr recomp_func_t* kBafly[] = {EP(bafly, 9), EP(bafly, 10)};
constexpr recomp_func_t* kBaswim[] = {EP(baswim, 11), EP(baswim, 12)};
constexpr recomp_func_t* kBskaztorpedo[] = {
    EP(bskaztorpedo, 0), EP(bskaztorpedo, 1), EP(bskaztorpedo, 2), EP(bskaztorpedo, 3),
    EP(bskaztorpedo, 4), EP(bskaztorpedo, 5), EP(bskaztorpedo, 6), EP(bskaztorpedo, 7)};
constexpr recomp_func_t* kBssub[] = {
    EP(bssub, 0), EP(bssub, 1), EP(bssub, 2), EP(bssub, 3),
    EP(bssub, 4), EP(bssub, 5), EP(bssub, 6), EP(bssub, 7)};
constexpr recomp_func_t* kBsfirstp[] = {
    EP(bsfirstp, 0), EP(bsfirstp, 1), EP(bsfirstp, 2), EP(bsfirstp, 3), EP(bsfirstp, 4),
    EP(bsfirstp, 5), EP(bsfirstp, 6), EP(bsfirstp, 7), EP(bsfirstp, 8), EP(bsfirstp, 9),
    EP(bsfirstp, 10), EP(bsfirstp, 11), EP(bsfirstp, 12), EP(bsfirstp, 13), EP(bsfirstp, 14),
    EP(bsfirstp, 15), EP(bsfirstp, 16), EP(bsfirstp, 17), EP(bsfirstp, 18), EP(bsfirstp, 19),
    EP(bsfirstp, 20), EP(bsfirstp, 21), EP(bsfirstp, 22), EP(bsfirstp, 23), EP(bsfirstp, 24),
    EP(bsfirstp, 25), EP(bsfirstp, 26), EP(bsfirstp, 27), EP(bsfirstp, 28), EP(bsfirstp, 29),
    EP(bsfirstp, 30), EP(bsfirstp, 31), EP(bsfirstp, 32), EP(bsfirstp, 33), EP(bsfirstp, 34),
    EP(bsfirstp, 35), EP(bsfirstp, 36), EP(bsfirstp, 37)};
constexpr recomp_func_t* kBafpctrl[] = {
    EP(bafpctrl, 0), EP(bafpctrl, 1), EP(bafpctrl, 2), EP(bafpctrl, 3), EP(bafpctrl, 4),
    EP(bafpctrl, 5), EP(bafpctrl, 6), EP(bafpctrl, 7), EP(bafpctrl, 8), EP(bafpctrl, 9),
    EP(bafpctrl, 10), EP(bafpctrl, 11), EP(bafpctrl, 12), EP(bafpctrl, 13), EP(bafpctrl, 14),
    EP(bafpctrl, 15), EP(bafpctrl, 16), EP(bafpctrl, 17), EP(bafpctrl, 18), EP(bafpctrl, 19)};
constexpr recomp_func_t* kBaeggaim[] = {
    EP(baeggaim, 0), EP(baeggaim, 1), EP(baeggaim, 2), EP(baeggaim, 3)};
#undef EP

template <Context C, recomp_func_t* const* Table, size_t I>
void scoped(uint8_t* rdram, recomp_context* ctx) {
    Scope scope(C);
    Table[I](rdram, ctx);
}

template <Context C, recomp_func_t* const* Table, size_t... I>
void install(uint32_t first_thunk, std::index_sequence<I...>) {
    (recomp::overlays::add_loaded_function(static_cast<int32_t>(first_thunk + 8u * I), &scoped<C, Table, I>), ...);
}

void stick_x(uint8_t* rdram, recomp_context* ctx) {
    bastick_getX(rdram, ctx);
    ctx->f0.fl = tooie_stick_invert::filter_x(ctx->f0.fl);
}

void stick_y(uint8_t* rdram, recomp_context* ctx) {
    bastick_getY(rdram, ctx);
    ctx->f0.fl = tooie_stick_invert::filter_y(ctx->f0.fl);
}

void native_8009D088(uint8_t* rdram, recomp_context* ctx) {
    Scope scope(Context::None);
    func_8009D088(rdram, ctx);
}
}

#define TOOIE_SCOPE(context, table, first_thunk) \
    install<context, table>(first_thunk, std::make_index_sequence<std::size(table)>{})

void tooie_stick_invert::install_hooks() {
    recomp::overlays::add_loaded_function(static_cast<int32_t>(0x8009EF28), stick_x);
    recomp::overlays::add_loaded_function(static_cast<int32_t>(0x8009EF34), stick_y);
    recomp::overlays::add_loaded_function(static_cast<int32_t>(0x8009D088), native_8009D088);
    TOOIE_SCOPE(Context::FlyingSwimming, kBsbfly, 0x80082950u);
    TOOIE_SCOPE(Context::FlyingSwimming, kBskazfly, 0x80083370u);
    TOOIE_SCOPE(Context::FlyingSwimming, kBsbeefly, 0x80082848u);
    TOOIE_SCOPE(Context::FlyingSwimming, kBafly, 0x80084C10u);
    TOOIE_SCOPE(Context::FlyingSwimming, kBaswim, 0x800852C0u);
    TOOIE_SCOPE(Context::FlyingSwimming, kBskaztorpedo, 0x80083760u);
    TOOIE_SCOPE(Context::FlyingSwimming, kBssub, 0x80083D40u);
    TOOIE_SCOPE(Context::FirstPerson, kBsfirstp, 0x80084288u);
    TOOIE_SCOPE(Context::FirstPerson, kBafpctrl, 0x80084C78u);
    TOOIE_SCOPE(Context::FirstPerson, kBaeggaim, 0x80084A90u);
}
#undef TOOIE_SCOPE
