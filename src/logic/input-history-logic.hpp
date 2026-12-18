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
	// 0.6.0: Back (Xbox View / PS4 SHARE / PS5 Create / Switch -).
	Back,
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
	// Dedicated Parry / Impact / Throw buttons. Modern only since 0.6.0
	// (classic uses combos; see migrate_classic_action()).
	DP,
	DI,
	THROW,
	// 0.6.0: combo bindings (specification 0.6.0, 4.10). One pad button
	// bound to a combo acts as pressing all of its parts. History rows
	// never contain these values: they are split with
	// expand_history_action().
	// Classic combos
	LP_LK,
	MP_MK,
	HP_HK,
	LP_MP,
	LP_HP,
	MP_HP,
	LP_MP_HP,
	LK_MK,
	LK_HK,
	MK_HK,
	LK_MK_HK,
	// Modern combos
	L_M,
	L_H,
	M_H,
	L_M_H,
	H_SP,
};

// Most parts a combo binding can have (e.g. LP+MP+HP).
constexpr size_t kMaxExpandedActions = 3;

// The parts of one binding, in display order. Fixed size, no allocation.
struct ExpandedHistoryAction {
	std::array<HistoryAction, kMaxExpandedActions> actions{};
	size_t count = 0;

	const HistoryAction *begin() const { return actions.data(); }
	const HistoryAction *end() const { return actions.data() + count; }
	bool empty() const { return count == 0; }
	bool contains(HistoryAction action) const;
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

// Frame count of a history row (specification 0.6.0, 4.5).
constexpr int kHistoryFramesPerSecond = 60;
constexpr int kMaxHistoryFrameCount = 99;

// Converts a duration in milliseconds to frames at kHistoryFramesPerSecond,
// rounded to the nearest frame and clamped to [1, kMaxHistoryFrameCount].
// Negative durations give 1.
int frames_from_duration_ms(int64_t ms);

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

// Numpad notation: Up 8, UpRight 9, Right 6, DownRight 3, Down 2, DownLeft 1,
// Left 4, UpLeft 7, Neutral 5.
int numpad_digit(Direction dir);

// PadButton helpers.
const char *pad_button_to_key(PadButton button);
bool pad_button_from_key(std::string_view key, PadButton &out_button);

// HistoryAction helpers.
const char *history_action_to_key(HistoryAction action);
bool history_action_from_key(std::string_view key, HistoryAction &out_action);
int history_action_sort_order(ControlMode mode, HistoryAction action);
bool is_action_valid_for_mode(ControlMode mode, HistoryAction action);
const std::vector<HistoryAction> &available_actions_for_mode(ControlMode mode);

// Splits a binding into the actions shown in a history row: a combo gives
// its parts in order (e.g. LP_MP -> LP, MP), a single action gives itself,
// None gives nothing.
ExpandedHistoryAction expand_history_action(HistoryAction action);

// Classic bindings saved before 0.6.0 may hold DP / DI / THROW, which are no
// longer classic choices (specification 0.6.0, 4.11). Returns the combo with
// the same meaning (DP -> MP_MK, DI -> HP_HK, THROW -> LP_LK); any other
// action is returned unchanged.
HistoryAction migrate_classic_action(HistoryAction action);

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
	// Time the row started.
	int64_t timestamp_ms = 0;
	// Time the row's input stopped lasting, or -1 while it is still going
	// on. Only the newest row can be ongoing.
	int64_t end_ms = -1;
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
	// without adding a new history row). Ends the newest row when none of
	// its actions is held any more.
	void on_button_released(PadButton button, int64_t timestamp_ms);

	// Marks all buttons as released at timestamp_ms without adding or
	// removing rows (same end judgement as on_button_released).
	void release_all_buttons(int64_t timestamp_ms);

	// Removes entries that have exceeded config_.expire_seconds at now_ms.
	void prune(int64_t now_ms);

	// Clears history entries while keeping the current direction and held state.
	void clear();

	// Clears history entries and resets current direction and held buttons.
	void reset();

	Direction current_direction() const { return current_direction_; }

	// Entries are ordered newest-first (index 0 is the most recent entry).
	const std::deque<HistoryEntry> &entries() const { return entries_; }

	// Frame count (1..kMaxHistoryFrameCount) of entries()[index]: from its
	// start to its end, or to now_ms while it is still going on. Returns 0
	// when index is out of range.
	int frame_count(size_t index, int64_t now_ms) const;

private:
	bool can_combine_with_latest(int64_t timestamp_ms) const;
	std::vector<HistoryAction> collect_held_actions() const;
	void merge_actions_into_latest(
		const std::vector<HistoryAction> &actions);
	void trim_to_max_entries();
	// Ends the newest row at timestamp_ms if it is still going on.
	void end_latest(int64_t timestamp_ms);
	// Ends the newest row at timestamp_ms if it is ongoing and its input
	// no longer lasts (direction differs, or none of its actions is held).
	void update_latest_end(int64_t timestamp_ms);
	bool is_any_action_held(const std::vector<HistoryAction> &actions) const;

	HistoryConfig config_{};
	Direction current_direction_ = Direction::Neutral;
	std::array<bool, kPadButtonCount> held_buttons_{};
	std::deque<HistoryEntry> entries_;
};

} // namespace ofg
