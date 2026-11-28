#include "ps4_videodec2_decoder.hpp"

#include "videodec2_abi.hpp"
#include "videodec2_load.hpp"
#include "../stream_startup_diagnostics.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

#ifdef __ORBIS__
#include <orbis/libkernel.h>
extern "C" int sceKernelMunmap(void* addr, size_t len);
#endif

namespace opennow::videodec2 {

namespace {

#ifdef __ORBIS__
constexpr int kMemTypeWbOnion = 0;
constexpr int kMemTypeWcGarlic = 3;
constexpr int kProtCpuGpuRw = 0x33;
constexpr size_t kMinDirectAlign = 0x4000;

size_t AlignUp(size_t n, size_t align) {
    if (align < kMinDirectAlign)
        align = kMinDirectAlign;
    return (n + align - 1u) & ~(align - 1u);
}

// Localiza el primer NAL SPS (tipo 7) dentro de una AU Annex B (adaptado de PSBox).
bool FindSpsNal(const uint8_t* p, size_t n, const uint8_t*& sps, size_t& sps_len) {
    for (size_t i = 0; i + 3 < n; ++i) {
        if (p[i] != 0 || p[i + 1] != 0 || p[i + 2] != 1) continue;
        if ((p[i + 3] & 0x1Fu) != 7u) {
            i += 2;
            continue;
        }
        const size_t begin = i + 3;
        size_t end = n;
        for (size_t j = begin + 1; j + 2 < n; ++j) {
            if (p[j] == 0 && p[j + 1] == 0 &&
                (p[j + 2] == 1 || (p[j + 2] == 0 && j + 3 < n && p[j + 3] == 1))) {
                end = j;
                break;
            }
        }
        sps = p + begin;
        sps_len = end - begin;
        return true;
    }
    return false;
}

bool ContainsIdrNal(const uint8_t* p, size_t n) {
    for (size_t i = 0; i + 3 < n; ++i) {
        if (p[i] == 0 && p[i + 1] == 0 && p[i + 2] == 1) {
            if ((p[i + 3] & 0x1Fu) == 5u)
                return true;
            i += 2;
        }
    }
    return false;
}
#endif

}  // namespace

Ps4Videodec2Decoder::~Ps4Videodec2Decoder() {
    Shutdown();
}

Ps4Videodec2Decoder::DirectBlock Ps4Videodec2Decoder::AllocDirect(
    size_t bytes, int mem_type, size_t align, const char* tag) {
    DirectBlock b{};
#ifdef __ORBIS__
    if (bytes == 0)
        return b;
    if (align < kMinDirectAlign)
        align = kMinDirectAlign;
    const size_t aligned = AlignUp(bytes, align);
    const off_t total_dmem = static_cast<off_t>(sceKernelGetDirectMemorySize());
    off_t phys_out = 0;

    int rc = sceKernelAllocateDirectMemory(0, total_dmem, aligned, align, mem_type, &phys_out);
    if (rc < 0) {
        char d[192];
        std::snprintf(d, sizeof(d), "tag=%s stage=alloc size=%zu type=%d rc=0x%08X",
                      tag, aligned, mem_type, static_cast<unsigned>(rc));
        LogAppLifecycleEvent("HWVDEC_DMEM_FAIL", d);
        return b;
    }

    void* addr = nullptr;
    rc = sceKernelMapDirectMemory(&addr, aligned, kProtCpuGpuRw, 0, phys_out, align);
    if (rc < 0 || !addr) {
        char d[192];
        std::snprintf(d, sizeof(d), "tag=%s stage=map size=%zu type=%d rc=0x%08X",
                      tag, aligned, mem_type, static_cast<unsigned>(rc));
        LogAppLifecycleEvent("HWVDEC_DMEM_FAIL", d);
        sceKernelReleaseDirectMemory(phys_out, aligned);
        return b;
    }

    std::memset(addr, 0, aligned);
    b.addr = addr;
    b.phys = static_cast<int64_t>(phys_out);
    b.size = aligned;
#else
    (void)bytes;
    (void)mem_type;
    (void)align;
    (void)tag;
#endif
    return b;
}

void Ps4Videodec2Decoder::FreeDirect(DirectBlock& block) {
#ifdef __ORBIS__
    if (block.addr && block.size > 0) {
        sceKernelMunmap(block.addr, block.size);
    }
    if (block.size > 0) {
        sceKernelReleaseDirectMemory(static_cast<off_t>(block.phys), block.size);
    }
#endif
    block = DirectBlock{};
}

bool Ps4Videodec2Decoder::Init(int max_width, int max_height) {
    Shutdown();
#ifndef __ORBIS__
    (void)max_width;
    (void)max_height;
    return false;
#else
    const auto load = videodec2_load::LoadVideoDecoderModule();
    if (!load.api_callable) {
        LogAppLifecycleEvent("HWVDEC_INIT_FAIL", "stage=module_load");
        return false;
    }

    const int req_w = std::max(max_width, 1280);
    const int req_h = (max_height >= 1080) ? 1088 : std::max(max_height, 720);

    // Paso 1: consultar y reservar memoria Onion de la cola de computo
    OrbisVideodec2ComputeMemoryInfo comp_mem{};
    comp_mem.this_size = sizeof(comp_mem);
    int32_t rc = sceVideodec2QueryComputeMemoryInfo(&comp_mem);
    if (rc != 0 || comp_mem.cpu_gpu_memory_size == 0) {
        char d[128];
        std::snprintf(d, sizeof(d), "stage=query_compute rc=0x%08X size=%llu",
                      static_cast<unsigned>(rc),
                      static_cast<unsigned long long>(comp_mem.cpu_gpu_memory_size));
        LogAppLifecycleEvent("HWVDEC_INIT_FAIL", d);
        return false;
    }

    compute_mem_ = AllocDirect(static_cast<size_t>(comp_mem.cpu_gpu_memory_size),
                               kMemTypeWbOnion, kMinDirectAlign, "compute_queue");
    if (!compute_mem_.addr) {
        Shutdown();
        return false;
    }
    comp_mem.cpu_gpu_memory = compute_mem_.addr;
    comp_mem.cpu_gpu_memory_size = compute_mem_.size;

    // Paso 2: crear cola de computo probando pipes 0..4
    for (uint16_t pipe = 0; pipe < 5; ++pipe) {
        OrbisVideodec2ComputeConfigInfo comp_cfg{};
        comp_cfg.this_size = sizeof(comp_cfg);
        comp_cfg.compute_pipe_id = pipe;
        comp_cfg.compute_queue_id = 0;
        comp_cfg.check_memory_type = false;

        OrbisVideodec2ComputeQueue q = nullptr;
        rc = sceVideodec2AllocateComputeQueue(&comp_cfg, &comp_mem, &q);
        if (rc == 0 && q != nullptr) {
            compute_queue_ = q;
            active_pipe_ = static_cast<int>(pipe);
            break;
        }
    }
    if (!compute_queue_) {
        char d[128];
        std::snprintf(d, sizeof(d), "stage=alloc_compute_queue last_rc=0x%08X",
                      static_cast<unsigned>(rc));
        LogAppLifecycleEvent("HWVDEC_INIT_FAIL", d);
        Shutdown();
        return false;
    }

    // Paso 3: consultar memoria del decodificador con presets H.264 validos en PS4
    struct Preset {
        uint32_t profile;
        uint32_t level;
        int32_t dpb;
        int32_t height;
        uint32_t depth;
    };
    const int32_t alt_h = (req_h == 1088) ? 1080 : req_h;
    const Preset presets[] = {
        {100u, 42u, 4, req_h, 2u},
        {100u, 51u, 4, req_h, 2u},
        {100u, 42u, 4, alt_h, 1u},
        {66u,  31u, 4, alt_h, 1u},
    };

    OrbisVideodec2DecoderConfigInfo dec_cfg{};
    OrbisVideodec2DecoderMemoryInfo dec_mem{};
    bool queried = false;
    for (const auto& p : presets) {
        std::memset(&dec_cfg, 0, sizeof(dec_cfg));
        dec_cfg.this_size = sizeof(dec_cfg);
        dec_cfg.resource_type = 1;
        dec_cfg.codec_type = OrbisVideodec2CodecType::Avc;
        dec_cfg.profile = p.profile;
        dec_cfg.max_level = p.level;
        dec_cfg.max_frame_width = req_w;
        dec_cfg.max_frame_height = p.height;
        dec_cfg.max_dpb_frame_count = p.dpb;
        dec_cfg.decode_pipeline_depth = p.depth;
        dec_cfg.compute_queue = compute_queue_;
        dec_cfg.cpu_affinity_mask = 0x3Fu;
        dec_cfg.cpu_thread_priority = 700;
        dec_cfg.optimize_progressive_video = true;
        dec_cfg.check_memory_type = false;

        std::memset(&dec_mem, 0, sizeof(dec_mem));
        dec_mem.this_size = sizeof(dec_mem);
        rc = sceVideodec2QueryDecoderMemoryInfo(&dec_cfg, &dec_mem);
        if (rc == 0) {
            pipeline_depth_ = p.depth;
            queried = true;
            break;
        }
    }
    if (!queried) {
        char d[128];
        std::snprintf(d, sizeof(d), "stage=query_decoder last_rc=0x%08X",
                      static_cast<unsigned>(rc));
        LogAppLifecycleEvent("HWVDEC_INIT_FAIL", d);
        Shutdown();
        return false;
    }

    // Paso 4: reservar memoria directa para CPU (Onion), GPU (Garlic) y CPU+GPU (Onion)
    if (dec_mem.cpu_memory_size > 0) {
        dec_cpu_mem_ = AllocDirect(static_cast<size_t>(dec_mem.cpu_memory_size),
                                   kMemTypeWbOnion, kMinDirectAlign, "dec_cpu");
        if (!dec_cpu_mem_.addr) {
            Shutdown();
            return false;
        }
        dec_mem.cpu_memory = dec_cpu_mem_.addr;
        dec_mem.cpu_memory_size = dec_cpu_mem_.size;
    }
    if (dec_mem.gpu_memory_size > 0) {
        dec_gpu_mem_ = AllocDirect(static_cast<size_t>(dec_mem.gpu_memory_size),
                                   kMemTypeWcGarlic, kMinDirectAlign, "dec_gpu");
        if (!dec_gpu_mem_.addr) {
            Shutdown();
            return false;
        }
        dec_mem.gpu_memory = dec_gpu_mem_.addr;
        dec_mem.gpu_memory_size = dec_gpu_mem_.size;
    }
    if (dec_mem.cpu_gpu_memory_size > 0) {
        dec_cpugpu_mem_ = AllocDirect(static_cast<size_t>(dec_mem.cpu_gpu_memory_size),
                                      kMemTypeWbOnion, kMinDirectAlign, "dec_cpugpu");
        if (!dec_cpugpu_mem_.addr) {
            Shutdown();
            return false;
        }
        dec_mem.cpu_gpu_memory = dec_cpugpu_mem_.addr;
        dec_mem.cpu_gpu_memory_size = dec_cpugpu_mem_.size;
    }

    // Anillos de entrada (access units) y salida (frames NV12) en memoria Onion coherente
    for (size_t i = 0; i < kInputSlots; ++i) {
        input_ring_[i] = AllocDirect(kInputSlotBytes, kMemTypeWbOnion, kMinDirectAlign, "in_au");
        if (!input_ring_[i].addr) {
            Shutdown();
            return false;
        }
    }

    const size_t min_nv12 = static_cast<size_t>(req_w) * static_cast<size_t>(req_h) * 3u / 2u + 4096u;
    const size_t raw_fb = std::max<size_t>(static_cast<size_t>(dec_mem.max_frame_buffer_size), min_nv12);
    const size_t fb_align = std::max<size_t>(static_cast<size_t>(dec_mem.frame_buffer_alignment), kMinDirectAlign);
    frame_buf_size_ = AlignUp(raw_fb, fb_align);
    for (size_t i = 0; i < kOutputSlots; ++i) {
        output_ring_[i] = AllocDirect(frame_buf_size_, kMemTypeWbOnion, fb_align, "out_nv12");
        if (!output_ring_[i].addr) {
            Shutdown();
            return false;
        }
    }

    // Paso 5: crear el decodificador hardware
    OrbisVideodec2Decoder dec = nullptr;
    rc = sceVideodec2CreateDecoder(&dec_cfg, &dec_mem, &dec);
    if (rc != 0 || !dec) {
        char d[128];
        std::snprintf(d, sizeof(d), "stage=create_decoder rc=0x%08X", static_cast<unsigned>(rc));
        LogAppLifecycleEvent("HWVDEC_INIT_FAIL", d);
        Shutdown();
        return false;
    }

    decoder_ = dec;
    active_cfg_ = dec_cfg;
    active_mem_ = dec_mem;
    next_in_slot_ = 0;
    next_out_slot_ = 0;
    inflight_head_ = 0;
    inflight_count_ = 0;
    awaiting_idr_ = false;
    log_budget_ = 0;
    last_out_w_ = 0;
    last_out_h_ = 0;
    have_sps_ = false;
    last_sps_ = X4StreamSps{};

    char ok[256];
    std::snprintf(ok, sizeof(ok),
                  "pipe=%d depth=%u max=%dx%d fb=%zu cpu=%zu gpu=%zu cpugpu=%zu",
                  active_pipe_, pipeline_depth_, req_w, req_h, frame_buf_size_,
                  dec_cpu_mem_.size, dec_gpu_mem_.size, dec_cpugpu_mem_.size);
    LogAppLifecycleEvent("HWVDEC_INIT_OK", ok);
    return true;
#endif
}

void Ps4Videodec2Decoder::Shutdown() {
#ifdef __ORBIS__
    if (decoder_) {
        sceVideodec2DeleteDecoder(decoder_);
        decoder_ = nullptr;
    }
    if (compute_queue_) {
        sceVideodec2ReleaseComputeQueue(compute_queue_);
        compute_queue_ = nullptr;
    }
#endif
    for (auto& b : output_ring_)
        FreeDirect(b);
    for (auto& b : input_ring_)
        FreeDirect(b);
    FreeDirect(dec_cpugpu_mem_);
    FreeDirect(dec_gpu_mem_);
    FreeDirect(dec_cpu_mem_);
    FreeDirect(compute_mem_);
    active_pipe_ = -1;
    frame_buf_size_ = 0;
    inflight_head_ = 0;
    inflight_count_ = 0;
    awaiting_idr_ = false;
    last_out_w_ = 0;
    last_out_h_ = 0;
    have_sps_ = false;
    last_sps_ = X4StreamSps{};
    active_cfg_ = OrbisVideodec2DecoderConfigInfo{};
    active_mem_ = OrbisVideodec2DecoderMemoryInfo{};
}

void Ps4Videodec2Decoder::Reset() {
#ifdef __ORBIS__
    if (decoder_) {
        sceVideodec2Reset(decoder_);
    }
#endif
    for (auto& item : inflight_)
        item = PendingSlot{};
    inflight_head_ = 0;
    inflight_count_ = 0;
    awaiting_idr_ = true;
}

bool Ps4Videodec2Decoder::IsSlotInFlight(size_t slot) const {
    for (size_t k = 0; k < inflight_count_; ++k) {
        const size_t pos = (inflight_head_ + k) % kOutputSlots;
        if (inflight_[pos].used && inflight_[pos].slot == slot)
            return true;
    }
    return false;
}

void Ps4Videodec2Decoder::ReconfigureForSps(const X4StreamSps& sps) {
#ifdef __ORBIS__
    if (!decoder_) return;
    const unsigned w = sps.visible_width;
    const unsigned h = sps.visible_height;
    const uint32_t want_depth = (w > 1280u || h > 720u) ? 2u : 1u;
    int32_t want_dpb = std::max<int32_t>({
        4,
        static_cast<int32_t>(sps.max_num_ref_frames) + 1,
        static_cast<int32_t>(sps.max_dec_frame_buffering)
    });
    if (want_dpb > 16) want_dpb = 16;
    char sps_log[224];
    std::snprintf(sps_log, sizeof(sps_log),
                  "profile=%u level=%u vis=%ux%u coded=%ux%u refs=%u dpb=%d range=%u depth=%u",
                  sps.profile_idc, sps.level_idc, w, h, sps.coded_width, sps.coded_height,
                  sps.max_num_ref_frames, want_dpb, sps.full_range, want_depth);
    LogAppLifecycleEvent("HWVDEC_SPS_CHANGE", sps_log);

    if (want_depth != active_cfg_.decode_pipeline_depth || want_dpb > active_cfg_.max_dpb_frame_count) {
        OrbisVideodec2DecoderConfigInfo cfg = active_cfg_;
        cfg.decode_pipeline_depth = want_depth;
        cfg.max_dpb_frame_count = std::max(want_dpb, active_cfg_.max_dpb_frame_count);
        OrbisVideodec2DecoderMemoryInfo need{};
        need.this_size = sizeof(need);
        int32_t rc = sceVideodec2QueryDecoderMemoryInfo(&cfg, &need);
        if (rc == 0 &&
            need.cpu_memory_size <= active_mem_.cpu_memory_size &&
            need.gpu_memory_size <= active_mem_.gpu_memory_size &&
            need.cpu_gpu_memory_size <= active_mem_.cpu_gpu_memory_size &&
            need.max_frame_buffer_size <= frame_buf_size_) {
            sceVideodec2DeleteDecoder(decoder_);
            OrbisVideodec2Decoder fresh = nullptr;
            rc = sceVideodec2CreateDecoder(&cfg, &active_mem_, &fresh);
            if (rc == 0 && fresh) {
                decoder_ = fresh;
                active_cfg_ = cfg;
                pipeline_depth_ = cfg.decode_pipeline_depth;
                LogAppLifecycleEvent("HWVDEC_SPS_RECREATED", "ok=1");
            } else {
                fresh = nullptr;
                rc = sceVideodec2CreateDecoder(&active_cfg_, &active_mem_, &fresh);
                decoder_ = (rc == 0) ? fresh : nullptr;
                LogAppLifecycleEvent("HWVDEC_SPS_RECREATED", "ok=0 restored_prev=1");
            }
            for (auto& item : inflight_) item = PendingSlot{};
            inflight_head_ = 0;
            inflight_count_ = 0;
            return;
        }
    }
    if (have_sps_) {
        sceVideodec2Reset(decoder_);
        for (auto& item : inflight_) item = PendingSlot{};
        inflight_head_ = 0;
        inflight_count_ = 0;
        LogAppLifecycleEvent("HWVDEC_SPS_RESET", "reason=dynamic_resolution_switch");
    }
#else
    (void)sps;
#endif
}

bool Ps4Videodec2Decoder::Decode(const uint8_t* data, size_t size, int64_t pts, DecodedNv12Frame& out) {
    out = DecodedNv12Frame{};
#ifndef __ORBIS__
    (void)data;
    (void)size;
    (void)pts;
    return false;
#else
    if (!decoder_ || !data || size == 0 || size > kInputSlotBytes) {
        out.error = true;
        return false;
    }

    const uint8_t* sps_nal = nullptr;
    size_t sps_len = 0;
    if (FindSpsNal(data, size, sps_nal, sps_len)) {
        X4StreamSps sps{};
        const int sps_rc = x4_stream_sps_parse(sps_nal, sps_len, &sps);
        if (sps_rc == 0 && (!have_sps_ || !x4_stream_sps_compatible(&sps, &last_sps_))) {
            ReconfigureForSps(sps);
            last_sps_ = sps;
            have_sps_ = true;
            if (!decoder_) {
                out.error = true;
                return false;
            }
        }
    }

    if (awaiting_idr_) {
        if (!ContainsIdrNal(data, size)) {
            out.error = true;
            return false;
        }
        awaiting_idr_ = false;
        LogAppLifecycleEvent("HWVDEC_IDR_RESYNC", "resuming_decode");
    }

    const size_t in_idx = next_in_slot_;
    next_in_slot_ = (next_in_slot_ + 1u) % kInputSlots;
    std::memcpy(input_ring_[in_idx].addr, data, size);

    // Evitar pisar un slot de salida que Videodec2 todavia tiene en vuelo (como PSBox).
    size_t out_idx = next_out_slot_;
    for (size_t tries = 0; tries < kOutputSlots && IsSlotInFlight(out_idx); ++tries) {
        out_idx = (out_idx + 1u) % kOutputSlots;
    }
    void* out_addr = output_ring_[out_idx].addr;
    const size_t out_size = output_ring_[out_idx].size;

    OrbisVideodec2InputData in{};
    in.this_size = sizeof(in);
    in.au_data = input_ring_[in_idx].addr;
    in.au_size = static_cast<uint64_t>(size);
    in.pts_data = static_cast<uint64_t>(pts);
    in.dts_data = static_cast<uint64_t>(pts);

    OrbisVideodec2FrameBuffer fb{};
    fb.this_size = sizeof(fb);
    fb.frame_buffer = out_addr;
    fb.frame_buffer_size = static_cast<uint64_t>(out_size);

    OrbisVideodec2OutputInfo info{};
    info.this_size = sizeof(info);

    const int32_t rc = sceVideodec2Decode(decoder_, &in, &fb, &info);

    const bool res_changed = info.is_valid && info.frame_width > 0 && info.frame_height > 0 &&
        (static_cast<int>(info.frame_width) != last_out_w_ ||
         static_cast<int>(info.frame_height) != last_out_h_);
    if ((log_budget_ < 8 || res_changed) && (rc != 0 || info.is_valid || info.is_error_frame)) {
        if (log_budget_ < 8) ++log_budget_;
        if (res_changed) {
            last_out_w_ = static_cast<int>(info.frame_width);
            last_out_h_ = static_cast<int>(info.frame_height);
        }
        char d[256];
        std::snprintf(d, sizeof(d),
                      "rc=0x%08X acc=%d valid=%d err=%d pics=%u %ux%u pitch=%u pitchB=%u fmt=%u buf=%p",
                      static_cast<unsigned>(rc), fb.is_accepted ? 1 : 0, info.is_valid ? 1 : 0,
                      info.is_error_frame ? 1 : 0, static_cast<unsigned>(info.picture_count),
                      info.frame_width, info.frame_height, info.frame_pitch,
                      info.frame_pitch_in_bytes, info.frame_format, info.frame_buffer);
        LogAppLifecycleEvent("HWVDEC_DECODE_SAMPLE", d);
    }

    if (rc != 0 || info.is_error_frame) {
        Reset();
        out.error = true;
        return false;
    }

    if (fb.is_accepted) {
        const size_t tail = (inflight_head_ + inflight_count_) % kOutputSlots;
        inflight_[tail] = {out_idx, pts, true};
        if (inflight_count_ < kOutputSlots) {
            ++inflight_count_;
        } else {
            inflight_head_ = (inflight_head_ + 1u) % kOutputSlots;
        }
        next_out_slot_ = (out_idx + 1u) % kOutputSlots;
    }

    if (!info.is_valid || info.picture_count == 0) {
        out.pending = true;
        return false;
    }

    // Recuperar el slot y PTS correspondientes al buffer devuelto
    size_t matched_slot = out_idx;
    int64_t matched_pts = pts;
    bool found = false;
    for (size_t k = 0; k < inflight_count_; ++k) {
        const size_t pos = (inflight_head_ + k) % kOutputSlots;
        const size_t candidate = inflight_[pos].slot;
        if (!info.frame_buffer || output_ring_[candidate].addr == info.frame_buffer) {
            matched_slot = candidate;
            matched_pts = inflight_[pos].pts;
            inflight_head_ = (pos + 1u) % kOutputSlots;
            inflight_count_ -= (k + 1u);
            found = true;
            break;
        }
    }
    if (!found && info.frame_buffer) {
        for (size_t i = 0; i < kOutputSlots; ++i) {
            if (output_ring_[i].addr == info.frame_buffer) {
                matched_slot = i;
                break;
            }
        }
    }

    const uint8_t* base = static_cast<const uint8_t*>(
        info.frame_buffer ? info.frame_buffer : output_ring_[matched_slot].addr);
    const size_t total_bytes = info.frame_buffer_size
        ? static_cast<size_t>(info.frame_buffer_size)
        : output_ring_[matched_slot].size;
    const int width = static_cast<int>(info.frame_width);
    const int coded_h = static_cast<int>(info.frame_height);
    const int pitch = static_cast<int>(
        info.frame_pitch_in_bytes ? info.frame_pitch_in_bytes
        : (info.frame_pitch ? info.frame_pitch : info.frame_width));

    if (!base || width <= 0 || coded_h <= 0 || pitch < width) {
        out.error = true;
        return false;
    }

    const size_t y_bytes = static_cast<size_t>(pitch) * static_cast<size_t>(coded_h);
    const size_t uv_bytes = static_cast<size_t>(pitch) * static_cast<size_t>((coded_h + 1) / 2);
    if (y_bytes + uv_bytes > total_bytes) {
        out.error = true;
        return false;
    }

    out.y_plane = base;
    out.uv_plane = base + y_bytes;
    out.visible_width = width;
    out.coded_height = coded_h;
    int vis_h = (coded_h == 1088) ? 1080 : coded_h;
    if (have_sps_ && last_sps_.visible_height > 0 &&
        static_cast<int>(last_sps_.visible_height) <= coded_h &&
        static_cast<int>(last_sps_.coded_width) == width) {
        vis_h = static_cast<int>(last_sps_.visible_height);
    }
    out.visible_height = vis_h;
    out.pitch_bytes = pitch;
    out.pts = matched_pts;
    return true;
#endif
}

}  // namespace opennow::videodec2
