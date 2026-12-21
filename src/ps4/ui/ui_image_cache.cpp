/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_image_cache.hpp"
#include "ui_image_decode.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

#if defined(__ORBIS__)
#include <orbis/Http.h>
#include <orbis/Net.h>
#include <orbis/Ssl.h>
#include <orbis/Sysmodule.h>
#endif

#if defined(__ORBIS__) || defined(__unix__) || defined(__APPLE__)
#include <dirent.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>
#define P4N_CACHE_POSIX_THREADS 1
#else
#include <chrono>
#include <thread>
#define P4N_CACHE_POSIX_THREADS 0
#endif

namespace p4n::ui {

namespace {

constexpr uint32_t kThumbMagic = 0x354E3450u;  // "P4N5"

uint64_t Fnv1a64(const std::string& s) {
    uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    return h;
}

#ifdef __ORBIS__
extern "C" int sceKernelUsleep(unsigned int microseconds);
#endif

void SleepMs(unsigned ms) {
#if defined(__ORBIS__)
    (void)sceKernelUsleep(ms * 1000u);
#elif P4N_CACHE_POSIX_THREADS
    struct timespec ts{};
    ts.tv_sec = static_cast<time_t>(ms / 1000u);
    ts.tv_nsec = static_cast<long>((ms % 1000u) * 1000000u);
    (void)nanosleep(&ts, nullptr);
#else
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
#endif
}

bool ReadFileBytes(const std::string& path, std::string& out) {
    out.clear();
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    if (std::fseek(f, 0, SEEK_END) != 0) {
        std::fclose(f);
        return false;
    }
    const long sz = std::ftell(f);
    if (sz <= 0 || sz > 6L * 1024L * 1024L || std::fseek(f, 0, SEEK_SET) != 0) {
        std::fclose(f);
        return false;
    }
    out.resize(static_cast<size_t>(sz));
    const size_t got = std::fread(out.data(), 1, out.size(), f);
    std::fclose(f);
    if (got != out.size()) {
        out.clear();
        return false;
    }
    return true;
}

void EnsureDir(const std::string& dir) {
    if (dir.empty()) return;
#if P4N_CACHE_POSIX_THREADS
    mkdir("/data/p4ncloud", 0777);
    mkdir(dir.c_str(), 0777);
#endif
}

void WriteFileBytes(const std::string& dir, const std::string& path, const void* data, size_t size) {
    if (dir.empty() || path.empty() || !data || size == 0) return;
    EnsureDir(dir);
    const std::string tmp = path + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return;
    const bool ok = (std::fwrite(data, 1, size, f) == size) && (std::fflush(f) == 0);
    std::fclose(f);
    if (ok) {
        if (std::rename(tmp.c_str(), path.c_str()) != 0) {
            std::remove(tmp.c_str());
        }
    } else {
        std::remove(tmp.c_str());
    }
}

#ifdef __ORBIS__
std::string ExtractUrlHost(const std::string& url) {
    const size_t pos = url.find("://");
    if (pos == std::string::npos) return {};
    const size_t start = pos + 3;
    const size_t slash = url.find('/', start);
    return (slash == std::string::npos) ? url.substr(start) : url.substr(start, slash - start);
}

class Ps4KeepAliveFetcher {
  public:
    explicit Ps4KeepAliveFetcher(int32_t httpCtx) : httpCtx_(httpCtx) {}
    ~Ps4KeepAliveFetcher() { ResetAll(); }

