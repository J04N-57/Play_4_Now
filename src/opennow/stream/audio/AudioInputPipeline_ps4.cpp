#define _POSIX_C_SOURCE 200809L
#include "AudioInputPipeline.hpp"
#include "../../stream_startup_diagnostics.hpp"

#include <orbis/Sysmodule.h>
#include <orbis/UserService.h>
#include <opus/opus.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <pthread.h>
#include <string>
#include <thread>
#include <vector>

// OpenOrbis ships empty void stubs in <orbis/AudioIn.h>.
// Declare the real Orbis libSceAudioIn ABI explicitly (linked with -lSceAudioIn).
extern "C" {
int32_t sceAudioInInit(void);
int32_t sceAudioInOpen(int32_t userId, uint32_t type, uint32_t index,
                       uint32_t len, uint32_t freq, uint32_t param);
int32_t sceAudioInInput(int32_t handle, void* destPtr);
int32_t sceAudioInGetSilentState(int32_t handle);
int32_t sceAudioInClose(int32_t handle);
}

namespace {
constexpr int kOpusRate = 48000;
constexpr int kOpusChannels = 1;
constexpr int kOpusFrameSamples = 480; // v1.26.7: 10 ms @ 48 kHz (a=ptime:10 y a=mic.frameSize:10 de NVIDIA)
constexpr uint32_t kAudioInTypeVoiceChat = 0;
constexpr uint32_t kAudioInTypeGeneral = 1;
constexpr uint32_t kAudioInFormatS16Mono = 0;
constexpr int32_t kAudioInAlreadyInit = static_cast<int32_t>(0x80260101u);
} // namespace

struct AudioInputPipeline::Impl {
    std::atomic<bool> running{false};
    std::atomic<bool> enabled{false};
    std::atomic<bool> device_open{false};
    pthread_t worker_tid{};
    bool worker_started = false;

    PacketCallback callback;
    OpusEncoder* encoder = nullptr;
    int32_t audio_in_handle = -1;
    uint32_t capture_len = 256;
    uint32_t capture_rate = 48000;

    std::atomic<int> init_rc{0};
    std::atomic<int> open_rc{-1};
    std::atomic<int> input_rc{0};
    std::atomic<int> opus_rc{0};
    std::atomic<int> user_id{ORBIS_USER_SERVICE_USER_ID_SYSTEM};
    std::atomic<uint64_t> frames_captured{0};
    std::atomic<uint64_t> packets_sent{0};
    std::atomic<int> input_level_pct{0};
    std::atomic<uint32_t> active_rate_hz{0};
    std::atomic<int> last_peak_pcm{0};
    std::atomic<int> window_peak_pcm{0};
    std::atomic<int32_t> last_silent_state{0};
    std::atomic<bool> worker_failed{false};

