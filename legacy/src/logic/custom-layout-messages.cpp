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

#include "logic/custom-layout-messages.hpp"

#include "logic/custom-layout-format.hpp"
#include "logic/custom-layout-json.hpp"

#include <cstdio>
#include <memory>

namespace ofg::custom_layout {

namespace {

constexpr const char *kPrefix = "CustomLayout.";

std::string key(const char *name)
{
	return std::string(kPrefix) + name;
}

bool all_digits(const std::string &s)
{
	if (s.empty()) {
		return false;
	}
	for (char c : s) {
		if (c < '0' || c > '9') {
			return false;
		}
	}
	return true;
}

// The parsed file (or nullptr when it is not readable JSON).
std::unique_ptr<JsonValue> read_tree(const uint8_t *file, size_t size)
{
	if (!file || size == 0) {
		return nullptr;
	}
	JsonReadResult r = read_json_document(file, size, false);
	if (!r.ok) {
		return nullptr;
	}
	return std::make_unique<JsonValue>(std::move(r.root));
}

const JsonValue *node_at(const JsonValue *root,
			 const std::vector<std::string> &tokens)
{
	const JsonValue *node = root;
	for (const auto &token : tokens) {
		if (!node) {
			return nullptr;
		}
		if (node->kind == JsonValue::Kind::Object) {
			node = node->find(token);
		} else if (node->kind == JsonValue::Kind::Array) {
			if (!all_digits(token) || token.size() > 6) {
				return nullptr;
			}
			const size_t i = static_cast<size_t>(std::stoul(token));
			node = i < node->items.size() ? &node->items[i] : nullptr;
		} else {
			return nullptr;
		}
	}
	return node;
}

std::string element_id_at(const JsonValue *root, size_t index)
{
	const JsonValue *node =
		node_at(root, {"elements", std::to_string(index)});
	if (node && node->kind == JsonValue::Kind::Object) {
		const JsonValue *id = node->find("id");
		if (id && id->kind == JsonValue::Kind::String &&
		    !id->text.empty()) {
			return id->text;
		}
	}
	return {};
}

std::string join_tokens(const std::vector<std::string> &tokens, size_t from)
{
	std::string out;
	for (size_t i = from; i < tokens.size(); ++i) {
		if (i > from) {
			out += "/";
		}
		out += tokens[i];
	}
	return out;
}

const char *root_member_key(const std::string &name)
{
	if (name == "formatVersion") {
		return "Where.FormatVersion";
	}
	if (name == "name") {
		return "Where.Name";
	}
	if (name == "device") {
		return "Where.Device";
	}
	if (name == "style") {
		return "Where.Style";
	}
	if (name == "color") {
		return "Where.Color";
	}
	if (name == "width") {
		return "Where.CanvasWidth";
	}
	if (name == "height") {
		return "Where.CanvasHeight";
	}
	if (name == "elements") {
		return "Where.Elements";
	}
	return nullptr;
}

bool is_element_member(const std::string &name)
{
	static const char *kMembers[] = {"id",        "type", "shape", "input",
					 "label",     "labelSize", "x",
					 "y",         "width", "height"};
	for (const char *m : kMembers) {
		if (name == m) {
			return true;
		}
	}
	return false;
}

std::string describe(const MessageLookup &lookup,
		     const std::vector<std::string> &tokens,
		     const JsonValue *root)
{
	if (tokens.empty()) {
		return lookup(key("Where.Root"));
	}
	if (tokens[0] == "elements" && tokens.size() >= 2 &&
	    all_digits(tokens[1]) && tokens[1].size() <= 6) {
		const size_t index = static_cast<size_t>(std::stoul(tokens[1]));
		const std::string id = element_id_at(root, index);
		const std::string n = std::to_string(index + 1);
		const std::string element =
			id.empty()
				? fill_placeholders(lookup(key("Where.Element")),
						    {{"n", n}})
				: fill_placeholders(
					  lookup(key("Where.ElementWithId")),
					  {{"n", n}, {"id", quote_file_text(id)}});
		if (tokens.size() == 2) {
			return element;
		}
		const std::string &member = tokens[2];
		const std::string field =
			(is_element_member(member) && tokens.size() == 3)
				? lookup(key(("Field." + member).c_str()))
				: fill_placeholders(
					  lookup(key("Where.Member")),
					  {{"name",
					    quote_file_text(join_tokens(tokens, 2))}});
		return fill_placeholders(lookup(key("Where.Join")),
					 {{"element", element}, {"field", field}});
	}
	if (tokens.size() == 1) {
		if (const char *k = root_member_key(tokens[0])) {
			return lookup(key(k));
		}
	}
	return fill_placeholders(
		lookup(key("Where.Member")),
		{{"name", quote_file_text(join_tokens(tokens, 0))}});
}

const char *expected_type_key(const std::vector<std::string> &tokens)
{
	if (tokens.empty()) {
		return "Type.Object";
	}
	const std::string &last = tokens.back();
	if (tokens[0] == "elements" && tokens.size() == 2) {
		return "Type.Object";
	}
	if (tokens.size() == 1 && last == "elements") {
		return "Type.Array";
	}
	if (last == "formatVersion" || last == "width" || last == "height" ||
	    last == "x" || last == "y" || last == "labelSize") {
		return "Type.Integer";
	}
	return "Type.String";
}

bool range_for(const std::vector<std::string> &tokens, long long &min,
	       long long &max)
{
	if (tokens.empty()) {
		return false;
	}
	const std::string &last = tokens.back();
	const bool in_element = tokens[0] == "elements";
	if (!in_element && (last == "width" || last == "height")) {
		min = 1;
		max = kMaxCanvasSize;
	} else if (last == "x" || last == "y") {
		min = 0;
		max = kMaxCoordinate;
	} else if (last == "width" || last == "height") {
		min = 1;
		max = kMaxElementSize;
	} else if (last == "labelSize") {
		min = 1;
		max = kMaxLabelSize;
	} else if (last == "name") {
		min = 1;
		max = static_cast<long long>(kMaxNameLength);
	} else if (last == "label") {
		min = 0;
		max = static_cast<long long>(kMaxLabelLength);
	} else if (last == "id") {
		min = 1;
		max = static_cast<long long>(kMaxIdLength);
	} else if (!in_element && (last == "style" || last == "color")) {
		min = 1;
		max = static_cast<long long>(kMaxLookIdLength);
	} else {
		return false;
	}
	return true;
}

std::string value_at(const JsonValue *root,
		     const std::vector<std::string> &tokens)
{
	const JsonValue *node = node_at(root, tokens);
	if (node && (node->kind == JsonValue::Kind::String ||
		     node->kind == JsonValue::Kind::Number)) {
		return node->text;
	}
	return {};
}

void append_escape(std::string &out, uint32_t c)
{
	char buf[8];
	std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
	out += buf;
}

} // namespace

std::string quote_file_text(std::string_view text)
{
	std::string out;
	size_t count = 0;
	size_t i = 0;
	while (i < text.size()) {
		if (count == 32) {
			out += "\xE2\x80\xA6"; // "…"
			return out;
		}
		const auto c = static_cast<unsigned char>(text[i]);
		size_t len = 1;
		if (c >= 0xF0) {
			len = 4;
		} else if (c >= 0xE0) {
			len = 3;
		} else if (c >= 0xC0) {
			len = 2;
		}
		if (i + len > text.size()) {
			len = text.size() - i;
		}
		if (c == '\n') {
			out += "\\n";
		} else if (c == '\r') {
			out += "\\r";
		} else if (c == '\t') {
			out += "\\t";
		} else if (c < 0x20 || c == 0x7F) {
			append_escape(out, c);
		} else {
			out.append(text.substr(i, len));
		}
		i += len;
		++count;
	}
	return out;
}

LineColumn line_column(const uint8_t *data, size_t size, size_t offset)
{
	LineColumn lc;
	if (!data) {
		return lc;
	}
	size_t start = 0;
	if (size >= 3 && data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF) {
		start = 3;
	}
	size_t end = offset < size ? offset : size;
	if (end < start) {
		end = start;
	}
	size_t line_start = start;
	for (size_t i = start; i < end; ++i) {
		if (data[i] == 0x0A) {
			++lc.line;
			line_start = i + 1;
		}
	}
	for (size_t i = line_start; i < end; ++i) {
		if ((data[i] & 0xC0) != 0x80) {
			++lc.column; // count lead bytes only
		}
	}
	return lc;
}

std::vector<std::string> decode_json_pointer(std::string_view path)
{
	std::vector<std::string> tokens;
	if (path.empty()) {
		return tokens;
	}
	size_t pos = 1; // skip the leading "/"
	while (true) {
		const size_t next = path.find('/', pos);
		std::string raw(path.substr(
			pos, next == std::string_view::npos ? std::string_view::npos
							    : next - pos));
		std::string token;
		for (size_t i = 0; i < raw.size(); ++i) {
			if (raw[i] == '~' && i + 1 < raw.size() &&
			    (raw[i + 1] == '0' || raw[i + 1] == '1')) {
				token += raw[i + 1] == '1' ? '/' : '~';
				++i;
			} else {
				token += raw[i];
			}
		}
		tokens.push_back(std::move(token));
		if (next == std::string_view::npos) {
			break;
		}
		pos = next + 1;
	}
	return tokens;
}

std::string fill_placeholders(
	const std::string &text,
	const std::vector<std::pair<std::string, std::string>> &params)
{
	std::string out;
	out.reserve(text.size() + 32);
	size_t i = 0;
	while (i < text.size()) {
		if (text[i] == '{') {
			const size_t close = text.find('}', i + 1);
			if (close != std::string::npos) {
				const std::string name =
					text.substr(i + 1, close - i - 1);
				bool found = false;
				for (const auto &p : params) {
					if (p.first == name) {
						out += p.second;
						found = true;
						break;
					}
				}
				if (found) {
					i = close + 1;
					continue;
				}
			}
		}
		out += text[i];
		++i;
	}
	return out;
}

std::string describe_path(const MessageLookup &lookup, std::string_view path,
			  const uint8_t *file, size_t file_size)
{
	const auto tree = read_tree(file, file_size);
	return describe(lookup, decode_json_pointer(path), tree.get());
}

std::string error_message_key(const LayoutError &error)
{
	std::string k = key("Error.");
	k += error_code_name(error.code);
	if (error.code == ErrorCode::OutOfCanvas) {
		k += error.edge == "bottom" ? ".bottom" : ".right";
	}
	return k;
}

std::string format_layout_error(const MessageLookup &lookup,
				const LayoutError &error, const uint8_t *file,
				size_t file_size, bool english, bool add_tail)
{
	const auto tree = read_tree(file, file_size);
	std::vector<std::string> tokens;
	std::string where;
	if (error.has_path) {
		tokens = decode_json_pointer(error.path);
		where = describe(lookup, tokens, tree.get());
	} else if (error.has_offset && file) {
		const LineColumn lc =
			line_column(file, file_size, error.offset);
		where = fill_placeholders(
			lookup(key("Where.Offset")),
			{{"line", std::to_string(lc.line)},
			 {"col", std::to_string(lc.column)}});
	} else {
		where = lookup(key("Where.Root"));
	}

	long long min = 0;
	long long max = 0;
	const bool has_range = error.has_path && range_for(tokens, min, max);
	const std::string value =
		error.has_path ? value_at(tree.get(), tokens) : std::string();
	const std::string type = lookup(
		key(error.has_path ? expected_type_key(tokens) : "Type.Object"));

	std::string text = fill_placeholders(
		lookup(error_message_key(error)),
		{{"where", where},
		 {"value", quote_file_text(value)},
		 {"min", has_range ? std::to_string(min) : std::string()},
		 {"max", has_range ? std::to_string(max) : std::string()},
		 {"type", type}});
	if (english && !text.empty() && text[0] >= 'a' && text[0] <= 'z') {
		text[0] = static_cast<char>(text[0] - 'a' + 'A');
	}
	if (add_tail) {
		if (english) {
			text += " ";
		}
		text += lookup(key("Error.Tail"));
	}
	return text;
}

} // namespace ofg::custom_layout
