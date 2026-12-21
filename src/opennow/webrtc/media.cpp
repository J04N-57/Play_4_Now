#include "webrtc_session.hpp"
#include "stream/audio/AudioRtpUtils.hpp"
#include "stream/DecodeQueuePolicy.hpp"
#include "stream/ffmpeg/AVFrameHolder.hpp"
#include "internal.hpp"
#include "../stream_startup_diagnostics.hpp"

#include <jansson.h>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <exception>
#include <thread>

using namespace opennow::webrtc::internal;


#ifdef __ORBIS__
void* WebRtcSession::decoder_thread_entry(void* arg) {
    auto* self = static_cast<WebRtcSession*>(arg);
    if (self) self->decoder_loop();
    return nullptr;
}
#endif

void WebRtcSession::start_decoder_worker() {
    if (decoder_running_.exchange(true))
        return;

#ifdef __ORBIS__
    constexpr size_t kDecoderStackBytes = 2u * 1024u * 1024u; // 2 MiB para Videodec2/FFmpeg en PS4
    pthread_attr_t attr;
    int rc = -1;
    if (pthread_attr_init(&attr) == 0) {
        (void)pthread_attr_setstacksize(&attr, kDecoderStackBytes);
        rc = pthread_create(&decoder_pthread_, &attr, &WebRtcSession::decoder_thread_entry, this);
        pthread_attr_destroy(&attr);
    }
    if (rc != 0) {
        rc = pthread_create(&decoder_pthread_, nullptr, &WebRtcSession::decoder_thread_entry, this);
    }
    if (rc == 0) {
        decoder_pthread_active_ = true;
        AppendStreamLog("DECODE worker_started stack=2MiB");
    } else {
        decoder_running_.store(false, std::memory_order_release);
        AppendStreamLog("DECODE worker_start_failed rc=" + std::to_string(rc));
    }
#else
    decoder_thread_ = std::thread(&WebRtcSession::decoder_loop, this);
    AppendStreamLog("DECODE worker_started");
#endif
}