    bool init_encoder() {
        if (encoder) return true;
        int err = 0;
        encoder = opus_encoder_create(kOpusRate, kOpusChannels, OPUS_APPLICATION_VOIP, &err);
        opus_rc.store(err, std::memory_order_relaxed);
        if (!encoder || err != OPUS_OK) {
            encoder = nullptr;
            return false;
        }
        (void)opus_encoder_ctl(encoder, OPUS_SET_BITRATE(32000));
        (void)opus_encoder_ctl(encoder, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
        (void)opus_encoder_ctl(encoder, OPUS_SET_INBAND_FEC(1));
        (void)opus_encoder_ctl(encoder, OPUS_SET_COMPLEXITY(5));
        return true;
    }

    bool try_open_device() {
        if (audio_in_handle >= 0) return true;

#ifdef ORBIS_SYSMODULE_INTERNAL_AUDIOIN
        (void)sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_AUDIOIN);
#endif
        const int32_t irc = sceAudioInInit();
        init_rc.store(irc, std::memory_order_relaxed);
        if (irc < 0 && irc != kAudioInAlreadyInit) {
            char det[96];
            std::snprintf(det, sizeof(det), "init_rc=0x%08X", static_cast<unsigned>(irc));
            opennow::LogAppLifecycleEvent("MIC_INIT_FAILED", det);
            return false;
        }

        int32_t uid = ORBIS_USER_SERVICE_USER_ID_SYSTEM;
        (void)sceUserServiceInitialize(nullptr);
        if (sceUserServiceGetInitialUser(&uid) < 0) {
            uid = ORBIS_USER_SERVICE_USER_ID_SYSTEM;
        }
        user_id.store(uid, std::memory_order_relaxed);

        struct Profile { int32_t u; uint32_t type; uint32_t len; uint32_t rate; };
        const Profile profiles[] = {
            {uid, kAudioInTypeVoiceChat, 256, 48000},
            {uid, kAudioInTypeVoiceChat, 512, 48000},
            {uid, kAudioInTypeGeneral,   256, 48000},
            {uid, kAudioInTypeGeneral,   512, 48000},
            {uid, kAudioInTypeVoiceChat, 256, 16000},
            {ORBIS_USER_SERVICE_USER_ID_SYSTEM, kAudioInTypeVoiceChat, 256, 48000},
            {ORBIS_USER_SERVICE_USER_ID_SYSTEM, kAudioInTypeGeneral,   256, 48000},
        };

        int32_t last_rc = -1;
        for (const auto& p : profiles) {
            const int32_t h = sceAudioInOpen(p.u, p.type, 0, p.len, p.rate, kAudioInFormatS16Mono);
            last_rc = h;
            if (h >= 0) {
                audio_in_handle = h;
                capture_len = p.len;
                capture_rate = p.rate;
                open_rc.store(h, std::memory_order_relaxed);
                active_rate_hz.store(p.rate, std::memory_order_release);
                device_open.store(true, std::memory_order_release);
                char det[160];
                std::snprintf(det, sizeof(det), "handle=%d user=%d type=%u len=%u rate=%u",
                              h, p.u, p.type, p.len, p.rate);
                opennow::LogAppLifecycleEvent("MIC_DEVICE_OPEN_OK", det);
                return true;
            }
        }

        open_rc.store(last_rc, std::memory_order_relaxed);
        device_open.store(false, std::memory_order_release);
        return false;
    }

    void close_device() {
        if (audio_in_handle >= 0) {
            (void)sceAudioInClose(audio_in_handle);
            audio_in_handle = -1;
        }
        active_rate_hz.store(0, std::memory_order_release);
        input_level_pct.store(0, std::memory_order_release);
        last_peak_pcm.store(0, std::memory_order_relaxed);
        window_peak_pcm.store(0, std::memory_order_relaxed);
        last_silent_state.store(0, std::memory_order_release);
        device_open.store(false, std::memory_order_release);
    }

