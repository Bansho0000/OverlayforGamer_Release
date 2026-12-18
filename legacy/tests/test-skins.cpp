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

#include "skin/skin-types.hpp"

#include <obs-data.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif

#define NANOSVG_IMPLEMENTATION
#include <nanosvg/nanosvg.h>

#if defined(_MSC_VER)
#pragma warning(pop)
#endif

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

int g_failures = 0;

void fail(const std::string &msg);

// Same upper limits as the plugin's skin loader (skin/skin-types.hpp).
void check_limit(long long value, long long min_value, long long max_value,
		 const std::string &what)
{
	if (value < min_value || value > max_value) {
		fail(what + " = " + std::to_string(value) + " is outside " +
		     std::to_string(min_value) + ".." +
		     std::to_string(max_value));
	}
}

void fail(const std::string &msg)
{
	std::cerr << "[FAIL] " << msg << "\n";
	++g_failures;
}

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

bool read_file_text(const fs::path &path, std::string &out_text)
{
	std::ifstream ifs(path, std::ios::binary);
	if (!ifs) {
		return false;
	}
	std::ostringstream oss;
	oss << ifs.rdbuf();
	out_text = oss.str();
	return true;
}

std::string get_str(obs_data_t *data, const char *key)
{
	const char *v = obs_data_get_string(data, key);
	return v ? std::string(v) : std::string();
}

bool is_valid_hex_color(const std::string &raw)
{
	const std::string s = trim_ascii(raw);
	if (s.empty() || s[0] != '#') {
		return false;
	}
	const size_t hex_len = s.size() - 1;
	if (hex_len != 3 && hex_len != 4 && hex_len != 6 && hex_len != 8) {
		return false;
	}
	for (size_t i = 1; i < s.size(); ++i) {
		if (!std::isxdigit(static_cast<unsigned char>(s[i]))) {
			return false;
		}
	}
	return true;
}

bool substitute_vars_strict(const std::string &input,
			    const std::unordered_map<std::string, std::string> &vars,
			    const std::string &context,
			    std::string &out_result)
{
	out_result.clear();
	out_result.reserve(input.size());
	bool ok = true;

	size_t pos = 0;
	while (pos < input.size()) {
		const size_t open = input.find("{{", pos);
		if (open == std::string::npos) {
			out_result.append(input, pos, input.size() - pos);
			break;
		}
		out_result.append(input, pos, open - pos);

		const size_t close = input.find("}}", open + 2);
		if (close == std::string::npos) {
			fail("Unclosed '{{' in " + context);
			ok = false;
			out_result.append(input, open, input.size() - open);
			break;
		}

		const std::string var_name =
			trim_ascii(input.substr(open + 2, close - (open + 2)));
		const auto it = vars.find(var_name);
		if (it == vars.end()) {
			fail("Undefined theme variable '{{" + var_name +
			     "}}' in " + context);
			ok = false;
		} else {
			out_result.append(it->second);
		}

		pos = close + 2;
	}

	if (out_result.find("{{") != std::string::npos ||
	    out_result.find("}}") != std::string::npos) {
		fail("Unresolved template braces remain in " + context);
		ok = false;
	}

	return ok;
}

void check_svg_forbidden_tags(const std::string &svg_text,
			      const std::string &context)
{
	const std::string lower = to_lower_ascii(svg_text);
	static constexpr const char *kForbidden[] = {
		"<text", "<filter", "<clippath", "<mask", "<style", "<image",
	};
	for (const char *tag : kForbidden) {
		if (lower.find(tag) != std::string::npos) {
			fail(std::string("Forbidden SVG tag '") + tag +
			     "' found in " + context);
		}
	}
}

struct ThemeData {
	std::string id;
	std::string name;
	std::unordered_map<std::string, std::string> vars;
};

