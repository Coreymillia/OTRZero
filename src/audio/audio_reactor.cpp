#include "audio/audio_reactor.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

extern char** environ;

namespace otr {
namespace {

constexpr int kSampleRate = 32000;
constexpr int kChannels = 2;
constexpr int kFftSize = 1024;
constexpr int kHistorySize = 2048;
constexpr int kFftBins = kFftSize / 2;
constexpr float kPi = 3.14159265f;

float clamp01(float value)
{
    return std::clamp(value, 0.0f, 1.0f);
}

float smoothToward(float current, float target, float attack, float release)
{
    const float coeff = target > current ? attack : release;
    return current + (target - current) * coeff;
}

// Iterative radix-2 FFT. re/im must have kFftSize elements.
void fft(float* re, float* im, int n)
{
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(re[i], re[j]);
            std::swap(im[i], im[j]);
        }
    }
    for (int len = 2; len <= n; len <<= 1) {
        const float ang = -2.0f * kPi / static_cast<float>(len);
        const float wlen_re = std::cos(ang);
        const float wlen_im = std::sin(ang);
        for (int i = 0; i < n; i += len) {
            float w_re = 1.0f;
            float w_im = 0.0f;
            for (int j = 0; j < len / 2; ++j) {
                const int u = i + j;
                const int v = i + j + len / 2;
                const float t_re = re[v] * w_re - im[v] * w_im;
                const float t_im = re[v] * w_im + im[v] * w_re;
                re[v] = re[u] - t_re;
                im[v] = im[u] - t_im;
                re[u] += t_re;
                im[u] += t_im;
                const float next_w_re = w_re * wlen_re - w_im * wlen_im;
                w_im = w_re * wlen_im + w_im * wlen_re;
                w_re = next_w_re;
            }
        }
    }
}

const std::array<float, kFftSize>& hannWindow()
{
    static const std::array<float, kFftSize> window = []() {
        std::array<float, kFftSize> values{};
        for (int i = 0; i < kFftSize; ++i) {
            values[static_cast<std::size_t>(i)] =
                0.5f - 0.5f * std::cos(2.0f * kPi * static_cast<float>(i) /
                                      static_cast<float>(kFftSize - 1));
        }
        return values;
    }();
    return window;
}

int bandBinLow(std::size_t band)
{
    const float f_min = 45.0f;
    const float f_max = 14000.0f;
    const float ratio = f_max / f_min;
    const float edge = f_min * std::pow(ratio, static_cast<float>(band) / static_cast<float>(kAudioBandCount));
    return std::clamp(static_cast<int>(edge * static_cast<float>(kFftSize) / static_cast<float>(kSampleRate)),
                      1, kFftBins - 1);
}

int bandBinHigh(std::size_t band)
{
    return bandBinLow(band + 1);
}

}  // namespace

AudioReactor::AudioReactor() = default;

AudioReactor::~AudioReactor()
{
    stop();
}

bool AudioReactor::running() const noexcept
{
    return running_.load(std::memory_order_relaxed);
}

AudioSpectrum AudioReactor::snapshot() const
{
    std::lock_guard<std::mutex> lock(snapshot_mutex_);
    return snapshot_;
}

bool AudioReactor::spawnParec()
{
    int pipe_fds[2] = {-1, -1};
    if (::pipe(pipe_fds) != 0) {
        return false;
    }

    posix_spawn_file_actions_t actions;
    int rc = posix_spawn_file_actions_init(&actions);
    if (rc != 0) {
        ::close(pipe_fds[0]);
        ::close(pipe_fds[1]);
        return false;
    }

    posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&actions, pipe_fds[1], STDOUT_FILENO);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addclose(&actions, pipe_fds[0]);
    posix_spawn_file_actions_addclose(&actions, pipe_fds[1]);

    std::vector<std::string> arg_storage = {
        "parec",
        "--device=@DEFAULT_MONITOR@",
        "--format=s16le",
        "--rate=" + std::to_string(kSampleRate),
        "--channels=" + std::to_string(kChannels),
        "--raw",
        "--latency-msec=50",
    };
    std::vector<char*> argv;
    argv.reserve(arg_storage.size() + 1);
    for (auto& arg : arg_storage) {
        argv.push_back(arg.data());
    }
    argv.push_back(nullptr);

    pid_t pid = -1;
    rc = ::posix_spawnp(&pid, argv.front(), &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    ::close(pipe_fds[1]);

    if (rc != 0) {
        ::close(pipe_fds[0]);
        return false;
    }

    const int flags = ::fcntl(pipe_fds[0], F_GETFL, 0);
    if (flags >= 0) {
        ::fcntl(pipe_fds[0], F_SETFL, flags | O_NONBLOCK);
    }

    child_pid_ = static_cast<int>(pid);
    pipe_fd_ = pipe_fds[0];
    return true;
}

