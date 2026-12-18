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

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

// Messages for custom layout errors (Docs/custom-layout/format-v1.md 4.4).
// The same rules as the Web editor (web/js/i18n.js: describePath,
// formatError): "where" is built from the JSON Pointer of the error (or from
// the byte offset as "line, column"), element IDs and values are taken from
// the file when it can be read. The sentences themselves come from the
// caller (the plugin uses obs_module_text with the keys below), so this
// file has no text of its own and no OBS headers.

namespace ofg::custom_layout {

// Text from the file shown in a message: at most 32 code points (then
// "…"), control characters made visible ("\n", "\u0001").
std::string quote_file_text(std::string_view text);

struct LineColumn {
	size_t line = 1;
	size_t column = 1;
};

// Line (LF counted) and column (code points) of a byte offset; a leading
// BOM is not counted.
LineColumn line_column(const uint8_t *data, size_t size, size_t offset);

// JSON Pointer -> tokens ("~1" -> "/", "~0" -> "~").
std::vector<std::string> decode_json_pointer(std::string_view path);

// Looks up the sentence for a message key, e.g.
// "CustomLayout.Error.OUT_OF_RANGE". Placeholders are written as {name}.
using MessageLookup = std::function<std::string(const std::string &key)>;

// Replaces {name} placeholders. Unknown placeholders are kept.
std::string fill_placeholders(
	const std::string &text,
	const std::vector<std::pair<std::string, std::string>> &params);

// "3 番目の部品（ID：left）の幅（width）" from a JSON Pointer. `file` is the
// file the error is about (may be empty); the element ID is read from it
// when its JSON can be read.
std::string describe_path(const MessageLookup &lookup, std::string_view path,
			  const uint8_t *file, size_t file_size);

// The whole message: "{where}..." + the closing sentence
// "CustomLayout.Error.Tail" (unless add_tail is false). `english` makes the
// first letter upper case like the Web editor does for English.
std::string format_layout_error(const MessageLookup &lookup,
				const LayoutError &error, const uint8_t *file,
				size_t file_size, bool english,
				bool add_tail = true);

// Message key of an error code: "CustomLayout.Error.<CODE>", with
// ".right" / ".bottom" for OUT_OF_CANVAS.
std::string error_message_key(const LayoutError &error);

} // namespace ofg::custom_layout
