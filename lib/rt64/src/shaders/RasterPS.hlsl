//
// RT64
//

#include "shared/rt64_blender.h"
#include "shared/rt64_color_combiner.h"
#include "shared/rt64_raster_params.h"

#include "Depth.hlsli"
#include "FbRendererCommon.hlsli"
#include "Library.hlsli"
#include "Random.hlsli"
#include "TextureSampler.hlsli"

[[vk::push_constant]] ConstantBuffer<RasterParams> gConstants : register(b0, space0);

#if defined(MULTISAMPLING)
Texture2DMS<float> gBackgroundDepth : register(t2, space3);

float sampleBackgroundDepth(int2 pixelPos, uint sampleCount) {
    float v = gBackgroundDepth.Load(pixelPos, 0);
    if (sampleCount >= 2) {
        v += gBackgroundDepth.Load(pixelPos, 1);
    }

    if (sampleCount >= 4) {
        v += gBackgroundDepth.Load(pixelPos, 2);
        v += gBackgroundDepth.Load(pixelPos, 3);
    }

    if (sampleCount >= 8) {
        v += gBackgroundDepth.Load(pixelPos, 4);
        v += gBackgroundDepth.Load(pixelPos, 5);
        v += gBackgroundDepth.Load(pixelPos, 6);
        v += gBackgroundDepth.Load(pixelPos, 7);
    }

    return v / float(sampleCount);
}
#elif defined(DYNAMIC_RENDER_PARAMS) || defined(SPEC_CONSTANT_RENDER_PARAMS) || defined(LIBRARY)
Texture2D<float> gBackgroundDepth : register(t2, space3);

float sampleBackgroundDepth(int2 pixelPos, uint sampleCount) {
    return gBackgroundDepth.Load(int3(pixelPos, 0));
}
#endif

#if defined(TK64_MATERIALS) && !defined(TK64_MOBILE)
// TK64: material relighting (docs/specs/materials.md). The game already bakes its light into the shade color, so the
// normal map only rescales it by L(mapped normal) / L(geometric normal) under a default light: a flat map changes nothing.
static const uint MaterialModeLit = 3;
static const uint MaterialModeRatio = 4;
static const float MaterialRatioMax = 2.0f;

float tk64DefaultLight(float3 n) {
    // Default light (layer 1): a fixed world direction from above, tilted, plus a hemispherical sky.
    const float3 sunDirection = normalize(float3(0.35f, 1.0f, 0.25f));
    const float sky = 0.5f + 0.5f * n.y;
    return 0.25f + 0.15f * sky + 0.6f * max(dot(n, sunDirection), 0.0f);
}

float2 tk64SampleMaterialMap(uint textureIndex, uint cms, uint cmt, float2 uv, float2 ddxUV, float2 ddyUV) {
    const uint modeS = (cms & G_TX_MIRROR) ? 1 : ((cms & G_TX_CLAMP) ? 2 : 0);
    const uint modeT = (cmt & G_TX_MIRROR) ? 1 : ((cmt & G_TX_CLAMP) ? 2 : 0);
    TEXTURE_TYPE texture = TEXTURE_SELECT(textureIndex);
    switch (modeS * 3 + modeT) {
        case 0: return TEXTURE_SAMPLE_GRAD(texture, gLinearWrapWrapSampler, uv, ddxUV, ddyUV).rg;
        case 1: return TEXTURE_SAMPLE_GRAD(texture, gLinearWrapMirrorSampler, uv, ddxUV, ddyUV).rg;
        case 2: return TEXTURE_SAMPLE_GRAD(texture, gLinearWrapClampSampler, uv, ddxUV, ddyUV).rg;
        case 3: return TEXTURE_SAMPLE_GRAD(texture, gLinearMirrorWrapSampler, uv, ddxUV, ddyUV).rg;
        case 4: return TEXTURE_SAMPLE_GRAD(texture, gLinearMirrorMirrorSampler, uv, ddxUV, ddyUV).rg;
        case 5: return TEXTURE_SAMPLE_GRAD(texture, gLinearMirrorClampSampler, uv, ddxUV, ddyUV).rg;
        case 6: return TEXTURE_SAMPLE_GRAD(texture, gLinearClampWrapSampler, uv, ddxUV, ddyUV).rg;
        case 7: return TEXTURE_SAMPLE_GRAD(texture, gLinearClampMirrorSampler, uv, ddxUV, ddyUV).rg;
        default: return TEXTURE_SAMPLE_GRAD(texture, gLinearClampClampSampler, uv, ddxUV, ddyUV).rg;
    }
}

