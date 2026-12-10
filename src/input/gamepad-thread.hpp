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

#include "input/input-state.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace ofg {

struct GamepadCallbacks {
	std::function<void(uint32_t instance_id, const std::string &name)>
		on_added;
	std::function<void(uint32_t instance_id)> on_removed;
	std::function<void(uint32_t instance_id, const char *input_name,
			   bool pressed)>
		on_button;
	std::function<void(uint32_t instance_id, GamepadAxis axis, float value)>
		on_axis;
};

class GamepadThread {
public:
	GamepadThread() = default;
	~GamepadThread();

	GamepadThread(const GamepadThread &) = delete;
	GamepadThread &operator=(const GamepadThread &) = delete;

	bool start(GamepadCallbacks callbacks);
	void stop();
	bool is_running() const;

private:
	void thread_main();

	GamepadCallbacks callbacks_;
	std::thread thread_;

	mutable std::mutex start_mutex_;
	std::condition_variable start_cv_;
	bool start_finished_ = false;
	bool start_succeeded_ = false;

	// Signalled by stop() to wake the thread from its sleep immediately.
	// (Win32 manual-reset event; void* to keep <windows.h> out of headers.)
	void *stop_event_ = nullptr;
	std::atomic<bool> stop_requested_{false};
};

} // namespace ofg
