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

#include "input/input-state.hpp"
#include "skin/skin-types.hpp"
#include "skin/texture-cache.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ofg {

struct PreparedElement {
	ElementKind kind = ElementKind::Image;
	float x = 0.0f;
	float y = 0.0f;
	float w = 0.0f;
	float h = 0.0f;

	// Input names resolved to numeric references at load time, so the
	// render thread never compares or hashes strings.
	InputRef input;
	InputRef press_input;
	int flash_ms = 120;
	float travel = 0.0f;
	TriggerDirection direction = TriggerDirection::Up;

	// Owned by LoadedSkin::texture_cache (stable pointers).
	const CachedTexture *tex_normal = nullptr;
	const CachedTexture *tex_pressed = nullptr;
	const CachedTexture *tex_fill = nullptr;
	const CachedTexture *tex_tail = nullptr;
	const CachedTexture *label_normal = nullptr;
	const CachedTexture *label_pressed = nullptr;
};

struct LoadedSkin {
	std::string skin_id;
	std::string skin_dir;
	std::string theme_id;
	int scale_percent = kDefaultScalePercent;
	uint32_t width = 0;
	uint32_t height = 0;
	bool has_mouse_move = false;

	SkinTextureCache texture_cache;
	std::vector<PreparedElement> elements;
};

std::shared_ptr<LoadedSkin> load_prepared_skin(const std::string &skin_dir,
					       const std::string &theme_id,
					       int scale_percent,
					       std::string &out_error);

} // namespace ofg
