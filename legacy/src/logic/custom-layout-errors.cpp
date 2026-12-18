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

#include "logic/custom-layout-errors.hpp"

namespace ofg::custom_layout {

const char *error_code_name(ErrorCode code)
{
	switch (code) {
	case ErrorCode::FileTooLarge:
		return "FILE_TOO_LARGE";
	case ErrorCode::BomDuplicate:
		return "BOM_DUPLICATE";
	case ErrorCode::Utf8Invalid:
		return "UTF8_INVALID";
	case ErrorCode::JsonSyntax:
		return "JSON_SYNTAX";
	case ErrorCode::JsonUnexpectedEnd:
		return "JSON_UNEXPECTED_END";
	case ErrorCode::JsonTrailingData:
		return "JSON_TRAILING_DATA";
	case ErrorCode::JsonInvalidNumber:
		return "JSON_INVALID_NUMBER";
	case ErrorCode::JsonInvalidEscape:
		return "JSON_INVALID_ESCAPE";
	case ErrorCode::JsonLoneSurrogate:
		return "JSON_LONE_SURROGATE";
	case ErrorCode::JsonControlChar:
		return "JSON_CONTROL_CHAR";
	case ErrorCode::JsonTooDeep:
		return "JSON_TOO_DEEP";
	case ErrorCode::MissingField:
		return "MISSING_FIELD";
	case ErrorCode::TypeMismatch:
		return "TYPE_MISMATCH";
	case ErrorCode::NumberFormat:
		return "NUMBER_FORMAT";
	case ErrorCode::UnsupportedVersion:
		return "UNSUPPORTED_VERSION";
	case ErrorCode::UnknownField:
		return "UNKNOWN_FIELD";
	case ErrorCode::UnknownDevice:
		return "UNKNOWN_DEVICE";
	case ErrorCode::UnknownElementType:
		return "UNKNOWN_ELEMENT_TYPE";
	case ErrorCode::UnknownShape:
		return "UNKNOWN_SHAPE";
	case ErrorCode::UnknownInput:
		return "UNKNOWN_INPUT";
	case ErrorCode::DuplicateKey:
		return "DUPLICATE_KEY";
	case ErrorCode::DuplicateId:
		return "DUPLICATE_ID";
	case ErrorCode::OutOfRange:
		return "OUT_OF_RANGE";
	case ErrorCode::OutOfCanvas:
		return "OUT_OF_CANVAS";
	case ErrorCode::StringLength:
		return "STRING_LENGTH";
	case ErrorCode::ControlChar:
		return "CONTROL_CHAR";
	case ErrorCode::InvalidId:
		return "INVALID_ID";
	case ErrorCode::InputDeviceMismatch:
		return "INPUT_DEVICE_MISMATCH";
	case ErrorCode::ElementsEmpty:
		return "ELEMENTS_EMPTY";
	case ErrorCode::TooManyElements:
		return "TOO_MANY_ELEMENTS";
	case ErrorCode::RenderLimitExceeded:
		return "RENDER_LIMIT_EXCEEDED";
	case ErrorCode::RenderFailed:
		return "RENDER_FAILED";
	case ErrorCode::IoReadFailed:
		return "IO_READ_FAILED";
	case ErrorCode::IoWriteFailed:
		return "IO_WRITE_FAILED";
	}
	return "UNKNOWN";
}

ErrorCategory error_category(ErrorCode code)
{
	switch (code) {
	case ErrorCode::UnsupportedVersion:
	case ErrorCode::UnknownField:
	case ErrorCode::UnknownDevice:
	case ErrorCode::UnknownElementType:
	case ErrorCode::UnknownShape:
	case ErrorCode::UnknownInput:
		return ErrorCategory::Unsupported;
	case ErrorCode::DuplicateKey:
	case ErrorCode::DuplicateId:
	case ErrorCode::OutOfRange:
	case ErrorCode::OutOfCanvas:
	case ErrorCode::StringLength:
	case ErrorCode::ControlChar:
	case ErrorCode::InvalidId:
	case ErrorCode::InputDeviceMismatch:
	case ErrorCode::ElementsEmpty:
	case ErrorCode::TooManyElements:
		return ErrorCategory::Value;
	case ErrorCode::RenderLimitExceeded:
	case ErrorCode::RenderFailed:
		return ErrorCategory::Render;
	case ErrorCode::IoReadFailed:
	case ErrorCode::IoWriteFailed:
		return ErrorCategory::Io;
	default:
		return ErrorCategory::Format;
	}
}

const char *error_category_name(ErrorCategory category)
{
	switch (category) {
	case ErrorCategory::Format:
		return "format";
	case ErrorCategory::Unsupported:
		return "unsupported";
	case ErrorCategory::Value:
		return "value";
	case ErrorCategory::Render:
		return "render";
	case ErrorCategory::Io:
		return "io";
	}
	return "format";
}

} // namespace ofg::custom_layout
