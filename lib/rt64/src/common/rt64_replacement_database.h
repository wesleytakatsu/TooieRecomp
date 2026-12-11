//
// RT64
//

#include <array>
#include <filesystem>
#include <unordered_set>

#include <json/json.hpp>

#include "rt64_filesystem.h"
#include "tk64/tk64_material.h"

using json = nlohmann::json;

namespace RT64 {
    extern const std::string ReplacementDatabaseFilename;
    extern const std::string ReplacementLowMipCacheFilename;
    extern const std::string ReplacementPackExtension;
    extern const std::string ReplacementKnownExtensions[];
    extern const uint32_t ReplacementMipmapCacheHeaderMagic;
    extern const uint32_t ReplacementMipmapCacheHeaderVersion;

    enum class ReplacementOperation {
        Preload,
        Stream,
        Stall,
        Auto,
    };

    enum class ReplacementShift {
        None,
        Half,
        Auto,
    };

    enum class ReplacementAutoPath {
        RT64,
        Rice,
    };

    NLOHMANN_JSON_SERIALIZE_ENUM(ReplacementOperation, {
        { ReplacementOperation::Preload, "preload" },
        { ReplacementOperation::Stream, "stream" },
        { ReplacementOperation::Stall, "stall" },
        { ReplacementOperation::Auto, "auto" },
    });

    NLOHMANN_JSON_SERIALIZE_ENUM(ReplacementShift, {
        { ReplacementShift::None, "none" },
        { ReplacementShift::Half, "half" },
        { ReplacementShift::Auto, "auto" },
    });

    NLOHMANN_JSON_SERIALIZE_ENUM(ReplacementAutoPath, {
        { ReplacementAutoPath::RT64, "rt64" },
        { ReplacementAutoPath::Rice, "rice" },
    });

    struct ReplacementConfiguration {
        ReplacementAutoPath autoPath = ReplacementAutoPath::RT64;
        ReplacementOperation defaultOperation = ReplacementOperation::Stream;
        ReplacementShift defaultShift = ReplacementShift::Half;
        uint32_t configurationVersion = 3;
        uint32_t hashVersion = 5;

        // TK64: version of the "material" objects of the entries. 0 (absent) means the pack declares no materials.
        uint32_t materialVersion = 0;
    };

    struct ReplacementHashes {
        std::string rt64;
        std::string rice;
    };

    struct ReplacementTexture {
        std::string path;
        ReplacementHashes hashes;
        ReplacementOperation operation = ReplacementOperation::Auto;
        ReplacementShift shift = ReplacementShift::Auto;

        // TK64: optional material maps of the texture. An entry with a material and no path does not replace the color
        // and takes no part in auto-path resolution (material-only packs). See docs/specs/materials.md.
        tk64::ReplacementMaterial material;

        // TK64: why the "material" object of the entry was rejected when parsing. Not saved.
        std::string materialError;

        // TK64: extra native texels the replacement draws around the original tile (left, top, right, bottom), so a
        // clamped edge that the geometry samples past shows drawn content instead of the repeated last texel. The image
        // covers the tile plus these margins. Key "margin" in rt64.json; zeros are the RT64 behavior.
        // See docs/specs/texture-margins.md.
        std::array<uint8_t, 4> margin = {};

        bool isMaterialOnly() const {
            return path.empty() && !material.isEmpty();
        }

        bool isEmpty() const {
            return hashes.rt64.empty();
        }
    };

    struct ReplacementFilter {
        std::string wildcard;
    };

    struct ReplacementOperationFilter : ReplacementFilter {
        ReplacementOperation operation = ReplacementOperation::Stream;
    };

    struct ReplacementShiftFilter : ReplacementFilter {
        ReplacementShift shift = ReplacementShift::Half;
    };

    struct ReplacementResolvedPath {
        uint32_t fileSystemIndex = 0;
        uint64_t textureHash = 0;
        std::string relativePath;
        ReplacementOperation resolvedOperation = ReplacementOperation::Auto;
        ReplacementOperation originalOperation = ReplacementOperation::Auto;
        ReplacementShift resolvedShift = ReplacementShift::Auto;
        ReplacementShift originalShift = ReplacementShift::Auto;

