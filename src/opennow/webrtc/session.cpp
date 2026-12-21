#include "webrtc_session.hpp"
#include "stream_diagnostics.hpp"
#include "../stream_startup_diagnostics.hpp"
#include "network_loop_policy.hpp"
#include "startup_timeout_policy.hpp"
#include "signaling_diagnostics.hpp"
#include "stream/ffmpeg/AVFrameHolder.hpp"
#ifdef __ORBIS__
#include "../stream/PS4PigletVideoRenderer.hpp"
#include "../ps4_logger.hpp"
extern "C" int scePthreadSetprio(pthread_t thread, int prio);
extern "C" pthread_t scePthreadSelf(void);
#else
#include "borealis/core/logger.hpp"
#endif
#include "internal.hpp"
#include "../ps4_secure_random.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <thread>

#ifdef __SWITCH__
#include <sys/stat.h>
#endif

using namespace opennow::webrtc::internal;


namespace
{

constexpr const char* kNvdecActiveMarker =
    "sdmc:/switch/SwitchNOW/nvdec_active.marker";

bool ConsumeNvdecCrashMarker()
{
#ifdef __ORBIS__
    return false;
#else
    std::ifstream marker(kNvdecActiveMarker, std::ios::binary);
    const bool exists = marker.good();
    marker.close();
    if (exists)
        std::remove(kNvdecActiveMarker);
    return exists;
#endif
}

bool CreateNvdecCrashMarker()
{
#ifdef __ORBIS__
    return false;
#else
#ifdef __SWITCH__
    mkdir("sdmc:/switch", 0777);
    mkdir("sdmc:/switch/SwitchNOW", 0777);
#endif
    std::ofstream marker(kNvdecActiveMarker, std::ios::binary | std::ios::trunc);
    if (!marker.is_open())
        return false;
    marker << "NVDEC stream active; remove after clean shutdown\n";
    marker.flush();
    return marker.good();
#endif
}

opennow::StreamSettings LoadSessionSettings()
{
    opennow::WriteStreamStartupStage("loading_stream_settings");
    auto settings = opennow::LoadStreamSettings();
    opennow::LogAppLifecycleEvent("STREAM_SETTINGS_APPLIED",
        ("resolution=" + std::to_string(settings.width) + "x" +
         std::to_string(settings.height) + " fps=" + std::to_string(settings.fps) +
         " bitrate_kbps=" + std::to_string(settings.bitrate_kbps) +
         " audio=" + (settings.audio_enabled ? "on" : "off") +
         " backend=" + settings.video_backend).c_str());
    opennow::WriteStreamStartupStage("stream_settings_loaded");
    return settings;
}

std::string BuildSignInUrl(std::string base_url, const std::string& peer_name, const std::string& session_id)
{
    const size_t query_pos = base_url.find('?');
    if (query_pos != std::string::npos)
        base_url.erase(query_pos);

    if (StartsWith(base_url, "http://"))
        base_url.replace(0, 4, "ws");
    else if (StartsWith(base_url, "https://"))
        base_url.replace(0, 5, "wss");

    while (!base_url.empty() && base_url.back() == '/')
        base_url.pop_back();

    if (base_url.size() < 8 || base_url.substr(base_url.size() - 8) != "sign_in")
        base_url += "/sign_in";

    return base_url + "?peer_id=" + peer_name + "&version=2&peer_role=1&pairing_id=" + session_id;
}

std::string MakePeerName()
{
    opennow::WriteStreamStartupStage("peer_id_random_begin");
    std::uint64_t random_value = 0;
    const int random_rc = ps4_secure_random(&random_value, sizeof(random_value));
    if (random_rc != 0)
        throw std::runtime_error("PS4 could not generate a secure WebRTC peer identifier (Orbis code " +
                                 std::to_string(random_rc) + ")");
    opennow::WriteStreamStartupStage("peer_id_random_ready");
    return "peer-" + std::to_string(random_value % 10000000000ULL);
}

} // namespace

