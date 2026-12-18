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
#include <bitset>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>

namespace ofg {

constexpr int kDefaultWheelFlashMs = 120;
constexpr float kTriggerPressedThreshold = 0.5f;
constexpr const char *kGamepadIdAuto = "auto";
constexpr const char *kGamepadIdKeyboard = "keyboard";

// Numeric gamepad selector used on the render path (no string compares).
// 0 = "auto" (first connected pad), kGamepadKeyboard = virtual keyboard input
// for history source, kGamepadNone = a pad that is not present.
// SDL joystick instance IDs are never 0.
constexpr uint32_t kGamepadAuto = 0;
constexpr uint32_t kGamepadKeyboard = 0xFFFFFFFEu;
constexpr uint32_t kGamepadNone = 0xFFFFFFFFu;

// Converts the "使うパッド" property value ("auto" or an instance id string)
// into a numeric selector.
uint32_t gamepad_selector_from_id(const std::string &gamepad_id);

// Fixed capacities so that InputState can be copied without allocating.
constexpr size_t kMaxButtonInputs = 256; // key.* and mouse.* buttons
constexpr size_t kMaxGamepads = 8;

enum class GamepadAxis {
	LeftX,
	LeftY,
	RightX,
	RightY,
	LeftTrigger,
	RightTrigger,
};

// Digital gamepad buttons (bit positions in GamepadState::buttons).
enum class PadSlot : uint8_t {
	South,
	East,
	West,
	North,
	LB,
	RB,
	Back,
	Start,
	Guide,
	L3,
	R3,
	DpadUp,
	DpadDown,
	DpadLeft,
	DpadRight,
	// 0.6.0: extra buttons. Skins and custom layouts only (never mapped to
	// the input history).
	Misc1,
	Touchpad,
	RightPaddle1,
	LeftPaddle1,
	RightPaddle2,
	LeftPaddle2,
	Count,
};

constexpr size_t kPadSlotCount = static_cast<size_t>(PadSlot::Count);

// An input name ("key.W", "pad.lt", ...) resolved once at skin load time.
enum class InputRefKind : uint8_t {
	None,      // unknown / empty name: never pressed
	Button,    // key.* or mouse.left/right/middle/x1/x2 (index into buttons)
	WheelUp,   // mouse.wheel_up
	WheelDown, // mouse.wheel_down
	PadButton, // pad.south ... pad.left_paddle2 (index = PadSlot)
	PadTrigger, // pad.lt (0) / pad.rt (1)
	PadStick,  // pad.left_stick (0) / pad.right_stick (1) / pad.arcade_stick (2)
};

struct InputRef {
	InputRefKind kind = InputRefKind::None;
	uint16_t index = 0;
};

// Resolves an input name. Returns kind None for unknown names.
InputRef resolve_input_ref(std::string_view name);

// Pad button name ("pad.south" ...) -> slot. Returns false for other names.
bool pad_slot_from_name(std::string_view name, PadSlot &out_slot);

struct StickAxis {
	float x = 0.0f;
	float y = 0.0f;
};

struct GamepadInfo {
	uint32_t instance_id = 0;
	std::string id;
	std::string name;
};

struct GamepadState {
	uint32_t instance_id = 0;
	std::bitset<kPadSlotCount> buttons;
	StickAxis left_stick{};
	StickAxis right_stick{};
	float left_trigger = 0.0f;
	float right_trigger = 0.0f;

	// Returns true if the pressed state actually changed.
	bool set_button(PadSlot slot, bool pressed);
	bool is_button_pressed(PadSlot slot) const;
	void set_axis(GamepadAxis axis, float value);
};

// The shared input state. Plain data only: copying it (snapshot for the
// render thread) never allocates memory.
struct InputState {
	using Clock = std::chrono::steady_clock;
	using TimePoint = Clock::time_point;

	std::bitset<kMaxButtonInputs> buttons;

	bool has_wheel_up = false;
	TimePoint wheel_up_time{};
	bool has_wheel_down = false;
	TimePoint wheel_down_time{};

	std::array<GamepadState, kMaxGamepads> gamepads{};
	size_t gamepad_count = 0;

	// Returns true if the pressed state actually changed.
	bool set_pressed(size_t button_index, bool pressed);

	void trigger_wheel_up(TimePoint now = Clock::now());
	void trigger_wheel_down(TimePoint now = Clock::now());

	// Returns false when kMaxGamepads pads are already registered.
	bool add_gamepad(uint32_t instance_id);
	bool remove_gamepad(uint32_t instance_id);
	GamepadState *find_gamepad_by_instance(uint32_t instance_id);
	const GamepadState *find_gamepad_by_instance(uint32_t instance_id) const;
	// selector: kGamepadAuto (first pad) or an instance id.
	const GamepadState *find_gamepad(uint32_t selector) const;
	bool is_primary(uint32_t instance_id) const;

	bool is_pressed(const InputRef &ref, uint32_t gamepad_selector,
			int wheel_flash_ms, TimePoint now) const;
	float get_trigger(const InputRef &ref, uint32_t gamepad_selector) const;
	StickAxis get_stick(const InputRef &ref,
			    uint32_t gamepad_selector) const;

	void clear_keyboard_mouse();
	void clear_gamepads();
};

static_assert(std::is_trivially_copyable_v<InputState>,
	      "InputState must stay plain data (copied every frame)");

} // namespace ofg