    bool Get(const std::string& url, std::string& outBytes, const std::atomic<bool>& running) {
        outBytes.clear();
        if (httpCtx_ < 0 || url.rfind("https://", 0) != 0) return false;
        if (!EnsureTemplate()) return false;

        const std::string host = ExtractUrlHost(url);
        if (host.empty()) return false;

        for (int attempt = 0; attempt < 2 && running.load(std::memory_order_acquire); ++attempt) {
            if (connId_ < 0 || connHost_ != host) {
                ResetConnection();
                connId_ = sceHttpCreateConnectionWithURL(tmplId_, url.c_str(), true);
                if (connId_ < 0) {
                    connId_ = -1;
                    connHost_.clear();
                    return false;
                }
                connHost_ = host;
            }

            const int32_t reqId = sceHttpCreateRequestWithURL2(connId_, "GET", url.c_str(), 0);
            if (reqId < 0) {
                ResetConnection();
                continue;
            }
            (void)sceHttpAddRequestHeader(reqId, "Accept", "image/jpeg,image/png,image/*,*/*;q=0.8", 0);
            (void)sceHttpAddRequestHeader(reqId, "Connection", "keep-alive", 0);

            int32_t rc = sceHttpSendRequest(reqId, nullptr, 0);
            int32_t status = 0;
            if (rc >= 0) rc = sceHttpGetStatusCode(reqId, &status);

            if (rc < 0) {
                sceHttpDeleteRequest(reqId);
                ResetConnection();
                continue;
            }

            if (status != 200) {
                sceHttpDeleteRequest(reqId);
                return false;
            }

            std::string body;
            body.reserve(48 * 1024);
            char buf[16 * 1024];
            bool readOk = true;
            constexpr size_t kMaxImgBytes = 4u * 1024u * 1024u;
            while (running.load(std::memory_order_acquire)) {
                const int32_t n = sceHttpReadData(reqId, buf, sizeof(buf));
                if (n < 0) {
                    readOk = false;
                    break;
                }
                if (n == 0) break;
                if (body.size() + static_cast<size_t>(n) > kMaxImgBytes) {
                    readOk = false;
                    break;
                }
                body.append(buf, static_cast<size_t>(n));
            }
            sceHttpDeleteRequest(reqId);

            if (readOk && !body.empty()) {
                outBytes = std::move(body);
                return true;
            }
            ResetConnection();
        }
        return false;
    }

  private:
    bool EnsureTemplate() {
        if (tmplId_ >= 0) return true;
        tmplId_ = sceHttpCreateTemplate(httpCtx_, "Play4Now-UI/1.25", ORBIS_HTTP_VERSION_1_1, 0);
        if (tmplId_ < 0) {
            tmplId_ = -1;
            return false;
        }
        constexpr uint32_t kTimeoutUs = 5000u * 1000u;
        (void)sceHttpSetConnectTimeOut(tmplId_, kTimeoutUs);
        (void)sceHttpSetResolveTimeOut(tmplId_, kTimeoutUs);
        (void)sceHttpSetSendTimeOut(tmplId_, kTimeoutUs);
        (void)sceHttpSetRecvTimeOut(tmplId_, kTimeoutUs);
        return true;
    }

    void ResetConnection() {
        if (connId_ >= 0) {
            sceHttpDeleteConnection(connId_);
            connId_ = -1;
        }
        connHost_.clear();
    }

    void ResetAll() {
        ResetConnection();
        if (tmplId_ >= 0) {
            sceHttpDeleteTemplate(tmplId_);
            tmplId_ = -1;
        }
    }