WebRtcSession::WebRtcSession(
    const std::string& signaling_url,
    const std::string& jwt_token,
    const std::string& session_id,
    const std::string& media_ip,
    int media_port,
    const std::vector<opennow::IceServerInfo>& ice_servers)
    : signaling_url_(signaling_url),
      jwt_token_(jwt_token),
      session_id_(session_id),
      media_ip_(media_ip),
      media_port_(media_port),
      ice_servers_(ice_servers),
      settings_(LoadSessionSettings()),
      peer_name_(MakePeerName()) {
    opennow::WriteStreamStartupStage("stream_constructor_body");
    // The PS4 app enables diagnostics in main() for crash triage. Do not let
    // the persisted UI preference silently disable the stream flight recorder.
    peer_connection_set_diagnostics_enabled(opennow::StreamDiagnosticsEnabled() ? 1 : 0);
    opennow::WriteStreamStartupStage("renderer_initializing");
#ifdef __ORBIS__
    if (PS4PigletVideoRenderer::IsReady())
        renderer_ = std::make_unique<PS4PigletVideoRenderer>();
    else
        renderer_ = std::make_unique<SDLVideoRenderer>();
#else
    renderer_ = std::make_unique<SDLVideoRenderer>();
#endif
    opennow::WriteStreamStartupStage("renderer_ready");
    opennow::WriteStreamStartupStage("audio_pipeline_initializing");
    audio_ = std::make_unique<AudioPipeline>();
    audio_->configure(settings_.audio_volume, settings_.audio_buffer_ms);
    mic_ = std::make_unique<AudioInputPipeline>();
    opennow::WriteStreamStartupStage("audio_pipeline_ready");

    const bool previous_nvdec_crash = settings_.video_backend == "Auto" &&
                                      ConsumeNvdecCrashMarker();
    auto_safe_mode_used_ = previous_nvdec_crash;
    const bool force_software = settings_.video_backend == "Software" ||
                                previous_nvdec_crash;
    opennow::WriteStreamStartupStage("video_decoder_setup_begin");
    decoder_ = std::make_unique<FFmpegVideoDecoder>();
    decoder_setup_result_ = decoder_->setup(
        VIDEO_FORMAT_H264, settings_.width, settings_.height, settings_.fps, nullptr,
        force_software ? VIDEO_DECODER_FORCE_SOFTWARE : VIDEO_DECODER_PREFER_HARDWARE);
    opennow::WriteStreamStartupStage("video_decoder_first_setup_returned");

    if (decoder_setup_result_ != 0 && !force_software) {
        decoder_->cleanup();
        decoder_ = std::make_unique<FFmpegVideoDecoder>();
        decoder_setup_result_ = decoder_->setup(
            VIDEO_FORMAT_H264, settings_.width, settings_.height, settings_.fps, nullptr,
            VIDEO_DECODER_FORCE_SOFTWARE);
        opennow::WriteStreamStartupStage("video_decoder_fallback_setup_returned");
        decoder_fallback_used_ = decoder_setup_result_ == 0;
    }

    if (decoder_setup_result_ == 0 && decoder_->uses_hardware_frames())
#ifdef __ORBIS__
        video_backend_name_ = "PS4-Videodec2-HW/NV12";
#else
        video_backend_name_ = "NVDEC-NVTEGRA/Deko3D-zero-copy";
#endif
    else if (decoder_setup_result_ == 0)
#ifdef __ORBIS__
        video_backend_name_ = "FFmpeg-SW/SDL-PS4";
#else
        video_backend_name_ = auto_safe_mode_used_
            ? "FFmpeg-SW-3T/Deko3D-upload(crash-safe-mode)"
            : decoder_fallback_used_
            ? "FFmpeg-SW-3T/Deko3D-upload(auto-fallback)"
            : "FFmpeg-SW-3T/Deko3D-upload";
#endif
    else
        video_backend_name_ = "decoder-setup-failed";

#ifdef __ORBIS__
    opennow::LogAppLifecycleEvent("VIDEO_PIPELINE_READY",
        ("decoder=" + video_backend_name_ +
         " hardware_decode=" + (decoder_ && decoder_->uses_hardware_frames() ? "yes" : "no") +
         " presenter=SDL-PS4").c_str());
#endif

    if (decoder_setup_result_ == 0 && decoder_->uses_hardware_frames())
        nvdec_marker_owned_ = CreateNvdecCrashMarker();
    opennow::WriteStreamStartupStage("stream_constructor_complete");
}

WebRtcSession::~WebRtcSession() {
    stop();
}

void WebRtcSession::setup_peer_connection() {
    PeerConfiguration config = {};
    config.video_codec = CODEC_H264;
    config.audio_codec = CODEC_OPUS;
    config.datachannel = DATA_CHANNEL_STRING;
    config.onvideopacket = on_video_packet_cb;
    config.onaudiopacket = on_audio_packet_cb;
    config.onrtpsenderreport = on_rtp_sender_report_cb;
    config.user_data = this;

    if (ice_servers_.empty()) {
        ice_servers_.push_back({"stun:s1.stun.gamestream.nvidia.com:19308", "", ""});
        ice_servers_.push_back({"stun:stun.l.google.com:19302", "", ""});
        ice_servers_.push_back({"stun:stun1.l.google.com:19302", "", ""});
    }

    const size_t ice_count = std::min<size_t>(ice_servers_.size(), 5);
    for (size_t i = 0; i < ice_count; ++i) {
        config.ice_servers[i].urls = ice_servers_[i].url.c_str();
        config.ice_servers[i].username =
            ice_servers_[i].username.empty() ? nullptr : ice_servers_[i].username.c_str();
        config.ice_servers[i].credential =
            ice_servers_[i].credential.empty() ? nullptr : ice_servers_[i].credential.c_str();
    }

    pc_ = peer_connection_create(&config);
    if (!pc_) {
        brls::Logger::error("Failed to create PeerConnection");
        return;
    }

    peer_connection_onicecandidate(pc_, on_ice_candidate_cb);
    peer_connection_oniceconnectionstatechange(pc_, on_peer_state_change_cb);
    peer_connection_ondatachannel(pc_, on_datachannel_message_cb, on_datachannel_open_cb, on_datachannel_close_cb);
    // Note: libpeer requires patching or explicit callback for track data
    // Assuming on_track or similar is available. For now, we stub it.
    // peer_connection_ontrack(pc_, on_track_cb, this);
}

