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

// The first skin of a new input overlay source (0.6.0 A1) and the cache
// that remembers what was read from each layout.json (0.6.0 A3).

#include "logic/skin-catalog-logic.hpp"
#include "logic/stamp-cache.hpp"

#include <iostream>
#include <string>
#include <vector>

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool ok, const std::string &what)
{
	++g_checks;
	if (!ok) {
		std::cerr << "[FAIL] " << what << "\n";
		++g_failures;
	}
}

void expect_default(const std::vector<std::string> &ids,
		    const std::string &want, const std::string &what)
{
	const std::string got = ofg::preferred_default_skin_id(ids);
	check(got == want, what + ": want '" + want + "', got '" + got + "'");
}

void test_preferred_default()
{
	check(std::string(ofg::kPreferredDefaultSkinId) == "ow-wasd",
	      "kPreferredDefaultSkinId is ow-wasd");

	// The bundled skins in ID order (arcade-stick comes first).
	const std::vector<std::string> bundled = {
		"arcade-stick",      "arrows-space", "fps-wide",
		"fps-wide-keyboard", "keyboard-65",  "leverless",
		"mouse-only",        "ow-wasd",      "ow-wasd-keyboard",
		"ps-basic",          "xbox-basic"};
	expect_default(bundled, "ow-wasd", "ow-wasd present");

	expect_default({"ow-wasd"}, "ow-wasd", "ow-wasd only");

	// Without ow-wasd: the first in ID order (the rule of 0.5.0).
	expect_default({"arcade-stick", "fps-wide", "ow-wasd-keyboard"},
		       "arcade-stick", "ow-wasd absent");
	expect_default({"ow-wasd-stylish", "zzz"}, "ow-wasd-stylish",
		       "only a similar ID");

	expect_default({}, "", "empty list");
}

void test_stamp_cache()
{
	ofg::StampCache<std::string> cache;
	const ofg::FileStamp a{100, 10};
	const ofg::FileStamp newer{200, 10};
	const ofg::FileStamp bigger{100, 11};

	check(cache.size() == 0, "new cache is empty");
	check(cache.find("x", a) == nullptr, "nothing found in an empty cache");

	cache.put("x", a, "first");
	const std::string *hit = cache.find("x", a);
	check(hit != nullptr && *hit == "first", "same stamp: value is used");
	check(cache.find("x", newer) == nullptr,
	      "different write time: value is not used");
	check(cache.find("x", bigger) == nullptr,
	      "different size: value is not used");
	check(cache.find("y", a) == nullptr, "unknown key: nothing found");

	// A changed file is stored again under the same key.
	cache.put("x", newer, "second");
	check(cache.size() == 1, "put on the same key replaces");
	hit = cache.find("x", newer);
	check(hit != nullptr && *hit == "second", "replaced value is used");
	check(cache.find("x", a) == nullptr, "old stamp no longer matches");

	cache.put("y", a, "y");
	cache.put("z", a, "z");
	check(cache.size() == 3, "three keys stored");

	// Files not found this time are forgotten.
	cache.keep_only({"x", "z", "not-stored"});
	check(cache.size() == 2, "keep_only drops the missing key");
	check(cache.find("y", a) == nullptr, "dropped key is not found");
	hit = cache.find("z", a);
	check(hit != nullptr && *hit == "z", "kept key is still found");
	hit = cache.find("x", newer);
	check(hit != nullptr && *hit == "second", "kept key keeps its value");

	cache.keep_only({});
	check(cache.size() == 0, "keep_only with no keys empties the cache");

	cache.put("x", a, "again");
	cache.put("y", a, "again");
	cache.clear();
	check(cache.size() == 0, "clear empties the cache");
	check(cache.find("x", a) == nullptr, "nothing found after clear");
}

// ---- Designs and shapes (0.6.0, A2) ---------------------------------------

void test_shape_table()
{
	const std::vector<std::string> want = {
		"ow-wasd",      "ow-wasd-keyboard", "fps-wide",
		"fps-wide-keyboard", "keyboard-65", "arrows-space",
		"mouse-only",   "ps-basic",         "xbox-basic",
		"leverless",    "arcade-stick"};
	check(ofg::kSkinShapeCount == want.size(), "11 shapes");
	for (size_t i = 0; i < want.size() && i < ofg::kSkinShapeCount; ++i) {
		check(want[i] == ofg::kSkinShapes[i].id,
		      "shape " + std::to_string(i) + " is " + want[i]);
	}
}

void expect_key(const std::string &id, const std::string &want)
{
	const std::string got = ofg::skin_design_key(id);
	check(got == want, "skin_design_key('" + id + "'): want '" + want +
				   "', got '" + got + "'");
}