void WebRtcSession::decoder_loop() {
    try {
    for (;;) {
        DecodeUnit unit;
        bool reset_decoder = false;
        {
            std::unique_lock<std::mutex> lock(decoder_queue_mutex_);
            decoder_queue_cv_.wait(lock, [this] {
                return !decoder_running_.load(std::memory_order_acquire) || !decoder_queue_.empty();
            });
            if (!decoder_running_.load(std::memory_order_acquire))
                break;

            unit = std::move(decoder_queue_.front());
            decoder_queue_.pop_front();
            if (!decoder_recovery_.is_current(unit.generation)) {
                decoder_queue_drops_++;
                recycle_decode_buffer_locked(std::move(unit.data));
                continue;
            }
            reset_decoder = decoder_recovery_.take_decoder_reset();
        }

        const auto decode_started_at = std::chrono::steady_clock::now();
        const uint64_t queue_wait_us = unit.enqueued_at.time_since_epoch().count() == 0 ? 0 :
            static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
                decode_started_at - unit.enqueued_at).count());
        RecordLatency(queue_wait_buckets_, queue_wait_us);
        AtomicMax(queue_wait_us_max_, queue_wait_us);

#ifdef __ORBIS__
        if (reset_decoder && decoder_)
            decoder_->reset_stream();
#else
        if (reset_decoder && decoder_ && !decoder_->uses_hardware_frames())
            decoder_->reset_stream();
#endif

        const int decoded = decoder_
            ? decoder_->submit_decode_unit(unit.data.data(), static_cast<int>(unit.data.size()), unit.rtp_timestamp)
            : -1;
        const uint64_t decode_us = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - decode_started_at).count());
        {
            std::lock_guard<std::mutex> lock(decoder_queue_mutex_);
            if (decoder_recovery_.complete(unit.generation, decoded >= 0) ==
                opennow::webrtc::DecodeRecoveryState::Completion::Failed) {
                decoder_queue_drops_ += static_cast<int>(decoder_queue_.size());
                clear_decoder_queue_locked();
            }
        }
        decode_us_total_.fetch_add(decode_us, std::memory_order_relaxed);
        RecordLatency(decode_latency_buckets_, decode_us);
        AtomicMax(decode_us_max_, decode_us);

        const int access_unit_count = packets_received_.load();

        if (decoded > 0) {
            last_decoded_frame_at_us_.store(NowUs(), std::memory_order_release);
            const int frame_count = frames_decoded_.fetch_add(decoded) + decoded;
            if (!first_decoded_frame_logged_) {
                first_decoded_frame_logged_ = true;
                opennow::WriteStreamStartupStage("video_first_frame_decoded");
                opennow::LogAppLifecycleEvent("STREAM_VIDEO_FIRST_FRAME_DECODED",
                    ("count=" + std::to_string(decoded)).c_str());
                AppendStreamLog("DECODE first_frame frames=" + std::to_string(frame_count) +
                                " accessUnits=" + std::to_string(access_unit_count));
            } else if (frame_count - last_logged_frame_count_.load(std::memory_order_relaxed) >= 120) {
                AppendStreamLog("DECODE frame_progress frames=" + std::to_string(frame_count) +
                                " accessUnits=" + std::to_string(access_unit_count));
                last_logged_frame_count_.store(frame_count, std::memory_order_relaxed);
            }




        } else if (decoded < 0) {
            const int error_count = decode_errors_.fetch_add(1) + 1;
            if (error_count <= 5 ||
                error_count - last_logged_decode_error_count_.load(std::memory_order_relaxed) >= 20) {
                AppendStreamLog("DECODE error count=" + std::to_string(error_count) +
                                " accessUnit=" + std::to_string(access_unit_count) +
                                " size=" + std::to_string(unit.data.size()) +
                                " idr=" + std::to_string(unit.idr ? 1 : 0) +
                                " preview=" + HexPreview(unit.data.data(), unit.data.size()));
                last_logged_decode_error_count_.store(error_count, std::memory_order_relaxed);
            }
        }

        {
            std::lock_guard<std::mutex> queue_lock(decoder_queue_mutex_);
            recycle_decode_buffer_locked(std::move(unit.data));
        }
    }

    AppendStreamLog("DECODE worker_stopped");
    } catch (const std::exception& error) {
        decoder_running_.store(false, std::memory_order_release);
        network_running_.store(false, std::memory_order_release);
        stop_requested_.store(true, std::memory_order_release);
        peer_terminal_kind_.store(
            static_cast<int>(opennow::PeerTerminalKind::Failed),
            std::memory_order_release);
        peer_terminal_.store(true, std::memory_order_release);
        try {
            std::lock_guard<std::recursive_mutex> lock(peer_mutex_);
            current_state_ = "Video decoder worker failed";
        } catch (...) {}
        try { AppendStreamLog(std::string("DECODE worker_exception what=") + error.what()); }
        catch (...) {}
    } catch (...) {
        decoder_running_.store(false, std::memory_order_release);
        network_running_.store(false, std::memory_order_release);
        stop_requested_.store(true, std::memory_order_release);
        peer_terminal_kind_.store(
            static_cast<int>(opennow::PeerTerminalKind::Failed),
            std::memory_order_release);
        peer_terminal_.store(true, std::memory_order_release);
        try {
            std::lock_guard<std::recursive_mutex> lock(peer_mutex_);
            current_state_ = "Video decoder worker failed";
        } catch (...) {}
        try { AppendStreamLog("DECODE worker_exception unknown"); }
        catch (...) {}
    }
}

void WebRtcSession::recycle_decode_buffer_locked(std::vector<uint8_t>&& buffer) {
    constexpr size_t kPoolLimit = 8;
    constexpr size_t kMaximumReusableCapacity = 2 * 1024 * 1024;
    if (decoder_buffer_pool_.size() >= kPoolLimit ||
        buffer.capacity() > kMaximumReusableCapacity) {
        return;
    }
    buffer.clear();
    decoder_buffer_pool_.push_back(std::move(buffer));
}

void WebRtcSession::clear_decoder_queue_locked() {
    while (!decoder_queue_.empty()) {
        recycle_decode_buffer_locked(std::move(decoder_queue_.front().data));
        decoder_queue_.pop_front();
    }
}