void AudioReactor::start()
{
    if (running_.load(std::memory_order_relaxed)) {
        return;
    }
    stop_requested_.store(false, std::memory_order_relaxed);
    if (!spawnParec()) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(snapshot_mutex_);
        snapshot_ = AudioSpectrum{};
    }
    running_.store(true, std::memory_order_relaxed);
    worker_ = std::thread([this]() { workerLoop(); });
}

void AudioReactor::stop()
{
    stop_requested_.store(true, std::memory_order_relaxed);
    if (worker_.joinable()) {
        worker_.join();
    }
    if (child_pid_ > 0) {
        ::kill(child_pid_, SIGTERM);
        int status = 0;
        ::waitpid(child_pid_, &status, 0);
        child_pid_ = -1;
    }
    if (pipe_fd_ >= 0) {
        ::close(pipe_fd_);
        pipe_fd_ = -1;
    }
    running_.store(false, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(snapshot_mutex_);
    snapshot_ = AudioSpectrum{};
}

void AudioReactor::decayTick()
{
    std::lock_guard<std::mutex> lock(snapshot_mutex_);
    snapshot_.level *= 0.72f;
    snapshot_.peak = std::max(snapshot_.level, snapshot_.peak - 0.02f);
    snapshot_.left *= 0.72f;
    snapshot_.right *= 0.72f;
    for (float& band : snapshot_.bands) {
        band *= 0.72f;
    }
    for (float& sample : snapshot_.waveform) {
        sample *= 0.6f;
    }
    snapshot_.active = false;
}

void AudioReactor::workerLoop()
{
    std::array<float, kHistorySize> history{};
    std::size_t history_len = 0;
    std::array<double, 2> channel_energy{};
    std::size_t channel_frames = 0;

    std::vector<std::int16_t> pcm;
    std::array<float, kFftSize> fft_re{};
    std::array<float, kFftSize> fft_im{};

    auto last_process = std::chrono::steady_clock::now();
    auto last_data = std::chrono::steady_clock::now() - std::chrono::seconds(10);

    while (!stop_requested_.load(std::memory_order_relaxed)) {
        struct pollfd pfd {};
        pfd.fd = pipe_fd_;
        pfd.events = POLLIN;
        const int poll_rc = ::poll(&pfd, 1, 60);

        const auto now = std::chrono::steady_clock::now();

        if (poll_rc > 0 && (pfd.revents & POLLIN) != 0) {
            std::array<std::int16_t, 4096> chunk{};
            const ssize_t bytes = ::read(pipe_fd_, chunk.data(), chunk.size() * sizeof(std::int16_t));
            if (bytes > 0) {
                const std::size_t frames = static_cast<std::size_t>(bytes) /
                                           (sizeof(std::int16_t) * kChannels);
                last_data = now;
                for (std::size_t i = 0; i < frames; ++i) {
                    const float left = static_cast<float>(chunk[i * kChannels]) / 32768.0f;
                    const float right = static_cast<float>(chunk[i * kChannels + 1]) / 32768.0f;
                    channel_energy[0] += static_cast<double>(left) * left;
                    channel_energy[1] += static_cast<double>(right) * right;
                    const float mono = (left + right) * 0.5f;
                    if (history_len < kHistorySize) {
                        history[history_len++] = mono;
                    } else {
                        std::memmove(history.data(), history.data() + 1, (kHistorySize - 1) * sizeof(float));
                        history[kHistorySize - 1] = mono;
                    }
                }
                channel_frames += frames;
            } else if (bytes == 0) {
                // parec exited (no monitor or stopped)
                break;
            }
        }

        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_process).count();
        const bool data_flowing = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_data).count() < 350;
        if (!data_flowing && elapsed >= 55) {
            decayTick();
            last_process = now;
            continue;
        }
        if (elapsed < 30) {
            continue;
        }
        if (history_len < static_cast<std::size_t>(kFftSize)) {
            last_process = now;
            continue;
        }
        last_process = now;

        // Per-frame analysis is performed here.
        const float left_rms = channel_frames > 0
                                   ? static_cast<float>(std::sqrt(channel_energy[0] / static_cast<double>(channel_frames)))
                                   : 0.0f;
        const float right_rms = channel_frames > 0
                                    ? static_cast<float>(std::sqrt(channel_energy[1] / static_cast<double>(channel_frames)))
                                    : 0.0f;
        channel_energy = {0.0, 0.0};
        channel_frames = 0;

        const auto dbToLevel = [](float rms, float floor_db) {
            const float db = 20.0f * std::log10(rms + 1.0e-6f);
            return clamp01((db - floor_db) / -floor_db);
        };
        const float left_level = dbToLevel(left_rms, -50.0f);
        const float right_level = dbToLevel(right_rms, -50.0f);
        const float mono_rms = std::sqrt((left_rms * left_rms + right_rms * right_rms) * 0.5f);
        const float level = dbToLevel(mono_rms, -50.0f);

        // FFT of the latest window.
        const auto& window = hannWindow();
        for (int i = 0; i < kFftSize; ++i) {
            const float sample = history[history_len - kFftSize + static_cast<std::size_t>(i)];
            fft_re[static_cast<std::size_t>(i)] = sample * window[static_cast<std::size_t>(i)];
            fft_im[static_cast<std::size_t>(i)] = 0.0f;
        }
        fft(fft_re.data(), fft_im.data(), kFftSize);
        std::array<float, kFftBins> magnitude{};
        for (int i = 0; i < kFftBins; ++i) {
            const float re = fft_re[static_cast<std::size_t>(i)];
            const float im = fft_im[static_cast<std::size_t>(i)];
            magnitude[static_cast<std::size_t>(i)] =
                std::sqrt(re * re + im * im) * 2.0f / static_cast<float>(kFftSize);
        }

        std::array<float, kAudioBandCount> band_targets{};
        for (std::size_t b = 0; b < kAudioBandCount; ++b) {
            const int lo = bandBinLow(b);
            const int hi = std::max(lo + 1, bandBinHigh(b));
            float peak_mag = 0.0f;
            for (int k = lo; k < hi && k < kFftBins; ++k) {
                peak_mag = std::max(peak_mag, magnitude[static_cast<std::size_t>(k)]);
            }
            const float db = 20.0f * std::log10(peak_mag + 1.0e-6f);
            band_targets[b] = clamp01((db + 60.0f) / 60.0f);
        }

        // Waveform: 128 points over 1024 samples, started at a rising zero crossing.
        std::size_t start = 0;
        for (std::size_t i = 1; i < kHistorySize / 2; ++i) {
            if (history[i - 1] < 0.0f && history[i] >= 0.0f) {
                start = i;
                break;
            }
        }
        std::array<float, kAudioWaveformPoints> waveform{};
        for (std::size_t j = 0; j < kAudioWaveformPoints; ++j) {
            const std::size_t idx = start + j * 8;
            if (idx < history_len) {
                waveform[j] = std::clamp(history[idx], -1.0f, 1.0f);
            }
        }

        {
            std::lock_guard<std::mutex> lock(snapshot_mutex_);
            snapshot_.active = data_flowing;
            snapshot_.level = smoothToward(snapshot_.level, level, 0.55f, 0.10f);
            snapshot_.peak = std::max(snapshot_.level, snapshot_.peak - 0.012f);
            snapshot_.left = smoothToward(snapshot_.left, left_level, 0.55f, 0.10f);
            snapshot_.right = smoothToward(snapshot_.right, right_level, 0.55f, 0.10f);
            for (std::size_t b = 0; b < kAudioBandCount; ++b) {
                snapshot_.bands[b] = smoothToward(snapshot_.bands[b], band_targets[b], 0.60f, 0.10f);
            }
            snapshot_.waveform = waveform;
        }
    }

    std::lock_guard<std::mutex> lock(snapshot_mutex_);
    snapshot_.active = false;
    running_.store(false, std::memory_order_relaxed);
}

}  // namespace otr
