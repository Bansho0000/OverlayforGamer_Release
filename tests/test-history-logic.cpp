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

#include <cstdint>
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
	// 0.6.0 extra buttons are for skins / custom layouts only: they never
	// become a history button (no history row).
	for (const char *extra :
	     {"pad.misc1", "pad.touchpad", "pad.right_paddle1",
	      "pad.right_paddle2", "pad.left_paddle1", "pad.left_paddle2"}) {
		expect_true(!pad_button_from_key(extra, bad_btn),
			    std::string("extra button not in history: ") +
				    extra);
	}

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
	// 0.6.0 (4.11): classic has no Parry / Impact buttons, so LB / LT are
	// the combos with the same meaning.
	expect_true(classic[static_cast<size_t>(PadButton::LB)] ==
			    HistoryAction::HP_HK,
		    "Classic default LB=HP+HK");
	expect_true(classic[static_cast<size_t>(PadButton::LT)] ==
			    HistoryAction::MP_MK,
		    "Classic default LT=MP+MK");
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
			    HistoryAction::DP,
		    "Modern default RB=DP");
	expect_true(modern[static_cast<size_t>(PadButton::LB)] ==
			    HistoryAction::DI,
		    "Modern default LB=DI");
	expect_true(modern[static_cast<size_t>(PadButton::LT)] ==
			    HistoryAction::THROW,
		    "Modern default LT=THROW");
	expect_true(modern[static_cast<size_t>(PadButton::L3)] ==
			    HistoryAction::None,
		    "Modern default L3=None");
	expect_true(modern[static_cast<size_t>(PadButton::R3)] ==
			    HistoryAction::None,
		    "Modern default R3=None");

	// Separate storage when switching control mode
	HistoryConfig cfg;
	cfg.set_binding(ControlMode::Classic, PadButton::LB,
			HistoryAction::LP_LK);
	cfg.set_binding(ControlMode::Modern, PadButton::LB, HistoryAction::DP);
	cfg.control_mode = ControlMode::Classic;
	expect_true(cfg.binding_for(PadButton::LB) == HistoryAction::LP_LK,
		    "Classic LB preserved");
	cfg.control_mode = ControlMode::Modern;
	expect_true(cfg.binding_for(PadButton::LB) == HistoryAction::DP,
		    "Modern LB preserved");
	cfg.reset_bindings(ControlMode::Modern);
	expect_true(cfg.binding_for(PadButton::LB) == HistoryAction::DI,
		    "Modern reset restores LB to default DI");
	cfg.control_mode = ControlMode::Classic;
	expect_true(cfg.binding_for(PadButton::LB) == HistoryAction::LP_LK,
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
	// In Classic defaults, L3/R3 are None
	engine.on_button_pressed(PadButton::L3, 120);
	engine.on_button_pressed(PadButton::R3, 130);
	expect_true(engine.entries().empty(),
		    "unassigned buttons do not create entries");

	// Also ignored during combine window of an existing entry
	engine.on_direction_changed(Direction::Up, 200);
	engine.on_button_pressed(PadButton::L3, 205);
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
	engine.release_all_buttons(1800);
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

void expect_int(int64_t actual, int64_t expected, const std::string &msg)
{
	if (actual != expected) {
		std::cerr << "[FAIL] " << msg << ": expected " << expected
			  << ", got " << actual << "\n";
		++g_failures;
	}
}

void test_frames_from_duration_ms()
{
	expect_int(frames_from_duration_ms(0), 1, "frames: 0ms -> 1 (minimum)");
	expect_int(frames_from_duration_ms(16), 1, "frames: 16ms -> 1");
	expect_int(frames_from_duration_ms(25), 2,
		   "frames: 25ms (1.5 frames) rounds to 2");
	expect_int(frames_from_duration_ms(1000), 60, "frames: 1000ms -> 60");
	expect_int(frames_from_duration_ms(1650), 99, "frames: 1650ms -> 99");
	expect_int(frames_from_duration_ms(5000), 99,
		   "frames: 5000ms clamps to 99");
	expect_int(frames_from_duration_ms(-1), 1, "frames: -1ms -> 1");
	expect_int(frames_from_duration_ms(-100000), 1,
		   "frames: large negative -> 1");
	expect_int(frames_from_duration_ms(INT64_MAX), 99,
		   "frames: INT64_MAX clamps to 99 without overflow");
	expect_int(frames_from_duration_ms(1641), 98,
		   "frames: 1641ms (98.46) -> 98");
	expect_int(kHistoryFramesPerSecond, 60, "kHistoryFramesPerSecond");
	expect_int(kMaxHistoryFrameCount, 99, "kMaxHistoryFrameCount");
}

void test_frame_count_examples()
{
	// Specification 2.2, example 1 (plan B): LP 3 frames, 9 frames later LP
	// 3 frames again -> "LP 3, LP 3".
	{
		InputHistoryEngine engine;
		engine.on_button_pressed(PadButton::West, 1000);
		engine.on_button_released(PadButton::West, 1050);
		engine.on_button_pressed(PadButton::West, 1200);
		engine.on_button_released(PadButton::West, 1250);
		expect_true(engine.entries().size() == 2,
			    "example 1: two LP rows");
		if (engine.entries().size() == 2) {
			expect_int(engine.entries()[0].end_ms, 1250,
				   "example 1: newest row ends on release");
			expect_int(engine.entries()[1].end_ms, 1050,
				   "example 1: older row ends on release");
			expect_int(engine.frame_count(0, 9000), 3,
				   "example 1: newest LP 3");
			expect_int(engine.frame_count(1, 9000), 3,
				   "example 1: older LP 3");
		}
	}

	// Specification 2.2, example 2 (plan B): Down 30 frames, then LP for 3
	// frames while holding Down, Down released right after -> "Down 30,
	// Down+LP 3".
	{
		InputHistoryEngine engine;
		engine.on_direction_changed(Direction::Down, 1000);
		engine.on_button_pressed(PadButton::West, 1500);
		engine.on_button_released(PadButton::West, 1550);
		engine.on_direction_changed(Direction::Neutral, 1551);
		expect_true(engine.entries().size() == 2,
			    "example 2: two rows");
		if (engine.entries().size() == 2) {
			expect_dir(engine.entries()[0].direction,
				   Direction::Down, "example 2: newest Down");
			expect_actions(engine.entries()[0].buttons,
				       {HistoryAction::LP},
				       "example 2: newest has LP");
			expect_int(engine.frame_count(0, 9000), 3,
				   "example 2: Down+LP 3");
			expect_int(engine.entries()[0].end_ms, 1550,
				   "example 2: Down+LP ends on LP release");
			expect_int(engine.frame_count(1, 9000), 30,
				   "example 2: Down 30");
		}
	}

	// Down held 500ms -> 30.
	{
		InputHistoryEngine engine;
		engine.on_direction_changed(Direction::Down, 2000);
		engine.on_direction_changed(Direction::Neutral, 2500);
		expect_true(engine.entries().size() == 1, "Down 500ms: 1 row");
		expect_int(engine.frame_count(0, 99999), 30, "Down 500ms -> 30");
	}

	// LP held 50ms -> 3.
	{
		InputHistoryEngine engine;
		engine.on_button_pressed(PadButton::West, 3000);
		engine.on_button_released(PadButton::West, 3050);
		expect_int(engine.frame_count(0, 99999), 3, "LP 50ms -> 3");
	}

	// A new row ends the previous one at its time.
	{
		InputHistoryEngine engine;
		engine.on_direction_changed(Direction::Down, 100);
		engine.on_direction_changed(Direction::DownRight, 150);
		expect_true(engine.entries().size() == 2,
			    "new row: two rows");
		if (engine.entries().size() == 2) {
			expect_int(engine.entries()[1].end_ms, 150,
				   "new row: previous row ends at new row time");
			expect_int(engine.entries()[0].end_ms, -1,
				   "new row: newest row is ongoing");
		}
	}

	// Out of range index.
	{
		InputHistoryEngine engine;
		expect_int(engine.frame_count(0, 1000), 0,
			   "frame_count: empty history -> 0");
		engine.on_direction_changed(Direction::Up, 100);
		expect_int(engine.frame_count(1, 1000), 0,
			   "frame_count: index past end -> 0");
	}
}

void test_frame_count_ongoing()
{
	InputHistoryEngine engine;
	engine.on_direction_changed(Direction::Down, 1000);
	expect_true(engine.entries().size() == 1, "ongoing: 1 row");
	if (engine.entries().size() == 1) {
		expect_int(engine.entries()[0].end_ms, -1,
			   "ongoing: end_ms is -1");
	}
	expect_int(engine.frame_count(0, 1250), 15,
		   "ongoing: (now - start) 250ms -> 15");
	expect_int(engine.frame_count(0, 1000), 1, "ongoing: now == start -> 1");
	expect_int(engine.frame_count(0, 900), 1,
		   "ongoing: now before start -> 1");
	expect_int(engine.frame_count(0, 60000), 99, "ongoing: caps at 99");

	// Releasing an unrelated button does not end a direction-only row.
	engine.on_button_pressed(PadButton::L3, 1100);
	engine.on_button_released(PadButton::L3, 1200);
	expect_int(engine.entries()[0].end_ms, -1,
		   "ongoing: unmapped button does not end Down row");
}

void test_frame_count_simultaneous_merge()
{
	// LP and MP 20ms apart are one row; releasing LP while MP is held keeps
	// the row going.
	InputHistoryEngine engine;
	engine.on_button_pressed(PadButton::West, 1000);  // LP
	engine.on_button_pressed(PadButton::North, 1020); // MP (merged)
	expect_true(engine.entries().size() == 1, "merge: one row");
	if (engine.entries().size() != 1) {
		return;
	}
	expect_actions(engine.entries()[0].buttons,
		       {HistoryAction::LP, HistoryAction::MP},
		       "merge: LP+MP in one row");
	engine.on_button_released(PadButton::West, 1100);
	expect_int(engine.entries()[0].end_ms, -1,
		   "merge: releasing LP while MP held keeps row going");
	engine.on_button_released(PadButton::North, 1200);
	expect_int(engine.entries()[0].end_ms, 1200,
		   "merge: row ends when MP released too");
	expect_int(engine.frame_count(0, 9000), 12, "merge: 200ms -> 12");

	// A row that already ended goes back to ongoing when a press is merged
	// into it, then is judged again.
	engine.reset();
	engine.on_button_pressed(PadButton::West, 2000);  // LP
	engine.on_button_released(PadButton::West, 2010); // row ends
	expect_int(engine.entries()[0].end_ms, 2010, "re-merge: LP row ended");
	engine.on_button_pressed(PadButton::North, 2020); // MP merged
	expect_true(engine.entries().size() == 1, "re-merge: still one row");
	expect_int(engine.entries()[0].end_ms, -1,
		   "re-merge: merged press makes the row ongoing again");
	engine.on_button_released(PadButton::North, 2100);
	expect_int(engine.entries()[0].end_ms, 2100,
		   "re-merge: ends when MP released");

	// Direction merged into a row that ended by returning to neutral.
	engine.reset();
	engine.on_direction_changed(Direction::Down, 3000);
	engine.on_direction_changed(Direction::Neutral, 3010);
	expect_int(engine.entries()[0].end_ms, 3010,
		   "dir re-merge: Down row ended on neutral");
	engine.on_direction_changed(Direction::Right, 3020); // merged
	expect_true(engine.entries().size() == 1,
		    "dir re-merge: still one row");
	expect_dir(engine.entries()[0].direction, Direction::Right,
		   "dir re-merge: row is Right");
	expect_int(engine.entries()[0].end_ms, -1,
		   "dir re-merge: ongoing again");
	engine.on_direction_changed(Direction::Neutral, 3520);
	expect_int(engine.entries()[0].end_ms, 3520,
		   "dir re-merge: ends on neutral");

	// Two pad buttons mapped to the same action: the row lasts until both
	// are released.
	HistoryConfig cfg;
	cfg.set_binding(ControlMode::Classic, PadButton::North,
			HistoryAction::LP);
	InputHistoryEngine shared(cfg);
	shared.on_button_pressed(PadButton::West, 100);
	shared.on_button_pressed(PadButton::North, 110);
	expect_true(shared.entries().size() == 1, "shared action: one row");
	shared.on_button_released(PadButton::West, 150);
	expect_int(shared.entries()[0].end_ms, -1,
		   "shared action: other button mapped to LP still held");
	shared.on_button_released(PadButton::North, 200);
	expect_int(shared.entries()[0].end_ms, 200,
		   "shared action: ends when no mapped button is held");
}

void test_frame_count_button_then_direction()
{
	// LP held, then Down: the Down+LP row ends when LP is released.
	InputHistoryEngine engine;
	engine.on_button_pressed(PadButton::West, 1000);
	engine.on_direction_changed(Direction::Down, 1500);
	expect_true(engine.entries().size() == 2, "LP then Down: two rows");
	if (engine.entries().size() != 2) {
		return;
	}
	expect_dir(engine.entries()[0].direction, Direction::Down,
		   "LP then Down: newest Down");
	expect_actions(engine.entries()[0].buttons, {HistoryAction::LP},
		       "LP then Down: newest has held LP");
	expect_int(engine.entries()[1].end_ms, 1500,
		   "LP then Down: LP row ends at Down row");
	expect_int(engine.entries()[0].end_ms, -1,
		   "LP then Down: Down+LP ongoing while both held");
	engine.on_button_released(PadButton::West, 1600);
	expect_int(engine.entries()[0].end_ms, 1600,
		   "LP then Down: Down+LP ends on LP release");
	engine.on_direction_changed(Direction::Neutral, 1700);
	expect_int(engine.entries()[0].end_ms, 1600,
		   "LP then Down: later neutral does not move the end");
	expect_int(engine.frame_count(0, 9000), 6,
		   "LP then Down: Down+LP 100ms -> 6");
	expect_int(engine.frame_count(1, 9000), 30,
		   "LP then Down: LP 500ms -> 30");

	// Down+LP row also ends when Down is let go while LP is still held.
	engine.reset();
	engine.on_direction_changed(Direction::Down, 2000);
	engine.on_button_pressed(PadButton::West, 2100);
	engine.on_direction_changed(Direction::Neutral, 2200);
	expect_int(engine.entries()[0].end_ms, 2200,
		   "Down+LP: ends on neutral even while LP held");
}

void test_frame_count_hide_neutral()
{
	// hide_neutral = true: returning to neutral makes no row but ends it.
	{
		InputHistoryEngine engine;
		engine.on_direction_changed(Direction::Right, 1000);
		engine.on_direction_changed(Direction::Neutral, 1100);
		expect_true(engine.entries().size() == 1,
			    "hide on: neutral adds no row");
		expect_int(engine.entries()[0].end_ms, 1100,
			   "hide on: Right row ends on neutral");
		expect_int(engine.frame_count(0, 9000), 6,
			   "hide on: Right 100ms -> 6");

		// Button at neutral: ongoing until released.
		engine.on_button_pressed(PadButton::West, 2000);
		expect_int(engine.entries()[0].end_ms, -1,
			   "hide on: neutral LP row ongoing");
		engine.on_button_released(PadButton::West, 2050);
		expect_int(engine.frame_count(0, 9000), 3,
			   "hide on: neutral LP 3");
	}

	// hide_neutral = false: the neutral row ends the Right row and then
	// lasts until the next direction.
	{
		HistoryConfig cfg;
		cfg.hide_neutral = false;
		InputHistoryEngine engine(cfg);
		engine.on_direction_changed(Direction::Right, 1000);
		engine.on_direction_changed(Direction::Neutral, 1100);
		expect_true(engine.entries().size() == 2,
			    "hide off: neutral row made");
		if (engine.entries().size() != 2) {
			return;
		}
		expect_int(engine.entries()[1].end_ms, 1100,
			   "hide off: Right row ends at neutral row");
		expect_int(engine.entries()[0].end_ms, -1,
			   "hide off: neutral row ongoing");
		expect_int(engine.frame_count(0, 1400), 18,
			   "hide off: neutral row counts to now");
		engine.on_direction_changed(Direction::Down, 1400);
		expect_int(engine.entries()[1].end_ms, 1400,
			   "hide off: neutral row ends at Down");
		expect_int(engine.frame_count(1, 9000), 18,
			   "hide off: neutral 300ms -> 18");
	}
}

void test_frame_count_unmapped_release()
{
	InputHistoryEngine engine;
	engine.on_button_pressed(PadButton::West, 1000); // LP
	engine.on_button_pressed(PadButton::L3, 1005);   // unmapped
	engine.on_button_released(PadButton::L3, 1100);
	expect_int(engine.entries()[0].end_ms, -1,
		   "unmapped release: LP row keeps going");
	engine.on_button_released(PadButton::West, 1200);
	expect_int(engine.entries()[0].end_ms, 1200,
		   "unmapped release: ends on LP release");

	// Releasing a mapped button that is not in the newest row does not end it.
	engine.reset();
	engine.on_button_pressed(PadButton::West, 1000);  // LP row
	engine.on_button_pressed(PadButton::South, 1500); // LP+LK row
	engine.on_button_released(PadButton::South, 1600);
	expect_int(engine.entries()[0].end_ms, -1,
		   "other release: LP+LK row lasts while LP held");
	engine.on_button_released(PadButton::West, 1700);
	expect_int(engine.entries()[0].end_ms, 1700,
		   "other release: LP+LK row ends with LP release");
}

void test_frame_count_release_all_and_reset()
{
	InputHistoryEngine engine;
	engine.on_direction_changed(Direction::Down, 1000);
	engine.on_button_pressed(PadButton::West, 1100); // Down+LP
	engine.release_all_buttons(1300);
	expect_int(engine.entries()[0].end_ms, 1300,
		   "release_all: Down+LP row ends");
	expect_int(engine.frame_count(0, 9000), 12,
		   "release_all: 200ms -> 12");

	// A direction-only row is not ended by release_all_buttons.
	engine.on_direction_changed(Direction::Right, 2000);
	engine.release_all_buttons(2100);
	expect_int(engine.entries()[0].end_ms, -1,
		   "release_all: direction-only row keeps going");

	// reset clears rows and held buttons; a new press is accepted and
	// counted from its own start.
	engine.reset();
	engine.on_button_pressed(PadButton::West, 3000);
	engine.reset();
	expect_true(engine.entries().empty(), "reset: no rows");
	expect_int(engine.frame_count(0, 4000), 0, "reset: no frame count");
	engine.on_button_pressed(PadButton::West, 5000);
	expect_true(engine.entries().size() == 1,
		    "reset: LP accepted after reset");
	expect_int(engine.entries()[0].end_ms, -1, "reset: new row ongoing");
	engine.on_button_released(PadButton::West, 5050);
	expect_int(engine.frame_count(0, 9000), 3, "reset: new LP 3");
}

void test_numpad_digit()
{
	expect_int(numpad_digit(Direction::Up), 8, "numpad Up");
	expect_int(numpad_digit(Direction::UpRight), 9, "numpad UpRight");
	expect_int(numpad_digit(Direction::Right), 6, "numpad Right");
	expect_int(numpad_digit(Direction::DownRight), 3, "numpad DownRight");
	expect_int(numpad_digit(Direction::Down), 2, "numpad Down");
	expect_int(numpad_digit(Direction::DownLeft), 1, "numpad DownLeft");
	expect_int(numpad_digit(Direction::Left), 4, "numpad Left");
	expect_int(numpad_digit(Direction::UpLeft), 7, "numpad UpLeft");
	expect_int(numpad_digit(Direction::Neutral), 5, "numpad Neutral");
}

std::vector<HistoryAction> to_vector(const ExpandedHistoryAction &expanded)
{
	return std::vector<HistoryAction>(expanded.begin(), expanded.end());
}

struct ComboSpec {
	HistoryAction combo;
	const char *key;
	ControlMode mode;
	std::vector<HistoryAction> parts;
};

const std::vector<ComboSpec> &combo_specs()
{
	using A = HistoryAction;
	static const std::vector<ComboSpec> kSpecs = {
		{A::LP_LK, "LP+LK", ControlMode::Classic, {A::LP, A::LK}},
		{A::MP_MK, "MP+MK", ControlMode::Classic, {A::MP, A::MK}},
		{A::HP_HK, "HP+HK", ControlMode::Classic, {A::HP, A::HK}},
		{A::LP_MP, "LP+MP", ControlMode::Classic, {A::LP, A::MP}},
		{A::LP_HP, "LP+HP", ControlMode::Classic, {A::LP, A::HP}},
		{A::MP_HP, "MP+HP", ControlMode::Classic, {A::MP, A::HP}},
		{A::LP_MP_HP, "LP+MP+HP", ControlMode::Classic,
		 {A::LP, A::MP, A::HP}},
		{A::LK_MK, "LK+MK", ControlMode::Classic, {A::LK, A::MK}},
		{A::LK_HK, "LK+HK", ControlMode::Classic, {A::LK, A::HK}},
		{A::MK_HK, "MK+HK", ControlMode::Classic, {A::MK, A::HK}},
		{A::LK_MK_HK, "LK+MK+HK", ControlMode::Classic,
		 {A::LK, A::MK, A::HK}},
		{A::L_M, "L+M", ControlMode::Modern, {A::L, A::M}},
		{A::L_H, "L+H", ControlMode::Modern, {A::L, A::H}},
		{A::M_H, "M+H", ControlMode::Modern, {A::M, A::H}},
		{A::L_M_H, "L+M+H", ControlMode::Modern, {A::L, A::M, A::H}},
		{A::H_SP, "H+SP", ControlMode::Modern, {A::H, A::SP}},
	};
	return kSpecs;
}

void test_expand_history_action()
{
	expect_true(combo_specs().size() == 16, "16 combo kinds");
	for (const ComboSpec &spec : combo_specs()) {
		expect_actions(to_vector(expand_history_action(spec.combo)),
			       spec.parts,
			       std::string("expand combo ") + spec.key);
	}
	expect_actions(to_vector(expand_history_action(HistoryAction::LP)),
		       {HistoryAction::LP}, "expand single LP");
	expect_actions(to_vector(expand_history_action(HistoryAction::DP)),
		       {HistoryAction::DP}, "expand single DP");
	expect_actions(to_vector(expand_history_action(HistoryAction::THROW)),
		       {HistoryAction::THROW}, "expand single THROW");
	expect_true(expand_history_action(HistoryAction::None).empty(),
		    "expand None is empty");
	const ExpandedHistoryAction lmh =
		expand_history_action(HistoryAction::LP_MP_HP);
	expect_true(lmh.contains(HistoryAction::MP) &&
			    !lmh.contains(HistoryAction::LK),
		    "ExpandedHistoryAction::contains");
}

void test_combo_key_conversions_and_modes()
{
	for (const ComboSpec &spec : combo_specs()) {
		const std::string key = history_action_to_key(spec.combo);
		expect_true(key == spec.key,
			    std::string("combo to_key: ") + spec.key);
		HistoryAction parsed = HistoryAction::None;
		expect_true(history_action_from_key(spec.key, parsed) &&
				    parsed == spec.combo,
			    std::string("combo round-trip: ") + spec.key);

		const ControlMode other = spec.mode == ControlMode::Classic
						  ? ControlMode::Modern
						  : ControlMode::Classic;
		expect_true(is_action_valid_for_mode(spec.mode, spec.combo),
			    std::string("combo valid in own mode: ") +
				    spec.key);
		expect_true(!is_action_valid_for_mode(other, spec.combo),
			    std::string("combo invalid in other mode: ") +
				    spec.key);
	}

	HistoryAction bad = HistoryAction::LP;
	expect_true(!history_action_from_key("LP+XX", bad),
		    "unknown combo key rejected");
	expect_true(!history_action_from_key("lp+lk", bad),
		    "combo key is case sensitive");
	expect_true(!history_action_from_key("UNKNOWN", bad),
		    "unknown action key still rejected");

	// Available list: the existing actions first, then the combos in the
	// specification's order. Classic has no DP / DI / THROW (0.6.0, 4.11).
	const std::vector<HistoryAction> classic_expected = {
		HistoryAction::None,     HistoryAction::LP,
		HistoryAction::MP,       HistoryAction::HP,
		HistoryAction::LK,       HistoryAction::MK,
		HistoryAction::HK,
		HistoryAction::LP_LK,    HistoryAction::MP_MK,
		HistoryAction::HP_HK,    HistoryAction::LP_MP,
		HistoryAction::LP_HP,    HistoryAction::MP_HP,
		HistoryAction::LP_MP_HP, HistoryAction::LK_MK,
		HistoryAction::LK_HK,    HistoryAction::MK_HK,
		HistoryAction::LK_MK_HK,
	};
	expect_actions(available_actions_for_mode(ControlMode::Classic),
		       classic_expected, "Classic available actions");
	const std::vector<HistoryAction> modern_expected = {
		HistoryAction::None, HistoryAction::L,    HistoryAction::M,
		HistoryAction::H,    HistoryAction::SP,   HistoryAction::AUTO,
		HistoryAction::DP,   HistoryAction::DI,   HistoryAction::THROW,
		HistoryAction::L_M,  HistoryAction::L_H,  HistoryAction::M_H,
		HistoryAction::L_M_H, HistoryAction::H_SP,
	};
	expect_actions(available_actions_for_mode(ControlMode::Modern),
		       modern_expected, "Modern available actions");
	for (ControlMode mode : {ControlMode::Classic, ControlMode::Modern}) {
		for (HistoryAction act : available_actions_for_mode(mode)) {
			expect_true(is_action_valid_for_mode(mode, act),
				    std::string("available action is valid: ") +
					    history_action_to_key(act));
		}
	}
}

void test_back_button()
{
	// pad.back conversion both ways.
	expect_true(std::string(pad_button_to_key(PadButton::Back)) ==
			    "pad.back",
		    "Back to_key is pad.back");
	PadButton parsed = PadButton::South;
	expect_true(pad_button_from_key("pad.back", parsed) &&
			    parsed == PadButton::Back,
		    "pad.back from_key is Back");
	expect_int(static_cast<int64_t>(kPadButtonCount), 11,
		   "kPadButtonCount is 11");
	// The original 10 buttons keep their numbers.
	expect_int(static_cast<int64_t>(PadButton::R3), 9, "R3 index stays 9");
	expect_int(static_cast<int64_t>(PadButton::Back), 10, "Back index 10");

	// Default: Back is None in both modes.
	expect_true(default_bindings(ControlMode::Classic)[static_cast<size_t>(
			    PadButton::Back)] == HistoryAction::None,
		    "Classic default Back=None");
	expect_true(default_bindings(ControlMode::Modern)[static_cast<size_t>(
			    PadButton::Back)] == HistoryAction::None,
		    "Modern default Back=None");

	// Unassigned Back makes no row.
	{
		InputHistoryEngine engine;
		engine.on_button_pressed(PadButton::Back, 100);
		expect_true(engine.entries().empty(),
			    "unassigned Back makes no row");
	}

	// Back can be bound (single action and combo) and makes a row.
	{
		HistoryConfig cfg;
		cfg.set_binding(ControlMode::Classic, PadButton::Back,
				HistoryAction::HK);
		InputHistoryEngine engine(cfg);
		engine.on_button_pressed(PadButton::Back, 1000);
		expect_true(engine.entries().size() == 1,
			    "bound Back makes a row");
		if (engine.entries().size() == 1) {
			expect_actions(engine.entries()[0].buttons,
				       {HistoryAction::HK}, "Back row has HK");
		}
		engine.on_button_released(PadButton::Back, 1050);
		expect_int(engine.entries()[0].end_ms, 1050,
			   "Back row ends on release");
	}
	{
		HistoryConfig cfg;
		cfg.control_mode = ControlMode::Modern;
		cfg.set_binding(ControlMode::Modern, PadButton::Back,
				HistoryAction::H_SP);
		InputHistoryEngine engine(cfg);
		engine.on_button_pressed(PadButton::Back, 1000);
		expect_true(engine.entries().size() == 1,
			    "Back bound to H+SP makes a row");
		if (engine.entries().size() == 1) {
			expect_actions(engine.entries()[0].buttons,
				       {HistoryAction::H, HistoryAction::SP},
				       "Back H+SP row has H, SP");
		}
	}
}

void test_default_bindings_unchanged_for_original_buttons()
{
	using A = HistoryAction;
	// 0.5.0 defaults for the original 10 buttons (South .. R3 order).
	// Exception (0.6.0, 4.11): classic LB / LT were DI / DP and are now the
	// combos with the same meaning, HP+HK / MP+MK.
	const A classic_050[10] = {A::LK, A::MK,    A::LP, A::MP, A::HP_HK,
				   A::HP, A::MP_MK, A::HK, A::None, A::None};
	const A modern_050[10] = {A::M,  A::H,     A::L,    A::SP,   A::DI,
				  A::DP, A::THROW, A::AUTO, A::None, A::None};
	const ButtonBindings classic = default_bindings(ControlMode::Classic);
	const ButtonBindings modern = default_bindings(ControlMode::Modern);
	for (size_t i = 0; i < 10; ++i) {
		const std::string name =
			pad_button_to_key(static_cast<PadButton>(i));
		expect_true(classic[i] == classic_050[i],
			    "Classic 0.5.0 default unchanged: " + name);
		expect_true(modern[i] == modern_050[i],
			    "Modern 0.5.0 default unchanged: " + name);
	}
}

void test_combo_button_rows()
{
	// One combo button press makes one row with separated, ordered icons.
	{
		HistoryConfig cfg;
		cfg.set_binding(ControlMode::Classic, PadButton::L3,
				HistoryAction::LK_MK_HK);
		InputHistoryEngine engine(cfg);
		engine.on_button_pressed(PadButton::L3, 1000);
		expect_true(engine.entries().size() == 1,
			    "combo press: one row");
		if (engine.entries().size() == 1) {
			expect_actions(engine.entries()[0].buttons,
				       {HistoryAction::LK, HistoryAction::MK,
					HistoryAction::HK},
				       "combo press: LK, MK, HK");
		}
	}

	// Combo parts are sorted with other held actions (classic order).
	{
		HistoryConfig cfg;
		cfg.set_binding(ControlMode::Classic, PadButton::LT,
				HistoryAction::HK);
		cfg.set_binding(ControlMode::Classic, PadButton::L3,
				HistoryAction::MP_MK);
		InputHistoryEngine engine(cfg);
		engine.on_button_pressed(PadButton::LT, 1000); // HK
		engine.on_button_pressed(PadButton::L3, 1010); // MP+MK
		engine.on_button_pressed(PadButton::West, 1020); // LP
		expect_true(engine.entries().size() == 1,
			    "combo merge: one row");
		if (engine.entries().size() == 1) {
			expect_actions(engine.entries()[0].buttons,
				       {HistoryAction::LP, HistoryAction::MP,
					HistoryAction::MK, HistoryAction::HK},
				       "combo merge: LP, MP, MK, HK");
		}
	}

	// Holding LP+MP, then pressing LP: LP is shown once.
	{
		HistoryConfig cfg;
		cfg.set_binding(ControlMode::Classic, PadButton::L3,
				HistoryAction::LP_MP);
		InputHistoryEngine engine(cfg);
		engine.on_button_pressed(PadButton::L3, 1000);   // LP+MP
		engine.on_button_pressed(PadButton::West, 1010); // LP (merged)
		expect_true(engine.entries().size() == 1,
			    "overlap within window: one row");
		if (engine.entries().size() == 1) {
			expect_actions(engine.entries()[0].buttons,
				       {HistoryAction::LP, HistoryAction::MP},
				       "overlap within window: no duplicate LP");
		}
		engine.on_button_released(PadButton::West, 1100);
		engine.on_button_pressed(PadButton::West, 1200); // new row
		expect_true(engine.entries().size() == 2,
			    "overlap later: new row");
		if (engine.entries().size() == 2) {
			expect_actions(engine.entries()[0].buttons,
				       {HistoryAction::LP, HistoryAction::MP},
				       "overlap later: no duplicate LP");
		}
	}

	// Releasing the combo button ends the row (frame count stops).
	{
		HistoryConfig cfg;
		cfg.set_binding(ControlMode::Classic, PadButton::L3,
				HistoryAction::LP_LK);
		InputHistoryEngine engine(cfg);
		engine.on_button_pressed(PadButton::L3, 1000);
		expect_int(engine.entries()[0].end_ms, -1,
			   "combo release: ongoing while held");
		engine.on_button_released(PadButton::L3, 1100);
		expect_int(engine.entries()[0].end_ms, 1100,
			   "combo release: row ends on release");
		expect_int(engine.frame_count(0, 9000), 6,
			   "combo release: 100ms -> 6");
	}

	// A held button bound to one part keeps the combo row going.
	{
		HistoryConfig cfg;
		cfg.set_binding(ControlMode::Classic, PadButton::L3,
				HistoryAction::LP_MP);
		InputHistoryEngine engine(cfg);
		engine.on_button_pressed(PadButton::L3, 1000);   // LP+MP
		engine.on_button_pressed(PadButton::North, 1010); // MP (merged)
		engine.on_button_released(PadButton::L3, 1100);
		expect_int(engine.entries()[0].end_ms, -1,
			   "combo part held: row keeps going");
		engine.on_button_released(PadButton::North, 1200);
		expect_int(engine.entries()[0].end_ms, 1200,
			   "combo part held: ends when MP released");
	}

	// A held combo button keeps a single-action row going when it shares
	// that action.
	{
		HistoryConfig cfg;
		cfg.set_binding(ControlMode::Classic, PadButton::L3,
				HistoryAction::LP_MP);
		InputHistoryEngine engine(cfg);
		engine.on_button_pressed(PadButton::West, 1000); // LP row
		engine.on_button_pressed(PadButton::L3, 1500);   // LP+MP row
		engine.on_button_released(PadButton::West, 1600);
		expect_int(engine.entries()[0].end_ms, -1,
			   "combo shares action: row keeps going");
		engine.on_button_released(PadButton::L3, 1700);
		expect_int(engine.entries()[0].end_ms, 1700,
			   "combo shares action: ends on combo release");
	}

	// Modern combo in Modern mode.
	{
		HistoryConfig cfg;
		cfg.control_mode = ControlMode::Modern;
		cfg.set_binding(ControlMode::Modern, PadButton::R3,
				HistoryAction::L_M_H);
		InputHistoryEngine engine(cfg);
		engine.on_button_pressed(PadButton::North, 1000); // SP
		engine.on_button_pressed(PadButton::R3, 1010);    // L+M+H
		expect_true(engine.entries().size() == 1,
			    "modern combo: one row");
		if (engine.entries().size() == 1) {
			expect_actions(engine.entries()[0].buttons,
				       {HistoryAction::L, HistoryAction::M,
					HistoryAction::H, HistoryAction::SP},
				       "modern combo: L, M, H, SP");
		}
	}

	// History rows never contain combo values.
	{
		HistoryConfig cfg;
		cfg.set_binding(ControlMode::Classic, PadButton::L3,
				HistoryAction::LP_MP_HP);
		cfg.set_binding(ControlMode::Classic, PadButton::R3,
				HistoryAction::HP_HK);
		InputHistoryEngine engine(cfg);
		engine.on_direction_changed(Direction::Down, 900);
		engine.on_button_pressed(PadButton::L3, 1000);
		engine.on_button_pressed(PadButton::R3, 1100);
		engine.on_direction_changed(Direction::Right, 1200);
		bool any_combo = false;
		for (const HistoryEntry &entry : engine.entries()) {
			for (HistoryAction act : entry.buttons) {
				if (expand_history_action(act).count != 1) {
					any_combo = true;
				}
			}
		}
		expect_true(!any_combo, "rows hold no combo values");
		if (!engine.entries().empty()) {
			expect_actions(engine.entries()[0].buttons,
				       {HistoryAction::LP, HistoryAction::MP,
					HistoryAction::HP, HistoryAction::HK},
				       "two combos held: LP, MP, HP, HK");
		}
	}
}

void test_classic_has_no_dedicated_parry_impact_throw()
{
	using A = HistoryAction;
	// DP / DI / THROW: invalid in classic, still valid in modern.
	for (A act : {A::DP, A::DI, A::THROW}) {
		const std::string key = history_action_to_key(act);
		expect_true(!is_action_valid_for_mode(ControlMode::Classic, act),
			    "classic rejects " + key);
		expect_true(is_action_valid_for_mode(ControlMode::Modern, act),
			    "modern accepts " + key);
		for (A listed : available_actions_for_mode(ControlMode::Classic)) {
			expect_true(listed != act, "classic list lacks " + key);
		}
		bool in_modern = false;
		for (A listed : available_actions_for_mode(ControlMode::Modern)) {
			in_modern = in_modern || listed == act;
		}
		expect_true(in_modern, "modern list has " + key);
		// The keys are still read (modern uses them).
		A parsed = A::None;
		expect_true(history_action_from_key(key, parsed) && parsed == act,
			    "key still read: " + key);
	}

	// Migration of old classic values.
	expect_true(migrate_classic_action(A::DP) == A::MP_MK,
		    "migrate DP -> MP+MK");
	expect_true(migrate_classic_action(A::DI) == A::HP_HK,
		    "migrate DI -> HP+HK");
	expect_true(migrate_classic_action(A::THROW) == A::LP_LK,
		    "migrate THROW -> LP+LK");
	for (A act : {A::None, A::LP, A::MP, A::HP, A::LK, A::MK, A::HK,
		      A::LP_LK, A::MP_MK, A::HP_HK, A::LP_MP, A::LK_MK_HK, A::L,
		      A::SP, A::AUTO, A::H_SP}) {
		expect_true(migrate_classic_action(act) == act,
			    std::string("migrate keeps ") +
				    history_action_to_key(act));
		expect_true(is_action_valid_for_mode(
				    ControlMode::Classic,
				    migrate_classic_action(act)) ==
				    is_action_valid_for_mode(ControlMode::Classic,
							     act),
			    std::string("migrate keeps validity of ") +
				    history_action_to_key(act));
	}
	// Every migrated value is a valid classic choice.
	for (A act : {A::DP, A::DI, A::THROW}) {
		expect_true(is_action_valid_for_mode(ControlMode::Classic,
						     migrate_classic_action(act)),
			    std::string("migrated value valid in classic: ") +
				    history_action_to_key(act));
	}

	// A saved old value, read as the source does (key -> migrate), makes
	// a row with the combo's icons.
	struct Case {
		const char *saved;
		A first;
		A second;
	};
	const Case cases[] = {
		{"DP", A::MP, A::MK},
		{"DI", A::HP, A::HK},
		{"THROW", A::LP, A::LK},
	};
	for (const Case &c : cases) {
		A act = A::None;
		expect_true(history_action_from_key(c.saved, act),
			    std::string("old key read: ") + c.saved);
		act = migrate_classic_action(act);
		HistoryConfig cfg;
		cfg.control_mode = ControlMode::Classic;
		cfg.set_binding(ControlMode::Classic, PadButton::LT, act);
		InputHistoryEngine engine(cfg);
		engine.on_button_pressed(PadButton::LT, 1000);
		expect_true(engine.entries().size() == 1,
			    std::string("migrated binding makes a row: ") +
				    c.saved);
		if (engine.entries().size() == 1) {
			expect_actions(engine.entries()[0].buttons,
				       {c.first, c.second},
				       std::string("migrated binding icons: ") +
					       c.saved);
		}
	}

	// Classic defaults: LB gives HP, HK and LT gives MP, MK.
	{
		InputHistoryEngine engine;
		engine.on_button_pressed(PadButton::LB, 1000);
		engine.on_button_released(PadButton::LB, 1050);
		engine.on_button_pressed(PadButton::LT, 2000);
		expect_true(engine.entries().size() == 2,
			    "classic default LB / LT make two rows");
		if (engine.entries().size() == 2) {
			expect_actions(engine.entries()[0].buttons,
				       {A::MP, A::MK}, "classic default LT: MP, MK");
			expect_actions(engine.entries()[1].buttons,
				       {A::HP, A::HK}, "classic default LB: HP, HK");
		}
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
	test_frames_from_duration_ms();
	test_frame_count_examples();
	test_frame_count_ongoing();
	test_frame_count_simultaneous_merge();
	test_frame_count_button_then_direction();
	test_frame_count_hide_neutral();
	test_frame_count_unmapped_release();
	test_frame_count_release_all_and_reset();
	test_numpad_digit();
	test_expand_history_action();
	test_combo_key_conversions_and_modes();
	test_back_button();
	test_default_bindings_unchanged_for_original_buttons();
	test_combo_button_rows();
	test_classic_has_no_dedicated_parry_impact_throw();

	if (g_failures > 0) {
		std::cerr << "FAILED: " << g_failures << " assertion(s)\n";
		return 1;
	}

	std::cout << "ALL INPUT HISTORY LOGIC TESTS PASSED\n";
	return 0;
}
