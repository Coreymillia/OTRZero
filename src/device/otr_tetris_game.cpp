/*
 * Tetris vs CPU, adapted from DaliCam (SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD).
 * SPDX-License-Identifier: MIT
 */

#include "device/otr_tetris_game.hpp"

#include "ui/device_keys.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace otr {
namespace {

constexpr int kWidth = OtrTetrisGame::kWidth;
constexpr int kHeight = OtrTetrisGame::kHeight;
constexpr int kScreenHeight = 170;
constexpr int kCols = 10;
constexpr int kRows = 20;
constexpr int kCell = 6;
constexpr int kBoardWidth = kCols * kCell;
constexpr int kBoardHeight = kRows * kCell;
constexpr int kBoardY = 10;
constexpr int kHumanBoardX = 76;
constexpr int kCpuBoardX = 160;
constexpr int kLeftPanelX = 4;
constexpr int kLeftPanelY = 4;
constexpr int kLeftPanelW = 64;
constexpr int kLeftPanelH = 132;
constexpr int kRightPanelX = 228;
constexpr int kRightPanelY = 4;
constexpr int kRightPanelW = 88;
constexpr int kRightPanelH = 132;

constexpr std::uint16_t kBackground = 0x0841;
constexpr std::uint16_t kPanelFill = 0x1082;
constexpr std::uint16_t kPanelBorder = 0x4A69;
constexpr std::uint16_t kBoardFill = 0x0861;
constexpr std::uint16_t kGrid = 0x18E4;
constexpr std::uint16_t kText = 0xE73C;
constexpr std::uint16_t kTitle = 0x4E7F;
constexpr std::uint16_t kPieceColors[7] = {
    0x2E9B, 0xFE60, 0xF4C0, 0x2C9F, 0xFC1B, 0x34DF, 0xB81F,
};

constexpr std::uint32_t kMenuTitleColor = 0x4E7F;
constexpr std::uint32_t kMenuFocusColor = 0xFFD166;
constexpr std::uint32_t kMenuTextColor = 0xC8D6DF;
constexpr std::uint32_t kMenuMutedColor = 0x9AC3D6;
constexpr std::uint32_t kMenuDimColor = 0x7E8C96;
constexpr std::uint32_t kMenuAccentColor = 0xE73C;
constexpr std::uint32_t kOverlayBackground = 0x08101A;

constexpr int kControlCount = 7;
constexpr std::array<const char*, kControlCount> kControlNames = {
    "Left", "Right", "Soft drop", "Hard drop", "Rotate CW", "Rotate CCW", "Hold",
};
constexpr std::array<const char*, kControlCount> kControlDefaults = {
    "a", "d", "s", "space", "w", "q", "c",
};

struct Cell {
    int x;
    int y;
};

constexpr std::array<std::array<Cell, 4>, 7> kBasePieces = {{
    {{{0, 0}, {1, 0}, {2, 0}, {3, 0}}}, // I
    {{{1, 0}, {2, 0}, {1, 1}, {2, 1}}}, // O
    {{{1, 0}, {0, 1}, {1, 1}, {2, 1}}}, // T
    {{{0, 0}, {0, 1}, {1, 1}, {2, 1}}}, // L
    {{{2, 0}, {0, 1}, {1, 1}, {2, 1}}}, // J
    {{{1, 0}, {2, 0}, {0, 1}, {1, 1}}}, // S
    {{{0, 0}, {1, 0}, {1, 1}, {2, 1}}}, // Z
}};

struct Piece {
    int type{-1};
    int x{3};
    int y{0};
    int rotation{0};
};

struct Player {
    bool cpu{false};
    std::array<uint8_t, kCols * kRows> board{};
    Piece current;
    int next_type{-1};
    int hold_type{-1};
    bool hold_used{false};
    std::array<int, 7> bag{};
    int bag_index{7};
    uint32_t rng{1};
    int lines{0};
    int level{1};
    int start_level{1};
    bool game_over{false};
    bool last_action_rotation{false};
    float fall_accum{0.0f};
    float lock_timer{0.0f};
    float ai_accum{0.0f};
    int target_x{3};
    int target_rot{0};
    float tspin_flash{0.0f};
};

Cell rotate_cell(Cell cell, int rotation) {
    for (int i = 0; i < (rotation & 3); ++i) {
        const int nx = 3 - cell.y;
        const int ny = cell.x;
        cell.x = nx;
        cell.y = ny;
    }
    return cell;
}

Cell piece_cell(int type, int rotation, int index) {
    return rotate_cell(kBasePieces[static_cast<std::size_t>(type)]
                                   [static_cast<std::size_t>(index)],
                       rotation);
}

bool fits(const Player& player, int type, int rotation, int x, int y) {
    if (type < 0 || type >= 7) {
        return false;
    }
    for (int i = 0; i < 4; ++i) {
        const auto cell = piece_cell(type, rotation, i);
        const int bx = x + cell.x;
        const int by = y + cell.y;
        if (bx < 0 || bx >= kCols || by >= kRows) {
            return false;
        }
        if (by >= 0 &&
            player.board[static_cast<std::size_t>(by * kCols + bx)] != 0) {
            return false;
        }
    }
    return true;
}

int ghost_y(const Player& player) {
    int y = player.current.y;
    while (fits(player, player.current.type, player.current.rotation,
                player.current.x, y + 1)) {
        ++y;
    }
    return y;
}

uint32_t next_random(uint32_t& state) {
    if (state == 0) {
        state = 1;
    }
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

int take_bag(Player& player) {
    if (player.bag_index >= 7) {
        for (int i = 0; i < 7; ++i) {
            player.bag[static_cast<std::size_t>(i)] = i;
        }
        for (int i = 6; i > 0; --i) {
            const int j = static_cast<int>(next_random(player.rng) %
                                           static_cast<uint32_t>(i + 1));
            std::swap(player.bag[static_cast<std::size_t>(i)],
                      player.bag[static_cast<std::size_t>(j)]);
        }
        player.bag_index = 0;
    }
    return player.bag[static_cast<std::size_t>(player.bag_index++)];
}

int landing_y(const Player& player, int type, int rotation, int x) {
    int y = 0;
    while (fits(player, type, rotation, x, y + 1)) {
        ++y;
    }
    return y;
}

float evaluate_placement(const Player& player, int type, int rotation, int x,
                         int y) {
    auto board = player.board;
    for (int i = 0; i < 4; ++i) {
        const auto cell = piece_cell(type, rotation, i);
        const int bx = x + cell.x;
        const int by = y + cell.y;
        if (bx >= 0 && bx < kCols && by >= 0 && by < kRows) {
            board[static_cast<std::size_t>(by * kCols + bx)] = 1;
        }
    }

    std::array<int, kCols> heights{};
    int holes = 0;
    for (int col = 0; col < kCols; ++col) {
        bool found = false;
        int height = 0;
        for (int row = 0; row < kRows; ++row) {
            if (board[static_cast<std::size_t>(row * kCols + col)] != 0) {
                if (!found) {
                    height = kRows - row;
                    found = true;
                }
            } else if (found) {
                ++holes;
            }
        }
        heights[static_cast<std::size_t>(col)] = height;
    }

    int aggregate = 0;
    int bumpiness = 0;
    int max_height = 0;
    for (int col = 0; col < kCols; ++col) {
        aggregate += heights[static_cast<std::size_t>(col)];
        max_height = std::max(max_height, heights[static_cast<std::size_t>(col)]);
        if (col > 0) {
            bumpiness += std::abs(heights[static_cast<std::size_t>(col)] -
                                  heights[static_cast<std::size_t>(col - 1)]);
        }
    }

    int completed = 0;
    for (int row = 0; row < kRows; ++row) {
        bool full = true;
        for (int col = 0; col < kCols; ++col) {
            if (board[static_cast<std::size_t>(row * kCols + col)] == 0) {
                full = false;
                break;
            }
        }
        if (full) {
            ++completed;
        }
    }

    return static_cast<float>(completed) * 760.0f -
           static_cast<float>(aggregate) * 5.0f -
           static_cast<float>(holes) * 34.0f -
           static_cast<float>(bumpiness) * 8.0f -
           static_cast<float>(max_height) * 4.0f;
}

void choose_ai_target(Player& player) {
    if (player.current.type < 0) {
        return;
    }
    const int type = player.current.type;
    float best_score = -1.0e9f;
    int best_x = player.current.x;
    int best_rot = player.current.rotation;
    for (int rot = 0; rot < 4; ++rot) {
        for (int x = -3; x < kCols; ++x) {
            bool any_in_bounds = false;
            const bool initial_fits = fits(player, type, rot, x, 0);
            if (!initial_fits) {
                continue;
            }
            for (int i = 0; i < 4; ++i) {
                const auto cell = piece_cell(type, rot, i);
                if (x + cell.x >= 0 && x + cell.x < kCols) {
                    any_in_bounds = true;
                }
            }
            if (!any_in_bounds) {
                continue;
            }
            const int y = landing_y(player, type, rot, x);
            const float score = evaluate_placement(player, type, rot, x, y);
            if (score > best_score) {
                best_score = score;
                best_x = x;
                best_rot = rot;
            }
        }
    }
    player.target_x = best_x;
    player.target_rot = best_rot;
}

void spawn_next(Player& player) {
    if (player.next_type < 0) {
        player.next_type = take_bag(player);
    }
    player.current = Piece{player.next_type, 3, 0, 0};
    player.next_type = take_bag(player);
    player.hold_used = false;
    player.fall_accum = 0.0f;
    player.lock_timer = 0.0f;
    player.ai_accum = 0.0f;
    player.last_action_rotation = false;
    if (!fits(player, player.current.type, 0, 3, 0)) {
        player.game_over = true;
        player.current.type = -1;
        return;
    }
    if (player.cpu) {
        choose_ai_target(player);
    }
}

void reset_player(Player& player, bool cpu, int start_level, uint32_t seed) {
    player = Player{};
    player.cpu = cpu;
    player.start_level = std::clamp(start_level, 1, OtrTetrisGame::kMaxLevel);
    player.level = player.start_level;
    player.rng = seed == 0 ? 1 : seed;
    player.bag_index = 7;
    player.hold_type = -1;
    player.next_type = -1;
    spawn_next(player);
}

bool move_piece(Player& player, int dx, int dy, bool clear_rotation) {
    if (player.current.type < 0 ||
        !fits(player, player.current.type, player.current.rotation,
              player.current.x + dx, player.current.y + dy)) {
        return false;
    }
    player.current.x += dx;
    player.current.y += dy;
    if (dx != 0 || clear_rotation) {
        player.last_action_rotation = false;
    }
    if (player.lock_timer > 0.0f) {
        player.lock_timer = 0.0f;
    }
    return true;
}

bool rotate_piece(Player& player, int direction) {
    if (player.current.type < 0) {
        return false;
    }
    if (player.current.type == 1) {
        player.last_action_rotation = false;
        return true;
    }
    static constexpr std::array<Cell, 11> kicks = {{
        {0, 0}, {-1, 0}, {1, 0}, {0, -1}, {-1, -1},
        {1, -1}, {-2, 0}, {2, 0}, {0, -2}, {-2, -1},
        {2, -1},
    }};
    const int new_rot = (player.current.rotation + (direction > 0 ? 1 : 3)) & 3;
    for (const auto& kick : kicks) {
        if (fits(player, player.current.type, new_rot,
                 player.current.x + kick.x, player.current.y + kick.y)) {
            player.current.x += kick.x;
            player.current.y += kick.y;
            player.current.rotation = new_rot;
            player.last_action_rotation = true;
            if (player.lock_timer > 0.0f) {
                player.lock_timer = 0.0f;
            }
            return true;
        }
    }
    return false;
}

void lock_piece(Player& player) {
    if (player.current.type < 0) {
        return;
    }

    bool t_spin = false;
    if (player.current.type == 2 && player.last_action_rotation) {
        Cell center{0, 0};
        bool found_center = false;
        for (int i = 0; i < 4 && !found_center; ++i) {
            const auto cell = piece_cell(player.current.type,
                                         player.current.rotation, i);
            int neighbors = 0;
            for (int j = 0; j < 4; ++j) {
                if (i == j) {
                    continue;
                }
                const auto other = piece_cell(player.current.type,
                                              player.current.rotation, j);
                if (std::abs(cell.x - other.x) + std::abs(cell.y - other.y) == 1) {
                    ++neighbors;
                }
            }
            if (neighbors == 3) {
                center = cell;
                found_center = true;
            }
        }
        if (found_center) {
            const int cx = player.current.x + center.x;
            const int cy = player.current.y + center.y;
            int corners = 0;
            const int offsets[4][2] = {{-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
            for (const auto& offset : offsets) {
                const int bx = cx + offset[0];
                const int by = cy + offset[1];
                if (bx < 0 || bx >= kCols || by >= kRows ||
                    (by >= 0 &&
                     player.board[static_cast<std::size_t>(by * kCols + bx)] != 0)) {
                    ++corners;
                }
            }
            t_spin = corners >= 3;
        }
    }

    for (int i = 0; i < 4; ++i) {
        const auto cell = piece_cell(player.current.type, player.current.rotation, i);
        const int bx = player.current.x + cell.x;
        const int by = player.current.y + cell.y;
        if (bx >= 0 && bx < kCols && by >= 0 && by < kRows) {
            player.board[static_cast<std::size_t>(by * kCols + bx)] = 1;
        }
    }

    int cleared = 0;
    for (int row = kRows - 1; row >= 0;) {
        bool full = true;
        for (int col = 0; col < kCols; ++col) {
            if (player.board[static_cast<std::size_t>(row * kCols + col)] == 0) {
                full = false;
                break;
            }
        }
        if (full) {
            for (int r = row; r > 0; --r) {
                for (int col = 0; col < kCols; ++col) {
                    player.board[static_cast<std::size_t>(r * kCols + col)] =
                        player.board[static_cast<std::size_t>((r - 1) * kCols + col)];
                }
            }
            for (int col = 0; col < kCols; ++col) {
                player.board[static_cast<std::size_t>(col)] = 0;
            }
            ++cleared;
        } else {
            --row;
        }
    }

    if (t_spin) {
        player.tspin_flash = 1.4f;
    }
    player.lines += cleared;
    player.level = std::min(
        OtrTetrisGame::kMaxLevel,
        player.start_level +
            player.lines / OtrTetrisGame::kLinesPerLevel);
    player.current.type = -1;
    player.last_action_rotation = false;
    spawn_next(player);
}

bool hold_piece(Player& player) {
    if (player.game_over || player.current.type < 0 || player.hold_used) {
        return false;
    }
    if (player.hold_type < 0) {
        player.hold_type = player.current.type;
        spawn_next(player);
        player.hold_used = true;
        return true;
    }
    const int swap_type = player.hold_type;
    player.hold_type = player.current.type;
    player.current = Piece{swap_type, 3, 0, 0};
    player.hold_used = true;
    player.fall_accum = 0.0f;
    player.lock_timer = 0.0f;
    player.last_action_rotation = false;
    if (!fits(player, player.current.type, 0, 3, 0)) {
        player.game_over = true;
        player.current.type = -1;
    }
    return true;
}

void hard_drop(Player& player) {
    if (player.current.type < 0) {
        return;
    }
    while (fits(player, player.current.type, player.current.rotation,
                player.current.x, player.current.y + 1)) {
        ++player.current.y;
    }
    player.fall_accum = 0.0f;
    player.lock_timer = 0.0f;
    lock_piece(player);
}

bool soft_drop(Player& player) {
    if (move_piece(player, 0, 1, true)) {
        player.fall_accum = 0.0f;
        return true;
    }
    return false;
}

float fall_interval_for(int level, const std::string& speed) {
    const double base = 0.72 * std::pow(0.90, std::max(0, level - 1));
    double multiplier = 1.0;
    if (speed == "slow") {
        multiplier = 1.25;
    } else if (speed == "fast") {
        multiplier = 0.80;
    }
    return static_cast<float>(std::max(0.12, base * multiplier));
}

void update_player(Player& player, float dt, const std::string& speed) {
    if (player.game_over || player.current.type < 0) {
        return;
    }
    if (player.tspin_flash > 0.0f) {
        player.tspin_flash = std::max(0.0f, player.tspin_flash - dt);
    }

    if (player.cpu) {
        player.ai_accum += dt;
        while (player.ai_accum >= 0.045f && player.current.type >= 0 &&
               !player.game_over) {
            player.ai_accum -= 0.045f;
            if (player.current.rotation != player.target_rot) {
                const int diff = (player.target_rot - player.current.rotation + 4) & 3;
                if (!rotate_piece(player, diff == 3 ? -1 : 1)) {
                    break;
                }
            } else if (player.current.x < player.target_x) {
                if (!move_piece(player, 1, 0, true)) {
                    break;
                }
            } else if (player.current.x > player.target_x) {
                if (!move_piece(player, -1, 0, true)) {
                    break;
                }
            } else {
                player.ai_accum = 0.0f;
                break;
            }
        }
    }

    const float interval = fall_interval_for(player.level, speed);
    const float gravity_interval =
        player.cpu ? std::max(0.07f, interval * 0.24f) : interval;
    if (fits(player, player.current.type, player.current.rotation,
             player.current.x, player.current.y + 1)) {
        player.lock_timer = 0.0f;
        player.fall_accum += dt;
        if (player.fall_accum >= gravity_interval) {
            player.fall_accum = std::fmod(player.fall_accum, gravity_interval);
            ++player.current.y;
        }
    } else {
        player.fall_accum = 0.0f;
        player.lock_timer += dt;
        if (player.lock_timer >= (player.cpu ? 0.12f : 0.40f)) {
            lock_piece(player);
        }
    }
}

std::string trim_copy(std::string value) {
    const auto not_space = [](unsigned char ch) { return !std::isspace(ch); };
    value.erase(value.begin(), std::find_if(value.begin(), value.end(), not_space));
    value.erase(std::find_if(value.rbegin(), value.rend(), not_space).base(), value.end());
    return value;
}

std::string lowercase_copy(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return value;
}

std::string normalize_game_key(std::string_view key) {
    auto normalized = lowercase_copy(trim_copy(std::string(key)));
    if (normalized == " ") {
        normalized = "space";
    }
    if (normalized == "space" || normalized == "left" || normalized == "right" ||
        normalized == "up" || normalized == "down" || normalized == "enter" ||
        normalized == "tab") {
        return normalized;
    }
    if (normalized.size() == 1 &&
        std::isalnum(static_cast<unsigned char>(normalized[0])) != 0 &&
        static_cast<unsigned char>(normalized[0]) < 128) {
        const char ch = static_cast<char>(std::tolower(static_cast<unsigned char>(normalized[0])));
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) {
            return std::string(1, ch);
        }
    }
    return {};
}

std::string key_token(std::uint32_t key) {
    if (key == device_key::Left) {
        return "left";
    }
    if (key == device_key::Right) {
        return "right";
    }
    if (key == device_key::Up) {
        return "up";
    }
    if (key == device_key::Down) {
        return "down";
    }
    if (key == device_key::Enter || key == '\r' || key == '\n') {
        return "enter";
    }
    if (key == device_key::Menu || key == '\t') {
        return "tab";
    }
    if (key == ' ' || key == device_key::Space) {
        return "space";
    }
    if (key >= 'A' && key <= 'Z') {
        return std::string(1, static_cast<char>(key - 'A' + 'a'));
    }
    if ((key >= 'a' && key <= 'z') || (key >= '0' && key <= '9')) {
        return std::string(1, static_cast<char>(key));
    }
    return {};
}

bool is_confirm_key(std::uint32_t key) {
    const auto token = key_token(key);
    return token == "enter" || token == "space";
}

bool key_is_up(std::uint32_t key) {
    return key == device_key::Up || key == 'w' || key == 'W';
}

bool key_is_down(std::uint32_t key) {
    return key == device_key::Down || key == 's' || key == 'S';
}

bool key_is_left(std::uint32_t key) {
    return key == device_key::Left || key == 'a' || key == 'A';
}

bool key_is_right(std::uint32_t key) {
    return key == device_key::Right || key == 'd' || key == 'D';
}

std::string key_label(const std::string& token) {
    if (token == "space") {
        return "Space";
    }
    if (token == "left") {
        return "Left";
    }
    if (token == "right") {
        return "Right";
    }
    if (token == "up") {
        return "Up";
    }
    if (token == "down") {
        return "Down";
    }
    if (token == "enter") {
        return "Enter";
    }
    if (token == "tab") {
        return "Tab";
    }
    if (token.size() == 1) {
        return std::string(1, static_cast<char>(std::toupper(static_cast<unsigned char>(token[0]))));
    }
    return token;
}

std::string& control_key_ref(OtrTetrisGame::Settings& settings, int index) {
    switch (index) {
        case 0: return settings.key_left;
        case 1: return settings.key_right;
        case 2: return settings.key_soft_drop;
        case 3: return settings.key_hard_drop;
        case 4: return settings.key_rotate_cw;
        case 5: return settings.key_rotate_ccw;
        default: return settings.key_hold;
    }
}

std::string control_key_value(const OtrTetrisGame::Settings& settings, int index) {
    switch (index) {
        case 0: return settings.key_left;
        case 1: return settings.key_right;
        case 2: return settings.key_soft_drop;
        case 3: return settings.key_hard_drop;
        case 4: return settings.key_rotate_cw;
        case 5: return settings.key_rotate_ccw;
        default: return settings.key_hold;
    }
}

std::filesystem::path tetris_settings_path() {
    if (const char* xdg_data_home = std::getenv("XDG_DATA_HOME");
        xdg_data_home && *xdg_data_home) {
        return std::filesystem::path(xdg_data_home) / "otrzero" / "tetris.ini";
    }
    if (const char* home = std::getenv("HOME"); home && *home) {
        return std::filesystem::path(home) / ".local" / "share" / "otrzero" / "tetris.ini";
    }
    return std::filesystem::path("otrzero-tetris.ini");
}

std::string speed_name(int speed_index) {
    switch (speed_index) {
        case 0: return "slow";
        case 2: return "fast";
        default: return "normal";
    }
}

int speed_index_from_name(const std::string& speed) {
    if (speed == "slow") {
        return 0;
    }
    if (speed == "fast") {
        return 2;
    }
    return 1;
}

const char* speed_label(int speed_index) {
    switch (speed_index) {
        case 0: return "Slow";
        case 2: return "Fast";
        default: return "Normal";
    }
}

// --- minimal 3x5 pixel font -------------------------------------------------

const char* glyph_rows(char ch) {
    switch (ch) {
        case 'T': return "111101010010010";
        case 'E': return "111100110100111";
        case 'R': return "110101110101101";
        case 'I': return "111010010010111";
        case 'S': return "111100111001111";
        case 'N': return "101111101101101";
        case 'X': return "101101010101101";
        case 'L': return "100100100100111";
        case 'H': return "101101111101101";
        case 'O': return "111101101101111";
        case 'D': return "110101101101110";
        case 'V': return "101101101101010";
        case 'Y': return "101101010010010";
        case 'U': return "101101101101111";
        case 'C': return "111100100100111";
        case 'P': return "111101111100100";
        case '-': return "000000111000000";
        case '0': return "111101101101111";
        case '1': return "010110010010111";
        case '2': return "111001111100111";
        case '3': return "111001111001111";
        case '4': return "101101111001001";
        case '5': return "111100111001111";
        case '6': return "111100111101111";
        case '7': return "111001010010010";
        case '8': return "111101111101111";
        case '9': return "111101111001111";
        default: return "000000000000000";
    }
}

void fill_rect(std::vector<uint16_t>& pixels, int x, int y, int w, int h,
               uint16_t color) {
    if (w <= 0 || h <= 0) {
        return;
    }
    const int x0 = std::max(0, x);
    const int y0 = std::max(0, y);
    const int x1 = std::min(kWidth, x + w);
    const int y1 = std::min(kHeight, y + h);
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            pixels[static_cast<std::size_t>(py * kWidth + px)] = color;
        }
    }
}

void draw_outline(std::vector<uint16_t>& pixels, int x, int y, int w, int h,
                  uint16_t color) {
    fill_rect(pixels, x, y, w, 1, color);
    fill_rect(pixels, x, y + h - 1, w, 1, color);
    fill_rect(pixels, x, y, 1, h, color);
    fill_rect(pixels, x + w - 1, y, 1, h, color);
}

void draw_text(std::vector<uint16_t>& pixels, const std::string& text, int x, int y,
               int scale, uint16_t color) {
    int cursor = x;
    for (char ch : text) {
        const char* rows = glyph_rows(ch);
        for (int row = 0; row < 5; ++row) {
            for (int col = 0; col < 3; ++col) {
                if (rows[row * 3 + col] == '1') {
                    fill_rect(pixels, cursor + col * scale, y + row * scale,
                              scale, scale, color);
                }
            }
        }
        cursor += 4 * scale;
    }
}

int text_width(const std::string& text, int scale) {
    return static_cast<int>(text.size()) * 4 * scale - scale;
}

uint16_t shade(uint16_t color, float factor) {
    const int r = (color >> 11) & 0x1F;
    const int g = (color >> 5) & 0x3F;
    const int b = color & 0x1F;
    const int nr = std::clamp(static_cast<int>(static_cast<float>(r) * factor), 0, 31);
    const int ng = std::clamp(static_cast<int>(static_cast<float>(g) * factor), 0, 63);
    const int nb = std::clamp(static_cast<int>(static_cast<float>(b) * factor), 0, 31);
    return static_cast<uint16_t>((nr << 11) | (ng << 5) | nb);
}

void draw_block(std::vector<uint16_t>& pixels, int x, int y, int size,
                uint16_t color, bool dim = false) {
    const uint16_t fill = dim ? shade(color, 0.55f) : color;
    fill_rect(pixels, x, y, size, size, fill);
    if (size >= 4) {
        const uint16_t light = shade(fill, 1.3f);
        const uint16_t dark = shade(fill, 0.55f);
        fill_rect(pixels, x, y, size, 1, light);
        fill_rect(pixels, x, y, 1, size, light);
        fill_rect(pixels, x, y + size - 1, size, 1, dark);
        fill_rect(pixels, x + size - 1, y, 1, size, dark);
    }
}

void draw_ghost_block(std::vector<uint16_t>& pixels, int x, int y, int size,
                      uint16_t color) {
    fill_rect(pixels, x, y, size, size, shade(color, 0.28f));
    draw_outline(pixels, x, y, size, size, shade(color, 0.75f));
}

void draw_piece_preview(std::vector<uint16_t>& pixels, int type, int box_x,
                        int box_y, int box_w, int box_h, int cell,
                        bool dim) {
    if (type < 0 || type >= 7) {
        return;
    }
    int min_x = 4, max_x = -1, min_y = 4, max_y = -1;
    for (int i = 0; i < 4; ++i) {
        const auto cell_pos = piece_cell(type, 0, i);
        min_x = std::min(min_x, cell_pos.x);
        max_x = std::max(max_x, cell_pos.x);
        min_y = std::min(min_y, cell_pos.y);
        max_y = std::max(max_y, cell_pos.y);
    }
    const int piece_w = (max_x - min_x + 1) * cell;
    const int piece_h = (max_y - min_y + 1) * cell;
    const int offset_x = box_x + (box_w - piece_w) / 2;
    const int offset_y = box_y + (box_h - piece_h) / 2;
    const uint16_t color = kPieceColors[static_cast<std::size_t>(type)];
    for (int i = 0; i < 4; ++i) {
        const auto cell_pos = piece_cell(type, 0, i);
        draw_block(pixels,
                   offset_x + (cell_pos.x - min_x) * cell,
                   offset_y + (cell_pos.y - min_y) * cell,
                   cell, color, dim);
    }
}

void draw_board(std::vector<uint16_t>& pixels, const Player& player, int board_x,
                bool show_ghost) {
    draw_outline(pixels, board_x - 3, kBoardY - 3, kBoardWidth + 6,
                 kBoardHeight + 6, kPanelBorder);
    fill_rect(pixels, board_x, kBoardY, kBoardWidth, kBoardHeight, kBoardFill);
    for (int col = 1; col < kCols; ++col) {
        fill_rect(pixels, board_x + col * kCell, kBoardY, 1, kBoardHeight, kGrid);
    }
    for (int row = 1; row < kRows; ++row) {
        fill_rect(pixels, board_x, kBoardY + row * kCell, kBoardWidth, 1, kGrid);
    }

    for (int row = 0; row < kRows; ++row) {
        for (int col = 0; col < kCols; ++col) {
            if (player.board[static_cast<std::size_t>(row * kCols + col)] != 0) {
                draw_block(pixels, board_x + col * kCell,
                           kBoardY + row * kCell, kCell, 0x7BEF);
            }
        }
    }

    if (show_ghost && player.current.type >= 0 && !player.game_over) {
        const int gy = ghost_y(player);
        const uint16_t color =
            kPieceColors[static_cast<std::size_t>(player.current.type)];
        for (int i = 0; i < 4; ++i) {
            const auto cell_pos = piece_cell(player.current.type,
                                             player.current.rotation, i);
            const int bx = player.current.x + cell_pos.x;
            const int by = gy + cell_pos.y;
            if (bx >= 0 && bx < kCols && by >= 0 && by < kRows) {
                // Do not paint over the active piece when it is already grounded.
                const int cy = player.current.y + cell_pos.y;
                if (by == cy) {
                    continue;
                }
                draw_ghost_block(pixels, board_x + bx * kCell,
                                 kBoardY + by * kCell, kCell, color);
            }
        }
    }

    if (player.current.type >= 0 && !player.game_over) {
        const uint16_t color =
            kPieceColors[static_cast<std::size_t>(player.current.type)];
        for (int i = 0; i < 4; ++i) {
            const auto cell_pos = piece_cell(player.current.type,
                                             player.current.rotation, i);
            const int bx = player.current.x + cell_pos.x;
            const int by = player.current.y + cell_pos.y;
            if (bx >= 0 && bx < kCols && by >= 0 && by < kRows) {
                draw_block(pixels, board_x + bx * kCell,
                           kBoardY + by * kCell, kCell, color);
            }
        }
    }
}

void draw_number(std::vector<uint16_t>& pixels, int value, int x, int y) {
    draw_text(pixels, std::to_string(value), x, y, 2, kTitle);
}

}  // namespace

