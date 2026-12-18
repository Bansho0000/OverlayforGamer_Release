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
#include <initializer_list>
#include <iterator>

namespace ofg {

namespace {

// Combo bindings in list order (specification 0.6.0, 4.10).
constexpr HistoryAction kClassicComboActions[] = {
	HistoryAction::LP_LK, HistoryAction::MP_MK,    HistoryAction::HP_HK,
	HistoryAction::LP_MP, HistoryAction::LP_HP,    HistoryAction::MP_HP,
	HistoryAction::LP_MP_HP, HistoryAction::LK_MK, HistoryAction::LK_HK,
	HistoryAction::MK_HK, HistoryAction::LK_MK_HK,
};
constexpr HistoryAction kModernComboActions[] = {
	HistoryAction::L_M, HistoryAction::L_H,   HistoryAction::M_H,
	HistoryAction::L_M_H, HistoryAction::H_SP,
};
constexpr HistoryAction kComboActions[] = {
	HistoryAction::LP_LK, HistoryAction::MP_MK,    HistoryAction::HP_HK,
	HistoryAction::LP_MP, HistoryAction::LP_HP,    HistoryAction::MP_HP,
	HistoryAction::LP_MP_HP, HistoryAction::LK_MK, HistoryAction::LK_HK,
	HistoryAction::MK_HK, HistoryAction::LK_MK_HK, HistoryAction::L_M,
	HistoryAction::L_H,   HistoryAction::M_H,      HistoryAction::L_M_H,
	HistoryAction::H_SP,
};

template <size_t N>
bool contains_action(const HistoryAction (&list)[N], HistoryAction action)
{
	for (HistoryAction a : list) {
		if (a == action) {
			return true;
		}
	}
	return false;
}

ExpandedHistoryAction make_expanded(std::initializer_list<HistoryAction> parts)
{
	ExpandedHistoryAction out;
	for (HistoryAction part : parts) {
		if (out.count < kMaxExpandedActions) {
			out.actions[out.count++] = part;
		}
	}
	return out;
}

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

int frames_from_duration_ms(int64_t ms)
{
	if (ms <= 0) {
		return 1;
	}
	// Any duration at or above this is already past the maximum; checking
	// first also keeps ms * 60 from overflowing.
	constexpr int64_t kSaturateMs =
		(static_cast<int64_t>(kMaxHistoryFrameCount) + 1) * 1000 /
		kHistoryFramesPerSecond;
	if (ms >= kSaturateMs) {
		return kMaxHistoryFrameCount;
	}
	const int64_t frames = (ms * kHistoryFramesPerSecond + 500) / 1000;
	return static_cast<int>(std::clamp<int64_t>(
		frames, 1, static_cast<int64_t>(kMaxHistoryFrameCount)));
}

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

int numpad_digit(Direction dir)
{
	switch (dir) {
	case Direction::Up:
		return 8;
	case Direction::UpRight:
		return 9;
	case Direction::Right:
		return 6;
	case Direction::DownRight:
		return 3;
	case Direction::Down:
		return 2;
	case Direction::DownLeft:
		return 1;
	case Direction::Left:
		return 4;
	case Direction::UpLeft:
		return 7;
	case Direction::Neutral:
	default:
		return 5;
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
	case PadButton::Back:
		return "pad.back";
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
	if (key == "pad.back") {
		out_button = PadButton::Back;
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
	case HistoryAction::LP_LK:
		return "LP+LK";
	case HistoryAction::MP_MK:
		return "MP+MK";
	case HistoryAction::HP_HK:
		return "HP+HK";
	case HistoryAction::LP_MP:
		return "LP+MP";
	case HistoryAction::LP_HP:
		return "LP+HP";
	case HistoryAction::MP_HP:
		return "MP+HP";
	case HistoryAction::LP_MP_HP:
		return "LP+MP+HP";
	case HistoryAction::LK_MK:
		return "LK+MK";
	case HistoryAction::LK_HK:
		return "LK+HK";
	case HistoryAction::MK_HK:
		return "MK+HK";
	case HistoryAction::LK_MK_HK:
		return "LK+MK+HK";
	case HistoryAction::L_M:
		return "L+M";
	case HistoryAction::L_H:
		return "L+H";
	case HistoryAction::M_H:
		return "M+H";
	case HistoryAction::L_M_H:
		return "L+M+H";
	case HistoryAction::H_SP:
		return "H+SP";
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
	for (HistoryAction combo : kComboActions) {
		if (key == history_action_to_key(combo)) {
			out_action = combo;
			return true;
		}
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
	if (action == HistoryAction::None) {
		return true;
	}
	// Classic has no dedicated Parry / Impact / Throw buttons in SF6, only
	// combos (specification 0.6.0, 4.11), so DP / DI / THROW are modern only.
	if (mode == ControlMode::Classic) {
		return action == HistoryAction::LP ||
		       action == HistoryAction::MP ||
		       action == HistoryAction::HP ||
		       action == HistoryAction::LK ||
		       action == HistoryAction::MK ||
		       action == HistoryAction::HK ||
		       contains_action(kClassicComboActions, action);
	}
	return action == HistoryAction::L || action == HistoryAction::M ||
	       action == HistoryAction::H || action == HistoryAction::SP ||
	       action == HistoryAction::AUTO || action == HistoryAction::DP ||
	       action == HistoryAction::DI || action == HistoryAction::THROW ||
	       contains_action(kModernComboActions, action);
}

const std::vector<HistoryAction> &available_actions_for_mode(ControlMode mode)
{
	static const std::vector<HistoryAction> kClassicActions = [] {
		std::vector<HistoryAction> list = {
			HistoryAction::None,  HistoryAction::LP,
			HistoryAction::MP,    HistoryAction::HP,
			HistoryAction::LK,    HistoryAction::MK,
			HistoryAction::HK,
		};
		list.insert(list.end(), std::begin(kClassicComboActions),
			    std::end(kClassicComboActions));
		return list;
	}();
	static const std::vector<HistoryAction> kModernActions = [] {
		std::vector<HistoryAction> list = {
			HistoryAction::None, HistoryAction::L,
			HistoryAction::M,    HistoryAction::H,
			HistoryAction::SP,   HistoryAction::AUTO,
			HistoryAction::DP,   HistoryAction::DI,
			HistoryAction::THROW,
		};
		list.insert(list.end(), std::begin(kModernComboActions),
			    std::end(kModernComboActions));
		return list;
	}();
	return mode == ControlMode::Classic ? kClassicActions : kModernActions;
}

bool ExpandedHistoryAction::contains(HistoryAction action) const
{
	for (size_t i = 0; i < count; ++i) {
		if (actions[i] == action) {
			return true;
		}
	}
	return false;
}

ExpandedHistoryAction expand_history_action(HistoryAction action)
{
	using A = HistoryAction;
	switch (action) {
	case A::None:
		return ExpandedHistoryAction{};
	case A::LP_LK:
		return make_expanded({A::LP, A::LK});
	case A::MP_MK:
		return make_expanded({A::MP, A::MK});
	case A::HP_HK:
		return make_expanded({A::HP, A::HK});
	case A::LP_MP:
		return make_expanded({A::LP, A::MP});
	case A::LP_HP:
		return make_expanded({A::LP, A::HP});
	case A::MP_HP:
		return make_expanded({A::MP, A::HP});
	case A::LP_MP_HP:
		return make_expanded({A::LP, A::MP, A::HP});
	case A::LK_MK:
		return make_expanded({A::LK, A::MK});
	case A::LK_HK:
		return make_expanded({A::LK, A::HK});
	case A::MK_HK:
		return make_expanded({A::MK, A::HK});
	case A::LK_MK_HK:
		return make_expanded({A::LK, A::MK, A::HK});
	case A::L_M:
		return make_expanded({A::L, A::M});
	case A::L_H:
		return make_expanded({A::L, A::H});
	case A::M_H:
		return make_expanded({A::M, A::H});
	case A::L_M_H:
		return make_expanded({A::L, A::M, A::H});
	case A::H_SP:
		return make_expanded({A::H, A::SP});
	default:
		return make_expanded({action});
	}
}

HistoryAction migrate_classic_action(HistoryAction action)
{
	switch (action) {
	case HistoryAction::DP:
		return HistoryAction::MP_MK;
	case HistoryAction::DI:
		return HistoryAction::HP_HK;
	case HistoryAction::THROW:
		return HistoryAction::LP_LK;
	default:
		return action;
	}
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
			HistoryAction::HP_HK;
		bindings[static_cast<size_t>(PadButton::LT)] =
			HistoryAction::MP_MK;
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
		// No row is made, but the newest row's direction stopped lasting.
		update_latest_end(timestamp_ms);
		return;
	}

	prune(timestamp_ms);

	std::vector<HistoryAction> active_actions = collect_held_actions();

	if (can_combine_with_latest(timestamp_ms)) {
		HistoryEntry &latest = entries_.front();
		latest.direction = dir;
		merge_actions_into_latest(active_actions);
		latest.end_ms = -1;
		update_latest_end(timestamp_ms);
		return;
	}

	end_latest(timestamp_ms);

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
		latest.end_ms = -1;
		update_latest_end(timestamp_ms);
		return;
	}

	end_latest(timestamp_ms);

	HistoryEntry entry;
	entry.direction = current_direction_;
	entry.buttons = std::move(active_actions);
	entry.timestamp_ms = timestamp_ms;
	entries_.push_front(std::move(entry));
	trim_to_max_entries();
}

void InputHistoryEngine::on_button_released(PadButton button,
					    int64_t timestamp_ms)
{
	const size_t idx = static_cast<size_t>(button);
	if (idx < kPadButtonCount) {
		held_buttons_[idx] = false;
		update_latest_end(timestamp_ms);
	}
}

void InputHistoryEngine::release_all_buttons(int64_t timestamp_ms)
{
	held_buttons_.fill(false);
	update_latest_end(timestamp_ms);
}

int InputHistoryEngine::frame_count(size_t index, int64_t now_ms) const
{
	if (index >= entries_.size()) {
		return 0;
	}
	const HistoryEntry &entry = entries_[index];
	const int64_t end = entry.end_ms >= 0 ? entry.end_ms : now_ms;
	return frames_from_duration_ms(end - entry.timestamp_ms);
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
		// A combo binding adds each of its parts; the same action is
		// added only once.
		const ExpandedHistoryAction parts = expand_history_action(
			config_.binding_for(static_cast<PadButton>(i)));
		for (HistoryAction act : parts) {
			if (std::find(actions.begin(), actions.end(), act) ==
			    actions.end()) {
				actions.push_back(act);
			}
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

void InputHistoryEngine::end_latest(int64_t timestamp_ms)
{
	if (entries_.empty()) {
		return;
	}
	HistoryEntry &latest = entries_.front();
	if (latest.end_ms < 0) {
		latest.end_ms = timestamp_ms;
	}
}

void InputHistoryEngine::update_latest_end(int64_t timestamp_ms)
{
	if (entries_.empty()) {
		return;
	}
	HistoryEntry &latest = entries_.front();
	if (latest.end_ms >= 0) {
		return;
	}
	// Every row starts with the direction held at that time, so a different
	// current direction means the row's direction was let go or changed.
	const bool direction_gone = latest.direction != current_direction_;
	const bool buttons_gone = !latest.buttons.empty() &&
				  !is_any_action_held(latest.buttons);
	if (direction_gone || buttons_gone) {
		latest.end_ms = timestamp_ms;
	}
}

bool InputHistoryEngine::is_any_action_held(
	const std::vector<HistoryAction> &actions) const
{
	for (size_t i = 0; i < kPadButtonCount; ++i) {
		if (!held_buttons_[i]) {
			continue;
		}
		// A held combo button keeps the row going if any of its parts
		// is in the row.
		const ExpandedHistoryAction parts = expand_history_action(
			config_.binding_for(static_cast<PadButton>(i)));
		for (HistoryAction act : parts) {
			if (std::find(actions.begin(), actions.end(), act) !=
			    actions.end()) {
				return true;
			}
		}
	}
	return false;
}

} // namespace ofg
