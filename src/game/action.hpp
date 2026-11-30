// GlyphForge - shared input actions.
#pragma once

#include <cstdint>

namespace gf::game {

enum class Action : std::uint8_t {
    Up,
    Down,
    Left,
    Right,
    Confirm,
    Cancel,
    Menu,
    PageUp,
    PageDown,
    ToggleTheme,
    Inventory,   // E
    Skills,      // K
    Achievements // Y
};

} // namespace gf::game
