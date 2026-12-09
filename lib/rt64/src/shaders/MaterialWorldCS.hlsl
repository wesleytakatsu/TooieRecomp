//
// TK64
//
// Copyright (c) 2026 The TK64 contributors. Licensed under the MIT license. See LICENSE file for details.
//
// World position of every vertex for the material shaders (docs/specs/materials.md). Same transform and vertex
// interpolation as RSPWorldCS, without normals or velocities, so it only needs the world transforms that are always
// uploaded (interpolated ones when the frame is interpolated). Also the camera position of the vertex, from the null
// point of its view-projection (the point every clip ray starts from), for parallax.
//

#define GROUP_SIZE 64

struct MaterialWorldCB {
    uint vertexStart;
    uint vertexCount;
    float prevFrameWeight;
    float curFrameWeight;
};

[[vk::push_constant]] ConstantBuffer<MaterialWorldCB> gConstants : register(b0);
Buffer<float> srcPos : register(t1);
Buffer<float> srcVel : register(t2);
Buffer<uint> srcIndices : register(t3);
StructuredBuffer<float4x4> worldMats : register(t4);
RWStructuredBuffer<float4> dstPos : register(u5);
Buffer<uint> srcViewProjIndices : register(t6);
StructuredBuffer<float4x4> viewProjMats : register(t7);
RWStructuredBuffer<float4> dstEye : register(u8);

float det3(float3 a, float3 b, float3 c) {
    return dot(a, cross(b, c));
}

// Camera of a view-projection: the homogeneous point clip x, y and w all map to zero. w = 1 with the position for a
// perspective projection; w = 0 with the direction towards the camera for an orthographic one.
float4 cameraOf(float4x4 m) {
    const float4 a = m[0];
    const float4 b = m[1];
    const float4 c = m[3];
    float4 e;
    e.x = det3(a.yzw, b.yzw, c.yzw);
    e.y = -det3(a.xzw, b.xzw, c.xzw);
    e.z = det3(a.xyw, b.xyw, c.xyw);
    e.w = -det3(a.xyz, b.xyz, c.xyz);
    const float scale = max(max(abs(e.x), abs(e.y)), max(abs(e.z), abs(e.w)));
    if (!(scale > 0.0f)) {
        return float4(0.0f, 1.0f, 0.0f, 0.0f);
    }

    e /= scale;
    if (abs(e.w) > 1e-6f) {
        return float4(e.xyz / e.w, 1.0f);
    }

    // Orthographic: towards the camera is where clip z decreases.
    const float3 direction = normalize(e.xyz);
    return float4((dot(m[2].xyz, direction) > 0.0f) ? -direction : direction, 0.0f);
}

[numthreads(GROUP_SIZE, 1, 1)]
void CSMain(uint vertexIndex : SV_DispatchThreadID) {
    if (vertexIndex >= gConstants.vertexCount) {
        return;
    }

    const uint vertexOffsetIndex = gConstants.vertexStart + vertexIndex;
    const uint transformIndex = srcIndices[vertexOffsetIndex];
    const uint posIndex = vertexOffsetIndex * 3;
    const float3 pos = float3(srcPos[posIndex + 0], srcPos[posIndex + 1], srcPos[posIndex + 2]);
    const float3 vel = float3(srcVel[posIndex + 0], srcVel[posIndex + 1], srcVel[posIndex + 2]);
    dstPos[vertexOffsetIndex] = mul(worldMats[transformIndex], float4(pos - vel * (1.0f - gConstants.curFrameWeight), 1.0f));
    dstEye[vertexOffsetIndex] = cameraOf(viewProjMats[srcViewProjIndices[vertexOffsetIndex]]);
}