void WebRtcSession::start() {
    stop_requested_.store(false, std::memory_order_release);
    session_started_at_ = std::chrono::steady_clock::now();
    ResetStreamTraceLog();
    AppendStreamLog("SESSION start media=" + (media_ip_.empty() ? std::string("(auto)") : media_ip_) +
                    ":" + std::to_string(media_port_) +
                    " preset=" + settings_.label +
                    " " + std::to_string(settings_.width) + "x" +
                    std::to_string(settings_.height) + "@" +
                    std::to_string(settings_.fps) +
                    " bitrate=" + std::to_string(settings_.bitrate_kbps) +
                    " iceServers=" + std::to_string(ice_servers_.size()));
    AppendStreamLog("VIDEO backend=" + video_backend_name_ +
                    " requested=" + settings_.video_backend +
                    " fallback=" + std::to_string(decoder_fallback_used_ ? 1 : 0) +
                    " crashSafeMode=" + std::to_string(auto_safe_mode_used_ ? 1 : 0) +
                    " decoderSetup=" + std::to_string(decoder_setup_result_) +
                    " expectedFormat=" +
#ifdef __ORBIS__
                    std::string(decoder_ && decoder_->uses_hardware_frames()
                        ? "NV12(Videodec2-HW)" : "YUV420P/NV12"));
#else
                    std::string(decoder_ && decoder_->uses_hardware_frames()
                        ? "NVTEGRA" : "YUV420P/NV12"));
#endif
    const bool input_codec_ok = InputEncodingSelfTest();
    AppendStreamLog("INPUT codec_selftest ok=" + std::to_string(input_codec_ok ? 1 : 0));
    AppendInputLog("SESSION start codecSelfTest=" + std::to_string(input_codec_ok ? 1 : 0) +
                   " expectedController=xbox fixedReliableSid=0");
    AppendTraceLog("SESSION start");
    AppendTraceLog("peerName=" + peer_name_);
    AppendTraceLog("mediaHint=" + (media_ip_.empty() ? std::string("(auto)") : media_ip_) +
                   ":" + std::to_string(media_port_));
    AppendTraceLog("preset=" + settings_.label + " resolution=" +
                   std::to_string(settings_.width) + "x" + std::to_string(settings_.height) +
                   " fps=" + std::to_string(settings_.fps) +
                   " bitrateKbps=" + std::to_string(settings_.bitrate_kbps));
    for (size_t i = 0; i < ice_servers_.size(); ++i) {
        AppendTraceLog("iceServer[" + std::to_string(i) + "] url=" + ice_servers_[i].url +
                       " user=" + (ice_servers_[i].username.empty() ? std::string("(empty)") : std::string("(set)")) +
                       " credential=" + (ice_servers_[i].credential.empty() ? std::string("(empty)") : std::string("(set)")));
    }
    setup_peer_connection();
    if (!pc_) {
        current_state_ = "PeerConnection setup failed";
        peer_terminal_kind_.store(
            static_cast<int>(opennow::PeerTerminalKind::Failed),
            std::memory_order_release);
        peer_terminal_.store(true, std::memory_order_release);
        AppendStreamLog("SESSION error peer_connection_setup_failed");
        return;
    }

    const std::string sign_in_url = BuildSignInUrl(signaling_url_, peer_name_, session_id_);
    opennow::LogAppLifecycleEvent("SIGNAL_URL", sign_in_url.c_str());
    signaling_client_ = std::make_unique<SignalingClient>(sign_in_url);
    signaling_client_->set_on_message([this](const std::string& msg) {
        const std::string summary = opennow::webrtc::CompactSignalingMessage(msg);
        if (signaling_rx_count_ == 0)
            opennow::WriteStreamStartupStage("signaling_first_message_handler_begin");
        if (summary != "RX hb" && summary.rfind("RX ack=",0) != 0)
            opennow::LogAppLifecycleEvent("SIGNAL_RX",summary.c_str());
        handle_signaling_message(msg);
        if (signaling_rx_count_ == 1)
            opennow::WriteStreamStartupStage("signaling_first_message_handler_complete");
    });

    std::vector<std::string> headers;
    headers.push_back("Origin: https://play.geforcenow.com");
    headers.push_back("User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64) Chrome/131.0.0.0 Safari/537.36");
    if (!session_id_.empty()) {
        headers.push_back("Sec-WebSocket-Protocol: x-nv-sessionid." + session_id_);
    }
    signaling_client_->set_custom_headers(headers);

    if (!signaling_client_->connect()) {
        current_state_ = "WebSocket Connect Failed: " + signaling_client_->get_last_error();
        peer_terminal_kind_.store(
            static_cast<int>(opennow::PeerTerminalKind::Failed),
            std::memory_order_release);
        peer_terminal_.store(true, std::memory_order_release);
        AppendStreamLog("SESSION error websocket_connect_failed " + signaling_client_->get_last_error());
        signaling_ready_ = false;
        return;
    }
    signaling_ready_ = true;
    current_state_ = "Signaling connected, waiting for offer";
    AppendStreamLog("SIGNAL connected");
    send_peer_info();
    send_heartbeat();
    if (settings_.audio_enabled) {
        const bool audio_started = audio_->start();
        AppendStreamLog(std::string("AUDIO pipeline_start=") +
                        (audio_started ? "ok" : "failed") + " " + audio_->debug_info());
    }
    if (mic_) {
        const bool mic_started = mic_->start(
            [this](const uint8_t* data, size_t size) { send_microphone_opus(data, size); },
            mic_enabled_.load(std::memory_order_acquire));
        AppendStreamLog(std::string("MIC pipeline_start=") +
                        (mic_started ? "ok" : "failed") + " " + mic_->debug_info());
    }
    start_decoder_worker();
    start_network_worker();
}


