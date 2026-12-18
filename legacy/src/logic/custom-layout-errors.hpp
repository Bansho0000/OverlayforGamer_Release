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
#include <string>

// Error codes of the custom layout file (.ofg.json, format version 1).
// The names (error_code_name) are shared with the Web editor
// (web/js/format/errors.js) and the test samples; see
// Docs/custom-layout/format-v1.md, chapter 4. No OBS headers here.

namespace ofg::custom_layout {

enum class ErrorCategory {
	Format,      // the file is not a well-formed format-1 document
	Unsupported, // version, member, device, element type or input unknown
	Value,       // range, length, duplicates, device mismatch
	Render,      // the PC cannot draw it (reserved for stage 2 / 3)
	Io,          // reading or writing the file failed (stage 2 / 3)
};

enum class ErrorCode {
	// format
	FileTooLarge,
	BomDuplicate,
	Utf8Invalid,
	JsonSyntax,
	JsonUnexpectedEnd,
	JsonTrailingData,
	JsonInvalidNumber,
	JsonInvalidEscape,
	JsonLoneSurrogate,
	JsonControlChar,
	JsonTooDeep,
	MissingField,
	TypeMismatch,
	NumberFormat,
	// unsupported
	UnsupportedVersion,
	UnknownField,
	UnknownDevice,
	UnknownElementType,
	UnknownShape,
	UnknownInput,
	// value
	DuplicateKey,
	DuplicateId,
	OutOfRange,
	OutOfCanvas,
	StringLength,
	ControlChar,
	InvalidId,
	InputDeviceMismatch,
	ElementsEmpty,
	TooManyElements,
	// render (not produced by the parser)
	RenderLimitExceeded,
	RenderFailed,
	// io (not produced by the parser)
	IoReadFailed,
	IoWriteFailed,
};

// "FILE_TOO_LARGE", "DUPLICATE_KEY", ...
const char *error_code_name(ErrorCode code);
ErrorCategory error_category(ErrorCode code);
// "format", "unsupported", "value", "render", "io"
const char *error_category_name(ErrorCategory category);

// Where the problem is. `path` is a JSON Pointer (RFC 6901) into the document,
// e.g. "/elements/2/width" ("" is the root). `offset` is the byte offset in
// the original file, the BOM included. Either may be missing.
struct LayoutError {
	ErrorCode code = ErrorCode::JsonSyntax;
	bool has_path = false;
	std::string path;
	bool has_offset = false;
	size_t offset = 0;
	// OUT_OF_CANVAS only: "right" or "bottom".
	std::string edge;
};

} // namespace ofg::custom_layout