float4 tk64SampleMaterialMap4(uint textureIndex, uint cms, uint cmt, float2 uv, float2 ddxUV, float2 ddyUV) {
    const uint modeS = (cms & G_TX_MIRROR) ? 1 : ((cms & G_TX_CLAMP) ? 2 : 0);
    const uint modeT = (cmt & G_TX_MIRROR) ? 1 : ((cmt & G_TX_CLAMP) ? 2 : 0);
    TEXTURE_TYPE texture = TEXTURE_SELECT(textureIndex);
    switch (modeS * 3 + modeT) {
        case 0: return TEXTURE_SAMPLE_GRAD(texture, gLinearWrapWrapSampler, uv, ddxUV, ddyUV);
        case 1: return TEXTURE_SAMPLE_GRAD(texture, gLinearWrapMirrorSampler, uv, ddxUV, ddyUV);
        case 2: return TEXTURE_SAMPLE_GRAD(texture, gLinearWrapClampSampler, uv, ddxUV, ddyUV);
        case 3: return TEXTURE_SAMPLE_GRAD(texture, gLinearMirrorWrapSampler, uv, ddxUV, ddyUV);
        case 4: return TEXTURE_SAMPLE_GRAD(texture, gLinearMirrorMirrorSampler, uv, ddxUV, ddyUV);
        case 5: return TEXTURE_SAMPLE_GRAD(texture, gLinearMirrorClampSampler, uv, ddxUV, ddyUV);
        case 6: return TEXTURE_SAMPLE_GRAD(texture, gLinearClampWrapSampler, uv, ddxUV, ddyUV);
        case 7: return TEXTURE_SAMPLE_GRAD(texture, gLinearClampMirrorSampler, uv, ddxUV, ddyUV);
        default: return TEXTURE_SAMPLE_GRAD(texture, gLinearClampClampSampler, uv, ddxUV, ddyUV);
    }
}

// Scale from the vertex UVs to the replacement's normalized coordinates, and the offset (see sampleTexture()).
void tk64MaterialUVTransform(OtherMode otherMode, RenderFlags renderFlags, const RDPTile rdpTile, const GPUTile gpuTile, out float2 uvScale, out float2 uvOffset) {
    const bool applyCorrection = (otherMode.textPersp() != G_TP_PERSP) && !renderFlagRect(renderFlags);
    const float perspCorrectionMod = applyCorrection ? 0.5f : 1.0f;
    const float2 textureSize = max(gpuTile.textureDimensions.xy, float2(1.0f, 1.0f));
    uvScale = perspCorrectionMod * float2(rdpTile.shifts, rdpTile.shiftt) * gpuTile.tcScale / textureSize;
    uvOffset = -((float2(rdpTile.uls, rdpTile.ult) * gpuTile.ulScale) / 4.0f) / textureSize;
    if (gpuTileFlagShiftedByHalf(gpuTile.flags)) {
        uvOffset += (0.5f * gpuTile.tcScale) / textureSize;
    }

    // The maps cover the same image as the color, margins included (docs/specs/texture-margins.md).
    if (gpuTileFlagHasMargin(gpuTile.flags)) {
        uvOffset += (gpuTileMarginStart(gpuTile.flags) * gpuTile.tcScale) / textureSize;
    }
}

// Parallax occlusion mapping: the offset, in vertex UV units, from where the eye ray enters the surface to where it
// meets the height in the ORM map's alpha (white = top). GPUTile::padding2 holds that map's descriptor index + 1 in the
// low 16 bits and the depth (fraction of the texture's width, over MaterialParallaxDepthRange) in the high 16 bits.
static const float MaterialParallaxDepthRange = 0.25f;