void WebRtcSession::enqueue_decode_unit(const uint8_t* data, size_t size, uint32_t rtp_timestamp) {
    if (!data || size == 0 || !decoder_running_.load(std::memory_order_acquire))
        return;

    const bool idr = ContainsH264Idr(data, size);
    std::lock_guard<std::mutex> lock(decoder_queue_mutex_);

    // v1.16 (estilo XCloud4 stream_au_queue): absorber rafagas 1080p60 sin vaciar la cola
    // prematuramente (24 cuadros a 60 FPS, 12 a 30 FPS y 180 ms de margen).
    const int safe_fps = std::max(1, settings_.fps);
    const size_t kMaxQueuedAccessUnits = std::max<size_t>(
        opennow::video::MaximumQueuedAccessUnits(safe_fps),
        static_cast<size_t>(std::clamp((safe_fps * 2) / 5, 6, 24)));
    const int kMaxDecodeDelayMs = std::max(opennow::video::MaximumDecodeQueueDelayMs(), 180);
    const auto now = std::chrono::steady_clock::now();
    const bool stale_backlog = !decoder_queue_.empty() &&
        now - decoder_queue_.front().enqueued_at >=
            std::chrono::milliseconds(kMaxDecodeDelayMs);
    if (stale_backlog || decoder_queue_.size() >= kMaxQueuedAccessUnits) {
        decoder_queue_drops_ += static_cast<int>(decoder_queue_.size());
        clear_decoder_queue_locked();
        decoder_recovery_.require_resync();
    }

    const auto generation = decoder_recovery_.admit(idr);
    if (!generation) {
        decoder_queue_drops_++;
        return;
    }

    std::vector<uint8_t> buffer;
    if (!decoder_buffer_pool_.empty()) {
        buffer = std::move(decoder_buffer_pool_.front());
        decoder_buffer_pool_.pop_front();
        decoder_buffer_reuses_.fetch_add(1, std::memory_order_relaxed);
    } else {
        decoder_buffer_allocations_.fetch_add(1, std::memory_order_relaxed);
    }
    buffer.resize(size);
    std::memcpy(buffer.data(), data, size);
    decoder_queue_.push_back({
        std::move(buffer), idr, rtp_timestamp,
        now, *generation
    });
    AtomicMax(decoder_queue_high_water_, decoder_queue_.size());
    decoder_queue_cv_.notify_one();
}


void WebRtcSession::draw(NVGcontext* vg, int width, int height, AVFrame* frame, uint64_t generation) {
    if (renderer_ && frame) {
        rendered_video_width_.store(frame->width, std::memory_order_relaxed);
        rendered_video_height_.store(frame->height, std::memory_order_relaxed);
        const auto render_started_at = std::chrono::steady_clock::now();
        last_rendered_video_pts_.store(frame->pts);
        const bool frame_accepted = renderer_->drawLatest(
            vg, width, height, frame, VIDEO_FORMAT_H264, generation);
        const uint64_t render_us = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - render_started_at).count());
        render_us_total_.fetch_add(render_us, std::memory_order_relaxed);
        RecordLatency(render_latency_buckets_, render_us);
        AtomicMax(render_us_max_, render_us);
        if (frame_accepted && generation != 0) {
            const uint64_t previous_generation = last_presented_generation_.load(std::memory_order_relaxed);
            if (generation != previous_generation) {
                last_presented_generation_.store(generation, std::memory_order_relaxed);
                presented_frames_.fetch_add(1, std::memory_order_relaxed);
            }
        }
    }
}

#ifdef __ORBIS__
void WebRtcSession::switch_to_sdl_video_renderer() {
    // Called on the UI thread after the Piglet presentation path has failed.
    // The decoder remains alive; only the frame presenter is replaced.
    renderer_ = std::make_unique<SDLVideoRenderer>();
}
#endif


void WebRtcSession::maybe_request_startup_keyframe_retry() {
    if (!pc_ || !peer_completed_seen_ || frames_decoded_.load() > 0)
        return;

    const PeerConnectionState state = peer_connection_get_state(pc_);
    if (state != PEER_CONNECTION_COMPLETED)
        return;

    const auto now = std::chrono::steady_clock::now();
    if (last_startup_keyframe_request_.time_since_epoch().count() != 0 &&
        now - last_startup_keyframe_request_ < std::chrono::seconds(3)) {
        return;
    }

    if (keyframe_request_attempts_ >= 5)
        return;

    last_startup_keyframe_request_ = now;
    request_keyframe("startup_no_video");
}

