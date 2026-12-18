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

#include "input/input-manager.hpp"

#include <util/base.h>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace ofg {

namespace {

constexpr float kAxisLogStep = 0.10f;

bool is_dpad_slot(PadSlot slot)
{
	return slot == PadSlot::DpadUp || slot == PadSlot::DpadDown ||
	       slot == PadSlot::DpadLeft || slot == PadSlot::DpadRight;
}

bool is_keyboard_direction_key(std::string_view name)
{
	return name == "key.Up" || name == "key.Down" || name == "key.Left" ||
	       name == "key.Right";
}

bool map_keyboard_to_pad_button(std::string_view name, PadButton &out_button)
{
	if (name == "key.A") {
		out_button = PadButton::West;
		return true;
	}
	if (name == "key.S") {
		out_button = PadButton::North;
		return true;
	}
	if (name == "key.D") {
		out_button = PadButton::RB;
		return true;
	}
	if (name == "key.Z") {
		out_button = PadButton::South;
		return true;
	}
	if (name == "key.X") {
		out_button = PadButton::East;
		return true;
	}
	if (name == "key.C") {
		out_button = PadButton::RT;
		return true;
	}
	if (name == "key.Q") {
		out_button = PadButton::LB;
		return true;
	}
	if (name == "key.W") {
		out_button = PadButton::LT;
		return true;
	}
	if (name == "key.E") {
		out_button = PadButton::L3;
		return true;
	}
	if (name == "key.R") {
		out_button = PadButton::R3;
		return true;
	}
	if (name == "key.V") {
		out_button = PadButton::Back;
		return true;
	}
	return false;
}

DirectionInput build_keyboard_direction_input(const InputState &state)
{
	static const InputRef kUp = resolve_input_ref("key.Up");
	static const InputRef kDown = resolve_input_ref("key.Down");
	static const InputRef kLeft = resolve_input_ref("key.Left");
	static const InputRef kRight = resolve_input_ref("key.Right");

	auto is_down = [&](const InputRef &ref) {
		return ref.kind == InputRefKind::Button &&
		       ref.index < kMaxButtonInputs &&
		       state.buttons.test(ref.index);
	};

	DirectionInput dir;
	dir.dpad_up = is_down(kUp);
	dir.dpad_down = is_down(kDown);
	dir.dpad_left = is_down(kLeft);
	dir.dpad_right = is_down(kRight);
	return dir;
}

DirectionInput build_direction_input(const GamepadState &gp)
{
	DirectionInput dir;
	dir.stick_x = gp.left_stick.x;
	dir.stick_y = gp.left_stick.y;
	dir.dpad_up = gp.is_button_pressed(PadSlot::DpadUp);
	dir.dpad_down = gp.is_button_pressed(PadSlot::DpadDown);
	dir.dpad_left = gp.is_button_pressed(PadSlot::DpadLeft);
	dir.dpad_right = gp.is_button_pressed(PadSlot::DpadRight);
	return dir;
}

bool should_log_scalar(float current, float last)
{
	if (std::fabs(current - last) >= kAxisLogStep) {
		return true;
	}
	if ((current == 0.0f && last != 0.0f) ||
	    (current == 1.0f && last != 1.0f)) {
		return true;
	}
	return false;
}

bool should_log_stick(StickAxis current, StickAxis last)
{
	if (std::fabs(current.x - last.x) >= kAxisLogStep ||
	    std::fabs(current.y - last.y) >= kAxisLogStep) {
		return true;
	}
	if ((current.x == 0.0f && last.x != 0.0f) ||
	    (current.y == 0.0f && last.y != 0.0f)) {
		return true;
	}
	return false;
}

} // namespace

InputManager &InputManager::instance()
{
	static InputManager manager;
	return manager;
}

int64_t InputManager::now_ms()
{
	return std::chrono::duration_cast<std::chrono::milliseconds>(
		       std::chrono::steady_clock::now().time_since_epoch())
		.count();
}

// Threads must already be stopped by shutdown() (called from
// obs_module_unload). Joining threads here would run while Windows unloads
// the DLL, which can hang OBS on exit.
InputManager::~InputManager() = default;

