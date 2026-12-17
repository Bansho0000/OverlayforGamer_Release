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

#include <algorithm>
#include <cstddef>

namespace ofg {

namespace {

// Shapes a skin can have; a design adds "-<design name>" to the id. A longer
// id must come before a shorter one it starts with.
struct Shape {
	const char *id;
	const char *name;
};
constexpr Shape kShapes[] = {
	{"ow-wasd-keyboard", "Keyboard Compact"},
	{"ow-wasd", "Keyboard + Mouse Compact"},
	{"fps-wide-keyboard", "Keyboard Wide"},
	{"fps-wide", "Keyboard + Mouse Wide"},
	{"keyboard-65", "Keyboard 65%"},
	{"arrows-space", "Space + Arrow Keys"},
	{"mouse-only", "Mouse Only"},
	{"ps-basic", "Gamepad Layout 1"},
	{"xbox-basic", "Gamepad Layout 2"},
	{"leverless", "Leverless"},
	{"arcade-stick", "Arcade Stick"},
	{"history-basic", "Input History Basic"},
};

bool is_ascii(const std::string &text)
{
	return std::all_of(text.begin(), text.end(), [](char c) {
		return static_cast<unsigned char>(c) < 0x80;
	});
}

// In UTF-8 the bytes E3..E9 only appear as the first byte of U+3000..U+9FFF:
// kana, kanji and Japanese punctuation, but not Hangul or accented letters.
bool has_japanese(const std::string &text)
{
	return std::any_of(text.begin(), text.end(), [](char c) {
		const auto byte = static_cast<unsigned char>(c);
		return byte >= 0xE3 && byte <= 0xE9;
	});
}

bool keeps_its_name(const std::string &id, const std::string &name,
		    const std::string &locale)
{
	return locale.compare(0, 2, "ja") == 0 || !has_japanese(name) ||
	       id.empty() || !is_ascii(id);
}

// "cyber-white" -> "Cyber White"
std::string title_case(const std::string &id)
{
	std::string out;
	size_t start = 0;
	while (start < id.size()) {
		const size_t end =
			std::min(id.find_first_of("-_ ", start), id.size());
		std::string word = id.substr(start, end - start);
		start = end + 1;
		if (word.empty()) {
			continue;
		}
		const bool all_caps = word == "hud" || word == "rpg" ||
				      word == "os" || word == "gt";
		const size_t upper_count = all_caps ? word.size() : 1;
		for (size_t i = 0; i < upper_count; ++i) {
			if (word[i] >= 'a' && word[i] <= 'z') {
				word[i] = static_cast<char>(word[i] - 'a' + 'A');
			}
		}
		if (!out.empty()) {
			out += ' ';
		}
		out += word;
	}
	return out;
}

} // namespace

std::string skin_display_name(const std::string &id, const std::string &name,
			      const std::string &locale)
{
	if (keeps_its_name(id, name, locale)) {
		return name;
	}
	for (const Shape &shape : kShapes) {
		if (id == shape.id) {
			return shape.name;
		}
		const std::string prefix = std::string(shape.id) + "-";
		if (id.compare(0, prefix.size(), prefix) == 0) {
			return std::string(shape.name) + " (" +
			       title_case(id.substr(prefix.size())) + ")";
		}
	}
	return title_case(id);
}

std::string theme_display_name(const std::string &id, const std::string &name,
			       const std::string &locale)
{
	return keeps_its_name(id, name, locale) ? name : title_case(id);
}

} // namespace ofg