float2 tk64ParallaxOffset(OtherMode otherMode, RenderFlags renderFlags, float2 vertexUV, float2 ddxVertexUV, float2 ddyVertexUV,
    const RDPTile rdpTile, const GPUTile gpuTile, float3 worldPos, float3 worldPosDx, float3 worldPosDy, float4 eye)
{
    float2 uvScale, uvOffset;
    tk64MaterialUVTransform(otherMode, renderFlags, rdpTile, gpuTile, uvScale, uvOffset);
    const float2 uv = vertexUV * uvScale + uvOffset;
    const float2 du1 = ddxVertexUV * uvScale;
    const float2 du2 = ddyVertexUV * uvScale;

    // Surface derivatives along the normalized U and V from the screen derivatives.
    const float det = du1.x * du2.y - du2.x * du1.y;
    if (!(abs(det) > 1e-20f)) {
        return float2(0.0f, 0.0f);
    }

    const float3 dPdu = (worldPosDx * du2.y - worldPosDy * du1.y) / det;
    const float3 dPdv = (worldPosDy * du1.x - worldPosDx * du2.x) / det;
    const float3 normalCross = cross(worldPosDy, worldPosDx);
    const float normalLength = length(normalCross);
    const float uLength = length(dPdu);
    if (!(normalLength > 0.0f) || !(uLength > 0.0f)) {
        return float2(0.0f, 0.0f);
    }

    // Towards the camera; the face normal faces the camera.
    const float3 normal = normalCross / normalLength;
    const float3 toEye = (eye.w > 0.5f) ? (eye.xyz - worldPos) : eye.xyz;
    const float toEyeLength = length(toEye);
    if (!(toEyeLength > 0.0f)) {
        return float2(0.0f, 0.0f);
    }

    const float3 view = toEye / toEyeLength;
    const float viewUp = max(dot(view, normal), 0.2f);

    // The view in the (U, V) basis of the surface, then the UV shift of the whole depth.
    const float3 viewPlane = view - normal * dot(view, normal);
    const float g11 = dot(dPdu, dPdu);
    const float g12 = dot(dPdu, dPdv);
    const float g22 = dot(dPdv, dPdv);
    const float gDet = g11 * g22 - g12 * g12;
    if (!(gDet > 0.0f)) {
        return float2(0.0f, 0.0f);
    }

    const float r1 = dot(dPdu, viewPlane);
    const float r2 = dot(dPdv, viewPlane);
    const float2 viewUV = float2(g22 * r1 - g12 * r2, g11 * r2 - g12 * r1) / gDet;
    const float depth = float(gpuTile.padding2 >> 16) / 65535.0f * MaterialParallaxDepthRange;
    const float depthWorld = depth * uLength;
    const float2 fullShift = -viewUV * (depthWorld / viewUp);

    // March down from the top in layers, more of them at grazing angles; refine between the last two.
    const uint heightIndex = (gpuTile.padding2 & 0xFFFFU) - 1U;
    const float layerCount = lerp(32.0f, 8.0f, viewUp);
    const float layerStep = 1.0f / layerCount;
    float layerDepth = 0.0f;
    float2 currentUV = uv;
    float surfaceDepth = 1.0f - tk64SampleMaterialMap4(heightIndex, rdpTile.cms, rdpTile.cmt, currentUV, du1, du2).a;
    float previousLayerDepth = 0.0f;
    float previousSurfaceDepth = surfaceDepth;
    [loop]
    for (uint i = 0; (i < 32) && (layerDepth < surfaceDepth); i++) {
        previousLayerDepth = layerDepth;
        previousSurfaceDepth = surfaceDepth;
        layerDepth += layerStep;
        currentUV = uv + fullShift * layerDepth;
        surfaceDepth = 1.0f - tk64SampleMaterialMap4(heightIndex, rdpTile.cms, rdpTile.cmt, currentUV, du1, du2).a;
        if (layerDepth >= 1.0f) {
            break;
        }
    }

    const float after = surfaceDepth - layerDepth;
    const float before = previousSurfaceDepth - previousLayerDepth;
    const float weight = (abs(before - after) > 1e-6f) ? saturate(before / (before - after)) : 1.0f;
    const float hitDepth = lerp(previousLayerDepth, layerDepth, weight);
    const float2 shiftUV = fullShift * hitDepth;
    return all(isfinite(shiftUV)) ? (shiftUV / max(abs(uvScale), float2(1e-12f, 1e-12f)) * sign(uvScale)) : float2(0.0f, 0.0f);
}