void InputManager::shutdown()
{
	std::lock_guard<std::mutex> lock(lifecycle_mutex_);
	if (ref_count_ != 0 || gamepad_uses_.count() != 0) {
		blog(LOG_WARNING,
		     "[overlay-for-gamer] shutdown with %u source(s) still holding input (gamepad: %u)",
		     static_cast<unsigned int>(ref_count_),
		     static_cast<unsigned int>(gamepad_uses_.count()));
	}
	ref_count_ = 0;
	gamepad_uses_.reset();
	gamepad_thread_.stop();
	raw_input_thread_.stop();

	std::lock_guard<std::mutex> state_lock(state_mutex_);
	state_.clear_keyboard_mouse();
	state_.clear_gamepads();
	gamepad_infos_.clear();
	axis_log_states_.clear();
}

void InputManager::start_raw_input_locked()
{
	if (raw_input_thread_.is_running()) {
		return;
	}

	{
		std::lock_guard<std::mutex> state_lock(state_mutex_);
		state_.clear_keyboard_mouse();
	}

	RawInputCallbacks raw_callbacks;
	raw_callbacks.on_button = [this](const char *name, bool pressed) {
		on_button(name, pressed);
	};
	raw_callbacks.on_wheel = [this](bool up) { on_wheel(up); };
	raw_callbacks.on_mouse_move = [this](int32_t dx, int32_t dy) {
		on_mouse_move(dx, dy);
	};
	if (!raw_input_thread_.start(std::move(raw_callbacks))) {
		blog(LOG_ERROR,
		     "[overlay-for-gamer] Could not start keyboard/mouse input; will retry when a source is added");
	}
}

void InputManager::start_gamepad_locked()
{
	if (gamepad_thread_.is_running()) {
		return;
	}

	{
		std::lock_guard<std::mutex> state_lock(state_mutex_);
		state_.clear_gamepads();
		gamepad_infos_.clear();
		axis_log_states_.clear();
	}

	GamepadCallbacks gp_callbacks;
	gp_callbacks.on_added = [this](uint32_t instance_id,
				       const std::string &name) {
		on_gamepad_added(instance_id, name);
	};
	gp_callbacks.on_removed = [this](uint32_t instance_id) {
		on_gamepad_removed(instance_id);
	};
	gp_callbacks.on_button = [this](uint32_t instance_id,
					const char *input_name, bool pressed) {
		on_gamepad_button(instance_id, input_name, pressed);
	};
	gp_callbacks.on_axis = [this](uint32_t instance_id, GamepadAxis axis,
				      float value) {
		on_gamepad_axis(instance_id, axis, value);
	};
	if (!gamepad_thread_.start(std::move(gp_callbacks))) {
		blog(LOG_ERROR,
		     "[overlay-for-gamer] Could not start gamepad input; will retry when a gamepad source is added or its skin is changed");
	}
}

void InputManager::acquire()
{
	std::lock_guard<std::mutex> lock(lifecycle_mutex_);
	++ref_count_;
	start_raw_input_locked();
}

void InputManager::release()
{
	std::lock_guard<std::mutex> lock(lifecycle_mutex_);
	if (ref_count_ == 0) {
		return;
	}
	--ref_count_;
	if (ref_count_ == 0) {
		raw_input_thread_.stop();
		std::lock_guard<std::mutex> state_lock(state_mutex_);
		state_.clear_keyboard_mouse();
	}
}

void InputManager::acquire_gamepad()
{
	std::lock_guard<std::mutex> lock(lifecycle_mutex_);
	gamepad_uses_.add();
	start_gamepad_locked();
}

void InputManager::release_gamepad()
{
	std::lock_guard<std::mutex> lock(lifecycle_mutex_);
	if (gamepad_uses_.remove()) {
		gamepad_thread_.stop();
		std::lock_guard<std::mutex> state_lock(state_mutex_);
		state_.clear_gamepads();
		gamepad_infos_.clear();
		axis_log_states_.clear();
	}
}

void InputManager::snapshot(InputState &out) const
{
	std::lock_guard<std::mutex> lock(state_mutex_);
	out = state_;
}

MouseMotionTotals InputManager::mouse_motion_totals() const
{
	MouseMotionTotals totals;
	totals.x = mouse_total_x_.load(std::memory_order_relaxed);
	totals.y = mouse_total_y_.load(std::memory_order_relaxed);
	return totals;
}

std::vector<GamepadInfo> InputManager::list_gamepads() const
{
	std::lock_guard<std::mutex> lock(state_mutex_);
	return gamepad_infos_;
}

uint64_t InputManager::subscribe_history_events()
{
	std::lock_guard<std::mutex> lock(history_mutex_);
	const uint64_t id = next_subscriber_id_++;
	history_queues_.emplace(id, std::deque<GamepadHistoryEvent>{});
	return id;
}