#ifdef __ORBIS__
void* WebRtcSession::network_thread_entry(void* arg) {
    auto* self = static_cast<WebRtcSession*>(arg);
    if (self) self->network_loop();
    return nullptr;
}
#endif

void WebRtcSession::start_network_worker() {
    if (network_running_.exchange(true))
        return;

#ifdef __ORBIS__
    constexpr size_t kNetworkStackBytes = 2u * 1024u * 1024u; // 2 MiB para DTLS/SCTP/SRTP en PS4
    pthread_attr_t attr;
    int rc = -1;
    if (pthread_attr_init(&attr) == 0) {
        (void)pthread_attr_setstacksize(&attr, kNetworkStackBytes);
        rc = pthread_create(&network_pthread_, &attr, &WebRtcSession::network_thread_entry, this);
        pthread_attr_destroy(&attr);
    }
    if (rc != 0) {
        rc = pthread_create(&network_pthread_, nullptr, &WebRtcSession::network_thread_entry, this);
    }
    if (rc == 0) {
        network_pthread_active_ = true;
        AppendStreamLog("TRANSPORT worker_started stack=2MiB");
    } else {
        network_running_.store(false, std::memory_order_release);
        AppendStreamLog("TRANSPORT worker_start_failed rc=" + std::to_string(rc));
    }
#else
    network_thread_ = std::thread(&WebRtcSession::network_loop, this);
    AppendStreamLog("TRANSPORT worker_started");
#endif
}

