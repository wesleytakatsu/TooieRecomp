//
// RT64
//

#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <stack>
#include <thread>
#include <unordered_map>

#include <json/json.hpp>

#include "common/rt64_replacement_database.h"
#include "hle/rt64_draw_call.h"

#include "rt64_descriptor_sets.h"
#include "rt64_render_worker.h"
#include "rt64_shader_library.h"
#include "rt64_texture.h"

#include "tk64/tk64_texture_lod.h"
#include "tk64/tk64_texture_residency.h"

namespace interop {
    struct alignas(16) TextureDecodeCB {
        uint2 Resolution;
        uint fmt;
        uint siz;
        uint address;
        uint stride;
        uint tlut;
        uint palette;
    };
};

namespace RT64 {
    struct TextureUpload {
        uint64_t hash;
        uint64_t creationFrame;
        uint32_t width;
        uint32_t height;
        uint32_t tlut;
        LoadTile loadTile;
        std::vector<uint8_t> bytesTMEM;
        bool decodeTMEM;
    };

    struct LowMipCacheTexture {
        Texture *texture = nullptr;
        bool transitioned = false;
    };

    typedef std::pair<uint32_t, uint64_t> AccessPair;
    typedef std::list<AccessPair> AccessList;

    struct ReplacementDirectory {
        std::filesystem::path dirOrZipPath;
        std::string zipBasePath; // Only applies to Zip.

        ReplacementDirectory(const std::filesystem::path &dirOrZipPath, const std::string &zipBasePath = "") {
            this->dirOrZipPath = dirOrZipPath;
            this->zipBasePath = zipBasePath;
        }
    };

    struct ReplacementMap {
        struct MapEntry {
            uint32_t fileSystemIndex = 0;
            std::string relativePath;
            Texture *texture = nullptr;
            uint32_t references = 0;
            std::list<Texture *>::iterator unusedTextureListIterator;
        };

        typedef std::unordered_map<uint64_t, MapEntry> LoadedTextureMap;
        typedef std::unordered_map<Texture *, LoadedTextureMap::iterator> LoadedTextureReverseMap;

        LoadedTextureMap loadedTextureMap;
        LoadedTextureReverseMap loadedTextureReverseMap;
        std::list<Texture *> unusedTextureList;
        std::vector<uint32_t> resolvedHashVersions;
        std::unordered_map<std::string, LowMipCacheTexture> lowMipCacheTextures;
        std::vector<std::unique_ptr<FileSystem>> fileSystems;
        std::vector<std::unordered_map<uint64_t, ReplacementResolvedPath>> fileSystemResolvedPaths;
        std::vector<uint32_t> fileSystemHashVersions;
        std::vector<std::unordered_set<std::string>> fileSystemStreamSets;
        std::vector<std::unordered_multimap<std::string, ReplacementResolvedPath>> fileSystemStreamResolvedPaths;

        // TK64: materials of each pack, by the texture hash of that pack's hash version. See docs/specs/materials.md.
        std::vector<tk64::ResolvedMaterialMap> fileSystemResolvedMaterials;
        std::vector<ReplacementDirectory> replacementDirectories;
        uint64_t usedTexturePoolSize = 0;
        uint64_t cachedTexturePoolSize = 0;
        uint64_t maxTexturePoolSize = 0;
        ReplacementDatabase directoryDatabase;
        bool fileSystemIsDirectory = false;

        ReplacementMap();
        ~ReplacementMap();
        void clear(std::vector<Texture *> &evictedTextures);
        void evict(std::vector<Texture *> &evictedTextures);
        bool saveDatabase(std::ostream &stream);
        void removeUnusedEntriesFromDatabase();
        void addLoadedTexture(Texture *texture, uint32_t fileSystemIndex, const std::string &relativePath, bool referenceCounted);
        Texture *getFromRelativePath(uint32_t fileSystemIndex, const std::string &relativePath) const;
        uint64_t hashFromRelativePath(uint32_t fileSystemIndex, const std::string &relativePath) const;
        void incrementReference(Texture *texture);
        void decrementReference(Texture *texture);

