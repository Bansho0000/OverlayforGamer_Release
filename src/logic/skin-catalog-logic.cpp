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

#include "logic/skin-catalog-logic.hpp"

#include <algorithm>

namespace ofg {

std::string preferred_default_skin_id(const std::vector<std::string> &ids)
{
	if (ids.empty()) {
		return {};
	}
	if (std::find(ids.begin(), ids.end(), kPreferredDefaultSkinId) !=
	    ids.end()) {
		return kPreferredDefaultSkinId;
	}
	return ids.front();
}

size_t match_skin_shape(const std::string &skin_id)
{
	size_t best = kNoSkinShape;
	size_t best_len = 0;
	for (size_t i = 0; i < kSkinShapeCount; ++i) {
		const std::string shape = kSkinShapes[i].id;
		const bool exact = skin_id == shape;
		const bool prefixed = skin_id.size() > shape.size() &&
				      skin_id.compare(0, shape.size(), shape) == 0 &&
				      skin_id[shape.size()] == '-';
		if ((exact || prefixed) && shape.size() > best_len) {
			best = i;
			best_len = shape.size();
		}
	}
	return best;
}

std::string skin_design_key(const std::string &skin_id)
{
	const size_t shape = match_skin_shape(skin_id);
	if (shape == kNoSkinShape) {
		return kDesignOther;
	}
	const size_t len = std::char_traits<char>::length(kSkinShapes[shape].id);
	if (skin_id.size() == len) {
		return kDesignStandard;
	}
	// "<shape>-" followed by the design; "<shape>-" alone is not a design.
	const std::string rest = skin_id.substr(len + 1);
	return rest.empty() ? std::string(kDesignOther) : rest;
}

std::string skin_shape_id(const std::string &skin_id)
{
	if (skin_design_key(skin_id) == kDesignOther) {
		return {};
	}
	return kSkinShapes[match_skin_shape(skin_id)].id;
}

std::vector<SkinDesignGroup>
group_skins_by_design(const std::vector<CatalogSkin> &skins)
{
	struct Design {
		std::string key;
		bool bundled = false;
		std::vector<std::string> ids;
	};
	std::vector<Design> designs;
	for (const CatalogSkin &s : skins) {
		const std::string key = skin_design_key(s.id);
		auto it = std::find_if(designs.begin(), designs.end(),
				       [&](const Design &d) { return d.key == key; });
		if (it == designs.end()) {
			designs.push_back(Design{key, false, {}});
			it = designs.end() - 1;
		}
		it->bundled = it->bundled || s.bundled;
		it->ids.push_back(s.id);
	}

	// 0: standard, 1: with a bundled skin, 2: others, 3: other.
	const auto rank = [](const Design &d) {
		if (d.key == kDesignStandard) {
			return 0;
		}
		if (d.key == kDesignOther) {
			return 3;
		}
		return d.bundled ? 1 : 2;
	};
	std::sort(designs.begin(), designs.end(),
		  [&](const Design &a, const Design &b) {
			  const int ra = rank(a);
			  const int rb = rank(b);
			  return ra != rb ? ra < rb : a.key < b.key;
		  });

	std::vector<SkinDesignGroup> groups;
	groups.reserve(designs.size());
	for (Design &d : designs) {
		if (d.key == kDesignOther) {
			std::sort(d.ids.begin(), d.ids.end());
		} else {
			std::sort(d.ids.begin(), d.ids.end(),
				  [](const std::string &a, const std::string &b) {
					  const size_t sa = match_skin_shape(a);
					  const size_t sb = match_skin_shape(b);
					  return sa != sb ? sa < sb : a < b;
				  });
		}
		groups.push_back(SkinDesignGroup{d.key, std::move(d.ids)});
	}
	return groups;
}

std::string pick_skin_for_design(const std::vector<SkinDesignGroup> &groups,
				 const std::string &design_key,
				 const std::string &current_skin_id)
{
	const auto it = std::find_if(groups.begin(), groups.end(),
				     [&](const SkinDesignGroup &g) {
					     return g.key == design_key;
				     });
	if (it == groups.end() || it->skin_ids.empty()) {
		return {};
	}
	const std::string shape = skin_shape_id(current_skin_id);
	if (!shape.empty()) {
		for (const std::string &id : it->skin_ids) {
			if (skin_shape_id(id) == shape) {
				return id;
			}
		}
	}
	return it->skin_ids.front();
}

namespace {

bool ends_with(const std::string &text, const std::string &tail)
{
	return text.size() >= tail.size() &&
	       text.compare(text.size() - tail.size(), tail.size(), tail) == 0;
}

// The text between the last `open` and the closing `close` at the end.
std::string inside_last(const std::string &text, const std::string &open,
			const std::string &close)
{
	const std::string body = text.substr(0, text.size() - close.size());
	const size_t pos = body.rfind(open);
	if (pos == std::string::npos) {
		return {};
	}
	return body.substr(pos + open.size());
}

} // namespace

std::string design_name_from_display_name(const std::string &display_name)
{
	static const std::string kFullOpen = "\xEF\xBC\x88";  // （
	static const std::string kFullClose = "\xEF\xBC\x89"; // ）
	if (ends_with(display_name, kFullClose)) {
		return inside_last(display_name, kFullOpen, kFullClose);
	}
	if (ends_with(display_name, ")")) {
		return inside_last(display_name, " (", ")");
	}
	return {};
}

} // namespace ofg