    int32_t httpCtx_ = -1;
    int32_t tmplId_ = -1;
    int32_t connId_ = -1;
    std::string connHost_;
};
#endif

}  // namespace

UiImageCache::~UiImageCache() { Stop(); }

std::string UiImageCache::MakeKey(const std::string& url, ImageSlotKind kind) {
    if (kind == ImageSlotKind::Hero) return "H:" + url;
    if (kind == ImageSlotKind::StoreCover) return "S:" + url;
    if (kind == ImageSlotKind::Screenshot) return "T:" + url;
    return "C:" + url;
}

std::string UiImageCache::DiskPathFor(const std::string& dir, const std::string& url, ImageSlotKind kind) {
    if (dir.empty() || url.empty()) return {};
    char buf[64];
    const char tag = (kind == ImageSlotKind::Hero) ? 'h' : ((kind == ImageSlotKind::Screenshot) ? 't' : 'c');
    std::snprintf(buf, sizeof(buf), "/%016llx_%c.img",
                  static_cast<unsigned long long>(Fnv1a64(url)),
                  tag);
    return dir + buf;
}

std::string UiImageCache::ThumbPathFor(const std::string& dir, const std::string& url, ImageSlotKind kind) {
    if (dir.empty() || url.empty()) return {};
    char buf[64];
    const char tag = (kind == ImageSlotKind::Hero)
                         ? 'h'
                         : ((kind == ImageSlotKind::StoreCover)
                                ? 's'
                                : ((kind == ImageSlotKind::Screenshot) ? 't' : 'c'));
    std::snprintf(buf, sizeof(buf), "/%016llx_%c.t565",
                  static_cast<unsigned long long>(Fnv1a64(url)), tag);
    return dir + buf;
}

bool UiImageCache::SaveRgb565Thumb(const std::string& dir, const std::string& path, const RgbaImage& img) {
    if (dir.empty() || path.empty() || !img.valid()) return false;
    if (img.width > 1920 || img.height > 1080) return false;
    const size_t pxCount = static_cast<size_t>(img.width) * static_cast<size_t>(img.height);
    std::vector<uint8_t> out(8u + pxCount * 2u);
    const uint32_t magic = kThumbMagic;
    const uint16_t w16 = static_cast<uint16_t>(img.width);
    const uint16_t h16 = static_cast<uint16_t>(img.height);
    std::memcpy(out.data() + 0, &magic, 4);
    std::memcpy(out.data() + 4, &w16, 2);
    std::memcpy(out.data() + 6, &h16, 2);
    uint16_t* dst = reinterpret_cast<uint16_t*>(out.data() + 8);
    const uint8_t* src = img.pixels.data();
    for (size_t i = 0; i < pxCount; ++i) {
        const uint16_t r = static_cast<uint16_t>(src[0] >> 3);
        const uint16_t g = static_cast<uint16_t>(src[1] >> 2);
        const uint16_t b = static_cast<uint16_t>(src[2] >> 3);
        dst[i] = static_cast<uint16_t>((r << 11) | (g << 5) | b);
        src += 4;
    }
    WriteFileBytes(dir, path, out.data(), out.size());
    return true;
}

bool UiImageCache::LoadRgb565Thumb(const std::string& path, int expectedW, int expectedH, RgbaImage& out) {
    out.clear();
    if (path.empty() || expectedW <= 0 || expectedH <= 0) return false;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    uint8_t hdr[8]{};
    if (std::fread(hdr, 1, 8, f) != 8) {
        std::fclose(f);
        return false;
    }
    uint32_t magic = 0;
    uint16_t w16 = 0, h16 = 0;
    std::memcpy(&magic, hdr + 0, 4);
    std::memcpy(&w16, hdr + 4, 2);
    std::memcpy(&h16, hdr + 6, 2);
    if (magic != kThumbMagic || static_cast<int>(w16) != expectedW || static_cast<int>(h16) != expectedH) {
        std::fclose(f);
        return false;
    }
    const size_t pxCount = static_cast<size_t>(w16) * static_cast<size_t>(h16);
    std::vector<uint16_t> raw(pxCount);
    const size_t got = std::fread(raw.data(), 2, pxCount, f);
    std::fclose(f);
    if (got != pxCount) return false;

    out.width = static_cast<int>(w16);
    out.height = static_cast<int>(h16);
    out.pixels.resize(pxCount * 4u);
    uint8_t* dst = out.pixels.data();
    for (size_t i = 0; i < pxCount; ++i) {
        const uint16_t v = raw[i];
        const uint8_t r5 = static_cast<uint8_t>((v >> 11) & 0x1Fu);
        const uint8_t g6 = static_cast<uint8_t>((v >> 5) & 0x3Fu);
        const uint8_t b5 = static_cast<uint8_t>(v & 0x1Fu);
        dst[0] = static_cast<uint8_t>((r5 << 3) | (r5 >> 2));
        dst[1] = static_cast<uint8_t>((g6 << 2) | (g6 >> 4));
        dst[2] = static_cast<uint8_t>((b5 << 3) | (b5 >> 2));
        dst[3] = 255u;
        dst += 4;
    }
    return true;
}

void UiImageCache::PruneDiskCache(const std::string& dir, uint64_t maxBytes) {
#if P4N_CACHE_POSIX_THREADS
    if (dir.empty() || maxBytes == 0) return;
    DIR* d = opendir(dir.c_str());
    if (!d) return;
    struct DiskEntry {
        std::string path;
        uint64_t size = 0;
        time_t mtime = 0;
    };
    std::vector<DiskEntry> files;
    uint64_t totalBytes = 0;
    while (dirent* ent = readdir(d)) {
        const std::string name = ent->d_name;
        if (name.empty() || name[0] == '.') continue;
        const std::string full = dir + "/" + name;
        struct stat st{};
        if (stat(full.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
        const uint64_t sz = static_cast<uint64_t>(std::max<off_t>(0, st.st_size));
        totalBytes += sz;
        files.push_back(DiskEntry{full, sz, st.st_mtime});
    }
    closedir(d);
    if (totalBytes <= maxBytes) return;

    std::sort(files.begin(), files.end(), [](const DiskEntry& a, const DiskEntry& b) {
        return a.mtime < b.mtime;
    });
    const uint64_t targetBytes = (maxBytes * 85ULL) / 100ULL;
    for (const auto& f : files) {
        if (totalBytes <= targetBytes) break;
        if (std::remove(f.path.c_str()) == 0) {
            totalBytes = (totalBytes > f.size) ? (totalBytes - f.size) : 0;
        }
    }
#else
    (void)dir;
    (void)maxBytes;
#endif
}

void UiImageCache::SetTargetSizes(int coverW, int coverH, int heroW, int heroH) {
    if (coverW > 32 && coverH > 32) {
        coverTargetW_.store(std::clamp(coverW, 64, 512), std::memory_order_relaxed);
        coverTargetH_.store(std::clamp(coverH, 64, 720), std::memory_order_relaxed);
    }
    if (heroW > 64 && heroH > 64) {
        heroTargetW_.store(std::clamp(heroW, 320, 1920), std::memory_order_relaxed);
        heroTargetH_.store(std::clamp(heroH, 120, 1080), std::memory_order_relaxed);
    }
}

void UiImageCache::SetStoreCoverTargetSize(int storeCoverW, int storeCoverH) {
    if (storeCoverW > 32 && storeCoverH > 32) {
        storeCoverTargetW_.store(std::clamp(storeCoverW, 64, 512), std::memory_order_relaxed);
        storeCoverTargetH_.store(std::clamp(storeCoverH, 64, 720), std::memory_order_relaxed);
    }
}

void UiImageCache::SetScreenshotTargetSize(int screenshotW, int screenshotH) {
    if (screenshotW > 64 && screenshotH > 48) {
        screenshotTargetW_.store(std::clamp(screenshotW, 120, 960), std::memory_order_relaxed);
        screenshotTargetH_.store(std::clamp(screenshotH, 64, 540), std::memory_order_relaxed);
    }
}

void UiImageCache::Start(FetchFn fetcher, const std::string& diskCacheDir) {
    Stop();
    fetcher_ = std::move(fetcher);
    diskDir_ = diskCacheDir;
    running_.store(true, std::memory_order_release);

#ifdef __ORBIS__
    if (!fetcher_) {
        (void)sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET);
        (void)sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL);
        (void)sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP);
        ps4NetPool_ = sceNetPoolCreate("p4n-ui-img", 64 * 1024, 0);
        if (ps4NetPool_ >= 0) {
            ps4SslCtx_ = sceSslInit(256 * 1024);
            if (ps4SslCtx_ >= 0) {
                ps4HttpCtx_ = sceHttpInit(ps4NetPool_, ps4SslCtx_, 512 * 1024);
            }
        }
    }
#endif