        // TK64: the file of oldTexture is now served by newTexture (another top mip of the same file). Keeps the entry,
        // its references and its place in the unused list. Returns false if oldTexture is not reference counted.
        bool swapLoadedTexture(Texture *oldTexture, Texture *newTexture);
    };

    struct TextureMapAddition {
        uint64_t hash = 0;
        Texture *texture = nullptr;
    };

    struct ReplacementMapAddition {
        uint64_t hash = 0;
        Texture *texture = nullptr;
        ReplacementShift shift = ReplacementShift::None;
        bool referenceCounted = false;
        std::array<uint8_t, 4> margin = {};
    };

    // TK64: a material map texture to bind to the cache entry of a hash.
    struct MaterialMapAddition {
        uint64_t hash = 0;
        uint32_t slot = 0;
        Texture *texture = nullptr;
        bool referenceCounted = false;
        tk64::MaterialShading shading;
    };

    struct TextureMap {
        std::unordered_map<uint64_t, uint32_t> hashMap;
        std::vector<Texture *> textures;
        std::vector<interop::float3> cachedTextureDimensions;
        std::vector<Texture *> textureReplacements;
        std::vector<interop::float3> cachedTextureReplacementDimensions;
        std::vector<bool> textureReplacementShiftedByHalf;
        std::vector<bool> textureReplacementReferenceCounted;

        // TK64: material maps bound to each entry (tk64::MaterialMapSlot), and whether each one is reference counted.
        std::vector<std::array<Texture *, tk64::MaterialMapCount>> textureMaterialMaps;
        std::vector<std::array<bool, tk64::MaterialMapCount>> textureMaterialMapsReferenceCounted;
        std::vector<tk64::MaterialShading> textureMaterialShading;
        std::vector<interop::float2> textureScales;

        // TK64: margins of the replacement in native texels (left, top, right, bottom). See docs/specs/texture-margins.md.
        std::vector<std::array<uint8_t, 4>> textureMargins;
        std::vector<uint64_t> hashes;
        std::vector<uint32_t> freeSpaces;
        std::vector<uint32_t> versions;
        std::vector<uint64_t> creationFrames;
        uint32_t globalVersion;
        AccessList accessList;
        std::vector<AccessList::iterator> listIterators;
        std::vector<Texture *> evictedTextures;
        ReplacementMap replacementMap;
        bool replacementMapEnabled;

        TextureMap();
        ~TextureMap();
        void clearReplacements();
        void add(uint64_t hash, uint64_t creationFrame, Texture *texture);
        void replace(uint64_t hash, Texture *texture, bool shiftedByHalf, bool referenceCounted, const std::array<uint8_t, 4> &margin = {});

        // TK64: every cache entry replaced by oldTexture is replaced by newTexture instead, with its scale and dimensions.
        // The caller retires oldTexture through evictedTextures. Returns false and changes nothing if the file is not
        // reference counted.
        bool swapReplacement(Texture *oldTexture, Texture *newTexture);

        // TK64: binds a material map to the entry of hash (nullptr unbinds), with reference counting like replace().
        // Returns true if the bound texture changed.
        bool setMaterialMap(uint64_t hash, uint32_t slot, Texture *texture, bool referenceCounted, const tk64::MaterialShading &shading);
        void unbindMaterialMaps(uint32_t textureIndex);
        bool use(uint64_t hash, uint64_t submissionFrame, uint32_t &textureIndex, interop::float2 &textureScale, interop::float3 &textureDimensions, bool &textureReplaced, bool &hasMipmaps, bool &shiftedByHalf, std::array<uint8_t, 4> *margin = nullptr);
        bool evict(uint64_t submissionFrame, std::vector<uint64_t> &evictedHashes);
        void incrementLock();
        void decrementLock();
        Texture *get(uint32_t index) const;
        size_t getMaxIndex() const;
    };

    struct TextureCache {
        struct StreamDescription {
            uint32_t fileSystemIndex = 0;
            std::string relativePath;
            bool fromPreload = false;

            // TK64: top mip to load; UINT32_MAX lets the stream thread choose (residency or test switch).
            uint32_t firstMip = UINT32_MAX;

