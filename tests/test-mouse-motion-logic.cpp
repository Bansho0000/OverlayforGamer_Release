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

#include <cmath>
#include <iostream>
#include <limits>
#include <string>

namespace {

int g_failures = 0;

void check(bool cond, const std::string &msg)
{
	if (!cond) {
		std::cerr << "[FAIL] " << msg << "\n";
		++g_failures;
	}
}

void test_idle_starts_at_zero()
{
	ofg::MouseMotionTracker tracker;
	const auto initial = tracker.current();
	check(initial.x == 0.0f && initial.y == 0.0f && initial.speed == 0.0f &&
		      !initial.active,
	      "Initial mouse motion output must be zero and inactive");

	const auto still = tracker.update(0, 0, 1.0f / 60.0f);
	check(still.x == 0.0f && still.y == 0.0f && still.speed == 0.0f &&
		      !still.active,
	      "Zero movement keeps output at exact zero");
}

void test_direction_and_speed_monotonicity()
{
	const float dt = 1.0f / 60.0f;

	// Move right slowly vs fast.
	ofg::MouseMotionTracker slow_tracker;
	ofg::MouseMotionTracker fast_tracker;
	ofg::MouseMotionOutput slow_out{};
	ofg::MouseMotionOutput fast_out{};
	for (int i = 0; i < 15; ++i) {
		slow_out = slow_tracker.update(20, 0, dt);  // ~1200 counts/sec
		fast_out = fast_tracker.update(300, 0, dt); // ~18000 counts/sec
	}

	check(slow_out.x > 0.1f && std::fabs(slow_out.y) < 1e-4f,
	      "Rightward slow movement points along +X");
	check(fast_out.x > slow_out.x + 0.3f,
	      "Faster movement produces larger displacement than slow movement");
	check(fast_out.speed <= 1.0f && fast_out.active,
	      "Fast movement stays inside unit circle and is active");

	// Diagonal up-left (-X, -Y)
	ofg::MouseMotionTracker diag_tracker;
	ofg::MouseMotionOutput diag_out{};
	for (int i = 0; i < 15; ++i) {
		diag_out = diag_tracker.update(-80, -80, dt);
	}
	check(diag_out.x < -0.3f && diag_out.y < -0.3f,
	      "Up-left movement points in (-X, -Y)");
	check(std::fabs(diag_out.x - diag_out.y) < 1e-3f,
	      "45-degree movement has symmetric X and Y components");
	check(diag_out.speed <= 1.0f, "Diagonal speed never exceeds 1.0");
}

void test_extreme_flick_clamped_and_smooth_decay()
{
	const float dt = 1.0f / 60.0f;
	ofg::MouseMotionTracker tracker;

	// Huge single-frame flick.
	const auto peak = tracker.update(100000, -50000, dt);
	check(std::isfinite(peak.x) && std::isfinite(peak.y) &&
		      std::isfinite(peak.speed),
	      "Extreme flick stays finite");
	check(peak.speed > 0.4f && peak.speed <= 1.0f && peak.active,
	      "Extreme flick reacts strongly while staying inside unit circle");

	// After stopping, it remains visible for a few frames, then decays to 0.
	const auto after_2_frames = [&]() {
		tracker.update(0, 0, dt);
		return tracker.update(0, 0, dt);
	}();
	check(after_2_frames.speed > 0.2f && after_2_frames.speed < peak.speed,
	      "Release decay is smooth (still readable 2 frames after flick)");

	ofg::MouseMotionOutput settled = after_2_frames;
	for (int i = 0; i < 60; ++i) {
		settled = tracker.update(0, 0, dt);
	}
	check(settled.x == 0.0f && settled.y == 0.0f && settled.speed == 0.0f &&
		      !settled.active,
	      "Settled output snaps cleanly back to exact zero");
}

void test_sensitivity_scaling()
{
	const float dt = 1.0f / 60.0f;
	ofg::MouseMotionTracker low_sens;
	ofg::MouseMotionTracker high_sens;
	low_sens.set_sensitivity(0.5f);
	high_sens.set_sensitivity(2.0f);

	ofg::MouseMotionOutput low_out{};
	ofg::MouseMotionOutput high_out{};
	for (int i = 0; i < 15; ++i) {
		low_out = low_sens.update(40, 0, dt);
		high_out = high_sens.update(40, 0, dt);
	}
	check(high_out.speed > low_out.speed + 0.15f,
	      "Higher sensitivity increases visual speed for identical counts");
}

void test_direction_reversal_is_snappy()
{
	const float dt = 1.0f / 60.0f;
	ofg::MouseMotionTracker tracker;
	for (int i = 0; i < 10; ++i) {
		tracker.update(200, 0, dt);
	}
	const auto right_state = tracker.current();
	check(right_state.x > 0.6f, "Should be strongly right before reversal");

	// Reversing sharply to the left should cross zero within 2 frames.
	tracker.update(-200, 0, dt);
	const auto reversed = tracker.update(-200, 0, dt);
	check(reversed.x < -0.3f,
	      "Direction reversal snaps quickly into the new direction");
}

void test_invalid_dt_is_safe()
{
	ofg::MouseMotionTracker tracker;
	tracker.update(100, 0, 1.0f / 60.0f);
	const auto before = tracker.current();

	const auto zero_dt = tracker.update(500, 500, 0.0f);
	const auto neg_dt = tracker.update(500, 500, -0.016f);
	const auto nan_dt =
		tracker.update(500, 500, std::numeric_limits<float>::quiet_NaN());
	check(zero_dt.x == before.x && neg_dt.x == before.x &&
		      nan_dt.x == before.x,
	      "Non-positive or NaN dt leaves state unchanged");
}

} // namespace

int main()
{
	test_idle_starts_at_zero();
	test_direction_and_speed_monotonicity();
	test_extreme_flick_clamped_and_smooth_decay();
	test_sensitivity_scaling();
	test_direction_reversal_is_snappy();
	test_invalid_dt_is_safe();

	if (g_failures > 0) {
		std::cerr << g_failures << " mouse motion test(s) failed.\n";
		return 1;
	}
	std::cout << "All mouse motion logic tests passed.\n";
	return 0;
}
