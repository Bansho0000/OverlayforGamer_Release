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

#include "skin/skin-loader.hpp"

#include "logic/stamp-cache.hpp"

#include <obs-module.h>

#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <filesystem>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

namespace ofg {

namespace {

namespace fs = std::filesystem;

struct ObsDataGuard {
	obs_data_t *ptr = nullptr;
	explicit ObsDataGuard(obs_data_t *p) : ptr(p) {}
	~ObsDataGuard()
	{
		if (ptr) {
			obs_data_release(ptr);
		}
	}
	ObsDataGuard(const ObsDataGuard &) = delete;
	ObsDataGuard &operator=(const ObsDataGuard &) = delete;
};

struct ObsDataArrayGuard {
	obs_data_array_t *ptr = nullptr;
	explicit ObsDataArrayGuard(obs_data_array_t *p) : ptr(p) {}
	~ObsDataArrayGuard()
	{
		if (ptr) {
			obs_data_array_release(ptr);
		}
	}
	ObsDataArrayGuard(const ObsDataArrayGuard &) = delete;
	ObsDataArrayGuard &operator=(const ObsDataArrayGuard &) = delete;
};

std::string to_lower_ascii(std::string s)
{
	std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
		return static_cast<char>(std::tolower(c));
	});
	return s;
}

std::string trim_ascii(const std::string &s)
{
	size_t start = 0;
	while (start < s.size() &&
	       std::isspace(static_cast<unsigned char>(s[start]))) {
		++start;
	}
	size_t end = s.size();
	while (end > start &&
	       std::isspace(static_cast<unsigned char>(s[end - 1]))) {
		--end;
	}
	return s.substr(start, end - start);
}

SkinType parse_skin_type(const char *type_str)
{
	if (!type_str) {
		return SkinType::Unknown;
	}
	const std::string lower = to_lower_ascii(type_str);
	if (lower == "keyboard") {
		return SkinType::Keyboard;
	}
	if (lower == "gamepad") {
		return SkinType::Gamepad;
	}
	if (lower == "history") {
		return SkinType::History;
	}
	return SkinType::Unknown;
}

bool parse_element_kind(const char *kind_str, ElementKind &out_kind)
{
	if (!kind_str) {
		return false;
	}
	const std::string lower = to_lower_ascii(kind_str);
	if (lower == "image") {
		out_kind = ElementKind::Image;
		return true;
	}
	if (lower == "button") {
		out_kind = ElementKind::Button;
		return true;
	}
	if (lower == "stick") {
		out_kind = ElementKind::Stick;
		return true;
	}
	if (lower == "trigger") {
		out_kind = ElementKind::Trigger;
		return true;
	}
	if (lower == "mouse_move") {
		out_kind = ElementKind::MouseMove;
		return true;
	}
	return false;
}

TriggerDirection parse_trigger_direction(const char *dir_str)
{
	if (!dir_str) {
		return TriggerDirection::Up;
	}
	const std::string lower = to_lower_ascii(dir_str);
	if (lower == "down") {
		return TriggerDirection::Down;
	}
	if (lower == "left") {
		return TriggerDirection::Left;
	}
	if (lower == "right") {
		return TriggerDirection::Right;
	}
	return TriggerDirection::Up;
}

std::string get_string_field(obs_data_t *data, const char *key,
			     const char *fallback = "")
{
	const char *val = obs_data_get_string(data, key);
	return (val && val[0] != '\0') ? std::string(val)
				       : std::string(fallback);
}

int hex_digit(char c)
{
	if (c >= '0' && c <= '9') {
		return c - '0';
	}
	if (c >= 'a' && c <= 'f') {
		return 10 + (c - 'a');
	}
	if (c >= 'A' && c <= 'F') {
		return 10 + (c - 'A');
	}
	return -1;
}

// Number of characters (UTF-8 code points) in a string.
size_t utf8_length(const std::string &s)
{
	size_t n = 0;
	for (unsigned char c : s) {
		if ((c & 0xC0u) != 0x80u) {
			++n;
		}
	}
	return n;
}

// Reads an integer and checks it is within [min_value, max_value].
// The check is done on the 64-bit value, before narrowing to int.
bool get_int_in_range(obs_data_t *data, const char *key, long long min_value,
		      long long max_value, const std::string &where,
		      int &out_value, std::string &out_error)
{
	const long long v = obs_data_get_int(data, key);
	if (v < min_value || v > max_value) {
		out_error = "layout.json: " + where + key + " must be between " +
			    std::to_string(min_value) + " and " +
			    std::to_string(max_value) + " (got " +
			    std::to_string(v) + ")";
		return false;
	}
	out_value = static_cast<int>(v);
	return true;
}