void InputManager::unsubscribe_history_events(uint64_t subscriber_id)
{
	if (subscriber_id == 0) {
		return;
	}
	std::lock_guard<std::mutex> lock(history_mutex_);
	history_queues_.erase(subscriber_id);
}

void InputManager::drain_history_events(
	uint64_t subscriber_id, std::vector<GamepadHistoryEvent> &out_events)
{
	out_events.clear();
	if (subscriber_id == 0) {
		return;
	}

	std::lock_guard<std::mutex> lock(history_mutex_);
	auto it = history_queues_.find(subscriber_id);
	if (it == history_queues_.end() || it->second.empty()) {
		return;
	}

	auto &queue = it->second;
	out_events.reserve(queue.size());
	while (!queue.empty()) {
		out_events.push_back(std::move(queue.front()));
		queue.pop_front();
	}
}

void InputManager::push_history_event(const GamepadHistoryEvent &ev)
{
	std::lock_guard<std::mutex> lock(history_mutex_);
	if (history_queues_.empty()) {
		return;
	}
	for (auto &kv : history_queues_) {
		auto &queue = kv.second;
		if (queue.size() >= kMaxQueuedHistoryEvents) {
			queue.pop_front();
		}
		queue.push_back(ev);
	}
}

void InputManager::add_debug_log_ref()
{
	debug_log_count_.fetch_add(1, std::memory_order_relaxed);
}

void InputManager::remove_debug_log_ref()
{
	int current = debug_log_count_.load(std::memory_order_relaxed);
	while (current > 0 &&
	       !debug_log_count_.compare_exchange_weak(
		       current, current - 1, std::memory_order_relaxed)) {
	}
}

bool InputManager::is_debug_log_enabled() const
{
	return debug_log_count_.load(std::memory_order_relaxed) > 0;
}

void InputManager::on_button(const char *input_name, bool pressed)
{
	if (!input_name) {
		return;
	}

	const InputRef ref = resolve_input_ref(input_name);
	if (ref.kind != InputRefKind::Button) {
		return;
	}

	bool changed = false;
	bool emit_history = false;
	GamepadHistoryEvent history_ev;

	{
		std::lock_guard<std::mutex> lock(state_mutex_);
		changed = state_.set_pressed(ref.index, pressed);
		if (changed) {
			const std::string_view key_sv(input_name);
			if (is_keyboard_direction_key(key_sv)) {
				history_ev.instance_id = kGamepadKeyboard;
				history_ev.is_primary = false;
				history_ev.timestamp_ms = now_ms();
				history_ev.type =
					GamepadHistoryEventType::DirectionChanged;
				history_ev.direction_input =
					build_keyboard_direction_input(state_);
				emit_history = true;
			} else {
				PadButton btn = PadButton::South;
				if (map_keyboard_to_pad_button(key_sv, btn)) {
					history_ev.instance_id =
						kGamepadKeyboard;
					history_ev.is_primary = false;
					history_ev.timestamp_ms = now_ms();
					history_ev.type =
						pressed ? GamepadHistoryEventType::
								  ButtonPressed
							: GamepadHistoryEventType::
								  ButtonReleased;
					history_ev.button = btn;
					emit_history = true;
				}
			}
		}
	}

	if (emit_history) {
		push_history_event(history_ev);
	}

	if (changed && is_debug_log_enabled()) {
		blog(LOG_INFO, "[overlay-for-gamer] input: %s %s", input_name,
		     pressed ? "down" : "up");
	}
}

void InputManager::on_wheel(bool up)
{
	{
		std::lock_guard<std::mutex> lock(state_mutex_);
		if (up) {
			state_.trigger_wheel_up();
		} else {
			state_.trigger_wheel_down();
		}
	}

	if (is_debug_log_enabled()) {
		blog(LOG_INFO, "[overlay-for-gamer] input: %s down",
		     up ? "mouse.wheel_up" : "mouse.wheel_down");
	}
}

void InputManager::on_mouse_move(int32_t dx, int32_t dy)
{
	if (dx != 0) {
		mouse_total_x_.fetch_add(dx, std::memory_order_relaxed);
	}
	if (dy != 0) {
		mouse_total_y_.fetch_add(dy, std::memory_order_relaxed);
	}
}

