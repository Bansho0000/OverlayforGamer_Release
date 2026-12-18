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

#include "sources/input-history-source.hpp"

#include "input/input-manager.hpp"
#include "logic/display-name-logic.hpp"
#include "logic/input-history-logic.hpp"
#include "skin/loaded-history-skin.hpp"
#include "skin/skin-loader.hpp"
#include "sources/callback-guard.hpp"

#include <obs-module.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace ofg {

namespace {

constexpr const char *kPropSkinError = "skin_error";
constexpr const char *kPropSkinId = "skin_id";
constexpr const char *kPropThemeId = "theme_id";
constexpr const char *kPropScalePercent = "scale_percent";
constexpr const char *kPropLayoutDirection = "layout_direction";
constexpr const char *kPropMaxEntries = "max_entries";
constexpr const char *kPropDirectionStyle = "direction_style";
constexpr const char *kPropShowFrames = "show_frames";
constexpr const char *kPropGamepadId = "gamepad_id";
constexpr const char *kPropControlMode = "control_mode";
constexpr const char *kPropResetBindings = "reset_bindings";
constexpr const char *kPropStickThreshold = "stick_threshold";
constexpr const char *kPropCombineWindowMs = "combine_window_ms";
constexpr const char *kPropHideNeutral = "hide_neutral";
constexpr const char *kPropExpireSeconds = "expire_seconds";
constexpr const char *kPropReloadSkin = "reload_skin";
constexpr const char *kPropOpenSkinsFolder = "open_skins_folder";

constexpr const char *kLayoutVertical = "vertical";
constexpr const char *kLayoutHorizontal = "horizontal";

constexpr const char *kDirectionStyleArrow = "arrow";
constexpr const char *kDirectionStyleNumpad = "numpad";

constexpr const char *kControlModeClassic = "classic";
constexpr const char *kControlModeModern = "modern";

constexpr double kStepStickThreshold = 0.01;
constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;

struct BindSlotSpec {
	PadButton button;
	const char *classic_prop;
	const char *modern_prop;
	const char *locale_label;
};

constexpr std::array<BindSlotSpec, kPadButtonCount> kBindSlots = {{
	{PadButton::West, "bind_classic_west", "bind_modern_west",
	 "Property.Bind.West"},
	{PadButton::North, "bind_classic_north", "bind_modern_north",
	 "Property.Bind.North"},
	{PadButton::East, "bind_classic_east", "bind_modern_east",
	 "Property.Bind.East"},
	{PadButton::South, "bind_classic_south", "bind_modern_south",
	 "Property.Bind.South"},
	{PadButton::LB, "bind_classic_lb", "bind_modern_lb",
	 "Property.Bind.LB"},
	{PadButton::RB, "bind_classic_rb", "bind_modern_rb",
	 "Property.Bind.RB"},
	{PadButton::LT, "bind_classic_lt", "bind_modern_lt",
	 "Property.Bind.LT"},
	{PadButton::RT, "bind_classic_rt", "bind_modern_rt",
	 "Property.Bind.RT"},
	{PadButton::L3, "bind_classic_l3", "bind_modern_l3",
	 "Property.Bind.L3"},
	{PadButton::R3, "bind_classic_r3", "bind_modern_r3",
	 "Property.Bind.R3"},
	{PadButton::Back, "bind_classic_back", "bind_modern_back",
	 "Property.Bind.Back"},
}};

struct RenderHistoryEntry {
	Direction direction = Direction::Neutral;
	std::array<HistoryAction, 14> buttons{};
	size_t button_count = 0;
	int frames = 0; // 1..kMaxHistoryFrameCount; 0 when not shown
};

std::vector<SkinType> history_skin_types()
{
	return {SkinType::History};
}

std::wstring utf8_to_wide(const std::string &utf8)
{
	if (utf8.empty()) {
		return {};
	}
	const int len = MultiByteToWideChar(
		CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()),
		nullptr, 0);
	if (len <= 0) {
		return {};
	}
	std::wstring wide(static_cast<size_t>(len), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(),
			    static_cast<int>(utf8.size()), wide.data(), len);
	return wide;
}

std::string format_error_message(const std::string &raw_error)
{
	const char *fmt = obs_module_text("Property.SkinError");
	if (!fmt) {
		return "Error: " + raw_error;
	}
	const int needed = std::snprintf(nullptr, 0, fmt, raw_error.c_str());
	if (needed <= 0) {
		return raw_error;
	}
	std::string out(static_cast<size_t>(needed), '\0');
	std::snprintf(out.data(), out.size() + 1, fmt, raw_error.c_str());
	return out;
}

ControlMode parse_control_mode(const char *mode_str)
{
	if (mode_str && std::string(mode_str) == kControlModeModern) {
		return ControlMode::Modern;
	}
	return ControlMode::Classic;
}

bool parse_is_horizontal(const char *dir_str)
{
	return dir_str && std::string(dir_str) == kLayoutHorizontal;
}

bool parse_is_numpad_style(const char *style_str)
{
	return style_str && std::string(style_str) == kDirectionStyleNumpad;
}

const SkinSummary *find_skin_by_id(const std::vector<SkinSummary> &skins,
				   const std::string &id)
{
	for (const auto &s : skins) {
		if (s.id == id) {
			return &s;
		}
	}
	return nullptr;
}

struct InputHistorySource {
	obs_source_t *source = nullptr;

	// Guards the settings / skin-list fields below. update() and the
	// properties callbacks may run on different threads (e.g. when a tool
	// changes the settings while the properties window is open).
	// Lock order: settings_mutex -> render_mutex.
	std::mutex settings_mutex;
	uint64_t subscriber_id = 0;

	// Settings cached on UI/update thread.
	std::string skin_id;
	std::string theme_id = kDefaultThemeId;
	int scale_percent = kDefaultScalePercent;
	std::string gamepad_id = kGamepadIdAuto;
	ControlMode control_mode = ControlMode::Classic;

	std::string last_error;
	std::vector<SkinSummary> available_skins;

	// Shared between update, video_tick, and video_render.
	mutable std::mutex render_mutex;
	std::shared_ptr<LoadedHistorySkin> loaded_skin;
	bool is_horizontal = false;
	bool show_frames = false;  // "show_frames"
	bool numpad_style = false; // "direction_style" == "numpad"
	int max_entries = kDefaultHistoryEntries;
	uint32_t active_gamepad_selector = kGamepadAuto;
	InputHistoryEngine engine;

	// Reused scratch buffer in video_tick to avoid per-frame allocations.
	std::vector<GamepadHistoryEvent> drain_buffer;
};

