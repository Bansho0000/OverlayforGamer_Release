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

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace ofg {

constexpr const char *kDefaultThemeId = "default";
constexpr int kDefaultScalePercent = 100;
constexpr int kMinScalePercent = 25;
constexpr int kMaxScalePercent = 400;

// Upper limits for values read from skin files. They protect OBS against
// huge memory allocations caused by broken (or malicious) skins.
// 4096 px at 400 % becomes 16384 px, the largest Direct3D 11 texture.
constexpr int kMaxSkinPixels = 4096;
constexpr int kMaxTextureSize = 16384;
constexpr int kMaxLabelSize = 512;          // label.size / badge.textSize
constexpr size_t kMaxLabelChars = 64;       // characters in one label
constexpr int kMaxOutlineWidth = 16;        // frames/numpad.outlineWidth
constexpr int kMaxFlashMs = 60000;
constexpr uintmax_t kMaxFontFileBytes = 30ull * 1024ull * 1024ull; // 30 MB
constexpr uintmax_t kMaxSvgFileBytes = 1024ull * 1024ull;          // 1 MB

enum class SkinType {
	Unknown,
	Keyboard,
	Gamepad,
	History,
};

enum class ElementKind {
	Image,
	Button,
	Stick,
	Trigger,
	MouseMove,
};

enum class TriggerDirection {
	Up,
	Down,
	Left,
	Right,
};

struct LabelSpec {
	bool enabled = false;
	std::string text;
	int size = 16;
	std::string color = "#ffffff";
	std::string pressed_color;
};

struct SkinElement {
	ElementKind kind = ElementKind::Image;
	int x = 0;
	int y = 0;
	int w = 0;
	int h = 0;

	std::string src;
	std::string input;
	std::string normal;
	std::string pressed;
	std::string fill;
	std::string tail;
	TriggerDirection direction = TriggerDirection::Up;
	int travel = 0;
	std::string press_input;
	int flash_ms = 120;
	LabelSpec label;
};

struct SkinThemeInfo {
	std::string id;
	std::string name;
	std::string file_path;
};

struct SkinTheme {
	std::string id = kDefaultThemeId;
	std::string name = kDefaultThemeId;
	std::unordered_map<std::string, std::string> vars;
};

struct SkinSummary {
	std::string id;
	std::string name;
	SkinType type = SkinType::Unknown;
	std::string dir_path;
	bool is_user_skin = false;
	bool has_parse_error = false;
};

struct SkinLayout {
	std::string id;
	std::string name;
	SkinType type = SkinType::Unknown;
	int width = 0;
	int height = 0;
	std::string font;
	std::vector<SkinElement> elements;
	std::string dir_path;
};

struct HistoryRowSpec {
	int height = 40;
	int gap = 4;
	int padding = 6;
	std::string background;
	int max_width = 320;
};

struct HistoryArrowSpec {
	std::string src;
	int size = 34;
};

struct HistoryActionBadgeSpec {
	std::string src;
	int width = 0;          // 0 = inherit badge.width
	int height = 0;         // 0 = inherit badge.height
	int text_size = 0;      // 0 = inherit badge.text_size
	std::string text_color; // empty = inherit badge.text_color
	bool show_label = true;
};

struct HistoryBadgeSpec {
	std::string src;
	int width = 60;
	int height = 30;
	int gap = 4;
	int text_size = 18;
	std::string text_color = "#ffffff";
	std::unordered_map<std::string, HistoryActionBadgeSpec> actions;
};

// Text style of the history digits (optional "frames" / "numpad" objects).
// load_history_skin_layout() fills in the fallbacks, so every field holds
// the value to use.
struct HistoryDigitStyleSpec {
	int text_size = 18;
	std::string text_color = "#ffffff"; // may contain {{vars}}
	std::string outline_color;          // empty = no outline
	int outline_width = 0;              // 0 = no outline
};

// "frames": frame count shown next to each history row.
struct HistoryFramesSpec {
	HistoryDigitStyleSpec style;
	int width = 0; // column width in vertical layout (0 = auto: 2 digits)
	int gap = 4;   // space between the digits and the row
};

// "numpad": numpad-notation digit drawn instead of the arrow.
struct HistoryNumpadSpec {
	HistoryDigitStyleSpec style;
};

struct HistorySkinLayout {
	std::string id;
	std::string name;
	SkinType type = SkinType::History;
	std::string font;
	HistoryRowSpec row;
	HistoryArrowSpec arrow;
	HistoryBadgeSpec badge;
	HistoryFramesSpec frames;
	HistoryNumpadSpec numpad;
	std::unordered_map<std::string, std::string> label_text;
	std::string dir_path;
};

struct ColorRGBA {
	uint8_t r = 255;
	uint8_t g = 255;
	uint8_t b = 255;
	uint8_t a = 255;
};

} // namespace ofg
