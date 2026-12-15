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

#include "logic/input-history-logic.hpp"

#include <algorithm>

namespace ofg {

namespace {

Direction direction_from_axes(int dx, int dy)
{
	if (dy < 0) {
		if (dx < 0) {
			return Direction::UpLeft;
		}
		if (dx > 0) {
			return Direction::UpRight;
		}
		return Direction::Up;
	}
	if (dy > 0) {
		if (dx < 0) {
			return Direction::DownLeft;
		}
		if (dx > 0) {
			return Direction::DownRight;
		}
		return Direction::Down;
	}
	if (dx < 0) {
		return Direction::Left;
	}
	if (dx > 0) {
		return Direction::Right;
	}
	return Direction::Neutral;
}

HistoryConfig clamp_config(HistoryConfig cfg)
{
	cfg.max_entries = std::clamp(cfg.max_entries, kMinHistoryEntries,
				     kMaxHistoryEntries);
	cfg.stick_threshold = std::clamp(cfg.stick_threshold,
					 kMinStickThreshold,
					 kMaxStickThreshold);
	cfg.combine_window_ms = std::clamp(cfg.combine_window_ms,
					   kMinCombineWindowMs,
					   kMaxCombineWindowMs);
	cfg.expire_seconds = std::clamp(cfg.expire_seconds, kMinExpireSeconds,
					kMaxExpireSeconds);
	return cfg;
}

} // namespace

Direction resolve_direction(const DirectionInput &input, float stick_threshold)
{
	const bool any_dpad = input.dpad_up || input.dpad_down ||
			      input.dpad_left || input.dpad_right;
	if (any_dpad) {
		const int dx = (input.dpad_right ? 1 : 0) -
			       (input.dpad_left ? 1 : 0);
		const int dy = (input.dpad_down ? 1 : 0) -
			       (input.dpad_up ? 1 : 0);
		return direction_from_axes(dx, dy);
	}

	const float threshold = stick_threshold < 0.0f ? 0.0f : stick_threshold;
	int dx = 0;
	if (input.stick_x > threshold) {
		dx = 1;
	} else if (input.stick_x < -threshold) {
		dx = -1;
	}

	int dy = 0;
	if (input.stick_y > threshold) {
		dy = 1;
	} else if (input.stick_y < -threshold) {
		dy = -1;
	}

	return direction_from_axes(dx, dy);
}

namespace {

// Is there a threshold t in [kMinStickThreshold, kMaxStickThreshold] for
// which (a > t) differs from (b > t)? That happens when lo <= t < hi.
bool positive_side_may_change(float a, float b)
{
	const float lo = a < b ? a : b;
	const float hi = a < b ? b : a;
	return lo < hi && hi > kMinStickThreshold && lo <= kMaxStickThreshold;
}

bool axis_may_change(float a, float b)
{
	// "x > t" (positive side) and "x < -t" (negative side, i.e. -x > t).
	return positive_side_may_change(a, b) ||
	       positive_side_may_change(-a, -b);
}

} // namespace

bool stick_move_may_change_direction(float prev_x, float prev_y, float x,
				     float y)
{
	return axis_may_change(prev_x, x) || axis_may_change(prev_y, y);
}

float direction_rotation_degrees(Direction dir)
{
	switch (dir) {
	case Direction::Up:
		return 0.0f;
	case Direction::UpRight:
		return 45.0f;
	case Direction::Right:
		return 90.0f;
	case Direction::DownRight:
		return 135.0f;
	case Direction::Down:
		return 180.0f;
	case Direction::DownLeft:
		return 225.0f;
	case Direction::Left:
		return 270.0f;
	case Direction::UpLeft:
		return 315.0f;
	case Direction::Neutral:
	default:
		return 0.0f;
	}
}

const char *direction_to_string(Direction dir)
{
	switch (dir) {
	case Direction::Neutral:
		return "Neutral";
	case Direction::Up:
		return "Up";
	case Direction::UpRight:
		return "UpRight";
	case Direction::Right:
		return "Right";
	case Direction::DownRight:
		return "DownRight";
	case Direction::Down:
		return "Down";
	case Direction::DownLeft:
		return "DownLeft";
	case Direction::Left:
		return "Left";
	case Direction::UpLeft:
		return "UpLeft";
	default:
		return "Neutral";
	}
}

const char *pad_button_to_key(PadButton button)
{
	switch (button) {
	case PadButton::South:
		return "pad.south";
	case PadButton::East:
		return "pad.east";
	case PadButton::West:
		return "pad.west";
	case PadButton::North:
		return "pad.north";
	case PadButton::LB:
		return "pad.lb";
	case PadButton::RB:
		return "pad.rb";
	case PadButton::LT:
		return "pad.lt";
	case PadButton::RT:
		return "pad.rt";
	case PadButton::L3:
		return "pad.l3";
	case PadButton::R3:
		return "pad.r3";
	case PadButton::Count:
	default:
		return "";
	}
}

bool pad_button_from_key(std::string_view key, PadButton &out_button)
{
	if (key == "pad.south") {
		out_button = PadButton::South;
		return true;
	}
	if (key == "pad.east") {
		out_button = PadButton::East;
		return true;
	}
	if (key == "pad.west") {
		out_button = PadButton::West;
		return true;
	}
	if (key == "pad.north") {
		out_button = PadButton::North;
		return true;
	}
	if (key == "pad.lb") {
		out_button = PadButton::LB;
		return true;
	}
	if (key == "pad.rb") {
		out_button = PadButton::RB;
		return true;
	}
	if (key == "pad.lt") {
		out_button = PadButton::LT;
		return true;
	}
	if (key == "pad.rt") {
		out_button = PadButton::RT;
		return true;
	}
	if (key == "pad.l3") {
		out_button = PadButton::L3;
		return true;
	}
	if (key == "pad.r3") {
		out_button = PadButton::R3;
		return true;
	}
	return false;
}

const char *history_action_to_key(HistoryAction action)
{
	switch (action) {
	case HistoryAction::None:
		return "";
	case HistoryAction::LP:
		return "LP";
	case HistoryAction::MP:
		return "MP";
	case HistoryAction::HP:
		return "HP";
	case HistoryAction::LK:
		return "LK";
	case HistoryAction::MK:
		return "MK";
	case HistoryAction::HK:
		return "HK";
	case HistoryAction::L:
		return "L";
	case HistoryAction::M:
		return "M";
	case HistoryAction::H:
		return "H";
	case HistoryAction::SP:
		return "SP";
	case HistoryAction::AUTO:
		return "AUTO";
	case HistoryAction::DP:
		return "DP";
	case HistoryAction::DI:
		return "DI";
	case HistoryAction::THROW:
		return "THROW";
	default:
		return "";
	}
}

bool history_action_from_key(std::string_view key, HistoryAction &out_action)
{
	if (key.empty() || key == "NONE" || key == "none") {
		out_action = HistoryAction::None;
		return true;
	}
	if (key == "LP") {
		out_action = HistoryAction::LP;
		return true;
	}
	if (key == "MP") {
		out_action = HistoryAction::MP;
		return true;
	}
	if (key == "HP") {
		out_action = HistoryAction::HP;
		return true;
	}
	if (key == "LK") {
		out_action = HistoryAction::LK;
		return true;
	}
	if (key == "MK") {
		out_action = HistoryAction::MK;
		return true;
	}
	if (key == "HK") {
		out_action = HistoryAction::HK;
		return true;
	}
	if (key == "L") {
		out_action = HistoryAction::L;
		return true;
	}
	if (key == "M") {
		out_action = HistoryAction::M;
		return true;
	}
	if (key == "H") {
		out_action = HistoryAction::H;
		return true;
	}
	if (key == "SP") {
		out_action = HistoryAction::SP;
		return true;
	}
	if (key == "AUTO") {
		out_action = HistoryAction::AUTO;
		return true;
	}
	if (key == "DP") {
		out_action = HistoryAction::DP;
		return true;
	}
	if (key == "DI") {
		out_action = HistoryAction::DI;
		return true;
	}
	if (key == "THROW") {
		out_action = HistoryAction::THROW;
		return true;
	}
	return false;
}

int history_action_sort_order(ControlMode mode, HistoryAction action)
{
	if (mode == ControlMode::Classic) {
		switch (action) {
		case HistoryAction::LP:
			return 0;
		case HistoryAction::MP:
			return 1;
		case HistoryAction::HP:
			return 2;
		case HistoryAction::LK:
			return 3;
		case HistoryAction::MK:
			return 4;
		case HistoryAction::HK:
			return 5;
		case HistoryAction::DP:
			return 6;
		case HistoryAction::DI:
			return 7;
		case HistoryAction::THROW:
			return 8;
		default:
			return 999;
		}
	}

	switch (action) {
	case HistoryAction::L:
		return 0;
	case HistoryAction::M:
		return 1;
	case HistoryAction::H:
		return 2;
	case HistoryAction::SP:
		return 3;
	case HistoryAction::AUTO:
		return 4;
	case HistoryAction::DP:
		return 5;
	case HistoryAction::DI:
		return 6;
	case HistoryAction::THROW:
		return 7;
	default:
		return 999;
	}
}

bool is_action_valid_for_mode(ControlMode mode, HistoryAction action)
{
	if (action == HistoryAction::None || action == HistoryAction::DP ||
	    action == HistoryAction::DI || action == HistoryAction::THROW) {
		return true;
	}
	if (mode == ControlMode::Classic) {
		return action == HistoryAction::LP ||
		       action == HistoryAction::MP ||
		       action == HistoryAction::HP ||
		       action == HistoryAction::LK ||
		       action == HistoryAction::MK ||
		       action == HistoryAction::HK;
	}
	return action == HistoryAction::L || action == HistoryAction::M ||
	       action == HistoryAction::H || action == HistoryAction::SP ||
	       action == HistoryAction::AUTO;
}

const std::vector<HistoryAction> &available_actions_for_mode(ControlMode mode)
{
	static const std::vector<HistoryAction> kClassicActions = {
		HistoryAction::None,  HistoryAction::LP, HistoryAction::MP,
		HistoryAction::HP,    HistoryAction::LK, HistoryAction::MK,
		HistoryAction::HK,    HistoryAction::DP, HistoryAction::DI,
		HistoryAction::THROW,
	};
	static const std::vector<HistoryAction> kModernActions = {
		HistoryAction::None, HistoryAction::L,  HistoryAction::M,
		HistoryAction::H,    HistoryAction::SP, HistoryAction::AUTO,
		HistoryAction::DP,   HistoryAction::DI, HistoryAction::THROW,
	};
	return mode == ControlMode::Classic ? kClassicActions : kModernActions;
}

ButtonBindings default_bindings(ControlMode mode)
{
	ButtonBindings bindings{};
	bindings.fill(HistoryAction::None);

	if (mode == ControlMode::Classic) {
		bindings[static_cast<size_t>(PadButton::West)] =
			HistoryAction::LP;
		bindings[static_cast<size_t>(PadButton::North)] =
			HistoryAction::MP;
		bindings[static_cast<size_t>(PadButton::RB)] =
			HistoryAction::HP;
		bindings[static_cast<size_t>(PadButton::South)] =
			HistoryAction::LK;
		bindings[static_cast<size_t>(PadButton::East)] =
			HistoryAction::MK;
		bindings[static_cast<size_t>(PadButton::RT)] =
			HistoryAction::HK;
		bindings[static_cast<size_t>(PadButton::LB)] =
			HistoryAction::DI;
		bindings[static_cast<size_t>(PadButton::LT)] =
			HistoryAction::DP;
	} else {
		bindings[static_cast<size_t>(PadButton::West)] =
			HistoryAction::L;
		bindings[static_cast<size_t>(PadButton::North)] =
			HistoryAction::SP;
		bindings[static_cast<size_t>(PadButton::South)] =
			HistoryAction::M;
		bindings[static_cast<size_t>(PadButton::East)] =
			HistoryAction::H;
		bindings[static_cast<size_t>(PadButton::RT)] =
			HistoryAction::AUTO;
		bindings[static_cast<size_t>(PadButton::RB)] =
			HistoryAction::DP;
		bindings[static_cast<size_t>(PadButton::LB)] =
			HistoryAction::DI;
		bindings[static_cast<size_t>(PadButton::LT)] =
			HistoryAction::THROW;
	}

	return bindings;
}

HistoryAction HistoryConfig::binding_for(PadButton button) const
{
	const size_t idx = static_cast<size_t>(button);
	if (idx >= kPadButtonCount) {
		return HistoryAction::None;
	}
	const auto &bindings = control_mode == ControlMode::Classic
				       ? classic_bindings
				       : modern_bindings;
	return bindings[idx];
}

void HistoryConfig::set_binding(ControlMode mode, PadButton button,
				HistoryAction action)
{
	const size_t idx = static_cast<size_t>(button);
	if (idx >= kPadButtonCount) {
		return;
	}
	auto &bindings = mode == ControlMode::Classic ? classic_bindings
						      : modern_bindings;
	bindings[idx] = action;
}

void HistoryConfig::reset_bindings(ControlMode mode)
{
	if (mode == ControlMode::Classic) {
		classic_bindings = default_bindings(ControlMode::Classic);
	} else {
		modern_bindings = default_bindings(ControlMode::Modern);
	}
}

InputHistoryEngine::InputHistoryEngine() : config_(clamp_config(HistoryConfig{}))
{
}

InputHistoryEngine::InputHistoryEngine(const HistoryConfig &config)
	: config_(clamp_config(config))
{
}

void InputHistoryEngine::set_config(const HistoryConfig &config)
{
	config_ = clamp_config(config);
	trim_to_max_entries();
}

bool InputHistoryEngine::update_direction(const DirectionInput &input,
					  int64_t timestamp_ms)
{
	const Direction dir = resolve_direction(input, config_.stick_threshold);
	if (dir == current_direction_) {
		return false;
	}
	on_direction_changed(dir, timestamp_ms);
	return true;
}

void InputHistoryEngine::on_direction_changed(Direction dir,
					      int64_t timestamp_ms)
{
	if (dir == current_direction_) {
		return;
	}
	current_direction_ = dir;

	if (dir == Direction::Neutral && config_.hide_neutral) {
		return;
	}

	prune(timestamp_ms);

	std::vector<HistoryAction> active_actions = collect_held_actions();

	if (can_combine_with_latest(timestamp_ms)) {
		entries_.front().direction = dir;
		merge_actions_into_latest(active_actions);
		return;
	}

	HistoryEntry entry;
	entry.direction = dir;
	entry.buttons = std::move(active_actions);
	entry.timestamp_ms = timestamp_ms;
	entries_.push_front(std::move(entry));
	trim_to_max_entries();
}

void InputHistoryEngine::on_button_pressed(PadButton button,
					   int64_t timestamp_ms)
{
	const size_t idx = static_cast<size_t>(button);
	if (idx >= kPadButtonCount) {
		return;
	}

	// Ignore repeated press events while already held so holding never spams rows.
	if (held_buttons_[idx]) {
		return;
	}
	held_buttons_[idx] = true;

	const HistoryAction action = config_.binding_for(button);
	if (action == HistoryAction::None) {
		return;
	}

	prune(timestamp_ms);

	std::vector<HistoryAction> active_actions = collect_held_actions();

	if (can_combine_with_latest(timestamp_ms)) {
		HistoryEntry &latest = entries_.front();
		if (current_direction_ != Direction::Neutral ||
		    !config_.hide_neutral) {
			latest.direction = current_direction_;
		}
		merge_actions_into_latest(active_actions);
		return;
	}

	HistoryEntry entry;
	entry.direction = current_direction_;
	entry.buttons = std::move(active_actions);
	entry.timestamp_ms = timestamp_ms;
	entries_.push_front(std::move(entry));
	trim_to_max_entries();
}

void InputHistoryEngine::on_button_released(PadButton button, int64_t)
{
	const size_t idx = static_cast<size_t>(button);
	if (idx < kPadButtonCount) {
		held_buttons_[idx] = false;
	}
}

void InputHistoryEngine::release_all_buttons()
{
	held_buttons_.fill(false);
}

void InputHistoryEngine::prune(int64_t now_ms)
{
	if (config_.expire_seconds <= 0 || entries_.empty()) {
		return;
	}

	const int64_t expire_ms =
		static_cast<int64_t>(config_.expire_seconds) * 1000;
	entries_.erase(
		std::remove_if(entries_.begin(), entries_.end(),
			       [now_ms, expire_ms](const HistoryEntry &entry) {
				       return now_ms - entry.timestamp_ms >=
					      expire_ms;
			       }),
		entries_.end());
}

void InputHistoryEngine::clear()
{
	entries_.clear();
}

void InputHistoryEngine::reset()
{
	entries_.clear();
	current_direction_ = Direction::Neutral;
	held_buttons_.fill(false);
}

bool InputHistoryEngine::can_combine_with_latest(int64_t timestamp_ms) const
{
	if (entries_.empty()) {
		return false;
	}
	const int64_t delta = timestamp_ms - entries_.front().timestamp_ms;
	return delta >= 0 && delta <= config_.combine_window_ms;
}

std::vector<HistoryAction> InputHistoryEngine::collect_held_actions() const
{
	std::vector<HistoryAction> actions;
	for (size_t i = 0; i < kPadButtonCount; ++i) {
		if (!held_buttons_[i]) {
			continue;
		}
		const HistoryAction act =
			config_.binding_for(static_cast<PadButton>(i));
		if (act == HistoryAction::None) {
			continue;
		}
		if (std::find(actions.begin(), actions.end(), act) ==
		    actions.end()) {
			actions.push_back(act);
		}
	}
	const ControlMode mode = config_.control_mode;
	std::sort(actions.begin(), actions.end(),
		  [mode](HistoryAction a, HistoryAction b) {
			  return history_action_sort_order(mode, a) <
				 history_action_sort_order(mode, b);
		  });
	return actions;
}

void InputHistoryEngine::merge_actions_into_latest(
	const std::vector<HistoryAction> &actions)
{
	if (entries_.empty() || actions.empty()) {
		return;
	}
	HistoryEntry &latest = entries_.front();
	bool added = false;
	for (HistoryAction act : actions) {
		if (std::find(latest.buttons.begin(), latest.buttons.end(),
			      act) == latest.buttons.end()) {
			latest.buttons.push_back(act);
			added = true;
		}
	}
	if (added) {
		const ControlMode mode = config_.control_mode;
		std::sort(latest.buttons.begin(), latest.buttons.end(),
			  [mode](HistoryAction a, HistoryAction b) {
				  return history_action_sort_order(mode, a) <
					 history_action_sort_order(mode, b);
			  });
	}
}

void InputHistoryEngine::trim_to_max_entries()
{
	const size_t limit = static_cast<size_t>(config_.max_entries);
	while (entries_.size() > limit) {
		entries_.pop_back();
	}
}

} // namespace ofg
