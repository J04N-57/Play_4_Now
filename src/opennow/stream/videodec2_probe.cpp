// Implementacion del probe del decodificador por hardware. Ver videodec2_probe.hpp.
#include "videodec2_probe.hpp"

#include "videodec2_abi.hpp"
#include "videodec2_load.hpp"
#include "../stream_startup_diagnostics.hpp"

#include <cstdio>
#include <cstring>

#ifdef __ORBIS__
#include <orbis/libkernel.h>
extern "C" int sceKernelMunmap(void* addr, size_t len);
#endif

namespace opennow::videodec2_probe {

using namespace opennow::videodec2;

namespace {

#ifdef __ORBIS__
constexpr int kMemTypeWbOnion = 0;
constexpr int kMemTypeWcGarlic = 3;
constexpr int kProtCpuGpuRw = 0x33;
constexpr size_t kAlign16K = 0x4000;

struct ProbeDirectMem {
    void* addr = nullptr;
    int64_t phys = 0;
    size_t size = 0;
};

size_t AlignUp16K(size_t n) {
    return (n + kAlign16K - 1u) & ~(kAlign16K - 1u);
}

ProbeDirectMem AllocProbeDirect(size_t bytes, int mem_type) {
    ProbeDirectMem m{};
    if (bytes == 0) return m;
    const size_t aligned = AlignUp16K(bytes);
    const off_t total = static_cast<off_t>(sceKernelGetDirectMemorySize());
    off_t phys = 0;
    if (sceKernelAllocateDirectMemory(0, total, aligned, kAlign16K, mem_type, &phys) < 0) {
        return m;
    }
    void* addr = nullptr;
    if (sceKernelMapDirectMemory(&addr, aligned, kProtCpuGpuRw, 0, phys, kAlign16K) < 0 || !addr) {
        sceKernelReleaseDirectMemory(phys, aligned);
        return m;
    }
    std::memset(addr, 0, aligned);
    m.addr = addr;
    m.phys = static_cast<int64_t>(phys);
    m.size = aligned;
    return m;
}

void FreeProbeDirect(ProbeDirectMem& m) {
    if (m.addr && m.size > 0) {
        sceKernelMunmap(m.addr, m.size);
    }
    if (m.size > 0) {
        sceKernelReleaseDirectMemory(static_cast<off_t>(m.phys), m.size);
    }
    m = ProbeDirectMem{};
}

const char* RcText(int32_t rc) {
    if (rc == 0) return "OK";
    if (rc == ORBIS_VIDEODEC2_ERROR_ARGUMENT_POINTER) return "ARGUMENT_POINTER";
    if (rc == ORBIS_VIDEODEC2_ERROR_STRUCT_SIZE)      return "STRUCT_SIZE";
    if (rc == ORBIS_VIDEODEC2_ERROR_DECODER_INSTANCE) return "DECODER_INSTANCE";
    if (rc == ORBIS_VIDEODEC2_ERROR_COMPUTE_PIPE_ID)  return "COMPUTE_PIPE_ID";
    if (rc == ORBIS_VIDEODEC2_ERROR_COMPUTE_QUEUE_ID) return "COMPUTE_QUEUE_ID";
    if (rc == ORBIS_VIDEODEC2_ERROR_MEMORY_POINTER)   return "MEMORY_POINTER";
    if (rc == ORBIS_VIDEODEC2_ERROR_CONFIG_INFO)      return "CONFIG_INFO";
    if ((static_cast<uint32_t>(rc) & 0xFFFF0000u) == 0x805A0000u) return "SYSMODULE_ERROR(load)";
    if (static_cast<uint32_t>(rc) == 0x800200D9u) return "LIBRARY_NOT_RESOLVED";
    if (static_cast<uint32_t>(rc) == 0x80020002u) return "LIBRARY_NOT_LOADED";
    if (static_cast<uint32_t>(rc) == 0x800200CBu) return "MODULE_ALREADY_LOADED";
    return "?";
}

void LogStep(const char* step, int32_t rc) {
    char d[128];
    std::snprintf(d, sizeof(d), "step=%s rc=0x%08X (%s)", step,
                  static_cast<unsigned>(rc), RcText(rc));
    LogAppLifecycleEvent("HWVDEC_PROBE", d);
}
#endif

}  // namespace

HardwareDecodeProbeResult RunHardwareDecodeProbe() {
    HardwareDecodeProbeResult r;

    LogAppLifecycleEvent("HWVDEC_PROBE_BEGIN",
                         "sequence=query_compute_alloc_queue_query_decoder_create_decoder");

    const videodec2_load::ModuleLoadState load = videodec2_load::LoadVideoDecoderModule();
    if (!load.api_callable) {
        LogAppLifecycleEvent(
            "HWVDEC_PROBE_RESULT",
            "viable=0 aborted=module_not_loaded guard=held app_stays_alive fallback=software");
        return r;
    }

    LogAppLifecycleEvent("HWVDEC_GUARD_PASSED", "module_loaded_api_callable=1");

#ifdef __ORBIS__
    ProbeDirectMem comp_buf{};
    ProbeDirectMem dec_cpu{};
    ProbeDirectMem dec_gpu{};
    ProbeDirectMem dec_cpugpu{};
    OrbisVideodec2ComputeQueue queue = nullptr;

    auto cleanup = [&]() {
        if (queue) {
            sceVideodec2ReleaseComputeQueue(queue);
            queue = nullptr;
        }
        FreeProbeDirect(dec_cpugpu);
        FreeProbeDirect(dec_gpu);
        FreeProbeDirect(dec_cpu);
        FreeProbeDirect(comp_buf);
    };

    // PASO 1: consultar y reservar memoria Onion de la cola de computo
    OrbisVideodec2ComputeMemoryInfo compute_mem{};
    compute_mem.this_size = sizeof(compute_mem);
    r.compute_memory_rc = sceVideodec2QueryComputeMemoryInfo(&compute_mem);
    LogStep("1_query_compute_memory", r.compute_memory_rc);

    if (r.compute_memory_rc != 0 || compute_mem.cpu_gpu_memory_size == 0) {
        LogAppLifecycleEvent("HWVDEC_PROBE_RESULT", "viable=0 stopped_at=1_query_compute_memory");
        return r;
    }

    {
        char d[160];
        std::snprintf(d, sizeof(d), "cpu_gpu_memory_size=%llu bytes",
                      static_cast<unsigned long long>(compute_mem.cpu_gpu_memory_size));
        LogAppLifecycleEvent("HWVDEC_COMPUTE_MEMORY", d);
    }

    comp_buf = AllocProbeDirect(static_cast<size_t>(compute_mem.cpu_gpu_memory_size), kMemTypeWbOnion);
    if (!comp_buf.addr) {
        LogAppLifecycleEvent("HWVDEC_PROBE_RESULT", "viable=0 stopped_at=1b_alloc_compute_mem");
        return r;
    }
    compute_mem.cpu_gpu_memory = comp_buf.addr;
    compute_mem.cpu_gpu_memory_size = comp_buf.size;

    // PASO 2: crear la cola de computo probando pipes 0..4
    r.compute_config_rc = 0;
    uint16_t chosen_pipe = 0;
    for (uint16_t pipe = 0; pipe < 5; ++pipe) {
        OrbisVideodec2ComputeConfigInfo compute_cfg{};
        compute_cfg.this_size = sizeof(compute_cfg);
        compute_cfg.compute_pipe_id = pipe;
        compute_cfg.compute_queue_id = 0;
        compute_cfg.check_memory_type = false;

        r.allocate_queue_rc = sceVideodec2AllocateComputeQueue(&compute_cfg, &compute_mem, &queue);
        if (r.allocate_queue_rc == 0 && queue != nullptr) {
            chosen_pipe = pipe;
            break;
        }
    }
    LogStep("2_allocate_compute_queue", r.allocate_queue_rc);

    if (r.allocate_queue_rc != 0 || !queue) {
        cleanup();
        LogAppLifecycleEvent("HWVDEC_PROBE_RESULT", "viable=0 stopped_at=2_allocate_compute_queue");
        return r;
    }
    r.compute_queue_handle = reinterpret_cast<uint64_t>(queue);
    {
        char d[128];
        std::snprintf(d, sizeof(d), "compute_queue=0x%llX pipe=%u",
                      static_cast<unsigned long long>(r.compute_queue_handle),
                      static_cast<unsigned>(chosen_pipe));
        LogAppLifecycleEvent("HWVDEC_QUEUE_ALLOCATED", d);
    }

    // PASO 3: consultar memoria del decodificador H.264
    OrbisVideodec2DecoderConfigInfo cfg{};
    cfg.this_size = sizeof(cfg);
    cfg.resource_type = 1;
    cfg.codec_type = OrbisVideodec2CodecType::Avc;
    cfg.profile = 100;              // High
    cfg.max_level = 42;             // 4.2 (1080p60)
    cfg.max_frame_width = 1920;
    cfg.max_frame_height = 1088;
    cfg.max_dpb_frame_count = 4;
    cfg.decode_pipeline_depth = 2;
    cfg.compute_queue = queue;
    cfg.cpu_affinity_mask = 0x3Fu;
    cfg.cpu_thread_priority = 700;
    cfg.optimize_progressive_video = true;
    cfg.check_memory_type = false;
    cfg.extra_config_info = nullptr;

    OrbisVideodec2DecoderMemoryInfo decoder_mem{};
    decoder_mem.this_size = sizeof(decoder_mem);
    r.decoder_memory_rc = sceVideodec2QueryDecoderMemoryInfo(&cfg, &decoder_mem);
    LogStep("3_query_decoder_memory", r.decoder_memory_rc);

    if (r.decoder_memory_rc != 0) {
        cleanup();
        LogAppLifecycleEvent("HWVDEC_PROBE_RESULT", "viable=0 stopped_at=3_query_decoder_memory");
        return r;
    }
    {
        char d[200];
        std::snprintf(d, sizeof(d),
                      "cpu=%llu gpu=%llu cpu_gpu=%llu max_frame=%llu align=%u",
                      static_cast<unsigned long long>(decoder_mem.cpu_memory_size),
                      static_cast<unsigned long long>(decoder_mem.gpu_memory_size),
                      static_cast<unsigned long long>(decoder_mem.cpu_gpu_memory_size),
                      static_cast<unsigned long long>(decoder_mem.max_frame_buffer_size),
                      static_cast<unsigned>(decoder_mem.frame_buffer_alignment));
        LogAppLifecycleEvent("HWVDEC_DECODER_MEMORY", d);
    }

    // Reservar memoria real del decodificador (Onion para CPU/CPU+GPU, Garlic para GPU)
    if (decoder_mem.cpu_memory_size > 0) {
        dec_cpu = AllocProbeDirect(static_cast<size_t>(decoder_mem.cpu_memory_size), kMemTypeWbOnion);
        if (!dec_cpu.addr) {
            cleanup();
            LogAppLifecycleEvent("HWVDEC_PROBE_RESULT", "viable=0 stopped_at=3b_alloc_cpu");
            return r;
        }
        decoder_mem.cpu_memory = dec_cpu.addr;
        decoder_mem.cpu_memory_size = dec_cpu.size;
    }
    if (decoder_mem.gpu_memory_size > 0) {
        dec_gpu = AllocProbeDirect(static_cast<size_t>(decoder_mem.gpu_memory_size), kMemTypeWcGarlic);
        if (!dec_gpu.addr) {
            cleanup();
            LogAppLifecycleEvent("HWVDEC_PROBE_RESULT", "viable=0 stopped_at=3c_alloc_gpu");
            return r;
        }
        decoder_mem.gpu_memory = dec_gpu.addr;
        decoder_mem.gpu_memory_size = dec_gpu.size;
    }
    if (decoder_mem.cpu_gpu_memory_size > 0) {
        dec_cpugpu = AllocProbeDirect(static_cast<size_t>(decoder_mem.cpu_gpu_memory_size), kMemTypeWbOnion);
        if (!dec_cpugpu.addr) {
            cleanup();
            LogAppLifecycleEvent("HWVDEC_PROBE_RESULT", "viable=0 stopped_at=3d_alloc_cpugpu");
            return r;
        }
        decoder_mem.cpu_gpu_memory = dec_cpugpu.addr;
        decoder_mem.cpu_gpu_memory_size = dec_cpugpu.size;
    }

    // PASO 4: crear el decodificador hardware
    OrbisVideodec2Decoder decoder = nullptr;
    r.create_decoder_rc = sceVideodec2CreateDecoder(&cfg, &decoder_mem, &decoder);
    LogStep("4_create_decoder", r.create_decoder_rc);

    r.decoder_created = (r.create_decoder_rc == 0) && (decoder != nullptr);
    r.viable = r.decoder_created;

    if (r.decoder_created) {
        const int32_t del_rc = sceVideodec2DeleteDecoder(decoder);
        LogStep("5_delete_decoder", del_rc);
    }

    cleanup();

    LogAppLifecycleEvent("HWVDEC_PROBE_RESULT",
                         r.viable ? "viable=1 hardware_decoder_created_and_released"
                                  : "viable=0 stopped_at=4_create_decoder");
#else
    LogAppLifecycleEvent("HWVDEC_PROBE", "step=skipped rc=0x00000000 reason=not_orbis_host_build");
    LogAppLifecycleEvent("HWVDEC_PROBE_RESULT", "viable=0 reason=not_orbis");
#endif

    return r;
}

}  // namespace opennow::videodec2_probe
