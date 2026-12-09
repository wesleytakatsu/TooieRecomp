//
// TK64
//
// Copyright (c) 2026 The TK64 contributors. Licensed under the MIT license. See LICENSE file for details.
//

#include "tk64_material.h"

#include <algorithm>
#include <atomic>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <unordered_set>

namespace tk64 {
    static bool readFloat(const nlohmann::json &j, const char *key, float minValue, float maxValue, float &value, std::string *error) {
        auto it = j.find(key);
        if (it == j.end()) {
            return true;
        }

        if (!it->is_number()) {
            if (error != nullptr) {
                *error = std::string("\"") + key + "\" is not a number";
            }

            return false;
        }

        const double number = it->get<double>();
        if (!std::isfinite(number)) {
            if (error != nullptr) {
                *error = std::string("\"") + key + "\" is not finite";
            }

            return false;
        }

        value = std::clamp(float(number), minValue, maxValue);
        return true;
    }

    static bool readPath(const nlohmann::json &j, const char *key, std::string &value, std::string *error) {
        auto it = j.find(key);
        if (it == j.end() || it->is_null()) {
            return true;
        }

        if (!it->is_string()) {
            if (error != nullptr) {
                *error = std::string("\"") + key + "\" is not a string";
            }

            return false;
        }

        value = it->get<std::string>();
        std::replace(value.begin(), value.end(), '\\', '/');
        return true;
    }

    bool parseMaterial(const nlohmann::json &j, ReplacementMaterial &material, std::string *error) {
        material = ReplacementMaterial();
        if (!j.is_object()) {
            if (error != nullptr) {
                *error = "material is not an object";
            }

            return false;
        }

        ReplacementMaterial parsed;
        bool valid = readPath(j, "normal", parsed.normal, error) && readPath(j, "orm", parsed.orm, error) &&
            readFloat(j, "strength", 0.0f, MaterialStrengthMax, parsed.strength, error) &&
            readFloat(j, "specular", 0.0f, MaterialSpecularMax, parsed.specular, error) &&
            readFloat(j, "depth", 0.0f, MaterialDepthMax, parsed.depth, error);

        if (valid) {
            auto normalY = j.find("normalY");
            if (normalY != j.end()) {
                if (normalY->is_string() && (normalY->get<std::string>() == "up")) {
                    parsed.normalY = MaterialNormalY::Up;
                }
                else if (normalY->is_string() && (normalY->get<std::string>() == "down")) {
                    parsed.normalY = MaterialNormalY::Down;
                }
                else {
                    if (error != nullptr) {
                        *error = "\"normalY\" must be \"up\" or \"down\"";
                    }

                    valid = false;
                }
            }
        }

        if (valid) {
            auto normalSpace = j.find("normalSpace");
            if ((normalSpace != j.end()) && !(normalSpace->is_string() && (normalSpace->get<std::string>() == "tangent"))) {
                if (error != nullptr) {
                    *error = "\"normalSpace\" must be \"tangent\"";
                }

                valid = false;
            }
        }

        if (valid) {
            auto kind = j.find("kind");
            if ((kind != j.end()) && kind->is_string()) {
                parsed.kind = kind->get<std::string>();
            }

            // An animation that is not understood is ignored; the material stays usable without it.
            auto animation = j.find("animation");
            if ((animation != j.end()) && animation->is_object()) {
                auto type = animation->find("type");
                auto speed = animation->find("speed");
                if ((type != animation->end()) && type->is_string() && (type->get<std::string>() == "scroll") &&
                    (speed != animation->end()) && speed->is_array() && (speed->size() == 2) &&
                    (*speed)[0].is_number() && (*speed)[1].is_number()) {
                    const double u = (*speed)[0].get<double>();
                    const double v = (*speed)[1].get<double>();
                    if (std::isfinite(u) && std::isfinite(v)) {
                        parsed.animation = MaterialAnimation::Scroll;
                        parsed.scrollSpeed[0] = float(u);
                        parsed.scrollSpeed[1] = float(v);
                    }
                }
            }
        }

        if (valid && parsed.isEmpty()) {
            if (error != nullptr) {
                *error = "material has neither \"normal\" nor \"orm\"";
            }

            valid = false;
        }

        if (valid) {
            material = parsed;
        }

        return valid;
    }

