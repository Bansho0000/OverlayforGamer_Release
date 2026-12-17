/*
Overlay for Gamer
Copyright (C) 2026 Overlay for Gamer Contributors

SPDX-License-Identifier: GPL-2.0-or-later

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#pragma once

#include <cstdint>

// The "Eisu" (英数) and "Katakana Hiragana" keys of a Japanese (JIS)
// keyboard. With the Japanese keyboard layout, Windows does not send
// VK_CAPITAL / VK_KANA for them but one of the IME virtual keys
// (VK_DBE_*, 0xF0-0xFD), and which one depends on Shift / Alt and the
// IME state:
//
//   Eisu (scan code 0x3A):    0xF0 VK_DBE_ALPHANUMERIC (= VK_OEM_ATTN),
//                             VK_CAPITAL with Shift (already mapped)
//   Kana (scan code 0x70):    0xF2 VK_DBE_HIRAGANA (= VK_OEM_COPY),
//                             0xF1 VK_DBE_KATAKANA with Shift,
//                             0xF5 / 0xF6 VK_DBE_ROMAN / NOROMAN with Alt,
//                             VK_KANA (already mapped)
//
// No OBS or Windows headers here (the test test-japanese-key-logic checks
// these rules); the values are written as numbers.

namespace ofg {

// For a keyboard packet whose virtual key is not one of the plugin's
// regular keys: returns "key.CapsLock" for the Eisu key, "key.Kana" for the
// Katakana Hiragana key, otherwise nullptr.
//
// Only the IME virtual keys 0xF0-0xFD are looked at, so every other key
// (and the US Caps Lock, which sends VK_CAPITAL) keeps its mapping. The
// Hankaku/Zenkaku key (0xF3 VK_DBE_SBCSCHAR / 0xF4 VK_DBE_DBCSCHAR) stays
// unmapped. The scan code decides first (so a press and a release with
// different modifiers give the same name); without a known scan code (for
// example input sent by software), 0xF0 is Eisu and 0xF1 / 0xF2 are Kana.
const char *map_japanese_ime_key(uint16_t vkey, uint16_t make_code, bool e0);

} // namespace ofg