bool check_label_length(const std::string &text, const std::string &where,
			std::string &out_error)
{
	if (utf8_length(text) > kMaxLabelChars) {
		out_error = "layout.json: " + where + " is longer than " +
			    std::to_string(kMaxLabelChars) + " characters";
		return false;
	}
	return true;
}

// Reads an optional history digit style object ("frames" / "numpad").
// obj may be nullptr (the object is missing); then only the fallbacks are
// used. Values that are present must be inside their ranges.
bool parse_history_digit_style(obs_data_t *obj, const std::string &where,
			       int fallback_text_size,
			       const std::string &fallback_text_color,
			       HistoryDigitStyleSpec &out_style,
			       std::string &out_error)
{
	out_style = HistoryDigitStyleSpec{};
	out_style.text_size = fallback_text_size;
	out_style.text_color = fallback_text_color;
	if (!obj) {
		return true;
	}

	if (obs_data_has_user_value(obj, "textSize") &&
	    !get_int_in_range(obj, "textSize", 1, kMaxLabelSize, where,
			      out_style.text_size, out_error)) {
		return false;
	}
	out_style.text_color = get_string_field(obj, "textColor",
						fallback_text_color.c_str());
	out_style.outline_color = get_string_field(obj, "outlineColor");
	if (obs_data_has_user_value(obj, "outlineWidth")) {
		if (!get_int_in_range(obj, "outlineWidth", 0, kMaxOutlineWidth,
				      where, out_style.outline_width,
				      out_error)) {
			return false;
		}
	} else {
		out_style.outline_width = out_style.outline_color.empty() ? 0
									  : 2;
	}
	return true;
}

bool has_layout_json(const fs::path &dir)
{
	std::error_code ec;
	const fs::path layout_path = dir / "layout.json";
	return fs::exists(layout_path, ec) &&
	       fs::is_regular_file(layout_path, ec);
}

// Calls fn(path) for every sub-folder of dir. Manual iteration with
// increment(ec): a range-for would throw on errors while advancing
// (e.g. a folder that cannot be read).
template<typename Fn> void for_each_subdirectory(const fs::path &dir, Fn fn)
{
	std::error_code ec;
	for (fs::directory_iterator it(dir, ec), end; !ec && it != end;
	     it.increment(ec)) {
		std::error_code entry_ec;
		if (it->is_directory(entry_ec)) {
			fn(it->path());
		}
	}
}

SkinSummary read_skin_summary(const fs::path &skin_dir, bool is_user_skin)
{
	const fs::path layout_path = skin_dir / "layout.json";
	const std::string folder_name = skin_dir.filename().u8string();
	const std::string layout_utf8 = layout_path.u8string();

	SkinSummary summary;
	summary.dir_path = skin_dir.u8string();
	summary.is_user_skin = is_user_skin;

	ObsDataGuard json(obs_data_create_from_json_file(layout_utf8.c_str()));
	if (!json.ptr) {
		blog(LOG_WARNING,
		     "[overlay-for-gamer] Failed to parse layout.json: %s",
		     layout_utf8.c_str());
		summary.id = folder_name;
		summary.name = folder_name;
		summary.type = SkinType::Unknown;
		summary.has_parse_error = true;
	} else {
		summary.id = get_string_field(json.ptr, "id",
					      folder_name.c_str());
		summary.name = get_string_field(json.ptr, "name",
						summary.id.c_str());
		summary.type = parse_skin_type(
			obs_data_get_string(json.ptr, "type"));
	}
	return summary;
}

// What discover_skins() read from each layout.json, keyed by the file's
// path (0.6.0, A3). One per process; guarded by g_scan_mutex because skins
// are listed from the UI thread and from the threads that create sources.
std::mutex g_scan_mutex;
StampCache<SkinSummary> g_scan_cache;

// The stamp (last write time and size) of a file. False when either cannot
// be read; the file is then read every time and not remembered.
bool get_file_stamp(const fs::path &path, FileStamp &out_stamp)
{
	std::error_code ec;
	const auto time = fs::last_write_time(path, ec);
	if (ec) {
		return false;
	}
	const auto size = fs::file_size(path, ec);
	if (ec) {
		return false;
	}
	out_stamp.write_time =
		static_cast<int64_t>(time.time_since_epoch().count());
	out_stamp.size = static_cast<uint64_t>(size);
	return true;
}