void reload_skin_for_source(InputHistorySource *ctx, bool rescan_skins)
{
	if (!ctx) {
		return;
	}

	if (rescan_skins || ctx->available_skins.empty()) {
		ctx->available_skins = discover_skins(history_skin_types());
	}

	std::string target_skin_id = ctx->skin_id;
	if (target_skin_id.empty() && !ctx->available_skins.empty()) {
		target_skin_id = ctx->available_skins.front().id;
	}

	std::string err;
	std::shared_ptr<LoadedHistorySkin> new_skin;

	if (ctx->available_skins.empty()) {
		err = obs_module_text("Error.NoSkinsFound");
		blog(LOG_WARNING, "[overlay-for-gamer] %s", err.c_str());
	} else {
		const SkinSummary *summary =
			find_skin_by_id(ctx->available_skins, target_skin_id);
		if (!summary) {
			err = std::string(obs_module_text(
				      "Error.SkinNotFound")) +
			      ": " + target_skin_id;
			blog(LOG_ERROR, "[overlay-for-gamer] %s", err.c_str());
		} else {
			try {
				new_skin = load_prepared_history_skin(
				summary->dir_path, ctx->theme_id,
				ctx->scale_percent, err);
			} catch (const std::exception &e) {
				new_skin.reset();
				err = std::string("Unexpected error while loading skin: ") +
				      e.what();
				blog(LOG_ERROR, "[overlay-for-gamer] %s", err.c_str());
			}
		}
	}

	ctx->last_error = err;

	// Swap under the lock, but destroy the old skin outside of it: its
	// destructor enters the graphics context, and the render thread holds
	// the graphics context while waiting for render_mutex (deadlock).
	std::shared_ptr<LoadedHistorySkin> old_skin;
	{
		std::lock_guard<std::mutex> lock(ctx->render_mutex);
		old_skin = std::move(ctx->loaded_skin);
		ctx->loaded_skin = std::move(new_skin);
	}
	old_skin.reset();
}

void populate_skin_list_property(obs_property_t *skin_prop,
				 const std::vector<SkinSummary> &skins,
				 const std::string &current_skin_id)
{
	obs_property_list_clear(skin_prop);
	const std::string locale = obs_get_locale();
	bool found = false;
	for (const auto &s : skins) {
		const std::string label =
			skin_display_name(s.id, s.name, locale);
		obs_property_list_add_string(skin_prop, label.c_str(),
					     s.id.c_str());
		if (s.id == current_skin_id) {
			found = true;
		}
	}
	if (!current_skin_id.empty() && !found) {
		const size_t idx = obs_property_list_add_string(
			skin_prop, current_skin_id.c_str(),
			current_skin_id.c_str());
		obs_property_list_item_disable(skin_prop, idx, true);
	}
}

void populate_theme_list_property(obs_property_t *theme_prop,
				  const std::string &skin_dir,
				  const std::string &current_theme_id)
{
	obs_property_list_clear(theme_prop);
	const auto themes = list_skin_themes(skin_dir);

	if (themes.empty()) {
		obs_property_list_add_string(theme_prop, kDefaultThemeId,
					     kDefaultThemeId);
		return;
	}

	const std::string locale = obs_get_locale();
	bool found = false;
	for (const auto &t : themes) {
		const std::string label =
			theme_display_name(t.id, t.name, locale);
		obs_property_list_add_string(theme_prop, label.c_str(),
					     t.id.c_str());
		if (t.id == current_theme_id) {
			found = true;
		}
	}
	if (!current_theme_id.empty() && !found) {
		const size_t idx = obs_property_list_add_string(
			theme_prop, current_theme_id.c_str(),
			current_theme_id.c_str());
		obs_property_list_item_disable(theme_prop, idx, true);
	}
}

void update_error_property(obs_properties_t *props,
			   const InputHistorySource *ctx)
{
	obs_property_t *err_prop = obs_properties_get(props, kPropSkinError);
	if (!err_prop) {
		return;
	}

	if (!ctx || ctx->last_error.empty()) {
		obs_property_set_visible(err_prop, false);
		obs_property_set_description(err_prop, "");
	} else {
		const std::string msg = format_error_message(ctx->last_error);
		obs_property_set_description(err_prop, msg.c_str());
		obs_property_set_visible(err_prop, true);
	}
}

void update_binding_visibility(obs_properties_t *props, ControlMode mode)
{
	const bool show_classic = (mode == ControlMode::Classic);
	for (const auto &slot : kBindSlots) {
		if (obs_property_t *p =
			    obs_properties_get(props, slot.classic_prop)) {
			obs_property_set_visible(p, show_classic);
		}
		if (obs_property_t *p =
			    obs_properties_get(props, slot.modern_prop)) {
			obs_property_set_visible(p, !show_classic);
		}
	}
}

void populate_action_list(obs_property_t *prop, ControlMode mode)
{
	obs_property_list_clear(prop);
	for (HistoryAction action : available_actions_for_mode(mode)) {
		obs_property_list_add_string(
			prop, default_action_display_name(action),
			history_action_to_key(action));
	}
}

bool on_skin_selection_changed_impl(void *priv, obs_properties_t *props,
			       obs_property_t *, obs_data_t *settings)
{
	auto *ctx = static_cast<InputHistorySource *>(priv);
	if (!ctx) {
		return false;
	}
	std::lock_guard<std::mutex> settings_lock(ctx->settings_mutex);

	const char *selected_skin = obs_data_get_string(settings, kPropSkinId);
	const std::string skin_id = selected_skin ? selected_skin : "";

	const char *selected_theme =
		obs_data_get_string(settings, kPropThemeId);
	const std::string theme_id =
		(selected_theme && selected_theme[0] != '\0') ? selected_theme
							      : kDefaultThemeId;

	std::string skin_dir;
	if (const SkinSummary *s =
		    find_skin_by_id(ctx->available_skins, skin_id)) {
		skin_dir = s->dir_path;
	}

	if (obs_property_t *theme_prop =
		    obs_properties_get(props, kPropThemeId)) {
		populate_theme_list_property(theme_prop, skin_dir, theme_id);
	}

	update_error_property(props, ctx);
	return true;
}

bool on_control_mode_changed_impl(void *, obs_properties_t *props, obs_property_t *,
			     obs_data_t *settings)
{
	const ControlMode mode = parse_control_mode(
		obs_data_get_string(settings, kPropControlMode));
	update_binding_visibility(props, mode);
	return true;
}

