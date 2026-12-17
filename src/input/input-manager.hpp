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

#include "input/gamepad-thread.hpp"
#include "input/input-state.hpp"
#include "input/raw-input-thread.hpp"
#include "logic/gamepad-demand-logic.hpp"
#include "logic/input-history-logic.hpp"

#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace ofg {

enum class GamepadHistoryEventType {
	DirectionChanged,
	ButtonPressed,
	ButtonReleased,
	DeviceReset,
};

struct GamepadHistoryEvent {
	uint32_t instance_id = 0;
	bool is_primary = false;
	int64_t timestamp_ms = 0;
	GamepadHistoryEventType type =
		GamepadHistoryEventType::DirectionChanged;
	PadButton button = PadButton::South;
	DirectionInput direction_input{};
};

struct MouseMotionTotals {
	int64_t x = 0;
	int64_t y = 0;
};

class InputManager {
public:
	static InputManager &instance();
	static int64_t now_ms();

	InputManager(const InputManager &) = delete;
	InputManager &operator=(const InputManager &) = delete;

	// Keyboard / mouse (Raw Input) thread: one reference per source.
	void acquire();
	void release();

	// Gamepad (SDL3) thread: one reference per source that actually uses a
	// gamepad (overlay source with a "gamepad" skin, or history source).
	// The thread runs only while at least one reference is held.
	void acquire_gamepad();
	void release_gamepad();

	// Stops all input threads. Called from obs_module_unload().
	void shutdown();

	// Copies the current state into out (plain data copy, no allocation).
	void snapshot(InputState &out) const;
	// Lock-free cumulative relative mouse movement totals (in raw counts).
	MouseMotionTotals mouse_motion_totals() const;
	std::vector<GamepadInfo> list_gamepads() const;

	uint64_t subscribe_history_events();
	void unsubscribe_history_events(uint64_t subscriber_id);
	void drain_history_events(uint64_t subscriber_id,
				  std::vector<GamepadHistoryEvent> &out_events);

	void add_debug_log_ref();
	void remove_debug_log_ref();
	bool is_debug_log_enabled() const;

private:
	struct AxisLogState {
		StickAxis left_stick{};
		StickAxis right_stick{};
		float left_trigger = 0.0f;
		float right_trigger = 0.0f;
	};

	static constexpr size_t kMaxQueuedHistoryEvents = 1024;

	InputManager() = default;
	~InputManager();

	void on_button(const char *input_name, bool pressed);
	void on_wheel(bool up);
	void on_mouse_move(int32_t dx, int32_t dy);

	void on_gamepad_added(uint32_t instance_id, const std::string &name);
	void on_gamepad_removed(uint32_t instance_id);
	void on_gamepad_button(uint32_t instance_id, const char *input_name,
			       bool pressed);
	void on_gamepad_axis(uint32_t instance_id, GamepadAxis axis,
			     float value);

	void push_history_event(const GamepadHistoryEvent &ev);

	void start_raw_input_locked();
	void start_gamepad_locked();

	std::mutex lifecycle_mutex_;
	uint32_t ref_count_ = 0;
	SharedUseCount gamepad_uses_; // sources that need the gamepad thread
	RawInputThread raw_input_thread_;
	GamepadThread gamepad_thread_;

	mutable std::mutex state_mutex_;
	InputState state_;
	std::vector<GamepadInfo> gamepad_infos_; // names, same order as state_
	std::unordered_map<uint32_t, AxisLogState> axis_log_states_;

	std::mutex history_mutex_;
	uint64_t next_subscriber_id_ = 1;
	std::unordered_map<uint64_t, std::deque<GamepadHistoryEvent>>
		history_queues_;

	std::atomic<int64_t> mouse_total_x_{0};
	std::atomic<int64_t> mouse_total_y_{0};
	std::atomic<int> debug_log_count_{0};
};

} // namespace ofg
