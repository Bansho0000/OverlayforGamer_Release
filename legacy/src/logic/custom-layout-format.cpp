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

#include "logic/custom-layout-format.hpp"

#include "logic/custom-layout-json.hpp"

#include <cstdio>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace ofg::custom_layout {

namespace {

using Kind = JsonValue::Kind;

constexpr std::string_view kRootKeysV1[] = {"formatVersion", "name",
					    "device",        "width",
					    "height",        "elements"};
constexpr std::string_view kRootKeysV2[] = {"formatVersion", "name",  "device",
					    "style",         "color", "width",
					    "height",        "elements"};
constexpr std::string_view kElementKeys[] = {"id",        "type", "shape",
					     "input",     "label", "labelSize",
					     "x",         "y", "width",
					     "height"};

LayoutError make_error(ErrorCode code, std::string path, size_t offset)
{
	LayoutError e;
	e.code = code;
	e.has_path = true;
	e.path = std::move(path);
	e.has_offset = true;
	e.offset = offset;
	return e;
}

bool is_plain_integer(std::string_view t)
{
	if (t.empty()) {
		return false;
	}
	if (t == "0") {
		return true;
	}
	if (t[0] < '1' || t[0] > '9') {
		return false;
	}
	for (const char c : t) {
		if (c < '0' || c > '9') {
			return false;
		}
	}
	return true;
}

bool has_control_char(std::string_view text)
{
	for (const char ch : text) {
		const auto c = static_cast<unsigned char>(ch);
		if (c < 0x20 || c == 0x7F) {
			return true;
		}
	}
	return false;
}

bool is_id_char(char c)
{
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
	       (c >= '0' && c <= '9') || c == '-' || c == '_';
}

class Validator {
public:
	explicit Validator(const LayoutOptions &options) : options_(options) {}

	bool validate(const JsonValue &root, Layout &out)
	{
		if (root.kind != Kind::Object) {
			return fail(ErrorCode::TypeMismatch, "", root.offset);
		}
		// formatVersion first: a newer file must say "newer version",
		// not "unknown member".
		const JsonValue *version = root.find("formatVersion");
		if (!version) {
			return fail(ErrorCode::MissingField, "/formatVersion",
				    root.offset);
		}
		if (version->kind != Kind::Number) {
			return fail(ErrorCode::TypeMismatch, "/formatVersion",
				    version->offset);
		}
		if (!is_plain_integer(version->text)) {
			return fail(ErrorCode::NumberFormat, "/formatVersion",
				    version->offset);
		}
		if (version->text != "1" && version->text != "2") {
			return fail(ErrorCode::UnsupportedVersion,
				    "/formatVersion", version->offset);
		}
		const bool with_look = version->text == "2";
		out.format_version = with_look ? kFormatVersionWithLook
					       : kFormatVersion;
		if (with_look ? !check_unknown_keys(root, kRootKeysV2, "")
			      : !check_unknown_keys(root, kRootKeysV1, "")) {
			return false;
		}

		if (!get_string(root, "name", "/name", out.name) ||
		    !check_text(root, "name", "/name", 1, kMaxNameLength)) {
			return false;
		}
		std::string device;
		if (!get_string(root, "device", "/device", device)) {
			return false;
		}
		if (!device_from_name(device, out.device)) {
			return fail(ErrorCode::UnknownDevice, "/device",
				    root.find("device")->offset);
		}
		if (with_look && (!get_look_id(root, "style", out.style) ||
				  !get_look_id(root, "color", out.color))) {
			return false;
		}
		if (!get_integer(root, "width", "/width", 1, kMaxCanvasSize,
				 out.width) ||
		    !get_integer(root, "height", "/height", 1, kMaxCanvasSize,
				 out.height)) {
			return false;
		}

		const JsonValue *elements = root.find("elements");
		if (!elements) {
			return fail(ErrorCode::MissingField, "/elements",
				    root.offset);
		}
		if (elements->kind != Kind::Array) {
			return fail(ErrorCode::TypeMismatch, "/elements",
				    elements->offset);
		}
		if (elements->items.empty() && !options_.allow_empty_elements) {
			return fail(ErrorCode::ElementsEmpty, "/elements",
				    elements->offset);
		}
		// The count is checked before any element is converted.
		if (elements->items.size() > kMaxElements) {
			return fail(ErrorCode::TooManyElements, "/elements",
				    elements->offset);
		}
		out.elements.clear();
		out.elements.reserve(elements->items.size());
		std::unordered_set<std::string> ids;
		for (size_t i = 0; i < elements->items.size(); ++i) {
			LayoutElement element;
			if (!validate_element(elements->items[i], i, out, ids,
					      element)) {
				return false;
			}
			out.elements.push_back(std::move(element));
		}
		return true;
	}

