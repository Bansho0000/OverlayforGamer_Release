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

#include "input/gamepad-thread.hpp"

#include <SDL3/SDL.h>
#include <util/base.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <unordered_map>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

namespace ofg {

namespace {

// How often SDL is asked for new gamepad events.
// SDL_WaitEventTimeout() cannot sleep without SDL's video subsystem: it falls
// back to "pump, then sleep 1 ms" (about 1000 wake-ups per second). We sleep
// ourselves instead, on a Win32 event that stop() can signal at any time.
constexpr DWORD kIdlePollIntervalMs = 1000; // no gamepad open: hot-plug check
constexpr LONGLONG kActivePollInterval100ns = 4 * 10000; // gamepad open: 4 ms

const char *map_gamepad_button(Uint8 button)
{
	switch (static_cast<SDL_GamepadButton>(button)) {
	case SDL_GAMEPAD_BUTTON_SOUTH:
		return "pad.south";
	case SDL_GAMEPAD_BUTTON_EAST:
		return "pad.east";
	case SDL_GAMEPAD_BUTTON_WEST:
		return "pad.west";
	case SDL_GAMEPAD_BUTTON_NORTH:
		return "pad.north";
	case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
		return "pad.lb";
	case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
		return "pad.rb";
	case SDL_GAMEPAD_BUTTON_BACK:
		return "pad.back";
	case SDL_GAMEPAD_BUTTON_START:
		return "pad.start";
	case SDL_GAMEPAD_BUTTON_GUIDE:
		return "pad.guide";
	case SDL_GAMEPAD_BUTTON_LEFT_STICK:
		return "pad.l3";
	case SDL_GAMEPAD_BUTTON_RIGHT_STICK:
		return "pad.r3";
	case SDL_GAMEPAD_BUTTON_DPAD_UP:
		return "pad.dpad_up";
	case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
		return "pad.dpad_down";
	case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
		return "pad.dpad_left";
	case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
		return "pad.dpad_right";
	case SDL_GAMEPAD_BUTTON_MISC1:
		return "pad.misc1";
	case SDL_GAMEPAD_BUTTON_TOUCHPAD:
		return "pad.touchpad";
	case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1:
		return "pad.right_paddle1";
	case SDL_GAMEPAD_BUTTON_LEFT_PADDLE1:
		return "pad.left_paddle1";
	case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2:
		return "pad.right_paddle2";
	case SDL_GAMEPAD_BUTTON_LEFT_PADDLE2:
		return "pad.left_paddle2";
	default:
		return nullptr;
	}
}

bool map_gamepad_axis(Uint8 sdl_axis, Sint16 raw_value, GamepadAxis &out_axis,
		      float &out_value)
{
	auto normalize_stick = [](Sint16 v) -> float {
		if (v < 0) {
			return std::clamp(static_cast<float>(v) / 32768.0f,
					  -1.0f, 0.0f);
		}
		return std::clamp(static_cast<float>(v) / 32767.0f, 0.0f, 1.0f);
	};

	auto normalize_trigger = [](Sint16 v) -> float {
		if (v <= 0) {
			return 0.0f;
		}
		return std::clamp(static_cast<float>(v) / 32767.0f, 0.0f, 1.0f);
	};

	switch (static_cast<SDL_GamepadAxis>(sdl_axis)) {
	case SDL_GAMEPAD_AXIS_LEFTX:
		out_axis = GamepadAxis::LeftX;
		out_value = normalize_stick(raw_value);
		return true;
	case SDL_GAMEPAD_AXIS_LEFTY:
		out_axis = GamepadAxis::LeftY;
		out_value = normalize_stick(raw_value);
		return true;
	case SDL_GAMEPAD_AXIS_RIGHTX:
		out_axis = GamepadAxis::RightX;
		out_value = normalize_stick(raw_value);
		return true;
	case SDL_GAMEPAD_AXIS_RIGHTY:
		out_axis = GamepadAxis::RightY;
		out_value = normalize_stick(raw_value);
		return true;
	case SDL_GAMEPAD_AXIS_LEFT_TRIGGER:
		out_axis = GamepadAxis::LeftTrigger;
		out_value = normalize_trigger(raw_value);
		return true;
	case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER:
		out_axis = GamepadAxis::RightTrigger;
		out_value = normalize_trigger(raw_value);
		return true;
	default:
		return false;
	}
}

} // namespace

GamepadThread::~GamepadThread()
{
	stop();
}

bool GamepadThread::start(GamepadCallbacks callbacks)
{
	if (thread_.joinable()) {
		return true;
	}

	HANDLE stop_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	if (!stop_event) {
		blog(LOG_ERROR,
		     "[overlay-for-gamer] CreateEventW for gamepad thread failed (error=%lu)",
		     GetLastError());
		return false;
	}
	stop_event_ = stop_event;

	callbacks_ = std::move(callbacks);
	stop_requested_.store(false, std::memory_order_release);
	{
		std::lock_guard<std::mutex> lock(start_mutex_);
		start_finished_ = false;
		start_succeeded_ = false;
	}

	thread_ = std::thread(&GamepadThread::thread_main, this);

	bool succeeded = false;
	{
		std::unique_lock<std::mutex> lock(start_mutex_);
		start_cv_.wait(lock, [this]() { return start_finished_; });
		succeeded = start_succeeded_;
	}

	if (!succeeded) {
		if (thread_.joinable()) {
			thread_.join();
		}
		CloseHandle(static_cast<HANDLE>(stop_event_));
		stop_event_ = nullptr;
		return false;
	}
	return true;
}

void GamepadThread::stop()
{
	if (!thread_.joinable()) {
		return;
	}

	stop_requested_.store(true, std::memory_order_release);
	if (stop_event_) {
		SetEvent(static_cast<HANDLE>(stop_event_));
	}

	thread_.join();

	if (stop_event_) {
		CloseHandle(static_cast<HANDLE>(stop_event_));
		stop_event_ = nullptr;
	}
}

bool GamepadThread::is_running() const
{
	return thread_.joinable();
}

void GamepadThread::thread_main()
{
	// Disable SDL Raw Input joystick driver to avoid conflicts with our
	// Windows Raw Input keyboard/mouse thread (Xbox uses XInput, DualSense uses HIDAPI).
	SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "0");

