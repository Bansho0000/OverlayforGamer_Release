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

#include "logic/custom-layout-errors.hpp"
#include "logic/custom-layout-inputs.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Custom layout file (.ofg.json), format versions 1 and 2: read (bytes -> checked
// layout or error code + location) and write (layout -> canonical UTF-8
// bytes without BOM). The Web editor has the same rules in
// web/js/format/layout-format.js; both are tested with
// tests/custom-layout/. Rules: Docs/custom-layout/format-v1.md.
// No OBS headers here (src/logic/).

namespace ofg::custom_layout {

// Version 1: the layout only. Version 2 adds the look chosen when the file
// was written ("style" and "color"). Layouts kept inside the plugin and the
// editor are version 1; files written for the user are version 2.
constexpr uint32_t kFormatVersion = 1;
constexpr uint32_t kFormatVersionWithLook = 2;
constexpr uint32_t kLatestFormatVersion = 2;
constexpr uint32_t kMaxCanvasSize = 4096;
constexpr uint32_t kMaxCoordinate = 4095;
constexpr uint32_t kMaxElementSize = 4096;
constexpr uint32_t kMaxLabelSize = 512;
constexpr size_t kMaxElements = 256;
constexpr size_t kMaxNameLength = 64;  // code points
constexpr size_t kMaxLabelLength = 64; // code points
constexpr size_t kMaxIdLength = 64;
constexpr size_t kMaxLookIdLength = 64; // style / color IDs

struct LayoutElement {
	std::string id;
	std::string type = "button";
	bool has_shape = false; // shape is written only when set ("rect" | "circle")
	std::string shape;
	std::string input;
	std::string label;
	bool has_label_size = false; // labelSize is written only when set
	uint32_t label_size = 0;
	uint32_t x = 0;
	uint32_t y = 0;
	uint32_t width = 0;
	uint32_t height = 0;
};

struct Layout {
	uint32_t format_version = kFormatVersion;
	std::string name;
	LayoutDevice device = LayoutDevice::KeyboardMouse;
	// Version 2 only (empty in version 1). Any ID with the allowed
	// characters is read; whether this plugin has that style / colour is
	// decided by the caller.
	std::string style;
	std::string color;
	uint32_t width = 0;
	uint32_t height = 0;
	std::vector<LayoutElement> elements; // later elements are drawn on top
};

struct LayoutOptions {
	// Accept "elements": [] (only for a draft kept on the PC; a file to
	// apply or export must have at least one element).
	bool allow_empty_elements = false;
};

struct ParseResult {
	bool ok = false;
	Layout layout;
	LayoutError error; // valid when !ok
};

struct WriteResult {
	bool ok = false;
	std::string bytes; // canonical UTF-8, no BOM, LF line ends
	LayoutError error; // valid when !ok
};

ParseResult parse_layout(const uint8_t *data, size_t size,
			 const LayoutOptions &options = {});
ParseResult parse_layout(std::string_view bytes,
			 const LayoutOptions &options = {});

// Checks the layout with the same rules as parse_layout (by reading the
// written bytes again) and returns the canonical bytes.
WriteResult write_layout(const Layout &layout,
			 const LayoutOptions &options = {});

bool layouts_equal(const Layout &a, const Layout &b);

} // namespace ofg::custom_layout
