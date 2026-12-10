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

#include "logic/input-history-logic.hpp"
#include "skin/skin-types.hpp"
#include "skin/texture-cache.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace ofg {

// Texture pointers are owned by LoadedHistorySkin::texture_cache.
struct PreparedHistoryBadge {
	const CachedTexture *tex_bg = nullptr;
	const CachedTexture *label = nullptr;
	float width = 0.0f;
	float height = 0.0f;
};

struct LoadedHistorySkin {
	static constexpr size_t kActionSlotCount = 15;

	std::string skin_id;
	std::string skin_dir;
	std::string theme_id;
	int scale_percent = kDefaultScalePercent;

	float row_height = 40.0f;
	float row_gap = 4.0f;
	float row_padding = 6.0f;
	float row_max_width = 320.0f;

	float arrow_size = 34.0f;

	float badge_width = 60.0f;
	float badge_height = 30.0f;
	float badge_gap = 4.0f;
	float max_badge_width = 60.0f;
	float max_badge_height = 30.0f;

	SkinTextureCache texture_cache;

	const CachedTexture *tex_row_bg = nullptr;
	const CachedTexture *tex_arrow = nullptr;
	std::array<PreparedHistoryBadge, kActionSlotCount> badges{};

	const PreparedHistoryBadge *badge_for(HistoryAction action) const;
};

const char *default_action_display_name(HistoryAction action);

std::shared_ptr<LoadedHistorySkin>
load_prepared_history_skin(const std::string &skin_dir,
			   const std::string &theme_id, int scale_percent,
			   std::string &out_error);

} // namespace ofg