// Called with g_scan_mutex held. seen_keys collects the layout.json paths
// found in this scan (only those with a stamp), for keep_only().
void add_skin(const fs::path &skin_dir, bool is_user_skin,
	      std::unordered_map<std::string, SkinSummary> &out_map,
	      std::unordered_set<std::string> &seen_keys)
{
	const fs::path layout_path = skin_dir / "layout.json";

	SkinSummary summary;
	FileStamp stamp;
	if (get_file_stamp(layout_path, stamp)) {
		const std::string key = layout_path.u8string();
		seen_keys.insert(key);
		if (const SkinSummary *cached = g_scan_cache.find(key, stamp)) {
			summary = *cached;
		} else {
			summary = read_skin_summary(skin_dir, is_user_skin);
			g_scan_cache.put(key, stamp, summary);
		}
	} else {
		summary = read_skin_summary(skin_dir, is_user_skin);
	}
	summary.is_user_skin = is_user_skin;

	std::string id = summary.id;
	out_map[id] = std::move(summary);
}

// Finds skins up to two folders deep:
//   <base>/<skin>/layout.json
//   <base>/<group>/<skin>/layout.json  (e.g. a skin pack folder copied as-is)
// A folder that has its own layout.json is a skin; its sub-folders are not
// searched. Deeper folders are not searched, to keep the scan cheap.
void scan_skins_directory(const std::string &base_dir, bool is_user_skin,
			  std::unordered_map<std::string, SkinSummary> &out_map,
			  std::unordered_set<std::string> &seen_keys)
{
	if (base_dir.empty()) {
		return;
	}

	std::error_code ec;
	const fs::path root = fs::u8path(base_dir);
	if (!fs::exists(root, ec) || !fs::is_directory(root, ec)) {
		return;
	}

	for_each_subdirectory(root, [&](const fs::path &dir) {
		if (has_layout_json(dir)) {
			add_skin(dir, is_user_skin, out_map, seen_keys);
			return;
		}
		for_each_subdirectory(dir, [&](const fs::path &sub) {
			if (has_layout_json(sub)) {
				add_skin(sub, is_user_skin, out_map,
					 seen_keys);
			}
		});
	});
}

} // namespace

std::string get_bundled_skins_dir()
{
	char *path = obs_module_file("skins");
	if (!path) {
		return {};
	}
	std::string result(path);
	bfree(path);
	return result;
}

std::string get_user_skins_dir(bool create_if_missing)
{
	char *path = obs_module_config_path("skins");
	if (!path) {
		return {};
	}
	std::string result(path);
	bfree(path);

	if (create_if_missing && !result.empty()) {
		std::error_code ec;
		fs::create_directories(fs::u8path(result), ec);
		if (ec) {
			blog(LOG_WARNING,
			     "[overlay-for-gamer] Failed to create user skins directory '%s': %s",
			     result.c_str(), ec.message().c_str());
		}
	}

	return result;
}

std::vector<SkinSummary>
discover_skins(const std::vector<SkinType> &allowed_types)
{
	std::unordered_map<std::string, SkinSummary> skin_map;
	const std::string bundled_dir = get_bundled_skins_dir();
	const std::string user_dir = get_user_skins_dir(true);

	{
		std::lock_guard<std::mutex> lock(g_scan_mutex);
		std::unordered_set<std::string> seen_keys;
		// Scan bundled first, then user skins so user skins override
		// matching IDs.
		scan_skins_directory(bundled_dir, false, skin_map, seen_keys);
		scan_skins_directory(user_dir, true, skin_map, seen_keys);
		g_scan_cache.keep_only(seen_keys);
	}

	std::vector<SkinSummary> results;
	results.reserve(skin_map.size());

	for (auto &kv : skin_map) {
		const SkinSummary &s = kv.second;
		bool allowed = allowed_types.empty() || s.has_parse_error;
		if (!allowed) {
			allowed = std::find(allowed_types.begin(),
					    allowed_types.end(),
					    s.type) != allowed_types.end();
		}
		if (allowed) {
			results.push_back(std::move(kv.second));
		}
	}

	std::sort(results.begin(), results.end(),
		  [](const SkinSummary &a, const SkinSummary &b) {
			  return a.id < b.id;
		  });
	return results;
}

void clear_skin_scan_cache()
{
	std::lock_guard<std::mutex> lock(g_scan_mutex);
	g_scan_cache.clear();
}