// Ratio for the shade color from the normal map of TEXEL0's tile. GPUTile::padding0 holds the map's descriptor index + 1
// (bit 31: green points down), padding1 the strength as float bits.
float tk64MaterialRatio(OtherMode otherMode, RenderFlags renderFlags, float2 vertexUV, float2 ddxVertexUV, float2 ddyVertexUV,
    const RDPTile rdpTile, const GPUTile gpuTile, float3 worldPosDx, float3 worldPosDy)
{
    // Normalized coordinates of the replacement, as sampleTexture() places the texel coordinates.
    const bool applyCorrection = (otherMode.textPersp() != G_TP_PERSP) && !renderFlagRect(renderFlags);
    const float perspCorrectionMod = applyCorrection ? 0.5f : 1.0f;
    const float2 textureSize = max(gpuTile.textureDimensions.xy, float2(1.0f, 1.0f));
    const float2 uvScale = perspCorrectionMod * float2(rdpTile.shifts, rdpTile.shiftt) * gpuTile.tcScale / textureSize;
    float2 uv = vertexUV * uvScale;
    if (gpuTileFlagShiftedByHalf(gpuTile.flags)) {
        uv += (0.5f * gpuTile.tcScale) / textureSize;
    }

    uv -= ((float2(rdpTile.uls, rdpTile.ult) * gpuTile.ulScale) / 4.0f) / textureSize;
    if (gpuTileFlagHasMargin(gpuTile.flags)) {
        uv += (gpuTileMarginStart(gpuTile.flags) * gpuTile.tcScale) / textureSize;
    }

    const float2 ddxUV = ddxVertexUV * uvScale;
    const float2 ddyUV = ddyVertexUV * uvScale;

    // Tangent-space normal from the two channels (128 is exactly flat), Z rebuilt, strength on the slope.
    const uint mapIndex = (gpuTile.padding0 & 0x7FFFFFFFU) - 1U;
    const float2 mapValue = tk64SampleMaterialMap(mapIndex, rdpTile.cms, rdpTile.cmt, uv, ddxUV, ddyUV);
    float2 slope = clamp((mapValue * 255.0f - 128.0f) / 127.0f, -1.0f, 1.0f);
    if (all(slope == 0.0f)) {
        return 1.0f;
    }

    // Texture V grows down the image: a +Y up (OpenGL) map points its green against V.
    if ((gpuTile.padding0 & 0x80000000U) == 0) {
        slope.y = -slope.y;
    }

    const float slopeZ = sqrt(saturate(1.0f - dot(slope, slope)));
    const float3 tangentNormal = normalize(float3(slope * asfloat(gpuTile.padding1), slopeZ));

    // Cotangent frame from the derivatives of the world position and the UVs, no tangent buffer.
    const float3 frameNormalCross = cross(worldPosDx, worldPosDy);
    const float frameNormalLength = length(frameNormalCross);
    if (!(frameNormalLength > 0.0f)) {
        return 1.0f;
    }

    const float3 frameNormal = frameNormalCross / frameNormalLength;
    const float3 dp2perp = cross(worldPosDy, frameNormal);
    const float3 dp1perp = cross(frameNormal, worldPosDx);
    const float3 tangent = dp2perp * ddxUV.x + dp1perp * ddyUV.x;
    const float3 bitangent = dp2perp * ddxUV.y + dp1perp * ddyUV.y;
    const float frameScaleSquared = max(dot(tangent, tangent), dot(bitangent, bitangent));
    if (!(frameScaleSquared > 0.0f)) {
        return 1.0f;
    }

    // The geometric normal faces the camera (the debug view's face normal).
    const float frameScale = rsqrt(frameScaleSquared);
    const float3 geometricNormal = -frameNormal;
    const float3 mappedNormal = normalize(tangent * (frameScale * tangentNormal.x) + bitangent * (frameScale * tangentNormal.y) + geometricNormal * tangentNormal.z);
    const float ratio = tk64DefaultLight(mappedNormal) / max(tk64DefaultLight(geometricNormal), 1e-3f);
    return isfinite(ratio) ? clamp(ratio, 0.0f, MaterialRatioMax) : 1.0f;
}
#endif

