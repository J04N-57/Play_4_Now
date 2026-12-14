/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Cache asincrono LRU de portadas y fondos (v1.25)
 *
 * - 2 hilos paralelos dedicados (1 MiB cada uno en PS4):
 *     * Hilo de portadas verticales (prioridad a las visibles)
 *     * Hilo exclusivo de fondo panoramico (sin esperar cola de portadas)
 * - Pool sceHttp propio en PS4 con Keep-Alive por host (sin competir con HttpMutex).
 * - Cache persistente en disco dentro de /data/p4ncloud/covers:
 *     * Miniatura binaria pre-escalada RGB565 (.t565) -> carga en <1 ms sin decodificar JPEG.
 *     * Respaldo comprimido (.img) para cambios de resolucion 1080p <-> 720p sin re-descargar.
 *     * Cuota maxima en disco (200 MiB) con poda LRU automatica al iniciar.
 * - Presupuesto acotado en RAM (64 portadas biblioteca + 72 portadas tienda + 8 fondos)
 *   + ClearRamCache() obligatorio antes del stream.
 */
#pragma once

#include "ui_canvas.hpp"

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

namespace p4n::ui {

enum class ImageSlotKind : uint8_t {
    Cover      = 0,
    Hero       = 1,
    StoreCover = 2,
    Screenshot = 3,
};

class UiImageCache {
  public:
    using FetchFn = std::function<bool(const std::string& url, std::string& outBytes)>;

    UiImageCache() = default;
    ~UiImageCache();

    UiImageCache(const UiImageCache&) = delete;
    UiImageCache& operator=(const UiImageCache&) = delete;

    void Start(FetchFn fetcher, const std::string& diskCacheDir);
    void Stop();

    void SetTargetSizes(int coverW, int coverH, int heroW, int heroH);
    void SetStoreCoverTargetSize(int storeCoverW, int storeCoverH);
    void SetScreenshotTargetSize(int screenshotW, int screenshotH);

    std::shared_ptr<const RgbaImage> RequestCover(const std::string& url, bool highPriority = false);
    std::shared_ptr<const RgbaImage> RequestStoreCover(const std::string& url, bool highPriority = false);
    std::shared_ptr<const RgbaImage> RequestScreenshot(const std::string& url, bool highPriority = true);
    std::shared_ptr<const RgbaImage> RequestHeroDebounced(const std::string& url,
                                                          uint32_t nowMs,
                                                          uint32_t debounceMs = 150);

    bool HasPendingHeroDebounce() const;
    void ClearRamCache();
    uint64_t Revision() const { return revision_.load(std::memory_order_acquire); }

    void InjectForTest(const std::string& url, ImageSlotKind kind, RgbaImage img);
    static std::string DiskPathFor(const std::string& dir, const std::string& url, ImageSlotKind kind);
    static std::string ThumbPathFor(const std::string& dir, const std::string& url, ImageSlotKind kind);
    static bool SaveRgb565Thumb(const std::string& dir, const std::string& path, const RgbaImage& img);
    static bool LoadRgb565Thumb(const std::string& path, int expectedW, int expectedH, RgbaImage& out);

  private:
    struct CacheEntry {
        std::shared_ptr<RgbaImage> image;
        uint64_t lastUse = 0;
        bool failed = false;
    };

    struct PendingJob {
        std::string url;
        ImageSlotKind kind = ImageSlotKind::Cover;
    };

    struct WorkerContext {
        UiImageCache* self = nullptr;
        ImageSlotKind kind = ImageSlotKind::Cover;
    };

    static void* WorkerTrampoline(void* arg);
    void WorkerLoop(ImageSlotKind kind);
    void EnqueueLocked(const std::string& url, ImageSlotKind kind, bool front);
    void EvictLruLocked(ImageSlotKind kind);
    static void PruneDiskCache(const std::string& dir, uint64_t maxBytes);
    static std::string MakeKey(const std::string& url, ImageSlotKind kind);

    static constexpr size_t kMaxRamCovers = 64;
    static constexpr size_t kMaxRamStoreCovers = 72;
    static constexpr size_t kMaxRamHeroes = 8;
    static constexpr size_t kMaxRamScreenshots = 24;
    static constexpr size_t kMaxPendingCovers = 48;
    static constexpr size_t kMaxPendingHeroes = 6;
    static constexpr uint64_t kMaxDiskCacheBytes = 200ULL * 1024ULL * 1024ULL;

    FetchFn fetcher_;
    std::string diskDir_;
    mutable std::mutex mutex_;
    std::unordered_map<std::string, CacheEntry> entries_;
    std::deque<PendingJob> coverQueue_;
    std::deque<PendingJob> heroQueue_;
    std::string pendingHeroUrl_;
    uint32_t pendingHeroSinceMs_ = 0;
    bool pendingHeroDispatched_ = false;
    uint64_t lruClock_ = 1;

    std::atomic<int> coverTargetW_{272};
    std::atomic<int> coverTargetH_{322};
    std::atomic<int> storeCoverTargetW_{282};
    std::atomic<int> storeCoverTargetH_{216};
    std::atomic<int> screenshotTargetW_{429};
    std::atomic<int> screenshotTargetH_{224};
    std::atomic<int> heroTargetW_{1280};
    std::atomic<int> heroTargetH_{720};

    std::atomic<uint64_t> revision_{0};
    std::atomic<bool> running_{false};
    bool coverThreadStarted_ = false;
    bool heroThreadStarted_ = false;
    void* coverThreadHandle_ = nullptr;
    void* heroThreadHandle_ = nullptr;
    WorkerContext coverCtx_{};
    WorkerContext heroCtx_{};

    int32_t ps4NetPool_ = -1;
    int32_t ps4SslCtx_ = -1;
    int32_t ps4HttpCtx_ = -1;
};

}  // namespace p4n::ui