    coverCtx_ = WorkerContext{this, ImageSlotKind::Cover};
    heroCtx_  = WorkerContext{this, ImageSlotKind::Hero};

#if P4N_CACHE_POSIX_THREADS
    auto spawnPosix = [&](WorkerContext* ctx, void*& handleOut, bool& startedOut) {
        auto* tid = new pthread_t{};
        pthread_attr_t attr{};
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 1024u * 1024u);
        if (pthread_create(tid, &attr, &UiImageCache::WorkerTrampoline, ctx) == 0) {
            handleOut = tid;
            startedOut = true;
        } else {
            delete tid;
        }
        pthread_attr_destroy(&attr);
    };
    spawnPosix(&coverCtx_, coverThreadHandle_, coverThreadStarted_);
    spawnPosix(&heroCtx_,  heroThreadHandle_,  heroThreadStarted_);
    if (!coverThreadStarted_ && !heroThreadStarted_) {
        running_.store(false, std::memory_order_release);
    }
#else
    auto* cth = new std::thread([this]() { WorkerLoop(ImageSlotKind::Cover); });
    coverThreadHandle_ = cth;
    coverThreadStarted_ = true;
    auto* hth = new std::thread([this]() { WorkerLoop(ImageSlotKind::Hero); });
    heroThreadHandle_ = hth;
    heroThreadStarted_ = true;
