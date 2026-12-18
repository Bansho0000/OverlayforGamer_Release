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

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace ofg {

struct RawInputCallbacks {
	std::function<void(const char *input_name, bool pressed)> on_button;
	std::function<void(bool up)> on_wheel;
	std::function<void(int32_t dx, int32_t dy)> on_mouse_move;
};

class RawInputThread {
public:
	RawInputThread() = default;
	~RawInputThread();

	RawInputThread(const RawInputThread &) = delete;
	RawInputThread &operator=(const RawInputThread &) = delete;

	bool start(RawInputCallbacks callbacks);
	void stop();
	bool is_running() const;

private:
	void thread_main();

	RawInputCallbacks callbacks_;
	std::thread thread_;

	mutable std::mutex start_mutex_;
	std::condition_variable start_cv_;
	bool start_finished_ = false;
	bool start_succeeded_ = false;

	void *hwnd_ = nullptr;
	uint32_t thread_id_ = 0;

	std::vector<uint8_t> raw_buffer_;
};

} // namespace ofg