std::vector<SkinThemeInfo> list_skin_themes(const std::string &skin_dir)
{
	std::vector<SkinThemeInfo> themes;
	if (skin_dir.empty()) {
		return themes;
	}

	std::error_code ec;
	const fs::path themes_dir = fs::u8path(skin_dir) / "themes";
	if (!fs::exists(themes_dir, ec) || !fs::is_directory(themes_dir, ec)) {
		return themes;
	}

	for (fs::directory_iterator it(themes_dir, ec), end; !ec && it != end;
	     it.increment(ec)) {
		const fs::directory_entry &entry = *it;
		std::error_code entry_ec;
		if (!entry.is_regular_file(entry_ec)) {
			continue;
		}
		const fs::path file_path = entry.path();
		if (to_lower_ascii(file_path.extension().u8string()) !=
		    ".json") {
			continue;
		}

		SkinThemeInfo info;
		info.id = file_path.stem().u8string();
		info.name = info.id;
		info.file_path = file_path.u8string();

		ObsDataGuard json(
			obs_data_create_from_json_file(info.file_path.c_str()));
		if (json.ptr) {
			info.name = get_string_field(json.ptr, "name",
						     info.id.c_str());
		} else {
			blog(LOG_WARNING,
			     "[overlay-for-gamer] Failed to parse theme file: %s",
			     info.file_path.c_str());
		}

		themes.push_back(std::move(info));
	}

	std::sort(themes.begin(), themes.end(),
		  [](const SkinThemeInfo &a, const SkinThemeInfo &b) {
			  const bool a_def = (a.id == kDefaultThemeId);
			  const bool b_def = (b.id == kDefaultThemeId);
			  if (a_def != b_def) {
				  return a_def;
			  }
			  return a.id < b.id;
		  });

	return themes;
}

bool load_skin_layout(const std::string &skin_dir, SkinLayout &out_layout,
		      std::string &out_error)
{
	out_layout = SkinLayout{};
	out_error.clear();

	if (skin_dir.empty()) {
		out_error = "Skin directory path is empty";
		return false;
	}

	std::error_code ec;
	const fs::path dir_path = fs::u8path(skin_dir);
	const fs::path layout_path = dir_path / "layout.json";
	if (!fs::exists(layout_path, ec) ||
	    !fs::is_regular_file(layout_path, ec)) {
		out_error = "layout.json not found in " + skin_dir;
		return false;
	}

	const std::string layout_utf8 = layout_path.u8string();
	ObsDataGuard json(obs_data_create_from_json_file(layout_utf8.c_str()));
	if (!json.ptr) {
		out_error = "Invalid JSON in layout.json (" + layout_utf8 + ")";
		return false;
	}

	const std::string folder_name = dir_path.filename().u8string();
	out_layout.dir_path = skin_dir;
	out_layout.id =
		get_string_field(json.ptr, "id", folder_name.c_str());
	out_layout.name =
		get_string_field(json.ptr, "name", out_layout.id.c_str());
	out_layout.type =
		parse_skin_type(obs_data_get_string(json.ptr, "type"));
	out_layout.font = get_string_field(json.ptr, "font");

	if (!get_int_in_range(json.ptr, "width", 1, kMaxSkinPixels, "",
			      out_layout.width, out_error) ||
	    !get_int_in_range(json.ptr, "height", 1, kMaxSkinPixels, "",
			      out_layout.height, out_error)) {
		return false;
	}

	ObsDataArrayGuard elements(obs_data_get_array(json.ptr, "elements"));
	if (!elements.ptr || obs_data_array_count(elements.ptr) == 0) {
		out_error = "layout.json must contain a non-empty 'elements' array";
		return false;
	}
	{
		const size_t count = obs_data_array_count(elements.ptr);
		out_layout.elements.reserve(count);

		for (size_t i = 0; i < count; ++i) {
			ObsDataGuard item(
				obs_data_array_item(elements.ptr, i));
			if (!item.ptr) {
				continue;
			}

			const char *kind_str =
				obs_data_get_string(item.ptr, "kind");
			ElementKind kind = ElementKind::Image;
			if (!parse_element_kind(kind_str, kind)) {
				blog(LOG_WARNING,
				     "[overlay-for-gamer] Unknown element kind '%s' at index %zu in %s",
				     kind_str ? kind_str : "", i,
				     layout_utf8.c_str());
				continue;
			}

			SkinElement elem;
			elem.kind = kind;
			const std::string where =
				"elements[" + std::to_string(i) + "].";
			if (!get_int_in_range(item.ptr, "x", -kMaxSkinPixels,
					      kMaxSkinPixels, where, elem.x,
					      out_error) ||
			    !get_int_in_range(item.ptr, "y", -kMaxSkinPixels,
					      kMaxSkinPixels, where, elem.y,
					      out_error) ||
			    !get_int_in_range(item.ptr, "w", 0, kMaxSkinPixels,
					      where, elem.w, out_error) ||
			    !get_int_in_range(item.ptr, "h", 0, kMaxSkinPixels,
					      where, elem.h, out_error) ||
			    !get_int_in_range(item.ptr, "travel",
					      -kMaxSkinPixels, kMaxSkinPixels,
					      where, elem.travel, out_error)) {
				return false;
			}
			elem.src = get_string_field(item.ptr, "src");
			elem.input = get_string_field(item.ptr, "input");
			elem.normal = get_string_field(item.ptr, "normal");
			elem.pressed = get_string_field(item.ptr, "pressed");
			if (elem.pressed.empty()) {
				elem.pressed =
					get_string_field(item.ptr, "active");
			}
			elem.fill = get_string_field(item.ptr, "fill");
			elem.tail = get_string_field(item.ptr, "tail");
			elem.direction = parse_trigger_direction(
				obs_data_get_string(item.ptr, "direction"));
			elem.press_input =
				get_string_field(item.ptr, "pressInput");
			if (obs_data_has_user_value(item.ptr, "flashMs")) {
				elem.flash_ms = static_cast<int>(std::clamp<long long>(
					obs_data_get_int(item.ptr, "flashMs"), 0,
					kMaxFlashMs));
			}

			ObsDataGuard label_obj(
				obs_data_get_obj(item.ptr, "label"));
			if (label_obj.ptr) {
				elem.label.text = get_string_field(
					label_obj.ptr, "text");
				if (!elem.label.text.empty()) {
					elem.label.enabled = true;
					if (!check_label_length(
						    elem.label.text,
						    where + "label.text",
						    out_error)) {
						return false;
					}
					const long long sz = obs_data_get_int(
						label_obj.ptr, "size");
					if (sz > kMaxLabelSize) {
						out_error =
							"layout.json: " + where +
							"label.size must be at most " +
							std::to_string(
								kMaxLabelSize) +
							" (got " +
							std::to_string(sz) + ")";
						return false;
					}
					elem.label.size =
						(sz > 0) ? static_cast<int>(sz)
							 : 16;
					elem.label.color = get_string_field(
						label_obj.ptr, "color",
						"#ffffff");
					elem.label.pressed_color =
						get_string_field(
							label_obj.ptr,
							"pressedColor",
							elem.label.color
								.c_str());
				}
			}

			out_layout.elements.push_back(std::move(elem));
		}
	}

	return true;
}

