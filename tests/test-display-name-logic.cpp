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

#include "logic/display-name-logic.hpp"

#include <iostream>
#include <string>

namespace {

int g_failures = 0;

void check_equal(const std::string &actual, const std::string &expected)
{
	if (actual != expected) {
		std::cerr << "[FAIL] expected \"" << expected << "\", got \""
			  << actual << "\"\n";
		++g_failures;
	}
}

void test_japanese_locale_keeps_names()
{
	check_equal(ofg::skin_display_name("fps-wide", "キーマウ広域", "ja-JP"),
		    "キーマウ広域");
	check_equal(ofg::theme_display_name("dark-blue", "ダーク・青", "ja-JP"),
		    "ダーク・青");
}

void test_every_shape_has_an_english_name()
{
	const struct {
		const char *id;
		const char *expected;
	} shapes[] = {
		{"ow-wasd", "Keyboard + Mouse Compact"},
		{"ow-wasd-keyboard", "Keyboard Compact"},
		{"fps-wide", "Keyboard + Mouse Wide"},
		{"fps-wide-keyboard", "Keyboard Wide"},
		{"keyboard-65", "Keyboard 65%"},
		{"arrows-space", "Space + Arrow Keys"},
		{"mouse-only", "Mouse Only"},
		{"ps-basic", "Gamepad Layout 1"},
		{"xbox-basic", "Gamepad Layout 2"},
		{"leverless", "Leverless"},
		{"arcade-stick", "Arcade Stick"},
		{"history-basic", "Input History Basic"},
	};
	for (const auto &shape : shapes) {
		const std::string id = shape.id;
		const std::string expected = shape.expected;
		check_equal(ofg::skin_display_name(id, "日本語名", "en-US"),
			    expected);
		check_equal(ofg::skin_display_name(id + "-retro-os", "日本語名",
						   "en-US"),
			    expected + " (Retro OS)");
	}
}

void test_theme_names()
{
	check_equal(ofg::theme_display_name("dark-blue", "ダーク・青", "en-US"),
		    "Dark Blue");
	check_equal(ofg::theme_display_name("gt-blue", "GTブルー", "en-US"),
		    "GT Blue");
	// Kanji only, and a locale other than English.
	check_equal(ofg::theme_display_name("black", "黒龍", "de-DE"), "Black");
}

void test_other_names_are_kept()
{
	check_equal(ofg::skin_display_name("my-skin", "My Cool Skin", "en-US"),
		    "My Cool Skin");
	check_equal(ofg::skin_display_name("my-skin", "Édition", "fr-FR"),
		    "Édition");
	check_equal(ofg::skin_display_name("my-skin", "내 스킨", "ko-KR"),
		    "내 스킨");
	// No readable name can be made from these ids.
	check_equal(ofg::skin_display_name("自作", "自作スキン", "en-US"),
		    "自作スキン");
	check_equal(ofg::skin_display_name("", "自作スキン", "en-US"),
		    "自作スキン");
}

void test_unknown_shape_uses_the_id()
{
	check_equal(ofg::skin_display_name("my_own--skin", "自作スキン", "en-US"),
		    "My Own Skin");
	// Only a whole "-" separated part counts as a shape.
	check_equal(ofg::skin_display_name("fps-wider", "自作スキン", "en-US"),
		    "Fps Wider");
}

} // namespace

int main()
{
	test_japanese_locale_keeps_names();
	test_every_shape_has_an_english_name();
	test_theme_names();
	test_other_names_are_kept();
	test_unknown_shape_uses_the_id();

	if (g_failures > 0) {
		std::cerr << g_failures << " display name test(s) failed.\n";
		return 1;
	}
	std::cout << "All display name logic tests passed.\n";
	return 0;
}
