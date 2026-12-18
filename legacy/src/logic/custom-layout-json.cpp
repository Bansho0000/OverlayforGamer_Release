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

#include "logic/custom-layout-json.hpp"

#include <unordered_set>
#include <utility>

namespace ofg::custom_layout {

namespace {

bool is_bom_at(const uint8_t *data, size_t size, size_t pos)
{
	return pos + 3 <= size && data[pos] == 0xEF && data[pos + 1] == 0xBB &&
	       data[pos + 2] == 0xBF;
}

bool is_ws(uint8_t c)
{
	return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

int hex_value(uint8_t c)
{
	if (c >= '0' && c <= '9') {
		return c - '0';
	}
	if (c >= 'a' && c <= 'f') {
		return c - 'a' + 10;
	}
	if (c >= 'A' && c <= 'F') {
		return c - 'A' + 10;
	}
	return -1;
}

bool is_number_char(uint8_t c)
{
	return (c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.' ||
	       c == 'e' || c == 'E';
}

bool is_digit(char c)
{
	return c >= '0' && c <= '9';
}

// RFC 8259: -? (0 | [1-9][0-9]*) (. [0-9]+)? ([eE] [+-]? [0-9]+)?
bool is_json_number(std::string_view t)
{
	size_t i = 0;
	const size_t n = t.size();
	if (i < n && t[i] == '-') {
		++i;
	}
	if (i >= n) {
		return false;
	}
	if (t[i] == '0') {
		++i;
	} else if (t[i] >= '1' && t[i] <= '9') {
		while (i < n && is_digit(t[i])) {
			++i;
		}
	} else {
		return false;
	}
	if (i < n && t[i] == '.') {
		++i;
		if (i >= n || !is_digit(t[i])) {
			return false;
		}
		while (i < n && is_digit(t[i])) {
			++i;
		}
	}
	if (i < n && (t[i] == 'e' || t[i] == 'E')) {
		++i;
		if (i < n && (t[i] == '+' || t[i] == '-')) {
			++i;
		}
		if (i >= n || !is_digit(t[i])) {
			return false;
		}
		while (i < n && is_digit(t[i])) {
			++i;
		}
	}
	return i == n;
}

void append_utf8(std::string &out, uint32_t cp)
{
	if (cp < 0x80) {
		out += static_cast<char>(cp);
	} else if (cp < 0x800) {
		out += static_cast<char>(0xC0 | (cp >> 6));
		out += static_cast<char>(0x80 | (cp & 0x3F));
	} else if (cp < 0x10000) {
		out += static_cast<char>(0xE0 | (cp >> 12));
		out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
		out += static_cast<char>(0x80 | (cp & 0x3F));
	} else {
		out += static_cast<char>(0xF0 | (cp >> 18));
		out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
		out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
		out += static_cast<char>(0x80 | (cp & 0x3F));
	}
}

class Reader {
public:
	Reader(const uint8_t *data, size_t size, size_t start)
		: d_(data), n_(size), p_(start)
	{
	}

	bool read_document(JsonValue &root)
	{
		skip_ws();
		if (p_ >= n_) {
			return fail(ErrorCode::JsonUnexpectedEnd, n_);
		}
		if (!parse_value(root, 0)) {
			return false;
		}
		skip_ws();
		if (p_ < n_) {
			return fail(ErrorCode::JsonTrailingData, p_);
		}
		return true;
	}

	const LayoutError &error() const { return error_; }

private:
	bool fail(ErrorCode code, size_t offset)
	{
		error_ = LayoutError{};
		error_.code = code;
		error_.has_offset = true;
		error_.offset = offset;
		return false;
	}

	void skip_ws()
	{
		while (p_ < n_ && is_ws(d_[p_])) {
			++p_;
		}
	}

	std::string current_path() const
	{
		std::string path;
		for (const std::string &segment : path_) {
			path += '/';
			path += segment;
		}
		return path;
	}

	bool parse_value(JsonValue &out, int depth)
	{
		if (p_ >= n_) {
			return fail(ErrorCode::JsonUnexpectedEnd, n_);
		}
		const uint8_t c = d_[p_];
		if (c == '{' || c == '[') {
			if (depth + 1 > kMaxJsonDepth) {
				return fail(ErrorCode::JsonTooDeep, p_);
			}
			return c == '{' ? parse_object(out, depth + 1)
					: parse_array(out, depth + 1);
		}
		if (c == '"') {
			out.kind = JsonValue::Kind::String;
			out.offset = p_;
			return parse_string(out.text);
		}
		if (c == '-' || (c >= '0' && c <= '9')) {
			return parse_number(out);
		}
		if (c == 't') {
			return parse_literal(out, "true", JsonValue::Kind::Bool, true);
		}
		if (c == 'f') {
			return parse_literal(out, "false", JsonValue::Kind::Bool,
					     false);
		}
		if (c == 'n') {
			return parse_literal(out, "null", JsonValue::Kind::Null,
					     false);
		}
		return fail(ErrorCode::JsonSyntax, p_);
	}

	bool parse_literal(JsonValue &out, std::string_view word,
			   JsonValue::Kind kind, bool value)
	{
		const size_t start = p_;
		for (size_t i = 0; i < word.size(); ++i) {
			if (start + i >= n_) {
				return fail(ErrorCode::JsonUnexpectedEnd, n_);
			}
			if (d_[start + i] != static_cast<uint8_t>(word[i])) {
				return fail(ErrorCode::JsonSyntax, start);
			}
		}
		p_ = start + word.size();
		out.kind = kind;
		out.boolean = value;
		out.offset = start;
		return true;
	}

	bool parse_number(JsonValue &out)
	{
		const size_t start = p_;
		while (p_ < n_ && is_number_char(d_[p_])) {
			++p_;
		}
		std::string token(reinterpret_cast<const char *>(d_ + start),
				  p_ - start);
		if (!is_json_number(token)) {
			return fail(ErrorCode::JsonInvalidNumber, start);
		}
		out.kind = JsonValue::Kind::Number;
		out.text = std::move(token);
		out.offset = start;
		return true;
	}

	// Reads 4 hex digits at p_ + 2 (after "\u"); the escape starts at esc.
	bool read_hex4(size_t at, size_t esc, uint32_t &out)
	{
		uint32_t value = 0;
		for (size_t i = 0; i < 4; ++i) {
			if (at + i >= n_) {
				return fail(ErrorCode::JsonUnexpectedEnd, n_);
			}
			const int h = hex_value(d_[at + i]);
			if (h < 0) {
				return fail(ErrorCode::JsonInvalidEscape, esc);
			}
			value = (value << 4) | static_cast<uint32_t>(h);
		}
		out = value;
		return true;
	}

	// A low surrogate escape "\uDC00".."\uDFFF" at `at`, without failing.
	bool peek_low_surrogate(size_t at, uint32_t &out) const
	{
		if (at + 6 > n_ || d_[at] != '\\' || d_[at + 1] != 'u') {
			return false;
		}
		uint32_t value = 0;
		for (size_t i = 0; i < 4; ++i) {
			const int h = hex_value(d_[at + 2 + i]);
			if (h < 0) {
				return false;
			}
			value = (value << 4) | static_cast<uint32_t>(h);
		}
		if (value < 0xDC00 || value > 0xDFFF) {
			return false;
		}
		out = value;
		return true;
	}

	bool parse_string(std::string &out)
	{
		++p_; // opening quote
		out.clear();
		for (;;) {
			if (p_ >= n_) {
				return fail(ErrorCode::JsonUnexpectedEnd, n_);
			}
			const uint8_t c = d_[p_];
			if (c == '"') {
				++p_;
				return true;
			}
			if (c < 0x20) {
				return fail(ErrorCode::JsonControlChar, p_);
			}
			if (c != '\\') {
				out += static_cast<char>(c);
				++p_;
				continue;
			}
			const size_t esc = p_;
			if (p_ + 1 >= n_) {
				return fail(ErrorCode::JsonUnexpectedEnd, n_);
			}
			const uint8_t e = d_[p_ + 1];
			switch (e) {
			case '"':
				out += '"';
				break;
			case '\\':
				out += '\\';
				break;
			case '/':
				out += '/';
				break;
			case 'b':
				out += '\b';
				break;
			case 'f':
				out += '\f';
				break;
			case 'n':
				out += '\n';
				break;
			case 'r':
				out += '\r';
				break;
			case 't':
				out += '\t';
				break;
			case 'u': {
				uint32_t cp = 0;
				if (!read_hex4(p_ + 2, esc, cp)) {
					return false;
				}
				p_ += 6;
				if (cp >= 0xD800 && cp <= 0xDBFF) {
					uint32_t low = 0;
					if (!peek_low_surrogate(p_, low)) {
						return fail(ErrorCode::JsonLoneSurrogate,
							    esc);
					}
					p_ += 6;
					cp = 0x10000 + ((cp - 0xD800) << 10) +
					     (low - 0xDC00);
				} else if (cp >= 0xDC00 && cp <= 0xDFFF) {
					return fail(ErrorCode::JsonLoneSurrogate, esc);
				}
				append_utf8(out, cp);
				continue;
			}
			default:
				return fail(ErrorCode::JsonInvalidEscape, esc);
			}
			p_ += 2;
		}
	}

	bool parse_object(JsonValue &out, int depth)
	{
		out.kind = JsonValue::Kind::Object;
		out.offset = p_;
		++p_;
		skip_ws();
		if (p_ >= n_) {
			return fail(ErrorCode::JsonUnexpectedEnd, n_);
		}
		if (d_[p_] == '}') {
			++p_;
			return true;
		}
		std::unordered_set<std::string> seen;
		for (;;) {
			if (p_ >= n_) {
				return fail(ErrorCode::JsonUnexpectedEnd, n_);
			}
			if (d_[p_] != '"') {
				return fail(ErrorCode::JsonSyntax, p_);
			}
			const size_t key_offset = p_;
			std::string key;
			if (!parse_string(key)) {
				return false;
			}
			if (!seen.insert(key).second) {
				fail(ErrorCode::DuplicateKey, key_offset);
				error_.has_path = true;
				error_.path = current_path() + "/" +
					      json_pointer_escape(key);
				return false;
			}
			skip_ws();
			if (p_ >= n_) {
				return fail(ErrorCode::JsonUnexpectedEnd, n_);
			}
			if (d_[p_] != ':') {
				return fail(ErrorCode::JsonSyntax, p_);
			}
			++p_;
			skip_ws();
			JsonValue value;
			path_.push_back(json_pointer_escape(key));
			const bool ok = parse_value(value, depth);
			path_.pop_back();
			if (!ok) {
				return false;
			}
			out.keys.push_back(std::move(key));
			out.key_offsets.push_back(key_offset);
			out.values.push_back(std::move(value));
			skip_ws();
			if (p_ >= n_) {
				return fail(ErrorCode::JsonUnexpectedEnd, n_);
			}
			if (d_[p_] == ',') {
				++p_;
				skip_ws();
				continue;
			}
			if (d_[p_] == '}') {
				++p_;
				return true;
			}
			return fail(ErrorCode::JsonSyntax, p_);
		}
	}

	bool parse_array(JsonValue &out, int depth)
	{
		out.kind = JsonValue::Kind::Array;
		out.offset = p_;
		++p_;
		skip_ws();
		if (p_ >= n_) {
			return fail(ErrorCode::JsonUnexpectedEnd, n_);
		}
		if (d_[p_] == ']') {
			++p_;
			return true;
		}
		for (;;) {
			JsonValue value;
			path_.push_back(std::to_string(out.items.size()));
			const bool ok = parse_value(value, depth);
			path_.pop_back();
			if (!ok) {
				return false;
			}
			out.items.push_back(std::move(value));
			skip_ws();
			if (p_ >= n_) {
				return fail(ErrorCode::JsonUnexpectedEnd, n_);
			}
			if (d_[p_] == ',') {
				++p_;
				skip_ws();
				continue;
			}
			if (d_[p_] == ']') {
				++p_;
				return true;
			}
			return fail(ErrorCode::JsonSyntax, p_);
		}
	}

	const uint8_t *d_;
	size_t n_;
	size_t p_;
	LayoutError error_;
	std::vector<std::string> path_;
};

} // namespace

const JsonValue *JsonValue::find(std::string_view key) const
{
	for (size_t i = 0; i < keys.size(); ++i) {
		if (keys[i] == key) {
			return &values[i];
		}
	}
	return nullptr;
}

size_t find_invalid_utf8(const uint8_t *d, size_t n, size_t start)
{
	size_t i = start;
	while (i < n) {
		const uint8_t c = d[i];
		if (c < 0x80) {
			++i;
			continue;
		}
		size_t len = 0;
		uint8_t lo = 0x80;
		uint8_t hi = 0xBF;
		if (c >= 0xC2 && c <= 0xDF) {
			len = 2;
		} else if (c == 0xE0) {
			len = 3;
			lo = 0xA0;
		} else if ((c >= 0xE1 && c <= 0xEC) || c == 0xEE || c == 0xEF) {
			len = 3;
		} else if (c == 0xED) {
			len = 3;
			hi = 0x9F;
		} else if (c == 0xF0) {
			len = 4;
			lo = 0x90;
		} else if (c >= 0xF1 && c <= 0xF3) {
			len = 4;
		} else if (c == 0xF4) {
			len = 4;
			hi = 0x8F;
		} else {
			return i;
		}
		if (i + len > n) {
			return i;
		}
		if (d[i + 1] < lo || d[i + 1] > hi) {
			return i;
		}
		for (size_t k = 2; k < len; ++k) {
			if (d[i + k] < 0x80 || d[i + k] > 0xBF) {
				return i;
			}
		}
		i += len;
	}
	return n;
}

size_t utf8_code_point_count(std::string_view text)
{
	size_t count = 0;
	for (const char ch : text) {
		const auto c = static_cast<uint8_t>(ch);
		if ((c & 0xC0) != 0x80) {
			++count;
		}
	}
	return count;
}

std::string json_pointer_escape(std::string_view key)
{
	std::string out;
	out.reserve(key.size());
	for (const char c : key) {
		if (c == '~') {
			out += "~0";
		} else if (c == '/') {
			out += "~1";
		} else {
			out += c;
		}
	}
	return out;
}

JsonReadResult read_json_document(const uint8_t *data, size_t size,
				  bool limit_size)
{
	JsonReadResult result;
	auto fail_at = [&result](ErrorCode code, bool has_offset,
				 size_t offset) {
		result.ok = false;
		result.error = LayoutError{};
		result.error.code = code;
		result.error.has_offset = has_offset;
		result.error.offset = offset;
		return result;
	};

	// 1. Size, before anything else is read.
	if (limit_size && size > kMaxFileBytes) {
		return fail_at(ErrorCode::FileTooLarge, false, 0);
	}
	if (size > 0 && data == nullptr) {
		return fail_at(ErrorCode::JsonUnexpectedEnd, true, 0);
	}
	// 2. One BOM is skipped; a second one is an error.
	size_t start = 0;
	if (is_bom_at(data, size, 0)) {
		start = 3;
		if (is_bom_at(data, size, 3)) {
			return fail_at(ErrorCode::BomDuplicate, true, 3);
		}
	}
	// 3. UTF-8 of the whole file.
	const size_t bad = find_invalid_utf8(data, size, start);
	if (bad < size) {
		return fail_at(ErrorCode::Utf8Invalid, true, bad);
	}
	// 4. JSON.
	Reader reader(data, size, start);
	if (!reader.read_document(result.root)) {
		result.ok = false;
		result.error = reader.error();
		return result;
	}
	result.ok = true;
	return result;
}

} // namespace ofg::custom_layout
