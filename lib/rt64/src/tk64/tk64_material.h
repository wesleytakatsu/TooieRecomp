//
// TK64
//
// Copyright (c) 2026 The TK64 contributors. Licensed under the MIT license. See LICENSE file for details.
//
// Material database of replacement texture packs: optional normal and occlusion/roughness/metal maps attached to a
// texture hash by the "material" object of an rt64.json entry. Phase M1 of the material plan. See
// docs/specs/materials.md.
//

#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include <json/json.hpp>

namespace tk64 {
    // Highest "materialVersion" this build reads. A pack with a higher version keeps its colors and loses its materials.
    constexpr uint32_t MaterialVersionSupported = 1;

    // Direction of the green channel of a tangent-space normal map.
    enum class MaterialNormalY {
        Up,   // +Y, OpenGL convention.
        Down, // -Y, DirectX convention.
    };

    enum class MaterialAnimation {
        None,
        Scroll,
    };

    // Shader-side limits of the tuning values. Values outside are clamped when parsed.
    constexpr float MaterialStrengthMax = 4.0f;
    constexpr float MaterialSpecularMax = 4.0f;

    // Peak-to-valley depth of the height in the ORM map's alpha, as a fraction of the texture's width (parallax).
    constexpr float MaterialDepthMax = 0.1f;

    // Largest parallax depth the shader receives (material depth times the host's strength scale is clamped to it).
    constexpr float MaterialParallaxDepthRange = 0.25f;

    struct ReplacementMaterial {
        std::string normal; // Pack-relative path of the tangent-space normal map.
        std::string orm;    // Pack-relative path of the map with occlusion (R), roughness (G) and metal (B).
        MaterialNormalY normalY = MaterialNormalY::Up;
        float strength = 1.0f;
        float specular = 0.5f;
        float depth = 0.0f; // 0: no parallax. Otherwise the ORM map's alpha is a height (white = top).
        std::string kind; // Informative only.
        MaterialAnimation animation = MaterialAnimation::None;
        float scrollSpeed[2] = { 0.0f, 0.0f };

        bool isEmpty() const {
            return normal.empty() && orm.empty();
        }
    };

    // Reads the "material" object of an entry. Unknown keys are ignored. Returns false, leaves the material empty and
    // describes the reason in error when the object is not usable (no map, a map path that is not a string, an unknown
    // normalY). Never throws.
    bool parseMaterial(const nlohmann::json &j, ReplacementMaterial &material, std::string *error);

    // Writes the "material" object. Default values are left out.
    void writeMaterial(nlohmann::json &j, const ReplacementMaterial &material);

    // A material whose maps were found in one pack.
    struct ResolvedMaterial {
        uint32_t fileSystemIndex = 0;
        uint64_t textureHash = 0;
        ReplacementMaterial material;
        std::string normalPath; // Canonical path inside the pack, empty if the material has no normal map.
        std::string ormPath;    // Canonical path inside the pack, empty if the material has no ORM map.
    };

    typedef std::unordered_map<uint64_t, ResolvedMaterial> ResolvedMaterialMap;

    // Map files of a material, as the texture cache loads them: ordinary replacement files of the material's pack.
    enum MaterialMapSlot : uint32_t {
        MaterialMapNormal = 0,
        MaterialMapOrm = 1,
        MaterialMapCount = 2,
    };

    // Values of a material the raster shader needs next to its maps.
    struct MaterialShading {
        float strength = 1.0f;
        float depth = 0.0f;
        bool normalYDown = false;
    };

    struct MaterialMapPaths {
        uint32_t fileSystemIndex = 0;
        std::string paths[MaterialMapCount]; // Empty when the material has no map in that slot.
        MaterialShading shading;

        bool isEmpty() const {
            return paths[MaterialMapNormal].empty() && paths[MaterialMapOrm].empty();
        }
    };

    MaterialMapPaths materialMapPaths(const ResolvedMaterial &material);

    // Whether the texture cache loads material maps next to the colors they belong to and the material ubershader
    // relights with them. Precedence: TK64_MATERIALS=0 (kill switch) > TK64_TEST_MATERIALS=1 (test) > the host's request
    // (requestMaterials) > off. Always false unless the backend supports materials (D3D12 or Vulkan). Packs must be
    // reloaded for a change to apply to the maps. Thread-safe.
    bool materialsEnabled();
    void setMaterialsSupported(bool supported);