    void run() {
        try {
            if (!init_encoder()) {
                opennow::LogAppLifecycleEvent("MIC_OPUS_ENCODER_FAIL",
                    ("err=" + std::to_string(opus_rc.load())).c_str());
                return;
            }

            std::vector<int16_t> raw_buf(1024, 0);
            std::vector<int16_t> pcm_48k;
            pcm_48k.reserve(kOpusFrameSamples * 3);
            std::vector<uint8_t> opus_pkt(512, 0);
            auto next_open_retry = std::chrono::steady_clock::time_point{};
            int16_t prev_16k_sample = 0;
            bool open_fail_logged = false;

            while (running.load(std::memory_order_acquire)) {
                const bool want_mic = enabled.load(std::memory_order_acquire);
                if (!want_mic) {
                    pcm_48k.clear();
                    if (audio_in_handle >= 0) {
                        close_device();
                        opennow::LogAppLifecycleEvent("MIC_MUTED_DEVICE_CLOSED");
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(25));
                    continue;
                }

                if (audio_in_handle < 0) {
                    const auto now = std::chrono::steady_clock::now();
                    if (next_open_retry.time_since_epoch().count() != 0 && now < next_open_retry) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(25));
                        continue;
                    }
                    if (!try_open_device()) {
                        if (!open_fail_logged) {
                            char det[96];
                            std::snprintf(det, sizeof(det), "last_rc=0x%08X",
                                          static_cast<unsigned>(open_rc.load()));
                            opennow::LogAppLifecycleEvent("MIC_DEVICE_UNAVAILABLE", det);
                            open_fail_logged = true;
                        }
                        next_open_retry = now + std::chrono::seconds(2);
                        continue;
                    }
                    open_fail_logged = false;
                    raw_buf.assign(std::max<uint32_t>(256u, capture_len), 0);
                }

                const int32_t rc = sceAudioInInput(audio_in_handle, raw_buf.data());
                input_rc.store(rc, std::memory_order_relaxed);
                if (rc < 0) {
                    char det[96];
                    std::snprintf(det, sizeof(det), "rc=0x%08X action=reopen", static_cast<unsigned>(rc));
                    opennow::LogAppLifecycleEvent("MIC_INPUT_ERROR", det);
                    close_device();
                    pcm_48k.clear();
                    next_open_retry = std::chrono::steady_clock::now() + std::chrono::seconds(1);
                    continue;
                }

                if (!enabled.load(std::memory_order_acquire)) {
                    pcm_48k.clear();
                    continue;
                }

                frames_captured.fetch_add(capture_len, std::memory_order_relaxed);
                const int32_t silent_rc = sceAudioInGetSilentState(audio_in_handle);
                const int32_t prev_silent = last_silent_state.exchange(silent_rc, std::memory_order_relaxed);
                if (silent_rc != prev_silent) {
                    char sdet[96];
                    std::snprintf(sdet, sizeof(sdet), "handle=%d silent=0x%08X",
                                  audio_in_handle, static_cast<unsigned>(silent_rc));
                    opennow::LogAppLifecycleEvent("MIC_SILENT_STATE", sdet);
                }
                int peak_pcm = 0;
                for (uint32_t i = 0; i < capture_len; ++i) {
                    const int s = static_cast<int>(raw_buf[i]);
                    const int a = s < 0 ? -s : s;
                    if (a > peak_pcm) peak_pcm = a;
                }
                last_peak_pcm.store(peak_pcm, std::memory_order_relaxed);
                if (peak_pcm > window_peak_pcm.load(std::memory_order_relaxed)) {
                    window_peak_pcm.store(peak_pcm, std::memory_order_relaxed);
                }
                // v1.26.6: Curva perceptual sqrt con suelo de ruido (20) para que la barra verde
                // responda con claridad a voz normal a 16 kHz en PS4 (antes peak=118 daba lvl=0).
                int raw_lvl = 0;
                if (peak_pcm > 20) {
                    const float norm = std::clamp(static_cast<float>(peak_pcm - 20) / 8000.0f, 0.0f, 1.0f);
                    raw_lvl = std::clamp(static_cast<int>(std::sqrt(norm) * 100.0f + 0.5f), 1, 100);
                }
                const int prev_lvl = input_level_pct.load(std::memory_order_relaxed);
                const int smooth_lvl = (raw_lvl >= prev_lvl) ? raw_lvl : ((prev_lvl * 7 + raw_lvl * 3) / 10);
                input_level_pct.store(smooth_lvl, std::memory_order_release);
                if (capture_rate == 48000) {
                    pcm_48k.insert(pcm_48k.end(), raw_buf.begin(), raw_buf.begin() + capture_len);
                } else if (capture_rate == 16000) {
                    for (uint32_t i = 0; i < capture_len; ++i) {
                        const int32_t s0 = prev_16k_sample;
                        const int32_t s1 = raw_buf[i];
                        pcm_48k.push_back(static_cast<int16_t>((s0 * 2 + s1) / 3));
                        pcm_48k.push_back(static_cast<int16_t>((s0 + s1 * 2) / 3));
                        pcm_48k.push_back(static_cast<int16_t>(s1));
                        prev_16k_sample = static_cast<int16_t>(s1);
                    }
                }

                while (pcm_48k.size() >= static_cast<size_t>(kOpusFrameSamples)) {
                    const opus_int32 enc_bytes = opus_encode(
                        encoder,
                        pcm_48k.data(),
                        kOpusFrameSamples,
                        opus_pkt.data(),
                        static_cast<opus_int32>(opus_pkt.size()));
                    pcm_48k.erase(pcm_48k.begin(), pcm_48k.begin() + kOpusFrameSamples);
                    if (enc_bytes > 0 && callback && enabled.load(std::memory_order_acquire)) {
                        callback(opus_pkt.data(), static_cast<size_t>(enc_bytes));
                        const uint64_t n = packets_sent.fetch_add(1, std::memory_order_relaxed) + 1;
                        if (n == 1 || n == 100 || (n % 1000) == 0) {
                            char det[160];
                            const int wpeak = window_peak_pcm.exchange(0, std::memory_order_relaxed);
                            std::snprintf(det, sizeof(det), "packets=%llu bytes=%d rate=%u peak=%d win_peak=%d lvl=%d silent=0x%X",
                                          static_cast<unsigned long long>(n),
                                          static_cast<int>(enc_bytes),
                                          capture_rate,
                                          last_peak_pcm.load(std::memory_order_relaxed),
                                          wpeak,
                                          input_level_pct.load(std::memory_order_relaxed),
                                          static_cast<unsigned>(last_silent_state.load(std::memory_order_relaxed)));
                            opennow::LogAppLifecycleEvent("MIC_OPUS_TX", det);
                        }
                    }
                }
            }
            close_device();
        } catch (const std::exception& e) {
            worker_failed.store(true, std::memory_order_release);
            close_device();
            try { opennow::LogAppLifecycleEvent("MIC_WORKER_EXCEPTION", e.what()); } catch (...) {}
        } catch (...) {
            worker_failed.store(true, std::memory_order_release);
            close_device();
            try { opennow::LogAppLifecycleEvent("MIC_WORKER_EXCEPTION", "unknown"); } catch (...) {}
        }
    }

    static void* worker_entry(void* arg) {
        if (auto* self = static_cast<Impl*>(arg)) self->run();
        return nullptr;
    }

    void stop() {
        running.store(false, std::memory_order_release);
        enabled.store(false, std::memory_order_release);
        if (worker_started) {
            pthread_join(worker_tid, nullptr);
            worker_started = false;
        }
        close_device();
        if (encoder) {
            opus_encoder_destroy(encoder);
            encoder = nullptr;
        }
    }
};