bool load_history_skin_layout(const std::string &skin_dir,
			      HistorySkinLayout &out_layout,
			      std::string &out_error)
{
	out_layout = HistorySkinLayout{};
	out_error.clear();

	if (skin_dir.empty()) {
		out_error = "Skin directory path is empty";
		return false;
	}

	std::error_code ec;
	const fs::path dir_path = fs::u8path(skin_dir);
	const fs::path layout_path = dir_path / "layout.json";
	if (!fs::exists(layout_path, ec) ||
	    !fs::is_regular_file(layout_path, ec)) {
		out_error = "layout.json not found in " + skin_dir;
		return false;
	}

	const std::string layout_utf8 = layout_path.u8string();
	ObsDataGuard json(obs_data_create_from_json_file(layout_utf8.c_str()));
	if (!json.ptr) {
		out_error = "Invalid JSON in layout.json (" + layout_utf8 + ")";
		return false;
	}

	const std::string folder_name = dir_path.filename().u8string();
	out_layout.dir_path = skin_dir;
	out_layout.id = get_string_field(json.ptr, "id", folder_name.c_str());
	out_layout.name =
		get_string_field(json.ptr, "name", out_layout.id.c_str());
	out_layout.type =
		parse_skin_type(obs_data_get_string(json.ptr, "type"));
	out_layout.font = get_string_field(json.ptr, "font");

	if (out_layout.type != SkinType::History) {
		out_error = "layout.json type must be 'history'";
		return false;
	}

	// Parse "row" object.
	ObsDataGuard row_obj(obs_data_get_obj(json.ptr, "row"));
	if (!row_obj.ptr) {
		out_error = "layout.json is missing 'row' object";
		return false;
	}
	out_layout.row.background =
		get_string_field(row_obj.ptr, "background");
	if (!get_int_in_range(row_obj.ptr, "height", 1, kMaxSkinPixels,
			      "row.", out_layout.row.height, out_error) ||
	    !get_int_in_range(row_obj.ptr, "maxWidth", 1, kMaxSkinPixels,
			      "row.", out_layout.row.max_width, out_error) ||
	    !get_int_in_range(row_obj.ptr, "gap", INT_MIN, kMaxSkinPixels,
			      "row.", out_layout.row.gap, out_error) ||
	    !get_int_in_range(row_obj.ptr, "padding", INT_MIN,
			      kMaxSkinPixels, "row.", out_layout.row.padding,
			      out_error)) {
		return false;
	}
	// Negative gap / padding are treated as 0 (as before).
	out_layout.row.gap = std::max(0, out_layout.row.gap);
	out_layout.row.padding = std::max(0, out_layout.row.padding);

	// Parse "arrow" object.
	ObsDataGuard arrow_obj(obs_data_get_obj(json.ptr, "arrow"));
	if (!arrow_obj.ptr) {
		out_error = "layout.json is missing 'arrow' object";
		return false;
	}
	out_layout.arrow.src = get_string_field(arrow_obj.ptr, "src");
	if (out_layout.arrow.src.empty()) {
		out_error = "layout.json 'arrow' must specify non-empty src";
		return false;
	}
	if (!get_int_in_range(arrow_obj.ptr, "size", 1, kMaxSkinPixels,
			      "arrow.", out_layout.arrow.size, out_error)) {
		return false;
	}

	// Parse "badge" object.
	ObsDataGuard badge_obj(obs_data_get_obj(json.ptr, "badge"));
	if (!badge_obj.ptr) {
		out_error = "layout.json is missing 'badge' object";
		return false;
	}
	out_layout.badge.src = get_string_field(badge_obj.ptr, "src");
	out_layout.badge.text_color =
		get_string_field(badge_obj.ptr, "textColor", "#ffffff");
	if (out_layout.badge.src.empty()) {
		out_error = "layout.json 'badge' must specify non-empty src";
		return false;
	}
	int text_sz = 0;
	if (!get_int_in_range(badge_obj.ptr, "width", 1, kMaxSkinPixels,
			      "badge.", out_layout.badge.width, out_error) ||
	    !get_int_in_range(badge_obj.ptr, "height", 1, kMaxSkinPixels,
			      "badge.", out_layout.badge.height, out_error) ||
	    !get_int_in_range(badge_obj.ptr, "gap", INT_MIN, kMaxSkinPixels,
			      "badge.", out_layout.badge.gap, out_error) ||
	    !get_int_in_range(badge_obj.ptr, "textSize", INT_MIN,
			      kMaxLabelSize, "badge.", text_sz, out_error)) {
		return false;
	}
	out_layout.badge.gap = std::max(0, out_layout.badge.gap);
	out_layout.badge.text_size = (text_sz > 0) ? text_sz : 18;

	// Parse optional "badge.actions" object for per-action icon / size / label overrides.
	ObsDataGuard actions_obj(obs_data_get_obj(badge_obj.ptr, "actions"));
	if (actions_obj.ptr) {
		for (obs_data_item_t *item = obs_data_first(actions_obj.ptr);
		     item != nullptr; obs_data_item_next(&item)) {
			const char *key = obs_data_item_get_name(item);
			if (!key ||
			    obs_data_item_gettype(item) != OBS_DATA_OBJECT) {
				continue;
			}
			ObsDataGuard act_obj(obs_data_item_get_obj(item));
			if (!act_obj.ptr) {
				continue;
			}

			const std::string where =
				std::string("badge.actions.") + key + ".";
			HistoryActionBadgeSpec spec;
			spec.src = get_string_field(act_obj.ptr, "src");
			spec.text_color =
				get_string_field(act_obj.ptr, "textColor");

			if (obs_data_has_user_value(act_obj.ptr, "width")) {
				if (!get_int_in_range(act_obj.ptr, "width", 1,
						      kMaxSkinPixels, where,
						      spec.width, out_error)) {
					return false;
				}
			}
			if (obs_data_has_user_value(act_obj.ptr, "height")) {
				if (!get_int_in_range(act_obj.ptr, "height", 1,
						      kMaxSkinPixels, where,
						      spec.height, out_error)) {
					return false;
				}
			}
			if (obs_data_has_user_value(act_obj.ptr, "textSize")) {
				if (!get_int_in_range(act_obj.ptr, "textSize",
						      1, kMaxLabelSize, where,
						      spec.text_size,
						      out_error)) {
					return false;
				}
			}
			if (obs_data_has_user_value(act_obj.ptr, "showLabel")) {
				spec.show_label = obs_data_get_bool(
					act_obj.ptr, "showLabel");
			}

			out_layout.badge.actions[key] = std::move(spec);
		}
	}

	// Parse optional "labelText" object.
	ObsDataGuard label_text_obj(obs_data_get_obj(json.ptr, "labelText"));
	if (label_text_obj.ptr) {
		for (obs_data_item_t *item = obs_data_first(label_text_obj.ptr);
		     item != nullptr; obs_data_item_next(&item)) {
			const char *key = obs_data_item_get_name(item);
			if (!key) {
				continue;
			}
			if (obs_data_item_gettype(item) == OBS_DATA_STRING) {
				const char *val =
					obs_data_item_get_string(item);
				if (val && val[0] != '\0') {
					if (!check_label_length(
						    val,
						    std::string("labelText.") +
							    key,
						    out_error)) {
						return false;
					}
					out_layout.label_text[key] = val;
				}
			}
		}
	}

	// Optional "frames" object (frame count digits, 0.6.0). Older plugin
	// versions do not read it, so it must stay optional.
	{
		ObsDataGuard frames_obj(obs_data_get_obj(json.ptr, "frames"));
		if (!parse_history_digit_style(
			    frames_obj.ptr, "frames.", out_layout.badge.text_size,
			    out_layout.badge.text_color, out_layout.frames.style,
			    out_error)) {
			return false;
		}
		out_layout.frames.width = 0;
		out_layout.frames.gap = out_layout.badge.gap;
		if (frames_obj.ptr) {
			if (obs_data_has_user_value(frames_obj.ptr, "width") &&
			    !get_int_in_range(frames_obj.ptr, "width", 0,
					      kMaxSkinPixels, "frames.",
					      out_layout.frames.width,
					      out_error)) {
				return false;
			}
			if (obs_data_has_user_value(frames_obj.ptr, "gap") &&
			    !get_int_in_range(frames_obj.ptr, "gap", 0,
					      kMaxSkinPixels, "frames.",
					      out_layout.frames.gap, out_error)) {
				return false;
			}
		}
	}

	// Optional "numpad" object (numpad-notation digits, 0.6.0). The
	// default size is 0.8 x arrow.size, kept within the label size limit.
	{
		const int numpad_default_size = std::clamp(
			static_cast<int>(std::lround(
				static_cast<double>(out_layout.arrow.size) * 0.8)),
			1, kMaxLabelSize);
		ObsDataGuard numpad_obj(obs_data_get_obj(json.ptr, "numpad"));
		if (!parse_history_digit_style(
			    numpad_obj.ptr, "numpad.", numpad_default_size,
			    out_layout.badge.text_color, out_layout.numpad.style,
			    out_error)) {
			return false;
		}
	}

	return true;
}