void expect_shape(const std::string &id, const std::string &want)
{
	const std::string got = ofg::skin_shape_id(id);
	check(got == want, "skin_shape_id('" + id + "'): want '" + want +
				   "', got '" + got + "'");
}

void test_design_key()
{
	for (size_t i = 0; i < ofg::kSkinShapeCount; ++i) {
		const std::string shape = ofg::kSkinShapes[i].id;
		expect_key(shape, "@standard");
		expect_shape(shape, shape);
		expect_key(shape + "-stylish", "stylish");
		expect_shape(shape + "-stylish", shape);
	}
	// The longer shape ID wins.
	expect_key("fps-wide-keyboard-cat-paw", "cat-paw");
	expect_shape("fps-wide-keyboard-cat-paw", "fps-wide-keyboard");
	expect_key("ow-wasd-keyboard-liquid-glass", "liquid-glass");
	expect_shape("ow-wasd-keyboard-liquid-glass", "ow-wasd-keyboard");
	expect_key("ow-wasd-liquid-glass", "liquid-glass");
	expect_shape("ow-wasd-liquid-glass", "ow-wasd");
	expect_key("fps-wide-tactical-hud", "tactical-hud");

	// Not made of a shape ID.
	expect_key("test-keyboard", "@other");
	expect_shape("test-keyboard", "");
	expect_key("xbox-neon-sample", "@other");
	expect_key("ow-wasd-", "@other");
	expect_shape("ow-wasd-", "");
	expect_key("fps-wider", "@other");
	expect_key("history-basic", "@other");
	expect_key("", "@other");
	expect_shape("", "");
}

std::string join(const std::vector<std::string> &ids)
{
	std::string out;
	for (const auto &id : ids) {
		out += (out.empty() ? "" : ",") + id;
	}
	return out;
}

void test_group_skins()
{
	// Discovery order is ID order; bundled skins plus user designs.
	const std::vector<ofg::CatalogSkin> skins = {
		{"arcade-stick", true},
		{"arcade-stick-liquid-glass", true},
		{"arcade-stick-stylish", false},
		{"fps-wide", true},
		{"fps-wide-keyboard", true},
		{"fps-wide-keyboard-cat-paw", false},
		{"fps-wide-liquid-glass", true},
		{"fps-wide-stylish", false},
		{"my-own", false},
		{"ow-wasd", true},
		{"ow-wasd-cat-paw", false},
		{"ow-wasd-keyboard", true},
		{"ow-wasd-liquid-glass", true},
		{"ow-wasd-stylish", false},
		{"test-keyboard", false},
		{"xbox-basic-aurora", false},
	};
	const auto groups = ofg::group_skins_by_design(skins);
	std::vector<std::string> keys;
	for (const auto &g : groups) {
		keys.push_back(g.key);
	}
	check(join(keys) ==
		      "@standard,liquid-glass,aurora,cat-paw,stylish,@other",
	      "design order: " + join(keys));
	if (groups.size() != 6) {
		return;
	}
	check(join(groups[0].skin_ids) ==
		      "ow-wasd,ow-wasd-keyboard,fps-wide,fps-wide-keyboard,arcade-stick",
	      "standard in shape order: " + join(groups[0].skin_ids));
	check(join(groups[1].skin_ids) ==
		      "ow-wasd-liquid-glass,fps-wide-liquid-glass,arcade-stick-liquid-glass",
	      "liquid-glass in shape order: " + join(groups[1].skin_ids));
	check(join(groups[2].skin_ids) == "xbox-basic-aurora",
	      "aurora: " + join(groups[2].skin_ids));
	check(join(groups[3].skin_ids) ==
		      "ow-wasd-cat-paw,fps-wide-keyboard-cat-paw",
	      "cat-paw in shape order: " + join(groups[3].skin_ids));
	check(join(groups[4].skin_ids) ==
		      "ow-wasd-stylish,fps-wide-stylish,arcade-stick-stylish",
	      "stylish in shape order: " + join(groups[4].skin_ids));
	check(join(groups[5].skin_ids) == "my-own,test-keyboard",
	      "other in ID order: " + join(groups[5].skin_ids));

	// A user skin that replaces a bundled one is a user skin; a design
	// whose skins are all from the user comes after the bundled ones.
	const auto user_only = ofg::group_skins_by_design(
		{{"ow-wasd-zeta", true}, {"ow-wasd-alpha", false}});
	check(user_only.size() == 2 && user_only[0].key == "zeta" &&
		      user_only[1].key == "alpha",
	      "bundled design before a user design");

	// Input not in ID order: the result is the same.
	const auto shuffled = ofg::group_skins_by_design(
		{{"zz-other", false},
		 {"arcade-stick", true},
		 {"aa-other", false},
		 {"ow-wasd", true}});
	check(shuffled.size() == 2 &&
		      join(shuffled[0].skin_ids) == "ow-wasd,arcade-stick" &&
		      join(shuffled[1].skin_ids) == "aa-other,zz-other",
	      "order does not depend on the input order");

	// No empty designs; no skins, no designs.
	check(ofg::group_skins_by_design({}).empty(), "no skins: no designs");
	const auto only_other =
		ofg::group_skins_by_design({{"test-keyboard", false}});
	check(only_other.size() == 1 && only_other[0].key == "@other",
	      "only @other");
	const auto no_standard =
		ofg::group_skins_by_design({{"fps-wide-stylish", false}});
	check(no_standard.size() == 1 && no_standard[0].key == "stylish",
	      "no @standard when it has no skin");
}