void WebRtcSession::network_loop() {
    try {
#ifdef __ORBIS__
    // v1.16 (estilo XCloud4 stream_cpu.c): prioridad 500 para el hilo de red/RTP
    // (por encima del bucle UI de 700, sin interferir con Videodec2).
    {
        const int prio_rc = scePthreadSetprio(scePthreadSelf(), 500);
        AppendStreamLog("TRANSPORT worker_prio=500 rc=" + std::to_string(prio_rc));
    }
#endif
    auto next_session_poll = std::chrono::steady_clock::now();
    while (network_running_.load(std::memory_order_acquire)) {
        const auto loop_started_at = std::chrono::steady_clock::now();
        if (loop_started_at >= next_session_poll) {
            // Keep WebRTC signaling, heartbeat and recovery work off the UI
            // thread. poll() uses peer_mutex_, also used by the transport
            // worker; running it here avoids making frame presentation wait
            // for signaling and limits contention to this network worker.
            poll();
            next_session_poll = loop_started_at + std::chrono::milliseconds(16);

            // v1.16: Estimador REMB estilo XCloud4 (remb_estimator.h).
            // Arranca al techo configurado y SOLO reduce (85%) cuando la perdida real en la
            // ventana de 1 s supera el 2% (loss_ppm > 20000) o caen >=4 AUs. Con perdida
            // <=2% mantiene el techo y tras 3 s estables sube +8%/s hasta max_kbps.
            {
                if (next_remb_at_.time_since_epoch().count() == 0 || loop_started_at >= next_remb_at_) {
                    next_remb_at_ = loop_started_at + std::chrono::milliseconds(1000);
                    std::lock_guard<std::recursive_mutex> lock(peer_mutex_);
                    if (pc_ && signaling_ready_ && remote_description_set_) {
                        const uint32_t remote_ssrc = peer_connection_remote_video_ssrc(pc_);
                        if (remote_ssrc != 0) {
                            const uint32_t max_kbps = static_cast<uint32_t>(
                                settings_.bitrate_kbps > 0 ? settings_.bitrate_kbps : 25000);
                            // v1.26.0: permitir que REMB descienda hasta 3000 kbps bajo perdida UDP
                            // severa para que los keyframes entren completos, subiendo +8%/s al limpiar.
                            const uint32_t min_kbps = std::min<uint32_t>(max_kbps, 3000u);
                            if (remb_current_kbps_ == 0 || remb_current_kbps_ > max_kbps) {
                                remb_current_kbps_ = max_kbps;
                            }
                            PeerVideoRtpStats rtp_stats {};
                            bool adjusted = false;
                            uint32_t loss_ppm = 0;
                            if (peer_connection_get_video_rtp_stats(pc_, &rtp_stats) == 0) {
                                const uint32_t d_pkts = rtp_stats.packets_received >= remb_last_rtp_packets_
                                    ? (rtp_stats.packets_received - remb_last_rtp_packets_) : 0u;
                                const uint32_t d_gaps = rtp_stats.sequence_gaps >= remb_last_gaps_
                                    ? (rtp_stats.sequence_gaps - remb_last_gaps_) : 0u;
                                const uint32_t d_drop = rtp_stats.access_units_dropped >= remb_last_au_dropped_
                                    ? (rtp_stats.access_units_dropped - remb_last_au_dropped_) : 0u;
                                remb_last_rtp_packets_ = rtp_stats.packets_received;
                                remb_last_gaps_ = rtp_stats.sequence_gaps;
                                remb_last_au_dropped_ = rtp_stats.access_units_dropped;
                                const uint64_t denom = static_cast<uint64_t>(d_pkts) + static_cast<uint64_t>(d_gaps);
                                if (denom > 0) {
                                    loss_ppm = static_cast<uint32_t>((static_cast<uint64_t>(d_gaps) * 1000000ull) / denom);
                                }
                                if (loss_ppm > 20000u || d_drop >= 4u) {
                                    const uint32_t next_kbps = std::max<uint32_t>(
                                        min_kbps, (remb_current_kbps_ * 85u) / 100u);
                                    if (next_kbps != remb_current_kbps_) {
                                        remb_current_kbps_ = next_kbps;
                                        adjusted = true;
                                    }
                                    remb_clean_ticks_ = 0;
                                } else if (d_pkts == 0u) {
                                    remb_clean_ticks_ = 0;
                                } else {
                                    if (remb_clean_ticks_ < 3)
                                        ++remb_clean_ticks_;
                                    if (remb_clean_ticks_ >= 3 && remb_current_kbps_ < max_kbps) {
                                        const uint32_t raised = std::max<uint32_t>(
                                            remb_current_kbps_ + 1500u,
                                            (remb_current_kbps_ * 108u) / 100u);
                                        remb_current_kbps_ = std::min<uint32_t>(max_kbps, raised);
                                        adjusted = true;
                                    }
                                }
                            }
                            const int rc = peer_connection_send_remb(pc_, remote_ssrc,
                                                                    remb_current_kbps_ * 1000u);
                            if (rc >= 0) {
                                ++remb_ok_count_;
                                if (remb_ok_count_ == 1 || adjusted || (remb_ok_count_ % 60) == 0) {
                                    AppendStreamLog(std::string("REMB sent ok=") +
                                                    std::to_string(remb_ok_count_) +
                                                    " kbps=" + std::to_string(remb_current_kbps_) +
                                                    "/" + std::to_string(max_kbps) +
                                                    " lossPpm=" + std::to_string(loss_ppm) +
                                                    " ssrc=" + std::to_string(remote_ssrc));
                                }
                            } else if ((++remb_fail_count_ % 60) == 1) {
                                AppendStreamLog(std::string("REMB send_failed rc=") +
                                                std::to_string(rc));
                            }
                        }
                    }
                }
            }
        }
        if (!network_running_.load(std::memory_order_acquire))
            break;

        bool can_run = false;
        int batch_size = 0;
        {
            std::lock_guard<std::recursive_mutex> lock(peer_mutex_);
            can_run = !stop_requested_.load(std::memory_order_acquire) &&
                      pc_ && signaling_ready_ && remote_description_set_ &&
                      (remote_ice_count_ > 0 || manual_candidate_added_);
            if (can_run) {
                // Motion-heavy frames arrive as short UDP bursts. Drain a
                // bounded batch while the peer lock is already held instead
                // of paying one mutex hand-off and scheduler yield per packet.
                constexpr int kMaximumDatagramsPerBatch = 128;
                constexpr auto kMaximumBatchTime = std::chrono::microseconds(4000);
                const auto batch_started_at = std::chrono::steady_clock::now();
                for (int packet = 0; packet < kMaximumDatagramsPerBatch; ++packet) {
                    if (peer_connection_loop(pc_) == 0)
                        break;
                    batch_size++;
                    if (batch_size >= 32 &&
                        std::chrono::steady_clock::now() - batch_started_at >=
                            kMaximumBatchTime) {
                        break;
                    }
                }
                if (batch_size > 0) {
                    transport_batches_.fetch_add(1, std::memory_order_relaxed);
                    transport_datagrams_.fetch_add(
                        static_cast<uint64_t>(batch_size), std::memory_order_relaxed);
                    AtomicMax(transport_batch_high_water_, static_cast<size_t>(batch_size));
                }
            }
        }

        const int backoff_ms = opennow::network::LoopBackoffMilliseconds(can_run, batch_size);
        if (backoff_ms > 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(backoff_ms));
        else
            std::this_thread::yield();
    }

    AppendStreamLog("TRANSPORT worker_stopped");
    } catch (const std::exception& error) {
        network_running_.store(false, std::memory_order_release);
        stop_requested_.store(true, std::memory_order_release);
        peer_terminal_kind_.store(
            static_cast<int>(opennow::PeerTerminalKind::Failed),
            std::memory_order_release);
        peer_terminal_.store(true, std::memory_order_release);
        decoder_running_.store(false, std::memory_order_release);
        decoder_queue_cv_.notify_all();
        try {
            std::lock_guard<std::recursive_mutex> lock(peer_mutex_);
            current_state_ = "Transport worker failed";
        } catch (...) {}
        try { AppendStreamLog(std::string("TRANSPORT worker_exception what=") + error.what()); }
        catch (...) {}
    } catch (...) {
        network_running_.store(false, std::memory_order_release);
        stop_requested_.store(true, std::memory_order_release);
        peer_terminal_kind_.store(
            static_cast<int>(opennow::PeerTerminalKind::Failed),
            std::memory_order_release);
        peer_terminal_.store(true, std::memory_order_release);
        decoder_running_.store(false, std::memory_order_release);
        decoder_queue_cv_.notify_all();
        try {
            std::lock_guard<std::recursive_mutex> lock(peer_mutex_);
            current_state_ = "Transport worker failed";
        } catch (...) {}
        try { AppendStreamLog("TRANSPORT worker_exception unknown"); }
        catch (...) {}
    }
}


