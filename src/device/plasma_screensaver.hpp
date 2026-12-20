/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <cstdint>

namespace otr {

// Slow plasma field copied from DaliCam's screensaver animations.
void draw_plasma(std::uint16_t* pixels, float seconds);

}  // namespace otr
