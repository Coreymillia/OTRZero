#include "device/otr_device_screen.hpp"

#include "device/plasma_screensaver.hpp"
#include "ui/device_keys.hpp"

#include <lvgl.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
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

void drawScreensaverScope(std::uint16_t* pixels, const ThemeColors& theme, float seconds)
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

    const int sweep_x = static_cast<int>(std::fmod(seconds * 78.0f, static_cast<float>(kScreenWidth)));
    drawLine(pixels, sweep_x, 0, sweep_x, kScreenHeight - 1, scaledColor565(accent, 0.18f));
    if (sweep_x + 1 < kScreenWidth) {
        drawLine(pixels, sweep_x + 1, 0, sweep_x + 1, kScreenHeight - 1, scaledColor565(accent, 0.09f));
    }
}

void drawScreensaverRain(std::uint16_t* pixels, const ThemeColors& theme, float seconds)
{
    const ScreenRgb bg = rgbFromHex(theme.background);
    const ScreenRgb accent = rgbFromHex(theme.accent);
    const ScreenRgb text = rgbFromHex(theme.text);
    fillScreen(pixels, toRgb565(bg));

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
        const float head_y = std::fmod(seconds * speed + h3 * range, range) - trail_length;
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

void drawScreensaverOrbit(std::uint16_t* pixels, const ThemeColors& theme, float seconds)
{
    const ScreenRgb bg = rgbFromHex(theme.background);
    const ScreenRgb accent = rgbFromHex(theme.accent);
    const ScreenRgb text = rgbFromHex(theme.text);
    const ScreenRgb subdued = rgbFromHex(theme.subdued);
    fillScreen(pixels, toRgb565(bg));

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
        const float angle = seconds * speed + h2 * 6.2831853f;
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

    const int pulse = 4 + static_cast<int>(2.0f * (0.5f + 0.5f * std::sin(seconds * 2.2f)));
    drawFilledRect(pixels, cx - pulse / 2, cy - pulse / 2, pulse, pulse, scaledColor565(text, 0.8f));
}

void drawScreensaverPulse(std::uint16_t* pixels, const ThemeColors& theme, float seconds)
{
    const ScreenRgb bg = rgbFromHex(theme.background);
    const ScreenRgb accent = rgbFromHex(theme.accent);
    const ScreenRgb text = rgbFromHex(theme.text);
    const ScreenRgb subdued = rgbFromHex(theme.subdued);
    fillScreen(pixels, toRgb565(bg));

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
        const float speed_x = 35.0f + h1 * 45.0f;
        const float speed_y = 28.0f + h2 * 42.0f;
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
            const int size = trail == 0 ? 4 : (trail < 3 ? 3 : 2);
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
    lv_obj_align(settings_theme_row_, LV_ALIGN_TOP_LEFT, 0, 28);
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
    lv_obj_align(settings_screensaver_row_, LV_ALIGN_TOP_LEFT, 0, 42);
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
    lv_obj_align(settings_timeout_row_, LV_ALIGN_TOP_LEFT, 0, 56);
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
    lv_obj_align(settings_url_row_, LV_ALIGN_TOP_LEFT, 0, 70);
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
    lv_obj_align(settings_search_row_, LV_ALIGN_TOP_LEFT, 0, 86);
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
    lv_obj_align(settings_qr_row_, LV_ALIGN_TOP_LEFT, 0, 100);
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

    settings_status_ = lv_label_create(settings_panel_);
    lv_label_set_text(settings_status_, "Up/Down choose a row.");
    lv_label_set_long_mode(settings_status_, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(settings_status_, 132);
    lv_obj_set_style_text_font(settings_status_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_status_, LV_ALIGN_TOP_LEFT, 0, 115);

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
    lv_label_set_text(radio_hint_, "F/X tune  Enter play  Tab menu");
    lv_obj_set_style_text_font(radio_hint_, &lv_font_montserrat_10, 0);
    lv_obj_align(radio_hint_, LV_ALIGN_TOP_LEFT, 14, 121);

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
    lv_label_set_text(footer_, "Tab menu | Bksp delete");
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

    syncSettingsVisibility();
    syncSearchVisibility();
    syncDeleteConfirmVisibility();
    syncQrOverlayVisibility();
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
    delete_target_key_.clear();
    delete_target_name_.clear();
    settings_visible_ = false;
    custom_url_editing_ = false;
    screensaver_mode_ = ScreensaverMode::Scope;
    screensaver_active_ = false;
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
    constexpr int kModeCount = 9;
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

void OtrDeviceScreen::cycleView()
{
    view_mode_ = (view_mode_ == ViewMode::List) ? ViewMode::Radio : ViewMode::List;
    radio_last_frame_ = {};
    radio_has_rendered_ = false;
    syncViewVisibility();
    syncSettingsLabels();
    syncSettingsFocus();
    applyTheme();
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
        const int count = 8;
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
                cycleView();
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
                    openSearch();
                }
                return true;
            case SettingsItem::QrCodes:
                if (key == device_key::Enter) {
                    openQrOverlay();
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
    if (settings_visible_ && !searchVisible() && !qr_overlay_visible_) {
        lv_obj_clear_flag(settings_panel_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(settings_panel_);
        lv_obj_align(settings_panel_, LV_ALIGN_CENTER, 0, 0);
    } else {
        lv_obj_add_flag(settings_panel_, LV_OBJ_FLAG_HIDDEN);
    }
}

void OtrDeviceScreen::syncViewVisibility()
{
    const bool radio_view = view_mode_ == ViewMode::Radio;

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

    if (message_) {
        if (radio_view) {
            lv_obj_add_flag(message_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_clear_flag(message_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (footer_) {
        if (radio_view) {
            lv_obj_add_flag(footer_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_clear_flag(footer_, LV_OBJ_FLAG_HIDDEN);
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

    for (const auto& row : rows_) {
        if (!row.container) {
            continue;
        }
        if (radio_view) {
            lv_obj_add_flag(row.container, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_clear_flag(row.container, LV_OBJ_FLAG_HIDDEN);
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
        tetriminos_screensaver_.reset();
        fractal_screensaver_.reset();
        lv_obj_clear_flag(screensaver_panel_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(screensaver_panel_);
        lv_obj_set_style_bg_color(screensaver_panel_, lv_color_hex(0x000000), 0);
        lv_obj_set_style_bg_opa(screensaver_panel_, LV_OPA_COVER, 0);
    } else {
        lv_obj_add_flag(screensaver_panel_, LV_OBJ_FLAG_HIDDEN);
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
    std::uint16_t* pixels = screensaver_buffer_.data();

    switch (screensaver_mode_) {
        case ScreensaverMode::Off:
            fillScreen(pixels, 0x0000);
            break;
        case ScreensaverMode::Scope:
            drawScreensaverScope(pixels, theme, seconds);
            break;
        case ScreensaverMode::Rain:
            drawScreensaverRain(pixels, theme, seconds);
            break;
        case ScreensaverMode::Orbit:
            drawScreensaverOrbit(pixels, theme, seconds);
            break;
        case ScreensaverMode::Pulse:
            drawScreensaverPulse(pixels, theme, seconds);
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

void OtrDeviceScreen::openSearch()
{
    search_client_.cancel();
    search_mode_ = SearchMode::Input;
    search_focus_ = SearchFocus::Query;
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
            closeSearch(true);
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

void OtrDeviceScreen::renderRadioView(const PlaybackModel& playback)
{
    if (view_mode_ != ViewMode::Radio || !radio_canvas_ || radio_buffer_.empty()) {
        return;
    }
    if (screensaver_active_ || settings_visible_ || searchVisible() || deleteConfirmVisible()) {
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
    if (screensaver_mode_ != ScreensaverMode::Off && !screensaver_active_ && !settings_visible_ &&
        !searchVisible() && !deleteConfirmVisible() && !qrOverlayVisible()) {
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
    const bool radio_view = view_mode_ == ViewMode::Radio;

    lv_label_set_text(state_, stateLabel(snapshot.state));
    lv_label_set_text(station_, station_name.c_str());
    lv_label_set_text(message_, snapshot.message.c_str());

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
        const bool visible = !radio_view && row < window_size && index < stations.size();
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
    syncBatteryState(battery);
}

}  // namespace otr
