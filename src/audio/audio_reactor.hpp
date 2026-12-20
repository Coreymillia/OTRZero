#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <thread>

namespace otr {

constexpr std::size_t kAudioBandCount = 16;
constexpr std::size_t kAudioWaveformPoints = 128;

struct AudioSpectrum {
    bool active = false;  // true while audio samples are arriving
    float level = 0.0f;   // smoothed overall level, 0..1
    float peak = 0.0f;    // slow-falling peak hold, 0..1
    float left = 0.0f;    // smoothed left channel RMS, 0..1
    float right = 0.0f;   // smoothed right channel RMS, 0..1
    std::array<float, kAudioBandCount> bands{};      // 0..1 per band
    std::array<float, kAudioWaveformPoints> waveform{};  // -1..1 mono
};

// Captures the default PipeWire/PulseAudio output monitor with `parec` and
// exposes smoothed level / band / waveform data for reactive screensavers.
class AudioReactor {
public:
    AudioReactor();
    ~AudioReactor();

    AudioReactor(const AudioReactor&) = delete;
    AudioReactor& operator=(const AudioReactor&) = delete;

    void start();
    void stop();
    bool running() const noexcept;

    AudioSpectrum snapshot() const;

private:
    mutable std::mutex snapshot_mutex_;
    AudioSpectrum snapshot_{};

    std::atomic<bool> stop_requested_{false};
    std::atomic<bool> running_{false};
    std::thread worker_;
    int child_pid_ = -1;
    int pipe_fd_ = -1;

    bool spawnParec();
    void workerLoop();
    void decayTick();
};

}  // namespace otr
