#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

class AudioInputPipeline {
public:
    using PacketCallback = std::function<void(const uint8_t* data, size_t size)>;

    AudioInputPipeline();
    ~AudioInputPipeline();

    bool start(PacketCallback on_packet, bool initially_enabled);
    void stop();
    void set_enabled(bool enabled);
    bool is_enabled() const;
    bool is_device_open() const;
    int get_input_level() const;        // 0..100 % nivel de voz en vivo para vúmetro
    uint32_t get_capture_rate() const;  // 16000 o 48000 Hz si está abierto, 0 si no
    std::string debug_info() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