void InputManager::on_gamepad_added(uint32_t instance_id,
				    const std::string &name)
{
	bool added = false;
	{
		std::lock_guard<std::mutex> lock(state_mutex_);
		added = state_.add_gamepad(instance_id);
		if (added) {
			auto it = std::find_if(
				gamepad_infos_.begin(), gamepad_infos_.end(),
				[instance_id](const GamepadInfo &info) {
					return info.instance_id == instance_id;
				});
			if (it != gamepad_infos_.end()) {
				it->name = name;
			} else {
				gamepad_infos_.push_back(GamepadInfo{
					instance_id,
					std::to_string(instance_id), name});
			}
			axis_log_states_[instance_id] = AxisLogState{};
		}
	}

	if (!added) {
		blog(LOG_WARNING,
		     "[overlay-for-gamer] Too many gamepads connected (max %zu); ignoring id=%u",
		     kMaxGamepads, static_cast<unsigned int>(instance_id));
		return;
	}

	if (is_debug_log_enabled()) {
		blog(LOG_INFO,
		     "[overlay-for-gamer] gamepad connected: id=%u name=%s",
		     static_cast<unsigned int>(instance_id), name.c_str());
	}
}

void InputManager::on_gamepad_removed(uint32_t instance_id)
{
	std::string removed_name;
	bool removed = false;
	bool was_primary = false;
	{
		std::lock_guard<std::mutex> lock(state_mutex_);
		was_primary = state_.is_primary(instance_id);
		removed = state_.remove_gamepad(instance_id);
		auto it = std::find_if(gamepad_infos_.begin(),
				       gamepad_infos_.end(),
				       [instance_id](const GamepadInfo &info) {
					       return info.instance_id ==
						      instance_id;
				       });
		if (it != gamepad_infos_.end()) {
			removed_name = it->name;
			gamepad_infos_.erase(it);
		}
		axis_log_states_.erase(instance_id);
	}

	if (removed) {
		GamepadHistoryEvent ev;
		ev.instance_id = instance_id;
		ev.is_primary = was_primary;
		ev.timestamp_ms = now_ms();
		ev.type = GamepadHistoryEventType::DeviceReset;
		ev.direction_input = DirectionInput{};
		push_history_event(ev);
	}

	if (removed && is_debug_log_enabled()) {
		blog(LOG_INFO,
		     "[overlay-for-gamer] gamepad disconnected: id=%u name=%s",
		     static_cast<unsigned int>(instance_id),
		     removed_name.c_str());
	}
}

void InputManager::on_gamepad_button(uint32_t instance_id,
				     const char *input_name, bool pressed)
{
	if (!input_name) {
		return;
	}

	PadSlot slot = PadSlot::South;
	if (!pad_slot_from_name(input_name, slot)) {
		return;
	}

	bool changed = false;
	bool emit_history = false;
	GamepadHistoryEvent history_ev;

	{
		std::lock_guard<std::mutex> lock(state_mutex_);
		GamepadState *gp = state_.find_gamepad_by_instance(instance_id);
		if (gp) {
			changed = gp->set_button(slot, pressed);
		}
		if (gp && changed) {
			const bool is_primary = state_.is_primary(instance_id);
			if (is_dpad_slot(slot)) {
				history_ev.instance_id = instance_id;
				history_ev.is_primary = is_primary;
				history_ev.timestamp_ms = now_ms();
				history_ev.type =
					GamepadHistoryEventType::DirectionChanged;
				history_ev.direction_input =
					build_direction_input(*gp);
				emit_history = true;
			} else {
				PadButton btn = PadButton::South;
				if (pad_button_from_key(input_name, btn)) {
					history_ev.instance_id = instance_id;
					history_ev.is_primary = is_primary;
					history_ev.timestamp_ms = now_ms();
					history_ev.type =
						pressed ? GamepadHistoryEventType::
								  ButtonPressed
							: GamepadHistoryEventType::
								  ButtonReleased;
					history_ev.button = btn;
					emit_history = true;
				}
			}
		}
	}

	if (emit_history) {
		push_history_event(history_ev);
	}

	if (changed && is_debug_log_enabled()) {
		blog(LOG_INFO, "[overlay-for-gamer] gamepad(%u): %s %s",
		     static_cast<unsigned int>(instance_id), input_name,
		     pressed ? "down" : "up");
	}
}