bool load_skin_theme(const std::string &skin_dir, const std::string &theme_id,
		     SkinTheme &out_theme, std::string &out_error)
{
	out_theme = SkinTheme{};
	out_error.clear();

	const auto themes = list_skin_themes(skin_dir);
	if (themes.empty()) {
		// No themes directory or no theme files: fall back to empty vars.
		out_theme.id = kDefaultThemeId;
		out_theme.name = kDefaultThemeId;
		return true;
	}

	const SkinThemeInfo *selected = nullptr;
	if (!theme_id.empty()) {
		for (const auto &t : themes) {
			if (t.id == theme_id) {
				selected = &t;
				break;
			}
		}
	}
	if (!selected) {
		for (const auto &t : themes) {
			if (t.id == kDefaultThemeId) {
				selected = &t;
				break;
			}
		}
	}
	if (!selected) {
		selected = &themes.front();
	}

	ObsDataGuard json(
		obs_data_create_from_json_file(selected->file_path.c_str()));
	if (!json.ptr) {
		out_error =
			"Invalid JSON in theme file (" + selected->file_path +
			")";
		return false;
	}

	out_theme.id = selected->id;
	out_theme.name =
		get_string_field(json.ptr, "name", selected->id.c_str());

	ObsDataGuard vars(obs_data_get_obj(json.ptr, "vars"));
	if (vars.ptr) {
		for (obs_data_item_t *item = obs_data_first(vars.ptr);
		     item != nullptr; obs_data_item_next(&item)) {
			const char *key = obs_data_item_get_name(item);
			if (!key) {
				continue;
			}
			if (obs_data_item_gettype(item) ==
			    OBS_DATA_STRING) {
				const char *val =
					obs_data_item_get_string(item);
				out_theme.vars[key] = val ? val : "";
			}
		}
	}

	return true;
}

