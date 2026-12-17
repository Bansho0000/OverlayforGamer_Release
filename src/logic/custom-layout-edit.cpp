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

#include "logic/custom-layout-edit.hpp"

#include "logic/custom-layout-render.hpp"

#include <algorithm>
#include <cmath>

namespace ofg::custom_layout {

std::vector<EditRect> edit_rects(const Layout &layout)
{
	std::vector<EditRect> out;
	out.reserve(layout.elements.size());
	for (const auto &e : layout.elements) {
		out.push_back(EditRect{e.x, e.y, e.width, e.height});
	}
	return out;
}

int64_t to_logical(int64_t source_px, uint32_t scale_percent)
{
	if (scale_percent == 0) {
		return source_px;
	}
	const int64_t scale = static_cast<int64_t>(scale_percent);
	const int64_t v = source_px * 100;
	int64_t q = v / scale;
	if ((v % scale) != 0 && v < 0) {
		--q; // floor, not toward zero
	}
	return q;
}

uint32_t shown_position(uint32_t logical, uint32_t scale_percent)
{
	// The same expression as the display uses (double zoom), so both agree
	// to the pixel.
	const double zoom = static_cast<double>(scale_percent) / 100.0;
	return static_cast<uint32_t>(
		std::floor(static_cast<double>(logical) * zoom + 0.5));
}

int hit_test_shown(const std::vector<EditRect> &rects, uint32_t scale_percent,
		   int64_t source_x, int64_t source_y)
{
	for (size_t i = rects.size(); i-- > 0;) {
		const EditRect &r = rects[i];
		const int64_t x0 = shown_position(r.x, scale_percent);
		const int64_t y0 = shown_position(r.y, scale_percent);
		const int64_t w = shown_pixels(r.width, scale_percent);
		const int64_t h = shown_pixels(r.height, scale_percent);
		if (source_x >= x0 && source_x < x0 + w && source_y >= y0 &&
		    source_y < y0 + h) {
			return static_cast<int>(i);
		}
	}
	return -1;
}

uint32_t max_position(uint32_t element_size, uint32_t canvas_size)
{
	return canvas_size > element_size ? canvas_size - element_size : 0u;
}

uint32_t clamp_position(int64_t value, uint32_t element_size,
			uint32_t canvas_size)
{
	const int64_t hi = max_position(element_size, canvas_size);
	return static_cast<uint32_t>(std::clamp<int64_t>(value, 0, hi));
}

int find_element(const Layout &layout, std::string_view id)
{
	if (id.empty()) {
		return -1;
	}
	for (size_t i = 0; i < layout.elements.size(); ++i) {
		if (layout.elements[i].id == id) {
			return static_cast<int>(i);
		}
	}
	return -1;
}

bool move_element(Layout &layout, size_t index, int64_t x, int64_t y)
{
	if (index >= layout.elements.size()) {
		return false;
	}
	LayoutElement &e = layout.elements[index];
	e.x = clamp_position(x, e.width, layout.width);
	e.y = clamp_position(y, e.height, layout.height);
	return true;
}

PointerMove classify_pointer_move(bool left_held, bool mouse_leave,
				  int64_t source_x, int64_t source_y)
{
	if (left_held) {
		return PointerMove::Drag;
	}
	// OBS sends a "leave" with no buttons and no coordinates when the
	// pointer leaves the window; the drag goes on (the release still comes).
	if (mouse_leave && source_x == 0 && source_y == 0) {
		return PointerMove::Ignore;
	}
	return PointerMove::Release;
}

void DragTracker::begin(int index, const EditRect &rect, int64_t press_x,
			int64_t press_y)
{
	active_ = index >= 0;
	index_ = active_ ? index : -1;
	start_ = rect;
	press_x_ = press_x;
	press_y_ = press_y;
	x_ = rect.x;
	y_ = rect.y;
}

bool DragTracker::move(int64_t x, int64_t y, uint32_t canvas_width,
		       uint32_t canvas_height)
{
	if (!active_) {
		return false;
	}
	const uint32_t nx =
		clamp_position(static_cast<int64_t>(start_.x) + (x - press_x_),
			       start_.width, canvas_width);
	const uint32_t ny =
		clamp_position(static_cast<int64_t>(start_.y) + (y - press_y_),
			       start_.height, canvas_height);
	if (nx == x_ && ny == y_) {
		return false;
	}
	x_ = nx;
	y_ = ny;
	return true;
}

DragTracker::Result DragTracker::end()
{
	Result r;
	if (!active_) {
		return r;
	}
	r.ended = true;
	r.index = index_;
	r.x = x_;
	r.y = y_;
	r.moved = x_ != start_.x || y_ != start_.y;
	cancel();
	return r;
}

void DragTracker::cancel()
{
	active_ = false;
	index_ = -1;
	start_ = EditRect{};
	press_x_ = 0;
	press_y_ = 0;
	x_ = 0;
	y_ = 0;
}

bool edit_mode_allowed(bool requested, bool dialog_open, bool custom_mode,
		       bool layout_shown)
{
	return requested && dialog_open && custom_mode && layout_shown;
}

bool export_allowed(bool edit_mode, bool unconfirmed_changes,
		    bool has_committed_layout)
{
	return !edit_mode && !unconfirmed_changes && has_committed_layout;
}

} // namespace ofg::custom_layout
