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

#include "logic/gamepad-demand-logic.hpp"

namespace ofg {

bool SharedUseCount::add()
{
	++count_;
	return count_ == 1;
}

bool SharedUseCount::remove()
{
	if (count_ == 0) {
		return false;
	}
	--count_;
	return count_ == 0;
}

UseClaim::Action UseClaim::want(bool use)
{
	if (held_ == use) {
		return Action::None;
	}
	held_ = use;
	return use ? Action::Add : Action::Remove;
}

UseClaim::Action update_claim(UseClaim &claim, SharedUseCount &count, bool use)
{
	const UseClaim::Action action = claim.want(use);
	if (action == UseClaim::Action::Add) {
		count.add();
	} else if (action == UseClaim::Action::Remove) {
		count.remove();
	}
	return action;
}

bool overlay_needs_gamepad(OverlayDisplayMode mode, bool skin_is_gamepad,
			   bool custom_has_layout, bool custom_is_gamepad)
{
	if (mode == OverlayDisplayMode::Skin) {
		return skin_is_gamepad;
	}
	return custom_has_layout && custom_is_gamepad;
}

} // namespace ofg
