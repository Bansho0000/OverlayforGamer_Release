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

#include "logic/custom-layout-format.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

// Edit mode of the custom layout in OBS (requirements O02, O03, 3.2, T07,
// T13): which part a click picks, mouse position -> logical position, the
// limits of a move, and the drag state. Used by the "Interact" window of the
// input display source. No OBS headers here (src/logic/), tested by
// tests/test-custom-layout-edit.cpp.
//
// Coordinates:
//  - logical: the layout's own pixels (x, y, width, height in .ofg.json).
//  - source:  pixels of the source as OBS shows it, i.e. logical x
//             scale_percent / 100. OBS already converts the Interact window
//             size, the Windows display scale and the scene transform into
//             source pixels (Docs/custom-layout/stage0-report.md 1.4).

namespace ofg::custom_layout {

// One part of the layout in logical pixels.
struct EditRect {
	uint32_t x = 0;
	uint32_t y = 0;
	uint32_t width = 0;
	uint32_t height = 0;
};

// The parts of a layout, back to front (same order as layout.elements).
std::vector<EditRect> edit_rects(const Layout &layout);

// Source pixel -> logical pixel: floor(source_px * 100 / scale_percent),
// also for negative values (the mouse can be left of / above the source).
int64_t to_logical(int64_t source_px, uint32_t scale_percent);

// Where a part starts in source pixels: floor(logical * scale / 100 + 0.5).
// The display (skin/custom-render.cpp) uses this too, so a click and the
// drawing always agree.
uint32_t shown_position(uint32_t logical, uint32_t scale_percent);

// The front-most part (the last one in the list) whose drawn rectangle
// contains the source pixel (x, y), or -1. Parts are compared as drawn
// (position shown_position, size shown_pixels), so a part shown 1 px wide
// can still be clicked on its pixel.
int hit_test_shown(const std::vector<EditRect> &rects, uint32_t scale_percent,
		   int64_t source_x, int64_t source_y);

// Largest top-left value that keeps a part of `element_size` inside a
// canvas of `canvas_size` (0 when the part fills the canvas).
uint32_t max_position(uint32_t element_size, uint32_t canvas_size);

// Integer position kept inside the canvas: clamp(value, 0, max_position).
uint32_t clamp_position(int64_t value, uint32_t element_size,
			uint32_t canvas_size);

// Index of the part with this ID, or -1 (also for an empty ID).
int find_element(const Layout &layout, std::string_view id);

// Moves one part (clamped into the canvas). Nothing else of the layout
// changes. Returns false when the index is out of range.
bool move_element(Layout &layout, size_t index, int64_t x, int64_t y);

// What a mouse move means while a part is being dragged.
enum class PointerMove {
	Ignore,  // a plain "left the window" notice (no buttons, x = y = 0)
	Drag,    // left button held: move the part
	Release, // the left button is up but the release was not delivered
};
PointerMove classify_pointer_move(bool left_held, bool mouse_leave,
				  int64_t source_x, int64_t source_y);

// Drag of one part. Positions are logical and always inside the canvas.
// Ends on button up, focus loss, a release seen in a move, or edit mode
// off; after that a new press is needed to move again (requirement 3.2).
class DragTracker {
public:
	struct Result {
		bool ended = false; // a drag was active and is now over
		bool moved = false; // the final position differs from the start
		int index = -1;
		uint32_t x = 0;
		uint32_t y = 0;
	};

	// Starts dragging part `index` (now at `rect`) from the logical point
	// (press_x, press_y).
	void begin(int index, const EditRect &rect, int64_t press_x,
		   int64_t press_y);
	// Pointer at logical (x, y). Returns true when the part's position
	// changed. Does nothing when no drag is active.
	bool move(int64_t x, int64_t y, uint32_t canvas_width,
		  uint32_t canvas_height);
	// Ends the drag at the last valid position.
	Result end();
	// Drops the drag without a result (Cancel / dialog closed).
	void cancel();

	bool active() const { return active_; }
	int index() const { return index_; }
	uint32_t x() const { return x_; }
	uint32_t y() const { return y_; }

private:
	bool active_ = false;
	int index_ = -1;
	EditRect start_;
	int64_t press_x_ = 0;
	int64_t press_y_ = 0;
	uint32_t x_ = 0;
	uint32_t y_ = 0;
};

// Edit mode works only while the properties window is open, in custom mode,
// with a layout that is shown now (requirements O02, 3.2).
bool edit_mode_allowed(bool requested, bool dialog_open, bool custom_mode,
		       bool layout_shown);

// "Export as" is allowed only with edit mode off and no unconfirmed change
// (requirement 3.2), and when there is a committed layout.
bool export_allowed(bool edit_mode, bool unconfirmed_changes,
		    bool has_committed_layout);

} // namespace ofg::custom_layout