void InputManager::on_gamepad_axis(uint32_t instance_id, GamepadAxis axis,
				   float value)
{
	const bool debug = is_debug_log_enabled();
	bool emit_stick = false;
	bool emit_trigger = false;
	const char *axis_name = nullptr;
	StickAxis stick_val{};
	float trigger_val = 0.0f;

	bool emit_history = false;
	GamepadHistoryEvent history_ev;

	{
		std::lock_guard<std::mutex> lock(state_mutex_);
		GamepadState *gp = state_.find_gamepad_by_instance(instance_id);
		if (!gp) {
			return;
		}
		const StickAxis prev_left_stick = gp->left_stick;
		const float prev_lt = gp->left_trigger;
		const float prev_rt = gp->right_trigger;

		gp->set_axis(axis, value);

		{
			const bool is_primary = state_.is_primary(instance_id);

			if (axis == GamepadAxis::LeftX ||
			    axis == GamepadAxis::LeftY) {
				// Only send an event when the move can change
				// the direction for some threshold (0.20-0.90).
				if (stick_move_may_change_direction(
					    prev_left_stick.x, prev_left_stick.y,
					    gp->left_stick.x, gp->left_stick.y)) {
					history_ev.instance_id = instance_id;
					history_ev.is_primary = is_primary;
					history_ev.timestamp_ms = now_ms();
					history_ev.type =
						GamepadHistoryEventType::
							DirectionChanged;
					history_ev.direction_input =
						build_direction_input(*gp);
					emit_history = true;
				}
			} else if (axis == GamepadAxis::LeftTrigger) {
				const bool was_pressed =
					prev_lt > kTriggerPressedThreshold;
				const bool is_pressed =
					gp->left_trigger >
					kTriggerPressedThreshold;
				if (was_pressed != is_pressed) {
					history_ev.instance_id = instance_id;
					history_ev.is_primary = is_primary;
					history_ev.timestamp_ms = now_ms();
					history_ev.type =
						is_pressed
							? GamepadHistoryEventType::
								  ButtonPressed
							: GamepadHistoryEventType::
								  ButtonReleased;
					history_ev.button = PadButton::LT;
					emit_history = true;
				}
			} else if (axis == GamepadAxis::RightTrigger) {
				const bool was_pressed =
					prev_rt > kTriggerPressedThreshold;
				const bool is_pressed =
					gp->right_trigger >
					kTriggerPressedThreshold;
				if (was_pressed != is_pressed) {
					history_ev.instance_id = instance_id;
					history_ev.is_primary = is_primary;
					history_ev.timestamp_ms = now_ms();
					history_ev.type =
						is_pressed
							? GamepadHistoryEventType::
								  ButtonPressed
							: GamepadHistoryEventType::
								  ButtonReleased;
					history_ev.button = PadButton::RT;
					emit_history = true;
				}
			}

			if (debug) {
				AxisLogState &log_state =
					axis_log_states_[instance_id];
				switch (axis) {
				case GamepadAxis::LeftX:
				case GamepadAxis::LeftY:
					if (should_log_stick(
						    gp->left_stick,
						    log_state.left_stick)) {
						log_state.left_stick =
							gp->left_stick;
						axis_name = "pad.left_stick";
						stick_val = gp->left_stick;
						emit_stick = true;
					}
					break;
				case GamepadAxis::RightX:
				case GamepadAxis::RightY:
					if (should_log_stick(
						    gp->right_stick,
						    log_state.right_stick)) {
						log_state.right_stick =
							gp->right_stick;
						axis_name = "pad.right_stick";
						stick_val = gp->right_stick;
						emit_stick = true;
					}
					break;
				case GamepadAxis::LeftTrigger:
					if (should_log_scalar(
						    gp->left_trigger,
						    log_state.left_trigger)) {
						log_state.left_trigger =
							gp->left_trigger;
						axis_name = "pad.lt";
						trigger_val = gp->left_trigger;
						emit_trigger = true;
					}
					break;
				case GamepadAxis::RightTrigger:
					if (should_log_scalar(
						    gp->right_trigger,
						    log_state.right_trigger)) {
						log_state.right_trigger =
							gp->right_trigger;
						axis_name = "pad.rt";
						trigger_val = gp->right_trigger;
						emit_trigger = true;
					}
					break;
				}
			}
		}
	}

	if (emit_history) {
		push_history_event(history_ev);
	}

	if (emit_stick && axis_name) {
		blog(LOG_INFO,
		     "[overlay-for-gamer] gamepad(%u): %s (%.2f, %.2f)",
		     static_cast<unsigned int>(instance_id), axis_name,
		     static_cast<double>(stick_val.x),
		     static_cast<double>(stick_val.y));
	} else if (emit_trigger && axis_name) {
		blog(LOG_INFO, "[overlay-for-gamer] gamepad(%u): %s %.2f",
		     static_cast<unsigned int>(instance_id), axis_name,
		     static_cast<double>(trigger_val));
	}
}

} // namespace ofg