void WebRtcSession::poll() {
    if (stop_requested_.load(std::memory_order_acquire))
        return;

    bool startup_timed_out = false;
    opennow::webrtc::StartupTimeout startup_timeout = opennow::webrtc::StartupTimeout::None;
    {
        std::lock_guard<std::recursive_mutex> lock(peer_mutex_);
        const auto now = std::chrono::steady_clock::now();
        startup_timeout = opennow::webrtc::DetectStartupTimeout(
            peer_completed_seen_, frames_decoded_.load() > 0,
            std::chrono::duration_cast<std::chrono::milliseconds>(now - session_started_at_),
            peer_completed_seen_
                ? std::chrono::duration_cast<std::chrono::milliseconds>(now - peer_completed_at_)
                : std::chrono::milliseconds(0));
        if (startup_timeout != opennow::webrtc::StartupTimeout::None) {
            current_state_ = startup_timeout == opennow::webrtc::StartupTimeout::Video
                ? "Streaming video startup timed out" : "Streaming transport startup timed out";
            peer_terminal_kind_.store(
                static_cast<int>(opennow::PeerTerminalKind::Failed),
                std::memory_order_release);
            peer_terminal_.store(true, std::memory_order_release);
            stop_requested_.store(true, std::memory_order_release);
            startup_timed_out = true;
        }
    }
    if (startup_timed_out) {
        AppendStreamLog(startup_timeout == opennow::webrtc::StartupTimeout::Video
            ? "SESSION error video_startup_timeout" : "SESSION error transport_startup_timeout");
        request_stop();
        return;
    }

    std::unique_lock<std::recursive_mutex> lock(peer_mutex_);

    if (signaling_client_) {
        signaling_client_->poll();
    }

    maybe_send_keepalive();

    if (pc_ && signaling_ready_) {
        if (!remote_description_set_) {
            const auto wait_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - session_started_at_).count();
            const bool need_reconnect = !offer_received_ && !signaling_reconnect_attempted_ &&
                ((signaling_rx_count_ == 0 && wait_ms >= 7000) || wait_ms >= 13000);
            if (need_reconnect) {
                signaling_reconnect_attempted_ = true;
                const std::string next_peer = MakePeerName();
                const std::string retry_url = BuildSignInUrl(signaling_url_, next_peer, session_id_);
                const std::string sess_id_copy = session_id_;
                AppendStreamLog(signaling_rx_count_ == 0
                    ? "SIGNAL reconnect reason=no_rx_after_7s"
                    : "SIGNAL reconnect reason=no_offer_after_13s");
                lock.unlock();
                try {
                    auto retry_client = std::make_unique<SignalingClient>(retry_url);
                    retry_client->set_on_message([this](const std::string& msg) {
                        const std::string summary = opennow::webrtc::CompactSignalingMessage(msg);
                        if (summary != "RX hb" && summary.rfind("RX ack=", 0) != 0)
                            opennow::LogAppLifecycleEvent("SIGNAL_RX", summary.c_str());
                        handle_signaling_message(msg);
                    });
                    std::vector<std::string> headers;
                    headers.push_back("Origin: https://play.geforcenow.com");
                    headers.push_back("User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64) Chrome/131.0.0.0 Safari/537.36");
                    if (!sess_id_copy.empty())
                        headers.push_back("Sec-WebSocket-Protocol: x-nv-sessionid." + sess_id_copy);
                    retry_client->set_custom_headers(headers);
                    const bool ok = retry_client->connect();
                    lock.lock();
                    if (ok && !stop_requested_.load(std::memory_order_acquire) && !remote_description_set_) {
                        peer_name_ = next_peer;
                        signaling_client_ = std::move(retry_client);
                        AppendStreamLog("SIGNAL reconnected peerName=" + peer_name_);
                        send_peer_info();
                        send_heartbeat();
                    } else if (!ok) {
                        AppendStreamLog("SIGNAL reconnect_failed " + retry_client->get_last_error());
                    }
                } catch (...) {
                    if (!lock.owns_lock()) lock.lock();
                }
            }
            current_state_ = "Signaling connected, waiting for offer";
            return;
        }

        maybe_add_manual_media_candidate();

        if (remote_ice_count_ == 0 && !manual_candidate_added_) {
            current_state_ = "Waiting for remote ICE";
            return;
        }

        const PeerConnectionState state = peer_connection_get_state(pc_);
        if (state == PEER_CONNECTION_CHECKING && answer_sent_ && !remote_trickle_received_ &&
            heartbeat_rx_count_ == 0 && manual_candidate_due_.time_since_epoch().count() != 0 &&
            std::chrono::steady_clock::now() >= manual_candidate_due_ + std::chrono::milliseconds(1500)) {
            AppendStreamLog("SIGNAL silent_after_answer reason=no_trickle_no_hb_4500ms action=fail_fast_retry");
            current_state_ = "Signaling stalled after answer";
            peer_terminal_kind_.store(
                static_cast<int>(opennow::PeerTerminalKind::Failed),
                std::memory_order_release);
            peer_terminal_.store(true, std::memory_order_release);
            stop_requested_.store(true, std::memory_order_release);
            request_stop();
            return;
        }
        current_state_ = std::string("Peer ") + peer_connection_state_to_string(state);
        if (state == PEER_CONNECTION_COMPLETED) {
            bool keyframe_needed = false;
            {
                std::lock_guard<std::mutex> queue_lock(decoder_queue_mutex_);
                keyframe_needed = decoder_recovery_.take_keyframe_request();
            }
            if (keyframe_needed)
                request_keyframe("decoder_resync");
            maybe_open_datachannel();
            maybe_send_input_handshake_ack();
            maybe_activate_input();
            maybe_send_startup_control_messages();
            maybe_send_input_heartbeat();
            maybe_recover_rtp_damage();
            maybe_recover_decode_stall();
        }
        if (state == PEER_CONNECTION_COMPLETED && !initial_keyframe_requested_) {
            last_startup_keyframe_request_ = std::chrono::steady_clock::now();
            request_keyframe("stream_start");
            initial_keyframe_requested_ = true;
        }
        maybe_request_startup_keyframe_retry();
        maybe_log_stream_diagnostics();
    }
}