void validate_svg_for_themes(const fs::path &svg_path,
			     const std::vector<ThemeData> &themes,
			     const std::string &skin_id)
{
	std::error_code ec;
	if (!fs::exists(svg_path, ec) || !fs::is_regular_file(svg_path, ec)) {
		fail("Missing referenced asset in skin '" + skin_id + "': " +
		     svg_path.u8string());
		return;
	}

	const std::string ext = to_lower_ascii(svg_path.extension().u8string());
	if (ext != ".svg") {
		return;
	}

	std::string raw_svg;
	if (!read_file_text(svg_path, raw_svg)) {
		fail("Failed to read SVG file: " + svg_path.u8string());
		return;
	}

	check_svg_forbidden_tags(raw_svg, svg_path.u8string());

	for (const auto &theme : themes) {
		const std::string ctx =
			svg_path.u8string() + " [theme=" + theme.id + "]";
		std::string substituted;
		if (!substitute_vars_strict(raw_svg, theme.vars, ctx,
					    substituted)) {
			continue;
		}

		std::vector<char> mutable_svg(substituted.begin(),
					      substituted.end());
		mutable_svg.push_back('\0');

		NSVGimage *img = nsvgParse(mutable_svg.data(), "px", 96.0f);
		if (!img) {
			fail("nanosvg failed to parse " + ctx);
			continue;
		}
		if (!(img->width > 0.0f) || !(img->height > 0.0f)) {
			fail("nanosvg parsed non-positive dimensions (" +
			     std::to_string(img->width) + "x" +
			     std::to_string(img->height) + ") in " + ctx);
		}
		if (!img->shapes) {
			fail("nanosvg parsed 0 shapes in " + ctx);
		}
		nsvgDelete(img);
	}
}

