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

#include "skin/loaded-history-skin.hpp"

#include "skin/skin-loader.hpp"

#include <obs-module.h>

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace ofg {

namespace {

namespace fs = std::filesystem;

struct GraphicsGuard {
	GraphicsGuard() { obs_enter_graphics(); }
	~GraphicsGuard() { obs_leave_graphics(); }
	GraphicsGuard(const GraphicsGuard &) = delete;
	GraphicsGuard &operator=(const GraphicsGuard &) = delete;
};


constexpr HistoryAction kAllActions[] = {
	HistoryAction::LP,   HistoryAction::MP,    HistoryAction::HP,
	HistoryAction::LK,   HistoryAction::MK,    HistoryAction::HK,
	HistoryAction::L,    HistoryAction::M,     HistoryAction::H,
	HistoryAction::SP,   HistoryAction::AUTO,  HistoryAction::DP,
	HistoryAction::DI,   HistoryAction::THROW,
};

// Phase 1 (no graphics context): renders the digits first_digit..9 of one
// style into CPU pixel buffers and places them in a uniform cell.
void prepare_digit_set(SkinTextureCache &cache,
		       const HistoryDigitStyleSpec &style,
		       const SkinTheme &theme, const std::string &where,
		       float scale, int first_digit,
		       PreparedHistoryDigitSet &out_set)
{
	out_set = PreparedHistoryDigitSet{};

	const int text_px = std::max(
		4, static_cast<int>(std::lround(style.text_size * scale)));

	const std::string text_ctx = where + ".textColor";
	const ColorRGBA text_color = parse_hex_color(
		substitute_theme_vars(style.text_color, theme, text_ctx),
		text_ctx);

	ColorRGBA outline_color{};
	int outline_px = 0;
	if (!style.outline_color.empty() && style.outline_width > 0) {
		const std::string outline_ctx = where + ".outlineColor";
		outline_color = parse_hex_color(
			substitute_theme_vars(style.outline_color, theme,
					      outline_ctx),
			outline_ctx);
		outline_px = std::max(1, static_cast<int>(std::lround(
						 style.outline_width * scale)));
	}

	for (int d = first_digit; d <= 9; ++d) {
		const char text[2] = {static_cast<char>('0' + d), '\0'};
		const CachedTexture *ct = cache.get_or_create_label(
			text, text_px, text_color, outline_color, outline_px);
		out_set.digits[static_cast<size_t>(d)].tex = ct;
		if (ct) {
			out_set.cell_width = std::max(
				out_set.cell_width, static_cast<float>(ct->width));
			out_set.cell_height =
				std::max(out_set.cell_height,
					 static_cast<float>(ct->height));
		}
	}

	// Center each digit in the cell on whole pixels (no blurry edges).
	for (PreparedHistoryDigit &digit : out_set.digits) {
		if (!digit.tex) {
			continue;
		}
		digit.offset_x = std::floor(
			(out_set.cell_width - static_cast<float>(digit.tex->width)) *
			0.5f);
		digit.offset_y = std::floor((out_set.cell_height -
					     static_cast<float>(digit.tex->height)) *
					    0.5f);
	}
}

} // namespace

const PreparedHistoryDigit *PreparedHistoryDigitSet::digit(int value) const
{
	if (value < 0 || value > 9) {
		return nullptr;
	}
	const PreparedHistoryDigit &d = digits[static_cast<size_t>(value)];
	return d.tex ? &d : nullptr;
}

const PreparedHistoryBadge *
LoadedHistorySkin::badge_for(HistoryAction action) const
{
	const size_t idx = static_cast<size_t>(action);
	if (idx == 0 || idx >= kActionSlotCount) {
		return nullptr;
	}
	return &badges[idx];
}

const char *default_action_display_name(HistoryAction action)
{
	switch (action) {
	case HistoryAction::None:
		return obs_module_text("Action.None");
	case HistoryAction::LP:
		return obs_module_text("Action.LP");
	case HistoryAction::MP:
		return obs_module_text("Action.MP");
	case HistoryAction::HP:
		return obs_module_text("Action.HP");
	case HistoryAction::LK:
		return obs_module_text("Action.LK");
	case HistoryAction::MK:
		return obs_module_text("Action.MK");
	case HistoryAction::HK:
		return obs_module_text("Action.HK");
	case HistoryAction::L:
		return obs_module_text("Action.L");
	case HistoryAction::M:
		return obs_module_text("Action.M");
	case HistoryAction::H:
		return obs_module_text("Action.H");
	case HistoryAction::SP:
		return obs_module_text("Action.SP");
	case HistoryAction::AUTO:
		return obs_module_text("Action.AUTO");
	case HistoryAction::DP:
		return obs_module_text("Action.DP");
	case HistoryAction::DI:
		return obs_module_text("Action.DI");
	case HistoryAction::THROW:
		return obs_module_text("Action.THROW");
	// 0.6.0: combo bindings (only shown in the binding lists).
	case HistoryAction::LP_LK:
		return obs_module_text("Action.LP_LK");
	case HistoryAction::MP_MK:
		return obs_module_text("Action.MP_MK");
	case HistoryAction::HP_HK:
		return obs_module_text("Action.HP_HK");
	case HistoryAction::LP_MP:
		return obs_module_text("Action.LP_MP");
	case HistoryAction::LP_HP:
		return obs_module_text("Action.LP_HP");
	case HistoryAction::MP_HP:
		return obs_module_text("Action.MP_HP");
	case HistoryAction::LP_MP_HP:
		return obs_module_text("Action.LP_MP_HP");
	case HistoryAction::LK_MK:
		return obs_module_text("Action.LK_MK");
	case HistoryAction::LK_HK:
		return obs_module_text("Action.LK_HK");
	case HistoryAction::MK_HK:
		return obs_module_text("Action.MK_HK");
	case HistoryAction::LK_MK_HK:
		return obs_module_text("Action.LK_MK_HK");
	case HistoryAction::L_M:
		return obs_module_text("Action.L_M");
	case HistoryAction::L_H:
		return obs_module_text("Action.L_H");
	case HistoryAction::M_H:
		return obs_module_text("Action.M_H");
	case HistoryAction::L_M_H:
		return obs_module_text("Action.L_M_H");
	case HistoryAction::H_SP:
		return obs_module_text("Action.H_SP");
	default:
		return "";
	}
}

std::shared_ptr<LoadedHistorySkin>
load_prepared_history_skin(const std::string &skin_dir,
			   const std::string &theme_id, int scale_percent,
			   std::string &out_error)
{
	out_error.clear();

	const int clamped_scale = std::clamp(scale_percent, kMinScalePercent,
					     kMaxScalePercent);
	const float scale = static_cast<float>(clamped_scale) / 100.0f;

	HistorySkinLayout layout;
	if (!load_history_skin_layout(skin_dir, layout, out_error)) {
		blog(LOG_ERROR, "[overlay-for-gamer] %s", out_error.c_str());
		return nullptr;
	}

	SkinTheme theme;
	if (!load_skin_theme(skin_dir, theme_id, theme, out_error)) {
		blog(LOG_ERROR, "[overlay-for-gamer] %s", out_error.c_str());
		return nullptr;
	}

	auto loaded = std::make_shared<LoadedHistorySkin>();
	loaded->skin_id = layout.id;
	loaded->skin_dir = skin_dir;
	loaded->theme_id = theme.id;
	loaded->scale_percent = clamped_scale;

	loaded->row_height = static_cast<float>(layout.row.height) * scale;
	loaded->row_gap = static_cast<float>(layout.row.gap) * scale;
	loaded->row_padding = static_cast<float>(layout.row.padding) * scale;
	loaded->row_max_width =
		static_cast<float>(layout.row.max_width) * scale;

	loaded->arrow_size = static_cast<float>(layout.arrow.size) * scale;

	loaded->badge_width = static_cast<float>(layout.badge.width) * scale;
	loaded->badge_height = static_cast<float>(layout.badge.height) * scale;
	loaded->badge_gap = static_cast<float>(layout.badge.gap) * scale;
	loaded->max_badge_width = loaded->badge_width;
	loaded->max_badge_height = loaded->badge_height;

	loaded->texture_cache.init_font(skin_dir, layout.font);

	const int row_bg_w =
		std::max(1, static_cast<int>(std::lround(loaded->row_max_width)));
	const int row_bg_h =
		std::max(1, static_cast<int>(std::lround(loaded->row_height)));
	const int arrow_px =
		std::max(1, static_cast<int>(std::lround(loaded->arrow_size)));
	const int label_px = std::max(
		4, static_cast<int>(std::lround(layout.badge.text_size * scale)));

	const std::string text_ctx = layout.id + " badge.textColor";
	const std::string resolved_text_color =
		substitute_theme_vars(layout.badge.text_color, theme, text_ctx);
	const ColorRGBA label_color =
		parse_hex_color(resolved_text_color, text_ctx);

	// Paths must stay inside the skin folder.
	auto resolve = [&](const std::string &rel, std::string &abs) -> bool {
		if (!resolve_path_in_skin(skin_dir, rel, abs, out_error)) {
			blog(LOG_ERROR, "[overlay-for-gamer] %s",
			     out_error.c_str());
			return false;
		}
		return true;
	};

	std::string badge_abs_path;
	if (!resolve(layout.badge.src, badge_abs_path)) {
		return nullptr;
	}

	// Phase 1 (no graphics context): read files, rasterize SVGs and render
	// labels into CPU pixel buffers.

	// Optional row background texture.
	if (!layout.row.background.empty()) {
		std::string bg_path;
		if (!resolve(layout.row.background, bg_path)) {
			return nullptr;
		}
		std::string tex_err;
		const CachedTexture *ct =
			loaded->texture_cache.get_or_load_image(
				bg_path, row_bg_w, row_bg_h, theme,
				tex_err);
		if (!ct) {
			out_error = tex_err;
			blog(LOG_ERROR, "[overlay-for-gamer] %s",
			     out_error.c_str());
			return nullptr;
		}
		loaded->tex_row_bg = ct;
	}

	// Arrow texture (single upward arrow rotated at render time).
	{
		std::string arrow_path;
		if (!resolve(layout.arrow.src, arrow_path)) {
			return nullptr;
		}
		std::string tex_err;
		const CachedTexture *ct =
			loaded->texture_cache.get_or_load_image(
				arrow_path, arrow_px, arrow_px, theme,
				tex_err);
		if (!ct) {
			out_error = tex_err;
			blog(LOG_ERROR, "[overlay-for-gamer] %s",
			     out_error.c_str());
			return nullptr;
		}
		loaded->tex_arrow = ct;
	}

	// Pre-render badge background and label texture for every action.
	for (HistoryAction action : kAllActions) {
		const size_t slot = static_cast<size_t>(action);
		if (slot >= LoadedHistorySkin::kActionSlotCount) {
			continue;
		}

		const char *action_key = history_action_to_key(action);
		const HistoryActionBadgeSpec *action_spec = nullptr;
		const auto spec_it = layout.badge.actions.find(action_key);
		if (spec_it != layout.badge.actions.end()) {
			action_spec = &spec_it->second;
		}

		std::string action_badge_path = badge_abs_path;
		if (action_spec && !action_spec->src.empty()) {
			if (!resolve(action_spec->src, action_badge_path)) {
				return nullptr;
			}
		}

		const float act_w =
			(action_spec && action_spec->width > 0)
				? (static_cast<float>(action_spec->width) *
				   scale)
				: loaded->badge_width;
		const float act_h =
			(action_spec && action_spec->height > 0)
				? (static_cast<float>(action_spec->height) *
				   scale)
				: loaded->badge_height;
		const int act_w_px =
			std::max(1, static_cast<int>(std::lround(act_w)));
		const int act_h_px =
			std::max(1, static_cast<int>(std::lround(act_h)));

		SkinTheme action_theme = theme;
		auto resolve_action_var =
			[&](const char *base_var,
			    const std::string &override_var) -> std::string {
			const auto ov_it = theme.vars.find(override_var);
			if (ov_it != theme.vars.end()) {
				action_theme.vars[base_var] = ov_it->second;
				return ov_it->second;
			}
			const auto fb_it = theme.vars.find(base_var);
			if (fb_it != theme.vars.end()) {
				return fb_it->second;
			}
			return "default";
		};

		const std::string badge_color_key = resolve_action_var(
			"badge", std::string("badge_") + action_key);
		const std::string icon_color_key = resolve_action_var(
			"badgeIcon", std::string("badgeIcon_") + action_key);
		const std::string border_color_key = resolve_action_var(
			"badgeBorder",
			std::string("badgeBorder_") + action_key);

		// Share cached textures when multiple actions resolve to the same colors.
		action_theme.id = theme.id + "|badge=" + badge_color_key +
				  "|icon=" + icon_color_key +
				  "|border=" + border_color_key;

		std::string tex_err;
		const CachedTexture *badge_ct =
			loaded->texture_cache.get_or_load_image(
				action_badge_path, act_w_px, act_h_px,
				action_theme, tex_err);
		if (!badge_ct) {
			out_error = tex_err;
			blog(LOG_ERROR, "[overlay-for-gamer] %s",
			     out_error.c_str());
			return nullptr;
		}

		PreparedHistoryBadge &prepared = loaded->badges[slot];
		prepared.tex_bg = badge_ct;
		prepared.width = act_w;
		prepared.height = act_h;
		prepared.label = nullptr;
		loaded->max_badge_width =
			std::max(loaded->max_badge_width, act_w);
		loaded->max_badge_height =
			std::max(loaded->max_badge_height, act_h);

		const bool show_label =
			action_spec ? action_spec->show_label : true;
		if (!show_label) {
			continue;
		}

		const int act_label_px =
			(action_spec && action_spec->text_size > 0)
				? std::max(
					  4,
					  static_cast<int>(std::lround(
						  action_spec->text_size *
						  scale)))
				: label_px;

		ColorRGBA act_label_color = label_color;
		if (action_spec && !action_spec->text_color.empty()) {
			const std::string act_text_ctx =
				layout.id + " badge.actions." + action_key +
				".textColor";
			const std::string resolved_act_color =
				substitute_theme_vars(action_spec->text_color,
						      action_theme,
						      act_text_ctx);
			act_label_color = parse_hex_color(resolved_act_color,
							  act_text_ctx);
		}

		std::string label_str;
		const auto lbl_it = layout.label_text.find(action_key);
		if (lbl_it != layout.label_text.end() &&
		    !lbl_it->second.empty()) {
			label_str = lbl_it->second;
		} else {
			const char *def_lbl =
				default_action_display_name(action);
			label_str = (def_lbl && def_lbl[0] != '\0')
					    ? def_lbl
					    : action_key;
		}

		prepared.label = loaded->texture_cache.get_or_create_label(
			label_str, act_label_px, act_label_color);
	}

	// Digits for the frame count and numpad notation (0.6.0). Made even
	// while those options are off, so switching them needs no reload.
	prepare_digit_set(loaded->texture_cache, layout.frames.style, theme,
			  layout.id + " frames", scale, 0,
			  loaded->frame_digits);
	prepare_digit_set(loaded->texture_cache, layout.numpad.style, theme,
			  layout.id + " numpad", scale, 1,
			  loaded->numpad_digits);
	loaded->frames_column_width =
		(layout.frames.width > 0)
			? static_cast<float>(layout.frames.width) * scale
			: loaded->frame_digits.cell_width * 2.0f;
	loaded->frames_gap = static_cast<float>(layout.frames.gap) * scale;

	// Phase 2 (graphics context): only create the GPU textures.
	bool uploaded = false;
	{
		GraphicsGuard gfx;
		uploaded = loaded->texture_cache.upload_pending(out_error);
	}
	if (!uploaded) {
		blog(LOG_ERROR, "[overlay-for-gamer] %s", out_error.c_str());
		return nullptr;
	}

	return loaded;
}

} // namespace ofg