            StreamDescription() {
                // Default constructor.
            }

            StreamDescription(uint32_t fileSystemIndex, const std::string &relativePath, bool fromPreload) {
                this->fileSystemIndex = fileSystemIndex;
                this->relativePath = relativePath;
                this->fromPreload = fromPreload;
            }
        };

        struct StreamResult {
            Texture *texture = nullptr;
            uint32_t fileSystemIndex = 0;
            std::string relativePath;
            bool fromPreload = false;

            StreamResult() {
                // Default constructor.
            }

            StreamResult(Texture *texture, uint32_t fileSystemIndex, const std::string &relativePath, bool fromPreload) {
                this->texture = texture;
                this->fileSystemIndex = fileSystemIndex;
                this->relativePath = relativePath;
                this->fromPreload = fromPreload;
            }
        };

        struct StreamThread {
            std::unique_ptr<RenderWorker> worker;
            TextureCache *textureCache = nullptr;
            std::unique_ptr<std::thread> thread;
            std::atomic<bool> threadRunning;
            std::unique_ptr<RenderBuffer> uploadResource;

            StreamThread(TextureCache *textureCache);
            ~StreamThread();
            void loop();
        };

        const ShaderLibrary *shaderLibrary;
        std::vector<TextureUpload> uploadQueue;
        std::vector<ReplacementResolvedPath> resolvedPathQueue;
        std::vector<StreamResult> streamResultQueue;
        std::vector<std::unique_ptr<RenderBuffer>> tmemUploadResources;
        std::vector<std::unique_ptr<RenderBuffer>> replacementUploadResources;
        std::vector<std::unique_ptr<TextureDecodeDescriptorSet>> descriptorSets;
        std::mutex uploadQueueMutex;
        std::condition_variable uploadQueueChanged;
        std::condition_variable uploadQueueFinished;
        std::unique_ptr<std::thread> uploadThread;
        std::atomic<bool> uploadThreadRunning;
        std::stack<StreamDescription> streamDescStack;
        std::mutex streamDescStackMutex;
        std::condition_variable streamDescStackChanged;
        int32_t streamDescStackActiveCount = 0;
        std::list<std::unique_ptr<StreamThread>> streamThreads;
        std::mutex streamPerformanceMutex;
        uint64_t streamLoadTimeTotal = 0;
        uint64_t streamLoadCount = 0;
        TextureMap textureMap;
        std::mutex textureMapMutex;
        RenderWorker *directWorker;
        RenderWorker *copyWorker;
        std::unique_ptr<RenderCommandList> loaderCommandList;
        std::unique_ptr<RenderCommandFence> loaderCommandFence;
        std::unique_ptr<RenderCommandSemaphore> copyToDirectSemaphore;
        std::unique_ptr<RenderPool> uploadResourcePool;
        std::mutex uploadResourcePoolMutex;
        uint32_t lockCounter;
        bool developerMode;

        // TK64: per-file residency of streamed replacements (tk64_texture_residency.h), keyed like the loaded texture map.
        struct ResidencyEntry {
            uint32_t fileSystemIndex = 0;
            std::string relativePath;
            tk64::TextureResidencyState state;
            float updateLod = tk64::TextureLodNone;
            bool drawn = false;
            uint64_t loadedBytes = 0;
        };

        bool residencyUnderPressure = false;

        std::mutex residencyMutex;
        std::unordered_map<uint64_t, ResidencyEntry> residencyEntries;

        struct ResidencySwap {
            Texture *oldTexture = nullptr;
            Texture *newTexture = nullptr;
            uint64_t pathHash = 0;
        };