void validate_skin_dir(const fs::path &skin_dir, bool require_light_theme)
{
	const std::string folder_name = skin_dir.filename().u8string();
	const fs::path layout_path = skin_dir / "layout.json";
	const fs::path license_path = skin_dir / "LICENSE.txt";

	std::error_code ec;
	if (!fs::exists(license_path, ec) ||
	    !fs::is_regular_file(license_path, ec)) {
		fail("Missing LICENSE.txt in skin '" + folder_name + "'");
	}

	if (!fs::exists(layout_path, ec) ||
	    !fs::is_regular_file(layout_path, ec)) {
		fail("Missing layout.json in skin '" + folder_name + "'");
		return;
	}

	ObsDataGuard layout_json(
		obs_data_create_from_json_file(layout_path.u8string().c_str()));
	if (!layout_json.ptr) {
		fail("Failed to parse layout.json in skin '" + folder_name +
		     "'");
		return;
	}

	const std::string id = get_str(layout_json.ptr, "id");
	const std::string name = get_str(layout_json.ptr, "name");
	const std::string type =
		to_lower_ascii(get_str(layout_json.ptr, "type"));
	const long long width = obs_data_get_int(layout_json.ptr, "width");
	const long long height = obs_data_get_int(layout_json.ptr, "height");

	if (id.empty()) {
		fail("Empty 'id' in " + layout_path.u8string());
	} else if (id != folder_name) {
		fail("Skin 'id' ('" + id + "') does not match folder name ('" +
		     folder_name + "')");
	}
	if (name.empty()) {
		fail("Empty 'name' in " + layout_path.u8string());
	}
	if (type != "keyboard" && type != "gamepad" && type != "history") {
		fail("Invalid 'type' ('" + type + "') in " +
		     layout_path.u8string());
	}

	// Load themes first so we can verify SVG variable substitutions and label colors.
	const fs::path themes_dir = skin_dir / "themes";
	std::vector<ThemeData> themes;
	std::set<std::string> theme_ids;
	if (!fs::exists(themes_dir, ec) || !fs::is_directory(themes_dir, ec)) {
		fail("Missing themes/ directory in skin '" + folder_name + "'");
	} else {
		for (const auto &entry : fs::directory_iterator(themes_dir, ec)) {
			if (!entry.is_regular_file(ec)) {
				continue;
			}
			const fs::path p = entry.path();
			if (to_lower_ascii(p.extension().u8string()) !=
			    ".json") {
				continue;
			}
			ObsDataGuard tjson(obs_data_create_from_json_file(
				p.u8string().c_str()));
			if (!tjson.ptr) {
				fail("Failed to parse theme JSON: " +
				     p.u8string());
				continue;
			}

			ThemeData td;
			td.id = p.stem().u8string();
			td.name = get_str(tjson.ptr, "name");
			if (td.name.empty()) {
				fail("Empty theme 'name' in " + p.u8string());
			}

			ObsDataGuard vars(obs_data_get_obj(tjson.ptr, "vars"));
			if (!vars.ptr) {
				fail("Missing 'vars' object in " +
				     p.u8string());
			} else {
				for (obs_data_item_t *item =
					     obs_data_first(vars.ptr);
				     item != nullptr;
				     obs_data_item_next(&item)) {
					const char *k =
						obs_data_item_get_name(item);
					if (!k) {
						continue;
					}
					if (obs_data_item_gettype(item) ==
					    OBS_DATA_STRING) {
						const char *v =
							obs_data_item_get_string(
								item);
						td.vars[k] = v ? v : "";
					}
				}
			}

			if (td.vars.empty()) {
				fail("Empty 'vars' map in " + p.u8string());
			}

			theme_ids.insert(td.id);
			themes.push_back(std::move(td));
		}
	}

	if (theme_ids.count("default") == 0) {
		fail("Skin '" + folder_name +
		     "' is missing required theme 'default'");
	}
	if (require_light_theme && theme_ids.count("light") == 0) {
		fail("Skin '" + folder_name +
		     "' is missing required theme 'light'");
	}

	if (type == "history") {
		ObsDataGuard row_obj(obs_data_get_obj(layout_json.ptr, "row"));
		if (!row_obj.ptr) {
			fail("Missing 'row' object in history skin '" +
			     folder_name + "'");
			return;
		}
		const long long row_h = obs_data_get_int(row_obj.ptr, "height");
		const long long row_max_w =
			obs_data_get_int(row_obj.ptr, "maxWidth");
		const long long row_gap = obs_data_get_int(row_obj.ptr, "gap");
		const long long row_pad =
			obs_data_get_int(row_obj.ptr, "padding");
		const std::string row_bg = get_str(row_obj.ptr, "background");
		check_limit(row_h, 1, ofg::kMaxSkinPixels,
			    folder_name + " row.height");
		check_limit(row_max_w, 1, ofg::kMaxSkinPixels,
			    folder_name + " row.maxWidth");
		check_limit(row_gap, 0, ofg::kMaxSkinPixels,
			    folder_name + " row.gap");
		check_limit(row_pad, 0, ofg::kMaxSkinPixels,
			    folder_name + " row.padding");
		if (row_h <= 0 || row_max_w <= 0 || row_gap < 0 ||
		    row_pad < 0) {
			fail("Invalid 'row' metrics in history skin '" +
			     folder_name + "'");
		}
		if (!row_bg.empty()) {
			validate_svg_for_themes(skin_dir / fs::u8path(row_bg),
						themes, folder_name);
		}

		ObsDataGuard arrow_obj(
			obs_data_get_obj(layout_json.ptr, "arrow"));
		if (!arrow_obj.ptr) {
			fail("Missing 'arrow' object in history skin '" +
			     folder_name + "'");
			return;
		}
		const std::string arrow_src = get_str(arrow_obj.ptr, "src");
		const long long arrow_size =
			obs_data_get_int(arrow_obj.ptr, "size");
		check_limit(arrow_size, 1, ofg::kMaxSkinPixels,
			    folder_name + " arrow.size");
		if (arrow_src.empty() || arrow_size <= 0) {
			fail("Invalid 'arrow' spec in history skin '" +
			     folder_name + "'");
		} else {
			validate_svg_for_themes(
				skin_dir / fs::u8path(arrow_src), themes,
				folder_name);
		}

		ObsDataGuard badge_obj(
			obs_data_get_obj(layout_json.ptr, "badge"));
		if (!badge_obj.ptr) {
			fail("Missing 'badge' object in history skin '" +
			     folder_name + "'");
			return;
		}
		const std::string badge_src = get_str(badge_obj.ptr, "src");
		const long long badge_w =
			obs_data_get_int(badge_obj.ptr, "width");
		const long long badge_h =
			obs_data_get_int(badge_obj.ptr, "height");
		const long long badge_gap =
			obs_data_get_int(badge_obj.ptr, "gap");
		const long long badge_text_sz =
			obs_data_get_int(badge_obj.ptr, "textSize");
		const std::string badge_text_color =
			get_str(badge_obj.ptr, "textColor");
		check_limit(badge_w, 1, ofg::kMaxSkinPixels,
			    folder_name + " badge.width");
		check_limit(badge_h, 1, ofg::kMaxSkinPixels,
			    folder_name + " badge.height");
		check_limit(badge_gap, 0, ofg::kMaxSkinPixels,
			    folder_name + " badge.gap");
		check_limit(badge_text_sz, 1, ofg::kMaxLabelSize,
			    folder_name + " badge.textSize");
		if (badge_src.empty() || badge_w <= 0 || badge_h <= 0 ||
		    badge_gap < 0 || badge_text_sz <= 0) {
			fail("Invalid 'badge' spec in history skin '" +
			     folder_name + "'");
		}

		static constexpr const char *kActionKeys[] = {
			"LP", "MP",   "HP", "LK", "MK", "HK",   "L",
			"M",  "H",    "SP", "AUTO", "DP", "DI", "THROW",
		};

		// Parse optional badge.actions per-action overrides.
		struct ActionOverride {
			std::string src;
			std::string text_color;
		};
		std::unordered_map<std::string, ActionOverride> action_overrides;
		ObsDataGuard actions_obj(
			obs_data_get_obj(badge_obj.ptr, "actions"));
		if (actions_obj.ptr) {
			for (obs_data_item_t *item =
				     obs_data_first(actions_obj.ptr);
			     item != nullptr; obs_data_item_next(&item)) {
				const char *key = obs_data_item_get_name(item);
				if (!key ||
				    obs_data_item_gettype(item) !=
					    OBS_DATA_OBJECT) {
					continue;
				}
				ObsDataGuard act_obj(
					obs_data_item_get_obj(item));
				if (!act_obj.ptr) {
					continue;
				}
				const std::string ctx =
					folder_name + " badge.actions." + key;
				if (obs_data_has_user_value(act_obj.ptr,
							    "width")) {
					check_limit(
						obs_data_get_int(act_obj.ptr,
								 "width"),
						1, ofg::kMaxSkinPixels,
						ctx + ".width");
				}
				if (obs_data_has_user_value(act_obj.ptr,
							    "height")) {
					check_limit(
						obs_data_get_int(act_obj.ptr,
								 "height"),
						1, ofg::kMaxSkinPixels,
						ctx + ".height");
				}
				if (obs_data_has_user_value(act_obj.ptr,
							    "textSize")) {
					check_limit(
						obs_data_get_int(act_obj.ptr,
								 "textSize"),
						1, ofg::kMaxLabelSize,
						ctx + ".textSize");
				}
				ActionOverride ov;
				ov.src = get_str(act_obj.ptr, "src");
				ov.text_color =
					get_str(act_obj.ptr, "textColor");
				action_overrides[key] = std::move(ov);
			}
		}

		// Validate badge textColor, action-specific color vars, and SVG variants per src.
		std::unordered_map<std::string, std::vector<ThemeData>>
			svg_theme_variants;
		size_t total_badge_variants = 0;

		for (const auto &theme : themes) {
			if (!badge_text_color.empty()) {
				const std::string ctx =
					folder_name +
					" badge.textColor [theme=" + theme.id +
					"]";
				std::string resolved;
				if (substitute_vars_strict(badge_text_color,
							   theme.vars, ctx,
							   resolved) &&
				    !is_valid_hex_color(resolved)) {
					fail("Invalid badge textColor '" +
					     resolved + "' in " + ctx);
				}
			}

			// Base theme (using fallback 'badge' var) for default badge.src.
			if (!badge_src.empty()) {
				svg_theme_variants[badge_src].push_back(theme);
				++total_badge_variants;
			}

			// Action-specific themes (overriding badge / badgeIcon / badgeBorder when present).
			for (const char *action_key : kActionKeys) {
				ThemeData action_theme = theme;
				action_theme.id =
					theme.id + ":" + action_key;

				auto apply_var_override =
					[&](const char *base_key,
					    const std::string &var_key) {
						const auto it = theme.vars.find(
							var_key);
						if (it == theme.vars.end()) {
							return;
						}
						if (!is_valid_hex_color(
							    it->second)) {
							fail("Invalid color '" +
							     it->second +
							     "' for '" +
							     var_key +
							     "' in skin '" +
							     folder_name +
							     "' [theme=" +
							     theme.id + "]");
						}
						action_theme.vars[base_key] =
							it->second;
					};

				apply_var_override(
					"badge",
					std::string("badge_") + action_key);
				apply_var_override(
					"badgeIcon",
					std::string("badgeIcon_") + action_key);
				apply_var_override(
					"badgeBorder",
					std::string("badgeBorder_") +
						action_key);

				std::string target_src = badge_src;
				const auto ov_it =
					action_overrides.find(action_key);
				if (ov_it != action_overrides.end()) {
					if (!ov_it->second.src.empty()) {
						target_src = ov_it->second.src;
					}
					if (!ov_it->second.text_color.empty()) {
						const std::string ctx =
							folder_name +
							" badge.actions." +
							action_key +
							".textColor [theme=" +
							theme.id + "]";
						std::string resolved;
						if (substitute_vars_strict(
							    ov_it->second
								    .text_color,
							    action_theme.vars,
							    ctx, resolved) &&
						    !is_valid_hex_color(
							    resolved)) {
							fail("Invalid badge action textColor '" +
							     resolved +
							     "' in " + ctx);
						}
					}
				}

				if (!target_src.empty()) {
					svg_theme_variants[target_src].push_back(
						std::move(action_theme));
					++total_badge_variants;
				}
			}
		}

		for (const auto &kv : svg_theme_variants) {
			validate_svg_for_themes(skin_dir / fs::u8path(kv.first),
						kv.second, folder_name);
		}

		// Optional "frames" / "numpad" digit styles (0.6.0): value
		// ranges and colors that resolve in every theme.
		for (const char *digit_key : {"frames", "numpad"}) {
			ObsDataGuard digit_obj(
				obs_data_get_obj(layout_json.ptr, digit_key));
			if (!digit_obj.ptr) {
				continue;
			}
			const std::string ctx = folder_name + " " + digit_key;
			auto check_optional_int = [&](const char *key,
						      long long min_value,
						      long long max_value) {
				if (obs_data_has_user_value(digit_obj.ptr, key)) {
					check_limit(obs_data_get_int(
							    digit_obj.ptr, key),
						    min_value, max_value,
						    ctx + "." + key);
				}
			};
			check_optional_int("textSize", 1, ofg::kMaxLabelSize);
			check_optional_int("outlineWidth", 0,
					   ofg::kMaxOutlineWidth);
			if (std::string(digit_key) == "frames") {
				check_optional_int("width", 0,
						   ofg::kMaxSkinPixels);
				check_optional_int("gap", 0, ofg::kMaxSkinPixels);
			}
			for (const char *color_key :
			     {"textColor", "outlineColor"}) {
				const std::string color =
					get_str(digit_obj.ptr, color_key);
				if (color.empty()) {
					continue;
				}
				for (const auto &theme : themes) {
					const std::string color_ctx =
						ctx + "." + color_key +
						" [theme=" + theme.id + "]";
					std::string resolved;
					if (substitute_vars_strict(
						    color, theme.vars, color_ctx,
						    resolved) &&
					    !is_valid_hex_color(resolved)) {
						fail("Invalid color '" + resolved +
						     "' in " + color_ctx);
					}
				}
			}
		}

		std::cout << "[PASS] History skin '" << folder_name << "' ("
			  << themes.size() << " themes, "
			  << total_badge_variants << " badge variants)\n";
		return;
	}

	if (width <= 0 || height <= 0) {
		fail("Non-positive width/height in " + layout_path.u8string());
	}
	check_limit(width, 1, ofg::kMaxSkinPixels, folder_name + " width");
	check_limit(height, 1, ofg::kMaxSkinPixels, folder_name + " height");

	ObsDataArrayGuard elements(
		obs_data_get_array(layout_json.ptr, "elements"));
	if (!elements.ptr || obs_data_array_count(elements.ptr) == 0) {
		fail("Missing or empty 'elements' array in " +
		     layout_path.u8string());
		return;
	}

	std::set<std::string> checked_assets;
	auto check_asset = [&](const std::string &rel) {
		if (rel.empty()) {
			return;
		}
		if (checked_assets.insert(rel).second) {
			validate_svg_for_themes(skin_dir / fs::u8path(rel),
						themes, folder_name);
		}
	};

	const size_t count = obs_data_array_count(elements.ptr);
	for (size_t i = 0; i < count; ++i) {
		ObsDataGuard item(obs_data_array_item(elements.ptr, i));
		if (!item.ptr) {
			fail("Null element at index " + std::to_string(i) +
			     " in " + folder_name);
			continue;
		}

		const std::string kind =
			to_lower_ascii(get_str(item.ptr, "kind"));
		const long long w = obs_data_get_int(item.ptr, "w");
		const long long h = obs_data_get_int(item.ptr, "h");
		if (w <= 0 || h <= 0) {
			fail("Element " + std::to_string(i) + " in '" +
			     folder_name + "' has non-positive w/h");
		}
		const std::string elem_ctx =
			folder_name + " elements[" + std::to_string(i) + "]";
		check_limit(w, 0, ofg::kMaxSkinPixels, elem_ctx + ".w");
		check_limit(h, 0, ofg::kMaxSkinPixels, elem_ctx + ".h");
		check_limit(obs_data_get_int(item.ptr, "x"), -ofg::kMaxSkinPixels,
			    ofg::kMaxSkinPixels, elem_ctx + ".x");
		check_limit(obs_data_get_int(item.ptr, "y"), -ofg::kMaxSkinPixels,
			    ofg::kMaxSkinPixels, elem_ctx + ".y");
		check_limit(obs_data_get_int(item.ptr, "travel"),
			    -ofg::kMaxSkinPixels, ofg::kMaxSkinPixels,
			    elem_ctx + ".travel");

		const std::string src = get_str(item.ptr, "src");
		const std::string input = get_str(item.ptr, "input");
		const std::string normal = get_str(item.ptr, "normal");
		const std::string pressed = get_str(item.ptr, "pressed");
		const std::string active = get_str(item.ptr, "active");
		const std::string fill = get_str(item.ptr, "fill");
		const std::string tail = get_str(item.ptr, "tail");

		if (kind == "image") {
			if (src.empty()) {
				fail("Image element " + std::to_string(i) +
				     " in '" + folder_name + "' missing 'src'");
			}
			check_asset(src);
		} else if (kind == "button") {
			if (input.empty() || normal.empty() ||
			    pressed.empty()) {
				fail("Button element " + std::to_string(i) +
				     " in '" + folder_name +
				     "' missing input/normal/pressed");
			}
			check_asset(normal);
			check_asset(pressed);
		} else if (kind == "stick") {
			const long long travel =
				obs_data_get_int(item.ptr, "travel");
			if (input.empty() || normal.empty() ||
			    pressed.empty() || travel <= 0) {
				fail("Stick element " + std::to_string(i) +
				     " in '" + folder_name +
				     "' missing input/normal/pressed/travel");
			}
			check_asset(normal);
			check_asset(pressed);
		} else if (kind == "trigger") {
			if (input.empty() || normal.empty() || fill.empty()) {
				fail("Trigger element " + std::to_string(i) +
				     " in '" + folder_name +
				     "' missing input/normal/fill");
			}
			check_asset(normal);
			check_asset(fill);
		} else if (kind == "mouse_move") {
			const long long travel =
				obs_data_get_int(item.ptr, "travel");
			if (normal.empty() || travel <= 0) {
				fail("MouseMove element " + std::to_string(i) +
				     " in '" + folder_name +
				     "' missing normal/travel");
			}
			check_asset(normal);
			if (!pressed.empty()) {
				check_asset(pressed);
			}
			if (!active.empty()) {
				check_asset(active);
			}
			if (!tail.empty()) {
				check_asset(tail);
			}
		} else {
			fail("Unknown element kind '" + kind + "' at index " +
			     std::to_string(i) + " in '" + folder_name + "'");
		}

		ObsDataGuard label(obs_data_get_obj(item.ptr, "label"));
		if (label.ptr) {
			const std::string text = get_str(label.ptr, "text");
			const std::string color = get_str(label.ptr, "color");
			const std::string pressed_color =
				get_str(label.ptr, "pressedColor");
			check_limit(obs_data_get_int(label.ptr, "size"), 0,
				    ofg::kMaxLabelSize,
				    elem_ctx + ".label.size");
			if (!text.empty()) {
				for (const auto &theme : themes) {
					const std::string ctx =
						folder_name + " element " +
						std::to_string(i) +
						" label [theme=" + theme.id +
						"]";
					if (!color.empty()) {
						std::string resolved;
						if (substitute_vars_strict(
							    color, theme.vars,
							    ctx + ".color",
							    resolved) &&
						    !is_valid_hex_color(
							    resolved)) {
							fail("Invalid color '" +
							     resolved +
							     "' in " + ctx);
						}
					}
					if (!pressed_color.empty()) {
						std::string resolved;
						if (substitute_vars_strict(
							    pressed_color,
							    theme.vars,
							    ctx + ".pressedColor",
							    resolved) &&
						    !is_valid_hex_color(
							    resolved)) {
							fail("Invalid pressedColor '" +
							     resolved +
							     "' in " + ctx);
						}
					}
				}
			}
		}
	}

	std::cout << "[PASS] Skin '" << folder_name << "' (" << count
		  << " elements, " << themes.size() << " themes, "
		  << checked_assets.size() << " assets)\n";
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::cerr << "Usage:\n"
			  << "  test-skins <bundled-skins-dir>\n"
			  << "  test-skins --skin <skin-dir> [<skin-dir2> ...]\n";
		return 1;
	}

	std::error_code ec;
	if (std::string(argv[1]) == "--skin") {
		if (argc < 3) {
			std::cerr
				<< "Usage: test-skins --skin <skin-dir> [<skin-dir2> ...]\n";
			return 1;
		}
		int checked_count = 0;
		for (int i = 2; i < argc; ++i) {
			const fs::path skin_dir = fs::u8path(argv[i]);
			if (!fs::exists(skin_dir, ec) ||
			    !fs::is_directory(skin_dir, ec)) {
				fail("Skin directory not found: " +
				     skin_dir.u8string());
				continue;
			}
			validate_skin_dir(skin_dir, false);
			++checked_count;
		}

		if (g_failures > 0) {
			std::cerr << "Skin validation failed with "
				  << g_failures << " error(s).\n";
			return 1;
		}

		std::cout << "All " << checked_count
			  << " skin(s) validated successfully.\n";
		return 0;
	}

	const fs::path skins_root = fs::u8path(argv[1]);
	if (!fs::exists(skins_root, ec) || !fs::is_directory(skins_root, ec)) {
		std::cerr << "[FAIL] Skins directory not found: "
			  << skins_root.u8string() << "\n";
		return 1;
	}

	std::set<std::string> found_skins;
	for (const auto &entry : fs::directory_iterator(skins_root, ec)) {
		if (!entry.is_directory(ec)) {
			continue;
		}
		const std::string name = entry.path().filename().u8string();
		found_skins.insert(name);
		validate_skin_dir(entry.path(), true);
	}

	static constexpr const char *kRequiredSkins[] = {
		"ow-wasd",
		"xbox-basic",
		"ps-basic",
		"history-basic",
	};
	for (const char *req : kRequiredSkins) {
		if (found_skins.count(req) == 0) {
			fail(std::string("Required bundled skin missing: ") +
			     req);
		}
	}

	if (found_skins.count("test-keyboard") != 0) {
		fail("Development skin 'test-keyboard' must not remain in data/skins/");
	}

	if (g_failures > 0) {
		std::cerr << "Skin validation failed with " << g_failures
			  << " error(s).\n";
		return 1;
	}

	std::cout << "All " << found_skins.size()
		  << " bundled skin(s) validated successfully.\n";
	return 0;
}