    // Whether materials can be turned on in this run: the backend supports them and the kill switch is not set. The
    // material shaders are built when this is true, so the host can turn materials on and off at run time.
    bool materialsAvailable();

    // Host request (rt64_host_materials.h): MaterialRequestOff, MaterialRequestOn or MaterialRequestRatio (on, with the
    // relighting ratio shown as gray). Any thread.
    enum MaterialRequest : uint32_t {
        MaterialRequestOff = 0,
        MaterialRequestOn = 1,
        MaterialRequestRatio = 2,
    };

    void requestMaterials(uint32_t request);

    // Host scale of every material's strength (the slope of its normal map), clamped to 0..MaterialStrengthScaleMax.
    // 1 by default. Any thread; applies at the next frame.
    constexpr float MaterialStrengthScaleMax = 4.0f;
    void requestMaterialStrengthScale(float scale);
    float materialStrengthScale();

    // Modes of the material ubershader (RasterParams::materialMode).
    enum MaterialRasterMode : uint32_t {
        MaterialRasterOff = 0,      // The material ubershader is not used.
        MaterialRasterNormals = 1,  // Debug: world face normal as color.
        MaterialRasterWorldPos = 2, // Debug: world position modulo 256 as color.
        MaterialRasterLit = 3,      // Normal maps relight the shade color with the default light.
        MaterialRasterRatio = 4,    // Debug: the relighting ratio as gray (0.5 = no change).
    };

    // Debug view of the material ubershader, TK64_DEBUG_MATERIALS: "normals", "worldpos" or "ratio" (read once), or the
    // ratio view the host asked for. 0 when unset or when materials are off.
    uint32_t materialDebugMode();

    // Mode of the material ubershader: the debug view if one is set, otherwise MaterialRasterLit while materials are on,
    // otherwise MaterialRasterOff.
    uint32_t materialRasterMode();

    // Level of detail of a map file from the level its color file was drawn at, both in whole-file levels: maps of
    // another size than the color sit that many levels away. colorWidth and mapWidth are full (mip 0) widths.
    float materialMapLod(float colorFileLod, uint32_t colorWidth, uint32_t mapWidth);

    // Material of a texture hash across packs. fileSystemMaterials and fileSystemHashVersions are indexed by pack;
    // hashesByVersion[v] is the texture hash computed with hash version v. Later packs win, as for colors: the search
    // goes from the last pack to the first and stops at the first pack that defines a material for the hash, whichever
    // pack provides the color. Returns nullptr when no pack has one.
    const ResolvedMaterial *findMaterial(const std::vector<ResolvedMaterialMap> &fileSystemMaterials,
        const std::vector<uint32_t> &fileSystemHashVersions, const uint64_t *hashesByVersion, uint32_t hashVersionCount);

    // Counters of the material database, for the TK64_DIAG_MATERIALS report. Thread-safe.
    struct MaterialDatabaseStats {
        uint32_t packs = 0;           // Packs that declared at least one material.
        uint32_t declared = 0;        // Entries with a usable material object.
        uint32_t resolved = 0;        // Materials whose maps were all found.
        uint32_t missingMaps = 0;     // Materials dropped because a map file is missing from the pack.
        uint32_t invalid = 0;         // Material objects that could not be parsed.
        uint32_t versionSkipped = 0;  // Materials of packs with an unsupported materialVersion.
        uint32_t matchedHashes = 0;   // Distinct replaced texture hashes that found a material at run time.
        uint32_t boundMaps = 0;       // Map textures bound to a color (counts each change of the bound texture).
    };

    void materialStatsReset();
    void materialStatsAddPack(uint32_t declared, uint32_t resolved, uint32_t missingMaps, uint32_t invalid, uint32_t versionSkipped);
    void materialStatsAddInvalid();
    bool materialStatsAddMatched(uint64_t textureHash); // True the first time a hash is seen since the last reset.
    void materialStatsAddBoundMap();
    MaterialDatabaseStats materialStats();

    // Path of the TK64_DIAG_MATERIALS report, empty when the diagnostic is off (default). Read once.
    const std::string &materialDiagnosticPath();

    // Appends a line to the TK64_DIAG_MATERIALS report. Does nothing when the diagnostic is off.
    void materialDiagnosticLine(const std::string &line);

    // Appends the counters to the TK64_DIAG_MATERIALS report. Does nothing when the diagnostic is off.
    void materialDiagnosticWriteStats(const char *event);
};