void WebRtcSession::request_stop() {
    const bool already_requested =
        stop_requested_.exchange(true, std::memory_order_acq_rel);

    network_running_.store(false, std::memory_order_release);
    decoder_running_.store(false, std::memory_order_release);
    decoder_queue_cv_.notify_all();
    if (!already_requested)
        AppendInputLog("SESSION asynchronous_stop_requested");
}

void WebRtcSession::stop() {
    request_stop();
#ifdef __ORBIS__
    if (network_pthread_active_) {
        pthread_join(network_pthread_, nullptr);
        network_pthread_active_ = false;
    }
#else
    if (network_thread_.joinable())
        network_thread_.join();
#endif

    if (mic_)
        mic_->stop();

    if (audio_)
        audio_->stop();

#ifdef __ORBIS__
    if (decoder_pthread_active_) {
        pthread_join(decoder_pthread_, nullptr);
        decoder_pthread_active_ = false;
    }
#else
    if (decoder_thread_.joinable())
        decoder_thread_.join();
#endif

    {
        std::lock_guard<std::mutex> queue_lock(decoder_queue_mutex_);
        clear_decoder_queue_locked();
        decoder_buffer_pool_.clear();
    }

    std::lock_guard<std::recursive_mutex> lock(peer_mutex_);
    if (!pc_ && !decoder_)
        return;

    log_stream_summary("stop");
    AppendInputLog("SUMMARY attempts=" + std::to_string(gamepad_input_attempt_count_) +
                   " blocked=" + std::to_string(gamepad_input_blocked_count_) +
                   " reportsSent=" + std::to_string(gamepad_tx_count_) +
                   " sendFailures=" + std::to_string(gamepad_send_failure_count_) +
                   " mouseSent=" + std::to_string(mouse_tx_count_) +
                   " sctpOpen=" + std::to_string(datachannel_opened_ ? 1 : 0) +
                   " channelRequested=" + std::to_string(datachannel_open_requested_ ? 1 : 0) +
                   " inputReady=" + std::to_string(input_ready_ ? 1 : 0) +
                   " protocol=" + std::to_string(input_protocol_version_));
    if (pc_) {
        peer_connection_close(pc_);
        peer_connection_destroy(pc_);
        pc_ = nullptr;
    }
    // Zero-copy Deko3D mappings reference NVDEC-owned memory, so release all
    // renderer mappings before destroying the decoder hardware frame pool.
    if (renderer_)
        renderer_.reset();
    if (decoder_) {
        decoder_->cleanup();
        decoder_.reset();
    }
    if (nvdec_marker_owned_) {
        std::remove(kNvdecActiveMarker);
        nvdec_marker_owned_ = false;
    }
}

