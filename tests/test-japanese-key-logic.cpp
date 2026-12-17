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

// The Eisu and Katakana Hiragana keys of a JIS keyboard (stage 4 manual
// check No.72): IME virtual keys become key.CapsLock / key.Kana, every
// other key keeps its mapping.

#include "logic/japanese-key-logic.hpp"

#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>

using ofg::map_japanese_ime_key;

namespace {

int g_failures = 0;
int g_checks = 0;

std::string show(const char *name)
{
	return name ? std::string(name) : std::string("(none)");
}

void expect(uint16_t vkey, uint16_t make_code, bool e0, const char *want)
{
	++g_checks;
	const char *got = map_japanese_ime_key(vkey, make_code, e0);
	const bool same = (got == nullptr && want == nullptr) ||
			  (got != nullptr && want != nullptr &&
			   std::strcmp(got, want) == 0);
	if (!same) {
		char what[96];
		std::snprintf(what, sizeof(what), "vk 0x%02X scan 0x%02X e0 %d",
			      vkey, make_code, e0 ? 1 : 0);
		std::cerr << "[FAIL] " << what << ": want " << show(want)
			  << ", got " << show(got) << "\n";
		++g_failures;
	}
}

constexpr const char *kCaps = "key.CapsLock";
constexpr const char *kKana = "key.Kana";

} // namespace

int main()
{
	// Eisu key (scan 0x3A): IME on / off, with and without Shift / Alt.
	expect(0xF0, 0x3A, false, kCaps); // VK_DBE_ALPHANUMERIC (VK_OEM_ATTN)
	expect(0xF1, 0x3A, false, kCaps);
	expect(0xF2, 0x3A, false, kCaps);
	expect(0xF5, 0x3A, false, kCaps);

	// Katakana Hiragana key (scan 0x70).
	expect(0xF2, 0x70, false, kKana); // VK_DBE_HIRAGANA (VK_OEM_COPY)
	expect(0xF1, 0x70, false, kKana); // VK_DBE_KATAKANA (Shift)
	expect(0xF5, 0x70, false, kKana); // VK_DBE_ROMAN (Alt)
	expect(0xF6, 0x70, false, kKana); // VK_DBE_NOROMAN (Alt)
	expect(0xF0, 0x70, false, kKana);

	// Without a known scan code (input sent by software).
	expect(0xF0, 0x00, false, kCaps);
	expect(0xF1, 0x00, false, kKana);
	expect(0xF2, 0x00, false, kKana);
	expect(0xF5, 0x00, false, nullptr);
	expect(0xF6, 0x00, false, nullptr);
	expect(0xFD, 0x00, false, nullptr);

	// E0 packets are other keys, not Eisu / Kana.
	expect(0xF5, 0x3A, true, nullptr);
	expect(0xF5, 0x70, true, nullptr);
	expect(0xF0, 0x3A, true, kCaps); // the virtual key still says Eisu

	// Hankaku/Zenkaku (scan 0x29) stays unmapped, whatever the scan code.
	expect(0xF3, 0x29, false, nullptr);
	expect(0xF4, 0x29, false, nullptr);
	expect(0xF3, 0x3A, false, nullptr);
	expect(0xF4, 0x70, false, nullptr);
	expect(0xF3, 0x00, false, nullptr);

	// Virtual keys outside the IME range are left to the regular mapping
	// (nullptr here), even on the Eisu / Kana scan codes. This keeps US Caps
	// Lock (VK_CAPITAL), VK_KANA, and layouts that put another key on the
	// Caps Lock position (for example Backspace) as they were.
	expect(0x14, 0x3A, false, nullptr); // VK_CAPITAL
	expect(0x15, 0x70, false, nullptr); // VK_KANA
	expect(0x08, 0x3A, false, nullptr); // VK_BACK
	expect(0x1C, 0x79, false, nullptr); // VK_CONVERT
	expect(0x1D, 0x7B, false, nullptr); // VK_NONCONVERT
	expect(0xEF, 0x3A, false, nullptr);
	expect(0xFE, 0x70, false, nullptr);
	expect(0xFF, 0x00, false, nullptr);
	expect(0x41, 0x1E, false, nullptr); // 'A'

	std::cout << "test-japanese-key-logic: " << g_checks << " checks, "
		  << g_failures << " failures\n";
	return g_failures == 0 ? 0 : 1;
}