std::string substitute_theme_vars(const std::string &input,
				  const SkinTheme &theme,
				  const std::string &context_label)
{
	std::string result;
	result.reserve(input.size());

	size_t pos = 0;
	while (pos < input.size()) {
		const size_t open = input.find("{{", pos);
		if (open == std::string::npos) {
			result.append(input, pos, input.size() - pos);
			break;
		}
		result.append(input, pos, open - pos);

		const size_t close = input.find("}}", open + 2);
		if (close == std::string::npos) {
			result.append(input, open, input.size() - open);
			break;
		}

		const std::string var_name =
			trim_ascii(input.substr(open + 2, close - (open + 2)));
		const auto it = theme.vars.find(var_name);
		if (it != theme.vars.end()) {
			result.append(it->second);
		} else {
			blog(LOG_WARNING,
			     "[overlay-for-gamer] Undefined theme variable '{{%s}}' in %s (using #ff00ff)",
			     var_name.c_str(), context_label.c_str());
			result.append("#ff00ff");
		}

		pos = close + 2;
	}

	return result;
}

bool resolve_path_in_skin(const std::string &skin_dir,
			  const std::string &rel_path, std::string &out_abs_path,
			  std::string &out_error)
{
	out_abs_path.clear();
	const fs::path rel = fs::u8path(rel_path);
	if (rel.empty() || rel.has_root_name() || rel.has_root_directory()) {
		out_error = "Path must be relative to the skin folder: " +
			    rel_path;
		return false;
	}

	std::error_code ec;
	const fs::path base = fs::weakly_canonical(fs::u8path(skin_dir), ec);
	if (ec) {
		out_error = "Could not resolve skin folder: " + skin_dir;
		return false;
	}
	const fs::path full = fs::weakly_canonical(base / rel, ec);
	if (ec) {
		out_error = "Could not resolve path: " + rel_path;
		return false;
	}
	const fs::path inside = full.lexically_relative(base);
	if (inside.empty() || *inside.begin() == "..") {
		out_error = "Path points outside the skin folder: " + rel_path;
		return false;
	}

	out_abs_path = full.u8string();
	return true;
}

