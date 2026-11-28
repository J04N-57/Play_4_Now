#pragma once

#include <cstddef>
#include <cstdint>
#include "stream_sps.h"
#include "videodec2_abi.hpp"

namespace opennow::videodec2 {

struct DecodedNv12Frame {
    const uint8_t* y_plane = nullptr;
    const uint8_t* uv_plane = nullptr;
    int visible_width = 0;
    int visible_height = 0;
    int coded_height = 0;
    int pitch_bytes = 0;
    int64_t pts = 0;
    bool pending = false;
    bool error = false;
};

class Ps4Videodec2Decoder {
  public:
    Ps4Videodec2Decoder() = default;
    ~Ps4Videodec2Decoder();

    Ps4Videodec2Decoder(const Ps4Videodec2Decoder&) = delete;
    Ps4Videodec2Decoder& operator=(const Ps4Videodec2Decoder&) = delete;

    bool Init(int max_width, int max_height);
    void Shutdown();
    void Reset();
    bool IsReady() const { return decoder_ != nullptr; }

    // Envia una access unit H.264 (Annex B). Devuelve true si produjo un frame NV12 valido.
    bool Decode(const uint8_t* data, size_t size, int64_t pts, DecodedNv12Frame& out);

    int ActivePipe() const { return active_pipe_; }
    uint32_t PipelineDepth() const { return pipeline_depth_; }

  private:
    struct DirectBlock {
        void* addr = nullptr;
        int64_t phys = 0;
        size_t size = 0;
    };

    static constexpr size_t kInputSlots = 6;
    static constexpr size_t kOutputSlots = 6;
    static constexpr size_t kInputSlotBytes = 2u * 1024u * 1024u;

    static DirectBlock AllocDirect(size_t bytes, int mem_type, size_t align, const char* tag);
    static void FreeDirect(DirectBlock& block);
    bool IsSlotInFlight(size_t slot) const;
    void ReconfigureForSps(const X4StreamSps& sps);

    void* compute_queue_ = nullptr;
    void* decoder_ = nullptr;
    int active_pipe_ = -1;
    uint32_t pipeline_depth_ = 2;
    size_t frame_buf_size_ = 0;
    size_t next_in_slot_ = 0;
    size_t next_out_slot_ = 0;
    bool awaiting_idr_ = false;
    int log_budget_ = 0;
    int last_out_w_ = 0;
    int last_out_h_ = 0;
    bool have_sps_ = false;
    X4StreamSps last_sps_{};
    OrbisVideodec2DecoderConfigInfo active_cfg_{};
    OrbisVideodec2DecoderMemoryInfo active_mem_{};

    DirectBlock compute_mem_{};
    DirectBlock dec_cpu_mem_{};
    DirectBlock dec_gpu_mem_{};
    DirectBlock dec_cpugpu_mem_{};
    DirectBlock input_ring_[kInputSlots]{};
    DirectBlock output_ring_[kOutputSlots]{};

    struct PendingSlot {
        size_t slot = 0;
        int64_t pts = 0;
        bool used = false;
    };
    PendingSlot inflight_[kOutputSlots]{};
    size_t inflight_head_ = 0;
    size_t inflight_count_ = 0;
};

}  // namespace opennow::videodec2
