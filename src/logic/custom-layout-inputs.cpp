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

#include "logic/custom-layout-inputs.hpp"

namespace ofg::custom_layout {

namespace {

constexpr LayoutDevice KM = LayoutDevice::KeyboardMouse;
constexpr LayoutDevice GP = LayoutDevice::Gamepad;

// keyboardMouse: key.* (Raw Input keyboard) and mouse.* (buttons and wheel).
// gamepad: pad.* buttons and the triggers (pressed above 0.5).
constexpr InputInfo kInputs[] = {
	{"key.A", KM}, {"key.B", KM}, {"key.C", KM},
	{"key.D", KM}, {"key.E", KM}, {"key.F", KM},
	{"key.G", KM}, {"key.H", KM}, {"key.I", KM},
	{"key.J", KM}, {"key.K", KM}, {"key.L", KM},
	{"key.M", KM}, {"key.N", KM}, {"key.O", KM},
	{"key.P", KM}, {"key.Q", KM}, {"key.R", KM},
	{"key.S", KM}, {"key.T", KM}, {"key.U", KM},
	{"key.V", KM}, {"key.W", KM}, {"key.X", KM},
	{"key.Y", KM}, {"key.Z", KM}, {"key.1", KM},
	{"key.2", KM}, {"key.3", KM}, {"key.4", KM},
	{"key.5", KM}, {"key.6", KM}, {"key.7", KM},
	{"key.8", KM}, {"key.9", KM}, {"key.0", KM},
	{"key.F1", KM}, {"key.F2", KM}, {"key.F3", KM},
	{"key.F4", KM}, {"key.F5", KM}, {"key.F6", KM},
	{"key.F7", KM}, {"key.F8", KM}, {"key.F9", KM},
	{"key.F10", KM}, {"key.F11", KM}, {"key.F12", KM},
	{"key.F13", KM}, {"key.F14", KM}, {"key.F15", KM},
	{"key.F16", KM}, {"key.F17", KM}, {"key.F18", KM},
	{"key.F19", KM}, {"key.F20", KM}, {"key.F21", KM},
	{"key.F22", KM}, {"key.F23", KM}, {"key.F24", KM},
	{"key.Esc", KM}, {"key.Tab", KM}, {"key.CapsLock", KM},
	{"key.Space", KM}, {"key.Enter", KM}, {"key.Backspace", KM},
	{"key.LShift", KM}, {"key.RShift", KM}, {"key.LCtrl", KM},
	{"key.RCtrl", KM}, {"key.LAlt", KM}, {"key.RAlt", KM},
	{"key.LWin", KM}, {"key.RWin", KM}, {"key.Up", KM},
	{"key.Down", KM}, {"key.Left", KM}, {"key.Right", KM},
	{"key.Insert", KM}, {"key.Delete", KM}, {"key.Home", KM},
	{"key.End", KM}, {"key.PageUp", KM}, {"key.PageDown", KM},
	{"key.Apps", KM}, {"key.PrintScreen", KM}, {"key.ScrollLock", KM},
	{"key.Pause", KM}, {"key.NumLock", KM}, {"key.Numpad0", KM},
	{"key.Numpad1", KM}, {"key.Numpad2", KM}, {"key.Numpad3", KM},
	{"key.Numpad4", KM}, {"key.Numpad5", KM}, {"key.Numpad6", KM},
	{"key.Numpad7", KM}, {"key.Numpad8", KM}, {"key.Numpad9", KM},
	{"key.NumpadEnter", KM}, {"key.NumpadAdd", KM}, {"key.NumpadSubtract", KM},
	{"key.NumpadMultiply", KM}, {"key.NumpadDivide", KM}, {"key.NumpadDecimal", KM},
	{"key.Minus", KM}, {"key.Equal", KM}, {"key.LBracket", KM},
	{"key.RBracket", KM}, {"key.Backslash", KM}, {"key.Semicolon", KM},
	{"key.Quote", KM}, {"key.Grave", KM}, {"key.Comma", KM},
	{"key.Period", KM}, {"key.Slash", KM}, {"key.Oem102", KM},
	{"key.Convert", KM}, {"key.NonConvert", KM}, {"key.Kana", KM},
	{"mouse.left", KM}, {"mouse.right", KM}, {"mouse.middle", KM},
	{"mouse.x1", KM}, {"mouse.x2", KM}, {"mouse.wheel_up", KM},
	{"mouse.wheel_down", KM},
	{"pad.south", GP}, {"pad.east", GP}, {"pad.west", GP},
	{"pad.north", GP}, {"pad.lb", GP}, {"pad.rb", GP},
	{"pad.lt", GP}, {"pad.rt", GP}, {"pad.back", GP},
	{"pad.start", GP}, {"pad.guide", GP}, {"pad.l3", GP},
	{"pad.r3", GP}, {"pad.dpad_up", GP}, {"pad.dpad_down", GP},
	{"pad.dpad_left", GP}, {"pad.dpad_right", GP},
	{"pad.arcade_stick", GP, InputKind::Stick},
	// 0.6.0 extra buttons (plugin 0.6.0 and later)
	{"pad.misc1", GP}, {"pad.touchpad", GP},
	{"pad.right_paddle1", GP}, {"pad.right_paddle2", GP},
	{"pad.left_paddle1", GP}, {"pad.left_paddle2", GP},
};

} // namespace

const char *device_name(LayoutDevice device)
{
	return device == LayoutDevice::Gamepad ? "gamepad" : "keyboardMouse";
}

bool device_from_name(std::string_view name, LayoutDevice &out)
{
	if (name == "keyboardMouse") {
		out = LayoutDevice::KeyboardMouse;
		return true;
	}
	if (name == "gamepad") {
		out = LayoutDevice::Gamepad;
		return true;
	}
	return false;
}

const InputInfo *input_table(size_t &count)
{
	count = sizeof(kInputs) / sizeof(kInputs[0]);
	return kInputs;
}

const InputInfo *find_input(std::string_view id)
{
	for (const InputInfo &info : kInputs) {
		if (id == info.id) {
			return &info;
		}
	}
	return nullptr;
}

} // namespace ofg::custom_layout