void WebRtcSession::set_microphone_enabled(bool enabled) {
    mic_enabled_.store(enabled, std::memory_order_release);
    if (mic_) {
        mic_->set_enabled(enabled);
    }
    AppendStreamLog(std::string("MIC set_enabled=") + (enabled ? "1" : "0"));
}

bool WebRtcSession::is_microphone_enabled() const {
    return mic_enabled_.load(std::memory_order_acquire);
}

bool WebRtcSession::is_microphone_device_open() const {
    return mic_ && mic_->is_device_open();
}

int WebRtcSession::get_microphone_level() const {
    return mic_ ? mic_->get_input_level() : 0;
}

uint32_t WebRtcSession::get_microphone_rate() const {
    return mic_ ? mic_->get_capture_rate() : 0;
}

void WebRtcSession::send_microphone_opus(const uint8_t* data, size_t size) {
    if (!data || size == 0)
        return;
    if (stop_requested_.load(std::memory_order_acquire) ||
        !peer_ever_completed_.load(std::memory_order_acquire) ||
        !mic_enabled_.load(std::memory_order_acquire)) {
        return;
    }
    std::lock_guard<std::recursive_mutex> lock(peer_mutex_);
    if (!pc_ || peer_connection_get_state(pc_) != PEER_CONNECTION_COMPLETED)
        return;
    const int rc = peer_connection_send_audio(pc_, data, size);
    if (rc > 0) {
        const uint64_t ok = mic_srtp_ok_.fetch_add(1, std::memory_order_relaxed) + 1;
        if (ok == 1 || ok == 100 || (ok % 1000) == 0) {
            char mdet[128];
            std::snprintf(mdet, sizeof(mdet), "ok=%llu fail=%llu last_bytes=%d opus_bytes=%zu",
                          static_cast<unsigned long long>(ok),
                          static_cast<unsigned long long>(mic_srtp_fail_.load(std::memory_order_relaxed)),
                          rc, size);
            opennow::LogAppLifecycleEvent("MIC_SRTP_TX", mdet);
        }
    } else {
        const uint64_t fail = mic_srtp_fail_.fetch_add(1, std::memory_order_relaxed) + 1;
        if (fail <= 5 || (fail % 200) == 0) {
            char mdet[128];
            std::snprintf(mdet, sizeof(mdet), "rc=%d fail=%llu ok=%llu opus_bytes=%zu",
                          rc, static_cast<unsigned long long>(fail),
                          static_cast<unsigned long long>(mic_srtp_ok_.load(std::memory_order_relaxed)),
                          size);
            opennow::LogAppLifecycleEvent("MIC_SRTP_ERR", mdet);
        }
    }
}
