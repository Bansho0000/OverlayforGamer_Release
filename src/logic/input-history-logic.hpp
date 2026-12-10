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

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string_view>
#include <vector>

namespace ofg {

enum class Direction {
	Neutral,
	Up,
	UpRight,
	Right,
	DownRight,
	Down,
	DownLeft,
	Left,
	UpLeft,
};

struct DirectionInput {
	float stick_x = 0.0f;
	float stick_y = 0.0f;
	bool dpad_up = false;
	bool dpad_down = false;
	bool dpad_left = false;
	bool dpad_right = false;
};

enum class ControlMode {
	Classic,
	Modern,
};

enum class PadButton : size_t {
	South = 0,
	East,
	West,
	North,
	LB,
	RB,
	LT,
	RT,
	L3,
	R3,
	Count,
};

constexpr size_t kPadButtonCount = static_cast<size_t>(PadButton::Count);

enum class HistoryAction {
	None,
	// Classic
	LP,
	MP,
	HP,
	LK,
	MK,
	HK,
	// Modern
	L,
	M,
	H,
	SP,
	AUTO,
	// Common
	DP,
	DI,
	THROW,
};

using ButtonBindings = std::array<HistoryAction, kPadButtonCount>;

// Default limits from specification 8.5.
constexpr int kMinHistoryEntries = 1;
constexpr int kMaxHistoryEntries = 30;
constexpr int kDefaultHistoryEntries = 12;

constexpr float kMinStickThreshold = 0.20f;
constexpr float kMaxStickThreshold = 0.90f;
constexpr float kDefaultStickThreshold = 0.50f;

constexpr int kMinCombineWindowMs = 0;
constexpr int kMaxCombineWindowMs = 100;
constexpr int kDefaultCombineWindowMs = 33;

constexpr int kMinExpireSeconds = 0;
constexpr int kMaxExpireSeconds = 30;
constexpr int kDefaultExpireSeconds = 0;

// Direction helpers.
Direction resolve_direction(const DirectionInput &input,
			    float stick_threshold = kDefaultStickThreshold);
float direction_rotation_degrees(Direction dir);

// True if moving the stick from (prev_x, prev_y) to (x, y) can change the
// result of resolve_direction() for at least one stick threshold in
// [kMinStickThreshold, kMaxStickThreshold]. Used to skip history events for
// small stick movements that can never change the direction.
bool stick_move_may_change_direction(float prev_x, float prev_y, float x,
				     float y);
const char *direction_to_string(Direction dir);

// PadButton helpers.
const char *pad_button_to_key(PadButton button);
bool pad_button_from_key(std::string_view key, PadButton &out_button);

// HistoryAction helpers.
const char *history_action_to_key(HistoryAction action);
bool history_action_from_key(std::string_view key, HistoryAction &out_action);
int history_action_sort_order(ControlMode mode, HistoryAction action);
bool is_action_valid_for_mode(ControlMode mode, HistoryAction action);
const std::vector<HistoryAction> &available_actions_for_mode(ControlMode mode);

// Default button bindings per control mode (specification 8.4).
ButtonBindings default_bindings(ControlMode mode);

struct HistoryConfig {
	int max_entries = kDefaultHistoryEntries;
	float stick_threshold = kDefaultStickThreshold;
	int combine_window_ms = kDefaultCombineWindowMs;
	bool hide_neutral = true;
	int expire_seconds = kDefaultExpireSeconds;
	ControlMode control_mode = ControlMode::Classic;
	ButtonBindings classic_bindings = default_bindings(ControlMode::Classic);
	ButtonBindings modern_bindings = default_bindings(ControlMode::Modern);

	HistoryAction binding_for(PadButton button) const;
	void set_binding(ControlMode mode, PadButton button,
			 HistoryAction action);
	void reset_bindings(ControlMode mode);
};

struct HistoryEntry {
	Direction direction = Direction::Neutral;
	std::vector<HistoryAction> buttons;
	int64_t timestamp_ms = 0;
};

class InputHistoryEngine {
public:
	InputHistoryEngine();
	explicit InputHistoryEngine(const HistoryConfig &config);

	void set_config(const HistoryConfig &config);
	const HistoryConfig &config() const { return config_; }

	// Evaluates DirectionInput with config_.stick_threshold and delegates to
	// on_direction_changed(). Returns true if the resolved direction changed.
	bool update_direction(const DirectionInput &input,
			      int64_t timestamp_ms);

	// Handles a direction change at timestamp_ms.
	void on_direction_changed(Direction dir, int64_t timestamp_ms);

	// Handles a button press event at timestamp_ms. Held buttons remain
	// included on subsequent press/direction rows until released, without
	// generating repeated rows while held.
	void on_button_pressed(PadButton button, int64_t timestamp_ms);

	// Handles a button release event at timestamp_ms (updates held state
	// without adding a new history row).
	void on_button_released(PadButton button, int64_t timestamp_ms);

	// Marks all buttons as released without adding or removing rows.
	void release_all_buttons();

	// Removes entries that have exceeded config_.expire_seconds at now_ms.
	void prune(int64_t now_ms);

	// Clears history entries while keeping the current direction and held state.
	void clear();

	// Clears history entries and resets current direction and held buttons.
	void reset();

	Direction current_direction() const { return current_direction_; }

	// Entries are ordered newest-first (index 0 is the most recent entry).
	const std::deque<HistoryEntry> &entries() const { return entries_; }

private:
	bool can_combine_with_latest(int64_t timestamp_ms) const;
	std::vector<HistoryAction> collect_held_actions() const;
	void merge_actions_into_latest(
		const std::vector<HistoryAction> &actions);
	void trim_to_max_entries();

	HistoryConfig config_{};
	Direction current_direction_ = Direction::Neutral;
	std::array<bool, kPadButtonCount> held_buttons_{};
	std::deque<HistoryEntry> entries_;
};

} // namespace ofg