struct OtrTetrisGame::Runtime {
    enum class Mode { Menu, Playing, GameOver };

    Mode mode{Mode::Menu};
    int start_level{1};
    int speed_index{1};
    int menu_focus{0};
    bool controls_open{false};
    int controls_focus{0};
    bool capturing_key{false};
    std::string controls_message;
    bool game_over_human_won{false};
    Player human;
    Player cpu;
    std::vector<uint16_t> pixels;
    uint32_t last_tick_ms{0};
    uint32_t seed_counter{1};
    std::uint32_t held_key{0};
    std::string held_token;
    uint32_t repeat_next_ms{0};
    bool repeat_active{false};
};

OtrTetrisGame::OtrTetrisGame() = default;

OtrTetrisGame::~OtrTetrisGame() = default;

void OtrTetrisGame::load_settings()
{
    Settings loaded;
    const std::filesystem::path path = tetris_settings_path();
    std::ifstream input(path);
    if (!input) {
        settings_ = loaded;
        return;
    }

    std::array<std::string, kControlCount> keys;
    for (int i = 0; i < kControlCount; ++i) {
        keys[static_cast<std::size_t>(i)] = kControlDefaults[static_cast<std::size_t>(i)];
    }

    std::string line;
    while (std::getline(input, line)) {
        line = trim_copy(line);
        if (line.empty() || line.front() == '#' || line.front() == ';') {
            continue;
        }
        const auto separator = line.find('=');
        if (separator == std::string::npos) {
            continue;
        }
        const std::string key = lowercase_copy(trim_copy(line.substr(0, separator)));
        const std::string value = trim_copy(line.substr(separator + 1));
        if (key == "start_level") {
            try {
                const int level = std::stoi(value);
                if (level >= 1 && level <= kMaxLevel) {
                    loaded.start_level = level;
                }
            } catch (...) {
            }
        } else if (key == "speed") {
            const std::string speed = lowercase_copy(value);
            if (speed == "slow" || speed == "normal" || speed == "fast") {
                loaded.speed = speed;
            }
        } else if (key == "left") {
            keys[0] = value;
        } else if (key == "right") {
            keys[1] = value;
        } else if (key == "soft_drop") {
            keys[2] = value;
        } else if (key == "hard_drop") {
            keys[3] = value;
        } else if (key == "rotate_cw") {
            keys[4] = value;
        } else if (key == "rotate_ccw") {
            keys[5] = value;
        } else if (key == "hold") {
            keys[6] = value;
        }
    }

    // Validate and make every binding unique, falling back to the defaults.
    std::array<std::string, kControlCount> resolved;
    for (int i = 0; i < kControlCount; ++i) {
        resolved[static_cast<std::size_t>(i)] = kControlDefaults[static_cast<std::size_t>(i)];
    }
    std::set<std::string> used;
    for (int i = 0; i < kControlCount; ++i) {
        std::string candidate = normalize_game_key(keys[static_cast<std::size_t>(i)]);
        if (candidate.empty() || used.count(candidate) != 0) {
            candidate = normalize_game_key(kControlDefaults[static_cast<std::size_t>(i)]);
        }
        if (candidate.empty() || used.count(candidate) != 0) {
            for (char ch = 'a'; ch <= 'z'; ++ch) {
                const std::string fallback(1, ch);
                if (used.count(fallback) == 0) {
                    candidate = fallback;
                    break;
                }
            }
        }
        if (candidate.empty()) {
            candidate = std::string(1, static_cast<char>('0' + (i % 10)));
        }
        used.insert(candidate);
        resolved[static_cast<std::size_t>(i)] = candidate;
    }

    loaded.key_left = resolved[0];
    loaded.key_right = resolved[1];
    loaded.key_soft_drop = resolved[2];
    loaded.key_hard_drop = resolved[3];
    loaded.key_rotate_cw = resolved[4];
    loaded.key_rotate_ccw = resolved[5];
    loaded.key_hold = resolved[6];
    settings_ = loaded;
}