LIBRARY_EXPORT bool RasterPS(const RenderParams rp, float4 vertexPosition, float2 vertexUV, float4 vertexSmoothColor, float4 vertexFlatColor,
    bool isFrontFace, out float4 resultColor, out float4 resultAlpha
#if defined(TK64_MATERIALS) && !defined(TK64_MOBILE)
    , float3 worldPos, float3 worldPosDx, float3 worldPosDy, float4 eye, out float materialRatio
#endif
    )
{
#if defined(TK64_MATERIALS) && !defined(TK64_MOBILE)
    materialRatio = 1.0f;
#endif
    const OtherMode otherMode = { rp.omL, rp.omH };
#if defined(DYNAMIC_RENDER_PARAMS)
    if ((otherMode.cycleType() != G_CYC_COPY) && renderFlagCulling(rp.flags) && isFrontFace) {
        return false;
    }
#endif
    
    const uint instanceIndex = instanceRenderIndices[gConstants.renderIndex].instanceIndex;
    const float4 vertexColor = renderFlagSmoothShade(rp.flags) ? vertexSmoothColor : float4(vertexFlatColor.rgb, vertexSmoothColor.a);
    const ColorCombiner colorCombiner = { rp.ccL, rp.ccH };
    const bool depthClampNear = renderFlagNoN(rp.flags);
    const bool depthDecal = (otherMode.zMode() == ZMODE_DEC);
    const bool zSourcePrim = (otherMode.zSource() == G_ZS_PRIM);
    int2 pixelPosSeed = floor(vertexPosition.xy);
    uint randomSeed = initRand(FrParams.frameCount, instanceIndex * pixelPosSeed.y * pixelPosSeed.x, 16); // TODO: Review seed.

    // The F3D family of microcodes has a bug where polygons are clipped earlier than expected despite the depth being computed
    // in a wider range of values. Not accounting for this can lead to geometry showing up that should otherwise be invisible.
    // This max range was determined by using a test ROM against an LLE implementation.
    // FIXME: This should be turned off for non-F3D microcodes.
    const bool simulateDepthClipF3D = true;
    const float MaxDepth = simulateDepthClipF3D && !renderFlagRect(rp.flags) && !zSourcePrim ? (1022.0f / 1024.0f) : 1.0f;
    
    // FIXME: This can be implemented by checking feature support for the API and embedding the depth bounds into the pipeline.
    const bool pipelineDepthBounds = false;
    
    // Handle no-nearclipping by clamping the minimum depth and manually clipping above the maximum.
    if (depthClampNear) {
        // Since depth clip is disabled on the PSO so near clip can be ignored, we manually clip any values above the allowed depth.
        if (vertexPosition.z > MaxDepth) {
            return false;
        }
    }
    // Do depth clipping manually on the fragment shader if pipeline's depth bounds are not being used due to lack of hardware support.
    else if (!pipelineDepthBounds) {
        if ((vertexPosition.z < 0.0f) || (vertexPosition.z > MaxDepth)) {
            return false;
        }
    }

    if (depthDecal) {
        // Sample the depth buffer for this pixel to compare for the decal check.
        int2 pixelPos = floor(vertexPosition.xy);
        uint sampleCount = 1U << renderFlagSampleCount(rp.flags);
        float surfaceDepth = sampleBackgroundDepth(pixelPos, sampleCount);

        // Calculate the decal depth tolerance based on the depth derivatives (or the prim dz value if prim depth source is enabled).
        float dz;
        if (zSourcePrim) {
            dz = instanceRDPParams[instanceIndex].primDepth.y;
        }
        else {
            dz = (abs(ddx(vertexPosition.z)) + abs(ddy(vertexPosition.z))) * FbParams.resolutionScale.y;
        }

        // Perform the decal depth tolerance check.
        const float DepthTolerance = max(CoplanarDepthTolerance(surfaceDepth), dz);
        const float pixelDepth = select(depthClampNear, max(vertexPosition.z, 0.0f), vertexPosition.z);
        if (abs(pixelDepth - surfaceDepth) > DepthTolerance) {
            return false;
        }
    }
    
    float2 ddxVertexUV = ddx(vertexUV);
    float2 ddyVertexUV = ddy(vertexUV);
    float2 lowResUV = vertexUV;
    if (!renderFlagUpscale2D(rp.flags)) {
        float2 screenPos = floor(vertexPosition.xy);
        screenPos.x += FbParams.horizontalMisalignment;
        lowResUV -= fmod(screenPos.xy, FbParams.resolutionScale.yy) * float2(ddxVertexUV.x, ddyVertexUV.y);
    }
    
    int tileIndex0 = 0;
    int tileIndex1 = 1;
    float lodFraction;
    float lodScale = 1.0f;
    if (!renderFlagUpscaleLOD(rp.flags)) {
        lodScale = FbParams.resolutionScale.y;
    }
    
    computeLOD(otherMode, instanceRenderIndices[gConstants.renderIndex].rdpTileCount, instanceRDPParams[instanceIndex].primLOD, lodScale, ddxVertexUV, ddyVertexUV, tileIndex0, tileIndex1, lodFraction);

#if defined(TK64_MATERIALS) && !defined(TK64_MOBILE)
    // TK64: parallax moves every texture lookup of the pixel to where the eye ray meets the height of TEXEL0's map.
    if ((gConstants.materialMode >= MaterialModeLit) && renderFlagUsesTexture0(rp.flags)) {
        const uint parallaxTileIndex = instanceRenderIndices[gConstants.renderIndex].rdpTileIndex + tileIndex0;
        const GPUTile parallaxGpuTile = GPUTiles[parallaxTileIndex];
        if ((parallaxGpuTile.padding2 != 0) && gpuTileFlagHighRes(parallaxGpuTile.flags)) {
            RDPTile parallaxRdpTile = RDPTiles[parallaxTileIndex];
            if (!renderFlagDynamicTiles(rp.flags)) {
                parallaxRdpTile.cms = renderCMS0(rp.flags);
                parallaxRdpTile.cmt = renderCMT0(rp.flags);
            }

            const float2 parallaxShift = tk64ParallaxOffset(otherMode, rp.flags, vertexUV, ddxVertexUV, ddyVertexUV, parallaxRdpTile, parallaxGpuTile, worldPos, worldPosDx, worldPosDy, eye);
            vertexUV += parallaxShift;
            lowResUV += parallaxShift;
        }
    }
#endif

    float4 texVal0 = float4(0.0f, 0.0f, 0.0f, 1.0f);
    float4 texVal1 = float4(0.0f, 0.0f, 0.0f, 1.0f);
    if (renderFlagUsesTexture0(rp.flags)) {
        const uint globalTileIndex = instanceRenderIndices[gConstants.renderIndex].rdpTileIndex + tileIndex0;
        RDPTile rdpTile = RDPTiles[globalTileIndex];
        if (!renderFlagDynamicTiles(rp.flags)) {
            rdpTile.cms = renderCMS0(rp.flags);
            rdpTile.cmt = renderCMT0(rp.flags);
            rdpTile.nativeSampler = renderFlagNativeSampler0(rp.flags);
        }
        
        const GPUTile gpuTile = GPUTiles[globalTileIndex];
        const float2 textureUV = gpuTileFlagHighRes(gpuTile.flags) ? vertexUV : lowResUV;
        texVal0 = sampleTexture(otherMode, rp.flags, textureUV, ddxVertexUV, ddyVertexUV, rdpTile, gpuTile, false);
#if defined(TK64_MATERIALS) && !defined(TK64_MOBILE)
        if ((gConstants.materialMode >= MaterialModeLit) && (gpuTile.padding0 != 0) && gpuTileFlagHighRes(gpuTile.flags)) {
            materialRatio = tk64MaterialRatio(otherMode, rp.flags, vertexUV, ddxVertexUV, ddyVertexUV, rdpTile, gpuTile, worldPosDx, worldPosDy);
        }
#endif
    }
    
    if (renderFlagUsesTexture1(rp.flags)) {
        const bool oneCycleHardwareBug = (otherMode.cycleType() == G_CYC_1CYCLE);
        const uint globalTileIndex = instanceRenderIndices[gConstants.renderIndex].rdpTileIndex + (oneCycleHardwareBug ? tileIndex0 : tileIndex1);
        RDPTile rdpTile = RDPTiles[globalTileIndex];
        if (!renderFlagDynamicTiles(rp.flags)) {
            rdpTile.cms = oneCycleHardwareBug ? renderCMS0(rp.flags) : renderCMS1(rp.flags);
            rdpTile.cmt = oneCycleHardwareBug ? renderCMT0(rp.flags) : renderCMT1(rp.flags);
            rdpTile.nativeSampler = oneCycleHardwareBug ? renderFlagNativeSampler0(rp.flags) : renderFlagNativeSampler1(rp.flags);
        }
        
        const GPUTile gpuTile = GPUTiles[globalTileIndex];
        const float2 textureUV = gpuTileFlagHighRes(gpuTile.flags) ? vertexUV : lowResUV;
        const uint nativeSampler = renderFlagNativeSampler1(rp.flags);
        texVal1 = sampleTexture(otherMode, rp.flags, textureUV, ddxVertexUV, ddyVertexUV, rdpTile, gpuTile, oneCycleHardwareBug);
    }
    
    // Color combiner.
    float4 shadeColor = vertexColor;
#if defined(TK64_MATERIALS) && !defined(TK64_MOBILE)
    // TK64: relight only the color of the shade; its alpha carries fog and coverage.
    if (gConstants.materialMode == MaterialModeLit) {
        shadeColor.rgb *= materialRatio;
    }
#endif
    float4 combinerColor;
    float alphaCompareValue;
    ColorCombiner::Inputs ccInputs;
    ccInputs.otherMode = otherMode;
    ccInputs.alphaOnly = false;
    ccInputs.texVal0 = texVal0;
    ccInputs.texVal1 = texVal1;
    ccInputs.primColor = instanceRDPParams[instanceIndex].primColor;
    ccInputs.shadeColor = shadeColor;
    ccInputs.envColor = instanceRDPParams[instanceIndex].envColor;
    ccInputs.keyCenter = instanceRDPParams[instanceIndex].keyCenter;
    ccInputs.keyScale = instanceRDPParams[instanceIndex].keyScale;
    ccInputs.lodFraction = lodFraction;
    ccInputs.primLodFrac = instanceRDPParams[instanceIndex].primLOD.x;
    ccInputs.noise = nextRand(randomSeed);
    ccInputs.K4 = (instanceRDPParams[instanceIndex].convertK[4] / 255.0f);
    ccInputs.K5 = (instanceRDPParams[instanceIndex].convertK[5] / 255.0f);
    colorCombiner.run(ccInputs, combinerColor, alphaCompareValue);
    
#if 0
    // Alpha dither.
    // TODO: To avoid increasing the alpha values here, the only viable choice would be to drop the precision down to 5-bit.
    // Since we'd rather keep the full precision of the alpha channel from the texture, this step is ignored for now.
    if (otherMode.alphaDither() != G_AD_DISABLE) {
        uint rgbDither = (otherMode.rgbDither() >> G_MDSFT_RGBDITHER) & 0x3;
        uint alphaDither = (otherMode.alphaDither() >> G_MDSFT_ALPHADITHER) & 0x3;
        float alphaDitherFloat = (AlphaDitherValue(rgbDither, alphaDither, floor(vertexPosition.xy), randomSeed) / 255.0f);
        if (!otherMode.alphaCvgSel()) {
            combinerColor.a += alphaDitherFloat;
        }
        
        shadeColor.a += alphaDitherFloat;
        alphaCompareValue += alphaDitherFloat;
    }
#endif
    
    // Alpha compare.
    if (otherMode.alphaCompare() == G_AC_DITHER) {
        if (alphaCompareValue < nextRand(randomSeed)) {
            return false;
        }
    }
    else if (otherMode.alphaCompare() == G_AC_THRESHOLD) {
        if (alphaCompareValue < instanceRDPParams[instanceIndex].blendColor.a) {
            return false;
        }
    }
    
    // Compute coverage estimation.
    const bool usesHDR = renderFlagUsesHDR(rp.flags);
    const float cvgRange = usesHDR ? 65535.0f : 255.0f;
    float resultCvg = (8.0f / cvgRange) * (otherMode.cvgXAlpha() ? combinerColor.a : 1.0f);
    
    // Discard all pixels without coverage.
    const float CoverageThreshold = 1.0f / cvgRange;
    if (resultCvg < CoverageThreshold) {
        return false;
    }
    
    // Add the blender if it can be replicated with simple emulation.
    Blender::Inputs blInputs;
    blInputs.blendColor = instanceRDPParams[instanceIndex].blendColor;
    blInputs.fogColor = instanceRDPParams[instanceIndex].fogColor;
    blInputs.shadeAlpha = shadeColor.a;
    resultColor = Blender::run(otherMode, rp.flags, blInputs, combinerColor, false);
    resultAlpha = 1.0f;
    
    // When using alpha blending, we store the blending factor into the dedicated output so the main one can be used for coverage.
    const bool alphaBlend = (otherMode.cycleType() != G_CYC_COPY) && Blender::usesAlphaBlend(otherMode);
    if (alphaBlend) {
        resultAlpha.a = resultColor.a;
    }
    
    // Preserve the value in the destination.
    if (otherMode.cvgDst() == CVG_DST_SAVE) {
        resultColor.a = 0.0f;
    }
    // Write a full coverage value regardless of the computed coverage.
    else if (otherMode.cvgDst() == CVG_DST_FULL) {
        resultColor.a = 7.0f / cvgRange;
    }
    // Write the coverage value clamped to the full value allowed.
    else if (otherMode.cvgDst() == CVG_DST_CLAMP) {
        resultColor.a = min(resultCvg, 7.0f / cvgRange);
    }
    // Write out the computed coverage. It'll be added on wrap mode.
    else {
        resultColor.a = resultCvg;
    }
    
    // Add highlight color to the last step.
    uint highlightColorUint = instanceRenderIndices[gConstants.renderIndex].highlightColor;
    if (highlightColorUint > 0) {
        float4 highlightColor = RGBA32ToFloat4(highlightColorUint);
        resultColor = lerp(resultColor, highlightColor, highlightColor.a);
    }
    
#ifdef DYNAMIC_RENDER_PARAMS
    if (FrParams.viewUbershaders) {
        resultColor.rgb = lerp(resultColor.rgb, float3(1.0f, 0.0f, 0.0f), 0.5f);
    }
#endif
    
    return true;
}

