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

// Stage 4 of the custom layout editor: the OBS-independent parts of the
// edit mode in the "Interact" window (requirements O02, O03, 3.2, T01b,
// T07, T13).
//  - A click picks the front-most part, compared as drawn (every scale).
//  - Mouse position (source pixels) -> logical position at 25-400 %.
//  - Moves are integers and stay inside the canvas; a drag ends at the last
//    valid position (button up / focus loss) and a new press is needed.
//  - Moving one part and writing the file changes only its x / y.
//  - Edit mode / export conditions.
// Usage: test-custom-layout-edit <project root>

#include "logic/custom-layout-edit.hpp"
#include "logic/custom-layout-format.hpp"
#include "logic/custom-layout-render.hpp"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace cl = ofg::custom_layout;

namespace {

int g_failures = 0;
int g_checks = 0;

bool check(bool condition, const std::string &what)
{
	++g_checks;
	if (!condition) {
		std::cerr << "[FAIL] " << what << "\n";
		++g_failures;
	}
	return condition;
}

std::string read_file(const fs::path &p)
{
	std::ifstream ifs(p, std::ios::binary);
	return std::string(std::istreambuf_iterator<char>(ifs),
			   std::istreambuf_iterator<char>());
}

cl::Layout make_layout()
{
	// Like the stage 0 prototype: "back" is completely covered by "w",
	// "tiny" is 8x8 and "one" is 1x1.
	cl::Layout l;
	l.name = "Edit test";
	l.device = cl::LayoutDevice::KeyboardMouse;
	l.width = 320;
	l.height = 160;
	auto add = [&](const char *id, const char *input, uint32_t x,
		       uint32_t y, uint32_t w, uint32_t h) {
		cl::LayoutElement e;
		e.id = id;
		e.input = input;
		e.label = id;
		e.x = x;
		e.y = y;
		e.width = w;
		e.height = h;
		l.elements.push_back(e);
	};
	add("back", "key.Q", 76, 20, 32, 32);
	add("w", "key.W", 68, 12, 48, 48);
	add("space", "key.Space", 8, 96, 160, 48);
	add("left", "mouse.left", 200, 8, 48, 48);
	add("tiny", "key.E", 290, 130, 8, 8);
	add("one", "key.R", 310, 150, 1, 1);
	return l;
}

const uint32_t kScales[] = {25, 33, 50, 67, 75, 99, 100, 110, 125, 150,
			    175, 200, 250, 300, 333, 399, 400};

void test_to_logical()
{
	check(cl::to_logical(0, 100) == 0, "to_logical 0");
	check(cl::to_logical(199, 100) == 199, "to_logical 100%");
	check(cl::to_logical(3, 25) == 12, "to_logical 25%: 3 px -> 12");
	check(cl::to_logical(7, 400) == 1, "to_logical 400%: 7 px -> 1");
	check(cl::to_logical(-1, 100) == -1, "to_logical floors negatives");
	check(cl::to_logical(-1, 400) == -1, "to_logical -1 px at 400%");
	check(cl::to_logical(-4, 400) == -1, "to_logical -4 px at 400%");
	check(cl::to_logical(-5, 400) == -2, "to_logical -5 px at 400%");
	check(cl::to_logical(5, 0) == 5, "to_logical with scale 0 is safe");
	// The pixel where a logical position is drawn converts back to about
	// that position (within one source pixel of rounding). Clicks
	// are compared in source pixels (hit_test_shown), drags use the
	// difference of two converted points, so this never shifts a part.
	for (uint32_t s : kScales) {
		for (int64_t v = 0; v < 600; ++v) {
			const int64_t back = cl::to_logical(
				cl::shown_position(static_cast<uint32_t>(v), s),
				s);
			const int64_t slack = s >= 100 ? 1 : 100 / s + 1;
			if (!check(back <= v + slack && back >= v - slack,
				   "round trip v=" + std::to_string(v) +
					   " scale=" + std::to_string(s))) {
				return;
			}
		}
	}
}

void test_shown_position()
{
	// Same expression as skin/custom-render.cpp used before stage 4.
	for (uint32_t s = 25; s <= 400; ++s) {
		const double zoom = static_cast<double>(s) / 100.0;
		for (uint32_t v = 0; v <= 4095; v += 7) {
			const auto want = static_cast<uint32_t>(
				std::floor(v * zoom + 0.5));
			if (!check(cl::shown_position(v, s) == want,
				   "shown_position v=" + std::to_string(v) +
					   " scale=" + std::to_string(s))) {
				return;
			}
		}
	}
	check(cl::shown_position(1, 50) == 1, "0.5 rounds up");
	check(cl::shown_position(4095, 400) == 16380, "largest position");
}

void test_hit_test()
{
	const cl::Layout l = make_layout();
	const auto rects = cl::edit_rects(l);
	check(rects.size() == l.elements.size(), "edit_rects size");

	// Where w and back overlap, the front-most (w) is chosen.
	check(cl::hit_test_shown(rects, 100, 80, 30) == 1,
	      "overlap picks the front part");
	// back is completely covered: no click reaches it.
	bool back_hit = false;
	for (int y = 0; y < 160 && !back_hit; ++y) {
		for (int x = 0; x < 320; ++x) {
			if (cl::hit_test_shown(rects, 100, x, y) == 0) {
				back_hit = true;
				break;
			}
		}
	}
	check(!back_hit, "a completely covered part is never clicked");
	check(cl::hit_test_shown(rects, 100, 5, 5) == -1, "empty canvas");
	check(cl::hit_test_shown(rects, 100, -1, 20) == -1, "left of source");
	check(cl::hit_test_shown(rects, 100, 330, 20) == -1, "right of source");
	// Right / bottom edges are outside (half-open).
	check(cl::hit_test_shown(rects, 100, 248, 10) == -1, "right edge");
	check(cl::hit_test_shown(rects, 100, 247, 55) == 3, "last pixel");

	// Every part that is not covered can be clicked on a pixel where it
	// is drawn, at every scale (also 1x1 at 25 %).
	for (uint32_t s : kScales) {
		for (size_t i = 1; i < rects.size(); ++i) {
			const int64_t px = cl::shown_position(rects[i].x, s);
			const int64_t py = cl::shown_position(rects[i].y, s);
			check(cl::hit_test_shown(rects, s, px, py) ==
				      static_cast<int>(i),
			      "part " + l.elements[i].id + " clickable at " +
				      std::to_string(s) + "%");
			const int64_t w = cl::shown_pixels(rects[i].width, s);
			const int64_t h = cl::shown_pixels(rects[i].height, s);
			check(cl::hit_test_shown(rects, s, px + w - 1,
						 py + h - 1) ==
				      static_cast<int>(i),
			      "part " + l.elements[i].id +
				      " clickable at its last pixel, " +
				      std::to_string(s) + "%");
		}
	}
	// The 1x1 part at 25 % is 1 px wide: drawn at round(310 / 4 + .5).
	check(cl::shown_pixels(1, 25) == 1, "1x1 at 25% is 1 px");
	check(cl::hit_test_shown(rects, 25, cl::shown_position(310, 25),
				 cl::shown_position(150, 25)) == 5,
	      "1x1 part at 25% is clickable");
}

void test_clamp_and_find()
{
	check(cl::max_position(48, 320) == 272, "max_position");
	check(cl::max_position(320, 320) == 0, "max_position full width");
	check(cl::max_position(400, 320) == 0, "max_position never negative");
	check(cl::clamp_position(-5, 48, 320) == 0, "clamp below 0");
	check(cl::clamp_position(1000, 48, 320) == 272, "clamp past the edge");
	check(cl::clamp_position(100, 48, 320) == 100, "clamp inside");
	check(cl::clamp_position(INT64_MIN / 2, 1, 4096) == 0, "clamp huge -");
	check(cl::clamp_position(INT64_MAX / 2, 1, 4096) == 4095,
	      "clamp huge +");

	const cl::Layout l = make_layout();
	check(cl::find_element(l, "space") == 2, "find_element");
	check(cl::find_element(l, "") == -1, "find_element empty ID");
	check(cl::find_element(l, "nope") == -1, "find_element unknown");
}

void test_drag()
{
	const cl::Layout l = make_layout();
	const auto rects = cl::edit_rects(l);
	cl::DragTracker d;
	check(!d.active(), "no drag at start");
	check(!d.move(10, 10, 320, 160), "move without a drag does nothing");
	check(!d.end().ended, "end without a drag");

	// Press on "w" at logical (80, 30) at 100 % and move by (+10, +5).
	d.begin(1, rects[1], 80, 30);
	check(d.active() && d.index() == 1, "drag started");
	check(d.x() == 68 && d.y() == 12, "drag starts at the part");
	check(d.move(90, 35, 320, 160), "move changes the position");
	check(d.x() == 78 && d.y() == 17, "moved by the pointer delta");
	check(!d.move(90, 35, 320, 160), "same pointer, no change");
	// Far outside the canvas: stays inside (integer, clamped).
	check(d.move(-1000, -1000, 320, 160), "outside: clamped");
	check(d.x() == 0 && d.y() == 0, "clamped to the top left");
	check(d.move(5000, 5000, 320, 160), "outside: clamped (2)");
	check(d.x() == 272 && d.y() == 112, "clamped to the bottom right");
	check(d.move(85, 33, 320, 160), "back inside");

	// Focus loss / button up: ends at the last valid position.
	const cl::DragTracker::Result r = d.end();
	check(r.ended && r.moved && r.index == 1, "drag result");
	check(r.x == 73 && r.y == 15, "last valid position kept");
	check(!d.active(), "no drag after the end");
	// After focus comes back, moving (even with the button held) does
	// nothing until a new press.
	check(!d.move(200, 100, 320, 160), "no move without a new press");
	check(!d.end().ended, "nothing to end twice");

	// A press without moving: ended, not moved.
	d.begin(3, rects[3], 210, 20);
	const cl::DragTracker::Result still = d.end();
	check(still.ended && !still.moved, "click without moving");

	// Cancel drops the position.
	d.begin(2, rects[2], 20, 100);
	d.move(40, 110, 320, 160);
	d.cancel();
	check(!d.active() && !d.end().ended, "cancel drops the drag");

	// The same drag at 25 %: 1 source px = 4 logical px.
	d.begin(1, rects[1], cl::to_logical(20, 25), cl::to_logical(8, 25));
	d.move(cl::to_logical(23, 25), cl::to_logical(8, 25), 320, 160);
	check(d.x() == 80 && d.y() == 12, "25%: 3 px right = 12 logical");
	d.end();
	// At 400 %: 4 source px = 1 logical px.
	d.begin(1, rects[1], cl::to_logical(300, 400), cl::to_logical(60, 400));
	d.move(cl::to_logical(303, 400), cl::to_logical(60, 400), 320, 160);
	check(d.x() == 68, "400%: 3 px is less than one logical px");
	d.move(cl::to_logical(304, 400), cl::to_logical(60, 400), 320, 160);
	check(d.x() == 69, "400%: 4 px = 1 logical px");
	d.end();

	check(cl::classify_pointer_move(true, false, 10, 10) ==
		      cl::PointerMove::Drag,
	      "left held: drag");
	check(cl::classify_pointer_move(true, true, -20, 5) ==
		      cl::PointerMove::Drag,
	      "outside the window with the button held: drag");
	check(cl::classify_pointer_move(false, true, 0, 0) ==
		      cl::PointerMove::Ignore,
	      "plain leave notice: ignore");
	check(cl::classify_pointer_move(false, false, 10, 10) ==
		      cl::PointerMove::Release,
	      "no button: the release was missed");
	check(cl::classify_pointer_move(false, true, 400, 10) ==
		      cl::PointerMove::Release,
	      "leave with coordinates and no button: release");
}

// T01b / T13: moving one part (also a hidden one, also a tiny one) changes
// only its x / y in the written file.
void test_move_roundtrip(const fs::path &root)
{
	const fs::path sample =
		root / "tests" / "custom-layout" / "samples" / "ok-label-size.ofg.json";
	const std::string bytes = read_file(sample);
	const cl::ParseResult parsed = cl::parse_layout(bytes);
	if (!check(parsed.ok, "sample ok-label-size parses")) {
		return;
	}
	cl::Layout moved = parsed.layout;
	check(cl::move_element(moved, 1, 100, 90), "move space");
	check(!cl::move_element(moved, 99, 0, 0), "bad index refused");
	const cl::WriteResult out = cl::write_layout(moved);
	if (!check(out.ok, "moved layout writes")) {
		return;
	}
	const cl::ParseResult again = cl::parse_layout(out.bytes);
	if (!check(again.ok, "moved layout reads back")) {
		return;
	}
	const cl::Layout &a = parsed.layout;
	const cl::Layout &b = again.layout;
	check(a.name == b.name && a.device == b.device && a.width == b.width &&
		      a.height == b.height &&
		      a.elements.size() == b.elements.size(),
	      "canvas unchanged");
	for (size_t i = 0; i < a.elements.size() && i < b.elements.size();
	     ++i) {
		const auto &x = a.elements[i];
		const auto &y = b.elements[i];
		const bool same_rest =
			x.id == y.id && x.type == y.type && x.input == y.input &&
			x.label == y.label &&
			x.has_label_size == y.has_label_size &&
			x.label_size == y.label_size && x.width == y.width &&
			x.height == y.height;
		check(same_rest, "element " + x.id + ": only x / y may change");
		if (i == 1) {
			check(y.x == 100 && y.y == 90, "space moved");
		} else {
			check(x.x == y.x && x.y == y.y,
			      "element " + x.id + " not moved");
		}
	}
	// Clamped into the canvas: 160 wide part on a 320 canvas.
	cl::Layout c = parsed.layout;
	cl::move_element(c, 1, 5000, 5000);
	check(c.elements[1].x == 160 && c.elements[1].y == 112,
	      "move_element clamps");
	check(cl::write_layout(c).ok, "clamped layout is valid");

	// Moving back to the start gives the same bytes as the canonical file.
	cl::Layout back = moved;
	cl::move_element(back, 1, a.elements[1].x, a.elements[1].y);
	const cl::WriteResult back_out = cl::write_layout(back);
	const cl::WriteResult orig_out = cl::write_layout(a);
	check(back_out.ok && orig_out.ok && back_out.bytes == orig_out.bytes,
	      "move and move back = no change");

	// The hidden part "back" and the 1x1 part "one" can be moved by index
	// (list + X/Y) without touching the parts in front.
	cl::Layout h = make_layout();
	cl::move_element(h, 0, 0, 0);
	cl::move_element(h, 5, 0, 159);
	check(h.elements[0].x == 0 && h.elements[0].y == 0,
	      "hidden part moved");
	check(h.elements[1].x == 68 && h.elements[1].y == 12,
	      "front part not moved");
	check(h.elements[5].x == 0 && h.elements[5].y == 159, "1x1 moved");
	check(cl::write_layout(h).ok, "test layout is valid");
}

void test_conditions()
{
	check(cl::edit_mode_allowed(true, true, true, true), "edit allowed");
	check(!cl::edit_mode_allowed(false, true, true, true), "not requested");
	check(!cl::edit_mode_allowed(true, false, true, true),
	      "no properties window: never on");
	check(!cl::edit_mode_allowed(true, true, false, true),
	      "skin mode: never on");
	check(!cl::edit_mode_allowed(true, true, true, false),
	      "no layout shown: never on");

	check(cl::export_allowed(false, false, true), "export allowed");
	check(!cl::export_allowed(true, false, true), "edit mode on: no export");
	check(!cl::export_allowed(false, true, true),
	      "unconfirmed changes: no export");
	check(!cl::export_allowed(false, false, false), "no layout: no export");
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::cerr << "usage: test-custom-layout-edit <project root>\n";
		return 2;
	}
	const fs::path root = fs::u8path(argv[1]);
	test_to_logical();
	test_shown_position();
	test_hit_test();
	test_clamp_and_find();
	test_drag();
	test_move_roundtrip(root);
	test_conditions();
	std::cout << g_checks << " checks, " << g_failures << " failures\n";
	return g_failures == 0 ? 0 : 1;
}