	const LayoutError &error() const { return error_; }

private:
	bool fail(ErrorCode code, const std::string &path, size_t offset)
	{
		error_ = make_error(code, path, offset);
		return false;
	}

	template<size_t N>
	bool check_unknown_keys(const JsonValue &object,
				const std::string_view (&allowed)[N],
				const std::string &base)
	{
		for (size_t i = 0; i < object.keys.size(); ++i) {
			bool known = false;
			for (const std::string_view key : allowed) {
				if (object.keys[i] == key) {
					known = true;
					break;
				}
			}
			if (!known) {
				return fail(ErrorCode::UnknownField,
					    base + "/" +
						    json_pointer_escape(
							    object.keys[i]),
					    object.key_offsets[i]);
			}
		}
		return true;
	}

	bool get_string(const JsonValue &object, std::string_view key,
			const std::string &path, std::string &out)
	{
		const JsonValue *v = object.find(key);
		if (!v) {
			return fail(ErrorCode::MissingField, path, object.offset);
		}
		if (v->kind != Kind::String) {
			return fail(ErrorCode::TypeMismatch, path, v->offset);
		}
		out = v->text;
		return true;
	}

	// Length in code points, then control characters.
	bool check_text(const JsonValue &object, std::string_view key,
			const std::string &path, size_t min_len, size_t max_len)
	{
		const JsonValue *v = object.find(key);
		const size_t len = utf8_code_point_count(v->text);
		if (len < min_len || len > max_len) {
			return fail(ErrorCode::StringLength, path, v->offset);
		}
		if (has_control_char(v->text)) {
			return fail(ErrorCode::ControlChar, path, v->offset);
		}
		return true;
	}

	// "style" / "color" (version 2): 1-64 characters, the same characters
	// as element IDs.
	bool get_look_id(const JsonValue &object, std::string_view key,
			 std::string &out)
	{
		const std::string path = "/" + std::string(key);
		if (!get_string(object, key, path, out)) {
			return false;
		}
		const JsonValue *v = object.find(key);
		const size_t len = utf8_code_point_count(out);
		if (len < 1 || len > kMaxLookIdLength) {
			return fail(ErrorCode::StringLength, path, v->offset);
		}
		for (const char c : out) {
			if (!is_id_char(c)) {
				return fail(ErrorCode::InvalidId, path, v->offset);
			}
		}
		return true;
	}

	bool check_integer(const JsonValue &v, const std::string &path,
			   uint32_t min_value, uint32_t max_value,
			   uint32_t &out)
	{
		if (v.kind != Kind::Number) {
			return fail(ErrorCode::TypeMismatch, path, v.offset);
		}
		if (!is_plain_integer(v.text)) {
			return fail(ErrorCode::NumberFormat, path, v.offset);
		}
		// The range is checked on the text first, so a long number
		// is never converted (every limit here has 4 digits or less).
		if (v.text.size() > 9) {
			return fail(ErrorCode::OutOfRange, path, v.offset);
		}
		const unsigned long value = std::stoul(v.text);
		if (value < min_value || value > max_value) {
			return fail(ErrorCode::OutOfRange, path, v.offset);
		}
		out = static_cast<uint32_t>(value);
		return true;
	}

	bool get_integer(const JsonValue &object, std::string_view key,
			 const std::string &path, uint32_t min_value,
			 uint32_t max_value, uint32_t &out)
	{
		const JsonValue *v = object.find(key);
		if (!v) {
			return fail(ErrorCode::MissingField, path, object.offset);
		}
		return check_integer(*v, path, min_value, max_value, out);
	}

