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

#include "logic/mouse-motion-logic.hpp"

#include <algorithm>
#include <cmath>

namespace ofg {

namespace {

constexpr float kMinVelocityDtSec = 0.001f;
constexpr float kMaxVelocityDtSec = 0.100f;
constexpr float kMaxDecayDtSec = 0.500f;

float sanitize_sensitivity(float s)
{
	if (!std::isfinite(s)) {
		return kDefaultMouseSensitivity;
	}
	return std::clamp(s, kMinMouseSensitivity, kMaxMouseSensitivity);
}

MouseMotionOutput make_output(float x, float y)
{
	MouseMotionOutput out;
	float mag = std::hypot(x, y);
	if (!std::isfinite(mag) || mag <= 0.0f) {
		return out;
	}
	if (mag > 1.0f) {
		x /= mag;
		y /= mag;
		mag = 1.0f;
	}
	out.x = x;
	out.y = y;
	out.speed = mag;
	out.active = (mag >= kMouseActiveThreshold);
	return out;
}

} // namespace

MouseMotionTracker::MouseMotionTracker(const MouseMotionConfig &config)
	: config_(config)
{
	config_.sensitivity = sanitize_sensitivity(config_.sensitivity);
}

void MouseMotionTracker::set_config(const MouseMotionConfig &config)
{
	config_ = config;
	config_.sensitivity = sanitize_sensitivity(config_.sensitivity);
}

void MouseMotionTracker::set_sensitivity(float sensitivity)
{
	config_.sensitivity = sanitize_sensitivity(sensitivity);
}

MouseMotionOutput MouseMotionTracker::update(int64_t dx, int64_t dy,
					     float dt_sec)
{
	if (!std::isfinite(dt_sec) || dt_sec <= 0.0f) {
		return current();
	}

	const float vel_dt =
		std::clamp(dt_sec, kMinVelocityDtSec, kMaxVelocityDtSec);
	const float decay_dt =
		std::clamp(dt_sec, kMinVelocityDtSec, kMaxDecayDtSec);

	const float sens = sanitize_sensitivity(config_.sensitivity);
	const float half_speed = std::max(1.0f, config_.half_speed_cps);
	const float deadzone = std::max(0.0f, config_.deadzone_cps);

	// Convert raw counts into scaled velocity (counts/sec * sensitivity).
	const float vx = (static_cast<float>(dx) / vel_dt) * sens;
	const float vy = (static_cast<float>(dy) / vel_dt) * sens;
	const float raw_speed = std::hypot(vx, vy);

	float target_x = 0.0f;
	float target_y = 0.0f;
	float target_mag = 0.0f;

	if (std::isfinite(raw_speed) && raw_speed > deadzone) {
		const float eff_speed = raw_speed - deadzone;
		// Soft saturation: r = v / (v + half_speed) is strictly in (0, 1).
		target_mag = eff_speed / (eff_speed + half_speed);
		const float inv_raw = 1.0f / raw_speed;
		target_x = vx * inv_raw * target_mag;
		target_y = vy * inv_raw * target_mag;
	}

	const float cur_mag = std::hypot(disp_x_, disp_y_);

	// Use fast attack when moving faster or changing direction, and smooth
	// release when slowing down or stopping so flicks remain readable.
	bool use_attack = false;
	if (target_mag > 0.0f) {
		if (target_mag >= cur_mag || cur_mag <= 0.0f) {
			use_attack = true;
		} else {
			const float dot = target_x * disp_x_ + target_y * disp_y_;
			if (dot < 0.5f * target_mag * cur_mag) {
				use_attack = true;
			}
		}
	}

	const float tau = use_attack ? config_.attack_tau_sec
				     : config_.release_tau_sec;
	const float alpha = (tau > 0.0f)
				    ? (1.0f - std::exp(-decay_dt / tau))
				    : 1.0f;

	disp_x_ += (target_x - disp_x_) * alpha;
	disp_y_ += (target_y - disp_y_) * alpha;

	const float new_mag = std::hypot(disp_x_, disp_y_);
	if (!std::isfinite(new_mag)) {
		disp_x_ = 0.0f;
		disp_y_ = 0.0f;
	} else if (new_mag > 1.0f) {
		disp_x_ /= new_mag;
		disp_y_ /= new_mag;
	} else if (target_mag == 0.0f && new_mag < config_.settle_epsilon) {
		disp_x_ = 0.0f;
		disp_y_ = 0.0f;
	}

	return make_output(disp_x_, disp_y_);
}

MouseMotionOutput MouseMotionTracker::current() const
{
	return make_output(disp_x_, disp_y_);
}

void MouseMotionTracker::reset()
{
	disp_x_ = 0.0f;
	disp_y_ = 0.0f;
}

} // namespace ofg
