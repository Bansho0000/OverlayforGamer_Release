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

#include "sources/custom-layout-data.hpp"

#include <obs-module.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <atomic>
#include <cstring>
#include <filesystem>
#include <mutex>

namespace ofg {

namespace {

namespace fs = std::filesystem;

std::string module_file(const char *rel)
{
	char *p = obs_module_file(rel);
	if (!p) {
		return {};
	}
	std::string out = p;
	bfree(p);
	return out;
}

std::string get_str(obs_data_t *d, const char *key)
{
	const char *s = obs_data_get_string(d, key);
	return s ? s : "";
}

void read_names(obs_data_t *item, std::string &ja, std::string &en)
{
	obs_data_t *name = obs_data_get_obj(item, "name");
	if (name) {
		ja = get_str(name, "ja");
		en = get_str(name, "en");
		obs_data_release(name);
	}
}

std::shared_ptr<CustomThemes> load_themes()
{
	const std::string path = module_file("custom/themes.json");
	if (path.empty()) {
		return nullptr;
	}
	obs_data_t *root = obs_data_create_from_json_file(path.c_str());
	if (!root) {
		return nullptr;
	}
	auto themes = std::make_shared<CustomThemes>();
	themes->default_style = get_str(root, "defaultStyle");
	themes->default_color = get_str(root, "defaultColor");
	obs_data_array_t *styles = obs_data_get_array(root, "styles");
	const size_t style_count = styles ? obs_data_array_count(styles) : 0;
	for (size_t i = 0; i < style_count; ++i) {
		obs_data_t *st = obs_data_array_item(styles, i);
		CustomStyle style;
		style.id = get_str(st, "id");
		read_names(st, style.name_ja, style.name_en);
		obs_data_array_t *colors = obs_data_get_array(st, "colors");
		const size_t color_count =
			colors ? obs_data_array_count(colors) : 0;
		for (size_t k = 0; k < color_count; ++k) {
			obs_data_t *co = obs_data_array_item(colors, k);
			CustomColor color;
			color.id = get_str(co, "id");
			read_names(co, color.name_ja, color.name_en);
			obs_data_t *vars = obs_data_get_obj(co, "vars");
			if (vars) {
				for (obs_data_item_t *it = obs_data_first(vars);
				     it; obs_data_item_next(&it)) {
					if (obs_data_item_gettype(it) ==
					    OBS_DATA_STRING) {
						const char *v =
							obs_data_item_get_string(it);
						color.vars[obs_data_item_get_name(
							it)] = v ? v : "";
					}
				}
				obs_data_release(vars);
			}
			if (!color.id.empty()) {
				style.colors.push_back(std::move(color));
			}
			obs_data_release(co);
		}
		obs_data_array_release(colors);
		custom_layout::ButtonStyle parsed;
		if (custom_layout::button_style_from_name(style.id, parsed) &&
		    !style.colors.empty()) {
			themes->styles.push_back(std::move(style));
		}
		obs_data_release(st);
	}
	obs_data_array_release(styles);
	obs_data_release(root);
	if (themes->styles.empty()) {
		return nullptr;
	}
	if (themes->default_style.empty()) {
		themes->default_style = themes->styles.front().id;
	}
	if (themes->default_color.empty()) {
		themes->default_color = "default";
	}
	return themes;
}

std::wstring to_wide(const std::string &utf8)
{
	if (utf8.empty()) {
		return {};
	}
	const int len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
					    utf8.data(),
					    static_cast<int>(utf8.size()),
					    nullptr, 0);
	if (len <= 0) {
		return {};
	}
	std::wstring w(static_cast<size_t>(len), L'\0');
	MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(),
			    static_cast<int>(utf8.size()), w.data(), len);
	return w;
}

} // namespace

const CustomStyle *CustomThemes::find_style(const std::string &id) const
{
	for (const auto &s : styles) {
		if (s.id == id) {
			return &s;
		}
	}
	return nullptr;
}

std::string CustomThemes::resolve_color(const std::string &style_id,
					const std::string &color_id) const
{
	const CustomStyle *s = find_style(style_id);
	if (!s) {
		s = find_style(default_style);
	}
	if (!s) {
		return default_color;
	}
	for (const auto &c : s->colors) {
		if (c.id == color_id) {
			return color_id;
		}
	}
	return default_color;
}

const CustomColor *CustomThemes::find_color(const std::string &style_id,
					    const std::string &color_id) const
{
	const CustomStyle *s = find_style(style_id);
	if (!s) {
		return nullptr;
	}
	for (const auto &c : s->colors) {
		if (c.id == color_id) {
			return &c;
		}
	}
	return nullptr;
}

std::shared_ptr<const CustomThemes> custom_themes()
{
	static std::mutex mutex;
	static std::shared_ptr<const CustomThemes> cached;
	std::lock_guard<std::mutex> lock(mutex);
	if (!cached) {
		cached = load_themes();
		if (!cached) {
			blog(LOG_WARNING,
			     "[overlay-for-gamer] Custom layout: data/custom/themes.json is missing or broken");
		}
	}
	return cached;
}