#endif
}

void UiImageCache::Stop() {
    running_.store(false, std::memory_order_release);
    auto joinOne = [](void*& handle, bool& started) {
        if (!started || !handle) return;
#if P4N_CACHE_POSIX_THREADS
        auto* tid = static_cast<pthread_t*>(handle);
        pthread_join(*tid, nullptr);
        delete tid;
#else
        auto* th = static_cast<std::thread*>(handle);
        if (th->joinable()) th->join();
        delete th;
#endif
        handle = nullptr;
        started = false;
    };
    joinOne(coverThreadHandle_, coverThreadStarted_);
    joinOne(heroThreadHandle_, heroThreadStarted_);

#ifdef __ORBIS__
    if (ps4HttpCtx_ >= 0) {
        (void)sceHttpTerm(ps4HttpCtx_);
        ps4HttpCtx_ = -1;
    }
    ps4SslCtx_ = -1;
    if (ps4NetPool_ >= 0) {
        sceNetPoolDestroy(ps4NetPool_);
        ps4NetPool_ = -1;
    }
#endif

    std::lock_guard<std::mutex> lock(mutex_);
    coverQueue_.clear();
    heroQueue_.clear();
}

void UiImageCache::ClearRamCache() {
    std::lock_guard<std::mutex> lock(mutex_);
    entries_.clear();
    coverQueue_.clear();
    heroQueue_.clear();
    pendingHeroUrl_.clear();
    pendingHeroSinceMs_ = 0;
    pendingHeroDispatched_ = false;
}

bool UiImageCache::HasPendingHeroDebounce() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return !pendingHeroUrl_.empty() && !pendingHeroDispatched_;
}

void UiImageCache::InjectForTest(const std::string& url, ImageSlotKind kind, RgbaImage img) {
    std::lock_guard<std::mutex> lock(mutex_);
    const std::string key = MakeKey(url, kind);
    CacheEntry entry{};
    entry.image = std::make_shared<RgbaImage>(std::move(img));
    entry.lastUse = ++lruClock_;
    entry.failed = false;
    entries_[key] = std::move(entry);
    EvictLruLocked(kind);
    revision_.fetch_add(1, std::memory_order_release);
}

void UiImageCache::EnqueueLocked(const std::string& url, ImageSlotKind kind, bool front) {
    if (url.empty() || !running_.load(std::memory_order_acquire)) return;
    auto& q = (kind == ImageSlotKind::Hero) ? heroQueue_ : coverQueue_;
    const size_t maxQ = (kind == ImageSlotKind::Hero) ? kMaxPendingHeroes : kMaxPendingCovers;

    for (auto it = q.begin(); it != q.end(); ++it) {
        if (it->url == url && it->kind == kind) {
            if (front && it != q.begin()) {
                PendingJob moved = std::move(*it);
                q.erase(it);
                q.push_front(std::move(moved));
            }
            return;
        }
    }
    if (q.size() >= maxQ) {
        q.pop_back();
    }
    if (front) {
        q.push_front(PendingJob{url, kind});
    } else {
        q.push_back(PendingJob{url, kind});
    }
}