    void writeMaterial(nlohmann::json &j, const ReplacementMaterial &material) {
        const ReplacementMaterial defaults;
        j = nlohmann::json::object();
        if (!material.normal.empty()) {
            j["normal"] = material.normal;
            j["normalSpace"] = "tangent";
            j["normalY"] = (material.normalY == MaterialNormalY::Up) ? "up" : "down";
        }

        if (!material.orm.empty()) {
            j["orm"] = material.orm;
        }

        if (material.strength != defaults.strength) {
            j["strength"] = material.strength;
        }

        if (material.specular != defaults.specular) {
            j["specular"] = material.specular;
        }

        if (material.depth != defaults.depth) {
            j["depth"] = material.depth;
        }

        if (!material.kind.empty()) {
            j["kind"] = material.kind;
        }

        if (material.animation == MaterialAnimation::Scroll) {
            j["animation"] = { { "type", "scroll" }, { "speed", { material.scrollSpeed[0], material.scrollSpeed[1] } } };
        }
    }

    const ResolvedMaterial *findMaterial(const std::vector<ResolvedMaterialMap> &fileSystemMaterials,
        const std::vector<uint32_t> &fileSystemHashVersions, const uint64_t *hashesByVersion, uint32_t hashVersionCount)
    {
        const size_t count = std::min(fileSystemMaterials.size(), fileSystemHashVersions.size());
        for (size_t i = count; i > 0; i--) {
            const ResolvedMaterialMap &materials = fileSystemMaterials[i - 1];
            const uint32_t hashVersion = fileSystemHashVersions[i - 1];
            if (materials.empty() || (hashVersion >= hashVersionCount)) {
                continue;
            }

            auto it = materials.find(hashesByVersion[hashVersion]);
            if (it != materials.end()) {
                return &it->second;
            }
        }

        return nullptr;
    }

    MaterialMapPaths materialMapPaths(const ResolvedMaterial &material) {
        MaterialMapPaths paths;
        paths.fileSystemIndex = material.fileSystemIndex;
        paths.paths[MaterialMapNormal] = material.normalPath;
        paths.paths[MaterialMapOrm] = material.ormPath;
        paths.shading.strength = material.material.strength;
        paths.shading.depth = material.material.orm.empty() ? 0.0f : material.material.depth;
        paths.shading.normalYDown = (material.material.normalY == MaterialNormalY::Down);
        return paths;
    }

    static std::atomic<bool> materialsSupported{ false };

    void setMaterialsSupported(bool supported) {
        materialsSupported.store(supported, std::memory_order_release);
    }

    static int environmentSwitch(const char *name) {
        const char *value = std::getenv(name);
        if ((value == nullptr) || (value[0] == '\0')) {
            return -1;
        }

        return (std::strcmp(value, "0") == 0) ? 0 : 1;
    }

    static std::atomic<uint32_t> materialsRequest{ MaterialRequestOff };

    void requestMaterials(uint32_t request) {
        materialsRequest.store((request <= MaterialRequestRatio) ? request : uint32_t(MaterialRequestOff), std::memory_order_release);
    }

    static std::atomic<float> materialsStrengthScale{ 1.0f };

    void requestMaterialStrengthScale(float scale) {
        if (!std::isfinite(scale)) {
            scale = 1.0f;
        }

        materialsStrengthScale.store(std::clamp(scale, 0.0f, MaterialStrengthScaleMax), std::memory_order_release);
    }

    float materialStrengthScale() {
        return materialsStrengthScale.load(std::memory_order_acquire);
    }

    bool materialsAvailable() {
        static const int killSwitch = environmentSwitch("TK64_MATERIALS");
        return materialsSupported.load(std::memory_order_acquire) && (killSwitch != 0);
    }

    bool materialsEnabled() {
        static const int testSwitch = environmentSwitch("TK64_TEST_MATERIALS");
        if (!materialsAvailable()) {
            return false;
        }

        return (testSwitch == 1) || (materialsRequest.load(std::memory_order_acquire) != MaterialRequestOff);
    }

    uint32_t materialDebugMode() {
        static const uint32_t requested = []() -> uint32_t {
            const char *value = std::getenv("TK64_DEBUG_MATERIALS");
            if (value == nullptr) {
                return 0;
            }

            if (std::strcmp(value, "normals") == 0) {
                return MaterialRasterNormals;
            }

            if (std::strcmp(value, "worldpos") == 0) {
                return MaterialRasterWorldPos;
            }

            if (std::strcmp(value, "ratio") == 0) {
                return MaterialRasterRatio;
            }

            return MaterialRasterOff;
        }();

        if (!materialsEnabled()) {
            return MaterialRasterOff;
        }

        if (requested != MaterialRasterOff) {
            return requested;
        }

        return (materialsRequest.load(std::memory_order_acquire) == MaterialRequestRatio) ? uint32_t(MaterialRasterRatio) : uint32_t(MaterialRasterOff);
    }