std::vector<CustomTemplate> custom_templates()
{
	std::vector<CustomTemplate> out;
	const std::string path = module_file("custom/templates/index.json");
	if (path.empty()) {
		return out;
	}
	obs_data_t *root = obs_data_create_from_json_file(path.c_str());
	if (!root) {
		return out;
	}
	obs_data_array_t *list = obs_data_get_array(root, "templates");
	const size_t count = list ? obs_data_array_count(list) : 0;
	for (size_t i = 0; i < count; ++i) {
		obs_data_t *it = obs_data_array_item(list, i);
		CustomTemplate t;
		t.id = get_str(it, "id");
		t.file = get_str(it, "file");
		t.device = get_str(it, "device");
		read_names(it, t.name_ja, t.name_en);
		obs_data_release(it);
		// IDs and file names are simple names inside templates/.
		bool safe = !t.id.empty() && !t.file.empty();
		for (char c : t.id + t.file) {
			const bool ok = (c >= 'a' && c <= 'z') ||
					(c >= '0' && c <= '9') || c == '-' ||
					c == '.' || c == '_';
			safe = safe && ok;
		}
		if (safe && t.file.find("..") == std::string::npos) {
			out.push_back(std::move(t));
		}
	}
	obs_data_array_release(list);
	obs_data_release(root);
	return out;
}

std::string custom_template_path(const CustomTemplate &tmpl)
{
	const std::string rel = "custom/templates/" + tmpl.file;
	return module_file(rel.c_str());
}

bool custom_ui_is_japanese()
{
	const char *locale = obs_get_locale();
	return locale && std::strncmp(locale, "ja", 2) == 0;
}

FileReadStatus read_file_limited(const std::string &utf8_path, size_t max_bytes,
				 std::string &out_bytes)
{
	out_bytes.clear();
	const std::wstring wpath = to_wide(utf8_path);
	if (wpath.empty()) {
		return FileReadStatus::Failed;
	}
	HANDLE h = CreateFileW(wpath.c_str(), GENERIC_READ, FILE_SHARE_READ,
			       nullptr, OPEN_EXISTING,
			       FILE_ATTRIBUTE_NORMAL, nullptr);
	if (h == INVALID_HANDLE_VALUE) {
		return FileReadStatus::Failed;
	}
	FileReadStatus status = FileReadStatus::Ok;
	LARGE_INTEGER size{};
	if (!GetFileSizeEx(h, &size) || size.QuadPart < 0) {
		status = FileReadStatus::Failed;
	} else if (static_cast<unsigned long long>(size.QuadPart) > max_bytes) {
		// Not read at all (format-v1.md 3.1).
		status = FileReadStatus::TooLarge;
	} else {
		// Read one byte more than allowed, in case the file grew.
		std::string buf(static_cast<size_t>(size.QuadPart) + 1, '\0');
		size_t total = 0;
		while (total < buf.size()) {
			DWORD got = 0;
			const DWORD want = static_cast<DWORD>(buf.size() - total);
			if (!ReadFile(h, buf.data() + total, want, &got,
				      nullptr)) {
				status = FileReadStatus::Failed;
				break;
			}
			if (got == 0) {
				break;
			}
			total += got;
		}
		if (status == FileReadStatus::Ok) {
			buf.resize(total);
			if (total > max_bytes) {
				status = FileReadStatus::TooLarge;
			} else {
				out_bytes = std::move(buf);
			}
		}
	}
	CloseHandle(h);
	return status;
}

bool write_file_replacing(const std::string &utf8_path, const std::string &bytes)
{
	const std::wstring dest = to_wide(utf8_path);
	if (dest.empty()) {
		return false;
	}
	static std::atomic<uint32_t> counter{0};
	const std::wstring tmp = dest + L".tmp-" +
				 std::to_wstring(GetCurrentProcessId()) + L"-" +
				 std::to_wstring(++counter);

	HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr,
			       CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (h == INVALID_HANDLE_VALUE) {
		return false;
	}
	bool ok = true;
	size_t written = 0;
	while (ok && written < bytes.size()) {
		DWORD put = 0;
		const DWORD want = static_cast<DWORD>(bytes.size() - written);
		ok = WriteFile(h, bytes.data() + written, want, &put,
			       nullptr) != 0 &&
		     put > 0;
		written += put;
	}
	ok = ok && FlushFileBuffers(h) != 0;
	CloseHandle(h);
	if (ok) {
		ok = MoveFileExW(tmp.c_str(), dest.c_str(),
				 MOVEFILE_REPLACE_EXISTING |
					 MOVEFILE_WRITE_THROUGH) != 0;
	}
	if (!ok) {
		DeleteFileW(tmp.c_str());
	}
	return ok;
}

bool file_exists(const std::string &utf8_path)
{
	const std::wstring w = to_wide(utf8_path);
	if (w.empty()) {
		return false;
	}
	return GetFileAttributesW(w.c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::string file_name_of(const std::string &utf8_path)
{
	const size_t pos = utf8_path.find_last_of("/\\");
	return pos == std::string::npos ? utf8_path : utf8_path.substr(pos + 1);
}

} // namespace ofg