void OtrTetrisGame::save_settings() const
{
    const std::filesystem::path path = tetris_settings_path();
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::ofstream output(path, std::ios::trunc);
    if (!output) {
        return;
    }
    output << "start_level=" << settings_.start_level << '\n';
    output << "speed=" << settings_.speed << '\n';
    output << "left=" << settings_.key_left << '\n';
    output << "right=" << settings_.key_right << '\n';
    output << "soft_drop=" << settings_.key_soft_drop << '\n';
    output << "hard_drop=" << settings_.key_hard_drop << '\n';
    output << "rotate_cw=" << settings_.key_rotate_cw << '\n';
    output << "rotate_ccw=" << settings_.key_rotate_ccw << '\n';
    output << "hold=" << settings_.key_hold << '\n';
}

void OtrTetrisGame::build_ui(lv_obj_t* parent, int y_offset)
{
    panel_ = lv_obj_create(parent);
    lv_obj_remove_style_all(panel_);
    lv_obj_set_size(panel_, kWidth, kScreenHeight - y_offset);
    lv_obj_set_pos(panel_, 0, y_offset);
    lv_obj_set_style_bg_color(panel_, lv_color_hex(kBackground), 0);
    lv_obj_set_style_bg_opa(panel_, LV_OPA_COVER, 0);
    lv_obj_clear_flag(panel_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(panel_, LV_OBJ_FLAG_HIDDEN);

    canvas_ = lv_canvas_create(panel_);
    lv_obj_remove_style_all(canvas_);
    lv_obj_set_size(canvas_, kWidth, kHeight);
    lv_obj_set_pos(canvas_, 0, 0);
    lv_obj_clear_flag(canvas_, LV_OBJ_FLAG_SCROLLABLE);
    lv_canvas_set_buffer(canvas_, runtime_->pixels.data(), kWidth, kHeight,
                         LV_COLOR_FORMAT_RGB565);

    auto make_overlay = [this]() {
        lv_obj_t* overlay = lv_obj_create(panel_);
        lv_obj_remove_style_all(overlay);
        lv_obj_set_size(overlay, kWidth, kHeight);
        lv_obj_set_pos(overlay, 0, 0);
        lv_obj_clear_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_bg_color(overlay, lv_color_hex(kOverlayBackground), 0);
        lv_obj_set_style_bg_opa(overlay, LV_OPA_COVER, 0);
        return overlay;
    };

    menu_overlay_ = make_overlay();

    menu_title_ = lv_label_create(menu_overlay_);
    lv_label_set_text(menu_title_, "TETRIS VS CPU");
    lv_obj_set_style_text_font(menu_title_, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(menu_title_, lv_color_hex(kMenuTitleColor), 0);
    lv_obj_align(menu_title_, LV_ALIGN_TOP_MID, 0, 6);

    menu_level_label_ = lv_label_create(menu_overlay_);
    lv_obj_set_style_text_font(menu_level_label_, &lv_font_montserrat_12, 0);
    lv_obj_align(menu_level_label_, LV_ALIGN_TOP_MID, 0, 34);

    menu_speed_label_ = lv_label_create(menu_overlay_);
    lv_obj_set_style_text_font(menu_speed_label_, &lv_font_montserrat_12, 0);
    lv_obj_align(menu_speed_label_, LV_ALIGN_TOP_MID, 0, 52);

    menu_controls_label_ = lv_label_create(menu_overlay_);
    lv_obj_set_style_text_font(menu_controls_label_, &lv_font_montserrat_12, 0);
    lv_obj_align(menu_controls_label_, LV_ALIGN_TOP_MID, 0, 70);

    auto* goal_label = lv_label_create(menu_overlay_);
    lv_label_set_text(goal_label, "Level cap 15  -  10 lines per level");
    lv_obj_set_style_text_font(goal_label, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(goal_label, lv_color_hex(kMenuMutedColor), 0);
    lv_obj_align(goal_label, LV_ALIGN_TOP_MID, 0, 90);

    auto* menu_hint = lv_label_create(menu_overlay_);
    lv_label_set_text(menu_hint, "Up/Down: select   Left/Right: change");
    lv_obj_set_style_text_font(menu_hint, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(menu_hint, lv_color_hex(kMenuTextColor), 0);
    lv_obj_align(menu_hint, LV_ALIGN_TOP_MID, 0, 102);

    auto* start_hint = lv_label_create(menu_overlay_);
    lv_label_set_text(start_hint, "Enter: start   Esc: exit");
    lv_obj_set_style_text_font(start_hint, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(start_hint, lv_color_hex(kMenuAccentColor), 0);
    lv_obj_align(start_hint, LV_ALIGN_TOP_MID, 0, 114);

    auto* remap_hint = lv_label_create(menu_overlay_);
    lv_label_set_text(remap_hint, "Select Controls to remap keys");
    lv_obj_set_style_text_font(remap_hint, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(remap_hint, lv_color_hex(kMenuDimColor), 0);
    lv_obj_align(remap_hint, LV_ALIGN_TOP_MID, 0, 127);

    // Collapsible controls sub-panel for remapping keys on the device.
    controls_overlay_ = make_overlay();
    lv_obj_add_flag(controls_overlay_, LV_OBJ_FLAG_HIDDEN);

    controls_title_ = lv_label_create(controls_overlay_);
    lv_label_set_text(controls_title_, "CONTROLS");
    lv_obj_set_style_text_font(controls_title_, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(controls_title_, lv_color_hex(kMenuTitleColor), 0);
    lv_obj_align(controls_title_, LV_ALIGN_TOP_MID, 0, 4);

    for (int i = 0; i < kControlCount; ++i) {
        auto* action = lv_label_create(controls_overlay_);
        lv_label_set_text(action, kControlNames[static_cast<std::size_t>(i)]);
        lv_obj_set_style_text_font(action, &lv_font_montserrat_10, 0);
        lv_obj_set_pos(action, 18, 24 + i * 13);
        controls_action_labels_[static_cast<std::size_t>(i)] = action;

        auto* value = lv_label_create(controls_overlay_);
        lv_label_set_text(value, "");
        lv_obj_set_style_text_font(value, &lv_font_montserrat_10, 0);
        lv_obj_align(value, LV_ALIGN_TOP_RIGHT, -18, 24 + i * 13);
        controls_value_labels_[static_cast<std::size_t>(i)] = value;
    }

    controls_hint_ = lv_label_create(controls_overlay_);
    lv_obj_set_width(controls_hint_, 304);
    lv_obj_set_style_text_align(controls_hint_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(controls_hint_, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(controls_hint_, lv_color_hex(kMenuMutedColor), 0);
    lv_obj_align(controls_hint_, LV_ALIGN_TOP_MID, 0, 125);

    game_over_overlay_ = make_overlay();
    lv_obj_add_flag(game_over_overlay_, LV_OBJ_FLAG_HIDDEN);

    game_over_title_ = lv_label_create(game_over_overlay_);
    lv_obj_set_style_text_font(game_over_title_, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(game_over_title_, lv_color_hex(kMenuTitleColor), 0);
    lv_obj_align(game_over_title_, LV_ALIGN_TOP_MID, 0, 24);

    game_over_result_ = lv_label_create(game_over_overlay_);
    lv_obj_set_style_text_font(game_over_result_, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(game_over_result_, lv_color_hex(kMenuAccentColor), 0);
    lv_obj_align(game_over_result_, LV_ALIGN_TOP_MID, 0, 50);

    game_over_lines_ = lv_label_create(game_over_overlay_);
    lv_obj_set_style_text_font(game_over_lines_, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(game_over_lines_, lv_color_hex(kMenuTextColor), 0);
    lv_obj_align(game_over_lines_, LV_ALIGN_TOP_MID, 0, 74);

    game_over_hint_ = lv_label_create(game_over_overlay_);
    lv_label_set_text(game_over_hint_, "Enter: play again   Esc: exit");
    lv_obj_set_style_text_font(game_over_hint_, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(game_over_hint_, lv_color_hex(kMenuMutedColor), 0);
    lv_obj_align(game_over_hint_, LV_ALIGN_TOP_MID, 0, 102);
}

bool OtrTetrisGame::create(lv_obj_t* parent, int y_offset, std::function<void()> on_exit)
{
    if (!parent) {
        return false;
    }
    destroy();
    on_exit_ = std::move(on_exit);
    load_settings();
    runtime_ = std::make_unique<Runtime>();
    runtime_->pixels.assign(static_cast<std::size_t>(kWidth * kHeight), kBackground);
    build_ui(parent, y_offset);
    timer_ = lv_timer_create(timer_cb, 33, this);
    repeat_timer_ = lv_timer_create(repeat_timer_cb, 40, this);
    active_ = false;
    refresh_menu_labels();
    refresh_controls_labels();
    refresh_overlay();
    return true;
}

void OtrTetrisGame::destroy()
{
    if (timer_) {
        lv_timer_delete(timer_);
        timer_ = nullptr;
    }
    if (repeat_timer_) {
        lv_timer_delete(repeat_timer_);
        repeat_timer_ = nullptr;
    }
    active_ = false;
    panel_ = nullptr;
    canvas_ = nullptr;
    menu_overlay_ = nullptr;
    menu_title_ = nullptr;
    menu_level_label_ = nullptr;
    menu_speed_label_ = nullptr;
    menu_controls_label_ = nullptr;
    controls_overlay_ = nullptr;
    controls_title_ = nullptr;
    controls_action_labels_.fill(nullptr);
    controls_value_labels_.fill(nullptr);
    controls_hint_ = nullptr;
    game_over_overlay_ = nullptr;
    game_over_title_ = nullptr;
    game_over_result_ = nullptr;
    game_over_lines_ = nullptr;
    game_over_hint_ = nullptr;
    runtime_.reset();
}

bool OtrTetrisGame::visible() const noexcept
{
    return panel_ != nullptr && !lv_obj_has_flag(panel_, LV_OBJ_FLAG_HIDDEN);
}

void OtrTetrisGame::open()
{
    if (!panel_ || !runtime_) {
        return;
    }
    active_ = true;
    auto& rt = *runtime_;
    rt.mode = Runtime::Mode::Menu;
    rt.menu_focus = 0;
    rt.controls_open = false;
    rt.controls_focus = 0;
    rt.capturing_key = false;
    rt.controls_message.clear();
    rt.game_over_human_won = false;
    rt.start_level = std::clamp(settings_.start_level, 1, kMaxLevel);
    rt.speed_index = speed_index_from_name(settings_.speed);
    rt.held_key = 0;
    rt.held_token.clear();
    rt.repeat_active = false;
    std::fill(rt.pixels.begin(), rt.pixels.end(), kBackground);
    if (canvas_) {
        lv_obj_invalidate(canvas_);
    }
    lv_obj_clear_flag(panel_, LV_OBJ_FLAG_HIDDEN);
    refresh_overlay();
    refresh_menu_labels();
    refresh_controls_labels();
}

void OtrTetrisGame::close()
{
    active_ = false;
    if (runtime_) {
        runtime_->capturing_key = false;
        runtime_->held_key = 0;
        runtime_->held_token.clear();
        runtime_->repeat_active = false;
    }
    if (panel_) {
        lv_obj_add_flag(panel_, LV_OBJ_FLAG_HIDDEN);
    }
}

void OtrTetrisGame::refresh_menu_labels()
{
    if (!runtime_ || !menu_level_label_) {
        return;
    }
    const std::string level_text =
        "Start level: " + std::to_string(runtime_->start_level);
    const std::string speed_text =
        std::string("Speed: ") + speed_label(runtime_->speed_index);
    const std::string controls_text =
        runtime_->controls_open ? "v Controls" : "> Controls";
    lv_label_set_text(menu_level_label_, level_text.c_str());
    lv_label_set_text(menu_speed_label_, speed_text.c_str());
    lv_label_set_text(menu_controls_label_, controls_text.c_str());
    lv_obj_set_style_text_color(
        menu_level_label_,
        lv_color_hex(runtime_->menu_focus == 0 ? kMenuFocusColor : kMenuTextColor), 0);
    lv_obj_set_style_text_color(
        menu_speed_label_,
        lv_color_hex(runtime_->menu_focus == 1 ? kMenuFocusColor : kMenuTextColor), 0);
    lv_obj_set_style_text_color(
        menu_controls_label_,
        lv_color_hex(runtime_->menu_focus == 2 ? kMenuFocusColor : kMenuTextColor), 0);
}

void OtrTetrisGame::refresh_controls_labels()
{
    if (!runtime_ || !controls_hint_) {
        return;
    }
    for (int i = 0; i < kControlCount; ++i) {
        auto* action = controls_action_labels_[static_cast<std::size_t>(i)];
        auto* value = controls_value_labels_[static_cast<std::size_t>(i)];
        if (!action || !value) {
            continue;
        }
        const bool focused = runtime_->controls_focus == i;
        lv_label_set_text(action, kControlNames[static_cast<std::size_t>(i)]);
        const std::string value_text =
            key_label(control_key_value(settings_, i));
        lv_label_set_text(value, value_text.c_str());
        lv_obj_set_style_text_color(
            action, lv_color_hex(focused ? kMenuFocusColor : kMenuTextColor), 0);
        lv_obj_set_style_text_color(
            value,
            lv_color_hex((focused && runtime_->capturing_key) ? kMenuFocusColor : kMenuAccentColor), 0);
    }
    if (runtime_->capturing_key) {
        const std::string text =
            std::string("Press a key for ") +
            kControlNames[static_cast<std::size_t>(runtime_->controls_focus)] +
            " (Esc cancels)";
        lv_label_set_text(controls_hint_, text.c_str());
        lv_obj_set_style_text_color(controls_hint_, lv_color_hex(kMenuFocusColor), 0);
    } else if (!runtime_->controls_message.empty()) {
        lv_label_set_text(controls_hint_, runtime_->controls_message.c_str());
        lv_obj_set_style_text_color(controls_hint_, lv_color_hex(kMenuFocusColor), 0);
    } else {
        lv_label_set_text(controls_hint_, "Up/Down: select   Enter: rebind   Esc: back");
        lv_obj_set_style_text_color(controls_hint_, lv_color_hex(kMenuMutedColor), 0);
    }
}

void OtrTetrisGame::refresh_overlay()
{
    if (!runtime_ || !menu_overlay_ || !controls_overlay_ || !game_over_overlay_) {
        return;
    }
    const auto mode = runtime_->mode;
    const bool show_menu = mode == Runtime::Mode::Menu && !runtime_->controls_open;
    const bool show_controls = mode == Runtime::Mode::Menu && runtime_->controls_open;
    const bool show_game_over = mode == Runtime::Mode::GameOver;

    if (show_menu) {
        lv_obj_clear_flag(menu_overlay_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(menu_overlay_, LV_OBJ_FLAG_HIDDEN);
    }
    if (show_controls) {
        lv_obj_clear_flag(controls_overlay_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(controls_overlay_, LV_OBJ_FLAG_HIDDEN);
    }
    if (show_game_over) {
        lv_obj_clear_flag(game_over_overlay_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(game_over_overlay_, LV_OBJ_FLAG_HIDDEN);
    }
    if (show_menu) {
        refresh_menu_labels();
    }
    if (show_controls) {
        refresh_controls_labels();
    }
    if (show_game_over) {
        lv_label_set_text(game_over_title_,
                          runtime_->game_over_human_won ? "YOU WIN!" : "GAME OVER");
        lv_label_set_text(game_over_result_,
                          runtime_->game_over_human_won ? "CPU topped out" : "You topped out");
        const std::string lines =
            "You: " + std::to_string(runtime_->human.lines) +
            " lines   CPU: " + std::to_string(runtime_->cpu.lines) + " lines";
        lv_label_set_text(game_over_lines_, lines.c_str());
    }
}

void OtrTetrisGame::start_game()
{
    if (!runtime_) {
        return;
    }
    const uint32_t base_seed =
        static_cast<uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count()) +
        runtime_->seed_counter++ * 2654435761u;
    reset_player(runtime_->human, false, runtime_->start_level, base_seed);
    reset_player(runtime_->cpu, true, runtime_->start_level, base_seed ^ 0x9E3779B9u);
    runtime_->mode = Runtime::Mode::Playing;
    runtime_->last_tick_ms = lv_tick_get();
    runtime_->held_key = 0;
    runtime_->held_token.clear();
    runtime_->repeat_active = false;
    refresh_overlay();
    render_canvas();
}

void OtrTetrisGame::finish_game(bool human_won)
{
    if (!runtime_) {
        return;
    }
    runtime_->mode = Runtime::Mode::GameOver;
    runtime_->game_over_human_won = human_won;
    runtime_->held_key = 0;
    runtime_->held_token.clear();
    runtime_->repeat_active = false;
    refresh_overlay();
}

void OtrTetrisGame::exit_screen()
{
    if (runtime_) {
        runtime_->held_key = 0;
        runtime_->held_token.clear();
        runtime_->repeat_active = false;
        runtime_->capturing_key = false;
    }
    if (on_exit_) {
        on_exit_();
    }
}

void OtrTetrisGame::update_game(float dt)
{
    if (!runtime_) {
        return;
    }
    const std::string speed = speed_name(runtime_->speed_index);
    update_player(runtime_->human, dt, speed);
    update_player(runtime_->cpu, dt, speed);
    if (runtime_->human.game_over || runtime_->cpu.game_over) {
        const bool human_won = runtime_->cpu.game_over && !runtime_->human.game_over;
        finish_game(human_won);
    }
}

bool OtrTetrisGame::handle_action(std::uint32_t key)
{
    if (!runtime_) {
        return false;
    }
    const std::string token = key_token(key);
    if (token.empty() || runtime_->human.game_over) {
        return false;
    }
    Player& human = runtime_->human;
    if (token == settings_.key_left) {
        move_piece(human, -1, 0, true);
        return true;
    }
    if (token == settings_.key_right) {
        move_piece(human, 1, 0, true);
        return true;
    }
    if (token == settings_.key_soft_drop) {
        soft_drop(human);
        return true;
    }
    if (token == settings_.key_hard_drop) {
        hard_drop(human);
        if (human.game_over) {
            finish_game(false);
        } else if (runtime_->cpu.game_over) {
            finish_game(true);
        } else {
            render_canvas();
        }
        return true;
    }
    if (token == settings_.key_rotate_cw) {
        rotate_piece(human, 1);
        return true;
    }
    if (token == settings_.key_rotate_ccw) {
        rotate_piece(human, -1);
        return true;
    }
    if (token == settings_.key_hold) {
        hold_piece(human);
        if (human.game_over) {
            finish_game(false);
        }
        return true;
    }
    return false;
}

bool OtrTetrisGame::handle_repeat_token(const std::string& token)
{
    if (!runtime_ || runtime_->mode != Runtime::Mode::Playing ||
        runtime_->human.game_over) {
        return false;
    }
    Player& human = runtime_->human;
    if (token == settings_.key_left) {
        move_piece(human, -1, 0, true);
        return true;
    }
    if (token == settings_.key_right) {
        move_piece(human, 1, 0, true);
        return true;
    }
    if (token == settings_.key_soft_drop) {
        soft_drop(human);
        return true;
    }
    return false;
}

bool OtrTetrisGame::handle_menu_key(std::uint32_t key)
{
    if (runtime_->controls_open) {
        return handle_controls_key(key);
    }
    if (key_is_up(key)) {
        runtime_->menu_focus = (runtime_->menu_focus + 2) % 3;
        refresh_menu_labels();
        return true;
    }
    if (key_is_down(key)) {
        runtime_->menu_focus = (runtime_->menu_focus + 1) % 3;
        refresh_menu_labels();
        return true;
    }
    if (runtime_->menu_focus == 2) {
        if (key == device_key::Enter || key == device_key::Space || key == ' ' ||
            key_is_right(key)) {
            runtime_->controls_open = true;
            runtime_->controls_focus = 0;
            runtime_->capturing_key = false;
            runtime_->controls_message.clear();
            refresh_controls_labels();
            refresh_overlay();
            return true;
        }
        if (key_is_left(key)) {
            return true;
        }
    } else if (key_is_left(key) || key_is_right(key)) {
        const int delta = key_is_left(key) ? -1 : 1;
        if (runtime_->menu_focus == 0) {
            runtime_->start_level = std::clamp(runtime_->start_level + delta, 1, kMaxLevel);
            settings_.start_level = runtime_->start_level;
        } else {
            runtime_->speed_index = (runtime_->speed_index + delta + 3) % 3;
            settings_.speed = speed_name(runtime_->speed_index);
        }
        save_settings();
        refresh_menu_labels();
        return true;
    }
    if (is_confirm_key(key)) {
        start_game();
        return true;
    }
    if (key == device_key::Escape) {
        exit_screen();
        return true;
    }
    return true;
}

bool OtrTetrisGame::handle_controls_key(std::uint32_t key)
{
    if (runtime_->capturing_key) {
        if (key == device_key::Escape) {
            runtime_->capturing_key = false;
            runtime_->controls_message.clear();
            refresh_controls_labels();
            return true;
        }
        const std::string token = key_token(key);
        if (token.empty()) {
            runtime_->controls_message = "Unsupported key";
            refresh_controls_labels();
            return true;
        }
        const int action = runtime_->controls_focus;
        int conflict = -1;
        for (int i = 0; i < kControlCount; ++i) {
            if (i != action && control_key_value(settings_, i) == token) {
                conflict = i;
                break;
            }
        }
        if (conflict >= 0) {
            runtime_->controls_message =
                std::string("Already used by ") + kControlNames[static_cast<std::size_t>(conflict)];
            refresh_controls_labels();
            return true;
        }
        control_key_ref(settings_, action) = token;
        save_settings();
        runtime_->capturing_key = false;
        runtime_->controls_message.clear();
        refresh_controls_labels();
        return true;
    }
    if (key_is_up(key)) {
        runtime_->controls_focus = (runtime_->controls_focus + kControlCount - 1) % kControlCount;
        runtime_->controls_message.clear();
        refresh_controls_labels();
        return true;
    }
    if (key_is_down(key)) {
        runtime_->controls_focus = (runtime_->controls_focus + 1) % kControlCount;
        runtime_->controls_message.clear();
        refresh_controls_labels();
        return true;
    }
    if (key == device_key::Enter) {
        runtime_->capturing_key = true;
        runtime_->controls_message.clear();
        refresh_controls_labels();
        return true;
    }
    if (key == device_key::Escape || key_is_left(key)) {
        runtime_->controls_open = false;
        runtime_->capturing_key = false;
        runtime_->controls_message.clear();
        refresh_overlay();
        refresh_menu_labels();
        return true;
    }
    return true;
}

bool OtrTetrisGame::handle_game_over_key(std::uint32_t key)
{
    if (is_confirm_key(key)) {
        start_game();
        return true;
    }
    if (key == device_key::Escape) {
        exit_screen();
        return true;
    }
    return true;
}

void OtrTetrisGame::handle_playing_key(std::uint32_t key)
{
    if (key == device_key::Escape) {
        exit_screen();
        return;
    }
    handle_action(key);
    if (!runtime_ || runtime_->mode != Runtime::Mode::Playing ||
        runtime_->human.game_over) {
        runtime_->held_key = 0;
        runtime_->held_token.clear();
        runtime_->repeat_active = false;
        return;
    }
    const std::string token = key_token(key);
    if (token == settings_.key_left || token == settings_.key_right ||
        token == settings_.key_soft_drop) {
        runtime_->held_key = key;
        runtime_->held_token = token;
        runtime_->repeat_active = true;
        runtime_->repeat_next_ms = lv_tick_get() + 220;
    } else {
        runtime_->held_key = 0;
        runtime_->held_token.clear();
        runtime_->repeat_active = false;
    }
}

void OtrTetrisGame::handleKey(std::uint32_t key, bool pressed)
{
    if (!active_ || !runtime_) {
        return;
    }
    if (!pressed) {
        if (key == runtime_->held_key) {
            runtime_->held_key = 0;
            runtime_->held_token.clear();
            runtime_->repeat_active = false;
        }
        return;
    }
    if (runtime_->mode == Runtime::Mode::Menu) {
        handle_menu_key(key);
        return;
    }
    if (runtime_->mode == Runtime::Mode::GameOver) {
        handle_game_over_key(key);
        return;
    }
    handle_playing_key(key);
}

void OtrTetrisGame::render_canvas()
{
    if (!runtime_ || !canvas_) {
        return;
    }
    auto& pixels = runtime_->pixels;
    std::fill(pixels.begin(), pixels.end(), kBackground);

    draw_board(pixels, runtime_->human, kHumanBoardX, true);
    draw_board(pixels, runtime_->cpu, kCpuBoardX, false);

    draw_outline(pixels, kLeftPanelX, kLeftPanelY, kLeftPanelW, kLeftPanelH,
                 kPanelBorder);
    fill_rect(pixels, kLeftPanelX + 1, kLeftPanelY + 1, kLeftPanelW - 2,
              kLeftPanelH - 2, kPanelFill);

    const std::string title = "TETRIS";
    draw_text(pixels, title,
              kLeftPanelX + (kLeftPanelW - text_width(title, 1)) / 2,
              kLeftPanelY + 5, 1, kTitle);
    const std::string next_label = "NEXT";
    draw_text(pixels, next_label,
              kLeftPanelX + (kLeftPanelW - text_width(next_label, 1)) / 2,
              kLeftPanelY + 19, 1, kText);
    fill_rect(pixels, 8, kLeftPanelY + 27, 56, 32, kBoardFill);
    draw_outline(pixels, 8, kLeftPanelY + 27, 56, 32, kPanelBorder);
    draw_piece_preview(pixels, runtime_->human.next_type, 8, kLeftPanelY + 27,
                       56, 32, 6, false);

    const std::string hold_label = "HOLD";
    draw_text(pixels, hold_label,
              kLeftPanelX + (kLeftPanelW - text_width(hold_label, 1)) / 2,
              kLeftPanelY + 65, 1, kText);
    fill_rect(pixels, 8, kLeftPanelY + 73, 56, 32, kBoardFill);
    draw_outline(pixels, 8, kLeftPanelY + 73, 56, 32, kPanelBorder);
    draw_piece_preview(pixels, runtime_->human.hold_type, 8, kLeftPanelY + 73,
                       56, 32, 6, runtime_->human.hold_used);

    if (runtime_->human.tspin_flash > 0.0f) {
        const std::string tspin = "T-SPIN";
        draw_text(pixels, tspin,
                  kLeftPanelX + (kLeftPanelW - text_width(tspin, 1)) / 2,
                  kLeftPanelY + 114, 1, 0xFFE0);
    }

    draw_outline(pixels, kRightPanelX, kRightPanelY, kRightPanelW, kRightPanelH,
                 kPanelBorder);
    fill_rect(pixels, kRightPanelX + 1, kRightPanelY + 1, kRightPanelW - 2,
              kRightPanelH - 2, kPanelFill);

    const int rx = kRightPanelX + 8;
    int ry = kRightPanelY + 5;
    draw_text(pixels, "YOU", rx, ry, 1, kTitle);
    ry += 10;
    draw_text(pixels, "LINES", rx, ry, 1, kText);
    ry += 7;
    draw_number(pixels, runtime_->human.lines, rx, ry);
    ry += 15;
    draw_text(pixels, "LEVEL", rx, ry, 1, kText);
    ry += 8;
    draw_number(pixels, runtime_->human.level, rx, ry);
    ry += 17;
    draw_text(pixels, "CPU", rx, ry, 1, kTitle);
    ry += 10;
    draw_text(pixels, "LINES", rx, ry, 1, kText);
    ry += 7;
    draw_number(pixels, runtime_->cpu.lines, rx, ry);
    ry += 15;
    draw_text(pixels, "LEVEL", rx, ry, 1, kText);
    ry += 8;
    draw_number(pixels, runtime_->cpu.level, rx, ry);

    lv_obj_invalidate(canvas_);
}

void OtrTetrisGame::timer_cb(lv_timer_t* timer)
{
    auto* game = static_cast<OtrTetrisGame*>(lv_timer_get_user_data(timer));
    if (game == nullptr || game->runtime_ == nullptr || !game->active_) {
        return;
    }
    if (game->runtime_->mode != Runtime::Mode::Playing) {
        return;
    }
    const uint32_t now = lv_tick_get();
    const uint32_t elapsed_ms = lv_tick_elaps(game->runtime_->last_tick_ms);
    game->runtime_->last_tick_ms = now;
    const float dt =
        std::clamp(static_cast<float>(elapsed_ms) / 1000.0f, 0.0f, 0.1f);
    if (dt <= 0.0f) {
        return;
    }
    game->update_game(dt);
    if (game->runtime_->mode == Runtime::Mode::Playing) {
        game->render_canvas();
    }
}

void OtrTetrisGame::repeat_timer_cb(lv_timer_t* timer)
{
    auto* game = static_cast<OtrTetrisGame*>(lv_timer_get_user_data(timer));
    if (game == nullptr || game->runtime_ == nullptr || !game->active_) {
        return;
    }
    auto& rt = *game->runtime_;
    if (rt.mode != Runtime::Mode::Playing || !rt.repeat_active ||
        rt.held_token.empty()) {
        return;
    }
    const uint32_t now = lv_tick_get();
    if (static_cast<int32_t>(now - rt.repeat_next_ms) < 0) {
        return;
    }
    if (game->handle_repeat_token(rt.held_token)) {
        rt.repeat_next_ms = now + 60;
        game->render_canvas();
    }
}

}  // namespace otr