void WebRtcSession::maybe_recover_decode_stall() {
    const uint64_t last_decoded_us = last_decoded_frame_at_us_.load(std::memory_order_acquire);
    if (!pc_ || frames_decoded_.load() == 0 || last_decoded_us == 0) {
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    const uint64_t now_us = NowUs();
    const uint64_t stalled_ms = now_us >= last_decoded_us ? (now_us - last_decoded_us) / 1000 : 0;
    if (stalled_ms < 2000)
        return;

    if (last_decode_stall_request_at_.time_since_epoch().count() != 0 &&
        now - last_decode_stall_request_at_ < std::chrono::milliseconds(2500)) {
        return;
    }

    // A completed connection can still stop producing complete H.264 pictures.
    // Ask for a fresh IDR promptly, but never flood the signaling channel.
    last_decode_stall_request_at_ = now;
    AppendStreamLog("DECODE timeoutMs=" + std::to_string(stalled_ms) +
                    " packets=" + std::to_string(packets_received_.load()) +
                    " frames=" + std::to_string(frames_decoded_.load()));
    {
        std::lock_guard<std::mutex> queue_lock(decoder_queue_mutex_);
        decoder_queue_drops_ += static_cast<int>(decoder_queue_.size());
        clear_decoder_queue_locked();
        decoder_recovery_.require_resync();
    }
    request_keyframe("decode_timeout");
}

void WebRtcSession::maybe_recover_rtp_damage() {
    if (!pc_)
        return;
    PeerVideoRtpStats stats {};
    if (peer_connection_get_video_rtp_stats(pc_, &stats) != 0 ||
        stats.access_units_dropped <= last_rtp_access_units_dropped_) {
        return;
    }

    const uint32_t newly_dropped = stats.access_units_dropped - last_rtp_access_units_dropped_;
    last_rtp_access_units_dropped_ = stats.access_units_dropped;
    const auto now = std::chrono::steady_clock::now();
    if (last_rtp_damage_request_at_.time_since_epoch().count() == 0 ||
        now - last_rtp_damage_request_at_ >= std::chrono::seconds(1)) {
        last_rtp_damage_request_at_ = now;
        AppendStreamLog("RTP damage auDroppedNew/total=" + std::to_string(newly_dropped) +
                        "/" + std::to_string(stats.access_units_dropped) +
                        " gaps=" + std::to_string(stats.sequence_gaps) +
                        " reordered=" + std::to_string(stats.reordered_packets) +
                        " late=" + std::to_string(stats.late_packets_dropped) +
                        " forced=" + std::to_string(stats.forced_sequence_skips));
    }
    // v1.15: NO vaciar la cola ni bloquear al decodificador ante 1-2 paquetes sueltos.
    // En v1.14 eso descartaba 2.015 cuadros sanos esperando un IDR 1080p gigante.
    // Solo exigir resync IDR tras una rafaga sostenida de perdida (>=4 de golpe o >=6 en 2 s);
    // si Videodec2 detecta un error real de decodificacion, decoder_loop ya resincroniza.
    if (rtp_damage_burst_started_at_.time_since_epoch().count() == 0 ||
        now - rtp_damage_burst_started_at_ >= std::chrono::seconds(2)) {
        rtp_damage_burst_started_at_ = now;
        rtp_damage_burst_count_ = 0;
    }
    rtp_damage_burst_count_ += static_cast<int>(newly_dropped);
    const bool severe_burst = (newly_dropped >= 4u) || (rtp_damage_burst_count_ >= 6);
    if (severe_burst) {
        rtp_damage_burst_count_ = 0;
        rtp_damage_burst_started_at_ = now;
        std::lock_guard<std::mutex> queue_lock(decoder_queue_mutex_);
        if (!decoder_recovery_.waiting_for_idr()) {
            decoder_queue_drops_ += static_cast<int>(decoder_queue_.size());
            clear_decoder_queue_locked();
            decoder_recovery_.require_resync();
        }
    }
    // Without requesting an IDR (PLI), Videodec2 keeps decoding on top of missing
    // P-frame references (turning corners pixelated and then green/yellow).
    // request_keyframe() is already coalesced with a 2 s cooldown.
    request_keyframe("rtp_damage");
}


void WebRtcSession::request_keyframe(const char* reason) {
    const auto now = std::chrono::steady_clock::now();
    constexpr auto kMinimumPliInterval = std::chrono::milliseconds(2000);
    if (last_keyframe_request_at_.time_since_epoch().count() != 0 &&
        now - last_keyframe_request_at_ < kMinimumPliInterval) {
        // Keep one coalesced request pending. poll() will retry it after the
        // cooldown instead of flooding the server with expensive IDR frames.
        std::lock_guard<std::mutex> queue_lock(decoder_queue_mutex_);
        decoder_recovery_.defer_keyframe_request();
        return;
    }

    last_keyframe_request_at_ = now;
    keyframe_request_attempts_++;
    const int pli_result = pc_ ? peer_connection_request_video_keyframe(pc_) : -1;
    AppendStreamLog("KEYFRAME request reason=" + std::string(reason ? reason : "switch_stream") +
                    " attempt=" + std::to_string(keyframe_request_attempts_) +
                    " rtcpPli=" + std::to_string(pli_result) +
                    " packets=" + std::to_string(packets_received_.load()) +
                    " frames=" + std::to_string(frames_decoded_.load()) +
                    " backlog=" + std::to_string(std::max(0, packets_received_.load() - frames_decoded_.load())));

    if (pli_result >= 0 || !signaling_client_ || remote_peer_id_ <= 0)
        return;

    // Keep the legacy signaling request as a fallback until the video SSRC is known.
    json_t* req = json_object();
    json_object_set_new(req, "type", json_string("request_keyframe"));
    json_object_set_new(req, "reason", json_string(reason ? reason : "switch_stream"));
    json_object_set_new(req, "backlogFrames", json_integer(std::max(0, packets_received_.load() - frames_decoded_.load())));
    json_object_set_new(req, "attempt", json_integer(keyframe_request_attempts_));
    send_peer_payload(req);
    json_decref(req);
}

void WebRtcSession::on_video_packet(const PeerVideoPacket& packet) {
    const uint8_t* data = packet.data;
    const size_t size = packet.size;
    maybe_recover_rtp_damage();
    last_video_packet_at_us_.store(NowUs(), std::memory_order_release);
    video_access_unit_bytes_.fetch_add(size, std::memory_order_relaxed);
    AtomicMax(video_access_unit_max_bytes_, static_cast<uint64_t>(size));
    if (video_ssrc_ != packet.ssrc) {
        video_ssrc_ = packet.ssrc;
        have_video_sender_report_ = false;
        if (const auto* report = sender_reports_.find(video_ssrc_)) {
            video_sr_ntp_us_ = report->ntp_us;
            video_sr_rtp_timestamp_ = report->rtp_timestamp;
            have_video_sender_report_ = true;
        }
    }
    const int packet_count = packets_received_.fetch_add(1) + 1;
    if (!first_video_packet_logged_) {
        first_video_packet_logged_ = true;
        opennow::WriteStreamStartupStage("video_first_access_unit_received");
        opennow::LogAppLifecycleEvent("STREAM_VIDEO_FIRST_ACCESS_UNIT",
            ("bytes=" + std::to_string(size) + " ssrc=" + std::to_string(packet.ssrc)).c_str());
        AppendStreamLog("VIDEO first_access_unit size=" + std::to_string(size) +
                        " idr=" + std::to_string(ContainsH264Idr(data, size) ? 1 : 0) +
                        " preview=" + HexPreview(data, size));
        log_stream_summary("first_video_packet");
    } else if (packet_count - last_logged_packet_count_ >= 120) {
        AppendStreamLog("VIDEO access_unit_progress units=" + std::to_string(packet_count) +
                        " size=" + std::to_string(size) +
                        " frames=" + std::to_string(frames_decoded_.load()) +
                        " decodeErrors=" + std::to_string(decode_errors_.load()) +
                        " queueDrops=" + std::to_string(decoder_queue_drops_.load()));
        last_logged_packet_count_ = packet_count;
    }

    enqueue_decode_unit(data, size, packet.timestamp);
}

void WebRtcSession::on_audio_packet(const PeerAudioPacket& packet) {
    const bool new_audio_ssrc = audio_ssrc_ != packet.ssrc;
    audio_ssrc_ = packet.ssrc;
    if (audio_) {
        audio_->submit(packet);
        if (new_audio_ssrc) {
            if (const auto* report = sender_reports_.find(audio_ssrc_))
                audio_->set_sender_report(report->ssrc, report->ntp_us, report->rtp_timestamp);
        }
    }
}

std::string WebRtcSession::get_audio_debug_info() const {
    return audio_ ? audio_->debug_info() : "PS4 audio unavailable";
}

void WebRtcSession::on_rtp_sender_report(uint32_t ssrc, uint64_t ntp_us, uint32_t rtp_timestamp) {
    std::lock_guard<std::recursive_mutex> lock(peer_mutex_);
    sender_reports_.remember({ssrc, ntp_us, rtp_timestamp}, audio_ssrc_, video_ssrc_);

    if (ssrc == audio_ssrc_ && audio_)
        audio_->set_sender_report(ssrc, ntp_us, rtp_timestamp);
    if (ssrc == video_ssrc_) {
        video_sr_ntp_us_ = ntp_us;
        video_sr_rtp_timestamp_ = rtp_timestamp;
        have_video_sender_report_ = true;
    }
}

int64_t WebRtcSession::video_target_rtp_timestamp() const {
    std::lock_guard<std::recursive_mutex> lock(peer_mutex_);
    if (!audio_ || !have_video_sender_report_)
        return AV_NOPTS_VALUE;
    const int64_t audio_ntp = audio_->playback_ntp_us();
    if (audio_ntp < 0)
        return AV_NOPTS_VALUE;
    return opennow::audio::RtpTimestampAtNtp(
        video_sr_rtp_timestamp_, static_cast<int64_t>(video_sr_ntp_us_), audio_ntp, 90000);
}