ColorRGBA parse_hex_color(const std::string &color_str,
			  const std::string &context_label)
{
	const std::string s = trim_ascii(color_str);
	if (s.size() >= 4 && s[0] == '#') {
		const std::string hex = s.substr(1);
		if (hex.size() == 3 || hex.size() == 4) {
			const int r = hex_digit(hex[0]);
			const int g = hex_digit(hex[1]);
			const int b = hex_digit(hex[2]);
			const int a = (hex.size() == 4) ? hex_digit(hex[3])
							: 15;
			if (r >= 0 && g >= 0 && b >= 0 && a >= 0) {
				return ColorRGBA{
					static_cast<uint8_t>(r * 17),
					static_cast<uint8_t>(g * 17),
					static_cast<uint8_t>(b * 17),
					static_cast<uint8_t>(a * 17),
				};
			}
		} else if (hex.size() == 6 || hex.size() == 8) {
			const int r0 = hex_digit(hex[0]);
			const int r1 = hex_digit(hex[1]);
			const int g0 = hex_digit(hex[2]);
			const int g1 = hex_digit(hex[3]);
			const int b0 = hex_digit(hex[4]);
			const int b1 = hex_digit(hex[5]);
			const int a0 = (hex.size() == 8) ? hex_digit(hex[6])
							 : 15;
			const int a1 = (hex.size() == 8) ? hex_digit(hex[7])
							 : 15;
			if (r0 >= 0 && r1 >= 0 && g0 >= 0 && g1 >= 0 &&
			    b0 >= 0 && b1 >= 0 && a0 >= 0 && a1 >= 0) {
				return ColorRGBA{
					static_cast<uint8_t>((r0 << 4) | r1),
					static_cast<uint8_t>((g0 << 4) | g1),
					static_cast<uint8_t>((b0 << 4) | b1),
					static_cast<uint8_t>((a0 << 4) | a1),
				};
			}
		}
	}

	blog(LOG_WARNING,
	     "[overlay-for-gamer] Invalid color '%s' in %s (using #ff00ff)",
	     color_str.c_str(), context_label.c_str());
	return ColorRGBA{255, 0, 255, 255};
}

} // namespace ofg
