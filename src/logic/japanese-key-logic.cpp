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

#include "logic/japanese-key-logic.hpp"

namespace ofg {

namespace {

// IME virtual keys (ime.h).
constexpr uint16_t kVkDbeFirst = 0xF0;       // VK_DBE_ALPHANUMERIC
constexpr uint16_t kVkDbeAlphanumeric = 0xF0;
constexpr uint16_t kVkDbeKatakana = 0xF1;
constexpr uint16_t kVkDbeHiragana = 0xF2;
constexpr uint16_t kVkDbeSbcsChar = 0xF3;    // Hankaku/Zenkaku
constexpr uint16_t kVkDbeDbcsChar = 0xF4;    // Hankaku/Zenkaku
constexpr uint16_t kVkDbeLast = 0xFD;        // VK_DBE_ENTERDLGCONVERSIONMODE

// Scan codes (set 1, without the E0 prefix).
constexpr uint16_t kScanEisu = 0x3A;         // same position as Caps Lock
constexpr uint16_t kScanKana = 0x70;         // Katakana Hiragana

constexpr const char *kCapsLock = "key.CapsLock";
constexpr const char *kKana = "key.Kana";

} // namespace

const char *map_japanese_ime_key(uint16_t vkey, uint16_t make_code, bool e0)
{
	if (vkey < kVkDbeFirst || vkey > kVkDbeLast) {
		return nullptr;
	}
	if (vkey == kVkDbeSbcsChar || vkey == kVkDbeDbcsChar) {
		return nullptr;
	}

	if (!e0) {
		if (make_code == kScanEisu) {
			return kCapsLock;
		}
		if (make_code == kScanKana) {
			return kKana;
		}
	}

	switch (vkey) {
	case kVkDbeAlphanumeric:
		return kCapsLock;
	case kVkDbeKatakana:
	case kVkDbeHiragana:
		return kKana;
	default:
		return nullptr;
	}
}

} // namespace ofg