        // TK64: margins of the entry (ReplacementTexture::margin).
        std::array<uint8_t, 4> margin = {};

        // TK64: map files of the hash's material, set by TextureCache::addResolvedPaths while materials are on.
        tk64::MaterialMapPaths material;
    };

    struct ReplacementMipmapCacheHeader {
        uint32_t magic = ReplacementMipmapCacheHeaderMagic;
        uint32_t version = ReplacementMipmapCacheHeaderVersion;
        uint32_t width = 0;
        uint32_t height = 0;
        uint32_t dxgiFormat = 0;
        uint32_t mipCount = 0;
        uint32_t pathLength = 0;
    };

    struct ReplacementDatabase {
        ReplacementConfiguration config;
        std::vector<ReplacementTexture> textures;
        std::vector<ReplacementOperationFilter> operationFilters;
        std::vector<ReplacementShiftFilter> shiftFilters;
        std::vector<std::string> extraFiles;
        std::unordered_map<uint64_t, uint32_t> tmemHashToReplaceMap;

        uint32_t addReplacement(const ReplacementTexture &texture);
        void fixReplacement(const std::string &hash, const ReplacementTexture &texture);
        ReplacementTexture getReplacement(uint64_t hash) const;
        ReplacementTexture getReplacement(const std::string &hash) const;
        void buildHashMaps();
        ReplacementOperation resolveOperation(const std::string &relativePath, ReplacementOperation operation);
        ReplacementShift resolveShift(const std::string &relativePath, ReplacementShift shift);
        void resolvePaths(const FileSystem *fileSystem, uint32_t fileSystemIndex, std::unordered_map<uint64_t, ReplacementResolvedPath> &resolvedPathMap, bool onlyDDS, std::vector<uint64_t> *hashesMissing = nullptr, std::unordered_set<std::string> *pathsToPreload = nullptr);
        void resolveOperations(std::unordered_map<uint64_t, ReplacementResolvedPath> &resolvedPathMap);
        void resolveShifts(std::unordered_map<uint64_t, ReplacementResolvedPath> &resolvedPathMap);

        // TK64: counters of resolveMaterials.
        struct MaterialResolveResult {
            uint32_t declared = 0;
            uint32_t resolved = 0;
            uint32_t missingMaps = 0;
            uint32_t invalid = 0;
            uint32_t versionSkipped = 0;
            std::vector<std::string> problems; // One line per dropped material, for the diagnostic report.
        };

        // TK64: finds the map files of every material of this database in the file system. Materials of a database
        // whose materialVersion is not supported are skipped. A material with a missing map is dropped as a whole.
        void resolveMaterials(const FileSystem *fileSystem, uint32_t fileSystemIndex, tk64::ResolvedMaterialMap &resolvedMaterialMap, MaterialResolveResult &result) const;
        static uint64_t stringToHash(const std::string &str);
        static std::string hashToString(uint32_t hash);
        static std::string hashToString(uint64_t hash);
        static bool isExtensionKnown(const std::string &extension);
        static bool endsWith(const std::string &str, const std::string &end);
        static std::string toLower(std::string str);
        static std::string removeKnownExtension(const std::string &path);
    };

    extern void to_json(json &j, const ReplacementConfiguration &config);
    extern void from_json(const json &j, ReplacementConfiguration &config);
    extern void to_json(json &j, const ReplacementHashes &hashes);
    extern void from_json(const json &j, ReplacementHashes &hashes);
    extern void to_json(json &j, const ReplacementTexture &texture);
    extern void from_json(const json &j, ReplacementTexture &texture);
    extern void to_json(json &j, const ReplacementOperationFilter &operationFilter);
    extern void from_json(const json &j, ReplacementOperationFilter &operationFilter);
    extern void to_json(json &j, const ReplacementShiftFilter &shiftFilter);
    extern void from_json(const json &j, ReplacementShiftFilter &shiftFilter);
    extern void to_json(json &j, const ReplacementDatabase &db);
    extern void from_json(const json &j, ReplacementDatabase &db);
};