    uint32_t materialRasterMode() {
        if (!materialsEnabled()) {
            return MaterialRasterOff;
        }

        const uint32_t debugMode = materialDebugMode();
        return (debugMode != MaterialRasterOff) ? debugMode : uint32_t(MaterialRasterLit);
    }

    float materialMapLod(float colorFileLod, uint32_t colorWidth, uint32_t mapWidth) {
        if (!std::isfinite(colorFileLod) || (colorWidth == 0) || (mapWidth == 0) || (colorWidth == mapWidth)) {
            return colorFileLod;
        }

        return colorFileLod + std::log2(float(mapWidth) / float(colorWidth));
    }

    // Stats.

    struct MaterialStatsState {
        std::mutex mutex;
        MaterialDatabaseStats stats;
        std::unordered_set<uint64_t> matched;
    };

    static MaterialStatsState &materialStatsState() {
        static MaterialStatsState state;
        return state;
    }

    void materialStatsReset() {
        MaterialStatsState &state = materialStatsState();
        std::scoped_lock lock(state.mutex);
        state.stats = MaterialDatabaseStats();
        state.matched.clear();
    }

    void materialStatsAddPack(uint32_t declared, uint32_t resolved, uint32_t missingMaps, uint32_t invalid, uint32_t versionSkipped) {
        MaterialStatsState &state = materialStatsState();
        std::scoped_lock lock(state.mutex);
        if ((declared + invalid + versionSkipped) > 0) {
            state.stats.packs++;
        }

        state.stats.declared += declared;
        state.stats.resolved += resolved;
        state.stats.missingMaps += missingMaps;
        state.stats.invalid += invalid;
        state.stats.versionSkipped += versionSkipped;
    }

    void materialStatsAddInvalid() {
        MaterialStatsState &state = materialStatsState();
        std::scoped_lock lock(state.mutex);
        state.stats.invalid++;
    }

    bool materialStatsAddMatched(uint64_t textureHash) {
        MaterialStatsState &state = materialStatsState();
        std::scoped_lock lock(state.mutex);
        if (state.matched.insert(textureHash).second) {
            state.stats.matchedHashes++;
            return true;
        }

        return false;
    }

    void materialStatsAddBoundMap() {
        MaterialStatsState &state = materialStatsState();
        std::scoped_lock lock(state.mutex);
        state.stats.boundMaps++;
    }

    MaterialDatabaseStats materialStats() {
        MaterialStatsState &state = materialStatsState();
        std::scoped_lock lock(state.mutex);
        return state.stats;
    }

    // Diagnostic report.

    const std::string &materialDiagnosticPath() {
        static const std::string path = []() -> std::string {
            const char *value = std::getenv("TK64_DIAG_MATERIALS");
            return ((value != nullptr) && (value[0] != '\0')) ? std::string(value) : std::string();
        }();

        return path;
    }

    struct MaterialDiagnosticFile {
        std::mutex mutex;
        FILE *file = nullptr;
        bool failed = false;
    };

    static MaterialDiagnosticFile &materialDiagnosticFile() {
        static MaterialDiagnosticFile file;
        return file;
    }

    void materialDiagnosticLine(const std::string &line) {
        const std::string &path = materialDiagnosticPath();
        if (path.empty()) {
            return;
        }

        MaterialDiagnosticFile &diag = materialDiagnosticFile();
        std::scoped_lock lock(diag.mutex);
        if ((diag.file == nullptr) && !diag.failed) {
#   ifdef _WIN32
            if (fopen_s(&diag.file, path.c_str(), "w") != 0) {
                diag.file = nullptr;
            }
#   else
            diag.file = std::fopen(path.c_str(), "w");
#   endif
            diag.failed = (diag.file == nullptr);
        }

        if (diag.file != nullptr) {
            std::fputs(line.c_str(), diag.file);
            std::fputc('\n', diag.file);
            std::fflush(diag.file);
        }
    }

    void materialDiagnosticWriteStats(const char *event) {
        if (materialDiagnosticPath().empty()) {
            return;
        }

        const MaterialDatabaseStats stats = materialStats();
        char line[512];
        snprintf(line, sizeof(line), "%s: packs=%u declared=%u resolved=%u missingMaps=%u invalid=%u versionSkipped=%u matchedHashes=%u boundMaps=%u",
            event, stats.packs, stats.declared, stats.resolved, stats.missingMaps, stats.invalid, stats.versionSkipped, stats.matchedHashes, stats.boundMaps);
        materialDiagnosticLine(line);
    }
};