void UiImageCache::EvictLruLocked(ImageSlotKind kind) {
    const size_t limit = (kind == ImageSlotKind::Hero)
                             ? kMaxRamHeroes
                             : ((kind == ImageSlotKind::StoreCover)
                                    ? kMaxRamStoreCovers
                                    : ((kind == ImageSlotKind::Screenshot) ? kMaxRamScreenshots : kMaxRamCovers));
    const char prefix = (kind == ImageSlotKind::Hero)
                            ? 'H'
                            : ((kind == ImageSlotKind::StoreCover)
                                   ? 'S'
                                   : ((kind == ImageSlotKind::Screenshot) ? 'T' : 'C'));

    size_t count = 0;
    for (const auto& kv : entries_) {
        if (!kv.first.empty() && kv.first[0] == prefix && kv.second.image) ++count;
    }
    while (count > limit) {
        auto victim = entries_.end();
        uint64_t oldest = UINT64_MAX;
        for (auto it = entries_.begin(); it != entries_.end(); ++it) {
            if (!it->first.empty() && it->first[0] == prefix && it->second.image) {
                if (it->second.lastUse < oldest) {
                    oldest = it->second.lastUse;
                    victim = it;
                }
            }
        }
        if (victim == entries_.end()) break;
        entries_.erase(victim);
        --count;
    }
}

std::shared_ptr<const RgbaImage> UiImageCache::RequestCover(const std::string& url, bool highPriority) {
    if (url.empty()) return nullptr;
    std::lock_guard<std::mutex> lock(mutex_);
    const std::string key = MakeKey(url, ImageSlotKind::Cover);
    auto it = entries_.find(key);
    if (it != entries_.end()) {
        it->second.lastUse = ++lruClock_;
        return it->second.image;
    }
    EnqueueLocked(url, ImageSlotKind::Cover, highPriority);
    return nullptr;
}

std::shared_ptr<const RgbaImage> UiImageCache::RequestStoreCover(const std::string& url, bool highPriority) {
    if (url.empty()) return nullptr;
    std::lock_guard<std::mutex> lock(mutex_);
    const std::string key = MakeKey(url, ImageSlotKind::StoreCover);
    auto it = entries_.find(key);
    if (it != entries_.end()) {
        it->second.lastUse = ++lruClock_;
        return it->second.image;
    }
    EnqueueLocked(url, ImageSlotKind::StoreCover, highPriority);
    return nullptr;
}

std::shared_ptr<const RgbaImage> UiImageCache::RequestScreenshot(const std::string& url, bool highPriority) {
    if (url.empty()) return nullptr;
    std::lock_guard<std::mutex> lock(mutex_);
    const std::string key = MakeKey(url, ImageSlotKind::Screenshot);
    auto it = entries_.find(key);
    if (it != entries_.end()) {
        it->second.lastUse = ++lruClock_;
        return it->second.image;
    }
    EnqueueLocked(url, ImageSlotKind::Screenshot, highPriority);
    return nullptr;
}

std::shared_ptr<const RgbaImage> UiImageCache::RequestHeroDebounced(const std::string& url,
                                                                    uint32_t nowMs,
                                                                    uint32_t debounceMs) {
    if (url.empty()) return nullptr;
    std::lock_guard<std::mutex> lock(mutex_);
    const std::string key = MakeKey(url, ImageSlotKind::Hero);
    auto it = entries_.find(key);
    if (it != entries_.end()) {
        it->second.lastUse = ++lruClock_;
        pendingHeroUrl_.clear();
        pendingHeroDispatched_ = true;
        return it->second.image;
    }
    if (pendingHeroUrl_ != url) {
        pendingHeroUrl_ = url;
        pendingHeroSinceMs_ = nowMs;
        pendingHeroDispatched_ = false;
        if (debounceMs == 0) {
            EnqueueLocked(url, ImageSlotKind::Hero, true);
            pendingHeroDispatched_ = true;
        }
        return nullptr;
    }
    if (!pendingHeroDispatched_ && static_cast<uint32_t>(nowMs - pendingHeroSinceMs_) >= debounceMs) {
        EnqueueLocked(url, ImageSlotKind::Hero, true);
        pendingHeroDispatched_ = true;
    }
    return nullptr;
}

void* UiImageCache::WorkerTrampoline(void* arg) {
    auto* ctx = static_cast<WorkerContext*>(arg);
    if (ctx && ctx->self) ctx->self->WorkerLoop(ctx->kind);
    return nullptr;
}