#if defined(DYNAMIC_RENDER_PARAMS)
RenderParams getRenderParams() {
    uint instanceIndex = instanceRenderIndices[gConstants.renderIndex].instanceIndex;
    return DynamicRenderParams[instanceIndex];
}
#elif defined(SPEC_CONSTANT_RENDER_PARAMS)
#   include "RenderParamsSpecConstants.hlsli"
#endif

#if defined(DYNAMIC_RENDER_PARAMS) || defined(SPEC_CONSTANT_RENDER_PARAMS)
void PSMain(
      in float4 vertexPosition : SV_POSITION
    , in float2 vertexUV : TEXCOORD
    , in float4 vertexSmoothColor : COLOR0
#if defined(DYNAMIC_RENDER_PARAMS) || defined(VERTEX_FLAT_COLOR)
    , nointerpolation in float4 vertexFlatColor : COLOR1
#endif
#if defined(TK64_MATERIALS) && !defined(TK64_MOBILE)
    , in float3 vertexWorldPos : TEXCOORD1
    , in float4 vertexEye : TEXCOORD2
#endif
#if defined(DYNAMIC_RENDER_PARAMS)
    , bool isFrontFace : SV_IsFrontFace
#endif
    , [[vk::location(0)]] [[vk::index(0)]] out float4 pixelColor : SV_TARGET0
    , [[vk::location(0)]] [[vk::index(1)]] out float4 pixelAlpha : SV_TARGET1
)
{
#if !defined(DYNAMIC_RENDER_PARAMS)
#if !defined(VERTEX_FLAT_COLOR)
    float4 vertexFlatColor = 0.0f;
#endif
    bool isFrontFace = false;
#endif
    float4 resultColor;
    float4 resultAlpha;
    float resultDepth;
#if defined(TK64_MATERIALS) && !defined(TK64_MOBILE)
    // TK64: derivatives before any discard. The face normal comes from the world positions of the triangle.
    const float3 worldPosDx = ddx(vertexWorldPos);
    const float3 worldPosDy = ddy(vertexWorldPos);
    const float3 faceNormalCross = cross(worldPosDy, worldPosDx);
#endif
#if defined(TK64_MATERIALS) && !defined(TK64_MOBILE)
    float materialRatio;
    if (!RasterPS(getRenderParams(), vertexPosition, vertexUV, vertexSmoothColor, vertexFlatColor, isFrontFace, resultColor, resultAlpha, vertexWorldPos, worldPosDx, worldPosDy, vertexEye, materialRatio)) {
        discard;
    }
#else
    if (!RasterPS(getRenderParams(), vertexPosition, vertexUV, vertexSmoothColor, vertexFlatColor, isFrontFace, resultColor, resultAlpha)) {
        discard;
    }
#endif

#if defined(TK64_MATERIALS) && !defined(TK64_MOBILE)
    if (gConstants.materialMode == 1) {
        const float faceNormalLength = length(faceNormalCross);
        const float3 faceNormal = (faceNormalLength > 0.0f) ? (faceNormalCross / faceNormalLength) : float3(0.0f, 0.0f, 0.0f);
        resultColor.rgb = faceNormal * 0.5f + 0.5f;
    }
    else if (gConstants.materialMode == 2) {
        resultColor.rgb = frac(vertexWorldPos / 256.0f);
    }
    else if (gConstants.materialMode == MaterialModeRatio) {
        resultColor.rgb = materialRatio * 0.5f;
    }
#endif

    pixelColor = resultColor;
    pixelAlpha = resultAlpha;
}
#endif