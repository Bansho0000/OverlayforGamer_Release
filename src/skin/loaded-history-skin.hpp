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

// One digit image, placed in the middle of a uniform cell.
struct PreparedHistoryDigit {
	const CachedTexture *tex = nullptr; // nullptr = nothing to draw
	float offset_x = 0.0f; // from the cell's left edge (whole pixels)
	float offset_y = 0.0f; // from the cell's top edge (whole pixels)
};

// Digit images "0"-"9" made at load time (scale % already applied). All
// digits share one cell (widest x tallest digit), so a number does not
// move when its digits change. Rendering only places quads.
struct PreparedHistoryDigitSet {
	std::array<PreparedHistoryDigit, 10> digits{}; // index = digit value
	float cell_width = 0.0f;
	float cell_height = 0.0f;

	// nullptr when the digit is outside 0-9 or has no texture.
	const PreparedHistoryDigit *digit(int value) const;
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

	// Frame count ("frames" in layout.json): digits 0-9. Made even while
	// the frame count is turned off.
	PreparedHistoryDigitSet frame_digits;
	// Width of the frame count column in vertical layout (frames.width,
	// or 2 digit cells when it is 0 / missing). Scaled.
	float frames_column_width = 0.0f;
	// Space between the frame count and the row (frames.gap). Scaled.
	float frames_gap = 4.0f;

	// Numpad notation ("numpad" in layout.json): digits 1-9 (index 0 has
	// no texture). Made even while numpad notation is turned off.
	PreparedHistoryDigitSet numpad_digits;

	const PreparedHistoryBadge *badge_for(HistoryAction action) const;
};

const char *default_action_display_name(HistoryAction action);

std::shared_ptr<LoadedHistorySkin>
load_prepared_history_skin(const std::string &skin_dir,
			   const std::string &theme_id, int scale_percent,
			   std::string &out_error);

} // namespace ofg