	bool validate_element(const JsonValue &v, size_t index,
			      const Layout &layout,
			      std::unordered_set<std::string> &ids,
			      LayoutElement &out)
	{
		const std::string base = "/elements/" + std::to_string(index);
		if (v.kind != Kind::Object) {
			return fail(ErrorCode::TypeMismatch, base, v.offset);
		}
		if (!check_unknown_keys(v, kElementKeys, base)) {
			return false;
		}

		// id
		if (!get_string(v, "id", base + "/id", out.id)) {
			return false;
		}
		const JsonValue *id = v.find("id");
		const size_t id_len = utf8_code_point_count(out.id);
		if (id_len < 1 || id_len > kMaxIdLength) {
			return fail(ErrorCode::StringLength, base + "/id",
				    id->offset);
		}
		for (const char c : out.id) {
			if (!is_id_char(c)) {
				return fail(ErrorCode::InvalidId, base + "/id",
					    id->offset);
			}
		}
		if (!ids.insert(out.id).second) {
			return fail(ErrorCode::DuplicateId, base + "/id",
				    id->offset);
		}

		// type
		if (!get_string(v, "type", base + "/type", out.type)) {
			return false;
		}
		if (out.type != "button" && out.type != "stick") {
			return fail(ErrorCode::UnknownElementType, base + "/type",
				    v.find("type")->offset);
		}

		// shape (optional: "rect" | "circle")
		if (const JsonValue *sh = v.find("shape")) {
			if (sh->kind != Kind::String) {
				return fail(ErrorCode::TypeMismatch,
					    base + "/shape", sh->offset);
			}
			if (sh->text != "rect" && sh->text != "circle") {
				return fail(ErrorCode::UnknownShape,
					    base + "/shape", sh->offset);
			}
			out.has_shape = true;
			out.shape = sh->text;
		}

		// input
		if (!get_string(v, "input", base + "/input", out.input)) {
			return false;
		}
		const InputInfo *input = find_input(out.input);
		if (!input) {
			return fail(ErrorCode::UnknownInput, base + "/input",
				    v.find("input")->offset);
		}
		const bool want_stick = out.type == "stick";
		if (input->device != layout.device ||
		    (input->kind == InputKind::Stick) != want_stick) {
			return fail(ErrorCode::InputDeviceMismatch,
				    base + "/input", v.find("input")->offset);
		}

		// label, labelSize
		if (!get_string(v, "label", base + "/label", out.label) ||
		    !check_text(v, "label", base + "/label", 0,
				kMaxLabelLength)) {
			return false;
		}
		if (const JsonValue *size = v.find("labelSize")) {
			if (!check_integer(*size, base + "/labelSize", 1,
					   kMaxLabelSize, out.label_size)) {
				return false;
			}
			out.has_label_size = true;
		}

		// position and size
		if (!get_integer(v, "x", base + "/x", 0, kMaxCoordinate,
				 out.x) ||
		    !get_integer(v, "y", base + "/y", 0, kMaxCoordinate,
				 out.y) ||
		    !get_integer(v, "width", base + "/width", 1,
				 kMaxElementSize, out.width) ||
		    !get_integer(v, "height", base + "/height", 1,
				 kMaxElementSize, out.height)) {
			return false;
		}
		if (out.x + out.width > layout.width) {
			fail(ErrorCode::OutOfCanvas, base, v.offset);
			error_.edge = "right";
			return false;
		}
		if (out.y + out.height > layout.height) {
			fail(ErrorCode::OutOfCanvas, base, v.offset);
			error_.edge = "bottom";
			return false;
		}
		return true;
	}

	LayoutOptions options_;
	LayoutError error_;
};

void append_json_string(std::string &out, std::string_view text)
{
	out += '"';
	for (const char ch : text) {
		const auto c = static_cast<unsigned char>(ch);
		if (ch == '"') {
			out += "\\\"";
		} else if (ch == '\\') {
			out += "\\\\";
		} else if (c < 0x20) {
			char buf[8];
			std::snprintf(buf, sizeof(buf), "\\u%04x", c);
			out += buf;
		} else {
			out += ch;
		}
	}
	out += '"';
}

void append_member(std::string &out, const char *key, std::string_view value)
{
	out += '"';
	out += key;
	out += "\": ";
	append_json_string(out, value);
}

void append_member(std::string &out, const char *key, uint32_t value)
{
	out += '"';
	out += key;
	out += "\": ";
	out += std::to_string(value);
}

std::string canonical_text(const Layout &layout)
{
	std::string out;
	out.reserve(256 + layout.elements.size() * 160);
	out += "{\n  ";
	append_member(out, "formatVersion", layout.format_version);
	out += ",\n  ";
	append_member(out, "name", layout.name);
	out += ",\n  ";
	append_member(out, "device", device_name(layout.device));
	out += ",\n  ";
	if (layout.format_version == kFormatVersionWithLook) {
		append_member(out, "style", layout.style);
		out += ",\n  ";
		append_member(out, "color", layout.color);
		out += ",\n  ";
	}
	append_member(out, "width", layout.width);
	out += ",\n  ";
	append_member(out, "height", layout.height);
	out += ",\n";
	if (layout.elements.empty()) {
		out += "  \"elements\": []\n";
	} else {
		out += "  \"elements\": [\n";
		for (size_t i = 0; i < layout.elements.size(); ++i) {
			const LayoutElement &e = layout.elements[i];
			out += "    { ";
			append_member(out, "id", e.id);
			out += ", ";
			append_member(out, "type", e.type);
			if (e.has_shape) {
				out += ", ";
				append_member(out, "shape", e.shape);
			}
			out += ", ";
			append_member(out, "input", e.input);
			out += ", ";
			append_member(out, "label", e.label);
			if (e.has_label_size) {
				out += ", ";
				append_member(out, "labelSize", e.label_size);
			}
			out += ", ";
			append_member(out, "x", e.x);
			out += ", ";
			append_member(out, "y", e.y);
			out += ", ";
			append_member(out, "width", e.width);
			out += ", ";
			append_member(out, "height", e.height);
			out += i + 1 < layout.elements.size() ? " },\n" : " }\n";
		}
		out += "  ]\n";
	}
	out += "}\n";
	return out;
}

bool string_is_utf8(const std::string &text)
{
	const auto *p = reinterpret_cast<const uint8_t *>(text.data());
	return find_invalid_utf8(p, text.size(), 0) == text.size();
}

} // namespace

