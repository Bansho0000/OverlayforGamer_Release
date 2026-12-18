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

#include <cstdint>

// Who needs the shared gamepad watcher (the SDL3 thread), requirement N02:
// it runs while at least one source asks for it. Each source holds at most
// one request and only ever changes its own. No OBS headers here (the
// test test-gamepad-demand-logic plays the T15 scenario with these).

namespace ofg {

// Number of sources that ask for the shared watcher.
class SharedUseCount {
public:
	// Returns true when this is the first request (start the watcher).
	bool add();
	// Returns true when the last request went away (stop the watcher).
	// Removing when nothing is held does nothing and returns false.
	bool remove();
	uint32_t count() const { return count_; }
	void reset() { count_ = 0; }

private:
	uint32_t count_ = 0;
};

// The request of one source.
class UseClaim {
public:
	enum class Action { None, Add, Remove };

	// Sets whether this source needs the watcher. Returns what the caller
	// must do with the shared count (nothing when it did not change).
	Action want(bool use);
	bool held() const { return held_; }

private:
	bool held_ = false;
};

// Applies a claim change to a count. Returns the action that was taken.
UseClaim::Action update_claim(UseClaim &claim, SharedUseCount &count,
			      bool use);

// Display mode of an input display source.
enum class OverlayDisplayMode { Skin, Custom };

// Whether an input display source needs the gamepad watcher.
// Skin mode: when the selected skin has type "gamepad" (unchanged rule).
// Custom mode: only when a layout is set and its device is "gamepad"; a
// "keyboardMouse" layout never asks for it.
bool overlay_needs_gamepad(OverlayDisplayMode mode, bool skin_is_gamepad,
			   bool custom_has_layout, bool custom_is_gamepad);

} // namespace ofg
