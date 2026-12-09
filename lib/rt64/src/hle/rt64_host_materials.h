//
// RT64 (TK64)
//
// Host-controlled materials of texture packs (docs/specs/materials.md). Off unless the host asks: a host that never calls
// this function renders exactly as RT64 did. Any thread. The shading changes at the next frame; material maps are loaded
// or released when the texture packs are loaded again, so the host reloads its packs after changing whether materials
// are on. Only D3D12 and Vulkan; elsewhere the request is kept but does nothing. TK64_MATERIALS=0 forces materials off
// and TK64_TEST_MATERIALS=1 forces them on, for testing.
//

#pragma once

#include <cstdint>

#include "tk64/tk64_material.h"

namespace RT64 {
    // 0: off. 1: on. 2: on, with the relighting ratio shown as gray (0.5 = unchanged), for checking the maps.
    inline void requestMaterials(uint32_t mode) {
        tk64::requestMaterials(mode);
    }

    // Scale of every material's strength (depth of the relief): 1 is the pack's own, 0 flat, up to 4. Default 1.
    inline void requestMaterialStrength(float scale) {
        tk64::requestMaterialStrengthScale(scale);
    }

    // Whether materials can be turned on in this run (D3D12 or Vulkan, no kill switch).
    inline bool materialsAvailable() {
        return tk64::materialsAvailable();
    }
};
