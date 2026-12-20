#include "device/otr_device_screen.hpp"

#include "device/plasma_screensaver.hpp"
#include "ui/device_keys.hpp"

#include <lvgl.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <utility>

namespace otr {
namespace {

constexpr int kScreenWidth = 320;
constexpr int kScreenHeight = 170;
constexpr int kHeaderHeight = 28;
constexpr int kListX = 8;
constexpr int kListY = 36;
constexpr int kListWidth = 304;
constexpr int kRowHeight = 17;
constexpr int kRowGap = 5;
constexpr int kVolumeOverlayWidth = 150;
constexpr int kVolumeOverlayHeight = 28;
constexpr int kVolumeMax = 100;
constexpr int kSettingsPanelWidth = 214;
constexpr int kSettingsPanelHeight = 160;
constexpr int kRadioViewWidth = 320;
constexpr int kRadioViewHeight = 142;
constexpr int kSearchPanelWidth = 288;
constexpr int kSearchPanelHeight = 116;
constexpr int kSearchResultsPanelWidth = 304;
constexpr int kSearchResultsPanelHeight = 140;
constexpr int kSearchRowHeight = 15;
constexpr int kSearchRowGap = 2;
constexpr int kSearchMaxQueryLength = 80;

struct ThemeColors {
    std::uint32_t background;
    std::uint32_t header;
    std::uint32_t accent;
    std::uint32_t panel;
    std::uint32_t panel_border;
    std::uint32_t text;
    std::uint32_t subdued;
    std::uint32_t row;
    std::uint32_t row_active;
    std::uint32_t overlay;
    std::uint32_t dial;
    std::uint32_t knob;
    std::uint32_t bar_main;
    std::uint32_t bar_indicator;
};

struct ThemeInfo {
    const char* name;
    ThemeColors colors;
};

lv_color_t colorFromHex(std::uint32_t value)
{
    return lv_color_hex(value);
}

const ThemeInfo& themeInfo(OtrDeviceScreen::ThemePreset theme)
{
    static constexpr std::array<ThemeInfo, 6> themes{{
        {"Console", {0x18110d, 0x4b2d1f, 0xd8a24a, 0x241813, 0x6a472b, 0xf4e7cf, 0xc0a17c, 0x2a1d17,
                      0x4d3626, 0x221711, 0x3a2a1f, 0x9b6a3b, 0x3a2a1f, 0xd8a24a}},
        {"Classic", {0x101418, 0x184b78, 0x8fe3ff, 0x0f1c26, 0x3a6f98, 0xffffff, 0x9fa7b2, 0x14181d,
                      0x245a7a, 0x0f1c26, 0x203040, 0x173042, 0x203040, 0x8fe3ff}},
        {"Amber", {0x1c1208, 0x7c4a12, 0xffc24d, 0x2e1d0f, 0x8c5b1c, 0xfff5df, 0xd0b38a, 0x2b1a10,
                    0x6a4416, 0x2a1a0d, 0x4a3420, 0x7d4a12, 0x4a3420, 0xffc24d}},
        {"Forest", {0x0f160f, 0x2e6a39, 0xa8e6a2, 0x16241a, 0x3d7a49, 0xf6fff4, 0xa9b9ab, 0x151d16,
                     0x245a2e, 0x132119, 0x274031, 0x2a6a38, 0x274031, 0xa8e6a2}},
        {"Indigo", {0x121420, 0x4d59a8, 0xb9bfff, 0x1a1f32, 0x6268b6, 0xf5f7ff, 0xb4bacd, 0x171c29,
                     0x36457f, 0x171d2f, 0x24314d, 0x4d59a8, 0x24314d, 0xb9bfff}},
        {"Rose", {0x1c1015, 0x8a3d57, 0xffbfd4, 0x27131b, 0xa05573, 0xfff2f6, 0xc7a2ae, 0x25161b,
                   0x6d2d47, 0x25131a, 0x432131, 0x8a3d57, 0x432131, 0xffbfd4}},
    }};

    return themes.at(static_cast<std::size_t>(theme));
}

struct ScreenRgb {
    int r = 0;
    int g = 0;
    int b = 0;
};

ScreenRgb rgbFromHex(std::uint32_t hex)
{
    return {static_cast<int>((hex >> 16) & 0xFF), static_cast<int>((hex >> 8) & 0xFF),
            static_cast<int>(hex & 0xFF)};
}

ScreenRgb scaleRgb(const ScreenRgb& color, float factor)
{
    const auto clamp_channel = [](float value) {
        return static_cast<int>(std::clamp(value, 0.0f, 255.0f) + 0.5f);
    };
    return {clamp_channel(static_cast<float>(color.r) * factor),
            clamp_channel(static_cast<float>(color.g) * factor),
            clamp_channel(static_cast<float>(color.b) * factor)};
}

std::uint16_t toRgb565(const ScreenRgb& color)
{
    return static_cast<std::uint16_t>(((color.r & 0xF8) << 8) | ((color.g & 0xFC) << 3) | (color.b >> 3));
}

std::uint16_t scaledColor565(const ScreenRgb& color, float factor)
{
    return toRgb565(scaleRgb(color, factor));
}

float hash01(int seed)
{
    const float value = std::sin(static_cast<float>(seed) * 12.9898f + 78.233f) * 43758.5453f;
    return value - std::floor(value);
}

float triangleWave(float value)
{
    float wrapped = std::fmod(value, 2.0f);
    if (wrapped < 0.0f) {
        wrapped += 2.0f;
    }
    return wrapped < 1.0f ? wrapped : 2.0f - wrapped;
}

void putPixel(std::uint16_t* pixels, int x, int y, std::uint16_t color)
{
    if (static_cast<unsigned int>(x) < static_cast<unsigned int>(kScreenWidth) &&
        static_cast<unsigned int>(y) < static_cast<unsigned int>(kScreenHeight)) {
        pixels[y * kScreenWidth + x] = color;
    }
}

void drawLine(std::uint16_t* pixels, int x0, int y0, int x1, int y1, std::uint16_t color)
{
    const int dx = std::abs(x1 - x0);
    const int dy = -std::abs(y1 - y0);
    const int sx = x0 < x1 ? 1 : -1;
    const int sy = y0 < y1 ? 1 : -1;
    int error = dx + dy;

    while (true) {
        putPixel(pixels, x0, y0, color);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        const int e2 = 2 * error;
        if (e2 >= dy) {
            error += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            error += dx;
            y0 += sy;
        }
    }
}

void drawFilledRect(std::uint16_t* pixels, int x, int y, int w, int h, std::uint16_t color)
{
    for (int yy = y; yy < y + h; ++yy) {
        for (int xx = x; xx < x + w; ++xx) {
            putPixel(pixels, xx, yy, color);
        }
    }
}

void drawEllipseOutline(std::uint16_t* pixels, int cx, int cy, int rx, int ry, std::uint16_t color)
{
    const float pi = 3.14159265f;
    const int steps = std::max(64, static_cast<int>(static_cast<float>(std::max(rx, ry)) * 6.0f));
    for (int i = 0; i < steps; ++i) {
        const float angle = (static_cast<float>(i) / static_cast<float>(steps)) * 2.0f * pi;
        const int x = cx + static_cast<int>(std::cos(angle) * static_cast<float>(rx));
        const int y = cy + static_cast<int>(std::sin(angle) * static_cast<float>(ry));
        putPixel(pixels, x, y, color);
    }
}

void fillScreen(std::uint16_t* pixels, std::uint16_t color)
{
    std::fill(pixels, pixels + kScreenWidth * kScreenHeight, color);
}

void drawScreensaverScope(std::uint16_t* pixels, const ThemeColors& theme, float seconds,
                          const AudioSpectrum& audio)
{
    const ScreenRgb bg = rgbFromHex(theme.background);
    const ScreenRgb accent = rgbFromHex(theme.accent);
    const ScreenRgb text = rgbFromHex(theme.text);
    const ScreenRgb subdued = rgbFromHex(theme.subdued);
    fillScreen(pixels, toRgb565(bg));

    const std::uint16_t grid_color = scaledColor565(subdued, 0.18f);
    for (int y = 20; y < kScreenHeight; y += 20) {
        drawLine(pixels, 0, y, kScreenWidth - 1, y, grid_color);
    }
    for (int x = 40; x < kScreenWidth; x += 40) {
        drawLine(pixels, x, 0, x, kScreenHeight - 1, grid_color);
    }
    drawLine(pixels, 0, kScreenHeight / 2, kScreenWidth - 1, kScreenHeight / 2,
             scaledColor565(subdued, 0.45f));

    const bool live = audio.active && audio.level > 0.02f;
    if (live) {
        const std::uint16_t main_color = toRgb565(accent);
        const std::uint16_t glow_color = scaledColor565(accent, 0.30f);
        const float half = static_cast<float>(kScreenHeight) * 0.5f;
        const float amplitude = static_cast<float>(kScreenHeight) * 0.42f;
        int prev_y = kScreenHeight / 2;
        for (int x = 0; x < kScreenWidth; ++x) {
            const float t = static_cast<float>(x) / static_cast<float>(kScreenWidth - 1);
            const float ft = t * static_cast<float>(kAudioWaveformPoints - 1);
            const std::size_t i0 = static_cast<std::size_t>(ft);
            const std::size_t i1 = std::min(i0 + 1, kAudioWaveformPoints - 1);
            const float frac = ft - static_cast<float>(i0);
            const float sample = audio.waveform[i0] * (1.0f - frac) + audio.waveform[i1] * frac;
            const int y = std::clamp(static_cast<int>(std::lround(half - sample * amplitude)), 1, kScreenHeight - 2);
            if (x > 0) {
                drawLine(pixels, x - 1, prev_y, x, y, main_color);
                drawLine(pixels, x - 1, prev_y - 1, x, y - 1, glow_color);
                drawLine(pixels, x - 1, prev_y + 1, x, y + 1, glow_color);
            } else {
                putPixel(pixels, x, y, main_color);
                putPixel(pixels, x, y - 1, glow_color);
                putPixel(pixels, x, y + 1, glow_color);
            }
            prev_y = y;
        }
    } else {
    struct WaveLayer {
        float amplitude;
        float cycles;
        float speed;
        float phase;
        ScreenRgb color;
    };
    const std::array<WaveLayer, 3> layers{{
        {68.0f, 1.25f, 1.7f, 0.0f, accent},
        {44.0f, 2.1f, -2.2f, 1.3f, text},
        {26.0f, 3.1f, 2.8f, 2.6f, subdued},
    }};

    const float pi = 3.14159265f;
    for (const WaveLayer& layer : layers) {
        const std::uint16_t main_color = toRgb565(layer.color);
        const std::uint16_t glow_color = scaledColor565(layer.color, 0.28f);
        int prev_y = kScreenHeight / 2;
        for (int x = 0; x < kScreenWidth; ++x) {
            const float t = static_cast<float>(x) / static_cast<float>(kScreenWidth - 1);
            const float modulation =
                0.72f + 0.28f * std::sin(seconds * 0.8f + t * 6.0f + layer.phase);
            const float primary = std::sin(t * 2.0f * pi * layer.cycles + seconds * layer.speed + layer.phase);
            const float secondary =
                std::sin(t * 2.0f * pi * layer.cycles * 0.5f - seconds * layer.speed * 0.6f);
            const float y_value = static_cast<float>(kScreenHeight / 2) +
                                  primary * layer.amplitude * modulation +
                                  secondary * layer.amplitude * 0.16f;
            const int y = std::clamp(static_cast<int>(std::lround(y_value)), 1, kScreenHeight - 2);
            if (x > 0) {
                drawLine(pixels, x - 1, prev_y, x, y, main_color);
                drawLine(pixels, x - 1, prev_y - 1, x, y - 1, glow_color);
                drawLine(pixels, x - 1, prev_y + 1, x, y + 1, glow_color);
            } else {
                putPixel(pixels, x, y, main_color);
                putPixel(pixels, x, y - 1, glow_color);
                putPixel(pixels, x, y + 1, glow_color);
            }
            prev_y = y;
        }
    }
    }

    const int sweep_x = static_cast<int>(std::fmod(seconds * 78.0f, static_cast<float>(kScreenWidth)));
    drawLine(pixels, sweep_x, 0, sweep_x, kScreenHeight - 1, scaledColor565(accent, 0.18f));
    if (sweep_x + 1 < kScreenWidth) {
        drawLine(pixels, sweep_x + 1, 0, sweep_x + 1, kScreenHeight - 1, scaledColor565(accent, 0.09f));
    }
}

void drawScreensaverRain(std::uint16_t* pixels, const ThemeColors& theme, float seconds,
                         const AudioSpectrum& audio)
{
    const ScreenRgb bg = rgbFromHex(theme.background);
    const ScreenRgb accent = rgbFromHex(theme.accent);
    const ScreenRgb text = rgbFromHex(theme.text);
    fillScreen(pixels, toRgb565(bg));

    const float boost = audio.active ? audio.level : 0.0f;
    const float speed_scale = 1.0f + boost * 1.4f;
    constexpr int kColumns = 32;
    for (int column = 0; column < kColumns; ++column) {
        const float h1 = hash01(column * 13 + 1);
        const float h2 = hash01(column * 7 + 3);
        const float h3 = hash01(column * 5 + 5);
        const int x = column * 10 + static_cast<int>(h1 * 5.0f);
        const int width = h1 > 0.55f ? 2 : 1;
        const float speed = 22.0f + h2 * 52.0f;
        const float trail_length = 12.0f + h1 * 32.0f;
        const float range = static_cast<float>(kScreenHeight) + trail_length;
        const float head_y = std::fmod(seconds * speed * speed_scale + h3 * range, range) - trail_length;
        const int trail_pixels = static_cast<int>(trail_length);

        for (int step = 0; step < trail_pixels; ++step) {
            const int y = static_cast<int>(head_y) - step;
            if (y < 0 || y >= kScreenHeight) {
                continue;
            }
            const float ratio = 1.0f - (static_cast<float>(step) / trail_length);
            ScreenRgb color;
            if (step == 0) {
                color = scaleRgb(text, 0.95f);
            } else if (step < 3) {
                color = scaleRgb(accent, 0.8f);
            } else {
                color = scaleRgb(accent, 0.08f + ratio * ratio * 0.7f);
            }
            const std::uint16_t color565 = toRgb565(color);
            putPixel(pixels, x, y, color565);
            if (width > 1) {
                putPixel(pixels, x + 1, y, color565);
            }
        }
    }
}

void drawScreensaverOrbit(std::uint16_t* pixels, const ThemeColors& theme, float seconds,
                          const AudioSpectrum& audio)
{
    const ScreenRgb bg = rgbFromHex(theme.background);
    const ScreenRgb accent = rgbFromHex(theme.accent);
    const ScreenRgb text = rgbFromHex(theme.text);
    const ScreenRgb subdued = rgbFromHex(theme.subdued);
    fillScreen(pixels, toRgb565(bg));

    const float boost = audio.active ? audio.level : 0.0f;
    const float speed_scale = 1.0f + boost * 0.9f;
    const int cx = kScreenWidth / 2;
    const int cy = kScreenHeight / 2;
    const std::uint16_t ring_color = scaledColor565(subdued, 0.30f);
    drawEllipseOutline(pixels, cx, cy, 48, 25, ring_color);
    drawEllipseOutline(pixels, cx, cy, 95, 49, ring_color);
    drawEllipseOutline(pixels, cx, cy, 143, 74, ring_color);

    for (int i = 0; i < 32; ++i) {
        const int x = static_cast<int>(hash01(i * 3 + 11) * static_cast<float>(kScreenWidth));
        const int y = static_cast<int>(hash01(i * 3 + 12) * static_cast<float>(kScreenHeight));
        const float twinkle =
            0.20f + 0.80f * (0.5f + 0.5f * std::sin(seconds * (0.7f + hash01(i * 3 + 13) * 1.8f) + i));
        putPixel(pixels, x, y, scaledColor565(i % 3 == 0 ? text : subdued, 0.18f + twinkle * 0.6f));
    }

    for (int i = 0; i < 18; ++i) {
        const float h1 = hash01(i * 17 + 101);
        const float h2 = hash01(i * 17 + 102);
        const float h3 = hash01(i * 17 + 103);
        const float rx = 34.0f + h1 * 118.0f;
        const float ry = 12.0f + h2 * 68.0f;
        const float direction = (i % 2 == 0) ? 1.0f : -1.0f;
        const float speed = direction * (0.35f + h3 * 0.9f);
        const float angle = seconds * speed * speed_scale + h2 * 6.2831853f;
        const ScreenRgb base = (i % 4 == 0) ? text : accent;

        for (int trail = 0; trail < 9; ++trail) {
            const float trail_angle = angle - direction * 0.045f * static_cast<float>(trail);
            const int x = cx + static_cast<int>(std::cos(trail_angle) * rx);
            const int y = cy + static_cast<int>(std::sin(trail_angle) * ry);
            const float fade = 1.0f - static_cast<float>(trail) / 9.0f;
            const std::uint16_t color = scaledColor565(base, 0.12f + fade * fade * 0.88f);
            if (trail == 0) {
                drawFilledRect(pixels, x - 1, y - 1, 3, 3, color);
            } else if (trail < 3) {
                drawFilledRect(pixels, x, y, 2, 2, color);
            } else {
                putPixel(pixels, x, y, color);
            }
        }
    }

    const int pulse = 4 + static_cast<int>(2.0f * (0.5f + 0.5f * std::sin(seconds * 2.2f))) +
                      static_cast<int>(boost * 6.0f);
    drawFilledRect(pixels, cx - pulse / 2, cy - pulse / 2, pulse, pulse, scaledColor565(text, 0.8f));
}

void drawScreensaverPulse(std::uint16_t* pixels, const ThemeColors& theme, float seconds,
                          const AudioSpectrum& audio)
{
    const ScreenRgb bg = rgbFromHex(theme.background);
    const ScreenRgb accent = rgbFromHex(theme.accent);
    const ScreenRgb text = rgbFromHex(theme.text);
    const ScreenRgb subdued = rgbFromHex(theme.subdued);
    fillScreen(pixels, toRgb565(bg));

    const float boost = audio.active ? audio.level : 0.0f;
    const float speed_scale = 1.0f + boost * 0.9f;
    const std::uint16_t grid_color = scaledColor565(subdued, 0.14f);
    for (int y = 34; y < kScreenHeight; y += 34) {
        drawLine(pixels, 0, y, kScreenWidth - 1, y, grid_color);
    }
    for (int x = 40; x < kScreenWidth; x += 40) {
        drawLine(pixels, x, 0, x, kScreenHeight - 1, grid_color);
    }

    for (int i = 0; i < 6; ++i) {
        const float h1 = hash01(i * 31 + 201);
        const float h2 = hash01(i * 31 + 202);
        const float h3 = hash01(i * 31 + 203);
        const float speed_x = (35.0f + h1 * 45.0f) * speed_scale;
        const float speed_y = (28.0f + h2 * 42.0f) * speed_scale;
        const float offset_x = h3;
        const float offset_y = hash01(i * 31 + 204);
        const ScreenRgb base = (i % 3 == 0) ? text : accent;

        for (int trail = 12; trail >= 0; --trail) {
            const float t = seconds - static_cast<float>(trail) * 0.028f;
            const float x_norm = triangleWave(t * speed_x / static_cast<float>(kScreenWidth - 8) + offset_x);
            const float y_norm = triangleWave(t * speed_y / static_cast<float>(kScreenHeight - 8) + offset_y);
            const int x = 4 + static_cast<int>(x_norm * static_cast<float>(kScreenWidth - 8));
            const int y = 4 + static_cast<int>(y_norm * static_cast<float>(kScreenHeight - 8));
            const float fade = 1.0f - static_cast<float>(trail) / 13.0f;
            const std::uint16_t color = scaledColor565(base, 0.10f + fade * fade * 0.9f);
            const int size = (trail == 0 ? 4 : (trail < 3 ? 3 : 2)) + static_cast<int>(boost * 2.5f);
            drawFilledRect(pixels, x - size / 2, y - size / 2, size, size, color);
        }
    }
}

void drawScreensaverCrt(std::uint16_t* pixels, const ThemeColors& theme, float seconds)
{
    const ScreenRgb bg = rgbFromHex(theme.background);
    const ScreenRgb accent = rgbFromHex(theme.accent);
    const ScreenRgb text = rgbFromHex(theme.text);
    const ScreenRgb subdued = rgbFromHex(theme.subdued);
    fillScreen(pixels, toRgb565(bg));

    const std::uint16_t scanline = scaledColor565(subdued, 0.16f);
    for (int y = 0; y < kScreenHeight; y += 4) {
        drawLine(pixels, 0, y, kScreenWidth - 1, y, scanline);
    }

    const int cx = kScreenWidth / 2;
    const int cy = kScreenHeight / 2;
    const std::uint16_t frame_color = scaledColor565(accent, 0.42f);
    drawLine(pixels, 2, 2, kScreenWidth - 3, 2, frame_color);
    drawLine(pixels, 2, kScreenHeight - 3, kScreenWidth - 3, kScreenHeight - 3, frame_color);
    drawLine(pixels, 2, 2, 2, kScreenHeight - 3, frame_color);
    drawLine(pixels, kScreenWidth - 3, 2, kScreenWidth - 3, kScreenHeight - 3, frame_color);

    const std::uint16_t grid_color = scaledColor565(subdued, 0.38f);
    drawLine(pixels, cx, 2, cx, kScreenHeight - 3, grid_color);
    drawLine(pixels, 2, cy, kScreenWidth - 3, cy, grid_color);
    drawEllipseOutline(pixels, cx, cy, 22, 12, grid_color);
    drawEllipseOutline(pixels, cx, cy, 46, 24, grid_color);
    drawEllipseOutline(pixels, cx, cy, 72, 37, grid_color);

    const float sweep_angle = seconds * 1.15f;
    for (int tail = 3; tail >= 0; --tail) {
        const float angle = sweep_angle - static_cast<float>(tail) * 0.075f;
        const int end_x = cx + static_cast<int>(std::cos(angle) * 220.0f);
        const int end_y = cy + static_cast<int>(std::sin(angle) * 220.0f);
        drawLine(pixels, cx, cy, end_x, end_y, scaledColor565(accent, 0.72f - static_cast<float>(tail) * 0.16f));
    }

    for (int i = 0; i < 5; ++i) {
        const float blip_angle = static_cast<float>(i) * 1.37f + 0.4f;
        const int blip_x = cx + static_cast<int>(std::cos(blip_angle) * (18.0f + static_cast<float>(i) * 11.0f));
        const int blip_y = cy + static_cast<int>(std::sin(blip_angle) * (10.0f + static_cast<float>(i) * 6.0f));
        const float pulse = 0.45f + 0.55f * (0.5f + 0.5f * std::sin(seconds * 3.0f + static_cast<float>(i)));
        drawFilledRect(pixels, blip_x - 1, blip_y - 1, 3, 3, scaledColor565(text, 0.35f + pulse * 0.65f));
    }

    const int scan_y = static_cast<int>(std::fmod(seconds * 42.0f, static_cast<float>(kScreenHeight)));
    drawLine(pixels, 0, scan_y, kScreenWidth - 1, scan_y, scaledColor565(text, 0.65f));
    if (scan_y > 0) {
        drawLine(pixels, 0, scan_y - 1, kScreenWidth - 1, scan_y - 1, scaledColor565(accent, 0.22f));
    }
    if (scan_y + 1 < kScreenHeight) {
        drawLine(pixels, 0, scan_y + 1, kScreenWidth - 1, scan_y + 1, scaledColor565(accent, 0.16f));
    }
}

ScreenRgb mixRgb(const ScreenRgb& a, const ScreenRgb& b, float t)
{
    const float clamped = std::clamp(t, 0.0f, 1.0f);
    return {
        static_cast<int>(static_cast<float>(a.r) + (static_cast<float>(b.r) - a.r) * clamped + 0.5f),
        static_cast<int>(static_cast<float>(a.g) + (static_cast<float>(b.g) - a.g) * clamped + 0.5f),
        static_cast<int>(static_cast<float>(a.b) + (static_cast<float>(b.b) - a.b) * clamped + 0.5f),
    };
}

void drawFilledCircleSS(std::uint16_t* pixels, int cx, int cy, int radius, std::uint16_t color)
{
    for (int dy = -radius; dy <= radius; ++dy) {
        const int span = static_cast<int>(std::sqrt(static_cast<float>(radius * radius - dy * dy)) + 0.5f);
        drawLine(pixels, cx - span, cy + dy, cx + span, cy + dy, color);
    }
}

void drawScreensaverSpectrum(std::uint16_t* pixels,
                             const ThemeColors& theme,
                             const AudioSpectrum& audio,
                             std::array<float, kAudioBandCount>& peak_hold)
{
    const ScreenRgb bg = rgbFromHex(theme.background);
    const ScreenRgb accent = rgbFromHex(theme.accent);
    const ScreenRgb text = rgbFromHex(theme.text);
    const ScreenRgb subdued = rgbFromHex(theme.subdued);
    fillScreen(pixels, toRgb565(bg));

    const std::uint16_t grid_color = scaledColor565(subdued, 0.12f);
    for (int y = 40; y < kScreenHeight - 10; y += 30) {
        drawLine(pixels, 6, y, kScreenWidth - 7, y, grid_color);
    }
    drawLine(pixels, 6, kScreenHeight - 8, kScreenWidth - 7, kScreenHeight - 8,
             scaledColor565(subdued, 0.35f));

    constexpr int kBarCount = static_cast<int>(kAudioBandCount);
    constexpr int kBarWidth = 14;
    constexpr int kBarGap = 4;
    const int total_width = kBarCount * kBarWidth + (kBarCount - 1) * kBarGap;
    const int start_x = (kScreenWidth - total_width) / 2;
    const int baseline = kScreenHeight - 8;
    constexpr int kSegmentHeight = 4;
    constexpr int kSegmentPitch = 6;
    constexpr int kMaxHeight = 132;
    constexpr int kSegmentCount = kMaxHeight / kSegmentPitch;

    for (int i = 0; i < kBarCount; ++i) {
        const float value = std::clamp(audio.bands[static_cast<std::size_t>(i)], 0.0f, 1.0f);
        float peak = peak_hold[static_cast<std::size_t>(i)];
        peak = std::max(value, peak - 0.0045f);
        peak_hold[static_cast<std::size_t>(i)] = peak;

        const int x = start_x + i * (kBarWidth + kBarGap);
        const int lit = std::clamp(static_cast<int>(std::lround(value * static_cast<float>(kSegmentCount))),
                                   0, kSegmentCount);

        for (int s = 0; s < kSegmentCount; ++s) {
            const int y = baseline - (s + 1) * kSegmentPitch;
            const bool on = s < lit;
            ScreenRgb color;
            if (on) {
                const float t = static_cast<float>(s) / static_cast<float>(kSegmentCount - 1);
                if (t < 0.70f) {
                    color = mixRgb(scaleRgb(accent, 0.72f), accent, t / 0.70f);
                } else {
                    color = mixRgb(accent, text, (t - 0.70f) / 0.30f);
                }
            } else {
                color = scaleRgb(accent, 0.10f);
            }
            drawFilledRect(pixels, x, y, kBarWidth, kSegmentHeight, toRgb565(color));
        }

        if (peak > 0.02f) {
            const int peak_y = static_cast<int>(std::lround(
                static_cast<float>(baseline) - peak * static_cast<float>(kMaxHeight))) - 2;
            drawFilledRect(pixels, x, std::clamp(peak_y, 1, kScreenHeight - 3), kBarWidth, 2,
                           toRgb565(text));
        }
    }
}

void drawVuMeter(std::uint16_t* pixels,
                 int panel_x, int panel_y, int panel_w, int panel_h,
                 int cx, int cy, int radius,
                 float level, float peak,
                 const ScreenRgb& face, const ScreenRgb& border, const ScreenRgb& tick,
                 const ScreenRgb& needle, const ScreenRgb& hub)
{
    drawFilledRect(pixels, panel_x, panel_y, panel_w, panel_h, toRgb565(scaleRgb(face, 0.72f)));
    const std::uint16_t border_c = scaledColor565(border, 0.95f);
    drawLine(pixels, panel_x, panel_y, panel_x + panel_w - 1, panel_y, border_c);
    drawLine(pixels, panel_x, panel_y + panel_h - 1, panel_x + panel_w - 1, panel_y + panel_h - 1, border_c);
    drawLine(pixels, panel_x, panel_y, panel_x, panel_y + panel_h - 1, border_c);
    drawLine(pixels, panel_x + panel_w - 1, panel_y, panel_x + panel_w - 1, panel_y + panel_h - 1, border_c);

    const float deg2rad = 3.14159265f / 180.0f;

    // Scale arc from 135 deg (left) to 45 deg (right).
    const std::uint16_t arc_color = scaledColor565(tick, 0.55f);
    int prev_x = 0;
    int prev_y = 0;
    for (int i = 0; i <= 90; ++i) {
        const float a = (135.0f - static_cast<float>(i)) * deg2rad;
        const int x = cx + static_cast<int>(std::lround(std::cos(a) * static_cast<float>(radius)));
        const int y = cy - static_cast<int>(std::lround(std::sin(a) * static_cast<float>(radius)));
        if (i > 0) {
            drawLine(pixels, prev_x, prev_y, x, y, arc_color);
        }
        prev_x = x;
        prev_y = y;
    }

    // Ticks every 5 degrees; every third is major.
    for (int i = 0; i <= 18; ++i) {
        const float a = (135.0f - static_cast<float>(i) * 5.0f) * deg2rad;
        const bool major = (i % 3) == 0;
        const int inner = radius - (major ? 14 : 8);
        const int x0 = cx + static_cast<int>(std::lround(std::cos(a) * static_cast<float>(radius)));
        const int y0 = cy - static_cast<int>(std::lround(std::sin(a) * static_cast<float>(radius)));
        const int x1 = cx + static_cast<int>(std::lround(std::cos(a) * static_cast<float>(inner)));
        const int y1 = cy - static_cast<int>(std::lround(std::sin(a) * static_cast<float>(inner)));
        drawLine(pixels, x0, y0, x1, y1, scaledColor565(tick, major ? 0.9f : 0.55f));
    }

    // Needle.
    const float lvl = std::clamp(level, 0.0f, 1.0f);
    const float na = (135.0f - lvl * 90.0f) * deg2rad;
    const int nx = cx + static_cast<int>(std::lround(std::cos(na) * static_cast<float>(radius - 4)));
    const int ny = cy - static_cast<int>(std::lround(std::sin(na) * static_cast<float>(radius - 4)));
    drawLine(pixels, cx, cy, nx, ny, scaledColor565(needle, 0.32f));
    drawLine(pixels, cx, cy - 1, nx, ny - 1, scaledColor565(needle, 0.65f));
    drawLine(pixels, cx, cy, nx, ny, scaledColor565(needle, 0.95f));
    drawLine(pixels, cx, cy + 1, nx, ny + 1, scaledColor565(needle, 0.55f));
    const int tx = cx - static_cast<int>(std::lround(std::cos(na) * 10.0f));
    const int ty = cy + static_cast<int>(std::lround(std::sin(na) * 10.0f));
    drawLine(pixels, cx, cy, tx, ty, scaledColor565(needle, 0.6f));

    // Peak dot.
    if (peak > 0.02f) {
        const float pa = (135.0f - std::clamp(peak, 0.0f, 1.0f) * 90.0f) * deg2rad;
        const int px = cx + static_cast<int>(std::lround(std::cos(pa) * static_cast<float>(radius - 20)));
        const int py = cy - static_cast<int>(std::lround(std::sin(pa) * static_cast<float>(radius - 20)));
        drawFilledCircleSS(pixels, px, py, 2, scaledColor565(tick, 0.95f));
    }

    // Hub.
    drawFilledCircleSS(pixels, cx, cy, 7, scaledColor565(hub, 0.9f));
    drawFilledCircleSS(pixels, cx, cy, 3, scaledColor565(tick, 0.9f));
}

void drawScreensaverVu(std::uint16_t* pixels, const ThemeColors& theme, const AudioSpectrum& audio)
{
    const ScreenRgb bg = rgbFromHex(theme.background);
    fillScreen(pixels, toRgb565(bg));
    const ScreenRgb face = rgbFromHex(theme.dial);
    const ScreenRgb border = rgbFromHex(theme.panel_border);
    const ScreenRgb tick = rgbFromHex(theme.text);
    const ScreenRgb needle = rgbFromHex(theme.bar_indicator);
    const ScreenRgb hub = rgbFromHex(theme.knob);

    const float left = std::clamp(audio.left, 0.0f, 1.0f);
    const float right = std::clamp(audio.right, 0.0f, 1.0f);
    const float peak = std::clamp(audio.peak, 0.0f, 1.0f);

    drawVuMeter(pixels, 4, 34, 154, 130, 81, 152, 105, left, peak, face, border, tick, needle, hub);
    drawVuMeter(pixels, 162, 34, 154, 130, 239, 152, 105, right, peak, face, border, tick, needle, hub);
}

void drawScreensaverSMeter(std::uint16_t* pixels,
                           const ThemeColors& theme,
                           const AudioSpectrum& audio)
{
    const ScreenRgb bg = rgbFromHex(theme.background);
    const ScreenRgb text = rgbFromHex(theme.text);
    const ScreenRgb subdued = rgbFromHex(theme.subdued);
    const ScreenRgb dial = rgbFromHex(theme.dial);
    const ScreenRgb border = rgbFromHex(theme.panel_border);
    const ScreenRgb needle = rgbFromHex(theme.bar_indicator);
    const ScreenRgb hub = rgbFromHex(theme.knob);

    fillScreen(pixels, toRgb565(bg));
    drawFilledRect(pixels, 4, 4, kScreenWidth - 8, kScreenHeight - 8, toRgb565(scaleRgb(dial, 0.70f)));
    const std::uint16_t border_c = scaledColor565(border, 0.95f);
    drawLine(pixels, 4, 4, kScreenWidth - 5, 4, border_c);
    drawLine(pixels, 4, kScreenHeight - 5, kScreenWidth - 5, kScreenHeight - 5, border_c);
    drawLine(pixels, 4, 4, 4, kScreenHeight - 5, border_c);
    drawLine(pixels, kScreenWidth - 5, 4, kScreenWidth - 5, kScreenHeight - 5, border_c);

    const float deg2rad = 3.14159265f / 180.0f;
    const int cx = kScreenWidth / 2;
    const int cy = 205;
    const int radius = 178;

    // Large scale arc from 150 deg to 30 deg.
    const std::uint16_t arc_color = scaledColor565(subdued, 0.62f);
    int prev_x = 0;
    int prev_y = 0;
    for (int i = 0; i <= 120; ++i) {
        const float a = (150.0f - static_cast<float>(i)) * deg2rad;
        const int x = cx + static_cast<int>(std::lround(std::cos(a) * static_cast<float>(radius)));
        const int y = cy - static_cast<int>(std::lround(std::sin(a) * static_cast<float>(radius)));
        if (i > 0) {
            drawLine(pixels, prev_x, prev_y, x, y, arc_color);
        }
        prev_x = x;
        prev_y = y;
    }

    // Ticks every 4 degrees; every fourth is major.
    for (int i = 0; i <= 30; ++i) {
        const float a = (150.0f - static_cast<float>(i) * 4.0f) * deg2rad;
        const bool major = (i % 4) == 0;
        const int inner = radius - (major ? 18 : 10);
        const int x0 = cx + static_cast<int>(std::lround(std::cos(a) * static_cast<float>(radius)));
        const int y0 = cy - static_cast<int>(std::lround(std::sin(a) * static_cast<float>(radius)));
        const int x1 = cx + static_cast<int>(std::lround(std::cos(a) * static_cast<float>(inner)));
        const int y1 = cy - static_cast<int>(std::lround(std::sin(a) * static_cast<float>(inner)));
        drawLine(pixels, x0, y0, x1, y1, scaledColor565(text, major ? 0.75f : 0.40f));
    }

    // Needle.
    const float lvl = std::clamp(audio.level, 0.0f, 1.0f);
    const float na = (150.0f - lvl * 120.0f) * deg2rad;
    const int nx = cx + static_cast<int>(std::lround(std::cos(na) * static_cast<float>(radius - 6)));
    const int ny = cy - static_cast<int>(std::lround(std::sin(na) * static_cast<float>(radius - 6)));
    drawLine(pixels, cx, cy, nx, ny, scaledColor565(needle, 0.30f));
    drawLine(pixels, cx, cy - 1, nx, ny - 1, scaledColor565(needle, 0.65f));
    drawLine(pixels, cx, cy, nx, ny, scaledColor565(needle, 0.95f));
    drawLine(pixels, cx, cy + 1, nx, ny + 1, scaledColor565(needle, 0.55f));

    // Peak dot on the scale.
    if (audio.peak > 0.02f) {
        const float pa = (150.0f - std::clamp(audio.peak, 0.0f, 1.0f) * 120.0f) * deg2rad;
        const int px = cx + static_cast<int>(std::lround(std::cos(pa) * static_cast<float>(radius - 24)));
        const int py = cy - static_cast<int>(std::lround(std::sin(pa) * static_cast<float>(radius - 24)));
        drawFilledCircleSS(pixels, px, py, 2, scaledColor565(text, 0.95f));
    }

    // Hub (partially off-screen at the bottom, like a large panel meter).
    drawFilledCircleSS(pixels, cx, cy, 9, scaledColor565(hub, 0.9f));
    drawFilledCircleSS(pixels, cx, cy, 4, scaledColor565(text, 0.9f));
}

void drawScreensaverWaterfall(std::uint16_t* pixels,
                              const ThemeColors& theme,
                              const AudioSpectrum& audio)
{
    const ScreenRgb bg = rgbFromHex(theme.background);
    const ScreenRgb subdued = rgbFromHex(theme.subdued);
    const ScreenRgb accent = rgbFromHex(theme.accent);
    const ScreenRgb text = rgbFromHex(theme.text);

    std::memmove(pixels + kScreenWidth, pixels,
                 static_cast<std::size_t>(kScreenWidth) * (kScreenHeight - 1) * sizeof(std::uint16_t));

    for (int x = 0; x < kScreenWidth; ++x) {
        const float t = static_cast<float>(x) / static_cast<float>(kScreenWidth - 1) *
                        static_cast<float>(kAudioBandCount - 1);
        const std::size_t i0 = std::min(static_cast<std::size_t>(t), kAudioBandCount - 1);
        const std::size_t i1 = std::min(i0 + 1, kAudioBandCount - 1);
        const float frac = t - static_cast<float>(i0);
        const float v = std::clamp(audio.bands[i0] * (1.0f - frac) + audio.bands[i1] * frac, 0.0f, 1.0f);
        ScreenRgb color;
        if (v < 0.35f) {
            color = mixRgb(bg, scaleRgb(subdued, 0.9f), v / 0.35f);
        } else if (v < 0.75f) {
            color = mixRgb(scaleRgb(subdued, 0.9f), accent, (v - 0.35f) / 0.40f);
        } else {
            color = mixRgb(accent, text, (v - 0.75f) / 0.25f);
        }
        pixels[x] = toRgb565(color);
    }
}

void radioPutPixel(std::uint16_t* pixels, int x, int y, std::uint16_t color)
{
    if (static_cast<unsigned int>(x) < static_cast<unsigned int>(kRadioViewWidth) &&
        static_cast<unsigned int>(y) < static_cast<unsigned int>(kRadioViewHeight)) {
        pixels[y * kRadioViewWidth + x] = color;
    }
}

void radioFillScreen(std::uint16_t* pixels, std::uint16_t color)
{
    std::fill(pixels, pixels + kRadioViewWidth * kRadioViewHeight, color);
}

void radioDrawLine(std::uint16_t* pixels, int x0, int y0, int x1, int y1, std::uint16_t color)
{
    const int dx = std::abs(x1 - x0);
    const int dy = -std::abs(y1 - y0);
    const int sx = x0 < x1 ? 1 : -1;
    const int sy = y0 < y1 ? 1 : -1;
    int error = dx + dy;

    while (true) {
        radioPutPixel(pixels, x0, y0, color);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        const int e2 = 2 * error;
        if (e2 >= dy) {
            error += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            error += dx;
            y0 += sy;
        }
    }
}

void radioFillRect(std::uint16_t* pixels, int x, int y, int w, int h, std::uint16_t color)
{
    for (int yy = y; yy < y + h; ++yy) {
        for (int xx = x; xx < x + w; ++xx) {
            radioPutPixel(pixels, xx, yy, color);
        }
    }
}

void radioDrawRectOutline(std::uint16_t* pixels, int x, int y, int w, int h, std::uint16_t color)
{
    radioDrawLine(pixels, x, y, x + w - 1, y, color);
    radioDrawLine(pixels, x, y + h - 1, x + w - 1, y + h - 1, color);
    radioDrawLine(pixels, x, y, x, y + h - 1, color);
    radioDrawLine(pixels, x + w - 1, y, x + w - 1, y + h - 1, color);
}

void radioFillCircle(std::uint16_t* pixels, int cx, int cy, int radius, std::uint16_t color)
{
    for (int dy = -radius; dy <= radius; ++dy) {
        const int span = static_cast<int>(std::sqrt(static_cast<float>(radius * radius - dy * dy)) + 0.5f);
        for (int dx = -span; dx <= span; ++dx) {
            radioPutPixel(pixels, cx + dx, cy + dy, color);
        }
    }
}

void radioDrawCircleOutline(std::uint16_t* pixels, int cx, int cy, int radius, std::uint16_t color)
{
    const float pi = 3.14159265f;
    const int steps = std::max(32, radius * 6);
    for (int i = 0; i < steps; ++i) {
        const float angle = (static_cast<float>(i) / static_cast<float>(steps)) * 2.0f * pi;
        radioPutPixel(pixels, cx + static_cast<int>(std::cos(angle) * static_cast<float>(radius)),
                      cy + static_cast<int>(std::sin(angle) * static_cast<float>(radius)), color);
    }
}

void drawRadioCabinet(std::uint16_t* pixels,
                      const ThemeColors& theme,
                      float seconds,
                      int station_index,
                      int station_count,
                      PlaybackState state,
                      int volume,
                      bool muted)
{
    const ScreenRgb bg = rgbFromHex(theme.background);
    const ScreenRgb panel = rgbFromHex(theme.panel);
    const ScreenRgb border = rgbFromHex(theme.panel_border);
    const ScreenRgb trim = rgbFromHex(theme.knob);
    const ScreenRgb accent = rgbFromHex(theme.accent);
    const ScreenRgb text = rgbFromHex(theme.text);
    const ScreenRgb subdued = rgbFromHex(theme.subdued);
    const ScreenRgb dial = rgbFromHex(theme.dial);
    const ScreenRgb overlay = rgbFromHex(theme.overlay);
    const ScreenRgb knob = rgbFromHex(theme.knob);
    const ScreenRgb bar_main = rgbFromHex(theme.bar_main);
    const ScreenRgb bar_indicator = rgbFromHex(theme.bar_indicator);

    // Cabinet frame and faceplate.
    radioFillScreen(pixels, toRgb565(scaleRgb(trim, 0.72f)));
    radioFillRect(pixels, 4, 4, kRadioViewWidth - 8, kRadioViewHeight - 8, toRgb565(panel));
    radioDrawRectOutline(pixels, 4, 4, kRadioViewWidth - 8, kRadioViewHeight - 8, scaledColor565(text, 0.18f));
    radioDrawLine(pixels, 5, kRadioViewHeight - 6, kRadioViewWidth - 6, kRadioViewHeight - 6,
                  scaledColor565(bg, 0.75f));
    radioDrawLine(pixels, kRadioViewWidth - 6, 5, kRadioViewWidth - 6, kRadioViewHeight - 6,
                  scaledColor565(bg, 0.75f));

    // Dial window with frequency scale and needle.
    const int dial_x = 10;
    const int dial_y = 8;
    const int dial_w = 186;
    const int dial_h = 66;
    radioFillRect(pixels, dial_x, dial_y, dial_w, dial_h, toRgb565(dial));
    radioDrawRectOutline(pixels, dial_x, dial_y, dial_w, dial_h, scaledColor565(border, 0.95f));
    radioDrawRectOutline(pixels, dial_x + 2, dial_y + 2, dial_w - 4, dial_h - 4,
                         scaledColor565(trim, 0.55f));
    radioDrawLine(pixels, dial_x + 4, dial_y + 3, dial_x + dial_w - 5, dial_y + 3,
                  scaledColor565(text, 0.16f));

    const int scale_y = dial_y + 44;
    radioDrawLine(pixels, dial_x + 8, scale_y, dial_x + dial_w - 8, scale_y,
                  scaledColor565(subdued, 0.70f));
    constexpr int kTickCount = 32;
    for (int i = 0; i <= kTickCount; ++i) {
        const int tick_x = dial_x + 8 + (i * (dial_w - 16)) / kTickCount;
        const bool major = (i % 4) == 0;
        const int tick_h = major ? 9 : 5;
        const std::uint16_t tick_color =
            major ? scaledColor565(text, 0.75f) : scaledColor565(subdued, 0.55f);
        radioDrawLine(pixels, tick_x, scale_y, tick_x, scale_y - tick_h, tick_color);
        if (major) {
            radioDrawLine(pixels, tick_x, scale_y + 1, tick_x, scale_y + 3,
                          scaledColor565(subdued, 0.35f));
        }
    }
    for (int i = 0; i < 4; ++i) {
        const int band_x = dial_x + 12 + i * 44;
        radioDrawLine(pixels, band_x, dial_y + 9, band_x + 28, dial_y + 9,
                      scaledColor565(subdued, 0.25f));
    }

    const float norm = station_count > 1
                           ? std::clamp(static_cast<float>(station_index) /
                                            static_cast<float>(station_count - 1),
                                        0.0f, 1.0f)
                           : 0.5f;
    const float sway = state == PlaybackState::Playing ? std::sin(seconds * 2.4f) * 0.7f : 0.0f;
    const int needle_x = std::clamp(static_cast<int>(std::lround(
                                        static_cast<float>(dial_x + 8) + norm * static_cast<float>(dial_w - 16) + sway)),
                                    dial_x + 7, dial_x + dial_w - 8);
    radioDrawLine(pixels, needle_x - 1, dial_y + 5, needle_x - 1, scale_y + 4,
                  scaledColor565(accent, 0.22f));
    radioDrawLine(pixels, needle_x + 1, dial_y + 5, needle_x + 1, scale_y + 4,
                  scaledColor565(accent, 0.22f));
    radioDrawLine(pixels, needle_x, dial_y + 5, needle_x, scale_y + 4,
                  scaledColor565(bar_indicator, 0.98f));
    radioFillRect(pixels, needle_x - 1, dial_y + 4, 3, 4, toRgb565(scaleRgb(text, 0.95f)));

    // Speaker grille.
    const int grille_x = 204;
    const int grille_y = 8;
    const int grille_w = 104;
    const int grille_h = 58;
    radioFillRect(pixels, grille_x, grille_y, grille_w, grille_h, toRgb565(scaleRgb(overlay, 0.90f)));
    radioDrawRectOutline(pixels, grille_x, grille_y, grille_w, grille_h, scaledColor565(border, 0.95f));
    radioDrawRectOutline(pixels, grille_x + 2, grille_y + 2, grille_w - 4, grille_h - 4,
                         scaledColor565(trim, 0.65f));
    for (int slot = 0; slot < 5; ++slot) {
        const int slot_x = grille_x + 12;
        const int slot_y = grille_y + 7 + slot * 10;
        const int slot_w = grille_w - 24;
        const int slot_h = 5;
        radioFillRect(pixels, slot_x, slot_y, slot_w, slot_h, toRgb565(scaleRgb(bg, 0.82f)));
        radioDrawLine(pixels, slot_x, slot_y, slot_x + slot_w - 1, slot_y,
                      scaledColor565(subdued, 0.28f));
        radioDrawLine(pixels, slot_x, slot_y + slot_h - 1, slot_x + slot_w - 1, slot_y + slot_h - 1,
                      scaledColor565(trim, 0.35f));
    }

    // Signal/VU meter.
    const int meter_x = 204;
    const int meter_y = 72;
    const int meter_w = 104;
    const int meter_h = 14;
    radioFillRect(pixels, meter_x, meter_y, meter_w, meter_h, toRgb565(scaleRgb(overlay, 0.95f)));
    radioDrawRectOutline(pixels, meter_x, meter_y, meter_w, meter_h, scaledColor565(border, 0.95f));
    const float volume_factor = muted ? 0.0f : std::clamp(static_cast<float>(volume) / 100.0f, 0.0f, 1.0f);
    float level = 0.07f;
    if (state == PlaybackState::Playing) {
        level = 0.25f + 0.55f * volume_factor + 0.18f * (0.5f + 0.5f * std::sin(seconds * 4.7f)) +
                0.06f * std::sin(seconds * 9.1f);
    } else if (state == PlaybackState::Paused) {
        level = 0.15f + 0.15f * volume_factor;
    }
    level = std::clamp(level, 0.0f, 1.0f);
    constexpr int kSegments = 12;
    const int lit_segments = std::clamp(static_cast<int>(std::lround(level * kSegments)), 0, kSegments);
    for (int i = 0; i < kSegments; ++i) {
        const int seg_x = meter_x + 5 + i * 8;
        const bool on = i < lit_segments;
        const ScreenRgb seg_color = on ? (i >= 9 ? accent : bar_indicator) : scaleRgb(bar_main, 0.55f);
        radioFillRect(pixels, seg_x, meter_y + 4, 6, 6,
                      toRgb565(scaleRgb(seg_color, on ? 0.95f : 0.55f)));
    }

    // Indicator lamp.
    const int lamp_x = 224;
    const int lamp_y = 108;
    const bool lamp_on = state == PlaybackState::Playing;
    if (lamp_on) {
        const float pulse = 0.78f + 0.22f * (0.5f + 0.5f * std::sin(seconds * 3.4f));
        radioFillCircle(pixels, lamp_x, lamp_y, 9, scaledColor565(accent, 0.12f * pulse));
        radioFillCircle(pixels, lamp_x, lamp_y, 6, scaledColor565(accent, 0.35f * pulse));
        radioFillCircle(pixels, lamp_x, lamp_y, 4, scaledColor565(text, 0.70f * pulse));
    } else {
        radioFillCircle(pixels, lamp_x, lamp_y, 6, scaledColor565(bar_main, 0.65f));
        radioFillCircle(pixels, lamp_x, lamp_y, 4, scaledColor565(subdued, 0.25f));
    }
    radioDrawCircleOutline(pixels, lamp_x, lamp_y, 7, scaledColor565(border, 0.85f));

    // Tuning knob with pointer.
    const int knob_x = 276;
    const int knob_y = 111;
    const int knob_r = 19;
    for (int i = 0; i <= 10; ++i) {
        const float angle = (-135.0f + static_cast<float>(i) * 27.0f) * 3.14159265f / 180.0f;
        const int x1 = knob_x + static_cast<int>(std::cos(angle) * static_cast<float>(knob_r + 2));
        const int y1 = knob_y + static_cast<int>(std::sin(angle) * static_cast<float>(knob_r + 2));
        const int x2 = knob_x + static_cast<int>(std::cos(angle) * static_cast<float>(knob_r + 4));
        const int y2 = knob_y + static_cast<int>(std::sin(angle) * static_cast<float>(knob_r + 4));
        radioDrawLine(pixels, x1, y1, x2, y2, scaledColor565(subdued, 0.42f));
    }
    radioFillCircle(pixels, knob_x, knob_y, knob_r + 2, scaledColor565(trim, 0.85f));
    radioFillCircle(pixels, knob_x, knob_y, knob_r, toRgb565(knob));
    radioDrawCircleOutline(pixels, knob_x, knob_y, knob_r + 1, scaledColor565(border, 0.90f));
    radioFillCircle(pixels, knob_x, knob_y, knob_r - 9, toRgb565(scaleRgb(knob, 0.55f)));
    radioDrawCircleOutline(pixels, knob_x, knob_y, knob_r - 9, scaledColor565(border, 0.55f));
    const float knob_jitter = state == PlaybackState::Playing ? std::sin(seconds * 2.1f) * 0.025f : 0.0f;
    const float knob_angle = (-135.0f + norm * 270.0f) * 3.14159265f / 180.0f + knob_jitter;
    const int pointer_x0 = knob_x + static_cast<int>(std::cos(knob_angle) * 4.0f);
    const int pointer_y0 = knob_y + static_cast<int>(std::sin(knob_angle) * 4.0f);
    const int pointer_x1 = knob_x + static_cast<int>(std::cos(knob_angle) * static_cast<float>(knob_r - 5));
    const int pointer_y1 = knob_y + static_cast<int>(std::sin(knob_angle) * static_cast<float>(knob_r - 5));
    radioDrawLine(pixels, pointer_x0, pointer_y0, pointer_x1, pointer_y1, scaledColor565(text, 0.95f));
    radioFillCircle(pixels, knob_x, knob_y, 3, toRgb565(accent));

    radioDrawLine(pixels, 12, 77, 196, 77, scaledColor565(border, 0.45f));
}

}  // namespace

const char* OtrDeviceScreen::stateLabel(PlaybackState state)
{
    switch (state) {
        case PlaybackState::Playing: return "PLAYING";
        case PlaybackState::Paused: return "PAUSED";
        case PlaybackState::Stopped: return "STOPPED";
        case PlaybackState::Error: return "ERROR";
    }
    return "UNKNOWN";
}

const char* OtrDeviceScreen::viewName(ViewMode view)
{
    switch (view) {
        case ViewMode::List: return "List";
        case ViewMode::Radio: return "Radio";
        case ViewMode::NowPlaying: return "Now Playing";
        case ViewMode::Winamp: return "Winamp";
        case ViewMode::Deck: return "Deck";
    }
    return "Unknown";
}

const char* OtrDeviceScreen::themeName(ThemePreset theme)
{
    return themeInfo(theme).name;
}

const char* OtrDeviceScreen::screensaverModeName(ScreensaverMode mode)
{
    switch (mode) {
        case ScreensaverMode::Off: return "Off";
        case ScreensaverMode::Scope: return "Scope";
        case ScreensaverMode::Rain: return "Rain";
        case ScreensaverMode::Orbit: return "Orbit";
        case ScreensaverMode::Pulse: return "Pulse";
        case ScreensaverMode::Crt: return "CRT";
        case ScreensaverMode::Tetriminos: return "Tetriminos";
        case ScreensaverMode::Plasma: return "Plasma";
        case ScreensaverMode::Fractal: return "Fractal";
        case ScreensaverMode::Spectrum: return "Spectrum";
        case ScreensaverMode::Vu: return "VU";
        case ScreensaverMode::SMeter: return "S-Meter";
        case ScreensaverMode::Waterfall: return "Waterfall";
    }
    return "Scope";
}

const char* OtrDeviceScreen::timeoutName(ScreensaverTimeout timeout)
{
    switch (timeout) {
        case ScreensaverTimeout::Off: return "Off";
        case ScreensaverTimeout::Seconds15: return "15s";
        case ScreensaverTimeout::Seconds30: return "30s";
        case ScreensaverTimeout::Minutes1: return "1m";
        case ScreensaverTimeout::Minutes5: return "5m";
    }
    return "Off";
}

std::chrono::milliseconds OtrDeviceScreen::timeoutDuration(ScreensaverTimeout timeout)
{
    switch (timeout) {
        case ScreensaverTimeout::Off: return std::chrono::milliseconds(0);
        case ScreensaverTimeout::Seconds15: return std::chrono::seconds(15);
        case ScreensaverTimeout::Seconds30: return std::chrono::seconds(30);
        case ScreensaverTimeout::Minutes1: return std::chrono::minutes(1);
        case ScreensaverTimeout::Minutes5: return std::chrono::minutes(5);
    }
    return std::chrono::milliseconds(0);
}

bool OtrDeviceScreen::create(lv_obj_t* parent)
{
    if (!parent) {
        return false;
    }

    destroy();
    noteActivity();

    root_ = lv_obj_create(parent);
    lv_obj_remove_style_all(root_);
    lv_obj_set_size(root_, kScreenWidth, kScreenHeight);
    lv_obj_clear_flag(root_, LV_OBJ_FLAG_SCROLLABLE);

    header_ = lv_obj_create(root_);
    lv_obj_remove_style_all(header_);
    lv_obj_set_size(header_, kScreenWidth, kHeaderHeight);
    lv_obj_clear_flag(header_, LV_OBJ_FLAG_SCROLLABLE);

    title_ = lv_label_create(header_);
    lv_label_set_text(title_, "OTRZero");
    lv_obj_set_style_text_font(title_, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(title_, 10, 6);

    state_ = lv_label_create(header_);
    lv_label_set_text(state_, "STOPPED");
    lv_obj_set_style_text_font(state_, &lv_font_montserrat_10, 0);
    lv_obj_set_pos(state_, 124, 8);

    battery_frame_ = lv_obj_create(header_);
    lv_obj_remove_style_all(battery_frame_);
    lv_obj_set_size(battery_frame_, 22, 10);
    lv_obj_set_pos(battery_frame_, 182, 8);
    lv_obj_set_style_radius(battery_frame_, 2, 0);
    lv_obj_set_style_border_width(battery_frame_, 1, 0);
    lv_obj_set_style_pad_all(battery_frame_, 0, 0);
    lv_obj_clear_flag(battery_frame_, LV_OBJ_FLAG_SCROLLABLE);

    battery_fill_ = lv_obj_create(battery_frame_);
    lv_obj_remove_style_all(battery_fill_);
    lv_obj_set_pos(battery_fill_, 1, 1);
    lv_obj_set_size(battery_fill_, 12, 8);
    lv_obj_set_style_radius(battery_fill_, 1, 0);
    lv_obj_set_style_bg_opa(battery_fill_, LV_OPA_COVER, 0);

    battery_tip_ = lv_obj_create(header_);
    lv_obj_remove_style_all(battery_tip_);
    lv_obj_set_pos(battery_tip_, 204, 11);
    lv_obj_set_size(battery_tip_, 3, 4);
    lv_obj_set_style_radius(battery_tip_, 1, 0);
    lv_obj_set_style_bg_opa(battery_tip_, LV_OPA_COVER, 0);

    battery_label_ = lv_label_create(header_);
    lv_label_set_text(battery_label_, "--");
    lv_obj_set_style_text_font(battery_label_, &lv_font_montserrat_10, 0);
    lv_obj_set_pos(battery_label_, 210, 6);

    battery_charge_ = lv_label_create(header_);
    lv_label_set_text(battery_charge_, "+");
    lv_obj_set_style_text_font(battery_charge_, &lv_font_montserrat_10, 0);
    lv_obj_set_pos(battery_charge_, 236, 6);

    settings_button_ = lv_button_create(header_);
    lv_obj_set_size(settings_button_, 40, 18);
    lv_obj_set_pos(settings_button_, 272, 5);
    lv_obj_set_style_radius(settings_button_, 4, 0);
    lv_obj_set_style_border_width(settings_button_, 1, 0);
    lv_obj_add_event_cb(settings_button_, settingsButtonEvent, LV_EVENT_CLICKED, this);

    settings_button_label_ = lv_label_create(settings_button_);
    lv_label_set_text(settings_button_label_, "SET");
    lv_obj_set_style_text_font(settings_button_label_, &lv_font_montserrat_10, 0);
    lv_obj_center(settings_button_label_);

    settings_panel_ = lv_obj_create(root_);
    lv_obj_remove_style_all(settings_panel_);
    lv_obj_set_size(settings_panel_, kSettingsPanelWidth, kSettingsPanelHeight);
    lv_obj_set_style_radius(settings_panel_, 8, 0);
    lv_obj_set_style_border_width(settings_panel_, 1, 0);
    lv_obj_set_style_pad_all(settings_panel_, 8, 0);
    lv_obj_clear_flag(settings_panel_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(settings_panel_, LV_OBJ_FLAG_HIDDEN);

    settings_title_ = lv_label_create(settings_panel_);
    lv_label_set_text(settings_title_, "Settings");
    lv_obj_set_style_text_font(settings_title_, &lv_font_montserrat_12, 0);
    lv_obj_align(settings_title_, LV_ALIGN_TOP_LEFT, 0, 0);

    settings_view_row_ = lv_obj_create(settings_panel_);
    lv_obj_remove_style_all(settings_view_row_);
    lv_obj_set_size(settings_view_row_, 190, 14);
    lv_obj_align(settings_view_row_, LV_ALIGN_TOP_LEFT, 0, 14);
    lv_obj_set_style_radius(settings_view_row_, 4, 0);
    lv_obj_set_style_border_width(settings_view_row_, 1, 0);
    lv_obj_set_style_pad_left(settings_view_row_, 4, 0);
    lv_obj_set_style_pad_right(settings_view_row_, 4, 0);
    lv_obj_set_style_pad_top(settings_view_row_, 1, 0);
    lv_obj_set_style_pad_bottom(settings_view_row_, 1, 0);
    lv_obj_clear_flag(settings_view_row_, LV_OBJ_FLAG_SCROLLABLE);

    settings_view_label_ = lv_label_create(settings_view_row_);
    lv_label_set_text(settings_view_label_, "View");
    lv_obj_set_style_text_font(settings_view_label_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_view_label_, LV_ALIGN_LEFT_MID, 0, 0);

    settings_view_value_ = lv_label_create(settings_view_row_);
    lv_label_set_text(settings_view_value_, "List");
    lv_obj_set_style_text_font(settings_view_value_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_view_value_, LV_ALIGN_RIGHT_MID, 0, 0);

    settings_theme_row_ = lv_obj_create(settings_panel_);
    lv_obj_remove_style_all(settings_theme_row_);
    lv_obj_set_size(settings_theme_row_, 198, 14);
    lv_obj_align(settings_theme_row_, LV_ALIGN_TOP_LEFT, 0, 27);
    lv_obj_set_style_radius(settings_theme_row_, 4, 0);
    lv_obj_set_style_border_width(settings_theme_row_, 1, 0);
    lv_obj_set_style_pad_left(settings_theme_row_, 4, 0);
    lv_obj_set_style_pad_right(settings_theme_row_, 4, 0);
    lv_obj_set_style_pad_top(settings_theme_row_, 1, 0);
    lv_obj_set_style_pad_bottom(settings_theme_row_, 1, 0);
    lv_obj_clear_flag(settings_theme_row_, LV_OBJ_FLAG_SCROLLABLE);

    settings_theme_label_ = lv_label_create(settings_theme_row_);
    lv_label_set_text(settings_theme_label_, "Theme");
    lv_obj_set_style_text_font(settings_theme_label_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_theme_label_, LV_ALIGN_LEFT_MID, 0, 0);

    settings_theme_value_ = lv_label_create(settings_theme_row_);
    lv_label_set_text(settings_theme_value_, "Console");
    lv_obj_set_style_text_font(settings_theme_value_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_theme_value_, LV_ALIGN_RIGHT_MID, 0, 0);

    settings_screensaver_row_ = lv_obj_create(settings_panel_);
    lv_obj_remove_style_all(settings_screensaver_row_);
    lv_obj_set_size(settings_screensaver_row_, 198, 14);
    lv_obj_align(settings_screensaver_row_, LV_ALIGN_TOP_LEFT, 0, 40);
    lv_obj_set_style_radius(settings_screensaver_row_, 4, 0);
    lv_obj_set_style_border_width(settings_screensaver_row_, 1, 0);
    lv_obj_set_style_pad_left(settings_screensaver_row_, 4, 0);
    lv_obj_set_style_pad_right(settings_screensaver_row_, 4, 0);
    lv_obj_set_style_pad_top(settings_screensaver_row_, 1, 0);
    lv_obj_set_style_pad_bottom(settings_screensaver_row_, 1, 0);
    lv_obj_clear_flag(settings_screensaver_row_, LV_OBJ_FLAG_SCROLLABLE);

    settings_screensaver_label_ = lv_label_create(settings_screensaver_row_);
    lv_label_set_text(settings_screensaver_label_, "Saver");
    lv_obj_set_style_text_font(settings_screensaver_label_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_screensaver_label_, LV_ALIGN_LEFT_MID, 0, 0);

    settings_screensaver_value_ = lv_label_create(settings_screensaver_row_);
    lv_label_set_text(settings_screensaver_value_, "Scope");
    lv_obj_set_style_text_font(settings_screensaver_value_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_screensaver_value_, LV_ALIGN_RIGHT_MID, 0, 0);

    settings_timeout_row_ = lv_obj_create(settings_panel_);
    lv_obj_remove_style_all(settings_timeout_row_);
    lv_obj_set_size(settings_timeout_row_, 198, 14);
    lv_obj_align(settings_timeout_row_, LV_ALIGN_TOP_LEFT, 0, 53);
    lv_obj_set_style_radius(settings_timeout_row_, 4, 0);
    lv_obj_set_style_border_width(settings_timeout_row_, 1, 0);
    lv_obj_set_style_pad_left(settings_timeout_row_, 4, 0);
    lv_obj_set_style_pad_right(settings_timeout_row_, 4, 0);
    lv_obj_set_style_pad_top(settings_timeout_row_, 1, 0);
    lv_obj_set_style_pad_bottom(settings_timeout_row_, 1, 0);
    lv_obj_clear_flag(settings_timeout_row_, LV_OBJ_FLAG_SCROLLABLE);

    settings_timeout_label_ = lv_label_create(settings_timeout_row_);
    lv_label_set_text(settings_timeout_label_, "Timeout");
    lv_obj_set_style_text_font(settings_timeout_label_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_timeout_label_, LV_ALIGN_LEFT_MID, 0, 0);

    settings_timeout_value_ = lv_label_create(settings_timeout_row_);
    lv_label_set_text(settings_timeout_value_, "30s");
    lv_obj_set_style_text_font(settings_timeout_value_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_timeout_value_, LV_ALIGN_RIGHT_MID, 0, 0);

    settings_url_row_ = lv_obj_create(settings_panel_);
    lv_obj_remove_style_all(settings_url_row_);
    lv_obj_set_size(settings_url_row_, 198, 16);
    lv_obj_align(settings_url_row_, LV_ALIGN_TOP_LEFT, 0, 66);
    lv_obj_set_style_radius(settings_url_row_, 4, 0);
    lv_obj_set_style_border_width(settings_url_row_, 1, 0);
    lv_obj_set_style_pad_left(settings_url_row_, 4, 0);
    lv_obj_set_style_pad_right(settings_url_row_, 4, 0);
    lv_obj_set_style_pad_top(settings_url_row_, 1, 0);
    lv_obj_set_style_pad_bottom(settings_url_row_, 1, 0);
    lv_obj_clear_flag(settings_url_row_, LV_OBJ_FLAG_SCROLLABLE);

    settings_url_label_ = lv_label_create(settings_url_row_);
    lv_label_set_text(settings_url_label_, "URL");
    lv_obj_set_style_text_font(settings_url_label_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_url_label_, LV_ALIGN_LEFT_MID, 0, 0);

    settings_url_value_ = lv_label_create(settings_url_row_);
    lv_label_set_text(settings_url_value_, "Press Enter to type");
    lv_obj_set_style_text_font(settings_url_value_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_url_value_, LV_ALIGN_LEFT_MID, 30, 0);

    settings_url_editor_ = lv_textarea_create(settings_url_row_);
    lv_textarea_set_one_line(settings_url_editor_, true);
    lv_textarea_set_max_length(settings_url_editor_, 255);
    lv_textarea_set_placeholder_text(settings_url_editor_, "Type a stream URL here");
    lv_obj_set_size(settings_url_editor_, 152, 14);
    lv_obj_align(settings_url_editor_, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_text_font(settings_url_editor_, &lv_font_montserrat_10, 0);
    lv_obj_set_style_radius(settings_url_editor_, 4, 0);
    lv_obj_set_style_pad_left(settings_url_editor_, 4, 0);
    lv_obj_set_style_pad_right(settings_url_editor_, 4, 0);
    lv_obj_set_style_pad_top(settings_url_editor_, 1, 0);
    lv_obj_set_style_pad_bottom(settings_url_editor_, 1, 0);

    settings_search_row_ = lv_obj_create(settings_panel_);
    lv_obj_remove_style_all(settings_search_row_);
    lv_obj_set_size(settings_search_row_, 198, 14);
    lv_obj_align(settings_search_row_, LV_ALIGN_TOP_LEFT, 0, 83);
    lv_obj_set_style_radius(settings_search_row_, 4, 0);
    lv_obj_set_style_border_width(settings_search_row_, 1, 0);
    lv_obj_set_style_pad_left(settings_search_row_, 4, 0);
    lv_obj_set_style_pad_right(settings_search_row_, 4, 0);
    lv_obj_set_style_pad_top(settings_search_row_, 1, 0);
    lv_obj_set_style_pad_bottom(settings_search_row_, 1, 0);
    lv_obj_clear_flag(settings_search_row_, LV_OBJ_FLAG_SCROLLABLE);

    settings_search_label_ = lv_label_create(settings_search_row_);
    lv_label_set_text(settings_search_label_, "Search");
    lv_obj_set_style_text_font(settings_search_label_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_search_label_, LV_ALIGN_LEFT_MID, 0, 0);

    settings_search_value_ = lv_label_create(settings_search_row_);
    lv_label_set_text(settings_search_value_, "Radio Browser");
    lv_obj_set_style_text_font(settings_search_value_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_search_value_, LV_ALIGN_RIGHT_MID, 0, 0);

    settings_qr_row_ = lv_obj_create(settings_panel_);
    lv_obj_remove_style_all(settings_qr_row_);
    lv_obj_set_size(settings_qr_row_, 198, 14);
    lv_obj_align(settings_qr_row_, LV_ALIGN_TOP_LEFT, 0, 96);
    lv_obj_set_style_radius(settings_qr_row_, 4, 0);
    lv_obj_set_style_border_width(settings_qr_row_, 1, 0);
    lv_obj_set_style_pad_left(settings_qr_row_, 4, 0);
    lv_obj_set_style_pad_right(settings_qr_row_, 4, 0);
    lv_obj_set_style_pad_top(settings_qr_row_, 1, 0);
    lv_obj_set_style_pad_bottom(settings_qr_row_, 1, 0);
    lv_obj_clear_flag(settings_qr_row_, LV_OBJ_FLAG_SCROLLABLE);

    settings_qr_label_ = lv_label_create(settings_qr_row_);
    lv_label_set_text(settings_qr_label_, "QR Codes");
    lv_obj_set_style_text_font(settings_qr_label_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_qr_label_, LV_ALIGN_LEFT_MID, 0, 0);

    settings_qr_value_ = lv_label_create(settings_qr_row_);
    lv_label_set_text(settings_qr_value_, "Open");
    lv_obj_set_style_text_font(settings_qr_value_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_qr_value_, LV_ALIGN_RIGHT_MID, 0, 0);

    settings_games_row_ = lv_obj_create(settings_panel_);
    lv_obj_remove_style_all(settings_games_row_);
    lv_obj_set_size(settings_games_row_, 198, 14);
    lv_obj_align(settings_games_row_, LV_ALIGN_TOP_LEFT, 0, 109);
    lv_obj_set_style_radius(settings_games_row_, 4, 0);
    lv_obj_set_style_border_width(settings_games_row_, 1, 0);
    lv_obj_set_style_pad_left(settings_games_row_, 4, 0);
    lv_obj_set_style_pad_right(settings_games_row_, 4, 0);
    lv_obj_set_style_pad_top(settings_games_row_, 1, 0);
    lv_obj_set_style_pad_bottom(settings_games_row_, 1, 0);
    lv_obj_clear_flag(settings_games_row_, LV_OBJ_FLAG_SCROLLABLE);

    settings_games_label_ = lv_label_create(settings_games_row_);
    lv_label_set_text(settings_games_label_, "Games");
    lv_obj_set_style_text_font(settings_games_label_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_games_label_, LV_ALIGN_LEFT_MID, 0, 0);

    settings_games_value_ = lv_label_create(settings_games_row_);
    lv_label_set_text(settings_games_value_, "Tetris");
    lv_obj_set_style_text_font(settings_games_value_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_games_value_, LV_ALIGN_RIGHT_MID, 0, 0);

    settings_status_ = lv_label_create(settings_panel_);
    lv_label_set_text(settings_status_, "Up/Down choose a row.");
    lv_label_set_long_mode(settings_status_, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(settings_status_, 132);
    lv_obj_set_style_text_font(settings_status_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_status_, LV_ALIGN_TOP_LEFT, 0, 124);

    settings_close_ = lv_button_create(settings_panel_);
    lv_obj_set_size(settings_close_, 56, 18);
    lv_obj_align(settings_close_, LV_ALIGN_BOTTOM_RIGHT, 0, -2);
    lv_obj_set_style_radius(settings_close_, 4, 0);
    lv_obj_add_event_cb(settings_close_, settingsCloseEvent, LV_EVENT_CLICKED, this);

    settings_close_label_ = lv_label_create(settings_close_);
    lv_label_set_text(settings_close_label_, "Back");
    lv_obj_set_style_text_font(settings_close_label_, &lv_font_montserrat_10, 0);
    lv_obj_center(settings_close_label_);

    search_panel_ = lv_obj_create(root_);
    lv_obj_remove_style_all(search_panel_);
    lv_obj_set_size(search_panel_, kSearchPanelWidth, kSearchPanelHeight);
    lv_obj_set_style_radius(search_panel_, 8, 0);
    lv_obj_set_style_border_width(search_panel_, 1, 0);
    lv_obj_set_style_pad_all(search_panel_, 6, 0);
    lv_obj_clear_flag(search_panel_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(search_panel_, LV_OBJ_FLAG_HIDDEN);

    search_title_ = lv_label_create(search_panel_);
    lv_label_set_text(search_title_, "Find Stations");
    lv_obj_set_style_text_font(search_title_, &lv_font_montserrat_12, 0);
    lv_obj_align(search_title_, LV_ALIGN_TOP_LEFT, 0, 0);

    search_query_row_ = lv_obj_create(search_panel_);
    lv_obj_remove_style_all(search_query_row_);
    lv_obj_set_size(search_query_row_, 264, 20);
    lv_obj_align(search_query_row_, LV_ALIGN_TOP_LEFT, 0, 16);
    lv_obj_set_style_radius(search_query_row_, 4, 0);
    lv_obj_set_style_border_width(search_query_row_, 1, 0);
    lv_obj_set_style_pad_left(search_query_row_, 4, 0);
    lv_obj_set_style_pad_right(search_query_row_, 4, 0);
    lv_obj_set_style_pad_top(search_query_row_, 2, 0);
    lv_obj_set_style_pad_bottom(search_query_row_, 2, 0);
    lv_obj_clear_flag(search_query_row_, LV_OBJ_FLAG_SCROLLABLE);

    search_query_label_ = lv_label_create(search_query_row_);
    lv_label_set_text(search_query_label_, "Query");
    lv_obj_set_style_text_font(search_query_label_, &lv_font_montserrat_10, 0);
    lv_obj_align(search_query_label_, LV_ALIGN_LEFT_MID, 0, 0);

    search_query_value_ = lv_label_create(search_query_row_);
    lv_label_set_text(search_query_value_, "Type a station name");
    lv_label_set_long_mode(search_query_value_, LV_LABEL_LONG_DOT);
    lv_obj_set_width(search_query_value_, 216);
    lv_obj_set_style_text_font(search_query_value_, &lv_font_montserrat_10, 0);
    lv_obj_align(search_query_value_, LV_ALIGN_LEFT_MID, 42, 0);

    search_filter_row_ = lv_obj_create(search_panel_);
    lv_obj_remove_style_all(search_filter_row_);
    lv_obj_set_size(search_filter_row_, 264, 18);
    lv_obj_align(search_filter_row_, LV_ALIGN_TOP_LEFT, 0, 40);
    lv_obj_set_style_radius(search_filter_row_, 4, 0);
    lv_obj_set_style_border_width(search_filter_row_, 1, 0);
    lv_obj_set_style_pad_left(search_filter_row_, 4, 0);
    lv_obj_set_style_pad_right(search_filter_row_, 4, 0);
    lv_obj_set_style_pad_top(search_filter_row_, 2, 0);
    lv_obj_set_style_pad_bottom(search_filter_row_, 2, 0);
    lv_obj_clear_flag(search_filter_row_, LV_OBJ_FLAG_SCROLLABLE);

    search_filter_label_ = lv_label_create(search_filter_row_);
    lv_label_set_text(search_filter_label_, "Filter");
    lv_obj_set_style_text_font(search_filter_label_, &lv_font_montserrat_10, 0);
    lv_obj_align(search_filter_label_, LV_ALIGN_LEFT_MID, 0, 0);

    search_filter_value_ = lv_label_create(search_filter_row_);
    lv_label_set_text(search_filter_value_, "OTR tag");
    lv_obj_set_style_text_font(search_filter_value_, &lv_font_montserrat_10, 0);
    lv_obj_align(search_filter_value_, LV_ALIGN_RIGHT_MID, 0, 0);

    search_hint_ = lv_label_create(search_panel_);
    lv_label_set_text(search_hint_, "Up/Down row   Enter search   Esc back");
    lv_obj_set_style_text_font(search_hint_, &lv_font_montserrat_10, 0);
    lv_obj_align(search_hint_, LV_ALIGN_TOP_LEFT, 0, 62);

    search_status_ = lv_label_create(search_panel_);
    lv_label_set_text(search_status_, "Ready.");
    lv_label_set_long_mode(search_status_, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(search_status_, 264);
    lv_obj_set_style_text_font(search_status_, &lv_font_montserrat_10, 0);
    lv_obj_align(search_status_, LV_ALIGN_TOP_LEFT, 0, 78);

    search_results_panel_ = lv_obj_create(root_);
    lv_obj_remove_style_all(search_results_panel_);
    lv_obj_set_size(search_results_panel_, kSearchResultsPanelWidth, kSearchResultsPanelHeight);
    lv_obj_set_style_radius(search_results_panel_, 8, 0);
    lv_obj_set_style_border_width(search_results_panel_, 1, 0);
    lv_obj_set_style_pad_all(search_results_panel_, 4, 0);
    lv_obj_clear_flag(search_results_panel_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(search_results_panel_, LV_OBJ_FLAG_HIDDEN);

    search_results_title_ = lv_label_create(search_results_panel_);
    lv_label_set_text(search_results_title_, "Search Results");
    lv_obj_set_style_text_font(search_results_title_, &lv_font_montserrat_12, 0);
    lv_obj_align(search_results_title_, LV_ALIGN_TOP_LEFT, 0, 0);

    for (std::size_t i = 0; i < search_rows_.size(); ++i) {
        search_rows_[i].container = lv_obj_create(search_results_panel_);
        lv_obj_remove_style_all(search_rows_[i].container);
        lv_obj_set_width(search_rows_[i].container, 288);
        lv_obj_set_height(search_rows_[i].container, kSearchRowHeight);
        lv_obj_set_style_radius(search_rows_[i].container, 4, 0);
        lv_obj_set_style_border_width(search_rows_[i].container, 0, 0);
        lv_obj_clear_flag(search_rows_[i].container, LV_OBJ_FLAG_SCROLLABLE);

        search_rows_[i].index = lv_label_create(search_rows_[i].container);
        lv_obj_set_style_text_font(search_rows_[i].index, &lv_font_montserrat_10, 0);
        lv_obj_align(search_rows_[i].index, LV_ALIGN_LEFT_MID, 4, 0);

        search_rows_[i].name = lv_label_create(search_rows_[i].container);
        lv_label_set_long_mode(search_rows_[i].name, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(search_rows_[i].name, &lv_font_montserrat_10, 0);
        lv_obj_align(search_rows_[i].name, LV_ALIGN_LEFT_MID, 26, 0);
        lv_obj_set_width(search_rows_[i].name, 258);
    }

    search_results_status_ = lv_label_create(search_results_panel_);
    lv_label_set_text(search_results_status_, "Enter: play   A: favorite   Esc: back");
    lv_label_set_long_mode(search_results_status_, LV_LABEL_LONG_DOT);
    lv_obj_set_width(search_results_status_, 288);
    lv_obj_set_style_text_font(search_results_status_, &lv_font_montserrat_10, 0);
    lv_obj_align(search_results_status_, LV_ALIGN_TOP_LEFT, 0, 118);

    delete_panel_ = lv_obj_create(root_);
    lv_obj_remove_style_all(delete_panel_);
    lv_obj_set_size(delete_panel_, 260, 100);
    lv_obj_set_style_radius(delete_panel_, 8, 0);
    lv_obj_set_style_border_width(delete_panel_, 1, 0);
    lv_obj_set_style_pad_all(delete_panel_, 8, 0);
    lv_obj_clear_flag(delete_panel_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(delete_panel_, LV_OBJ_FLAG_HIDDEN);

    delete_title_ = lv_label_create(delete_panel_);
    lv_label_set_text(delete_title_, "Delete Station?");
    lv_obj_set_style_text_font(delete_title_, &lv_font_montserrat_12, 0);
    lv_obj_align(delete_title_, LV_ALIGN_TOP_LEFT, 0, 0);

    delete_station_ = lv_label_create(delete_panel_);
    lv_label_set_text(delete_station_, "Station name");
    lv_label_set_long_mode(delete_station_, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(delete_station_, 244);
    lv_obj_set_style_text_font(delete_station_, &lv_font_montserrat_10, 0);
    lv_obj_align(delete_station_, LV_ALIGN_TOP_LEFT, 0, 20);

    delete_hint_ = lv_label_create(delete_panel_);
    lv_label_set_text(delete_hint_, "Y: Delete    N / Esc: Cancel");
    lv_obj_set_style_text_font(delete_hint_, &lv_font_montserrat_10, 0);
    lv_obj_align(delete_hint_, LV_ALIGN_TOP_LEFT, 0, 66);

    qr_overlay_ = lv_obj_create(root_);
    lv_obj_remove_style_all(qr_overlay_);
    lv_obj_set_size(qr_overlay_, kScreenWidth, kScreenHeight);
    lv_obj_clear_flag(qr_overlay_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(qr_overlay_, LV_OBJ_FLAG_HIDDEN);

    qr_title_ = lv_label_create(qr_overlay_);
    lv_label_set_text(qr_title_, "QR Codes");
    lv_obj_set_style_text_font(qr_title_, &lv_font_montserrat_12, 0);
    lv_obj_align(qr_title_, LV_ALIGN_TOP_LEFT, 8, 4);

    qr_hint_ = lv_label_create(qr_overlay_);
    lv_label_set_text(qr_hint_, "ESC / Menu: Close");
    lv_obj_set_style_text_font(qr_hint_, &lv_font_montserrat_10, 0);
    lv_obj_align(qr_hint_, LV_ALIGN_TOP_RIGHT, -8, 5);

    struct QrLink {
        const char* label;
        const char* url;
    };
    const std::array<QrLink, 3> qr_links{{
        {"eBay", "https://www.ebay.com/str/coreymillia2012?_trksid=p4429486.m168239.l149086"},
        {"YouTube", "https://www.youtube.com/@coreymillia"},
        {"GitHub", "https://github.com/Coreymillia/OTRZero"},
    }};
    for (std::size_t i = 0; i < qr_panels_.size(); ++i) {
        lv_obj_t* panel = lv_obj_create(qr_overlay_);
        lv_obj_remove_style_all(panel);
        lv_obj_set_size(panel, 100, 126);
        lv_obj_set_pos(panel, 7 + static_cast<int>(i) * 102, 24);
        lv_obj_set_style_radius(panel, 6, 0);
        lv_obj_set_style_border_width(panel, 1, 0);
        lv_obj_set_style_pad_all(panel, 0, 0);
        lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t* qr = lv_qrcode_create(panel);
        lv_obj_set_style_border_width(qr, 0, 0);
        lv_obj_set_style_pad_all(qr, 0, 0);
        lv_qrcode_set_size(qr, 88);
        lv_qrcode_set_dark_color(qr, lv_color_black());
        lv_qrcode_set_light_color(qr, lv_color_white());
        lv_obj_align(qr, LV_ALIGN_TOP_MID, 0, 6);
        const std::string url = qr_links[i].url;
        (void)lv_qrcode_update(qr, url.c_str(), static_cast<std::uint32_t>(url.size()));

        lv_obj_t* label = lv_label_create(panel);
        lv_label_set_text(label, qr_links[i].label);
        lv_obj_set_style_text_font(label, &lv_font_montserrat_10, 0);
        lv_obj_align(label, LV_ALIGN_BOTTOM_MID, 0, -4);

        qr_panels_[i] = panel;
        qr_labels_[i] = label;
    }

    help_overlay_ = lv_obj_create(root_);
    lv_obj_remove_style_all(help_overlay_);
    lv_obj_set_size(help_overlay_, kScreenWidth, kScreenHeight);
    lv_obj_clear_flag(help_overlay_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(help_overlay_, LV_OBJ_FLAG_HIDDEN);

    help_title_ = lv_label_create(help_overlay_);
    lv_label_set_text(help_title_, "Help");
    lv_obj_set_style_text_font(help_title_, &lv_font_montserrat_12, 0);
    lv_obj_align(help_title_, LV_ALIGN_TOP_LEFT, 8, 4);

    help_hint_ = lv_label_create(help_overlay_);
    lv_label_set_text(help_hint_, "H / ESC: Close");
    lv_obj_set_style_text_font(help_hint_, &lv_font_montserrat_10, 0);
    lv_obj_align(help_hint_, LV_ALIGN_TOP_RIGHT, -8, 5);

    help_left_ = lv_label_create(help_overlay_);
    lv_label_set_text(help_left_,
                      "F / X      Select station\n"
                      "Enter/Q    Play / Stop\n"
                      "Space      Play / Pause\n"
                      "W / E      Prev / Next\n"
                      "Esc        Stop / Exit\n"
                      "Bksp       Delete (stop)");
    lv_obj_set_style_text_font(help_left_, &lv_font_montserrat_10, 0);
    lv_obj_align(help_left_, LV_ALIGN_TOP_LEFT, 10, 26);

    help_right_ = lv_label_create(help_overlay_);
    lv_label_set_text(help_right_,
                      "A / S / D  Mute / Vol -/+\n"
                      "Z / C      Change view\n"
                      "J          Search stations\n"
                      "G / Fn+U   Tetris game\n"
                      "Tab/Menu   Settings\n"
                      "H          This help\n"
                      "Saver      Settings > Saver");
    lv_obj_set_style_text_font(help_right_, &lv_font_montserrat_10, 0);
    lv_obj_align(help_right_, LV_ALIGN_TOP_LEFT, 168, 26);

    station_ = lv_label_create(root_);
    lv_label_set_text(station_, "1940s Radio");
    lv_obj_set_style_text_font(station_, &lv_font_montserrat_14, 0);
    lv_obj_align(station_, LV_ALIGN_TOP_LEFT, 8, 31);

    radio_panel_ = lv_obj_create(root_);
    lv_obj_remove_style_all(radio_panel_);
    lv_obj_set_size(radio_panel_, kRadioViewWidth, kRadioViewHeight);
    lv_obj_align(radio_panel_, LV_ALIGN_TOP_LEFT, 0, kHeaderHeight);
    lv_obj_clear_flag(radio_panel_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(radio_panel_, LV_OBJ_FLAG_HIDDEN);

    radio_buffer_.resize(static_cast<std::size_t>(kRadioViewWidth) * static_cast<std::size_t>(kRadioViewHeight));
    radio_canvas_ = lv_canvas_create(radio_panel_);
    lv_obj_remove_style_all(radio_canvas_);
    lv_obj_set_size(radio_canvas_, kRadioViewWidth, kRadioViewHeight);
    lv_obj_align(radio_canvas_, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_clear_flag(radio_canvas_, LV_OBJ_FLAG_SCROLLABLE);
    lv_canvas_set_buffer(radio_canvas_, radio_buffer_.data(), kRadioViewWidth, kRadioViewHeight,
                         LV_COLOR_FORMAT_RGB565);

    radio_frequency_ = lv_label_create(radio_panel_);
    lv_label_set_text(radio_frequency_, "SW 11.780 MHz");
    lv_obj_set_style_text_font(radio_frequency_, &lv_font_montserrat_10, 0);
    lv_obj_align(radio_frequency_, LV_ALIGN_TOP_LEFT, 16, 14);

    radio_station_ = lv_label_create(radio_panel_);
    lv_label_set_text(radio_station_, "1940s Radio");
    lv_label_set_long_mode(radio_station_, LV_LABEL_LONG_DOT);
    lv_obj_set_width(radio_station_, 178);
    lv_obj_set_style_text_font(radio_station_, &lv_font_montserrat_16, 0);
    lv_obj_align(radio_station_, LV_ALIGN_TOP_LEFT, 14, 80);

    radio_meta_ = lv_label_create(radio_panel_);
    lv_label_set_text(radio_meta_, "Stopped • 1/1");
    lv_obj_set_style_text_font(radio_meta_, &lv_font_montserrat_10, 0);
    lv_obj_align(radio_meta_, LV_ALIGN_TOP_LEFT, 14, 101);

    radio_hint_ = lv_label_create(radio_panel_);
    lv_label_set_text(radio_hint_, "F/X tune  Z/C view  Enter play");
    lv_obj_set_style_text_font(radio_hint_, &lv_font_montserrat_10, 0);
    lv_obj_align(radio_hint_, LV_ALIGN_TOP_LEFT, 14, 121);

    now_panel_ = lv_obj_create(root_);
    lv_obj_remove_style_all(now_panel_);
    lv_obj_set_size(now_panel_, kScreenWidth, kScreenHeight - kHeaderHeight);
    lv_obj_set_pos(now_panel_, 0, kHeaderHeight);
    lv_obj_clear_flag(now_panel_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(now_panel_, LV_OBJ_FLAG_HIDDEN);

    now_avatar_ = lv_obj_create(now_panel_);
    lv_obj_remove_style_all(now_avatar_);
    lv_obj_set_size(now_avatar_, 68, 68);
    lv_obj_set_pos(now_avatar_, 10, 12);
    lv_obj_set_style_radius(now_avatar_, 12, 0);
    lv_obj_set_style_border_width(now_avatar_, 1, 0);
    lv_obj_clear_flag(now_avatar_, LV_OBJ_FLAG_SCROLLABLE);

    now_avatar_label_ = lv_label_create(now_avatar_);
    lv_label_set_text(now_avatar_label_, "OTR");
    lv_obj_set_style_text_font(now_avatar_label_, &lv_font_montserrat_16, 0);
    lv_obj_center(now_avatar_label_);

    now_title_ = lv_label_create(now_panel_);
    lv_label_set_text(now_title_, "1940s Radio");
    lv_label_set_long_mode(now_title_, LV_LABEL_LONG_DOT);
    lv_obj_set_width(now_title_, 222);
    lv_obj_set_style_text_font(now_title_, &lv_font_montserrat_16, 0);
    lv_obj_align(now_title_, LV_ALIGN_TOP_LEFT, 90, 8);

    now_state_ = lv_label_create(now_panel_);
    lv_label_set_text(now_state_, "STOPPED");
    lv_obj_set_style_text_font(now_state_, &lv_font_montserrat_10, 0);
    lv_obj_align(now_state_, LV_ALIGN_TOP_LEFT, 90, 30);

    now_meta_ = lv_label_create(now_panel_);
    lv_label_set_text(now_meta_, "");
    lv_label_set_long_mode(now_meta_, LV_LABEL_LONG_DOT);
    lv_obj_set_width(now_meta_, 222);
    lv_obj_set_style_text_font(now_meta_, &lv_font_montserrat_10, 0);
    lv_obj_align(now_meta_, LV_ALIGN_TOP_LEFT, 90, 44);

    now_fav_ = lv_label_create(now_panel_);
    lv_label_set_text(now_fav_, "");
    lv_obj_set_style_text_font(now_fav_, &lv_font_montserrat_10, 0);
    lv_obj_align(now_fav_, LV_ALIGN_TOP_LEFT, 90, 58);

    now_spectrum_buffer_.resize(300 * 30);
    now_spectrum_ = lv_canvas_create(now_panel_);
    lv_obj_remove_style_all(now_spectrum_);
    lv_obj_set_size(now_spectrum_, 300, 30);
    lv_obj_set_pos(now_spectrum_, 10, 90);
    lv_obj_clear_flag(now_spectrum_, LV_OBJ_FLAG_SCROLLABLE);
    lv_canvas_set_buffer(now_spectrum_, now_spectrum_buffer_.data(), 300, 30, LV_COLOR_FORMAT_RGB565);

    now_volume_label_ = lv_label_create(now_panel_);
    lv_label_set_text(now_volume_label_, "Vol 50%");
    lv_obj_set_style_text_font(now_volume_label_, &lv_font_montserrat_10, 0);
    lv_obj_align(now_volume_label_, LV_ALIGN_TOP_LEFT, 10, 126);

    now_volume_bar_ = lv_bar_create(now_panel_);
    lv_obj_set_size(now_volume_bar_, 160, 8);
    lv_bar_set_range(now_volume_bar_, 0, 100);
    lv_bar_set_value(now_volume_bar_, 50, LV_ANIM_OFF);
    lv_obj_align(now_volume_bar_, LV_ALIGN_TOP_LEFT, 70, 128);

    now_hint_ = lv_label_create(now_panel_);
    lv_label_set_text(now_hint_, "Z/C view");
    lv_obj_set_style_text_font(now_hint_, &lv_font_montserrat_10, 0);
    lv_obj_align(now_hint_, LV_ALIGN_TOP_RIGHT, -10, 125);

    win_panel_ = lv_obj_create(root_);
    lv_obj_remove_style_all(win_panel_);
    lv_obj_set_size(win_panel_, kScreenWidth, kScreenHeight - kHeaderHeight);
    lv_obj_set_pos(win_panel_, 0, kHeaderHeight);
    lv_obj_clear_flag(win_panel_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(win_panel_, LV_OBJ_FLAG_HIDDEN);

    win_lcd_ = lv_obj_create(win_panel_);
    lv_obj_remove_style_all(win_lcd_);
    lv_obj_set_size(win_lcd_, 304, 64);
    lv_obj_set_pos(win_lcd_, 8, 4);
    lv_obj_set_style_radius(win_lcd_, 4, 0);
    lv_obj_set_style_border_width(win_lcd_, 1, 0);
    lv_obj_set_style_pad_all(win_lcd_, 0, 0);
    lv_obj_clear_flag(win_lcd_, LV_OBJ_FLAG_SCROLLABLE);

    win_clip_ = lv_obj_create(win_lcd_);
    lv_obj_remove_style_all(win_clip_);
    lv_obj_set_size(win_clip_, 186, 18);
    lv_obj_set_pos(win_clip_, 6, 4);
    lv_obj_clear_flag(win_clip_, LV_OBJ_FLAG_SCROLLABLE);

    win_marquee_ = lv_label_create(win_clip_);
    lv_label_set_text(win_marquee_, "1940s Radio");
    lv_label_set_long_mode(win_marquee_, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(win_marquee_, LV_SIZE_CONTENT);
    lv_obj_set_style_text_font(win_marquee_, &lv_font_montserrat_14, 0);
    lv_obj_set_pos(win_marquee_, 0, 0);

    win_state_ = lv_label_create(win_lcd_);
    lv_label_set_text(win_state_, "STOPPED");
    lv_obj_set_style_text_font(win_state_, &lv_font_montserrat_10, 0);
    lv_obj_align(win_state_, LV_ALIGN_TOP_RIGHT, -8, 5);

    win_meta_ = lv_label_create(win_lcd_);
    lv_label_set_text(win_meta_, "");
    lv_label_set_long_mode(win_meta_, LV_LABEL_LONG_DOT);
    lv_obj_set_width(win_meta_, 190);
    lv_obj_set_style_text_font(win_meta_, &lv_font_montserrat_10, 0);
    lv_obj_align(win_meta_, LV_ALIGN_TOP_LEFT, 6, 24);

    win_spectrum_buffer_.resize(288 * 22);
    win_spectrum_ = lv_canvas_create(win_lcd_);
    lv_obj_remove_style_all(win_spectrum_);
    lv_obj_set_size(win_spectrum_, 288, 22);
    lv_obj_set_pos(win_spectrum_, 8, 38);
    lv_obj_clear_flag(win_spectrum_, LV_OBJ_FLAG_SCROLLABLE);
    lv_canvas_set_buffer(win_spectrum_, win_spectrum_buffer_.data(), 288, 22, LV_COLOR_FORMAT_RGB565);

    win_prev_ = lv_label_create(win_panel_);
    lv_label_set_text(win_prev_, LV_SYMBOL_PREV);
    lv_obj_set_style_text_font(win_prev_, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(win_prev_, 104, 76);

    win_play_ = lv_label_create(win_panel_);
    lv_label_set_text(win_play_, LV_SYMBOL_PLAY);
    lv_obj_set_style_text_font(win_play_, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(win_play_, 134, 76);

    win_stop_ = lv_label_create(win_panel_);
    lv_label_set_text(win_stop_, LV_SYMBOL_STOP);
    lv_obj_set_style_text_font(win_stop_, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(win_stop_, 164, 76);

    win_next_ = lv_label_create(win_panel_);
    lv_label_set_text(win_next_, LV_SYMBOL_NEXT);
    lv_obj_set_style_text_font(win_next_, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(win_next_, 194, 76);

    win_volume_label_ = lv_label_create(win_panel_);
    lv_label_set_text(win_volume_label_, "VOL");
    lv_obj_set_style_text_font(win_volume_label_, &lv_font_montserrat_10, 0);
    lv_obj_set_pos(win_volume_label_, 10, 102);

    win_volume_bar_ = lv_bar_create(win_panel_);
    lv_obj_set_size(win_volume_bar_, 190, 8);
    lv_bar_set_range(win_volume_bar_, 0, 100);
    lv_bar_set_value(win_volume_bar_, 50, LV_ANIM_OFF);
    lv_obj_set_pos(win_volume_bar_, 44, 105);

    win_volume_value_ = lv_label_create(win_panel_);
    lv_label_set_text(win_volume_value_, "50%");
    lv_obj_set_style_text_font(win_volume_value_, &lv_font_montserrat_10, 0);
    lv_obj_align(win_volume_value_, LV_ALIGN_TOP_RIGHT, -10, 102);

    win_hint_ = lv_label_create(win_panel_);
    lv_label_set_text(win_hint_, "j search   H help   Z/C next view");
    lv_obj_set_style_text_font(win_hint_, &lv_font_montserrat_10, 0);
    lv_obj_align(win_hint_, LV_ALIGN_BOTTOM_MID, 0, -2);

    deck_panel_ = lv_obj_create(root_);
    lv_obj_remove_style_all(deck_panel_);
    lv_obj_set_size(deck_panel_, kScreenWidth, kScreenHeight - kHeaderHeight);
    lv_obj_set_pos(deck_panel_, 0, kHeaderHeight);
    lv_obj_clear_flag(deck_panel_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(deck_panel_, LV_OBJ_FLAG_HIDDEN);

    deck_shell_ = lv_obj_create(deck_panel_);
    lv_obj_remove_style_all(deck_shell_);
    lv_obj_set_size(deck_shell_, 304, 100);
    lv_obj_set_pos(deck_shell_, 8, 4);
    lv_obj_set_style_radius(deck_shell_, 7, 0);
    lv_obj_set_style_border_width(deck_shell_, 1, 0);
    lv_obj_clear_flag(deck_shell_, LV_OBJ_FLAG_SCROLLABLE);

    deck_label_strip_ = lv_obj_create(deck_panel_);
    lv_obj_remove_style_all(deck_label_strip_);
    lv_obj_set_size(deck_label_strip_, 292, 20);
    lv_obj_set_pos(deck_label_strip_, 14, 10);
    lv_obj_set_style_radius(deck_label_strip_, 4, 0);
    lv_obj_set_style_border_width(deck_label_strip_, 1, 0);
    lv_obj_clear_flag(deck_label_strip_, LV_OBJ_FLAG_SCROLLABLE);

    deck_title_ = lv_label_create(deck_panel_);
    lv_label_set_text(deck_title_, "1940s Radio");
    lv_label_set_long_mode(deck_title_, LV_LABEL_LONG_DOT);
    lv_obj_set_width(deck_title_, 168);
    lv_obj_set_style_text_font(deck_title_, &lv_font_montserrat_12, 0);
    lv_obj_set_pos(deck_title_, 22, 13);

    deck_counter_ = lv_label_create(deck_panel_);
    lv_label_set_text(deck_counter_, "1/18");
    lv_obj_set_style_text_font(deck_counter_, &lv_font_montserrat_10, 0);
    lv_obj_set_pos(deck_counter_, 194, 15);

    deck_state_ = lv_label_create(deck_panel_);
    lv_label_set_text(deck_state_, "STOPPED");
    lv_obj_set_style_text_font(deck_state_, &lv_font_montserrat_10, 0);
    lv_obj_align(deck_state_, LV_ALIGN_TOP_RIGHT, -22, 15);

    deck_window_buffer_.resize(272 * 44);
    deck_window_ = lv_canvas_create(deck_panel_);
    lv_obj_remove_style_all(deck_window_);
    lv_obj_set_size(deck_window_, 272, 44);
    lv_obj_set_pos(deck_window_, 24, 36);
    lv_obj_clear_flag(deck_window_, LV_OBJ_FLAG_SCROLLABLE);
    lv_canvas_set_buffer(deck_window_, deck_window_buffer_.data(), 272, 44, LV_COLOR_FORMAT_RGB565);

    deck_prev_ = lv_label_create(deck_panel_);
    lv_label_set_text(deck_prev_, LV_SYMBOL_PREV);
    lv_obj_set_style_text_font(deck_prev_, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(deck_prev_, 104, 108);

    deck_play_ = lv_label_create(deck_panel_);
    lv_label_set_text(deck_play_, LV_SYMBOL_PLAY);
    lv_obj_set_style_text_font(deck_play_, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(deck_play_, 134, 108);

    deck_stop_ = lv_label_create(deck_panel_);
    lv_label_set_text(deck_stop_, LV_SYMBOL_STOP);
    lv_obj_set_style_text_font(deck_stop_, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(deck_stop_, 164, 108);

    deck_next_ = lv_label_create(deck_panel_);
    lv_label_set_text(deck_next_, LV_SYMBOL_NEXT);
    lv_obj_set_style_text_font(deck_next_, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(deck_next_, 194, 108);

    deck_hint_ = lv_label_create(deck_panel_);
    lv_label_set_text(deck_hint_, "j search   H help   Z/C next view");
    lv_obj_set_style_text_font(deck_hint_, &lv_font_montserrat_10, 0);
    lv_obj_align(deck_hint_, LV_ALIGN_BOTTOM_MID, 0, -2);

    screensaver_panel_ = lv_obj_create(root_);
    lv_obj_remove_style_all(screensaver_panel_);
    lv_obj_set_size(screensaver_panel_, kScreenWidth, kScreenHeight);
    lv_obj_clear_flag(screensaver_panel_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(screensaver_panel_, LV_OBJ_FLAG_HIDDEN);

    screensaver_buffer_.resize(static_cast<std::size_t>(kScreenWidth) * static_cast<std::size_t>(kScreenHeight));
    screensaver_canvas_ = lv_canvas_create(screensaver_panel_);
    lv_obj_remove_style_all(screensaver_canvas_);
    lv_obj_set_size(screensaver_canvas_, kScreenWidth, kScreenHeight);
    lv_obj_align(screensaver_canvas_, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_clear_flag(screensaver_canvas_, LV_OBJ_FLAG_SCROLLABLE);
    lv_canvas_set_buffer(screensaver_canvas_, screensaver_buffer_.data(), kScreenWidth, kScreenHeight,
                         LV_COLOR_FORMAT_RGB565);

    message_ = lv_label_create(root_);
    lv_label_set_text(message_, "Ready.");
    lv_obj_set_style_text_font(message_, &lv_font_montserrat_12, 0);
    lv_obj_align(message_, LV_ALIGN_TOP_LEFT, 8, 143);

    footer_ = lv_label_create(root_);
    lv_label_set_text(footer_, "Tab | j search | H help | Z/C view | Bksp del");
    lv_obj_set_style_text_font(footer_, &lv_font_montserrat_10, 0);
    lv_obj_align(footer_, LV_ALIGN_BOTTOM_LEFT, 8, -1);

    volume_overlay_ = lv_obj_create(root_);
    lv_obj_remove_style_all(volume_overlay_);
    lv_obj_set_size(volume_overlay_, kVolumeOverlayWidth, kVolumeOverlayHeight);
    lv_obj_set_style_radius(volume_overlay_, 6, 0);
    lv_obj_set_style_pad_all(volume_overlay_, 4, 0);
    lv_obj_clear_flag(volume_overlay_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(volume_overlay_, LV_OBJ_FLAG_HIDDEN);

    volume_label_ = lv_label_create(volume_overlay_);
    lv_label_set_text(volume_label_, "Volume 50%");
    lv_obj_set_style_text_font(volume_label_, &lv_font_montserrat_10, 0);
    lv_obj_align(volume_label_, LV_ALIGN_TOP_MID, 0, -1);

    volume_bar_ = lv_bar_create(volume_overlay_);
    lv_obj_set_size(volume_bar_, kVolumeOverlayWidth - 12, 8);
    lv_bar_set_range(volume_bar_, 0, kVolumeMax);
    lv_bar_set_value(volume_bar_, 50, LV_ANIM_OFF);
    lv_obj_align(volume_bar_, LV_ALIGN_BOTTOM_MID, 0, 0);

    for (std::size_t i = 0; i < rows_.size(); ++i) {
        rows_[i].container = lv_obj_create(root_);
        lv_obj_remove_style_all(rows_[i].container);
        lv_obj_set_size(rows_[i].container, kListWidth, kRowHeight);
        lv_obj_set_style_radius(rows_[i].container, 4, 0);
        lv_obj_set_style_border_width(rows_[i].container, 0, 0);
        lv_obj_set_style_pad_left(rows_[i].container, 0, 0);
        lv_obj_set_style_pad_right(rows_[i].container, 0, 0);
        lv_obj_set_style_pad_top(rows_[i].container, 0, 0);
        lv_obj_set_style_pad_bottom(rows_[i].container, 0, 0);
        lv_obj_clear_flag(rows_[i].container, LV_OBJ_FLAG_SCROLLABLE);

        rows_[i].index = lv_label_create(rows_[i].container);
        lv_obj_set_style_text_font(rows_[i].index, &lv_font_montserrat_10, 0);
        lv_obj_align(rows_[i].index, LV_ALIGN_LEFT_MID, 6, 0);

        rows_[i].name = lv_label_create(rows_[i].container);
        lv_label_set_long_mode(rows_[i].name, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(rows_[i].name, &lv_font_montserrat_12, 0);
        lv_obj_align(rows_[i].name, LV_ALIGN_LEFT_MID, 36, 0);
    }

    if (!tetris_.create(root_, kHeaderHeight, [this]() { closeTetris(); })) {
        return false;
    }

    syncSettingsVisibility();
    syncSearchVisibility();
    syncDeleteConfirmVisibility();
    syncQrOverlayVisibility();
    syncHelpVisibility();
    syncViewVisibility();
    syncSettingsLabels();
    syncSearchLabels();
    syncDeleteConfirmLabels();
    syncScreensaverState();
    applyTheme();
    return true;
}

void OtrDeviceScreen::destroy()
{
    if (root_) {
        lv_obj_delete(root_);
    }
    root_ = nullptr;
    tetris_.destroy();
    game_active_ = false;
    game_return_to_settings_ = false;
    header_ = nullptr;
    title_ = nullptr;
    state_ = nullptr;
    settings_button_ = nullptr;
    battery_frame_ = nullptr;
    battery_fill_ = nullptr;
    battery_tip_ = nullptr;
    battery_label_ = nullptr;
    battery_charge_ = nullptr;
    settings_panel_ = nullptr;
    settings_title_ = nullptr;
    settings_view_row_ = nullptr;
    settings_theme_row_ = nullptr;
    settings_screensaver_row_ = nullptr;
    settings_timeout_row_ = nullptr;
    settings_url_row_ = nullptr;
    settings_search_row_ = nullptr;
    settings_qr_row_ = nullptr;
    settings_games_row_ = nullptr;
    settings_games_label_ = nullptr;
    settings_games_value_ = nullptr;
    settings_view_value_ = nullptr;
    settings_theme_value_ = nullptr;
    settings_screensaver_value_ = nullptr;
    settings_timeout_value_ = nullptr;
    settings_url_label_ = nullptr;
    settings_url_value_ = nullptr;
    settings_url_editor_ = nullptr;
    settings_search_value_ = nullptr;
    settings_qr_value_ = nullptr;
    settings_view_label_ = nullptr;
    settings_theme_label_ = nullptr;
    settings_screensaver_label_ = nullptr;
    settings_timeout_label_ = nullptr;
    settings_search_label_ = nullptr;
    settings_qr_label_ = nullptr;
    settings_status_ = nullptr;
    settings_close_ = nullptr;
    settings_button_label_ = nullptr;
    settings_close_label_ = nullptr;
    station_ = nullptr;
    message_ = nullptr;
    footer_ = nullptr;
    volume_overlay_ = nullptr;
    volume_label_ = nullptr;
    volume_bar_ = nullptr;
    radio_panel_ = nullptr;
    radio_canvas_ = nullptr;
    radio_station_ = nullptr;
    radio_meta_ = nullptr;
    radio_frequency_ = nullptr;
    radio_hint_ = nullptr;
    now_panel_ = nullptr;
    now_avatar_ = nullptr;
    now_avatar_label_ = nullptr;
    now_title_ = nullptr;
    now_state_ = nullptr;
    now_meta_ = nullptr;
    now_fav_ = nullptr;
    now_volume_label_ = nullptr;
    now_volume_bar_ = nullptr;
    now_hint_ = nullptr;
    win_panel_ = nullptr;
    win_lcd_ = nullptr;
    win_clip_ = nullptr;
    win_marquee_ = nullptr;
    win_state_ = nullptr;
    win_meta_ = nullptr;
    win_spectrum_ = nullptr;
    win_prev_ = nullptr;
    win_play_ = nullptr;
    win_stop_ = nullptr;
    win_next_ = nullptr;
    win_volume_label_ = nullptr;
    win_volume_bar_ = nullptr;
    win_volume_value_ = nullptr;
    win_hint_ = nullptr;
    deck_panel_ = nullptr;
    deck_shell_ = nullptr;
    deck_label_strip_ = nullptr;
    deck_title_ = nullptr;
    deck_counter_ = nullptr;
    deck_state_ = nullptr;
    deck_window_ = nullptr;
    deck_prev_ = nullptr;
    deck_play_ = nullptr;
    deck_stop_ = nullptr;
    deck_next_ = nullptr;
    deck_hint_ = nullptr;
    deck_window_buffer_.clear();
    deck_window_buffer_.shrink_to_fit();
    deck_last_frame_ = {};
    deck_start_ = {};
    win_spectrum_buffer_.clear();
    win_spectrum_buffer_.shrink_to_fit();
    win_spectrum_last_frame_ = {};
    now_spectrum_ = nullptr;
    now_spectrum_buffer_.clear();
    now_spectrum_buffer_.shrink_to_fit();
    now_spectrum_last_frame_ = {};
    radio_buffer_.clear();
    radio_buffer_.shrink_to_fit();
    radio_last_frame_ = {};
    radio_has_rendered_ = false;
    radio_last_theme_ = ThemePreset::Console;
    radio_last_station_index_ = -1;
    radio_last_station_count_ = -1;
    radio_last_state_ = PlaybackState::Stopped;
    radio_last_volume_ = -1;
    radio_last_muted_ = false;
    audio_reactor_.stop();
    screensaver_panel_ = nullptr;
    screensaver_canvas_ = nullptr;
    screensaver_buffer_.clear();
    screensaver_buffer_.shrink_to_fit();
    screensaver_last_frame_ = {};
    search_panel_ = nullptr;
    search_title_ = nullptr;
    search_query_row_ = nullptr;
    search_query_label_ = nullptr;
    search_query_value_ = nullptr;
    search_filter_row_ = nullptr;
    search_filter_label_ = nullptr;
    search_filter_value_ = nullptr;
    search_hint_ = nullptr;
    search_status_ = nullptr;
    search_results_panel_ = nullptr;
    search_results_title_ = nullptr;
    search_results_status_ = nullptr;
    delete_panel_ = nullptr;
    delete_title_ = nullptr;
    delete_station_ = nullptr;
    delete_hint_ = nullptr;
    help_overlay_ = nullptr;
    help_title_ = nullptr;
    help_hint_ = nullptr;
    help_left_ = nullptr;
    help_right_ = nullptr;
    qr_overlay_ = nullptr;
    qr_title_ = nullptr;
    qr_hint_ = nullptr;
    qr_panels_ = {};
    qr_labels_ = {};
    rows_ = {};
    search_rows_ = {};
    search_client_.cancel();
    search_mode_ = SearchMode::Closed;
    search_focus_ = SearchFocus::Query;
    search_use_otr_preset_ = true;
    search_loading_ = false;
    search_query_.clear();
    search_status_text_.clear();
    search_results_.clear();
    search_selected_ = 0;
    delete_confirm_visible_ = false;
    qr_overlay_visible_ = false;
    help_visible_ = false;
    delete_target_key_.clear();
    delete_target_name_.clear();
    settings_visible_ = false;
    custom_url_editing_ = false;
    screensaver_mode_ = ScreensaverMode::Scope;
    screensaver_active_ = false;
    game_active_ = false;
    game_return_to_settings_ = false;
    custom_url_draft_.clear();
    view_mode_ = ViewMode::List;
    theme_ = ThemePreset::Console;
    screensaver_timeout_ = ScreensaverTimeout::Seconds30;
    settings_focus_ = SettingsItem::View;
    last_activity_ = {};
}

void OtrDeviceScreen::noteActivity()
{
    last_activity_ = std::chrono::steady_clock::now();
    if (screensaver_active_) {
        screensaver_active_ = false;
        syncScreensaverState();
    }
}

void OtrDeviceScreen::toggleScreensaver()
{
    if (screensaver_mode_ == ScreensaverMode::Off) {
        screensaver_active_ = false;
        syncScreensaverState();
        return;
    }

    screensaver_active_ = !screensaver_active_;
    last_activity_ = std::chrono::steady_clock::now();
    syncScreensaverState();
}

void OtrDeviceScreen::setScreensaverEnabled(bool enabled)
{
    screensaver_mode_ = enabled ? (screensaver_mode_ == ScreensaverMode::Off ? ScreensaverMode::Scope : screensaver_mode_)
                                : ScreensaverMode::Off;
    if (screensaver_mode_ == ScreensaverMode::Off) {
        screensaver_active_ = false;
        syncScreensaverState();
    }
    noteActivity();
    syncSettingsLabels();
}

void OtrDeviceScreen::cycleScreensaverMode(int delta)
{
    constexpr int kModeCount = 13;
    int index = static_cast<int>(screensaver_mode_);
    index = (index + delta + kModeCount) % kModeCount;
    screensaver_mode_ = static_cast<ScreensaverMode>(index);

    if (screensaver_mode_ == ScreensaverMode::Off) {
        screensaver_active_ = false;
        syncScreensaverState();
    }

    noteActivity();
    syncSettingsLabels();
    syncSettingsFocus();
}

void OtrDeviceScreen::cycleScreensaverTimeout()
{
    switch (screensaver_timeout_) {
        case ScreensaverTimeout::Off: screensaver_timeout_ = ScreensaverTimeout::Seconds15; break;
        case ScreensaverTimeout::Seconds15: screensaver_timeout_ = ScreensaverTimeout::Seconds30; break;
        case ScreensaverTimeout::Seconds30: screensaver_timeout_ = ScreensaverTimeout::Minutes1; break;
        case ScreensaverTimeout::Minutes1: screensaver_timeout_ = ScreensaverTimeout::Minutes5; break;
        case ScreensaverTimeout::Minutes5: screensaver_timeout_ = ScreensaverTimeout::Off; break;
    }
    noteActivity();
    syncSettingsLabels();
    syncSettingsFocus();
}

void OtrDeviceScreen::toggleSettings()
{
    showSettings(!settings_visible_);
}

void OtrDeviceScreen::showSettings(bool visible)
{
    settings_visible_ = visible;
    if (settings_visible_) {
        settings_focus_ = SettingsItem::View;
        custom_url_editing_ = false;
        custom_url_draft_.clear();
    } else {
        custom_url_editing_ = false;
    }
    syncSettingsVisibility();
    syncCustomUrlEditor();
    syncSettingsLabels();
    syncSettingsFocus();
}

void OtrDeviceScreen::cycleView(int delta)
{
    constexpr int kViewCount = 5;
    int index = static_cast<int>(view_mode_);
    index = (index + delta + kViewCount) % kViewCount;
    view_mode_ = static_cast<ViewMode>(index);
    radio_last_frame_ = {};
    radio_has_rendered_ = false;
    now_spectrum_last_frame_ = {};
    win_spectrum_last_frame_ = {};
    win_marquee_start_ = std::chrono::steady_clock::now();
    deck_last_frame_ = {};
    deck_start_ = std::chrono::steady_clock::now();
    syncAudioReactor();
    syncViewVisibility();
    syncSettingsLabels();
    syncSettingsFocus();
    applyTheme();
}

void OtrDeviceScreen::openTetris()
{
    if (game_active_ || !tetris_.panel()) {
        return;
    }
    game_return_to_settings_ = settings_visible_ && !searchVisible() && !qr_overlay_visible_;
    if (help_visible_) {
        help_visible_ = false;
        syncHelpVisibility();
    }
    if (qr_overlay_visible_) {
        closeQrOverlay();
    }
    if (delete_confirm_visible_) {
        closeDeleteConfirm();
    }
    if (searchVisible()) {
        closeSearch(false);
    }
    if (settings_visible_) {
        showSettings(false);
    }
    if (screensaver_active_) {
        screensaver_active_ = false;
        syncScreensaverState();
    }
    game_active_ = true;
    noteActivity();
    tetris_.open();
    lv_obj_move_foreground(tetris_.panel());
    syncAudioReactor();
    syncViewVisibility();
    syncSettingsVisibility();
    syncSettingsLabels();
    syncSettingsFocus();
    applyTheme();
}

void OtrDeviceScreen::closeTetris()
{
    if (!game_active_) {
        return;
    }
    game_active_ = false;
    tetris_.close();
    const bool return_to_settings = game_return_to_settings_;
    game_return_to_settings_ = false;
    noteActivity();
    syncAudioReactor();
    if (return_to_settings) {
        showSettings(true);
    } else {
        syncViewVisibility();
        syncSettingsVisibility();
    }
    applyTheme();
}

void OtrDeviceScreen::handleTetrisKey(std::uint32_t key, bool pressed)
{
    if (!game_active_) {
        return;
    }
    if (pressed) {
        noteActivity();
    }
    tetris_.handleKey(key, pressed);
}

void OtrDeviceScreen::cycleTheme()
{
    switch (theme_) {
        case ThemePreset::Console: theme_ = ThemePreset::Classic; break;
        case ThemePreset::Classic: theme_ = ThemePreset::Amber; break;
        case ThemePreset::Amber: theme_ = ThemePreset::Forest; break;
        case ThemePreset::Forest: theme_ = ThemePreset::Indigo; break;
        case ThemePreset::Indigo: theme_ = ThemePreset::Rose; break;
        case ThemePreset::Rose: theme_ = ThemePreset::Console; break;
    }
    syncSettingsLabels();
    syncSettingsFocus();
    applyTheme();
}

bool OtrDeviceScreen::handleSettingsKey(std::uint32_t key, PlaybackModel& playback)
{
    if (!settings_visible_) {
        return false;
    }

    if (custom_url_editing_) {
        if (key == device_key::Escape || key == device_key::Menu) {
            custom_url_editing_ = false;
            custom_url_draft_.clear();
            syncCustomUrlEditor();
            syncSettingsLabels();
            syncSettingsFocus();
            return true;
        }
        if (key == device_key::Enter) {
            if (!custom_url_draft_.empty()) {
                playback.addCustomStation(custom_url_draft_);
            }
            custom_url_editing_ = false;
            custom_url_draft_.clear();
            syncCustomUrlEditor();
            syncSettingsLabels();
            syncSettingsFocus();
            return true;
        }
        if (key == device_key::Backspace) {
            if (!custom_url_draft_.empty()) {
                custom_url_draft_.pop_back();
                syncCustomUrlEditor();
            }
            return true;
        }
        if (key >= 32 && key <= 126) {
            if (custom_url_draft_.size() < 255) {
                custom_url_draft_.push_back(static_cast<char>(key));
                syncCustomUrlEditor();
            }
            return true;
        }
        return true;
    }

    auto moveFocus = [this](int delta) {
        int index = static_cast<int>(settings_focus_);
        const int count = 9;
        index = (index + delta + count) % count;
        settings_focus_ = static_cast<SettingsItem>(index);
    };

    if (key == device_key::Menu || key == device_key::Escape) {
        showSettings(false);
        return true;
    }
    if (key == device_key::Up) {
        moveFocus(-1);
        syncSettingsLabels();
        syncSettingsFocus();
        return true;
    }
    if (key == device_key::Down) {
        moveFocus(1);
        syncSettingsLabels();
        syncSettingsFocus();
        return true;
    }
    if (key == device_key::Left || key == device_key::Right || key == device_key::Enter) {
        switch (settings_focus_) {
            case SettingsItem::View:
                cycleView(key == device_key::Left ? -1 : 1);
                return true;
            case SettingsItem::Theme:
                cycleTheme();
                return true;
            case SettingsItem::Screensaver:
                cycleScreensaverMode(key == device_key::Left ? -1 : 1);
                return true;
            case SettingsItem::Timeout:
                cycleScreensaverTimeout();
                return true;
            case SettingsItem::Url:
                if (key == device_key::Enter) {
                    custom_url_editing_ = true;
                    custom_url_draft_.clear();
                    syncCustomUrlEditor();
                    syncSettingsLabels();
                    syncSettingsFocus();
                }
                return true;
            case SettingsItem::Search:
                if (key == device_key::Enter) {
                    openSearch(true);
                }
                return true;
            case SettingsItem::QrCodes:
                if (key == device_key::Enter) {
                    openQrOverlay();
                }
                return true;
            case SettingsItem::Games:
                if (key == device_key::Enter) {
                    openTetris();
                }
                return true;
            case SettingsItem::Back:
                showSettings(false);
                return true;
        }
    }

    return true;
}

void OtrDeviceScreen::syncSettingsVisibility()
{
    if (!settings_panel_) {
        return;
    }
    if (settings_visible_ && !searchVisible() && !qr_overlay_visible_ && !game_active_) {
        lv_obj_clear_flag(settings_panel_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(settings_panel_);
        lv_obj_align(settings_panel_, LV_ALIGN_CENTER, 0, 0);
    } else {
        lv_obj_add_flag(settings_panel_, LV_OBJ_FLAG_HIDDEN);
    }
}

void OtrDeviceScreen::syncViewVisibility()
{
    // While the screensaver or the Tetris game owns the screen keep every
    // view hidden (and never raise views above them).
    const bool hide_for_overlay = screensaver_active_ || game_active_;
    const bool list_view = !hide_for_overlay && view_mode_ == ViewMode::List;
    const bool radio_view = !hide_for_overlay && view_mode_ == ViewMode::Radio;
    const bool now_view = !hide_for_overlay && view_mode_ == ViewMode::NowPlaying;
    const bool win_view = !hide_for_overlay && view_mode_ == ViewMode::Winamp;
    const bool deck_view = !hide_for_overlay && view_mode_ == ViewMode::Deck;

    if (station_) {
        lv_obj_add_flag(station_, LV_OBJ_FLAG_HIDDEN);
    }

    if (radio_panel_) {
        if (radio_view) {
            lv_obj_clear_flag(radio_panel_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(radio_panel_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (now_panel_) {
        if (now_view) {
            lv_obj_clear_flag(now_panel_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(now_panel_);
        } else {
            lv_obj_add_flag(now_panel_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (win_panel_) {
        if (win_view) {
            lv_obj_clear_flag(win_panel_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(win_panel_);
        } else {
            lv_obj_add_flag(win_panel_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (deck_panel_) {
        if (deck_view) {
            lv_obj_clear_flag(deck_panel_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(deck_panel_);
        } else {
            lv_obj_add_flag(deck_panel_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (footer_) {
        if (list_view) {
            lv_obj_clear_flag(footer_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(footer_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (radio_station_) {
        if (radio_view) {
            lv_obj_clear_flag(radio_station_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(radio_station_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (radio_meta_) {
        if (radio_view) {
            lv_obj_clear_flag(radio_meta_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(radio_meta_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (radio_frequency_) {
        if (radio_view) {
            lv_obj_clear_flag(radio_frequency_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(radio_frequency_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (radio_hint_) {
        if (radio_view) {
            lv_obj_clear_flag(radio_hint_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(radio_hint_, LV_OBJ_FLAG_HIDDEN);
        }
    }

}


void OtrDeviceScreen::syncSettingsLabels()
{
    if (settings_view_value_) {
        lv_label_set_text(settings_view_value_, viewName(view_mode_));
    }
    if (settings_theme_value_) {
        lv_label_set_text(settings_theme_value_, themeName(theme_));
    }
    if (settings_screensaver_value_) {
        lv_label_set_text(settings_screensaver_value_, screensaverModeName(screensaver_mode_));
    }
    if (settings_timeout_value_) {
        lv_label_set_text(settings_timeout_value_, timeoutName(screensaver_timeout_));
    }
    if (settings_url_value_) {
        lv_label_set_text(settings_url_value_, custom_url_editing_ ? "Typing URL…" : "Press Enter to add");
    }
    if (settings_status_) {
        const char* status = nullptr;
        if (custom_url_editing_) {
            status = "Editing URL. Enter saves. Esc cancels.";
        } else {
            switch (settings_focus_) {
                case SettingsItem::View:
                    status = "View selected. Enter or Left/Right changes it.";
                    break;
                case SettingsItem::Theme:
                    status = "Theme selected. Enter or Left/Right cycles it.";
                    break;
                case SettingsItem::Screensaver:
                    status = screensaver_mode_ == ScreensaverMode::Off
                                 ? "Saver is off. Enter or Left/Right picks a mode."
                                 : "Saver selected. Enter or Left/Right changes it.";
                    break;
                case SettingsItem::Timeout:
                    status = "Timeout selected. Enter cycles it.";
                    break;
                case SettingsItem::Url:
                    status = "URL selected. Enter opens the editor.";
                    break;
                case SettingsItem::Search:
                    status = "Search selected. Enter opens station search.";
                    break;
                case SettingsItem::QrCodes:
                    status = "QR Codes selected. Enter opens.";
                    break;
                case SettingsItem::Games:
                    status = "Games selected. Enter launches Tetris.";
                    break;
                case SettingsItem::Back:
                    status = "Back selected. Enter closes settings.";
                    break;
            }
        }
        lv_label_set_text(settings_status_, status);
    }
    syncCustomUrlEditor();
}

void OtrDeviceScreen::syncSettingsFocus()
{
    if (!settings_panel_) {
        return;
    }

    const ThemeColors theme = themeInfo(theme_).colors;
    auto styleRow = [&](lv_obj_t* row, bool selected) {
        if (!row) {
            return;
        }
        lv_obj_set_style_bg_color(row, colorFromHex(selected ? theme.row_active : theme.panel), 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(row, colorFromHex(selected ? theme.accent : theme.panel_border), 0);
        lv_obj_set_style_border_width(row, selected ? 1 : 0, 0);
    };

    styleRow(settings_view_row_, settings_focus_ == SettingsItem::View);
    styleRow(settings_theme_row_, settings_focus_ == SettingsItem::Theme);
    styleRow(settings_screensaver_row_, settings_focus_ == SettingsItem::Screensaver);
    styleRow(settings_timeout_row_, settings_focus_ == SettingsItem::Timeout);
    styleRow(settings_url_row_, settings_focus_ == SettingsItem::Url || custom_url_editing_);
    styleRow(settings_search_row_, settings_focus_ == SettingsItem::Search);
    styleRow(settings_qr_row_, settings_focus_ == SettingsItem::QrCodes);
    styleRow(settings_games_row_, settings_focus_ == SettingsItem::Games);

    if (settings_close_) {
        const bool selected = settings_focus_ == SettingsItem::Back;
        lv_obj_set_style_bg_color(settings_close_, colorFromHex(selected ? theme.row_active : theme.header), 0);
        lv_obj_set_style_bg_opa(settings_close_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(settings_close_, colorFromHex(selected ? theme.accent : theme.panel_border), 0);
        lv_obj_set_style_border_width(settings_close_, selected ? 1 : 0, 0);
    }

    if (settings_url_editor_) {
        lv_obj_set_style_border_color(settings_url_editor_, colorFromHex(custom_url_editing_ ? theme.accent : theme.panel_border), 0);
    }
}

void OtrDeviceScreen::syncScreensaverState()
{
    if (!screensaver_panel_) {
        return;
    }

    screensaver_last_frame_ = {};
    if (screensaver_active_) {
        spectrum_peak_hold_ = {};
        if (!screensaver_buffer_.empty()) {
            fillScreen(screensaver_buffer_.data(),
                       toRgb565(rgbFromHex(themeInfo(theme_).colors.background)));
        }
        tetriminos_screensaver_.reset();
        fractal_screensaver_.reset();
        lv_obj_clear_flag(screensaver_panel_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(screensaver_panel_);
        lv_obj_set_style_bg_color(screensaver_panel_, lv_color_hex(0x000000), 0);
        lv_obj_set_style_bg_opa(screensaver_panel_, LV_OPA_COVER, 0);
    } else {
        lv_obj_add_flag(screensaver_panel_, LV_OBJ_FLAG_HIDDEN);
    }
    syncAudioReactor();
}

void OtrDeviceScreen::syncAudioReactor()
{
    const bool need = !game_active_ &&
                      (screensaver_active_ || view_mode_ == ViewMode::NowPlaying ||
                       view_mode_ == ViewMode::Winamp || view_mode_ == ViewMode::Deck);
    if (need) {
        audio_reactor_.start();
    } else {
        audio_reactor_.stop();
    }
}

void OtrDeviceScreen::updateScreensaverEffect()
{
    if (!screensaver_active_ || !screensaver_panel_ || !screensaver_canvas_ || screensaver_buffer_.empty()) {
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    if (screensaver_last_frame_.time_since_epoch().count() != 0) {
        const auto elapsed =
            std::chrono::duration_cast<std::chrono::milliseconds>(now - screensaver_last_frame_).count();
        if (elapsed < 33) {
            return;
        }
    }
    screensaver_last_frame_ = now;

    const float seconds =
        static_cast<float>(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count()) /
        1000.0f;
    const ThemeColors theme = themeInfo(theme_).colors;
    const AudioSpectrum audio = audio_reactor_.snapshot();
    std::uint16_t* pixels = screensaver_buffer_.data();

    switch (screensaver_mode_) {
        case ScreensaverMode::Off:
            fillScreen(pixels, 0x0000);
            break;
        case ScreensaverMode::Scope:
            drawScreensaverScope(pixels, theme, seconds, audio);
            break;
        case ScreensaverMode::Rain:
            drawScreensaverRain(pixels, theme, seconds, audio);
            break;
        case ScreensaverMode::Orbit:
            drawScreensaverOrbit(pixels, theme, seconds, audio);
            break;
        case ScreensaverMode::Pulse:
            drawScreensaverPulse(pixels, theme, seconds, audio);
            break;
        case ScreensaverMode::Crt:
            drawScreensaverCrt(pixels, theme, seconds);
            break;
        case ScreensaverMode::Tetriminos:
            tetriminos_screensaver_.render(screensaver_buffer_, seconds);
            break;
        case ScreensaverMode::Plasma:
            draw_plasma(pixels, seconds);
            break;
        case ScreensaverMode::Fractal:
            if (!fractal_screensaver_.render(screensaver_buffer_, seconds)) {
                return;
            }
            break;
        case ScreensaverMode::Spectrum:
            drawScreensaverSpectrum(pixels, theme, audio, spectrum_peak_hold_);
            break;
        case ScreensaverMode::Vu:
            drawScreensaverVu(pixels, theme, audio);
            break;
        case ScreensaverMode::SMeter:
            drawScreensaverSMeter(pixels, theme, audio);
            break;
        case ScreensaverMode::Waterfall:
            drawScreensaverWaterfall(pixels, theme, audio);
            break;
    }

    lv_obj_invalidate(screensaver_canvas_);
}

void OtrDeviceScreen::syncBatteryState(const BatterySnapshot& battery)
{
    auto setHidden = [](lv_obj_t* obj, bool hidden) {
        if (!obj) {
            return;
        }
        if (hidden) {
            lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
        }
    };

    const ThemeColors theme = themeInfo(theme_).colors;
    const bool visible = battery.available;

    setHidden(battery_frame_, !visible);
    setHidden(battery_fill_, !visible);
    setHidden(battery_tip_, !visible);
    setHidden(battery_label_, !visible);
    setHidden(battery_charge_, !visible || !battery.charging);

    if (!visible) {
        return;
    }

    const int percent = battery.percent >= 0 ? std::clamp(battery.percent, 0, 100) : -1;
    const int inner_width = 18;
    const int fill_width = percent < 0 ? 6 : std::max(2, (percent * inner_width) / 100);

    if (battery_fill_) {
        lv_obj_set_pos(battery_fill_, 1, 1);
        lv_obj_set_size(battery_fill_, fill_width, 8);
    }

    std::uint32_t fill_color = theme.accent;
    if (battery.charging) {
        fill_color = 0x7ed48a;
    } else if (percent >= 0 && percent < 20) {
        fill_color = 0xd06a5d;
    } else if (percent >= 0 && percent < 50) {
        fill_color = 0xd8a24a;
    }

    if (battery_frame_) {
        lv_obj_set_style_bg_color(battery_frame_, colorFromHex(theme.header), 0);
        lv_obj_set_style_bg_opa(battery_frame_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(battery_frame_, colorFromHex(theme.panel_border), 0);
    }
    if (battery_fill_) {
        lv_obj_set_style_bg_color(battery_fill_, colorFromHex(fill_color), 0);
        lv_obj_set_style_bg_opa(battery_fill_, LV_OPA_COVER, 0);
    }
    if (battery_tip_) {
        lv_obj_set_style_bg_color(battery_tip_, colorFromHex(theme.panel_border), 0);
        lv_obj_set_style_bg_opa(battery_tip_, LV_OPA_COVER, 0);
    }
    if (battery_label_) {
        const std::string text = percent >= 0 ? (std::to_string(percent) + "%") : std::string("--");
        lv_label_set_text(battery_label_, text.c_str());
        lv_obj_set_style_text_color(battery_label_, colorFromHex(theme.text), 0);
    }
    if (battery_charge_) {
        lv_label_set_text(battery_charge_, battery.charging ? "+" : "");
        lv_obj_set_style_text_color(battery_charge_, colorFromHex(fill_color), 0);
    }
}

void OtrDeviceScreen::syncCustomUrlEditor()
{
    if (!settings_url_editor_ || !settings_url_value_) {
        return;
    }

    if (custom_url_editing_) {
        lv_obj_clear_flag(settings_url_editor_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(settings_url_value_, LV_OBJ_FLAG_HIDDEN);
        lv_textarea_set_text(settings_url_editor_, custom_url_draft_.c_str());
        lv_textarea_set_cursor_pos(settings_url_editor_, LV_TEXTAREA_CURSOR_LAST);
    } else {
        lv_obj_add_flag(settings_url_editor_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(settings_url_value_, LV_OBJ_FLAG_HIDDEN);
    }
}

void OtrDeviceScreen::openQuickSearch()
{
    openSearch(false);
}

void OtrDeviceScreen::openSearch(bool from_settings)
{
    search_client_.cancel();
    search_mode_ = SearchMode::Input;
    search_focus_ = SearchFocus::Query;
    search_from_settings_ = from_settings;
    search_use_otr_preset_ = true;
    search_loading_ = false;
    search_query_.clear();
    search_status_text_.clear();
    search_results_.clear();
    search_selected_ = 0;
    syncSearchVisibility();
    syncSearchLabels();
    syncSearchFocus();
    applyTheme();
}

void OtrDeviceScreen::closeSearch(bool return_to_settings)
{
    search_client_.cancel();
    search_loading_ = false;
    search_mode_ = SearchMode::Closed;
    search_focus_ = SearchFocus::Query;
    settings_visible_ = return_to_settings;
    syncSearchVisibility();
    syncSettingsVisibility();
    syncSearchLabels();
    syncSettingsLabels();
}

void OtrDeviceScreen::submitSearch()
{
    StationSearchQuery query = search_use_otr_preset_
                                   ? otrPresetSearchQuery(search_query_)
                                   : StationSearchQuery{};
    if (!search_use_otr_preset_) {
        query.name = search_query_;
    }
    query.limit = 30;

    search_client_.startSearch(std::move(query));
    search_mode_ = SearchMode::Results;
    search_loading_ = true;
    search_status_text_.clear();
    search_results_.clear();
    search_selected_ = 0;
    syncSearchVisibility();
    syncSearchLabels();
    syncSearchFocus();
}

void OtrDeviceScreen::pollSearch(const PlaybackModel& playback)
{
    if (search_mode_ != SearchMode::Results || !search_loading_) {
        return;
    }

    std::optional<StationSearchResult> result = search_client_.takeResult();
    if (!result) {
        return;
    }

    search_loading_ = false;
    if (result->cancelled) {
        search_status_text_ = "Search cancelled.";
        return;
    }
    if (!result->success) {
        search_status_text_ = result->error.empty() ? "Search failed." : result->error;
        return;
    }

    search_results_ = std::move(result->stations);
    for (Station& station : search_results_) {
        station.is_favorite = playback.isFavorite(station);
    }
    search_selected_ = 0;
    search_status_text_.clear();
}

void OtrDeviceScreen::syncSearchVisibility()
{
    if (search_panel_) {
        if (search_mode_ == SearchMode::Input) {
            lv_obj_clear_flag(search_panel_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(search_panel_);
            lv_obj_align(search_panel_, LV_ALIGN_CENTER, 0, 0);
        } else {
            lv_obj_add_flag(search_panel_, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (search_results_panel_) {
        if (search_mode_ == SearchMode::Results) {
            lv_obj_clear_flag(search_results_panel_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(search_results_panel_);
            lv_obj_align(search_results_panel_, LV_ALIGN_CENTER, 0, 0);
        } else {
            lv_obj_add_flag(search_results_panel_, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (search_filter_row_) {
        lv_obj_clear_flag(search_filter_row_, LV_OBJ_FLAG_HIDDEN);
    }
    if (search_hint_) {
        lv_obj_align(search_hint_, LV_ALIGN_TOP_LEFT, 0, 62);
    }
    if (search_status_) {
        lv_obj_align(search_status_, LV_ALIGN_TOP_LEFT, 0, 78);
    }
    syncSettingsVisibility();
}

void OtrDeviceScreen::syncSearchLabels()
{
    if (search_query_value_) {
        const std::string text = search_query_.empty() ? std::string("Type a station name") : search_query_;
        lv_label_set_text(search_query_value_, text.c_str());
    }
    if (search_filter_value_) {
        lv_label_set_text(search_filter_value_, search_use_otr_preset_ ? "OTR tag" : "All stations");
    }
    if (search_hint_) {
        lv_label_set_text(search_hint_, "Up/Down row   Enter search   Esc back");
    }
    if (search_status_) {
        const char* status = search_status_text_.empty()
                                 ? "Enter: search   Left/Right: filter"
                                 : search_status_text_.c_str();
        lv_label_set_text(search_status_, status);
    }
    if (search_results_title_) {
        if (search_loading_) {
            lv_label_set_text(search_results_title_, "Searching...");
        } else {
            const std::string title = "Search Results (" + std::to_string(search_results_.size()) + ")";
            lv_label_set_text(search_results_title_, title.c_str());
        }
    }
    if (search_results_status_) {
        if (search_loading_) {
            lv_label_set_text(search_results_status_, "Searching...   Esc: cancel");
        } else if (!search_status_text_.empty()) {
            lv_label_set_text(search_results_status_, search_status_text_.c_str());
        } else if (search_results_.empty()) {
            lv_label_set_text(search_results_status_, "No stations found. Esc: back");
        } else {
            lv_label_set_text(search_results_status_, "Enter: play   A: favorite   Esc: back");
        }
    }
}

void OtrDeviceScreen::syncSearchFocus()
{
    if (!search_panel_) {
        return;
    }

    const ThemeColors theme = themeInfo(theme_).colors;
    auto styleRow = [&](lv_obj_t* row, bool selected) {
        if (!row) {
            return;
        }
        lv_obj_set_style_bg_color(row, colorFromHex(selected ? theme.row_active : theme.row), 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(row, colorFromHex(selected ? theme.accent : theme.panel_border), 0);
        lv_obj_set_style_border_width(row, selected ? 1 : 0, 0);
    };

    styleRow(search_query_row_, search_mode_ == SearchMode::Input && search_focus_ == SearchFocus::Query);
    styleRow(search_filter_row_, search_mode_ == SearchMode::Input && search_focus_ == SearchFocus::Filter);
}

bool OtrDeviceScreen::handleSearchKey(std::uint32_t key, PlaybackModel& playback)
{
    if (search_mode_ == SearchMode::Closed) {
        return false;
    }

    if (search_mode_ == SearchMode::Input) {
        if (key == device_key::Escape || key == device_key::Menu) {
            closeSearch(search_from_settings_);
            return true;
        }
        if (key == device_key::Up || key == device_key::Down) {
            search_focus_ = search_focus_ == SearchFocus::Query ? SearchFocus::Filter : SearchFocus::Query;
            syncSearchLabels();
            syncSearchFocus();
            return true;
        }
        if (search_focus_ == SearchFocus::Filter) {
            if (key == device_key::Left || key == device_key::Right || key == device_key::Enter) {
                search_use_otr_preset_ = !search_use_otr_preset_;
                search_status_text_.clear();
                syncSearchLabels();
                syncSearchFocus();
            }
            return true;
        }

        if (key == device_key::Enter) {
            submitSearch();
            return true;
        }
        if (key == device_key::Backspace) {
            if (!search_query_.empty()) {
                search_query_.pop_back();
                search_status_text_.clear();
                syncSearchLabels();
            }
            return true;
        }
        if (key >= 32 && key <= 126) {
            if (search_query_.size() < kSearchMaxQueryLength) {
                search_query_.push_back(static_cast<char>(key));
                search_status_text_.clear();
                syncSearchLabels();
            }
            return true;
        }
        return true;
    }

    if (search_loading_) {
        if (key == device_key::Escape || key == device_key::Menu) {
            search_client_.cancel();
            search_loading_ = false;
            search_mode_ = SearchMode::Input;
            search_focus_ = SearchFocus::Query;
            search_status_text_ = "Search cancelled.";
            syncSearchVisibility();
            syncSearchLabels();
            syncSearchFocus();
        }
        return true;
    }

    if (key == device_key::Escape || key == device_key::Menu) {
        search_mode_ = SearchMode::Input;
        search_focus_ = SearchFocus::Query;
        search_status_text_.clear();
        syncSearchVisibility();
        syncSearchLabels();
        syncSearchFocus();
        return true;
    }

    if (search_results_.empty()) {
        return true;
    }

    if (key == device_key::Up || key == device_key::Left) {
        const std::size_t count = search_results_.size();
        search_selected_ = (search_selected_ + count - 1) % count;
        syncSearchLabels();
        return true;
    }
    if (key == device_key::Down || key == device_key::Right) {
        search_selected_ = (search_selected_ + 1) % search_results_.size();
        syncSearchLabels();
        return true;
    }
    if (key == device_key::Enter) {
        Station station = search_results_[search_selected_];
        station.is_favorite = playback.isFavorite(station);
        playback.addStation(station);
        if (!playback.snapshot().playing) {
            playback.togglePlayback();
        }
        closeSearch(false);
        return true;
    }
    if (key == 'a' || key == 'A' || key == '5' || key == device_key::Key5) {
        Station& station = search_results_[search_selected_];
        playback.toggleFavorite(station);
        station.is_favorite = playback.isFavorite(station);
        search_status_text_ = station.is_favorite ? "Added to Favorites" : "Removed from Favorites";
        syncSearchLabels();
        syncSearchFocus();
        return true;
    }
    return true;
}

void OtrDeviceScreen::renderSearch()
{
    if (!search_panel_ || !search_results_panel_) {
        return;
    }

    syncSearchVisibility();
    syncSearchLabels();
    syncSearchFocus();

    if (search_mode_ != SearchMode::Results) {
        return;
    }

    const ThemeColors theme = themeInfo(theme_).colors;
    const std::size_t count = search_results_.size();
    const std::size_t window_size = std::min(kSearchVisibleRows, count);
    std::size_t start = 0;
    if (count > window_size && search_selected_ >= window_size / 2) {
        start = search_selected_ - window_size / 2;
        if (start + window_size > count) {
            start = count - window_size;
        }
    }

    for (std::size_t row = 0; row < search_rows_.size(); ++row) {
        Row& row_widgets = search_rows_[row];
        if (!row_widgets.container) {
            continue;
        }
        const std::size_t index = start + row;
        const bool visible = row < window_size && index < count;
        if (!visible) {
            lv_obj_add_flag(row_widgets.container, LV_OBJ_FLAG_HIDDEN);
            continue;
        }

        lv_obj_clear_flag(row_widgets.container, LV_OBJ_FLAG_HIDDEN);
        const Station& station = search_results_[index];
        std::string index_text = std::to_string(index + 1);
        if (index_text.size() < 2) {
            index_text.insert(index_text.begin(), '0');
        }
        const std::string name_text = (station.is_favorite ? "* " : "") + station.name;
        lv_label_set_text(row_widgets.index, index_text.c_str());
        lv_label_set_text(row_widgets.name, name_text.c_str());
        lv_obj_align(row_widgets.container, LV_ALIGN_TOP_LEFT, 0,
                     16 + static_cast<int>(row) * (kSearchRowHeight + kSearchRowGap));
        lv_obj_set_style_bg_color(row_widgets.container,
                                  colorFromHex(index == search_selected_ ? theme.row_active : theme.row), 0);
        lv_obj_set_style_bg_opa(row_widgets.container, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(row_widgets.container, index == search_selected_ ? 1 : 0, 0);
        lv_obj_set_style_border_color(row_widgets.container, colorFromHex(theme.accent), 0);
        lv_obj_set_style_text_color(row_widgets.index, colorFromHex(theme.subdued), 0);
        lv_obj_set_style_text_color(row_widgets.name,
                                    colorFromHex(index == search_selected_ ? theme.text : theme.subdued), 0);
    }
}

void OtrDeviceScreen::requestDelete(const PlaybackModel& playback)
{
    if (playback.snapshot().state != PlaybackState::Stopped) {
        return;
    }
    const std::vector<Station> stations = playback.stations();
    if (stations.empty()) {
        return;
    }
    const std::size_t index = std::min(playback.snapshot().selected_index, stations.size() - 1);
    delete_target_key_ = stationKey(stations[index]);
    delete_target_name_ = stations[index].name;
    delete_confirm_visible_ = true;
    syncDeleteConfirmVisibility();
    syncDeleteConfirmLabels();
}

bool OtrDeviceScreen::handleDeleteConfirmKey(std::uint32_t key, PlaybackModel& playback)
{
    if (!delete_confirm_visible_) {
        return false;
    }

    if (key == 'y' || key == 'Y') {
        if (!delete_target_key_.empty()) {
            playback.removeStation(delete_target_key_);
        }
        closeDeleteConfirm();
        return true;
    }
    if (key == 'n' || key == 'N' || key == device_key::Escape || key == device_key::Menu) {
        closeDeleteConfirm();
        return true;
    }
    return true;
}

void OtrDeviceScreen::closeDeleteConfirm()
{
    delete_confirm_visible_ = false;
    delete_target_key_.clear();
    delete_target_name_.clear();
    syncDeleteConfirmVisibility();
    syncDeleteConfirmLabels();
}

void OtrDeviceScreen::syncDeleteConfirmVisibility()
{
    if (!delete_panel_) {
        return;
    }
    if (delete_confirm_visible_) {
        lv_obj_clear_flag(delete_panel_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(delete_panel_);
        lv_obj_align(delete_panel_, LV_ALIGN_CENTER, 0, 0);
    } else {
        lv_obj_add_flag(delete_panel_, LV_OBJ_FLAG_HIDDEN);
    }
}

void OtrDeviceScreen::syncDeleteConfirmLabels()
{
    if (delete_station_) {
        lv_label_set_text(delete_station_, delete_target_name_.empty() ? "Station" : delete_target_name_.c_str());
    }
}

void OtrDeviceScreen::openQrOverlay()
{
    qr_overlay_visible_ = true;
    noteActivity();
    syncQrOverlayVisibility();
    syncSettingsVisibility();
}

void OtrDeviceScreen::closeQrOverlay()
{
    qr_overlay_visible_ = false;
    syncQrOverlayVisibility();
    syncSettingsVisibility();
}

void OtrDeviceScreen::handleQrOverlayKey(std::uint32_t key)
{
    if (!qr_overlay_visible_) {
        return;
    }
    if (key == device_key::Escape || key == device_key::Menu || key == device_key::Enter) {
        closeQrOverlay();
    }
}

void OtrDeviceScreen::syncQrOverlayVisibility()
{
    if (!qr_overlay_) {
        return;
    }
    if (qr_overlay_visible_) {
        lv_obj_clear_flag(qr_overlay_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(qr_overlay_);
        lv_obj_align(qr_overlay_, LV_ALIGN_TOP_LEFT, 0, 0);
    } else {
        lv_obj_add_flag(qr_overlay_, LV_OBJ_FLAG_HIDDEN);
    }
}

void OtrDeviceScreen::toggleHelp()
{
    help_visible_ = !help_visible_;
    noteActivity();
    syncHelpVisibility();
}

bool OtrDeviceScreen::handleHelpKey(std::uint32_t key)
{
    if (!help_visible_) {
        return false;
    }
    if (key == device_key::Escape || key == device_key::Menu || key == device_key::Enter ||
        key == 'h' || key == 'H') {
        help_visible_ = false;
        syncHelpVisibility();
        return true;
    }
    return true;
}

void OtrDeviceScreen::syncHelpVisibility()
{
    if (!help_overlay_) {
        return;
    }
    if (help_visible_) {
        lv_obj_clear_flag(help_overlay_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(help_overlay_);
        lv_obj_align(help_overlay_, LV_ALIGN_TOP_LEFT, 0, 0);
    } else {
        lv_obj_add_flag(help_overlay_, LV_OBJ_FLAG_HIDDEN);
    }
}

void OtrDeviceScreen::applyTheme()
{
    if (!root_) {
        return;
    }

    const ThemeColors theme = themeInfo(theme_).colors;
    const bool radio_view = view_mode_ == ViewMode::Radio;

    lv_obj_set_style_bg_color(root_, colorFromHex(theme.background), 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);

    lv_obj_set_style_bg_color(header_, colorFromHex(theme.header), 0);
    lv_obj_set_style_bg_opa(header_, LV_OPA_COVER, 0);

    lv_obj_set_style_text_color(title_, colorFromHex(theme.text), 0);
    lv_obj_set_style_text_color(state_, colorFromHex(theme.text), 0);
    lv_obj_set_style_text_color(station_, colorFromHex(theme.accent), 0);
    lv_obj_set_style_text_color(message_, colorFromHex(theme.subdued), 0);
    lv_obj_set_style_text_color(footer_, colorFromHex(theme.subdued), 0);
    if (screensaver_panel_) {
        lv_obj_set_style_bg_color(screensaver_panel_, lv_color_hex(0x000000), 0);
        lv_obj_set_style_bg_opa(screensaver_panel_, LV_OPA_COVER, 0);
    }

    lv_obj_set_style_bg_color(settings_button_, colorFromHex(theme.panel), 0);
    lv_obj_set_style_border_color(settings_button_, colorFromHex(theme.accent), 0);
    lv_obj_set_style_bg_opa(settings_button_, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(settings_button_, colorFromHex(theme.text), 0);

    lv_obj_set_style_bg_color(settings_panel_, colorFromHex(theme.panel), 0);
    lv_obj_set_style_bg_opa(settings_panel_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(settings_panel_, colorFromHex(theme.panel_border), 0);
    lv_obj_set_style_text_color(settings_title_, colorFromHex(theme.text), 0);
    if (settings_view_row_) {
        lv_obj_set_style_border_color(settings_view_row_, colorFromHex(theme.panel_border), 0);
    }
    if (settings_theme_row_) {
        lv_obj_set_style_border_color(settings_theme_row_, colorFromHex(theme.panel_border), 0);
    }
    if (settings_screensaver_row_) {
        lv_obj_set_style_border_color(settings_screensaver_row_, colorFromHex(theme.panel_border), 0);
    }
    if (settings_timeout_row_) {
        lv_obj_set_style_border_color(settings_timeout_row_, colorFromHex(theme.panel_border), 0);
    }
    if (settings_url_row_) {
        lv_obj_set_style_border_color(settings_url_row_, colorFromHex(theme.panel_border), 0);
    }
    if (settings_search_row_) {
        lv_obj_set_style_border_color(settings_search_row_, colorFromHex(theme.panel_border), 0);
    }
    if (settings_search_value_) {
        lv_obj_set_style_text_color(settings_search_value_, colorFromHex(theme.text), 0);
    }
    if (settings_qr_row_) {
        lv_obj_set_style_border_color(settings_qr_row_, colorFromHex(theme.panel_border), 0);
    }
    if (settings_qr_value_) {
        lv_obj_set_style_text_color(settings_qr_value_, colorFromHex(theme.text), 0);
    }
    if (settings_games_row_) {
        lv_obj_set_style_border_color(settings_games_row_, colorFromHex(theme.panel_border), 0);
    }
    if (settings_games_value_) {
        lv_obj_set_style_text_color(settings_games_value_, colorFromHex(theme.text), 0);
    }
    if (settings_games_label_) {
        lv_obj_set_style_text_color(settings_games_label_, colorFromHex(theme.text), 0);
    }
    if (settings_view_value_) {
        lv_obj_set_style_text_color(settings_view_value_, colorFromHex(theme.text), 0);
    }
    if (settings_theme_value_) {
        lv_obj_set_style_text_color(settings_theme_value_, colorFromHex(theme.text), 0);
    }
    if (settings_screensaver_value_) {
        lv_obj_set_style_text_color(settings_screensaver_value_, colorFromHex(theme.text), 0);
    }
    if (settings_timeout_value_) {
        lv_obj_set_style_text_color(settings_timeout_value_, colorFromHex(theme.text), 0);
    }
    if (settings_url_label_) {
        lv_obj_set_style_text_color(settings_url_label_, colorFromHex(theme.subdued), 0);
    }
    if (settings_view_label_) {
        lv_obj_set_style_text_color(settings_view_label_, colorFromHex(theme.text), 0);
    }
    if (settings_theme_label_) {
        lv_obj_set_style_text_color(settings_theme_label_, colorFromHex(theme.text), 0);
    }
    if (settings_screensaver_label_) {
        lv_obj_set_style_text_color(settings_screensaver_label_, colorFromHex(theme.text), 0);
    }
    if (settings_timeout_label_) {
        lv_obj_set_style_text_color(settings_timeout_label_, colorFromHex(theme.text), 0);
    }
    if (settings_search_label_) {
        lv_obj_set_style_text_color(settings_search_label_, colorFromHex(theme.text), 0);
    }
    if (settings_qr_label_) {
        lv_obj_set_style_text_color(settings_qr_label_, colorFromHex(theme.text), 0);
    }
    if (settings_url_value_) {
        lv_obj_set_style_text_color(settings_url_value_, colorFromHex(theme.text), 0);
    }
    if (settings_status_) {
        lv_obj_set_style_text_color(settings_status_, colorFromHex(theme.subdued), 0);
    }
    if (settings_url_editor_) {
        lv_obj_set_style_bg_color(settings_url_editor_, colorFromHex(theme.overlay), 0);
        lv_obj_set_style_bg_opa(settings_url_editor_, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(settings_url_editor_, colorFromHex(theme.text), 0);
    }
    if (settings_button_label_) {
        lv_obj_set_style_text_color(settings_button_label_, colorFromHex(theme.text), 0);
    }
    if (settings_close_label_) {
        lv_obj_set_style_text_color(settings_close_label_, colorFromHex(theme.text), 0);
    }
    if (battery_frame_) {
        lv_obj_set_style_bg_color(battery_frame_, colorFromHex(theme.header), 0);
        lv_obj_set_style_bg_opa(battery_frame_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(battery_frame_, colorFromHex(theme.panel_border), 0);
    }
    if (battery_fill_) {
        lv_obj_set_style_bg_color(battery_fill_, colorFromHex(theme.accent), 0);
        lv_obj_set_style_bg_opa(battery_fill_, LV_OPA_COVER, 0);
    }
    if (battery_tip_) {
        lv_obj_set_style_bg_color(battery_tip_, colorFromHex(theme.panel_border), 0);
        lv_obj_set_style_bg_opa(battery_tip_, LV_OPA_COVER, 0);
    }
    if (battery_label_) {
        lv_obj_set_style_text_color(battery_label_, colorFromHex(theme.text), 0);
    }
    if (battery_charge_) {
        lv_obj_set_style_text_color(battery_charge_, colorFromHex(theme.accent), 0);
    }

    lv_obj_set_style_bg_color(settings_close_, colorFromHex(theme.header), 0);
    lv_obj_set_style_bg_opa(settings_close_, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(settings_close_, colorFromHex(theme.text), 0);
    lv_obj_set_style_border_color(settings_close_, colorFromHex(theme.panel_border), 0);

    lv_obj_set_style_text_color(station_, colorFromHex(radio_view ? theme.text : theme.accent), 0);
    if (radio_station_) {
        lv_obj_set_style_text_color(radio_station_, colorFromHex(theme.text), 0);
    }
    if (radio_meta_) {
        lv_obj_set_style_text_color(radio_meta_, colorFromHex(theme.subdued), 0);
    }
    if (radio_frequency_) {
        lv_obj_set_style_text_color(radio_frequency_, colorFromHex(theme.text), 0);
    }
    if (radio_hint_) {
        lv_obj_set_style_text_color(radio_hint_, colorFromHex(theme.subdued), 0);
    }

    lv_obj_set_style_bg_color(volume_overlay_, colorFromHex(theme.overlay), 0);
    lv_obj_set_style_bg_opa(volume_overlay_, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(volume_label_, colorFromHex(theme.text), 0);
    lv_obj_set_style_bg_color(volume_bar_, colorFromHex(theme.bar_main), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(volume_bar_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(volume_bar_, colorFromHex(theme.bar_indicator), LV_PART_INDICATOR);

    if (radio_panel_) {
        lv_obj_set_style_bg_color(radio_panel_, colorFromHex(theme.background), 0);
        lv_obj_set_style_bg_opa(radio_panel_, LV_OPA_COVER, 0);
    }

    if (deck_panel_) {
        lv_obj_set_style_bg_color(deck_panel_, colorFromHex(theme.background), 0);
        lv_obj_set_style_bg_opa(deck_panel_, LV_OPA_COVER, 0);
    }
    if (deck_shell_) {
        lv_obj_set_style_bg_color(deck_shell_, colorFromHex(theme.dial), 0);
        lv_obj_set_style_bg_opa(deck_shell_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(deck_shell_, colorFromHex(theme.panel_border), 0);
    }
    if (deck_label_strip_) {
        lv_obj_set_style_bg_color(deck_label_strip_, colorFromHex(theme.panel), 0);
        lv_obj_set_style_bg_opa(deck_label_strip_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(deck_label_strip_, colorFromHex(theme.panel_border), 0);
    }
    if (deck_title_) {
        lv_obj_set_style_text_color(deck_title_, colorFromHex(theme.text), 0);
    }
    if (deck_counter_) {
        lv_obj_set_style_text_color(deck_counter_, colorFromHex(theme.subdued), 0);
    }
    if (deck_state_) {
        lv_obj_set_style_text_color(deck_state_, colorFromHex(theme.accent), 0);
    }
    if (deck_prev_) {
        lv_obj_set_style_text_color(deck_prev_, colorFromHex(theme.text), 0);
    }
    if (deck_stop_) {
        lv_obj_set_style_text_color(deck_stop_, colorFromHex(theme.text), 0);
    }
    if (deck_next_) {
        lv_obj_set_style_text_color(deck_next_, colorFromHex(theme.text), 0);
    }
    if (deck_hint_) {
        lv_obj_set_style_text_color(deck_hint_, colorFromHex(theme.subdued), 0);
    }
    if (win_panel_) {
        lv_obj_set_style_bg_color(win_panel_, colorFromHex(theme.background), 0);
        lv_obj_set_style_bg_opa(win_panel_, LV_OPA_COVER, 0);
    }
    if (win_lcd_) {
        lv_obj_set_style_bg_color(win_lcd_, colorFromHex(theme.overlay), 0);
        lv_obj_set_style_bg_opa(win_lcd_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(win_lcd_, colorFromHex(theme.panel_border), 0);
    }
    if (win_marquee_) {
        lv_obj_set_style_text_color(win_marquee_, colorFromHex(theme.text), 0);
    }
    if (win_state_) {
        lv_obj_set_style_text_color(win_state_, colorFromHex(theme.accent), 0);
    }
    if (win_meta_) {
        lv_obj_set_style_text_color(win_meta_, colorFromHex(theme.subdued), 0);
    }
    if (win_prev_) {
        lv_obj_set_style_text_color(win_prev_, colorFromHex(theme.text), 0);
    }
    if (win_stop_) {
        lv_obj_set_style_text_color(win_stop_, colorFromHex(theme.text), 0);
    }
    if (win_next_) {
        lv_obj_set_style_text_color(win_next_, colorFromHex(theme.text), 0);
    }
    if (win_volume_label_) {
        lv_obj_set_style_text_color(win_volume_label_, colorFromHex(theme.subdued), 0);
    }
    if (win_volume_value_) {
        lv_obj_set_style_text_color(win_volume_value_, colorFromHex(theme.subdued), 0);
    }
    if (win_volume_bar_) {
        lv_obj_set_style_bg_color(win_volume_bar_, colorFromHex(theme.bar_main), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(win_volume_bar_, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_bg_color(win_volume_bar_, colorFromHex(theme.bar_indicator), LV_PART_INDICATOR);
    }
    if (win_hint_) {
        lv_obj_set_style_text_color(win_hint_, colorFromHex(theme.subdued), 0);
    }
    if (now_panel_) {
        lv_obj_set_style_bg_color(now_panel_, colorFromHex(theme.background), 0);
        lv_obj_set_style_bg_opa(now_panel_, LV_OPA_COVER, 0);
    }
    if (now_avatar_) {
        lv_obj_set_style_bg_color(now_avatar_, colorFromHex(theme.row_active), 0);
        lv_obj_set_style_bg_opa(now_avatar_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(now_avatar_, colorFromHex(theme.accent), 0);
    }
    if (now_avatar_label_) {
        lv_obj_set_style_text_color(now_avatar_label_, colorFromHex(theme.text), 0);
    }
    if (now_title_) {
        lv_obj_set_style_text_color(now_title_, colorFromHex(theme.text), 0);
    }
    if (now_state_) {
        lv_obj_set_style_text_color(now_state_, colorFromHex(theme.accent), 0);
    }
    if (now_meta_) {
        lv_obj_set_style_text_color(now_meta_, colorFromHex(theme.subdued), 0);
    }
    if (now_fav_) {
        lv_obj_set_style_text_color(now_fav_, colorFromHex(theme.accent), 0);
    }
    if (now_volume_label_) {
        lv_obj_set_style_text_color(now_volume_label_, colorFromHex(theme.subdued), 0);
    }
    if (now_volume_bar_) {
        lv_obj_set_style_bg_color(now_volume_bar_, colorFromHex(theme.bar_main), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(now_volume_bar_, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_bg_color(now_volume_bar_, colorFromHex(theme.bar_indicator), LV_PART_INDICATOR);
    }
    if (now_hint_) {
        lv_obj_set_style_text_color(now_hint_, colorFromHex(theme.subdued), 0);
    }

    for (const auto& row : rows_) {
        if (!row.container) {
            continue;
        }
        lv_obj_set_style_bg_color(row.container, colorFromHex(theme.row), 0);
        lv_obj_set_style_bg_opa(row.container, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(row.container, colorFromHex(theme.accent), 0);
        lv_obj_set_style_text_color(row.index, colorFromHex(theme.subdued), 0);
        lv_obj_set_style_text_color(row.name, colorFromHex(theme.text), 0);
    }

    if (search_panel_) {
        lv_obj_set_style_bg_color(search_panel_, colorFromHex(theme.panel), 0);
        lv_obj_set_style_bg_opa(search_panel_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(search_panel_, colorFromHex(theme.panel_border), 0);
    }
    if (search_title_) {
        lv_obj_set_style_text_color(search_title_, colorFromHex(theme.text), 0);
    }
    if (search_query_label_) {
        lv_obj_set_style_text_color(search_query_label_, colorFromHex(theme.subdued), 0);
    }
    if (search_query_value_) {
        lv_obj_set_style_text_color(search_query_value_, colorFromHex(theme.text), 0);
    }
    if (search_filter_label_) {
        lv_obj_set_style_text_color(search_filter_label_, colorFromHex(theme.subdued), 0);
    }
    if (search_filter_value_) {
        lv_obj_set_style_text_color(search_filter_value_, colorFromHex(theme.text), 0);
    }
    if (search_hint_) {
        lv_obj_set_style_text_color(search_hint_, colorFromHex(theme.subdued), 0);
    }
    if (search_status_) {
        lv_obj_set_style_text_color(search_status_, colorFromHex(theme.subdued), 0);
    }
    if (search_results_panel_) {
        lv_obj_set_style_bg_color(search_results_panel_, colorFromHex(theme.panel), 0);
        lv_obj_set_style_bg_opa(search_results_panel_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(search_results_panel_, colorFromHex(theme.panel_border), 0);
    }
    if (search_results_title_) {
        lv_obj_set_style_text_color(search_results_title_, colorFromHex(theme.text), 0);
    }
    if (search_results_status_) {
        lv_obj_set_style_text_color(search_results_status_, colorFromHex(theme.subdued), 0);
    }
    if (help_overlay_) {
        lv_obj_set_style_bg_color(help_overlay_, colorFromHex(theme.background), 0);
        lv_obj_set_style_bg_opa(help_overlay_, LV_OPA_COVER, 0);
    }
    if (help_title_) {
        lv_obj_set_style_text_color(help_title_, colorFromHex(theme.text), 0);
    }
    if (help_hint_) {
        lv_obj_set_style_text_color(help_hint_, colorFromHex(theme.subdued), 0);
    }
    if (help_left_) {
        lv_obj_set_style_text_color(help_left_, colorFromHex(theme.text), 0);
    }
    if (help_right_) {
        lv_obj_set_style_text_color(help_right_, colorFromHex(theme.text), 0);
    }
    if (qr_overlay_) {
        lv_obj_set_style_bg_color(qr_overlay_, colorFromHex(theme.background), 0);
        lv_obj_set_style_bg_opa(qr_overlay_, LV_OPA_COVER, 0);
    }
    if (qr_title_) {
        lv_obj_set_style_text_color(qr_title_, colorFromHex(theme.text), 0);
    }
    if (qr_hint_) {
        lv_obj_set_style_text_color(qr_hint_, colorFromHex(theme.subdued), 0);
    }
    for (std::size_t i = 0; i < qr_panels_.size(); ++i) {
        if (qr_panels_[i]) {
            lv_obj_set_style_bg_color(qr_panels_[i], colorFromHex(theme.panel), 0);
            lv_obj_set_style_bg_opa(qr_panels_[i], LV_OPA_COVER, 0);
            lv_obj_set_style_border_color(qr_panels_[i], colorFromHex(theme.panel_border), 0);
        }
        if (qr_labels_[i]) {
            lv_obj_set_style_text_color(qr_labels_[i], colorFromHex(theme.text), 0);
        }
    }
    if (delete_panel_) {
        lv_obj_set_style_bg_color(delete_panel_, colorFromHex(theme.panel), 0);
        lv_obj_set_style_bg_opa(delete_panel_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(delete_panel_, colorFromHex(theme.accent), 0);
    }
    if (delete_title_) {
        lv_obj_set_style_text_color(delete_title_, colorFromHex(theme.text), 0);
    }
    if (delete_station_) {
        lv_obj_set_style_text_color(delete_station_, colorFromHex(theme.accent), 0);
    }
    if (delete_hint_) {
        lv_obj_set_style_text_color(delete_hint_, colorFromHex(theme.subdued), 0);
    }
    for (const auto& row : search_rows_) {
        if (!row.container) {
            continue;
        }
        lv_obj_set_style_bg_color(row.container, colorFromHex(theme.row), 0);
        lv_obj_set_style_bg_opa(row.container, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(row.container, colorFromHex(theme.accent), 0);
        lv_obj_set_style_text_color(row.index, colorFromHex(theme.subdued), 0);
        lv_obj_set_style_text_color(row.name, colorFromHex(theme.text), 0);
    }

    syncSettingsFocus();
    syncSearchFocus();
}

void OtrDeviceScreen::settingsButtonEvent(lv_event_t* event)
{
    auto* self = static_cast<OtrDeviceScreen*>(lv_event_get_user_data(event));
    if (self) {
        self->toggleSettings();
    }
}

void OtrDeviceScreen::settingsCloseEvent(lv_event_t* event)
{
    auto* self = static_cast<OtrDeviceScreen*>(lv_event_get_user_data(event));
    if (self) {
        self->showSettings(false);
    }
}

void OtrDeviceScreen::renderDeck(const PlaybackModel& playback)
{
    if (view_mode_ != ViewMode::Deck || !deck_panel_) {
        return;
    }
    if (screensaver_active_ || game_active_) {
        return;
    }

    const PlaybackSnapshot snapshot = playback.snapshot();
    const std::vector<Station> stations = playback.stations();
    const std::size_t selected = std::min(snapshot.selected_index, stations.empty() ? 0 : stations.size() - 1);
    const ThemeColors theme = themeInfo(theme_).colors;

    if (stations.empty()) {
        if (deck_title_) {
            lv_label_set_text(deck_title_, "No stations");
        }
        if (deck_counter_) {
            lv_label_set_text(deck_counter_, "");
        }
    } else {
        const Station& station = stations[selected];
        if (deck_title_) {
            lv_label_set_text(deck_title_, station.name.c_str());
        }
        if (deck_counter_) {
            char counter[24];
            std::snprintf(counter, sizeof(counter), "%zu/%zu", selected + 1, stations.size());
            lv_label_set_text(deck_counter_, counter);
        }
    }
    if (deck_state_) {
        lv_label_set_text(deck_state_, stateLabel(snapshot.state));
    }

    const bool playing = snapshot.state == PlaybackState::Playing;
    if (deck_play_) {
        lv_label_set_text(deck_play_, playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
        lv_obj_set_style_text_color(deck_play_, colorFromHex(playing ? theme.accent : theme.text), 0);
    }

    if (!deck_window_ || deck_window_buffer_.empty()) {
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (deck_last_frame_.time_since_epoch().count() != 0) {
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - deck_last_frame_).count();
        if (elapsed < 33) {
            return;
        }
    }
    deck_last_frame_ = now;

    constexpr int kW = 272;
    constexpr int kH = 44;
    const ScreenRgb overlay = rgbFromHex(theme.overlay);
    const ScreenRgb border = rgbFromHex(theme.panel_border);
    const ScreenRgb accent = rgbFromHex(theme.accent);
    const ScreenRgb text = rgbFromHex(theme.text);
    const ScreenRgb knob = rgbFromHex(theme.knob);
    const ScreenRgb dial = rgbFromHex(theme.dial);

    auto* buf = deck_window_buffer_.data();
    auto put = [buf](int x, int y, std::uint16_t color) {
        if (x >= 0 && x < kW && y >= 0 && y < kH) {
            buf[y * kW + x] = color;
        }
    };
    auto line = [&](int x0, int y0, int x1, int y1, std::uint16_t color) {
        const int dx = std::abs(x1 - x0);
        const int dy = -std::abs(y1 - y0);
        const int sx = x0 < x1 ? 1 : -1;
        const int sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;
        while (true) {
            put(x0, y0, color);
            if (x0 == x1 && y0 == y1) {
                break;
            }
            const int e2 = 2 * err;
            if (e2 >= dy) {
                err += dy;
                x0 += sx;
            }
            if (e2 <= dx) {
                err += dx;
                y0 += sy;
            }
        }
    };
    auto fill_circle = [&](int cx, int cy, int r, std::uint16_t color) {
        for (int dy = -r; dy <= r; ++dy) {
            const int span = static_cast<int>(std::sqrt(static_cast<float>(r * r - dy * dy)) + 0.5f);
            for (int dx = -span; dx <= span; ++dx) {
                put(cx + dx, cy + dy, color);
            }
        }
    };

    std::fill(deck_window_buffer_.begin(), deck_window_buffer_.end(), toRgb565(overlay));

    // Window border.
    const std::uint16_t border_c = scaledColor565(border, 0.95f);
    line(0, 0, kW - 1, 0, border_c);
    line(0, kH - 1, kW - 1, kH - 1, border_c);
    line(0, 0, 0, kH - 1, border_c);
    line(kW - 1, 0, kW - 1, kH - 1, border_c);

    // Tape path at the bottom of the window.
    line(58, kH - 5, 214, kH - 5, scaledColor565(knob, 0.55f));

    const AudioSpectrum audio = audio_reactor_.snapshot();
    const float level = audio.active ? audio.level : 0.0f;
    const float seconds =
        static_cast<float>(std::chrono::duration_cast<std::chrono::milliseconds>(now - deck_start_).count()) / 1000.0f;
    const float speed = playing ? (1.6f + level * 2.6f) : 0.0f;
    const float angle = seconds * speed;
    const float norm = stations.size() > 1
                           ? static_cast<float>(selected) / static_cast<float>(stations.size() - 1)
                           : 0.5f;

    auto draw_reel = [&](int cx, int cy, float pack_radius, float base_angle) {
        const int pr = static_cast<int>(std::lround(pack_radius));
        fill_circle(cx, cy, pr, toRgb565(scaleRgb(knob, 0.62f)));
        fill_circle(cx, cy, pr - 1, toRgb565(scaleRgb(knob, 0.72f)));
        // Hub
        fill_circle(cx, cy, 7, toRgb565(dial));
        fill_circle(cx, cy, 4, toRgb565(scaleRgb(knob, 0.5f)));
        // Spokes
        const float pi2 = 6.2831853f;
        for (int i = 0; i < 5; ++i) {
            const float a = base_angle + static_cast<float>(i) * (pi2 / 5.0f);
            const int x0 = cx + static_cast<int>(std::lround(std::cos(a) * 3.0f));
            const int y0 = cy + static_cast<int>(std::lround(std::sin(a) * 3.0f));
            const int x1 = cx + static_cast<int>(std::lround(std::cos(a) * (pack_radius - 2.0f)));
            const int y1 = cy + static_cast<int>(std::lround(std::sin(a) * (pack_radius - 2.0f)));
            line(x0, y0, x1, y1, scaledColor565(text, 0.85f));
        }
        fill_circle(cx, cy, 2, scaledColor565(accent, 0.95f));
    };

    const int cy = kH / 2;
    const float left_radius = 16.5f - norm * 4.5f;
    const float right_radius = 12.0f + norm * 4.5f;
    draw_reel(68, cy, left_radius, angle);
    draw_reel(204, cy, right_radius, angle);

    lv_obj_invalidate(deck_window_);
}

void OtrDeviceScreen::renderWinamp(const PlaybackModel& playback)
{
    if (view_mode_ != ViewMode::Winamp || !win_panel_) {
        return;
    }
    if (screensaver_active_ || game_active_) {
        return;
    }

    const PlaybackSnapshot snapshot = playback.snapshot();
    const std::vector<Station> stations = playback.stations();
    const std::size_t selected = std::min(snapshot.selected_index, stations.empty() ? 0 : stations.size() - 1);
    const ThemeColors theme = themeInfo(theme_).colors;

    if (stations.empty()) {
        if (win_marquee_) {
            lv_label_set_text(win_marquee_, "No stations");
        }
        if (win_state_) {
            lv_label_set_text(win_state_, stateLabel(snapshot.state));
        }
        if (win_meta_) {
            lv_label_set_text(win_meta_, "");
        }
    } else {
        const Station& station = stations[selected];
        if (win_marquee_) {
            lv_label_set_text(win_marquee_, station.name.c_str());
        }
        if (win_state_) {
            lv_label_set_text(win_state_, stateLabel(snapshot.state));
        }
        if (win_meta_) {
            std::string meta;
            if (station.bitrate > 0) {
                meta += std::to_string(station.bitrate) + " kbps";
            }
            if (!station.codec.empty()) {
                if (!meta.empty()) {
                    meta += " • ";
                }
                meta += station.codec;
            }
            if (!meta.empty()) {
                meta += " • ";
            }
            meta += std::to_string(selected + 1) + "/" + std::to_string(stations.size());
            lv_label_set_text(win_meta_, meta.c_str());
        }
    }

    // Marquee: scroll long station names horizontally inside the clip box.
    if (win_marquee_ && win_clip_) {
        const char* text = lv_label_get_text(win_marquee_);
        const int text_w = lv_text_get_width(text, static_cast<uint32_t>(std::strlen(text)),
                                             &lv_font_montserrat_14, 0);
        const int clip_w = lv_obj_get_width(win_clip_);
        int offset = 0;
        if (text_w > clip_w) {
            const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                        std::chrono::steady_clock::now() - win_marquee_start_)
                                        .count();
            const float seconds = static_cast<float>(elapsed_ms) / 1000.0f;
            const float span = static_cast<float>(text_w + 24);
            offset = -static_cast<int>(std::fmod(seconds * 26.0f, span));
        }
        lv_obj_set_pos(win_marquee_, offset, 0);
    }

    if (win_play_) {
        const bool playing = snapshot.state == PlaybackState::Playing;
        lv_label_set_text(win_play_, playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
        lv_obj_set_style_text_color(win_play_, colorFromHex(playing ? theme.accent : theme.text), 0);
    }

    if (win_volume_bar_) {
        lv_bar_set_value(win_volume_bar_, snapshot.muted ? 0 : std::clamp(snapshot.volume, 0, 100), LV_ANIM_OFF);
    }
    if (win_volume_value_) {
        char value_text[16];
        if (snapshot.muted) {
            std::snprintf(value_text, sizeof(value_text), "MUTE");
        } else {
            std::snprintf(value_text, sizeof(value_text), "%d%%", std::clamp(snapshot.volume, 0, 100));
        }
        lv_label_set_text(win_volume_value_, value_text);
    }

    if (!win_spectrum_ || win_spectrum_buffer_.empty()) {
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (win_spectrum_last_frame_.time_since_epoch().count() != 0) {
        const auto elapsed =
            std::chrono::duration_cast<std::chrono::milliseconds>(now - win_spectrum_last_frame_).count();
        if (elapsed < 33) {
            return;
        }
    }
    win_spectrum_last_frame_ = now;

    constexpr int kW = 288;
    constexpr int kH = 22;
    const ScreenRgb lcd_bg = rgbFromHex(theme.overlay);
    const ScreenRgb accent = rgbFromHex(theme.accent);
    const ScreenRgb text = rgbFromHex(theme.text);
    const ScreenRgb subdued = rgbFromHex(theme.subdued);
    std::fill(win_spectrum_buffer_.begin(), win_spectrum_buffer_.end(), toRgb565(lcd_bg));

    // Unlit LED ladder.
    const std::uint16_t dim = scaledColor565(subdued, 0.12f);
    for (std::size_t b = 0; b < kAudioBandCount; ++b) {
        const int x = 3 + static_cast<int>(b) * 18;
        for (int y = 2; y < kH; ++y) {
            for (int dx = 0; dx < 12; ++dx) {
                win_spectrum_buffer_[static_cast<std::size_t>(y * kW + x + dx)] = dim;
            }
        }
    }

    const AudioSpectrum audio = audio_reactor_.snapshot();
    if (audio.active && audio.level > 0.01f) {
        for (std::size_t b = 0; b < kAudioBandCount; ++b) {
            const int x = 3 + static_cast<int>(b) * 18;
            const int h = std::clamp(
                static_cast<int>(std::lround(audio.bands[b] * static_cast<float>(kH - 2))), 1, kH - 1);
            const bool hot = (b * 3) >= (kAudioBandCount * 2);
            const ScreenRgb base = hot ? text : accent;
            for (int y = 0; y < h; ++y) {
                const float t = 0.5f + 0.5f * (1.0f - static_cast<float>(y) / static_cast<float>(kH));
                const std::uint16_t color = toRgb565(scaleRgb(base, t));
                const int row = (kH - 1 - y) * kW;
                for (int dx = 0; dx < 12; ++dx) {
                    win_spectrum_buffer_[static_cast<std::size_t>(row + x + dx)] = color;
                }
            }
        }
    }
    lv_obj_invalidate(win_spectrum_);
}

void OtrDeviceScreen::renderNowPlaying(const PlaybackModel& playback)
{
    if (view_mode_ != ViewMode::NowPlaying || !now_panel_) {
        return;
    }
    if (screensaver_active_ || game_active_) {
        return;
    }

    const PlaybackSnapshot snapshot = playback.snapshot();
    const std::vector<Station> stations = playback.stations();
    const std::size_t selected = std::min(snapshot.selected_index, stations.empty() ? 0 : stations.size() - 1);

    if (stations.empty()) {
        if (now_avatar_label_) {
            lv_label_set_text(now_avatar_label_, "?");
        }
        if (now_title_) {
            lv_label_set_text(now_title_, "No stations");
        }
        if (now_state_) {
            lv_label_set_text(now_state_, stateLabel(snapshot.state));
        }
        if (now_meta_) {
            lv_label_set_text(now_meta_, "Search or add a URL station");
        }
        if (now_fav_) {
            lv_label_set_text(now_fav_, "");
        }
    } else {
        const Station& station = stations[selected];

        auto collect_initials = [&](bool letters_only) {
            std::string out;
            bool take_next = true;
            for (unsigned char ch : station.name) {
                const bool usable = letters_only ? (std::isalpha(ch) != 0) : (std::isalnum(ch) != 0);
                if (usable) {
                    if (take_next) {
                        out.push_back(static_cast<char>(std::toupper(ch)));
                        take_next = false;
                        if (out.size() == 2) {
                            break;
                        }
                    }
                } else {
                    take_next = true;
                }
            }
            return out;
        };
        std::string initials = collect_initials(true);
        if (initials.empty()) {
            initials = collect_initials(false);
        }
        if (initials.empty()) {
            initials = "OTR";
        }
        if (now_avatar_label_) {
            lv_label_set_text(now_avatar_label_, initials.c_str());
        }
        if (now_title_) {
            lv_label_set_text(now_title_, station.name.c_str());
        }
        if (now_state_) {
            char state_text[64];
            std::snprintf(state_text, sizeof(state_text), "%s • %zu/%zu", stateLabel(snapshot.state), selected + 1,
                          stations.size());
            lv_label_set_text(now_state_, state_text);
        }
        if (now_meta_) {
            std::string meta;
            if (!station.codec.empty()) {
                meta += station.codec;
            }
            if (station.bitrate > 0) {
                if (!meta.empty()) {
                    meta += " • ";
                }
                meta += std::to_string(station.bitrate) + " kbps";
            }
            if (!station.countrycode.empty()) {
                if (!meta.empty()) {
                    meta += " • ";
                }
                meta += station.countrycode;
            }
            if (meta.empty()) {
                meta = "Station " + std::to_string(selected + 1) + " of " + std::to_string(stations.size());
            }
            lv_label_set_text(now_meta_, meta.c_str());
        }
        if (now_fav_) {
            lv_label_set_text(now_fav_, station.is_favorite ? "* FAVORITE" : "");
        }
    }

    if (now_volume_label_) {
        char volume_text[32];
        std::snprintf(volume_text, sizeof(volume_text), "%s",
                      snapshot.muted ? "Vol muted"
                                     : ("Vol " + std::to_string(std::clamp(snapshot.volume, 0, 100)) + "%").c_str());
        lv_label_set_text(now_volume_label_, volume_text);
    }
    if (now_volume_bar_) {
        lv_bar_set_value(now_volume_bar_, snapshot.muted ? 0 : std::clamp(snapshot.volume, 0, 100), LV_ANIM_OFF);
    }

    if (!now_spectrum_ || now_spectrum_buffer_.empty()) {
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (now_spectrum_last_frame_.time_since_epoch().count() != 0) {
        const auto elapsed =
            std::chrono::duration_cast<std::chrono::milliseconds>(now - now_spectrum_last_frame_).count();
        if (elapsed < 33) {
            return;
        }
    }
    now_spectrum_last_frame_ = now;

    constexpr int kW = 300;
    constexpr int kH = 30;
    const ThemeColors theme = themeInfo(theme_).colors;
    const ScreenRgb bg = rgbFromHex(theme.background);
    const ScreenRgb accent = rgbFromHex(theme.accent);
    const ScreenRgb text = rgbFromHex(theme.text);
    const ScreenRgb subdued = rgbFromHex(theme.subdued);
    std::fill(now_spectrum_buffer_.begin(), now_spectrum_buffer_.end(), toRgb565(bg));

    const AudioSpectrum audio = audio_reactor_.snapshot();
    if (audio.active && audio.level > 0.01f) {
        for (std::size_t b = 0; b < kAudioBandCount; ++b) {
            const int x = 6 + static_cast<int>(b) * 18;
            const int h = std::clamp(
                static_cast<int>(std::lround(audio.bands[b] * static_cast<float>(kH - 2))), 1, kH - 1);
            const bool hot = (b * 3) >= (kAudioBandCount * 2);
            const ScreenRgb base = hot ? text : accent;
            for (int y = 0; y < h; ++y) {
                const float t = 0.45f + 0.55f * (1.0f - static_cast<float>(y) / static_cast<float>(kH));
                const std::uint16_t color = toRgb565(scaleRgb(base, t));
                const int row = (kH - 1 - y) * kW;
                for (int dx = 0; dx < 12 && x + dx < kW; ++dx) {
                    now_spectrum_buffer_[static_cast<std::size_t>(row + x + dx)] = color;
                }
            }
        }
    } else {
        const std::uint16_t idle_color = scaledColor565(subdued, 0.28f);
        for (int x = 6; x < kW - 6; ++x) {
            now_spectrum_buffer_[static_cast<std::size_t>((kH - 1) * kW + x)] = idle_color;
        }
    }
    lv_obj_invalidate(now_spectrum_);
}

void OtrDeviceScreen::renderRadioView(const PlaybackModel& playback)
{
    if (view_mode_ != ViewMode::Radio || !radio_canvas_ || radio_buffer_.empty()) {
        return;
    }
    if (screensaver_active_ || game_active_ || settings_visible_ || searchVisible() || deleteConfirmVisible()) {
        return;
    }

    const PlaybackSnapshot snapshot = playback.snapshot();
    const std::vector<Station> stations = playback.stations();
    const std::size_t selected = std::min(snapshot.selected_index, stations.empty() ? 0 : stations.size() - 1);
    const int station_count = static_cast<int>(stations.size());
    const int station_index = stations.empty() ? 0 : static_cast<int>(selected);

    const bool changed = !radio_has_rendered_ || radio_last_theme_ != theme_ ||
                         radio_last_station_index_ != station_index ||
                         radio_last_station_count_ != station_count ||
                         radio_last_state_ != snapshot.state || radio_last_volume_ != snapshot.volume ||
                         radio_last_muted_ != snapshot.muted;
    const bool animated = snapshot.state == PlaybackState::Playing;
    if (!changed && !animated) {
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    if (changed) {
        radio_last_frame_ = {};
    } else if (radio_last_frame_.time_since_epoch().count() != 0) {
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - radio_last_frame_).count();
        if (elapsed < 33) {
            return;
        }
    }
    radio_last_frame_ = now;

    const float seconds =
        static_cast<float>(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count()) /
        1000.0f;
    drawRadioCabinet(radio_buffer_.data(), themeInfo(theme_).colors, seconds, station_index, station_count,
                     snapshot.state, snapshot.volume, snapshot.muted);
    lv_obj_invalidate(radio_canvas_);

    radio_has_rendered_ = true;
    radio_last_theme_ = theme_;
    radio_last_station_index_ = station_index;
    radio_last_station_count_ = station_count;
    radio_last_state_ = snapshot.state;
    radio_last_volume_ = snapshot.volume;
    radio_last_muted_ = snapshot.muted;
}

void OtrDeviceScreen::render(const PlaybackModel& playback, const BatterySnapshot& battery)
{
    if (!root_) {
        return;
    }

    pollSearch(playback);

    const auto now = std::chrono::steady_clock::now();
    if (screensaver_mode_ != ScreensaverMode::Off && !screensaver_active_ && !game_active_ &&
        !settings_visible_ && !searchVisible() && !deleteConfirmVisible() &&
        !qrOverlayVisible() && !help_visible_) {
        const auto timeout = timeoutDuration(screensaver_timeout_);
        if (timeout.count() > 0 && last_activity_.time_since_epoch().count() > 0 &&
            now - last_activity_ >= timeout) {
            screensaver_active_ = true;
            syncScreensaverState();
        }
    }
    if (screensaver_mode_ == ScreensaverMode::Off && screensaver_active_) {
        screensaver_active_ = false;
        syncScreensaverState();
    }

    const PlaybackSnapshot snapshot = playback.snapshot();
    const std::vector<Station> stations = playback.stations();
    const std::size_t selected = std::min(snapshot.selected_index, stations.empty() ? 0 : stations.size() - 1);
    const std::size_t window_size = std::min<std::size_t>(kVisibleRows, stations.size());
    std::size_t start = 0;
    if (stations.size() > window_size && selected >= window_size / 2) {
        start = selected - (window_size / 2);
        if (start + window_size > stations.size()) {
            start = stations.size() - window_size;
        }
    }

    const std::string station_name = stations.empty() ? std::string("No stations") : playback.selectedStation().name;
    const bool list_view = view_mode_ == ViewMode::List && !screensaver_active_ && !game_active_;

    lv_label_set_text(state_, stateLabel(snapshot.state));
    lv_label_set_text(station_, station_name.c_str());
    lv_label_set_text(message_, snapshot.message.c_str());
    if (message_) {
        if (list_view && snapshot.state == PlaybackState::Error) {
            lv_obj_clear_flag(message_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(message_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (radio_station_) {
        lv_label_set_text(radio_station_, station_name.c_str());
    }
    if (radio_meta_) {
        char meta[80];
        std::snprintf(meta, sizeof(meta), "%s • %zu/%zu", stateLabel(snapshot.state),
                      stations.empty() ? std::size_t(0) : selected + 1, stations.size());
        lv_label_set_text(radio_meta_, meta);
    }
    if (radio_frequency_) {
        const float norm = stations.size() <= 1
                               ? 0.5f
                               : static_cast<float>(selected) / static_cast<float>(stations.size() - 1);
        const float frequency_mhz = 5.900f + norm * 9.700f;
        char frequency_text[24];
        std::snprintf(frequency_text, sizeof(frequency_text), "SW %.3f MHz", static_cast<double>(frequency_mhz));
        lv_label_set_text(radio_frequency_, frequency_text);
    }

    if (volume_overlay_) {
        if (snapshot.volume_feedback_visible) {
            lv_obj_clear_flag(volume_overlay_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_align(volume_overlay_, LV_ALIGN_BOTTOM_MID, 0, -18);
            char text[32];
            std::snprintf(text, sizeof(text), "Volume %d%%%s", std::clamp(snapshot.volume, 0, 100),
                          snapshot.muted ? " (muted)" : "");
            lv_label_set_text(volume_label_, text);
            lv_bar_set_value(volume_bar_, snapshot.muted ? 0 : std::clamp(snapshot.volume, 0, 100), LV_ANIM_OFF);
        } else {
            lv_obj_add_flag(volume_overlay_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    for (std::size_t row = 0; row < rows_.size(); ++row) {
        const std::size_t index = start + row;
        const bool visible = list_view && row < window_size && index < stations.size();
        if (!visible) {
            lv_obj_add_flag(rows_[row].container, LV_OBJ_FLAG_HIDDEN);
            continue;
        }

        lv_obj_clear_flag(rows_[row].container, LV_OBJ_FLAG_HIDDEN);

        const Station& station = stations[index];
        std::string index_text = std::to_string(index + 1);
        if (index_text.size() < 2) {
            index_text.insert(index_text.begin(), '0');
        }
        lv_label_set_text(rows_[row].index, index_text.c_str());
        const std::string display_name = (station.is_favorite ? "* " : "") + station.name;
        lv_label_set_text(rows_[row].name, display_name.c_str());
        lv_obj_set_pos(rows_[row].container, kListX, kListY + static_cast<int>(row) * (kRowHeight + kRowGap));
        lv_obj_set_style_bg_color(rows_[row].container,
                                  colorFromHex(index == selected ? themeInfo(theme_).colors.row_active
                                                                 : themeInfo(theme_).colors.row),
                                  0);
        lv_obj_set_style_bg_opa(rows_[row].container, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(rows_[row].container, index == selected ? 1 : 0, 0);
        lv_obj_set_style_border_color(rows_[row].container, colorFromHex(themeInfo(theme_).colors.accent), 0);
        lv_obj_set_style_text_color(rows_[row].name,
                                    colorFromHex(index == selected ? themeInfo(theme_).colors.text
                                                                   : themeInfo(theme_).colors.subdued),
                                    0);
    }

    syncSettingsVisibility();
    syncViewVisibility();
    syncSettingsLabels();
    updateScreensaverEffect();
    applyTheme();
    syncDeleteConfirmVisibility();
    syncDeleteConfirmLabels();
    renderSearch();
    renderRadioView(playback);
    renderNowPlaying(playback);
    renderWinamp(playback);
    renderDeck(playback);
    syncBatteryState(battery);
    if (game_active_) {
        lv_label_set_text(state_, "TETRIS");
        if (tetris_.panel()) {
            lv_obj_move_foreground(tetris_.panel());
        }
    }
}

}  // namespace otr