void UiImageCache::WorkerLoop(ImageSlotKind kind) {
#ifdef __ORBIS__
    Ps4KeepAliveFetcher ps4Fetcher(ps4HttpCtx_);
#endif
    if (kind == ImageSlotKind::Cover && !diskDir_.empty()) {
        PruneDiskCache(diskDir_, kMaxDiskCacheBytes);
    }

    while (running_.load(std::memory_order_acquire)) {
        PendingJob job{};
        bool hasJob = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto& q = (kind == ImageSlotKind::Hero) ? heroQueue_ : coverQueue_;
            while (!q.empty()) {
                job = std::move(q.front());
                q.pop_front();
                const std::string key = MakeKey(job.url, job.kind);
                if (entries_.find(key) == entries_.end()) {
                    hasJob = true;
                    break;
                }
            }
        }

        if (!hasJob) {
            SleepMs(14);
            continue;
        }

        const int targetW = (job.kind == ImageSlotKind::Hero)
                                ? heroTargetW_.load(std::memory_order_relaxed)
                                : ((job.kind == ImageSlotKind::StoreCover)
                                       ? storeCoverTargetW_.load(std::memory_order_relaxed)
                                       : ((job.kind == ImageSlotKind::Screenshot)
                                              ? screenshotTargetW_.load(std::memory_order_relaxed)
                                              : coverTargetW_.load(std::memory_order_relaxed)));
        const int targetH = (job.kind == ImageSlotKind::Hero)
                                ? heroTargetH_.load(std::memory_order_relaxed)
                                : ((job.kind == ImageSlotKind::StoreCover)
                                       ? storeCoverTargetH_.load(std::memory_order_relaxed)
                                       : ((job.kind == ImageSlotKind::Screenshot)
                                              ? screenshotTargetH_.load(std::memory_order_relaxed)
                                              : coverTargetH_.load(std::memory_order_relaxed)));

        RgbaImage decoded{};
        bool ok = false;

        // 1. Ruta ultrarrapida (<1 ms): miniatura RGB565 pre-escalada en disco (portadas)
        const std::string thumbPath = (job.kind != ImageSlotKind::Hero)
                                          ? ThumbPathFor(diskDir_, job.url, job.kind)
                                          : std::string();
        if (!thumbPath.empty() && LoadRgb565Thumb(thumbPath, targetW, targetH, decoded)) {
            ok = true;
        }

        // 2. Ruta disco comprimido (.img) o red con Keep-Alive
        if (!ok) {
            std::string encoded;
            bool fromNetwork = false;
            const std::string diskPath = DiskPathFor(diskDir_, job.url, job.kind);
            if (!diskPath.empty()) {
                ReadFileBytes(diskPath, encoded);
            }
            if (encoded.empty() && running_.load(std::memory_order_acquire)) {
                if (fetcher_) {
                    if (fetcher_(job.url, encoded) && !encoded.empty()) {
                        fromNetwork = true;
                    }
                }
#ifdef __ORBIS__
                else if (ps4HttpCtx_ >= 0) {
                    if (ps4Fetcher.Get(job.url, encoded, running_) && !encoded.empty()) {
                        fromNetwork = true;
                    }
                }
#endif
            }

            if (!encoded.empty()) {
                ok = DecodeImageToRgbaCover(encoded.data(), encoded.size(), targetW, targetH,
                                            decoded.pixels, decoded.width, decoded.height);
            }
            if (ok && fromNetwork && !diskPath.empty()) {
                WriteFileBytes(diskDir_, diskPath, encoded.data(), encoded.size());
            } else if (!ok && !fromNetwork && !diskPath.empty() && !encoded.empty()) {
                std::remove(diskPath.c_str());
            }
            if (ok && !thumbPath.empty() && decoded.valid()) {
                (void)SaveRgb565Thumb(diskDir_, thumbPath, decoded);
            }
        }

        if (!running_.load(std::memory_order_acquire)) break;

        {
            std::lock_guard<std::mutex> lock(mutex_);
            const std::string key = MakeKey(job.url, job.kind);
            CacheEntry entry{};
            entry.lastUse = ++lruClock_;
            if (ok && decoded.valid()) {
                entry.image = std::make_shared<RgbaImage>(std::move(decoded));
                entry.failed = false;
            } else {
                entry.failed = true;
            }
            entries_[key] = std::move(entry);
            EvictLruLocked(job.kind);
        }
        revision_.fetch_add(1, std::memory_order_release);
    }
}

}  // namespace p4n::ui
