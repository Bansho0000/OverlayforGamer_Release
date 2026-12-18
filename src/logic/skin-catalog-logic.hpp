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

#include <cstddef>
#include <string>
#include <vector>

// Rules about the list of skins found on disk (the skin catalog).
// No OBS headers here (the test test-skin-catalog-logic checks these rules).

namespace ofg {

// The first skin of a new input overlay source (0.6.0, A1): "キーマウ狭域".
constexpr const char *kPreferredDefaultSkinId = "ow-wasd";

// ids: the skin IDs found, in ID order. Returns kPreferredDefaultSkinId when
// it is in the list, otherwise the first ID, or "" when the list is empty.
std::string preferred_default_skin_id(const std::vector<std::string> &ids);

// ---- Designs and shapes (0.6.0, A2) ---------------------------------------
//
// A skin ID is "<shape ID>" (the standard design) or
// "<shape ID>-<design>" (e.g. "fps-wide-liquid-glass"). This is the only
// list of the shapes in the code (display-name-logic uses it too).

struct SkinShape {
	const char *id;
	const char *english_name; // used by skin_display_name()
};

// The shapes in the order of CLAUDE.md (also the order in the skin list).
inline constexpr SkinShape kSkinShapes[] = {
	{"ow-wasd", "Keyboard + Mouse Compact"},
	{"ow-wasd-keyboard", "Keyboard Compact"},
	{"fps-wide", "Keyboard + Mouse Wide"},
	{"fps-wide-keyboard", "Keyboard Wide"},
	{"keyboard-65", "Keyboard 65%"},
	{"arrows-space", "Space + Arrow Keys"},
	{"mouse-only", "Mouse Only"},
	{"ps-basic", "Gamepad Layout 1"},
	{"xbox-basic", "Gamepad Layout 2"},
	{"leverless", "Leverless"},
	{"arcade-stick", "Arcade Stick"},
};
inline constexpr size_t kSkinShapeCount =
	sizeof(kSkinShapes) / sizeof(kSkinShapes[0]);
inline constexpr size_t kNoSkinShape = static_cast<size_t>(-1);

// Index in kSkinShapes of the longest shape ID that `skin_id` equals or
// starts with followed by "-" (what follows may be empty), or kNoSkinShape.
size_t match_skin_shape(const std::string &skin_id);

// Design keys that are not made from a skin ID ("@" never appears in one).
constexpr const char *kDesignStandard = "@standard";
constexpr const char *kDesignOther = "@other";

// "fps-wide" -> "@standard", "fps-wide-keyboard-cat-paw" -> "cat-paw",
// "test-keyboard" / "ow-wasd-" -> "@other".
std::string skin_design_key(const std::string &skin_id);

// The shape ID of the skin ("" for a skin of kDesignOther).
std::string skin_shape_id(const std::string &skin_id);

struct CatalogSkin {
	std::string id;
	bool bundled = false; // in the plugin's own data/skins folder
};

struct SkinDesignGroup {
	std::string key;
	std::vector<std::string> skin_ids;
};

// Designs in list order: kDesignStandard, designs with a bundled skin (key
// order), the other designs (key order), kDesignOther. In a design the
// skins are in shape order (kDesignOther: ID order). No empty designs.
std::vector<SkinDesignGroup>
group_skins_by_design(const std::vector<CatalogSkin> &skins);

// The skin to show after choosing another design: the one with the shape of
// current_skin_id, otherwise the first of the design ("" when the design is
// not in groups).
std::string pick_skin_for_design(const std::vector<SkinDesignGroup> &groups,
				 const std::string &design_key,
				 const std::string &current_skin_id);

// "キーマウ広域（スタイリッシュ）" -> "スタイリッシュ",
// "Keyboard + Mouse Wide (Cat Paw)" -> "Cat Paw", "入力履歴ベーシック" -> "".
std::string design_name_from_display_name(const std::string &display_name);

} // namespace ofg
