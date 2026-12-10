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

#include "logic/input-history-logic.hpp"

#include <iostream>
#include <string>
#include <vector>

namespace {

using namespace ofg;

int g_failures = 0;

void expect_true(bool cond, const std::string &msg)
{
	if (!cond) {
		std::cerr << "[FAIL] " << msg << "\n";
		++g_failures;
	}
}

void expect_dir(Direction actual, Direction expected, const std::string &msg)
{
	if (actual != expected) {
		std::cerr << "[FAIL] " << msg << ": expected "
			  << direction_to_string(expected) << ", got "
			  << direction_to_string(actual) << "\n";
		++g_failures;
	}
}

void expect_actions(const std::vector<HistoryAction> &actual,
		    const std::vector<HistoryAction> &expected,
		    const std::string &msg)
{
	if (actual != expected) {
		std::cerr << "[FAIL] " << msg << ": expected [";
		for (size_t i = 0; i < expected.size(); ++i) {
			if (i > 0)
				std::cerr << ", ";
			std::cerr << history_action_to_key(expected[i]);
		}
		std::cerr << "], got [";
		for (size_t i = 0; i < actual.size(); ++i) {
			if (i > 0)
				std::cerr << ", ";
			std::cerr << history_action_to_key(actual[i]);
		}
		std::cerr << "]\n";
		++g_failures;
	}
}

void test_stick_directions_and_threshold()
{
	// Neutral and exact threshold boundary (must strictly exceed threshold)
	expect_dir(resolve_direction({0.0f, 0.0f}, 0.5f), Direction::Neutral,
		   "stick neutral");
	expect_dir(resolve_direction({0.5f, 0.0f}, 0.5f), Direction::Neutral,
		   "stick at exact +threshold is neutral");
	expect_dir(resolve_direction({-0.5f, -0.5f}, 0.5f), Direction::Neutral,
		   "stick at exact -threshold is neutral");

	// All 8 directions with default threshold 0.5
	expect_dir(resolve_direction({0.0f, -0.51f}, 0.5f), Direction::Up,
		   "stick Up");
	expect_dir(resolve_direction({0.6f, -0.6f}, 0.5f), Direction::UpRight,
		   "stick UpRight");
	expect_dir(resolve_direction({0.51f, 0.0f}, 0.5f), Direction::Right,
		   "stick Right");
	expect_dir(resolve_direction({0.6f, 0.6f}, 0.5f), Direction::DownRight,
		   "stick DownRight");
	expect_dir(resolve_direction({0.0f, 0.51f}, 0.5f), Direction::Down,
		   "stick Down");
	expect_dir(resolve_direction({-0.6f, 0.6f}, 0.5f), Direction::DownLeft,
		   "stick DownLeft");
	expect_dir(resolve_direction({-0.51f, 0.0f}, 0.5f), Direction::Left,
		   "stick Left");
	expect_dir(resolve_direction({-0.6f, -0.6f}, 0.5f), Direction::UpLeft,
		   "stick UpLeft");

	// Custom threshold
	expect_dir(resolve_direction({0.35f, -0.35f}, 0.30f),
		   Direction::UpRight, "stick UpRight with threshold 0.30");
	expect_dir(resolve_direction({0.75f, 0.75f}, 0.80f), Direction::Neutral,
		   "stick below threshold 0.80 is neutral");

	// Arrow rotation angles
	expect_true(direction_rotation_degrees(Direction::Up) == 0.0f,
		    "Up rotation 0");
	expect_true(direction_rotation_degrees(Direction::UpRight) == 45.0f,
		    "UpRight rotation 45");
	expect_true(direction_rotation_degrees(Direction::Right) == 90.0f,
		    "Right rotation 90");
	expect_true(direction_rotation_degrees(Direction::DownRight) == 135.0f,
		    "DownRight rotation 135");
	expect_true(direction_rotation_degrees(Direction::Down) == 180.0f,
		    "Down rotation 180");
	expect_true(direction_rotation_degrees(Direction::DownLeft) == 225.0f,
		    "DownLeft rotation 225");
	expect_true(direction_rotation_degrees(Direction::Left) == 270.0f,
		    "Left rotation 270");
	expect_true(direction_rotation_degrees(Direction::UpLeft) == 315.0f,
		    "UpLeft rotation 315");
}

void test_dpad_priority_and_cancellation()
{
	// D-pad overrides stick pointing opposite way
	DirectionInput input{};
	input.stick_x = 0.9f;
	input.stick_y = 0.9f;
	input.dpad_up = true;
	input.dpad_left = true;
	expect_dir(resolve_direction(input, 0.5f), Direction::UpLeft,
		   "dpad overrides stick");

	// Opposite vertical D-pad cancels out (even with stick active)
	DirectionInput cancel_v{};
	cancel_v.stick_x = 0.9f;
	cancel_v.dpad_up = true;
	cancel_v.dpad_down = true;
	expect_dir(resolve_direction(cancel_v, 0.5f), Direction::Neutral,
		   "dpad up+down cancels to Neutral and still overrides stick");

	// Opposite horizontal cancels, vertical remains
	DirectionInput cancel_h{};
	cancel_h.dpad_left = true;
	cancel_h.dpad_right = true;
	cancel_h.dpad_down = true;
	expect_dir(resolve_direction(cancel_h, 0.5f), Direction::Down,
		   "dpad left+right cancels while down remains");
}

void test_key_conversions_and_defaults()
{
	// PadButton round-trip
	for (size_t i = 0; i < kPadButtonCount; ++i) {
		const auto btn = static_cast<PadButton>(i);
		const char *key = pad_button_to_key(btn);
		PadButton parsed = PadButton::Count;
		expect_true(pad_button_from_key(key, parsed) && parsed == btn,
			    std::string("PadButton round-trip: ") + key);
	}
	PadButton bad_btn = PadButton::South;
	expect_true(!pad_button_from_key("pad.unknown", bad_btn),
		    "unknown pad key rejected");

	// HistoryAction round-trip
	const HistoryAction all_actions[] = {
		HistoryAction::None,  HistoryAction::LP,   HistoryAction::MP,
		HistoryAction::HP,    HistoryAction::LK,   HistoryAction::MK,
		HistoryAction::HK,    HistoryAction::L,    HistoryAction::M,
		HistoryAction::H,     HistoryAction::SP,   HistoryAction::AUTO,
		HistoryAction::DP,    HistoryAction::DI,   HistoryAction::THROW,
	};
	for (HistoryAction act : all_actions) {
		const char *key = history_action_to_key(act);
		HistoryAction parsed = HistoryAction::THROW;
		expect_true(history_action_from_key(key, parsed) &&
				    parsed == act,
			    std::string("HistoryAction round-trip: ") + key);
	}
	HistoryAction none_parsed = HistoryAction::LP;
	expect_true(history_action_from_key("NONE", none_parsed) &&
			    none_parsed == HistoryAction::None,
		    "NONE maps to HistoryAction::None");

	// Classic default bindings (Spec 8.4)
	const ButtonBindings classic = default_bindings(ControlMode::Classic);
	expect_true(classic[static_cast<size_t>(PadButton::West)] ==
			    HistoryAction::LP,
		    "Classic default West=LP");
	expect_true(classic[static_cast<size_t>(PadButton::North)] ==
			    HistoryAction::MP,
		    "Classic default North=MP");
	expect_true(classic[static_cast<size_t>(PadButton::RB)] ==
			    HistoryAction::HP,
		    "Classic default RB=HP");
	expect_true(classic[static_cast<size_t>(PadButton::South)] ==
			    HistoryAction::LK,
		    "Classic default South=LK");
	expect_true(classic[static_cast<size_t>(PadButton::East)] ==
			    HistoryAction::MK,
		    "Classic default East=MK");
	expect_true(classic[static_cast<size_t>(PadButton::RT)] ==
			    HistoryAction::HK,
		    "Classic default RT=HK");
	expect_true(classic[static_cast<size_t>(PadButton::LB)] ==
			    HistoryAction::None,
		    "Classic default LB=None");
	expect_true(classic[static_cast<size_t>(PadButton::LT)] ==
			    HistoryAction::None,
		    "Classic default LT=None");
	expect_true(classic[static_cast<size_t>(PadButton::L3)] ==
			    HistoryAction::None,
		    "Classic default L3=None");
	expect_true(classic[static_cast<size_t>(PadButton::R3)] ==
			    HistoryAction::None,
		    "Classic default R3=None");

	// Modern default bindings (Spec 8.4)
	const ButtonBindings modern = default_bindings(ControlMode::Modern);
	expect_true(modern[static_cast<size_t>(PadButton::West)] ==
			    HistoryAction::L,
		    "Modern default West=L");
	expect_true(modern[static_cast<size_t>(PadButton::North)] ==
			    HistoryAction::SP,
		    "Modern default North=SP");
	expect_true(modern[static_cast<size_t>(PadButton::South)] ==
			    HistoryAction::M,
		    "Modern default South=M");
	expect_true(modern[static_cast<size_t>(PadButton::East)] ==
			    HistoryAction::H,
		    "Modern default East=H");
	expect_true(modern[static_cast<size_t>(PadButton::RT)] ==
			    HistoryAction::AUTO,
		    "Modern default RT=AUTO");
	expect_true(modern[static_cast<size_t>(PadButton::RB)] ==
			    HistoryAction::None,
		    "Modern default RB=None");
	expect_true(modern[static_cast<size_t>(PadButton::LB)] ==
			    HistoryAction::None,
		    "Modern default LB=None");
	expect_true(modern[static_cast<size_t>(PadButton::LT)] ==
			    HistoryAction::None,
		    "Modern default LT=None");
	expect_true(modern[static_cast<size_t>(PadButton::L3)] ==
			    HistoryAction::None,
		    "Modern default L3=None");
	expect_true(modern[static_cast<size_t>(PadButton::R3)] ==
			    HistoryAction::None,
		    "Modern default R3=None");

	// Separate storage when switching control mode
	HistoryConfig cfg;
	cfg.set_binding(ControlMode::Classic, PadButton::LB, HistoryAction::DI);
	cfg.set_binding(ControlMode::Modern, PadButton::LB, HistoryAction::DP);
	cfg.control_mode = ControlMode::Classic;
	expect_true(cfg.binding_for(PadButton::LB) == HistoryAction::DI,
		    "Classic LB preserved");
	cfg.control_mode = ControlMode::Modern;
	expect_true(cfg.binding_for(PadButton::LB) == HistoryAction::DP,
		    "Modern LB preserved");
	cfg.reset_bindings(ControlMode::Modern);
	expect_true(cfg.binding_for(PadButton::LB) == HistoryAction::None,
		    "Modern reset clears LB");
	cfg.control_mode = ControlMode::Classic;
	expect_true(cfg.binding_for(PadButton::LB) == HistoryAction::DI,
		    "Resetting Modern does not touch Classic");
}

void test_combine_window_and_hadouken()
{
	// Throw (LP + LK within 33ms) combines into 1 row; >33ms after release creates a new row.
	InputHistoryEngine engine;
	engine.on_button_pressed(PadButton::West, 1000);  // LP
	engine.on_button_pressed(PadButton::South, 1033); // LK (+33ms, combined)
	engine.on_button_released(PadButton::West, 1033);
	engine.on_button_released(PadButton::South, 1033);
	engine.on_button_pressed(PadButton::North, 1034); // MP (+34ms from 1000, new row)

	expect_true(engine.entries().size() == 2,
		    "combine boundary: 33ms combined, 34ms separate");
	if (engine.entries().size() == 2) {
		expect_actions(engine.entries()[0].buttons, {HistoryAction::MP},
			       "newest row has MP");
		expect_actions(engine.entries()[1].buttons,
			       {HistoryAction::LP, HistoryAction::LK},
			       "older row combined LP+LK");
	}

	// Duplicate button press within combine window does not duplicate action
	engine.reset();
	engine.on_button_pressed(PadButton::West, 2000);
	engine.on_button_pressed(PadButton::West, 2010);
	expect_true(engine.entries().size() == 1, "duplicate press combines");
	if (engine.entries().size() == 1) {
		expect_actions(engine.entries()[0].buttons, {HistoryAction::LP},
			       "no duplicate LP in same row");
	}

	// Hadouken: Down -> DownRight -> Right + LP
	engine.reset();
	engine.on_direction_changed(Direction::Down, 100);
	engine.on_direction_changed(Direction::DownRight, 150);
	engine.on_direction_changed(Direction::Right, 200);
	engine.on_button_pressed(PadButton::West, 215); // LP within 33ms of Right

	expect_true(engine.entries().size() == 3, "Hadouken has 3 rows");
	if (engine.entries().size() == 3) {
		expect_dir(engine.entries()[0].direction, Direction::Right,
			   "Hadouken row 0 dir Right");
		expect_actions(engine.entries()[0].buttons, {HistoryAction::LP},
			       "Hadouken row 0 LP");
		expect_dir(engine.entries()[1].direction, Direction::DownRight,
			   "Hadouken row 1 dir DownRight");
		expect_actions(engine.entries()[1].buttons, {},
			       "Hadouken row 1 no buttons");
		expect_dir(engine.entries()[2].direction, Direction::Down,
			   "Hadouken row 2 dir Down");
		expect_actions(engine.entries()[2].buttons, {},
			       "Hadouken row 2 no buttons");
	}

	// Holding direction and pressing a button later produces dir + button row
	engine.reset();
	engine.on_direction_changed(Direction::Down, 100);
	engine.on_button_pressed(PadButton::East, 300); // MK while holding Down
	expect_true(engine.entries().size() == 2,
		    "Held direction + button creates new row");
	if (engine.entries().size() == 2) {
		expect_dir(engine.entries()[0].direction, Direction::Down,
			   "Held direction preserved on button row");
		expect_actions(engine.entries()[0].buttons, {HistoryAction::MK},
			       "Held direction row has MK");
	}
}

void test_hide_neutral_setting()
{
	// hide_neutral = true (default)
	InputHistoryEngine engine;
	engine.on_direction_changed(Direction::Right, 100);
	engine.on_direction_changed(Direction::Neutral, 110); // within 33ms!
	expect_true(engine.entries().size() == 1,
		    "hide_neutral=true: returning to neutral adds no row");
	if (engine.entries().size() == 1) {
		expect_dir(engine.entries()[0].direction, Direction::Right,
			   "hide_neutral=true: neutral return does not overwrite Right");
	}

	// Returning to neutral after combine window also adds no row
	engine.on_direction_changed(Direction::Down, 200);
	engine.on_direction_changed(Direction::Neutral, 300);
	expect_true(engine.entries().size() == 2,
		    "hide_neutral=true: neutral return after window adds no row");

	// Pressing button while Neutral creates button-only row (direction=Neutral)
	engine.on_button_pressed(PadButton::West, 400);
	expect_true(engine.entries().size() == 3,
		    "hide_neutral=true: button at neutral creates row");
	if (engine.entries().size() == 3) {
		expect_dir(engine.entries()[0].direction, Direction::Neutral,
			   "button at neutral has Neutral direction");
		expect_actions(engine.entries()[0].buttons, {HistoryAction::LP},
			       "button at neutral has LP");
	}

	// hide_neutral = false
	HistoryConfig cfg;
	cfg.hide_neutral = false;
	InputHistoryEngine show_neutral(cfg);
	show_neutral.on_direction_changed(Direction::Right, 100);
	show_neutral.on_direction_changed(Direction::Neutral, 200);
	expect_true(show_neutral.entries().size() == 2,
		    "hide_neutral=false: neutral return creates a row");
	if (show_neutral.entries().size() == 2) {
		expect_dir(show_neutral.entries()[0].direction,
			   Direction::Neutral,
			   "hide_neutral=false: newest row is Neutral");
		expect_actions(show_neutral.entries()[0].buttons, {},
			       "hide_neutral=false: neutral row has no buttons");
	}
}

void test_unassigned_buttons_ignored()
{
	InputHistoryEngine engine;
	// In Classic defaults, LB/LT/L3/R3 are None
	engine.on_button_pressed(PadButton::LB, 100);
	engine.on_button_pressed(PadButton::LT, 110);
	engine.on_button_pressed(PadButton::L3, 120);
	engine.on_button_pressed(PadButton::R3, 130);
	expect_true(engine.entries().empty(),
		    "unassigned buttons do not create entries");

	// Also ignored during combine window of an existing entry
	engine.on_direction_changed(Direction::Up, 200);
	engine.on_button_pressed(PadButton::LB, 205);
	expect_true(engine.entries().size() == 1 &&
			    engine.entries()[0].buttons.empty(),
		    "unassigned button ignored during combine window");
}

void test_max_entries()
{
	HistoryConfig cfg;
	cfg.max_entries = 3;
	InputHistoryEngine engine(cfg);

	engine.on_direction_changed(Direction::Down, 100);
	engine.on_direction_changed(Direction::Left, 200);
	engine.on_direction_changed(Direction::Up, 300);
	engine.on_direction_changed(Direction::Right, 400);

	expect_true(engine.entries().size() == 3,
		    "entries capped at max_entries=3");
	if (engine.entries().size() == 3) {
		expect_dir(engine.entries()[0].direction, Direction::Right,
			   "newest kept (Right)");
		expect_dir(engine.entries()[1].direction, Direction::Up,
			   "middle kept (Up)");
		expect_dir(engine.entries()[2].direction, Direction::Left,
			   "oldest remaining (Left), Down evicted");
	}

	// Lowering max_entries via set_config trims existing entries
	cfg.max_entries = 2;
	engine.set_config(cfg);
	expect_true(engine.entries().size() == 2,
		    "set_config trims entries when max_entries decreases");
	if (engine.entries().size() == 2) {
		expect_dir(engine.entries()[0].direction, Direction::Right,
			   "after trim: newest is Right");
		expect_dir(engine.entries()[1].direction, Direction::Up,
			   "after trim: second is Up");
	}
}

void test_expire_seconds()
{
	// expire_seconds = 0 never expires
	HistoryConfig cfg_no_expire;
	cfg_no_expire.expire_seconds = 0;
	InputHistoryEngine no_expire(cfg_no_expire);
	no_expire.on_direction_changed(Direction::Down, 1000);
	no_expire.prune(1000 + 3600 * 1000);
	expect_true(no_expire.entries().size() == 1,
		    "expire_seconds=0 never prunes entries");

	// expire_seconds = 5 prunes at >= 5000ms
	HistoryConfig cfg_expire;
	cfg_expire.expire_seconds = 5;
	InputHistoryEngine engine(cfg_expire);
	engine.on_direction_changed(Direction::Down, 1000);
	engine.on_direction_changed(Direction::Right, 3000);

	engine.prune(5999);
	expect_true(engine.entries().size() == 2,
		    "at 4999ms elapsed, both entries remain");

	engine.prune(6000);
	expect_true(engine.entries().size() == 1,
		    "at 5000ms elapsed, older entry pruned");
	if (engine.entries().size() == 1) {
		expect_dir(engine.entries()[0].direction, Direction::Right,
			   "newer entry survives prune");
	}

	engine.prune(8000);
	expect_true(engine.entries().empty(),
		    "at 5000ms after second entry, all pruned");
}

void test_button_sort_order()
{
	// Classic order: LP MP HP LK MK HK DP DI THROW
	{
		HistoryConfig cfg;
		cfg.control_mode = ControlMode::Classic;
		cfg.set_binding(ControlMode::Classic, PadButton::LB,
				HistoryAction::DP);
		cfg.set_binding(ControlMode::Classic, PadButton::LT,
				HistoryAction::DI);
		cfg.set_binding(ControlMode::Classic, PadButton::L3,
				HistoryAction::THROW);

		InputHistoryEngine engine(cfg);
		// Press in reverse order within combine window
		engine.on_button_pressed(PadButton::L3, 100);    // THROW
		engine.on_button_pressed(PadButton::LT, 102);    // DI
		engine.on_button_pressed(PadButton::LB, 104);    // DP
		engine.on_button_pressed(PadButton::RT, 106);    // HK
		engine.on_button_pressed(PadButton::East, 108);  // MK
		engine.on_button_pressed(PadButton::South, 110); // LK
		engine.on_button_pressed(PadButton::RB, 112);    // HP
		engine.on_button_pressed(PadButton::North, 114); // MP
		engine.on_button_pressed(PadButton::West, 116);  // LP

		expect_true(engine.entries().size() == 1,
			    "Classic all 9 actions combined in 1 row");
		if (engine.entries().size() == 1) {
			expect_actions(
				engine.entries()[0].buttons,
				{HistoryAction::LP, HistoryAction::MP,
				 HistoryAction::HP, HistoryAction::LK,
				 HistoryAction::MK, HistoryAction::HK,
				 HistoryAction::DP, HistoryAction::DI,
				 HistoryAction::THROW},
				"Classic button sort order");
		}
	}

	// Modern order: L M H SP AUTO DP DI THROW
	{
		HistoryConfig cfg;
		cfg.control_mode = ControlMode::Modern;
		cfg.set_binding(ControlMode::Modern, PadButton::LB,
				HistoryAction::DP);
		cfg.set_binding(ControlMode::Modern, PadButton::LT,
				HistoryAction::DI);
		cfg.set_binding(ControlMode::Modern, PadButton::L3,
				HistoryAction::THROW);

		InputHistoryEngine engine(cfg);
		// Press in reverse order within combine window
		engine.on_button_pressed(PadButton::L3, 100);    // THROW
		engine.on_button_pressed(PadButton::LT, 102);    // DI
		engine.on_button_pressed(PadButton::LB, 104);    // DP
		engine.on_button_pressed(PadButton::RT, 106);    // AUTO
		engine.on_button_pressed(PadButton::North, 108); // SP
		engine.on_button_pressed(PadButton::East, 110);  // H
		engine.on_button_pressed(PadButton::South, 112); // M
		engine.on_button_pressed(PadButton::West, 114);  // L

		expect_true(engine.entries().size() == 1,
			    "Modern all 8 actions combined in 1 row");
		if (engine.entries().size() == 1) {
			expect_actions(
				engine.entries()[0].buttons,
				{HistoryAction::L, HistoryAction::M,
				 HistoryAction::H, HistoryAction::SP,
				 HistoryAction::AUTO, HistoryAction::DP,
				 HistoryAction::DI, HistoryAction::THROW},
				"Modern button sort order");
		}
	}
}

void test_update_direction_integration()
{
	HistoryConfig cfg;
	cfg.stick_threshold = 0.5f;
	InputHistoryEngine engine(cfg);

	// Stick below threshold -> no change
	expect_true(!engine.update_direction({0.2f, 0.2f}, 100),
		    "update_direction below threshold returns false");
	expect_true(engine.entries().empty(), "no entry added");

	// Stick diagonal -> DownRight
	expect_true(engine.update_direction({0.8f, 0.8f}, 200),
		    "update_direction to DownRight returns true");
	// Same direction again -> returns false
	expect_true(!engine.update_direction({0.9f, 0.7f}, 210),
		    "update_direction same direction returns false");
	expect_true(engine.entries().size() == 1 &&
			    engine.entries()[0].direction ==
				    Direction::DownRight,
		    "single DownRight entry created");
}

void test_stick_move_filter()
{
	// Movements entirely inside the dead area (< 0.20) never matter.
	expect_true(!stick_move_may_change_direction(0.0f, 0.0f, 0.1f, -0.15f),
		    "small movement near center is filtered");
	// Movements entirely beyond the max threshold (> 0.90) never matter.
	expect_true(!stick_move_may_change_direction(0.95f, 0.0f, 1.0f, 0.0f),
		    "movement beyond max threshold is filtered");
	expect_true(!stick_move_may_change_direction(-0.95f, 0.0f, -1.0f, 0.0f),
		    "negative movement beyond max threshold is filtered");
	// No movement at all.
	expect_true(!stick_move_may_change_direction(0.5f, 0.5f, 0.5f, 0.5f),
		    "no movement is filtered");
	// Crossing any threshold in [0.20, 0.90] must be reported.
	expect_true(stick_move_may_change_direction(0.1f, 0.0f, 0.3f, 0.0f),
		    "crossing 0.20 is reported");
	expect_true(stick_move_may_change_direction(0.85f, 0.0f, 0.95f, 0.0f),
		    "crossing 0.90 is reported");
	expect_true(stick_move_may_change_direction(0.0f, -0.1f, 0.0f, -0.6f),
		    "negative Y crossing is reported");
	expect_true(stick_move_may_change_direction(0.0f, 0.0f, 0.0f, 0.5f),
		    "Y axis movement into range is reported");

	// Consistency with resolve_direction(): whenever the filter says
	// "cannot change", the direction must be the same for every threshold.
	const float samples[] = {-1.0f, -0.92f, -0.9f, -0.6f, -0.2f, -0.19f,
				 0.0f,  0.19f,  0.2f,  0.5f,  0.9f,  0.91f,
				 1.0f};
	const float thresholds[] = {0.20f, 0.35f, 0.50f, 0.75f, 0.90f};
	for (float a : samples) {
		for (float b : samples) {
			if (stick_move_may_change_direction(a, 0.0f, b, 0.0f)) {
				continue;
			}
			for (float t : thresholds) {
				expect_true(resolve_direction({a, 0.0f}, t) ==
						    resolve_direction({b, 0.0f},
								      t),
					    "filtered move keeps direction");
			}
		}
	}
}

void test_held_button_behavior()
{
	InputHistoryEngine engine;

	// Hold LK (South), then press MK (East) later -> new row shows [LK, MK] together.
	engine.on_button_pressed(PadButton::South, 1000); // LK
	// Repeated press while still held must NOT spam additional rows.
	engine.on_button_pressed(PadButton::South, 1100);
	engine.on_button_pressed(PadButton::South, 1200);
	expect_true(engine.entries().size() == 1,
		    "holding button does not spam rows");

	engine.on_button_pressed(PadButton::East, 1300); // MK while LK held
	expect_true(engine.entries().size() == 2,
		    "pressing MK while holding LK adds 1 new row");
	if (engine.entries().size() == 2) {
		expect_actions(engine.entries()[0].buttons,
			       {HistoryAction::LK, HistoryAction::MK},
			       "new row includes held LK and newly pressed MK");
		expect_actions(engine.entries()[1].buttons, {HistoryAction::LK},
			       "previous row stays LK");
	}

	// Releasing LK does not add a row; pressing HK while MK is still held shows [MK, HK].
	engine.on_button_released(PadButton::South, 1400);
	expect_true(engine.entries().size() == 2,
		    "button release does not add a row");
	engine.on_button_pressed(PadButton::RT, 1500); // HK while MK held
	expect_true(engine.entries().size() == 3,
		    "pressing HK while holding MK adds 1 new row");
	if (engine.entries().size() == 3) {
		expect_actions(engine.entries()[0].buttons,
			       {HistoryAction::MK, HistoryAction::HK},
			       "released LK is no longer shown; MK+HK shown");
	}

	// Changing direction while MK+HK are held includes them on the direction row.
	engine.on_direction_changed(Direction::Down, 1700);
	expect_true(engine.entries().size() == 4,
		    "direction change while holding buttons adds row");
	if (engine.entries().size() == 4) {
		expect_dir(engine.entries()[0].direction, Direction::Down,
			   "direction row has Down");
		expect_actions(engine.entries()[0].buttons,
			       {HistoryAction::MK, HistoryAction::HK},
			       "direction row includes held MK+HK");
	}

	// Release all buttons; next direction change has no buttons.
	engine.release_all_buttons();
	engine.on_direction_changed(Direction::Right, 1900);
	expect_true(engine.entries().size() == 5,
		    "direction change after release adds row");
	if (engine.entries().size() == 5) {
		expect_dir(engine.entries()[0].direction, Direction::Right,
			   "direction row after release has Right");
		expect_actions(engine.entries()[0].buttons, {},
			       "no buttons after release_all_buttons");
	}
}

} // namespace

int main()
{
	test_stick_directions_and_threshold();
	test_dpad_priority_and_cancellation();
	test_key_conversions_and_defaults();
	test_combine_window_and_hadouken();
	test_held_button_behavior();
	test_hide_neutral_setting();
	test_unassigned_buttons_ignored();
	test_max_entries();
	test_expire_seconds();
	test_button_sort_order();
	test_update_direction_integration();
	test_stick_move_filter();

	if (g_failures > 0) {
		std::cerr << "FAILED: " << g_failures << " assertion(s)\n";
		return 1;
	}

	std::cout << "ALL INPUT HISTORY LOGIC TESTS PASSED\n";
	return 0;
}
