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

#include <cstdint>

namespace ofg {

constexpr float kDefaultMouseSensitivity = 1.0f;
constexpr float kMinMouseSensitivity = 0.2f;
constexpr float kMaxMouseSensitivity = 5.0f;
constexpr float kMouseActiveThreshold = 0.05f;

struct MouseMotionConfig {
	// User-facing sensitivity multiplier (1.0 works well around 800-1600 DPI).
	float sensitivity = kDefaultMouseSensitivity;

	// Speed (counts/sec at sensitivity = 1.0) that maps to 50% of max travel.
	float half_speed_cps = 4000.0f;

	// Speed below this (counts/sec at sensitivity = 1.0) is treated as 0.
	float deadzone_cps = 35.0f;

	// Fast attack time constant (sec) when moving / accelerating / reversing.
	float attack_tau_sec = 0.016f;

	// Smooth release time constant (sec) when slowing down or stopping.
	float release_tau_sec = 0.085f;

	// Snap to exact zero when below this magnitude and idle.
	float settle_epsilon = 0.005f;
};

struct MouseMotionOutput {
	// Normalized displacement inside the unit circle (hypot(x, y) <= 1.0).
	float x = 0.0f;
	float y = 0.0f;
	// Magnitude in [0.0, 1.0] representing visual speed intensity.
	float speed = 0.0f;
	// True while moving fast enough to show the active indicator state.
	bool active = false;
};

// Converts raw relative mouse deltas (counts per frame) into a smooth,
// framerate-independent unit-disk vector whose angle is the movement direction
// and whose length represents speed (softly compressed so both slow tracking
// and fast flicks are readable).
class MouseMotionTracker {
public:
	MouseMotionTracker() = default;
	explicit MouseMotionTracker(const MouseMotionConfig &config);

	void set_config(const MouseMotionConfig &config);
	void set_sensitivity(float sensitivity);
	const MouseMotionConfig &config() const { return config_; }

	MouseMotionOutput update(int64_t dx, int64_t dy, float dt_sec);
	MouseMotionOutput current() const;
	void reset();

private:
	MouseMotionConfig config_{};
	float disp_x_ = 0.0f;
	float disp_y_ = 0.0f;
};

} // namespace ofg
