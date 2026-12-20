/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "device/plasma_screensaver.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace otr {
namespace {

constexpr int kScreenWidth = 320;
constexpr int kScreenHeight = 170;

struct ScreenRgb {
    int r{0};
    int g{0};
    int b{0};
};

std::uint16_t to_rgb565(const ScreenRgb& color) {
    return static_cast<std::uint16_t>(
        ((color.r & 0xF8) << 8) | ((color.g & 0xFC) << 3) | (color.b >> 3));
}

}  // namespace

void draw_plasma(std::uint16_t* pixels, float seconds) {
    constexpr int kMask = 1023;
    const auto& sin_lut = []() -> const std::array<int, 1024>& {
        static const std::array<int, 1024> table = []() {
            std::array<int, 1024> values{};
            constexpr float kPi = 3.14159265358979323846f;
            for (int i = 0; i < 1024; ++i) {
                values[static_cast<std::size_t>(i)] =
                    static_cast<int>(std::lround(std::sin((static_cast<float>(i) / 1024.0f) *
                                                           2.0f * kPi) * 1024.0f));
            }
            return values;
        }();
        return table;
    }();

    const auto& palette = []() -> const std::array<std::uint16_t, 256>& {
        struct ColorStop {
            float position;
            ScreenRgb color;
        };
        static const std::array<ColorStop, 10> stops{{
            {0.00f, {8, 4, 30}},
            {0.14f, {35, 16, 92}},
            {0.27f, {105, 22, 135}},
            {0.39f, {190, 38, 120}},
            {0.51f, {250, 92, 65}},
            {0.62f, {255, 180, 80}},
            {0.73f, {240, 245, 155}},
            {0.83f, {95, 220, 185}},
            {0.92f, {25, 115, 195}},
            {1.00f, {8, 4, 30}},
        }};
        static const std::array<std::uint16_t, 256> table = [&]() {
            std::array<std::uint16_t, 256> values{};
            for (int i = 0; i < 256; ++i) {
                const float t = static_cast<float>(i) / 256.0f;
                std::size_t segment = 0;
                while (segment + 2 < stops.size() &&
                       t >= stops[segment + 1].position) {
                    ++segment;
                }
                const auto& a = stops[segment];
                const auto& b = stops[segment + 1];
                const float span = std::max(0.0001f, b.position - a.position);
                const float local = std::clamp((t - a.position) / span, 0.0f, 1.0f);
                const ScreenRgb color{
                    static_cast<int>(static_cast<float>(a.color.r) +
                                     (static_cast<float>(b.color.r) - a.color.r) * local + 0.5f),
                    static_cast<int>(static_cast<float>(a.color.g) +
                                     (static_cast<float>(b.color.g) - a.color.g) * local + 0.5f),
                    static_cast<int>(static_cast<float>(a.color.b) +
                                     (static_cast<float>(b.color.b) - a.color.b) * local + 0.5f),
                };
                values[static_cast<std::size_t>(i)] = to_rgb565(color);
            }
            return values;
        }();
        return table;
    }();

    static const std::vector<std::uint16_t> radial_phase = []() {
        std::vector<std::uint16_t> values(
            static_cast<std::size_t>(kScreenWidth) * static_cast<std::size_t>(kScreenHeight));
        const float cx = static_cast<float>(kScreenWidth - 1) * 0.5f;
        const float cy = static_cast<float>(kScreenHeight - 1) * 0.5f;
        for (int y = 0; y < kScreenHeight; ++y) {
            for (int x = 0; x < kScreenWidth; ++x) {
                const float dx = static_cast<float>(x) - cx;
                const float dy = (static_cast<float>(y) - cy) * 1.15f;
                const float distance = std::sqrt(dx * dx + dy * dy);
                values[static_cast<std::size_t>(y * kScreenWidth + x)] =
                    static_cast<std::uint16_t>(static_cast<int>(distance * 5.0f) & kMask);
            }
        }
        return values;
    }();

    const int phase_x = static_cast<int>(seconds * 40.0f) & kMask;
    const int phase_y = static_cast<int>(-seconds * 55.0f) & kMask;
    const int phase_diag = static_cast<int>(seconds * 30.0f) & kMask;
    const int phase_radial = static_cast<int>(-seconds * 50.0f) & kMask;
    const int palette_shift = static_cast<int>(seconds * 4.0f) & 255;

    std::array<int, kScreenWidth> wave_x{};
    for (int x = 0; x < kScreenWidth; ++x) {
        wave_x[static_cast<std::size_t>(x)] =
            sin_lut[static_cast<std::size_t>((x * 7 + phase_x) & kMask)];
    }
    std::array<int, kScreenHeight> wave_y{};
    for (int y = 0; y < kScreenHeight; ++y) {
        wave_y[static_cast<std::size_t>(y)] =
            sin_lut[static_cast<std::size_t>((y * 10 + phase_y) & kMask)];
    }
    constexpr int kDiagCount = kScreenWidth + kScreenHeight - 1;
    std::array<int, kDiagCount> wave_diag{};
    for (int d = 0; d < kDiagCount; ++d) {
        wave_diag[static_cast<std::size_t>(d)] =
            sin_lut[static_cast<std::size_t>((d * 4 + phase_diag) & kMask)];
    }

    for (int y = 0; y < kScreenHeight; ++y) {
        const int wy = wave_y[static_cast<std::size_t>(y)];
        for (int x = 0; x < kScreenWidth; ++x) {
            const int radial = sin_lut[static_cast<std::size_t>(
                (static_cast<int>(radial_phase[static_cast<std::size_t>(y * kScreenWidth + x)]) +
                 phase_radial) &
                kMask)];
            const int value = wave_x[static_cast<std::size_t>(x)] + wy +
                              wave_diag[static_cast<std::size_t>(x + y)] + radial;
            int index = (value + 4096) >> 5;
            index = std::clamp(index, 0, 255);
            index = (index + palette_shift) & 255;
            pixels[static_cast<std::size_t>(y * kScreenWidth + x)] =
                palette[static_cast<std::size_t>(index)];
        }
    }
}

}  // namespace otr