ParseResult parse_layout(const uint8_t *data, size_t size,
			 const LayoutOptions &options)
{
	ParseResult result;
	JsonReadResult json = read_json_document(data, size, true);
	if (!json.ok) {
		result.error = json.error;
		return result;
	}
	Validator validator(options);
	if (!validator.validate(json.root, result.layout)) {
		result.layout = Layout{};
		result.error = validator.error();
		return result;
	}
	result.ok = true;
	return result;
}

ParseResult parse_layout(std::string_view bytes, const LayoutOptions &options)
{
	return parse_layout(reinterpret_cast<const uint8_t *>(bytes.data()),
			    bytes.size(), options);
}

WriteResult write_layout(const Layout &layout, const LayoutOptions &options)
{
	WriteResult result;
	auto bad_text = [&result](std::string path) {
		result.error = LayoutError{};
		result.error.code = ErrorCode::Utf8Invalid;
		result.error.has_path = true;
		result.error.path = std::move(path);
		return result;
	};
	// Strings must be UTF-8 before they are written (in the written order).
	if (!string_is_utf8(layout.name)) {
		return bad_text("/name");
	}
	if (layout.format_version == kFormatVersionWithLook) {
		if (!string_is_utf8(layout.style)) {
			return bad_text("/style");
		}
		if (!string_is_utf8(layout.color)) {
			return bad_text("/color");
		}
	}
	for (size_t i = 0; i < layout.elements.size(); ++i) {
		const LayoutElement &e = layout.elements[i];
		const std::string base = "/elements/" + std::to_string(i);
		if (!string_is_utf8(e.id)) {
			return bad_text(base + "/id");
		}
		if (!string_is_utf8(e.type)) {
			return bad_text(base + "/type");
		}
		if (e.has_shape && !string_is_utf8(e.shape)) {
			return bad_text(base + "/shape");
		}
		if (!string_is_utf8(e.input)) {
			return bad_text(base + "/input");
		}
		if (!string_is_utf8(e.label)) {
			return bad_text(base + "/label");
		}
	}

	std::string text = canonical_text(layout);
	if (text.size() > kMaxFileBytes) {
		result.error = LayoutError{};
		result.error.code = ErrorCode::FileTooLarge;
		return result;
	}
	// Same rules as reading: read the bytes back.
	ParseResult check = parse_layout(text, options);
	if (!check.ok) {
		result.error = check.error;
		return result;
	}
	result.ok = true;
	result.bytes = std::move(text);
	return result;
}

bool layouts_equal(const Layout &a, const Layout &b)
{
	if (a.format_version != b.format_version || a.name != b.name ||
	    a.device != b.device || a.style != b.style ||
	    a.color != b.color || a.width != b.width ||
	    a.height != b.height || a.elements.size() != b.elements.size()) {
		return false;
	}
	for (size_t i = 0; i < a.elements.size(); ++i) {
		const LayoutElement &x = a.elements[i];
		const LayoutElement &y = b.elements[i];
		if (x.id != y.id || x.type != y.type ||
		    x.has_shape != y.has_shape ||
		    (x.has_shape && x.shape != y.shape) || x.input != y.input ||
		    x.label != y.label || x.has_label_size != y.has_label_size ||
		    (x.has_label_size && x.label_size != y.label_size) ||
		    x.x != y.x || x.y != y.y || x.width != y.width ||
		    x.height != y.height) {
			return false;
		}
	}
	return true;
}

} // namespace ofg::custom_layout