bool on_reset_bindings_clicked_impl(obs_properties_t *props, obs_property_t *,
			       void *priv)
{
	auto *ctx = static_cast<InputHistorySource *>(priv);
	if (!ctx || !ctx->source) {
		return false;
	}

	obs_data_t *settings = obs_source_get_settings(ctx->source);
	if (!settings) {
		return false;
	}

	const ControlMode mode = parse_control_mode(
		obs_data_get_string(settings, kPropControlMode));
	const ButtonBindings defaults = default_bindings(mode);

	for (const auto &slot : kBindSlots) {
		const char *prop_key = (mode == ControlMode::Classic)
					       ? slot.classic_prop
					       : slot.modern_prop;
		const HistoryAction action =
			defaults[static_cast<size_t>(slot.button)];
		obs_data_set_string(settings, prop_key,
				    history_action_to_key(action));
	}

	obs_source_update(ctx->source, settings);
	obs_data_release(settings);

	update_binding_visibility(props, mode);
	return true;
}

bool on_reload_skin_clicked_impl(obs_properties_t *props, obs_property_t *,
			    void *priv)
{
	auto *ctx = static_cast<InputHistorySource *>(priv);
	if (!ctx) {
		return false;
	}
	std::lock_guard<std::mutex> settings_lock(ctx->settings_mutex);

	clear_skin_scan_cache();
	reload_skin_for_source(ctx, true);

	if (obs_property_t *skin_prop = obs_properties_get(props, kPropSkinId)) {
		populate_skin_list_property(skin_prop, ctx->available_skins,
					    ctx->skin_id);
	}
	if (obs_property_t *theme_prop =
		    obs_properties_get(props, kPropThemeId)) {
		std::string skin_dir;
		if (const SkinSummary *s = find_skin_by_id(
			    ctx->available_skins, ctx->skin_id)) {
			skin_dir = s->dir_path;
		}
		populate_theme_list_property(theme_prop, skin_dir,
					     ctx->theme_id);
	}

	update_error_property(props, ctx);
	return true;
}

bool on_open_skins_folder_clicked_impl(obs_properties_t *, obs_property_t *, void *)
{
	const std::string dir = get_user_skins_dir(true);
	if (dir.empty()) {
		blog(LOG_WARNING,
		     "[overlay-for-gamer] Could not resolve user skins folder");
		return false;
	}

	const std::wstring wdir = utf8_to_wide(dir);
	if (!wdir.empty()) {
		ShellExecuteW(nullptr, L"open", wdir.c_str(), nullptr, nullptr,
			      SW_SHOWNORMAL);
	}
	return false;
}

void draw_texture(gs_effect_t *effect, gs_texture_t *tex, float x, float y,
		  float w, float h)
{
	if (!tex || w <= 0.0f || h <= 0.0f) {
		return;
	}

	const uint32_t draw_w =
		static_cast<uint32_t>(std::max<long>(1L, std::lround(w)));
	const uint32_t draw_h =
		static_cast<uint32_t>(std::max<long>(1L, std::lround(h)));

	gs_matrix_push();
	gs_matrix_translate3f(x, y, 0.0f);
	gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"),
			      tex);
	while (gs_effect_loop(effect, "Draw")) {
		gs_draw_sprite(tex, 0, draw_w, draw_h);
	}
	gs_matrix_pop();
}

void draw_rotated_arrow(gs_effect_t *effect, gs_texture_t *tex, float x,
			float y, float size, Direction dir)
{
	if (!tex || size <= 0.0f || dir == Direction::Neutral) {
		return;
	}

	const uint32_t draw_size =
		static_cast<uint32_t>(std::max<long>(1L, std::lround(size)));
	const float half = static_cast<float>(draw_size) * 0.5f;
	const float angle_rad = direction_rotation_degrees(dir) * kDegToRad;

	gs_matrix_push();
	gs_matrix_translate3f(x + half, y + half, 0.0f);
	if (angle_rad != 0.0f) {
		gs_matrix_rotaa4f(0.0f, 0.0f, 1.0f, angle_rad);
	}
	gs_matrix_translate3f(-half, -half, 0.0f);
	gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"),
			      tex);
	while (gs_effect_loop(effect, "Draw")) {
		gs_draw_sprite(tex, 0, draw_size, draw_size);
	}
	gs_matrix_pop();
}

// Draws one prepared digit in the cell whose top-left is (cell_x, cell_y).
// Nothing is drawn when the digit has no image (e.g. no font).
void draw_digit(gs_effect_t *effect, const PreparedHistoryDigitSet &set,
		int value, float cell_x, float cell_y)
{
	const PreparedHistoryDigit *d = set.digit(value);
	if (!d || !texture_of(d->tex) || d->tex->width == 0 ||
	    d->tex->height == 0) {
		return;
	}
	draw_texture(effect, texture_of(d->tex),
		     std::round(cell_x + d->offset_x),
		     std::round(cell_y + d->offset_y),
		     static_cast<float>(d->tex->width),
		     static_cast<float>(d->tex->height));
}

// Number of digit cells needed for a frame count (1..99).
int frame_count_digit_count(int frames)
{
	return frames >= 10 ? 2 : 1;
}

// Draws a frame count (1..99) one digit per cell, starting at the cell whose
// top-left is (x, y). x / y should already be whole pixels.
void draw_frame_count(gs_effect_t *effect, const PreparedHistoryDigitSet &set,
		      int frames, float x, float y)
{
	if (frames <= 0) {
		return;
	}
	const int value = std::min(frames, kMaxHistoryFrameCount);
	if (value >= 10) {
		draw_digit(effect, set, value / 10, x, y);
		x += set.cell_width;
	}
	draw_digit(effect, set, value % 10, x, y);
}

// Numpad notation: draws the direction's digit (neutral = 5) in the middle
// of the arrow square whose top-left is (ax, ay).
void draw_numpad_direction(gs_effect_t *effect,
			   const PreparedHistoryDigitSet &set, Direction dir,
			   float ax, float ay, float arrow_size)
{
	const float cx = std::round(ax + (arrow_size - set.cell_width) * 0.5f);
	const float cy = std::round(ay + (arrow_size - set.cell_height) * 0.5f);
	draw_digit(effect, set, numpad_digit(dir), cx, cy);
}

// Exception-safe wrappers for the property callbacks above.
bool on_skin_selection_changed(void *priv, obs_properties_t *props, obs_property_t *prop,
	obs_data_t *settings)
{
	return run_guarded("on_skin_selection_changed", false, [&] {
		return on_skin_selection_changed_impl(priv, props, prop, settings);
	});
}

