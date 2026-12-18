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
#include <string>
#include <string_view>
#include <vector>

// Strict JSON reader for custom layout files. It reads the original bytes
// itself (no obs_data, no JSON library) so that it can keep what a normal
// JSON library throws away: the exact number text, member names after
// escape decoding (to find duplicates), every array element, and the byte
// offset of every value. Rules: Docs/custom-layout/format-v1.md, chapter 3.

namespace ofg::custom_layout {

constexpr size_t kMaxFileBytes = 1048576; // 1 MiB, the BOM included
constexpr int kMaxJsonDepth = 32;         // the root object is level 1

struct JsonValue {
	enum class Kind { Null, Bool, Number, String, Array, Object };

	Kind kind = Kind::Null;
	bool boolean = false;
	// Number: the token exactly as written. String: decoded UTF-8.
	std::string text;
	// Byte offset of the first byte of the value in the original file.
	size_t offset = 0;
	// Array elements.
	std::vector<JsonValue> items;
	// Object members in document order (names are unique).
	std::vector<std::string> keys;
	std::vector<size_t> key_offsets;
	std::vector<JsonValue> values;

	// The member with this name, or nullptr.
	const JsonValue *find(std::string_view key) const;
};

struct JsonReadResult {
	bool ok = false;
	JsonValue root;
	LayoutError error;
};

// Steps 1-4 of the format: size, BOM, UTF-8, JSON (with duplicate member
// names). `limit_size` = false skips the 1 MiB check (for test data files).
JsonReadResult read_json_document(const uint8_t *data, size_t size,
				  bool limit_size = true);

// Offset of the first ill-formed UTF-8 sequence in [start, size), or `size`
// when everything is well-formed (Unicode Table 3-7: no overlong forms, no
// surrogates, nothing above U+10FFFF).
size_t find_invalid_utf8(const uint8_t *data, size_t size, size_t start = 0);

// Number of Unicode code points of well-formed UTF-8.
size_t utf8_code_point_count(std::string_view text);

// JSON Pointer token: "~" -> "~0", "/" -> "~1".
std::string json_pointer_escape(std::string_view key);

} // namespace ofg::custom_layout
