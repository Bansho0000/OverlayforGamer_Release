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

// Shared gamepad watcher requests (requirement N02, test T15). The plugin
// keeps one SharedUseCount in InputManager; each input display source holds
// one UseClaim, and the input history source always holds one request.

#include "logic/gamepad-demand-logic.hpp"

#include <iostream>
#include <string>

using ofg::OverlayDisplayMode;
using ofg::SharedUseCount;
using ofg::UseClaim;

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool condition, const std::string &what)
{
	++g_checks;
	if (!condition) {
		std::cerr << "[FAIL] " << what << "\n";
		++g_failures;
	}
}

// Plays the watcher thread: started on the first request, stopped when the
// last one goes away.
struct Watcher {
	SharedUseCount count;
	bool running = false;
	int starts = 0;
	int stops = 0;

	void acquire()
	{
		if (count.add()) {
			running = true;
			++starts;
		}
	}
	void release()
	{
		if (count.remove()) {
			running = false;
			++stops;
		}
	}
};

// One input display source (what input-overlay-source.cpp does).
struct OverlaySource {
	UseClaim claim;
	OverlayDisplayMode mode = OverlayDisplayMode::Skin;
	bool skin_is_gamepad = false;
	bool has_layout = false;
	bool layout_is_gamepad = false;

	void apply(Watcher &w)
	{
		const bool use = ofg::overlay_needs_gamepad(
			mode, skin_is_gamepad, has_layout, layout_is_gamepad);
		switch (claim.want(use)) {
		case UseClaim::Action::Add:
			w.acquire();
			break;
		case UseClaim::Action::Remove:
			w.release();
			break;
		case UseClaim::Action::None:
			break;
		}
	}
	void destroy(Watcher &w)
	{
		if (claim.held()) {
			claim.want(false);
			w.release();
		}
	}
};

void test_rules()
{
	using M = OverlayDisplayMode;
	check(ofg::overlay_needs_gamepad(M::Skin, true, false, false),
	      "gamepad skin asks");
	check(!ofg::overlay_needs_gamepad(M::Skin, false, true, true),
	      "keyboard skin never asks (custom data ignored)");
	check(ofg::overlay_needs_gamepad(M::Custom, true, true, true) &&
		      ofg::overlay_needs_gamepad(M::Custom, false, true, true),
	      "gamepad custom layout asks");
	check(!ofg::overlay_needs_gamepad(M::Custom, true, true, false),
	      "keyboardMouse custom layout never asks");
	check(!ofg::overlay_needs_gamepad(M::Custom, true, false, false),
	      "custom without a layout never asks");

	SharedUseCount c;
	check(!c.remove() && c.count() == 0, "remove at zero does nothing");
	check(c.add() && !c.add() && c.count() == 2, "first add starts");
	check(!c.remove() && c.remove() && c.count() == 0,
	      "last remove stops");

	UseClaim claim;
	check(claim.want(true) == UseClaim::Action::Add &&
		      claim.want(true) == UseClaim::Action::None &&
		      claim.held(),
	      "claim added once");
	check(claim.want(false) == UseClaim::Action::Remove &&
		      claim.want(false) == UseClaim::Action::None &&
		      !claim.held(),
	      "claim removed once");
	SharedUseCount shared;
	UseClaim a;
	ofg::update_claim(a, shared, true);
	ofg::update_claim(a, shared, true);
	check(shared.count() == 1, "update_claim never counts twice");
	ofg::update_claim(a, shared, false);
	ofg::update_claim(a, shared, false);
	check(shared.count() == 0, "update_claim never goes below zero");
}

// T15: a gamepad input display and an input history run together; the
// display is switched to keyboard + mouse, cancelled, switched again; then
// the last user is deleted.
void test_t15()
{
	Watcher w;

	OverlaySource display;
	display.mode = OverlayDisplayMode::Custom;
	display.has_layout = true;
	display.layout_is_gamepad = true;
	display.apply(w);
	check(w.running && w.count.count() == 1, "pad display starts watcher");

	w.acquire(); // input history (always uses a pad)
	check(w.running && w.count.count() == 2 && w.starts == 1,
	      "history shares the watcher");

	// Switch the display to a keyboard + mouse layout.
	display.layout_is_gamepad = false;
	display.apply(w);
	check(w.running && w.count.count() == 1,
	      "history keeps the watcher after the display leaves");

	// Cancel: back to the gamepad layout.
	display.layout_is_gamepad = true;
	display.apply(w);
	check(w.running && w.count.count() == 2 && w.starts == 1,
	      "cancel asks again without a restart");

	// Switch again; repeated updates with the same state change nothing.
	display.layout_is_gamepad = false;
	display.apply(w);
	display.apply(w);
	display.apply(w);
	check(w.running && w.count.count() == 1 && w.stops == 0,
	      "repeated updates touch only the own request");

	// The display is deleted: it held nothing, the count stays.
	display.destroy(w);
	check(w.running && w.count.count() == 1, "deleting a keyboard display");

	// The last user (history) is deleted.
	w.release();
	check(!w.running && w.count.count() == 0 && w.stops == 1,
	      "watcher stops only when nobody asks");

	// Keyboard + mouse alone never starts it.
	OverlaySource km;
	km.mode = OverlayDisplayMode::Custom;
	km.has_layout = true;
	km.layout_is_gamepad = false;
	km.apply(w);
	km.mode = OverlayDisplayMode::Skin; // keyboard skin
	km.apply(w);
	check(!w.running && w.starts == 1,
	      "keyboard + mouse alone never starts the watcher");

	// Mode switches of one source: skin (pad) -> custom (keyboard) -> skin.
	OverlaySource s;
	s.skin_is_gamepad = true;
	s.apply(w);
	check(w.running && w.count.count() == 1, "pad skin starts");
	s.mode = OverlayDisplayMode::Custom;
	s.has_layout = true;
	s.layout_is_gamepad = false;
	s.apply(w);
	check(!w.running && w.count.count() == 0, "switch to custom keyboard");
	s.mode = OverlayDisplayMode::Skin;
	s.apply(w);
	check(w.running && w.count.count() == 1, "back to pad skin");
	s.destroy(w);
	s.destroy(w);
	check(!w.running && w.count.count() == 0,
	      "destroy releases once only");
}

} // namespace

int main()
{
	test_rules();
	test_t15();
	std::cout << g_checks << " checks, " << g_failures << " failures\n";
	return g_failures == 0 ? 0 : 1;
}
