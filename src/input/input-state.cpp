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

#include "input/input-state.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <unordered_map>

namespace ofg {

namespace {

// Every key.* / mouse.* button name the Raw Input thread can report.
// The position in this list is the bit index in InputState::buttons.
constexpr std::string_view kButtonInputNames[] = {
	"key.0",
	"key.1",
	"key.2",
	"key.3",
	"key.4",
	"key.5",
	"key.6",
	"key.7",
	"key.8",
	"key.9",
	"key.A",
	"key.Apps",
	"key.B",
	"key.Backslash",
	"key.Backspace",
	"key.C",
	"key.CapsLock",
	"key.Comma",
	"key.Convert",
	"key.D",
	"key.Delete",
	"key.Down",
	"key.E",
	"key.End",
	"key.Enter",
	"key.Equal",
	"key.Esc",
	"key.F",
	"key.F1",
	"key.F10",
	"key.F11",
	"key.F12",
	"key.F13",
	"key.F14",
	"key.F15",
	"key.F16",
	"key.F17",
	"key.F18",
	"key.F19",
	"key.F2",
	"key.F20",
	"key.F21",
	"key.F22",
	"key.F23",
	"key.F24",
	"key.F3",
	"key.F4",
	"key.F5",
	"key.F6",
	"key.F7",
	"key.F8",
	"key.F9",
	"key.G",
	"key.Grave",
	"key.H",
	"key.Home",
	"key.I",
	"key.Insert",
	"key.J",
	"key.K",
	"key.Kana",
	"key.L",
	"key.LAlt",
	"key.LBracket",
	"key.LCtrl",
	"key.LShift",
	"key.LWin",
	"key.Left",
	"key.M",
	"key.Minus",
	"key.N",
	"key.NonConvert",
	"key.NumLock",
	"key.Numpad0",
	"key.Numpad1",
	"key.Numpad2",
	"key.Numpad3",
	"key.Numpad4",
	"key.Numpad5",
	"key.Numpad6",
	"key.Numpad7",
	"key.Numpad8",
	"key.Numpad9",
	"key.NumpadAdd",
	"key.NumpadDecimal",
	"key.NumpadDivide",
	"key.NumpadEnter",
	"key.NumpadMultiply",
	"key.NumpadSubtract",
	"key.O",
	"key.Oem102",
	"key.P",
	"key.PageDown",
	"key.PageUp",
	"key.Pause",
	"key.Period",
	"key.PrintScreen",
	"key.Q",
	"key.Quote",
	"key.R",
	"key.RAlt",
	"key.RBracket",
	"key.RCtrl",
	"key.RShift",
	"key.RWin",
	"key.Right",
	"key.S",
	"key.ScrollLock",
	"key.Semicolon",
	"key.Slash",
	"key.Space",
	"key.T",
	"key.Tab",
	"key.U",
	"key.Up",
	"key.V",
	"key.W",
	"key.X",
	"key.Y",
	"key.Z",
	"mouse.left",
	"mouse.middle",
	"mouse.right",
	"mouse.x1",
	"mouse.x2",
};

static_assert(sizeof(kButtonInputNames) / sizeof(kButtonInputNames[0]) <=
		      kMaxButtonInputs,
	      "kMaxButtonInputs is too small");

constexpr std::string_view kPadSlotNames[kPadSlotCount] = {
	"pad.south",   "pad.east",     "pad.west",      "pad.north",
	"pad.lb",      "pad.rb",       "pad.back",      "pad.start",
	"pad.guide",   "pad.l3",       "pad.r3",        "pad.dpad_up",
	"pad.dpad_down", "pad.dpad_left", "pad.dpad_right",
	// 0.6.0 extra buttons (same order as PadSlot)
	"pad.misc1",   "pad.touchpad", "pad.right_paddle1", "pad.left_paddle1",
	"pad.right_paddle2", "pad.left_paddle2",
};

const std::unordered_map<std::string_view, uint16_t> &button_index_map()
{
	static const std::unordered_map<std::string_view, uint16_t> map = [] {
		std::unordered_map<std::string_view, uint16_t> m;
		uint16_t i = 0;
		for (std::string_view name : kButtonInputNames) {
			m.emplace(name, i++);
		}
		return m;
	}();
	return map;
}

} // namespace

uint32_t gamepad_selector_from_id(const std::string &gamepad_id)
{
	if (gamepad_id.empty() || gamepad_id == kGamepadIdAuto) {
		return kGamepadAuto;
	}
	if (gamepad_id == kGamepadIdKeyboard) {
		return kGamepadKeyboard;
	}
	errno = 0;
	char *end = nullptr;
	const unsigned long long v =
		std::strtoull(gamepad_id.c_str(), &end, 10);
	if (errno != 0 || !end || *end != '\0' || v == 0 ||
	    v >= kGamepadKeyboard) {
		return kGamepadNone;
	}
	return static_cast<uint32_t>(v);
}

bool pad_slot_from_name(std::string_view name, PadSlot &out_slot)
{
	for (size_t i = 0; i < kPadSlotCount; ++i) {
		if (kPadSlotNames[i] == name) {
			out_slot = static_cast<PadSlot>(i);
			return true;
		}
	}
	return false;
}

InputRef resolve_input_ref(std::string_view name)
{
	InputRef ref;
	if (name.empty()) {
		return ref;
	}
	if (name == "mouse.wheel_up") {
		ref.kind = InputRefKind::WheelUp;
		return ref;
	}
	if (name == "mouse.wheel_down") {
		ref.kind = InputRefKind::WheelDown;
		return ref;
	}
	if (name == "pad.lt" || name == "pad.rt") {
		ref.kind = InputRefKind::PadTrigger;
		ref.index = (name == "pad.lt") ? 0 : 1;
		return ref;
	}
	if (name == "pad.left_stick" || name == "pad.right_stick") {
		ref.kind = InputRefKind::PadStick;
		ref.index = (name == "pad.left_stick") ? 0 : 1;
		return ref;
	}
	if (name == "pad.arcade_stick") {
		ref.kind = InputRefKind::PadStick;
		ref.index = 2;
		return ref;
	}
	PadSlot slot = PadSlot::South;
	if (pad_slot_from_name(name, slot)) {
		ref.kind = InputRefKind::PadButton;
		ref.index = static_cast<uint16_t>(slot);
		return ref;
	}
	const auto &map = button_index_map();
	const auto it = map.find(name);
	if (it != map.end()) {
		ref.kind = InputRefKind::Button;
		ref.index = it->second;
	}
	return ref;
}

bool GamepadState::set_button(PadSlot slot, bool pressed)
{
	const size_t bit = static_cast<size_t>(slot);
	if (bit >= kPadSlotCount || buttons.test(bit) == pressed) {
		return false;
	}
	buttons.set(bit, pressed);
	return true;
}

bool GamepadState::is_button_pressed(PadSlot slot) const
{
	const size_t bit = static_cast<size_t>(slot);
	return bit < kPadSlotCount && buttons.test(bit);
}

void GamepadState::set_axis(GamepadAxis axis, float value)
{
	switch (axis) {
	case GamepadAxis::LeftX:
		left_stick.x = std::clamp(value, -1.0f, 1.0f);
		break;
	case GamepadAxis::LeftY:
		left_stick.y = std::clamp(value, -1.0f, 1.0f);
		break;
	case GamepadAxis::RightX:
		right_stick.x = std::clamp(value, -1.0f, 1.0f);
		break;
	case GamepadAxis::RightY:
		right_stick.y = std::clamp(value, -1.0f, 1.0f);
		break;
	case GamepadAxis::LeftTrigger:
		left_trigger = std::clamp(value, 0.0f, 1.0f);
		break;
	case GamepadAxis::RightTrigger:
		right_trigger = std::clamp(value, 0.0f, 1.0f);
		break;
	}
}

bool InputState::set_pressed(size_t button_index, bool pressed)
{
	if (button_index >= kMaxButtonInputs ||
	    buttons.test(button_index) == pressed) {
		return false;
	}
	buttons.set(button_index, pressed);
	return true;
}

void InputState::trigger_wheel_up(TimePoint now)
{
	has_wheel_up = true;
	wheel_up_time = now;
}

void InputState::trigger_wheel_down(TimePoint now)
{
	has_wheel_down = true;
	wheel_down_time = now;
}

bool InputState::add_gamepad(uint32_t instance_id)
{
	if (find_gamepad_by_instance(instance_id)) {
		return true;
	}
	if (gamepad_count >= kMaxGamepads) {
		return false;
	}
	GamepadState state;
	state.instance_id = instance_id;
	gamepads[gamepad_count++] = state;
	return true;
}

bool InputState::remove_gamepad(uint32_t instance_id)
{
	for (size_t i = 0; i < gamepad_count; ++i) {
		if (gamepads[i].instance_id == instance_id) {
			for (size_t j = i + 1; j < gamepad_count; ++j) {
				gamepads[j - 1] = gamepads[j];
			}
			--gamepad_count;
			gamepads[gamepad_count] = GamepadState{};
			return true;
		}
	}
	return false;
}

GamepadState *InputState::find_gamepad_by_instance(uint32_t instance_id)
{
	for (size_t i = 0; i < gamepad_count; ++i) {
		if (gamepads[i].instance_id == instance_id) {
			return &gamepads[i];
		}
	}
	return nullptr;
}

const GamepadState *
InputState::find_gamepad_by_instance(uint32_t instance_id) const
{
	for (size_t i = 0; i < gamepad_count; ++i) {
		if (gamepads[i].instance_id == instance_id) {
			return &gamepads[i];
		}
	}
	return nullptr;
}

const GamepadState *InputState::find_gamepad(uint32_t selector) const
{
	if (gamepad_count == 0) {
		return nullptr;
	}
	if (selector == kGamepadAuto) {
		return &gamepads[0];
	}
	return find_gamepad_by_instance(selector);
}

bool InputState::is_primary(uint32_t instance_id) const
{
	return gamepad_count > 0 && gamepads[0].instance_id == instance_id;
}

bool InputState::is_pressed(const InputRef &ref, uint32_t gamepad_selector,
			    int wheel_flash_ms, TimePoint now) const
{
	switch (ref.kind) {
	case InputRefKind::Button:
		return ref.index < kMaxButtonInputs && buttons.test(ref.index);
	case InputRefKind::WheelUp:
		return has_wheel_up && wheel_flash_ms > 0 &&
		       (now - wheel_up_time) <=
			       std::chrono::milliseconds(wheel_flash_ms);
	case InputRefKind::WheelDown:
		return has_wheel_down && wheel_flash_ms > 0 &&
		       (now - wheel_down_time) <=
			       std::chrono::milliseconds(wheel_flash_ms);
	case InputRefKind::PadButton: {
		const GamepadState *gp = find_gamepad(gamepad_selector);
		return gp && gp->is_button_pressed(
				     static_cast<PadSlot>(ref.index));
	}
	case InputRefKind::PadTrigger:
		return get_trigger(ref, gamepad_selector) >
		       kTriggerPressedThreshold;
	case InputRefKind::PadStick:
	case InputRefKind::None:
	default:
		return false;
	}
}

float InputState::get_trigger(const InputRef &ref,
			      uint32_t gamepad_selector) const
{
	if (ref.kind != InputRefKind::PadTrigger) {
		return 0.0f;
	}
	const GamepadState *gp = find_gamepad(gamepad_selector);
	if (!gp) {
		return 0.0f;
	}
	return ref.index == 0 ? gp->left_trigger : gp->right_trigger;
}

StickAxis InputState::get_stick(const InputRef &ref,
				uint32_t gamepad_selector) const
{
	if (ref.kind != InputRefKind::PadStick) {
		return StickAxis{};
	}
	const GamepadState *gp = find_gamepad(gamepad_selector);
	if (!gp) {
		return StickAxis{};
	}
	if (ref.index == 2) {
		const float dx =
			(gp->is_button_pressed(PadSlot::DpadRight) ? 1.0f : 0.0f) -
			(gp->is_button_pressed(PadSlot::DpadLeft) ? 1.0f : 0.0f);
		const float dy =
			(gp->is_button_pressed(PadSlot::DpadDown) ? 1.0f : 0.0f) -
			(gp->is_button_pressed(PadSlot::DpadUp) ? 1.0f : 0.0f);
		if (dx != 0.0f || dy != 0.0f) {
			return StickAxis{dx, dy};
		}
		return gp->left_stick;
	}
	return ref.index == 0 ? gp->left_stick : gp->right_stick;
}

void InputState::clear_keyboard_mouse()
{
	buttons.reset();
	has_wheel_up = false;
	wheel_up_time = TimePoint{};
	has_wheel_down = false;
	wheel_down_time = TimePoint{};
}

void InputState::clear_gamepads()
{
	gamepads = {};
	gamepad_count = 0;
}

} // namespace ofg
