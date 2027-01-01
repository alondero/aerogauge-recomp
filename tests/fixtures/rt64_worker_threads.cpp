#include <cassert>
#include <condition_variable>
#include <cstdint>
#include <list>
#include <memory>
#include <mutex>
#include <queue>
#include <stack>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "delayed_flag.h"

static std::atomic<int> startupDelay = 0;

struct Thread {
    enum class Priority { Idle, Low };
    static void setCurrentThreadName(const char *) { std::this_thread::sleep_for(std::chrono::milliseconds(startupDelay)); }
    static void setCurrentThreadPriority(Priority) {}
};
enum class RenderShaderFormat { SPIRV };
enum class RenderCommandListType { COPY };
enum class RenderHeapType { UPLOAD };
struct RenderDevice;
struct RenderPipelineLayout {};
struct RenderMultisampling {};
struct ShaderCompiler {};
struct OptimizerCache {};
struct ShaderLibrary {};
struct ShaderDescription {
    uint64_t id = 0;
    uint64_t hash() const { return id; }
};
struct RasterShader {
    RasterShader(RenderDevice *, const ShaderDescription &, const RenderPipelineLayout *, RenderShaderFormat,
                 const RenderMultisampling &, ShaderCompiler *, OptimizerCache *) {}
};
struct ShaderUber { std::unique_ptr<RenderPipelineLayout> pipelineLayout = std::make_unique<RenderPipelineLayout>(); };

struct RasterShaderCache {
    struct CompilationThread {
        RasterShaderCache *shaderCache = nullptr;
        std::unique_ptr<std::thread> thread;
        DelayedFlag threadRunning;
        CompilationThread(RasterShaderCache *shaderCache);
        ~CompilationThread();
        void loop();
    };
    std::mutex descQueueMutex, GPUShadersMutex;
    std::condition_variable descQueueChanged;
    std::queue<ShaderDescription> descQueue, prewarmQueue;
    std::unordered_map<uint64_t, bool> claimed;
    int32_t descQueueActiveCount = 1;
    std::unique_ptr<ShaderUber> shaderUber = std::make_unique<ShaderUber>();
    RenderMultisampling multisampling;
    RenderDevice *device = nullptr;
    RenderShaderFormat shaderFormat = RenderShaderFormat::SPIRV;
    std::unique_ptr<ShaderCompiler> shaderCompiler;
    OptimizerCache optimizerCacheSPIRV;
    std::unordered_map<uint64_t, std::unique_ptr<RasterShader>> GPUShaders;

    bool claim(const ShaderDescription &desc) { return claimed.emplace(desc.id, true).second; }
    void prewarm(uint64_t id) {
        { const std::scoped_lock lock(descQueueMutex); prewarmQueue.push({ id }); }
        descQueueChanged.notify_all();
    }
    void submit(uint64_t id) {
        { const std::scoped_lock lock(descQueueMutex); descQueue.push({ id }); }
        descQueueChanged.notify_all();
    }
    size_t compiled() {
        const std::scoped_lock lock(GPUShadersMutex);
        return GPUShaders.size();
    }
};

struct Texture {};
struct RenderBuffer {};
struct RenderPoolDesc {
    RenderHeapType heapType;
    bool useLinearAlgorithm, allowOnlyBuffers;
};
struct GpuObject {};
struct RenderCommandList {
    void begin() {}
    void end() {}
};
struct RenderDevice {
    std::unique_ptr<GpuObject> createCommandFence() { return std::make_unique<GpuObject>(); }
    std::unique_ptr<GpuObject> createCommandSemaphore() { return std::make_unique<GpuObject>(); }
    std::unique_ptr<GpuObject> createPool(const RenderPoolDesc &) { return std::make_unique<GpuObject>(); }
};
struct CommandQueue {
    std::unique_ptr<RenderCommandList> createCommandList() { return std::make_unique<RenderCommandList>(); }
};
struct RenderWorker {
    RenderDevice *device;
    std::unique_ptr<CommandQueue> commandQueue = std::make_unique<CommandQueue>();
    std::unique_ptr<RenderCommandList> commandList = std::make_unique<RenderCommandList>();
    RenderWorker(RenderDevice *device, const char *, RenderCommandListType) : device(device) {}
    void execute() {}
    void wait() {}
};
struct ElapsedTimer { uint64_t elapsedMicroseconds() { return 1; } };
struct FileSystem {
    bool load(const std::string &, std::vector<uint8_t> &bytes) { bytes = { 1 }; return true; }
};
struct TextureUpload {};
struct ReplacementResolvedPath {};
struct TextureMapAddition {};
struct ReplacementMapAddition {};
struct RenderTextureBarrier {};

struct TextureCache {
    struct StreamDescription {
        uint32_t fileSystemIndex = 0;
        std::string relativePath;
        bool fromPreload = false;
    };
    struct StreamResult {
        Texture *texture;
        uint32_t fileSystemIndex;
        std::string relativePath;
        bool fromPreload;
        StreamResult(Texture *texture, uint32_t index, const std::string &path, bool preload)
            : texture(texture), fileSystemIndex(index), relativePath(path), fromPreload(preload) {}
    };
    struct StreamThread {
        std::unique_ptr<RenderWorker> worker;
        TextureCache *textureCache = nullptr;
        std::unique_ptr<std::thread> thread;
        DelayedFlag threadRunning;
        std::unique_ptr<RenderBuffer> uploadResource;
        StreamThread(TextureCache *textureCache);
        ~StreamThread();
        void loop();
    };