void expect_pick(const std::vector<ofg::SkinDesignGroup> &groups,
		 const std::string &design, const std::string &current,
		 const std::string &want)
{
	const std::string got =
		ofg::pick_skin_for_design(groups, design, current);
	check(got == want, "pick(" + design + ", " + current + "): want '" +
				   want + "', got '" + got + "'");
}

void test_pick_skin()
{
	const auto groups = ofg::group_skins_by_design({
		{"arcade-stick", true},
		{"fps-wide", true},
		{"fps-wide-keyboard", true},
		{"ow-wasd", true},
		{"fps-wide-keyboard-liquid-glass", true},
		{"fps-wide-liquid-glass", true},
		{"ow-wasd-liquid-glass", true},
		{"fps-wide-stylish", false},
		{"mouse-only-stylish", false},
		{"test-keyboard", false},
	});
	// Same shape in the new design.
	expect_pick(groups, "liquid-glass", "fps-wide", "fps-wide-liquid-glass");
	expect_pick(groups, "liquid-glass", "fps-wide-keyboard",
		    "fps-wide-keyboard-liquid-glass");
	expect_pick(groups, "@standard", "ow-wasd-liquid-glass", "ow-wasd");
	expect_pick(groups, "stylish", "fps-wide-liquid-glass",
		    "fps-wide-stylish");
	// No skin of that shape: the first of the design.
	expect_pick(groups, "stylish", "arcade-stick", "fps-wide-stylish");
	expect_pick(groups, "liquid-glass", "arcade-stick",
		    "ow-wasd-liquid-glass");
	expect_pick(groups, "@standard", "mouse-only-stylish", "ow-wasd");
	// From / to @other.
	expect_pick(groups, "@standard", "test-keyboard", "ow-wasd");
	expect_pick(groups, "@other", "fps-wide", "test-keyboard");
	// Unknown design: nothing.
	expect_pick(groups, "missing", "fps-wide", "");
	expect_pick(groups, "", "fps-wide", "");
	expect_pick({}, "@standard", "fps-wide", "");
}

void expect_design_name(const std::string &display, const std::string &want)
{
	const std::string got = ofg::design_name_from_display_name(display);
	check(got == want, "design name of '" + display + "': want '" + want +
				   "', got '" + got + "'");
}

void test_design_name()
{
	expect_design_name("キーマウ広域（スタイリッシュ）", "スタイリッシュ");
	expect_design_name("Keyboard + Mouse Wide (Cat Paw)", "Cat Paw");
	expect_design_name("キーボード65%（和モダン・刀＆墨）", "和モダン・刀＆墨");
	expect_design_name("入力履歴ベーシック", "");
	expect_design_name("キーマウ狭域（透過）", "透過");
	expect_design_name("Keyboard + Mouse Compact (Liquid Glass)",
			   "Liquid Glass");
	// The last bracket pair counts.
	expect_design_name("A（B）（C）", "C");
	expect_design_name("A (B) (C)", "C");
	// ASCII ")" needs " (" in front.
	expect_design_name("Name(x)", "");
	expect_design_name("Fps Wider", "");
	expect_design_name("", "");
	// Full-width ")" without "（".
	expect_design_name("名前）", "");
}

} // namespace

int main()
{
	test_preferred_default();
	test_stamp_cache();
	test_shape_table();
	test_design_key();
	test_group_skins();
	test_pick_skin();
	test_design_name();

	std::cout << "test-skin-catalog-logic: " << g_checks << " checks, "
		  << g_failures << " failures\n";
	return g_failures == 0 ? 0 : 1;
}
