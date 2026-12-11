//
// RT64
//

#pragma once

#include "shared/rt64_hlsl.h"

#ifdef HLSL_CPU
namespace interop {
#endif
    struct RasterParams {
        uint renderIndex;
#ifdef TK64_MOBILE
        // TK64: what the vertex shader needs from the draw call, so it reads no storage buffer. Mobile drivers may offer
        // none to the vertex stage (Panfrost, docs/specs/storage-buffer-limits.md).
        uint vsRect;
        uint vsFixedDepth;
        float vsFixedDepthValue;
#else
        // TK64: material shading mode of the material ubershader (docs/specs/materials.md): 0 none, 1 debug normals,
        // 2 debug world positions. Ignored by every other raster shader.
        uint materialMode;
        uint2 padding;
#endif
        float2 screenScale;
        float2 screenOffset;
    };
#ifdef HLSL_CPU
};
#endif