    const ShaderLibrary *shaderLibrary = nullptr;
    std::vector<TextureUpload> uploadQueue;
    std::vector<ReplacementResolvedPath> resolvedPathQueue;
    std::vector<StreamResult> streamResultQueue;
    std::mutex uploadQueueMutex, streamDescStackMutex;
    std::condition_variable uploadQueueChanged, streamDescStackChanged;
    std::unique_ptr<std::thread> uploadThread;
    DelayedFlag uploadThreadRunning;
    std::stack<StreamDescription> streamDescStack;
    int32_t streamDescStackActiveCount = 0;
    std::list<std::unique_ptr<StreamThread>> streamThreads;
    struct { struct { std::vector<std::unique_ptr<FileSystem>> fileSystems; } replacementMap; } textureMap;
    RenderWorker *directWorker = nullptr, *copyWorker = nullptr;
    std::unique_ptr<RenderCommandList> loaderCommandList;
    std::unique_ptr<GpuObject> loaderCommandFence, copyToDirectSemaphore, uploadResourcePool;
    std::vector<int> descriptorSets, tmemUploadResources, replacementUploadResources;
    uint32_t lockCounter = 0;
    std::atomic<size_t> uploaded = 0;

    TextureCache(RenderWorker *directWorker, RenderWorker *copyWorker, uint32_t threadCount, const ShaderLibrary *shaderLibrary);
    ~TextureCache();
    void uploadThreadLoop();
    void waitForAllStreamThreads(bool clearQueueImmediately);
    void addStreamLoadTime(uint64_t) {}
    static Texture *loadTextureFromBytes(RenderDevice *, RenderCommandList *, const std::vector<uint8_t> &, std::unique_ptr<RenderBuffer> &) {
        static Texture texture;
        return &texture;
    }
    void stream(const std::string &path) {
        { const std::scoped_lock lock(streamDescStackMutex); streamDescStack.push({ 0, path, false }); }
        streamDescStackChanged.notify_all();
    }
};

@PRODUCTION_THREADS@

void TextureCache::uploadThreadLoop() {
    @PRODUCTION_UPLOAD_WAIT@
        uploaded += streamResultQueueCopy.size();
    }
}

static RenderDevice device;
static RenderWorker directWorker(&device, "direct", RenderCommandListType::COPY);
static RenderWorker copyWorker(&device, "copy", RenderCommandListType::COPY);
static const ShaderLibrary library;

static std::unique_ptr<TextureCache> makeTextures(uint32_t threads) {
    auto cache = std::make_unique<TextureCache>(&directWorker, &copyWorker, threads, &library);
    const std::scoped_lock lock(cache->streamDescStackMutex);
    cache->textureMap.replacementMap.fileSystems.push_back(std::make_unique<FileSystem>());
    return cache;
}

template<typename Create>
static void stopsWhileCheckingItsPredicate(const char *label, Create create) {
    flagReadsStarted = 0;
    delayFlagReads = true;
    auto *worker = create().release();
    eventually("worker never reached its wait", [] { return flagReadsStarted >= 2; });
    finishesWithin(label, [worker] { delete worker; });
    delayFlagReads = false;
}

int main(int argc, char **argv) {
    const std::string scenario = argc == 2 ? argv[1] : "";
    if (scenario.find("at-startup") != std::string::npos) startupDelay = 60;
    static RasterShaderCache shaders;
    const auto compiler = [] { return std::make_unique<RasterShaderCache::CompilationThread>(&shaders); };
    const auto uploader = [] { return makeTextures(0); };

    if (scenario == "compiler-keeps-working") {
        auto worker = compiler();
        for (uint64_t id = 1; id <= 3; ++id) {
            shaders.submit(id);
            eventually("a shader compiler exited while its cache was running", [id] { return shaders.compiled() == id; });
        }
        finishesWithin("an idle shader compiler never stopped", [&] { worker.reset(); });
    } else if (scenario == "compiler-prewarms") {
        auto worker = compiler();
        for (uint64_t id : {1, 1, 2, 3}) shaders.prewarm(id);
        eventually("cached shaders were not compiled while the game asked for none", [] { return shaders.compiled() == 3; });
        finishesWithin("a shader compiler never stopped after the cached shaders", [&] { worker.reset(); });
    } else if (scenario == "compiler-stops-at-startup") {
        auto *worker = compiler().release();
        finishesWithin("a shader compiler overwrote the stop issued while it started", [worker] { delete worker; });
    } else if (scenario == "compiler-stops-before-wait") {
        stopsWhileCheckingItsPredicate("a shader compiler slept through its stop", compiler);
    } else if (scenario == "textures-keep-working") {
        auto cache = makeTextures(1);
        for (size_t count = 1; count <= 3; ++count) {
            cache->stream("texture" + std::to_string(count));
            eventually("a texture was not streamed and uploaded", [&] { return cache->uploaded == count; });
        }
        finishesWithin("an idle texture cache never stopped", [&] { cache.reset(); });
    } else if (scenario == "uploader-stops-at-startup") {
        auto *cache = uploader().release();
        finishesWithin("the upload thread overwrote the stop issued while it started", [cache] { delete cache; });
    } else if (scenario == "uploader-stops-before-wait") {
        stopsWhileCheckingItsPredicate("the upload thread slept through its stop", uploader);
    } else if (scenario == "streamer-stops-at-startup" || scenario == "streamer-stops-before-wait") {
        static auto cache = makeTextures(0);
        const auto streamer = [] { return std::make_unique<TextureCache::StreamThread>(cache.get()); };
        if (scenario == "streamer-stops-at-startup") {
            auto *worker = streamer().release();
            finishesWithin("a stream thread overwrote the stop issued while it started", [worker] { delete worker; });
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            stopsWhileCheckingItsPredicate("a stream thread slept through its stop", streamer);
        }
    } else {
        return 2;
    }
    std::_Exit(0);
}