AudioInputPipeline::AudioInputPipeline() : impl_(new Impl()) {}
AudioInputPipeline::~AudioInputPipeline() { stop(); }

bool AudioInputPipeline::start(PacketCallback on_packet, bool initially_enabled) {
    if (!impl_ || impl_->running.load(std::memory_order_acquire)) return true;
    impl_->callback = std::move(on_packet);
    impl_->enabled.store(initially_enabled, std::memory_order_release);
    impl_->running.store(true, std::memory_order_release);

    constexpr size_t kMicStackBytes = 1024u * 1024u;
    pthread_attr_t attr;
    int rc = -1;
    if (pthread_attr_init(&attr) == 0) {
        (void)pthread_attr_setstacksize(&attr, kMicStackBytes);
        rc = pthread_create(&impl_->worker_tid, &attr, &Impl::worker_entry, impl_.get());
        pthread_attr_destroy(&attr);
    }
    if (rc != 0) {
        rc = pthread_create(&impl_->worker_tid, nullptr, &Impl::worker_entry, impl_.get());
    }
    if (rc != 0) {
        impl_->running.store(false, std::memory_order_release);
        impl_->worker_failed.store(true, std::memory_order_release);
        opennow::LogAppLifecycleEvent("MIC_WORKER_START_FAIL", "rc=pthread_create_failed");
        return false;
    }
    impl_->worker_started = true;
    opennow::LogAppLifecycleEvent("MIC_WORKER_STARTED",
                                  initially_enabled ? "stack=1MiB initial=on" : "stack=1MiB initial=muted");
    return true;
}

void AudioInputPipeline::stop() {
    if (impl_) impl_->stop();
}

void AudioInputPipeline::set_enabled(bool enabled) {
    if (!impl_) return;
    impl_->enabled.store(enabled, std::memory_order_release);
}

bool AudioInputPipeline::is_enabled() const {
    return impl_ && impl_->enabled.load(std::memory_order_acquire);
}

bool AudioInputPipeline::is_device_open() const {
    if (!impl_ || !impl_->device_open.load(std::memory_order_acquire)) return false;
    const int32_t s = impl_->last_silent_state.load(std::memory_order_acquire);
    return s <= 0; // s > 0 en PS4 indica microfono desconectado o silenciado a nivel de sistema
}

int AudioInputPipeline::get_input_level() const {
    return impl_ ? impl_->input_level_pct.load(std::memory_order_acquire) : 0;
}

uint32_t AudioInputPipeline::get_capture_rate() const {
    return impl_ ? impl_->active_rate_hz.load(std::memory_order_acquire) : 0;
}

std::string AudioInputPipeline::debug_info() const {
    if (!impl_) return "PS4 mic unavailable";
    return "PS4 SceAudioIn/Opus enabled=" + std::to_string(impl_->enabled.load() ? 1 : 0) +
           " open=" + std::to_string(impl_->device_open.load() ? 1 : 0) +
           " tx=" + std::to_string(impl_->packets_sent.load()) +
           " init_rc=" + std::to_string(impl_->init_rc.load()) +
           " open_rc=" + std::to_string(impl_->open_rc.load()) +
           " input_rc=" + std::to_string(impl_->input_rc.load());
}