bool on_control_mode_changed(void *priv, obs_properties_t *props, obs_property_t *prop,
	obs_data_t *settings)
{
	return run_guarded("on_control_mode_changed", false, [&] {
		return on_control_mode_changed_impl(priv, props, prop, settings);
	});
}

bool on_reset_bindings_clicked(obs_properties_t *props, obs_property_t *prop,
	void *priv)
{
	return run_guarded("on_reset_bindings_clicked", false, [&] {
		return on_reset_bindings_clicked_impl(props, prop, priv);
	});
}

bool on_reload_skin_clicked(obs_properties_t *props, obs_property_t *prop,
	void *priv)
{
	return run_guarded("on_reload_skin_clicked", false, [&] {
		return on_reload_skin_clicked_impl(props, prop, priv);
	});
}

bool on_open_skins_folder_clicked(obs_properties_t *props, obs_property_t *prop,
	void *priv)
{
	return run_guarded("on_open_skins_folder_clicked", false, [&] {
		return on_open_skins_folder_clicked_impl(props, prop, priv);
	});
}

const char *input_history_get_name(void *)
{
	return obs_module_text("Source.InputHistory");
}

void input_history_get_defaults(obs_data_t *settings)
{
	const auto skins = discover_skins(history_skin_types());
	if (!skins.empty()) {
		obs_data_set_default_string(settings, kPropSkinId,
					    skins.front().id.c_str());
	} else {
		obs_data_set_default_string(settings, kPropSkinId, "");
	}
	obs_data_set_default_string(settings, kPropThemeId, kDefaultThemeId);
	obs_data_set_default_int(settings, kPropScalePercent,
				 kDefaultScalePercent);
	obs_data_set_default_string(settings, kPropLayoutDirection,
				    kLayoutVertical);
	obs_data_set_default_int(settings, kPropMaxEntries,
				 kDefaultHistoryEntries);
	obs_data_set_default_string(settings, kPropDirectionStyle,
				    kDirectionStyleArrow);
	obs_data_set_default_bool(settings, kPropShowFrames, false);
	obs_data_set_default_string(settings, kPropGamepadId, kGamepadIdAuto);
	obs_data_set_default_string(settings, kPropControlMode,
				    kControlModeClassic);

	const ButtonBindings classic_def =
		default_bindings(ControlMode::Classic);
	const ButtonBindings modern_def = default_bindings(ControlMode::Modern);
	for (const auto &slot : kBindSlots) {
		const size_t idx = static_cast<size_t>(slot.button);
		obs_data_set_default_string(
			settings, slot.classic_prop,
			history_action_to_key(classic_def[idx]));
		obs_data_set_default_string(
			settings, slot.modern_prop,
			history_action_to_key(modern_def[idx]));
	}

	obs_data_set_default_double(settings, kPropStickThreshold,
				    static_cast<double>(kDefaultStickThreshold));
	obs_data_set_default_int(settings, kPropCombineWindowMs,
				 kDefaultCombineWindowMs);
	obs_data_set_default_bool(settings, kPropHideNeutral, true);
	obs_data_set_default_int(settings, kPropExpireSeconds,
				 kDefaultExpireSeconds);
}