	if (!SDL_Init(SDL_INIT_GAMEPAD)) {
		blog(LOG_ERROR,
		     "[overlay-for-gamer] SDL_Init(SDL_INIT_GAMEPAD) failed: %s",
		     SDL_GetError());
		std::lock_guard<std::mutex> lock(start_mutex_);
		start_succeeded_ = false;
		start_finished_ = true;
		start_cv_.notify_one();
		return;
	}

	{
		std::lock_guard<std::mutex> lock(start_mutex_);
		start_succeeded_ = true;
		start_finished_ = true;
		start_cv_.notify_one();
	}

	blog(LOG_INFO, "[overlay-for-gamer] Gamepad thread started");

	const HANDLE stop_event = static_cast<HANDLE>(stop_event_);

	// High-resolution timer so that the 4 ms interval is not rounded up to
	// the default 15.6 ms Windows timer tick. Falls back to a normal timer
	// on Windows versions without high-resolution support.
	HANDLE timer = CreateWaitableTimerExW(
		nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
		TIMER_ALL_ACCESS);
	if (!timer) {
		timer = CreateWaitableTimerExW(nullptr, nullptr, 0,
					       TIMER_ALL_ACCESS);
	}

	std::unordered_map<SDL_JoystickID, SDL_Gamepad *> open_gamepads;

	auto open_gamepad = [&](SDL_JoystickID id) {
		if (open_gamepads.find(id) != open_gamepads.end()) {
			return;
		}
		SDL_Gamepad *gp = SDL_OpenGamepad(id);
		if (!gp) {
			blog(LOG_WARNING,
			     "[overlay-for-gamer] SDL_OpenGamepad(%u) failed: %s",
			     static_cast<unsigned int>(id), SDL_GetError());
			return;
		}
		open_gamepads.emplace(id, gp);
		const char *raw_name = SDL_GetGamepadName(gp);
		const std::string name =
			(raw_name && raw_name[0] != '\0') ? raw_name : "Gamepad";
		if (callbacks_.on_added) {
			callbacks_.on_added(static_cast<uint32_t>(id), name);
		}
	};

	auto close_gamepad = [&](SDL_JoystickID id) {
		auto it = open_gamepads.find(id);
		if (it != open_gamepads.end()) {
			SDL_CloseGamepad(it->second);
			open_gamepads.erase(it);
		}
		if (callbacks_.on_removed) {
			callbacks_.on_removed(static_cast<uint32_t>(id));
		}
	};

	auto handle_event = [&](const SDL_Event &event) {
		switch (event.type) {
		case SDL_EVENT_GAMEPAD_ADDED:
			open_gamepad(event.gdevice.which);
			break;

		case SDL_EVENT_GAMEPAD_REMOVED:
			close_gamepad(event.gdevice.which);
			break;

		case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
		case SDL_EVENT_GAMEPAD_BUTTON_UP: {
			const char *name =
				map_gamepad_button(event.gbutton.button);
			if (name && callbacks_.on_button) {
				const bool pressed =
					event.type ==
					SDL_EVENT_GAMEPAD_BUTTON_DOWN;
				callbacks_.on_button(
					static_cast<uint32_t>(
						event.gbutton.which),
					name, pressed);
			}
			break;
		}

		case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
			GamepadAxis axis = GamepadAxis::LeftX;
			float normalized = 0.0f;
			if (map_gamepad_axis(event.gaxis.axis,
					     event.gaxis.value, axis,
					     normalized) &&
			    callbacks_.on_axis) {
				callbacks_.on_axis(
					static_cast<uint32_t>(event.gaxis.which),
					axis, normalized);
			}
			break;
		}

		default:
			break;
		}
	};

	while (!stop_requested_.load(std::memory_order_acquire)) {
		// Drain everything SDL has collected since the last wake-up.
		// SDL_PollEvent() also polls the devices and detects hot-plugs.
		SDL_Event event = {};
		while (SDL_PollEvent(&event)) {
			handle_event(event);
		}

		if (stop_requested_.load(std::memory_order_acquire)) {
			break;
		}

		// Sleep until the next poll, or until stop() signals the event.
		if (open_gamepads.empty() || !timer) {
			const DWORD wait_ms = open_gamepads.empty()
						      ? kIdlePollIntervalMs
						      : 4;
			WaitForSingleObject(stop_event, wait_ms);
		} else {
			LARGE_INTEGER due = {};
			due.QuadPart = -kActivePollInterval100ns; // relative
			if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr,
					     FALSE)) {
				const HANDLE handles[2] = {stop_event, timer};
				WaitForMultipleObjects(2, handles, FALSE,
						       INFINITE);
			} else {
				WaitForSingleObject(stop_event, 4);
			}
		}
	}

	if (timer) {
		CloseHandle(timer);
	}

	for (auto &kv : open_gamepads) {
		SDL_CloseGamepad(kv.second);
	}
	open_gamepads.clear();
	SDL_Quit();

	blog(LOG_INFO, "[overlay-for-gamer] Gamepad thread stopped");
}

} // namespace ofg