        TextureCache(RenderWorker *directWorker, RenderWorker *copyWorker, uint32_t threadCount, const ShaderLibrary *shaderLibrary);
        ~TextureCache();
        void uploadThreadLoop();
        void queueGPUUploadTMEM(uint64_t hash, uint64_t creationFrame, const uint8_t *bytes, int bytesCount, int width, int height, uint32_t tlut, const LoadTile &loadTile, bool decodeTMEM);
        void waitForGPUUploads();
        void addResolvedPaths(uint64_t hash, uint32_t width, uint32_t height, uint32_t tlut, const LoadTile &loadTile, const std::vector<uint8_t> &bytesTMEM, bool decodeTMEM, std::vector<ReplacementResolvedPath> &resolvedPaths, uint64_t exclusiveDbHash = 0);
        bool useTexture(uint64_t hash, uint64_t submissionFrame, uint32_t &textureIndex, interop::float2 &textureScale, interop::float3 &textureDimensions, bool &textureReplaced, bool &hasMipmaps, bool &shiftedByHalf, std::array<uint8_t, 4> *margin = nullptr);
        bool useTexture(uint64_t hash, uint64_t submissionFrame, uint32_t &textureIndex);

        // TK64: records the level of detail a replacement texture was drawn at (tk64_texture_lod.h). Diagnostic only.
        void recordReplacementLod(uint32_t textureIndex, float lod);

        // TK64: decides top mip changes from the levels recorded since the last call and queues the loads. Called once per
        // workload while streaming is on.
        void updateResidency();
        uint32_t residencyInitialTopMip(uint32_t fileSystemIndex, const std::string &relativePath);
        void residencyLoadFinished(uint64_t pathHash, const Texture *loadedTexture);
        bool addReplacement(uint64_t hash, const std::string &relativePath, ReplacementShift shift);
        bool hasReplacement(uint64_t hash);
        void clearReplacementDirectories();
        void reloadReplacements(bool clearQueue, uint64_t exclusiveDbHash = 0);
        bool loadReplacementDirectory(const ReplacementDirectory &replacementDirectory);
        bool loadReplacementDirectories(const std::vector<ReplacementDirectory> &replacementDirectories);
        bool saveReplacementDatabase();
        void setReplacementDefaultShift(ReplacementShift shift);
        void setReplacementDefaultOperation(ReplacementOperation shift);
        void setReplacementShift(uint64_t hash, ReplacementShift shift);
        void setReplacementOperation(uint64_t hash, ReplacementOperation operation);
        void removeUnusedEntriesFromDatabase();
        bool evict(uint64_t submissionFrame, std::vector<uint64_t> &evictedHashes);
        void incrementLock();
        void decrementLock();
        void waitForAllStreamThreads(bool clearQueueImmediately);
        void resetStreamPerformanceCounters();
        void addStreamLoadTime(uint64_t streamLoadTime);
        uint64_t getAverageStreamLoadTime();
        void setReplacementPoolMaxSize(uint64_t maxSize);
        void getReplacementPoolStats(uint64_t &usedSize, uint64_t &cachedSize, uint64_t &maxSize);
        Texture *getTexture(uint32_t textureIndex);
        static bool setRGBA32(Texture *dstTexture, RenderDevice *device, RenderCommandList *commandList, const uint8_t *bytes, size_t byteCount, uint32_t width, uint32_t height, uint32_t rowPitch, std::unique_ptr<RenderBuffer> &dstUploadResource, RenderPool *uploadResourcePool = nullptr, std::mutex *uploadResourcePoolMutex = nullptr);
        static bool setDDS(Texture *dstTexture, RenderDevice *device, RenderCommandList *commandList, const uint8_t *bytes, size_t byteCount, std::unique_ptr<RenderBuffer> &dstUploadResource, RenderPool *uploadResourcePool = nullptr, std::mutex *uploadResourcePoolMutex = nullptr, uint32_t firstMip = 0);
        static bool setLowMipCache(RenderDevice *device, RenderCommandList *commandList, const uint8_t *bytes, size_t byteCount, std::unique_ptr<RenderBuffer> &dstUploadResource, std::unordered_map<std::string, LowMipCacheTexture> &dstTextureMap, uint64_t &totalMemory);
        static Texture *loadTextureFromBytes(RenderDevice *device, RenderCommandList *commandList, const std::vector<uint8_t> &fileBytes, std::unique_ptr<RenderBuffer> &dstUploadResource, RenderPool *resourcePool = nullptr, std::mutex *uploadResourcePoolMutex = nullptr, uint32_t firstMip = 0);
    };
};