obs_properties_t *input_history_get_properties(void *data)
{
	auto *ctx = static_cast<InputHistorySource *>(data);
	std::unique_lock<std::mutex> settings_lock;
	if (ctx) {
		settings_lock = std::unique_lock<std::mutex>(ctx->settings_mutex);
	}

	obs_properties_t *props = obs_properties_create();

	// Error info banner (hidden when no error).
	obs_property_t *err_prop = obs_properties_add_text(
		props, kPropSkinError, "", OBS_TEXT_INFO);
	obs_property_text_set_info_type(err_prop, OBS_TEXT_INFO_ERROR);
	update_error_property(props, ctx);

	// Refresh available history skins.
	std::vector<SkinSummary> skins = discover_skins(history_skin_types());
	if (ctx) {
		ctx->available_skins = skins;
	}

	const std::string current_skin =
		(ctx && !ctx->skin_id.empty())
			? ctx->skin_id
			: (!skins.empty() ? skins.front().id : "");
	const std::string current_theme =
		(ctx && !ctx->theme_id.empty()) ? ctx->theme_id
						: kDefaultThemeId;

	// Skin selector.
	obs_property_t *skin_prop = obs_properties_add_list(
		props, kPropSkinId, obs_module_text("Property.Skin"),
		OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	populate_skin_list_property(skin_prop, skins, current_skin);
	obs_property_set_modified_callback2(skin_prop,
					    on_skin_selection_changed, ctx);

	// Theme selector.
	obs_property_t *theme_prop = obs_properties_add_list(
		props, kPropThemeId, obs_module_text("Property.Theme"),
		OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	std::string current_skin_dir;
	if (const SkinSummary *s = find_skin_by_id(skins, current_skin)) {
		current_skin_dir = s->dir_path;
	}
	populate_theme_list_property(theme_prop, current_skin_dir,
				     current_theme);

	// Scale (%) slider.
	obs_properties_add_int_slider(props, kPropScalePercent,
				      obs_module_text("Property.ScalePercent"),
				      kMinScalePercent, kMaxScalePercent, 1);

	// Layout direction (vertical / horizontal).
	obs_property_t *dir_prop = obs_properties_add_list(
		props, kPropLayoutDirection,
		obs_module_text("Property.HistoryDirection"),
		OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(
		dir_prop, obs_module_text("Property.HistoryDirection.Vertical"),
		kLayoutVertical);
	obs_property_list_add_string(
		dir_prop,
		obs_module_text("Property.HistoryDirection.Horizontal"),
		kLayoutHorizontal);

	// Max entries slider.
	obs_properties_add_int_slider(props, kPropMaxEntries,
				      obs_module_text("Property.MaxEntries"),
				      kMinHistoryEntries, kMaxHistoryEntries,
				      1);

	// Direction style (arrows / numpad digits).
	obs_property_t *style_prop = obs_properties_add_list(
		props, kPropDirectionStyle,
		obs_module_text("Property.DirectionStyle"), OBS_COMBO_TYPE_LIST,
		OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(
		style_prop, obs_module_text("Property.DirectionStyle.Arrow"),
		kDirectionStyleArrow);
	obs_property_list_add_string(
		style_prop, obs_module_text("Property.DirectionStyle.Numpad"),
		kDirectionStyleNumpad);
	obs_property_set_long_description(
		style_prop,
		obs_module_text("Property.DirectionStyle.Description"));

	// Frame count checkbox.
	obs_property_t *frames_prop = obs_properties_add_bool(
		props, kPropShowFrames, obs_module_text("Property.ShowFrames"));
	obs_property_set_long_description(
		frames_prop, obs_module_text("Property.ShowFrames.Description"));

	// Gamepad selector.
	obs_property_t *gamepad_prop = obs_properties_add_list(
		props, kPropGamepadId, obs_module_text("Property.Gamepad"),
		OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(gamepad_prop,
				     obs_module_text("Property.Gamepad.Auto"),
				     kGamepadIdAuto);
	obs_property_list_add_string(
		gamepad_prop, obs_module_text("Property.Gamepad.Keyboard"),
		kGamepadIdKeyboard);

	const auto gamepads = InputManager::instance().list_gamepads();
	std::unordered_map<std::string, int> name_counts;
	for (const auto &gp : gamepads) {
		++name_counts[gp.name];
	}

	bool selected_found =
		(!ctx || ctx->gamepad_id.empty() ||
		 ctx->gamepad_id == kGamepadIdAuto ||
		 ctx->gamepad_id == kGamepadIdKeyboard);
	for (const auto &gp : gamepads) {
		std::string label = gp.name;
		if (name_counts[gp.name] > 1) {
			label += " (#" + gp.id + ")";
		}
		obs_property_list_add_string(gamepad_prop, label.c_str(),
					     gp.id.c_str());
		if (ctx && gp.id == ctx->gamepad_id) {
			selected_found = true;
		}
	}
	if (ctx && !selected_found) {
		const size_t idx = obs_property_list_add_string(
			gamepad_prop, ctx->gamepad_id.c_str(),
			ctx->gamepad_id.c_str());
		obs_property_list_item_disable(gamepad_prop, idx, true);
	}

	// Control mode selector (Classic / Modern).
	obs_property_t *mode_prop = obs_properties_add_list(
		props, kPropControlMode,
		obs_module_text("Property.ControlMode"), OBS_COMBO_TYPE_LIST,
		OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(
		mode_prop, obs_module_text("Property.ControlMode.Classic"),
		kControlModeClassic);
	obs_property_list_add_string(
		mode_prop, obs_module_text("Property.ControlMode.Modern"),
		kControlModeModern);
	obs_property_set_modified_callback2(mode_prop, on_control_mode_changed,
					    ctx);

	// Button bindings: 11 Classic + 11 Modern (separate keys; only active mode visible).
	for (const auto &slot : kBindSlots) {
		obs_property_t *cp = obs_properties_add_list(
			props, slot.classic_prop,
			obs_module_text(slot.locale_label), OBS_COMBO_TYPE_LIST,
			OBS_COMBO_FORMAT_STRING);
		populate_action_list(cp, ControlMode::Classic);

		obs_property_t *mp = obs_properties_add_list(
			props, slot.modern_prop,
			obs_module_text(slot.locale_label), OBS_COMBO_TYPE_LIST,
			OBS_COMBO_FORMAT_STRING);
		populate_action_list(mp, ControlMode::Modern);
	}

	const ControlMode current_mode =
		ctx ? ctx->control_mode : ControlMode::Classic;
	update_binding_visibility(props, current_mode);

	// Reset bindings button.
	obs_properties_add_button2(props, kPropResetBindings,
				   obs_module_text("Property.ResetBindings"),
				   on_reset_bindings_clicked, ctx);

	// Stick threshold slider.
	obs_properties_add_float_slider(
		props, kPropStickThreshold,
		obs_module_text("Property.StickThreshold"),
		static_cast<double>(kMinStickThreshold),
		static_cast<double>(kMaxStickThreshold), kStepStickThreshold);

	// Simultaneous input window (ms) slider.
	obs_properties_add_int_slider(
		props, kPropCombineWindowMs,
		obs_module_text("Property.CombineWindowMs"),
		kMinCombineWindowMs, kMaxCombineWindowMs, 1);

	// Hide neutral rows checkbox.
	obs_properties_add_bool(props, kPropHideNeutral,
				obs_module_text("Property.HideNeutral"));

	// Expire time (seconds, 0 = never) slider.
	obs_properties_add_int_slider(
		props, kPropExpireSeconds,
		obs_module_text("Property.ExpireSeconds"), kMinExpireSeconds,
		kMaxExpireSeconds, 1);

	// Reload Skin button.
	obs_properties_add_button2(props, kPropReloadSkin,
				   obs_module_text("Property.ReloadSkin"),
				   on_reload_skin_clicked, ctx);

	// Open Skins Folder button.
	obs_properties_add_button2(props, kPropOpenSkinsFolder,
				   obs_module_text("Property.OpenSkinsFolder"),
				   on_open_skins_folder_clicked, ctx);

	return props;
}

void input_history_update(void *data, obs_data_t *settings)
{
	auto *ctx = static_cast<InputHistorySource *>(data);
	std::lock_guard<std::mutex> settings_lock(ctx->settings_mutex);

	const char *skin_id_str = obs_data_get_string(settings, kPropSkinId);
	const std::string new_skin_id = skin_id_str ? skin_id_str : "";

	const char *theme_id_str = obs_data_get_string(settings, kPropThemeId);
	const std::string new_theme_id =
		(theme_id_str && theme_id_str[0] != '\0') ? theme_id_str
							  : kDefaultThemeId;

	const int raw_scale =
		static_cast<int>(obs_data_get_int(settings, kPropScalePercent));
	const int new_scale = std::clamp(
		raw_scale > 0 ? raw_scale : kDefaultScalePercent,
		kMinScalePercent, kMaxScalePercent);

	const bool new_horizontal = parse_is_horizontal(
		obs_data_get_string(settings, kPropLayoutDirection));
	const bool new_numpad_style = parse_is_numpad_style(
		obs_data_get_string(settings, kPropDirectionStyle));
	const bool new_show_frames =
		obs_data_get_bool(settings, kPropShowFrames);

	const char *gp_id = obs_data_get_string(settings, kPropGamepadId);
	const std::string new_gamepad_id =
		(gp_id && gp_id[0] != '\0') ? gp_id : kGamepadIdAuto;

	const ControlMode new_mode = parse_control_mode(
		obs_data_get_string(settings, kPropControlMode));

	HistoryConfig cfg;
	const int raw_max =
		static_cast<int>(obs_data_get_int(settings, kPropMaxEntries));
	cfg.max_entries = std::clamp(
		raw_max > 0 ? raw_max : kDefaultHistoryEntries,
		kMinHistoryEntries, kMaxHistoryEntries);
	cfg.stick_threshold = static_cast<float>(std::clamp(
		obs_data_get_double(settings, kPropStickThreshold),
		static_cast<double>(kMinStickThreshold),
		static_cast<double>(kMaxStickThreshold)));
	cfg.combine_window_ms = std::clamp(
		static_cast<int>(
			obs_data_get_int(settings, kPropCombineWindowMs)),
		kMinCombineWindowMs, kMaxCombineWindowMs);
	cfg.hide_neutral = obs_data_get_bool(settings, kPropHideNeutral);
	cfg.expire_seconds = std::clamp(
		static_cast<int>(
			obs_data_get_int(settings, kPropExpireSeconds)),
		kMinExpireSeconds, kMaxExpireSeconds);
	cfg.control_mode = new_mode;

	for (const auto &slot : kBindSlots) {
		const char *c_str =
			obs_data_get_string(settings, slot.classic_prop);
		HistoryAction c_act = HistoryAction::None;
		const bool c_known =
			c_str && history_action_from_key(c_str, c_act);
		// Before 0.6.0, classic could hold DP / DI / THROW; they mean
		// the combos now (specification 0.6.0, 4.11).
		c_act = migrate_classic_action(c_act);
		if (c_known &&
		    is_action_valid_for_mode(ControlMode::Classic, c_act)) {
			cfg.set_binding(ControlMode::Classic, slot.button,
					c_act);
		} else {
			cfg.set_binding(ControlMode::Classic, slot.button,
					HistoryAction::None);
		}

		const char *m_str =
			obs_data_get_string(settings, slot.modern_prop);
		HistoryAction m_act = HistoryAction::None;
		if (m_str && history_action_from_key(m_str, m_act) &&
		    is_action_valid_for_mode(ControlMode::Modern, m_act)) {
			cfg.set_binding(ControlMode::Modern, slot.button,
					m_act);
		} else {
			cfg.set_binding(ControlMode::Modern, slot.button,
					HistoryAction::None);
		}
	}

	const bool skin_changed =
		(new_skin_id != ctx->skin_id) ||
		(new_theme_id != ctx->theme_id) ||
		(new_scale != ctx->scale_percent) ||
		(!ctx->loaded_skin && ctx->last_error.empty());

	const bool gamepad_changed = (new_gamepad_id != ctx->gamepad_id);

	ctx->skin_id = new_skin_id;
	ctx->theme_id = new_theme_id;
	ctx->scale_percent = new_scale;
	ctx->gamepad_id = new_gamepad_id;
	ctx->control_mode = new_mode;

	{
		std::lock_guard<std::mutex> lock(ctx->render_mutex);
		ctx->is_horizontal = new_horizontal;
		ctx->numpad_style = new_numpad_style;
		ctx->show_frames = new_show_frames;
		ctx->max_entries = cfg.max_entries;
		ctx->active_gamepad_selector =
			gamepad_selector_from_id(new_gamepad_id);
		ctx->engine.set_config(cfg);
		if (gamepad_changed) {
			ctx->engine.reset();
		}
	}

	if (skin_changed) {
		reload_skin_for_source(ctx, ctx->available_skins.empty());
	}
}

// create() (0.6.0, 4.11): classic bindings saved before 0.6.0 may hold
// "DP" / "DI" / "THROW", which are no longer in the classic list, so the
// property would show an empty choice. The stored value is rewritten to the
// combo with the same meaning ("MP+MK" / "HP+HK" / "LP+LK"). Only values the
// user stored are touched; defaults come from default_bindings().
void migrate_saved_classic_bindings(obs_data_t *settings)
{
	for (const auto &slot : kBindSlots) {
		if (!obs_data_has_user_value(settings, slot.classic_prop)) {
			continue;
		}
		const char *str =
			obs_data_get_string(settings, slot.classic_prop);
		HistoryAction action = HistoryAction::None;
		if (!str || !history_action_from_key(str, action)) {
			continue;
		}
		const HistoryAction migrated = migrate_classic_action(action);
		if (migrated != action) {
			obs_data_set_string(settings, slot.classic_prop,
					    history_action_to_key(migrated));
		}
	}
}

void *input_history_create(obs_data_t *settings, obs_source_t *source)
{
	auto *ctx = new InputHistorySource();
	ctx->source = source;
	InputManager::instance().acquire();
	InputManager::instance().acquire_gamepad(); // history always uses a pad
	ctx->subscriber_id =
		InputManager::instance().subscribe_history_events();
	run_guarded("migrate_bindings",
		    [&] { migrate_saved_classic_bindings(settings); });
	run_guarded("update", [&] { input_history_update(ctx, settings); });
	return ctx;
}

void input_history_destroy(void *data)
{
	auto *ctx = static_cast<InputHistorySource *>(data);
	InputManager::instance().unsubscribe_history_events(ctx->subscriber_id);
	std::shared_ptr<LoadedHistorySkin> old_skin;
	{
		std::lock_guard<std::mutex> lock(ctx->render_mutex);
		old_skin = std::move(ctx->loaded_skin);
	}
	old_skin.reset(); // outside render_mutex (see reload_skin_for_source)
	InputManager::instance().release_gamepad();
	InputManager::instance().release();
	delete ctx;
}

float horizontal_max_column_width(const LoadedHistorySkin &skin)
{
	return std::max(skin.arrow_size, skin.max_badge_width);
}

float horizontal_column_height(const LoadedHistorySkin &skin)
{
	const float min_h = skin.row_padding * 2.0f + skin.arrow_size +
			    skin.badge_gap + skin.max_badge_height;
	return std::max(skin.row_max_width, min_h);
}

// Vertical layout with the frame count on: how far each row moves right
// (digit column + gap).
float vertical_frames_offset(const LoadedHistorySkin &skin)
{
	return std::max(0.0f, skin.frames_column_width) +
	       std::max(0.0f, skin.frames_gap);
}

// Horizontal layout with the frame count on: how far each column moves down
// (digit band + gap).
float horizontal_frames_offset(const LoadedHistorySkin &skin)
{
	return std::max(0.0f, skin.frame_digits.cell_height) +
	       std::max(0.0f, skin.frames_gap);
}

uint32_t input_history_get_width(void *data)
{
	auto *ctx = static_cast<InputHistorySource *>(data);
	std::lock_guard<std::mutex> lock(ctx->render_mutex);
	if (!ctx->loaded_skin) {
		return 0u;
	}
	const auto &skin = *ctx->loaded_skin;
	if (!ctx->is_horizontal) {
		float row_w = skin.row_max_width;
		if (ctx->show_frames) {
			row_w += vertical_frames_offset(skin);
		}
		return static_cast<uint32_t>(
			std::max<long>(1L, std::lround(row_w)));
	}
	const int count = std::max(1, ctx->max_entries);
	const float total_w =
		static_cast<float>(count) * horizontal_max_column_width(skin);
	return static_cast<uint32_t>(std::max<long>(1L, std::lround(total_w)));
}

uint32_t input_history_get_height(void *data)
{
	auto *ctx = static_cast<InputHistorySource *>(data);
	std::lock_guard<std::mutex> lock(ctx->render_mutex);
	if (!ctx->loaded_skin) {
		return 0u;
	}
	const auto &skin = *ctx->loaded_skin;
	if (ctx->is_horizontal) {
		float col_h = horizontal_column_height(skin);
		if (ctx->show_frames) {
			col_h += horizontal_frames_offset(skin);
		}
		return static_cast<uint32_t>(
			std::max<long>(1L, std::lround(col_h)));
	}
	const int count = std::max(1, ctx->max_entries);
	const float total_h = static_cast<float>(count) * skin.row_height +
			      static_cast<float>(count - 1) * skin.row_gap;
	return static_cast<uint32_t>(std::max<long>(1L, std::lround(total_h)));
}

void input_history_video_tick(void *data, float)
{
	auto *ctx = static_cast<InputHistorySource *>(data);
	InputManager::instance().drain_history_events(ctx->subscriber_id,
						      ctx->drain_buffer);

	const int64_t now = InputManager::now_ms();

	std::lock_guard<std::mutex> lock(ctx->render_mutex);
	const bool is_auto = (ctx->active_gamepad_selector == kGamepadAuto);

	for (const auto &ev : ctx->drain_buffer) {
		const bool matches =
			is_auto ? ev.is_primary
				: (ev.instance_id == ctx->active_gamepad_selector);
		if (!matches) {
			continue;
		}
		if (ev.type == GamepadHistoryEventType::DirectionChanged) {
			ctx->engine.update_direction(ev.direction_input,
						     ev.timestamp_ms);
		} else if (ev.type == GamepadHistoryEventType::ButtonPressed) {
			ctx->engine.on_button_pressed(ev.button,
						      ev.timestamp_ms);
		} else if (ev.type == GamepadHistoryEventType::ButtonReleased) {
			ctx->engine.on_button_released(ev.button,
						       ev.timestamp_ms);
		} else if (ev.type == GamepadHistoryEventType::DeviceReset) {
			ctx->engine.release_all_buttons(ev.timestamp_ms);
			ctx->engine.update_direction(ev.direction_input,
						     ev.timestamp_ms);
		}
	}

	ctx->engine.prune(now);
}

void input_history_video_render(void *data, gs_effect_t *effect)
{
	auto *ctx = static_cast<InputHistorySource *>(data);

	std::shared_ptr<LoadedHistorySkin> skin;
	bool is_horizontal = false;
	bool show_frames = false;
	bool numpad_style = false;
	std::array<RenderHistoryEntry, kMaxHistoryEntries> render_entries{};
	size_t entry_count = 0;

	// Same clock as the event timestamps (frame count of an ongoing row).
	const int64_t now = InputManager::now_ms();

	{
		std::lock_guard<std::mutex> lock(ctx->render_mutex);
		skin = ctx->loaded_skin;
		is_horizontal = ctx->is_horizontal;
		show_frames = ctx->show_frames;
		numpad_style = ctx->numpad_style;
		if (skin) {
			const auto &entries = ctx->engine.entries();
			for (const auto &e : entries) {
				if (entry_count >= render_entries.size()) {
					break;
				}
				const size_t src_index = entry_count;
				RenderHistoryEntry &dst =
					render_entries[entry_count++];
				dst.direction = e.direction;
				dst.button_count = 0;
				for (HistoryAction act : e.buttons) {
					if (dst.button_count >=
					    dst.buttons.size()) {
						break;
					}
					dst.buttons[dst.button_count++] = act;
				}
				dst.frames = show_frames
						     ? ctx->engine.frame_count(
							       src_index, now)
						     : 0;
			}
		}
	}

	if (!skin || entry_count == 0) {
		return;
	}

	if (!effect) {
		effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	}
	if (!effect) {
		return;
	}

	gs_blend_state_push();
	gs_enable_blending(true);
	gs_blend_function(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA);

	const float row_w = skin->row_max_width;
	const float row_h = skin->row_height;
	const float row_gap = skin->row_gap;
	const float pad = skin->row_padding;
	const float arrow_sz = skin->arrow_size;
	const float badge_w = skin->badge_width;
	const float badge_h = skin->badge_height;
	const float badge_gap = skin->badge_gap;

	if (is_horizontal) {
		// Horizontal layout: arrows packed tightly across the top row with
		// zero gap between columns, and action badges stacked vertically
		// beneath each entry's arrow.
		// With the frame count on, a digit band sits above every column
		// and the columns move down by band height + gap.
		float col_x = 0.0f;
		const float col_y =
			show_frames ? horizontal_frames_offset(*skin) : 0.0f;
		const float col_h = horizontal_column_height(*skin);
		const float max_bottom = col_y + col_h - pad + 0.5f;

		for (size_t i = 0; i < entry_count; ++i) {
			const RenderHistoryEntry &entry = render_entries[i];

			float col_w = arrow_sz;
			for (size_t b = 0; b < entry.button_count; ++b) {
				const PreparedHistoryBadge *badge =
					skin->badge_for(entry.buttons[b]);
				if (badge) {
					const float bw = badge->width > 0.0f
								 ? badge->width
								 : badge_w;
					col_w = std::max(col_w, bw);
				}
			}

			if (texture_of(skin->tex_row_bg)) {
				draw_texture(effect,
					     texture_of(skin->tex_row_bg),
					     std::round(col_x), col_y, col_w,
					     col_h);
			}

			// Frame count band (above the column, centered).
			if (show_frames && entry.frames > 0) {
				const float digits_w =
					static_cast<float>(
						frame_count_digit_count(
							entry.frames)) *
					skin->frame_digits.cell_width;
				const float fx = std::round(
					col_x + (col_w - digits_w) * 0.5f);
				draw_frame_count(effect, skin->frame_digits,
						 entry.frames, fx, 0.0f);
			}

			// Arrow slot (top of the column, horizontally centered).
			if (numpad_style) {
				const float ax = std::round(
					col_x + (col_w - arrow_sz) * 0.5f);
				const float ay = std::round(col_y + pad);
				draw_numpad_direction(effect,
						      skin->numpad_digits,
						      entry.direction, ax, ay,
						      arrow_sz);
			} else if (entry.direction != Direction::Neutral &&
				   texture_of(skin->tex_arrow)) {
				const float ax = std::round(
					col_x + (col_w - arrow_sz) * 0.5f);
				const float ay = std::round(col_y + pad);
				draw_rotated_arrow(effect,
						   texture_of(skin->tex_arrow),
						   ax, ay, arrow_sz,
						   entry.direction);
			}

			// Action badges stacked vertically under the arrow.
			float by = col_y + pad + arrow_sz + badge_gap;
			for (size_t b = 0; b < entry.button_count; ++b) {
				const PreparedHistoryBadge *badge =
					skin->badge_for(entry.buttons[b]);
				if (!badge) {
					continue;
				}
				const float bw = badge->width > 0.0f
							 ? badge->width
							 : badge_w;
				const float bh = badge->height > 0.0f
							 ? badge->height
							 : badge_h;
				if (by + bh > max_bottom) {
					break;
				}
				const float bx = std::round(
					col_x + (col_w - bw) * 0.5f);
				const float draw_y = std::round(by);
				if (texture_of(badge->tex_bg)) {
					draw_texture(effect,
						     texture_of(badge->tex_bg),
						     bx, draw_y, bw, bh);
				}
				const CachedTexture *lbl = badge->label;
				if (texture_of(lbl) && lbl->width > 0 &&
				    lbl->height > 0) {
					const float lx = std::round(
						bx +
						(bw - static_cast<float>(
							      lbl->width)) *
							0.5f);
					const float ly = std::round(
						draw_y +
						(bh - static_cast<float>(
							      lbl->height)) *
							0.5f);
					draw_texture(
						effect, lbl->texture, lx, ly,
						static_cast<float>(lbl->width),
						static_cast<float>(
							lbl->height));
				}
				by += bh + badge_gap;
			}

			col_x += col_w;
		}
	} else {
		// With the frame count on, a digit column sits left of every row
		// and the rows move right by column width + gap.
		const float row_x =
			show_frames ? vertical_frames_offset(*skin) : 0.0f;
		const float frames_col_w = skin->frames_column_width;

		for (size_t i = 0; i < entry_count; ++i) {
			const RenderHistoryEntry &entry = render_entries[i];

			const float row_y =
				static_cast<float>(i) * (row_h + row_gap);

			if (texture_of(skin->tex_row_bg)) {
				draw_texture(effect,
					     texture_of(skin->tex_row_bg),
					     row_x, row_y, row_w, row_h);
			}

			// Frame count column (right-aligned, vertically centered).
			if (show_frames && entry.frames > 0) {
				const float digits_w =
					static_cast<float>(
						frame_count_digit_count(
							entry.frames)) *
					skin->frame_digits.cell_width;
				const float fx =
					std::round(frames_col_w - digits_w);
				const float fy = std::round(
					row_y +
					(row_h -
					 skin->frame_digits.cell_height) *
						0.5f);
				draw_frame_count(effect, skin->frame_digits,
						 entry.frames, fx, fy);
			}

			// Arrow slot (left side of the row).
			if (numpad_style) {
				const float ax = std::round(row_x + pad);
				const float ay = std::round(
					row_y + (row_h - arrow_sz) * 0.5f);
				draw_numpad_direction(effect,
						      skin->numpad_digits,
						      entry.direction, ax, ay,
						      arrow_sz);
			} else if (entry.direction != Direction::Neutral &&
				   texture_of(skin->tex_arrow)) {
				const float ax = std::round(row_x + pad);
				const float ay = std::round(
					row_y + (row_h - arrow_sz) * 0.5f);
				draw_rotated_arrow(effect,
						   texture_of(skin->tex_arrow),
						   ax, ay, arrow_sz,
						   entry.direction);
			}

			// Action badges.
			float bx = row_x + pad + arrow_sz + badge_gap;
			const float max_right = row_x + row_w - pad + 0.5f;

			for (size_t b = 0; b < entry.button_count; ++b) {
				const PreparedHistoryBadge *badge =
					skin->badge_for(entry.buttons[b]);
				if (!badge) {
					continue;
				}
				const float bw = badge->width > 0.0f
							 ? badge->width
							 : badge_w;
				const float bh = badge->height > 0.0f
							 ? badge->height
							 : badge_h;
				if (bx + bw > max_right) {
					break;
				}
				const float by = std::round(
					row_y + (row_h - bh) * 0.5f);
				if (texture_of(badge->tex_bg)) {
					draw_texture(effect,
						     texture_of(badge->tex_bg),
						     std::round(bx), by, bw,
						     bh);
				}
				const CachedTexture *lbl = badge->label;
				if (texture_of(lbl) && lbl->width > 0 &&
				    lbl->height > 0) {
					const float lx = std::round(
						bx +
						(bw - static_cast<float>(
							      lbl->width)) *
							0.5f);
					const float ly = std::round(
						by +
						(bh - static_cast<float>(
							      lbl->height)) *
							0.5f);
					draw_texture(
						effect, lbl->texture, lx, ly,
						static_cast<float>(lbl->width),
						static_cast<float>(
							lbl->height));
				}
				bx += bw + badge_gap;
			}
		}
	}

	gs_blend_state_pop();
}

} // namespace

void register_input_history_source()
{
	obs_source_info info = {};
	info.id = "ofg_input_history";
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
	info.get_name = input_history_get_name;
	// Every callback is wrapped so that no C++ exception reaches OBS.
	info.create = [](obs_data_t *settings, obs_source_t *source) -> void * {
		return run_guarded<void *>("create", nullptr, [&] {
			return input_history_create(settings, source);
		});
	};
	info.destroy = [](void *data) {
		run_guarded("destroy", [&] { input_history_destroy(data); });
	};
	info.get_defaults = [](obs_data_t *settings) {
		run_guarded("get_defaults",
			    [&] { input_history_get_defaults(settings); });
	};
	info.get_properties = [](void *data) -> obs_properties_t * {
		return run_guarded<obs_properties_t *>(
			"get_properties", nullptr,
			[&] { return input_history_get_properties(data); });
	};
	info.update = [](void *data, obs_data_t *settings) {
		run_guarded("update", [&] { input_history_update(data, settings); });
	};
	info.get_width = input_history_get_width;
	info.get_height = input_history_get_height;
	info.video_tick = [](void *data, float seconds) {
		run_guarded("video_tick",
			    [&] { input_history_video_tick(data, seconds); });
	};
	info.video_render = input_history_video_render;

	obs_register_source(&info);
}

} // namespace ofg
