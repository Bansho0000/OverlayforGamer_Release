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

#include "skin/skin-types.hpp"

#include <string>
#include <vector>

namespace ofg {

std::string get_bundled_skins_dir();
std::string get_user_skins_dir(bool create_if_missing);

// Lists the skins in the bundled and user folders. What was read from each
// layout.json is remembered with the file's last write time and size, and
// read again only when one of them changes (or the file is new).
std::vector<SkinSummary>
discover_skins(const std::vector<SkinType> &allowed_types);

// Forgets what discover_skins() remembered, so the next call reads every
// layout.json again ("reload skin" buttons).
void clear_skin_scan_cache();

std::vector<SkinThemeInfo> list_skin_themes(const std::string &skin_dir);

bool load_skin_layout(const std::string &skin_dir, SkinLayout &out_layout,
		      std::string &out_error);

bool load_history_skin_layout(const std::string &skin_dir,
			      HistorySkinLayout &out_layout,
			      std::string &out_error);

bool load_skin_theme(const std::string &skin_dir, const std::string &theme_id,
		     SkinTheme &out_theme, std::string &out_error);

std::string substitute_theme_vars(const std::string &input,
				  const SkinTheme &theme,
				  const std::string &context_label);

// Resolves a path written in a skin file ("parts/a.svg") against the skin
// folder. Absolute paths and paths that leave the skin folder ("../x") are
// rejected so a skin can only read its own files.
bool resolve_path_in_skin(const std::string &skin_dir,
			  const std::string &rel_path, std::string &out_abs_path,
			  std::string &out_error);

ColorRGBA parse_hex_color(const std::string &color_str,
			  const std::string &context_label);

} // namespace ofg
