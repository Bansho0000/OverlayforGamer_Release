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

#include "sources/input-overlay-source.hpp"

#include "input/input-manager.hpp"
#include "logic/display-name-logic.hpp"
#include "logic/mouse-motion-logic.hpp"
#include "skin/loaded-skin.hpp"
#include "skin/skin-loader.hpp"
#include "sources/callback-guard.hpp"

#include <obs-module.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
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
constexpr const char *kPropGamepadId = "gamepad_id";
constexpr const char *kPropStickDeadzone = "stick_deadzone";
constexpr const char *kPropMouseSensitivity = "mouse_sensitivity";
constexpr const char *kPropReloadSkin = "reload_skin";
constexpr const char *kPropOpenSkinsFolder = "open_skins_folder";
constexpr const char *kPropDebugLog = "debug_log";

constexpr double kDefaultStickDeadzone = 0.10;
constexpr double kMinStickDeadzone = 0.00;
constexpr double kMaxStickDeadzone = 0.50;
constexpr double kStepStickDeadzone = 0.01;
constexpr double kStepMouseSensitivity = 0.10;

std::vector<SkinType> overlay_skin_types()
{
	return {SkinType::Keyboard, SkinType::Gamepad};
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

struct InputOverlaySource {
	obs_source_t *source = nullptr;

	// Guards the settings / skin-list fields below. update() and the
	// properties callbacks may run on different threads (e.g. when a tool
	// changes the settings while the properties window is open).
	// Lock order: settings_mutex -> render_mutex.
	std::mutex settings_mutex;

	std::string skin_id;
	std::string theme_id = kDefaultThemeId;
	int scale_percent = kDefaultScalePercent;
	std::string gamepad_id = kGamepadIdAuto;
	float stick_deadzone = static_cast<float>(kDefaultStickDeadzone);
	float mouse_sensitivity = kDefaultMouseSensitivity;
	bool debug_log = false;
	// True while this source holds a gamepad-thread reference
	// (only when the selected skin has type "gamepad").
	bool uses_gamepad = false;

	std::string last_error;
	std::vector<SkinSummary> available_skins;

	// Video-thread-only mouse delta cursor (used only inside video_tick).
	bool mouse_totals_initialized = false;
	int64_t last_mouse_total_x = 0;
	int64_t last_mouse_total_y = 0;

	mutable std::mutex render_mutex;
	std::shared_ptr<LoadedSkin> loaded_skin;
	uint32_t render_gamepad_selector = kGamepadAuto;
	float render_stick_deadzone = static_cast<float>(kDefaultStickDeadzone);
	MouseMotionTracker mouse_tracker;
	MouseMotionOutput render_mouse_motion{};
};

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

void set_gamepad_use(InputOverlaySource *ctx, bool use)
{
	if (ctx->uses_gamepad == use) {
		return;
	}
	ctx->uses_gamepad = use;
	if (use) {
		InputManager::instance().acquire_gamepad();
	} else {
		InputManager::instance().release_gamepad();
	}
}

void reload_skin_for_source(InputOverlaySource *ctx, bool rescan_skins)
{
	if (!ctx) {
		return;
	}

	if (rescan_skins || ctx->available_skins.empty()) {
		ctx->available_skins = discover_skins(overlay_skin_types());
	}

	std::string target_skin_id = ctx->skin_id;
	if (target_skin_id.empty() && !ctx->available_skins.empty()) {
		target_skin_id = ctx->available_skins.front().id;
	}

	std::string err;
	std::shared_ptr<LoadedSkin> new_skin;
	bool wants_gamepad = false;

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
			wants_gamepad = (summary->type == SkinType::Gamepad);
			try {
				new_skin = load_prepared_skin(summary->dir_path,
						      ctx->theme_id,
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
	set_gamepad_use(ctx, wants_gamepad);

	// Swap under the lock, but destroy the old skin outside of it: its
	// destructor enters the graphics context, and the render thread holds
	// the graphics context while waiting for render_mutex (deadlock).
	std::shared_ptr<LoadedSkin> old_skin;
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
			   const InputOverlaySource *ctx)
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

bool on_skin_selection_changed_impl(void *priv, obs_properties_t *props,
			       obs_property_t *, obs_data_t *settings)
{
	auto *ctx = static_cast<InputOverlaySource *>(priv);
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

	obs_property_t *theme_prop = obs_properties_get(props, kPropThemeId);
	if (theme_prop) {
		populate_theme_list_property(theme_prop, skin_dir, theme_id);
	}

	update_error_property(props, ctx);
	return true;
}

bool on_reload_skin_clicked_impl(obs_properties_t *props, obs_property_t *,
			    void *priv)
{
	auto *ctx = static_cast<InputOverlaySource *>(priv);
	if (!ctx) {
		return false;
	}
	std::lock_guard<std::mutex> settings_lock(ctx->settings_mutex);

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

void draw_texture_scaled(gs_effect_t *effect, gs_texture_t *tex, float x,
			 float y, float w, float h)
{
	if (!tex || w <= 0.0f || h <= 0.0f) {
		return;
	}

	const uint32_t tex_w = gs_texture_get_width(tex);
	const uint32_t tex_h = gs_texture_get_height(tex);
	if (tex_w == 0 || tex_h == 0) {
		return;
	}

	gs_matrix_push();
	gs_matrix_translate3f(x, y, 0.0f);
	gs_matrix_scale3f(w / static_cast<float>(tex_w),
			  h / static_cast<float>(tex_h), 1.0f);
	gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"),
			      tex);
	while (gs_effect_loop(effect, "Draw")) {
		gs_draw_sprite(tex, 0, tex_w, tex_h);
	}
	gs_matrix_pop();
}

void draw_mouse_tail(gs_effect_t *effect, gs_texture_t *tex, float cx, float cy,
		     float length, float thickness, float angle_rad)
{
	if (!tex || length < 1.0f || thickness <= 0.0f) {
		return;
	}

	const uint32_t tex_w = gs_texture_get_width(tex);
	const uint32_t tex_h = gs_texture_get_height(tex);
	if (tex_w == 0 || tex_h == 0) {
		return;
	}

	gs_matrix_push();
	gs_matrix_translate3f(cx, cy, 0.0f);
	if (angle_rad != 0.0f) {
		gs_matrix_rotaa4f(0.0f, 0.0f, 1.0f, angle_rad);
	}
	gs_matrix_translate3f(0.0f, -thickness * 0.5f, 0.0f);
	gs_matrix_scale3f(length / static_cast<float>(tex_w),
			  thickness / static_cast<float>(tex_h), 1.0f);
	gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"),
			      tex);
	while (gs_effect_loop(effect, "Draw")) {
		gs_draw_sprite(tex, 0, tex_w, tex_h);
	}
	gs_matrix_pop();
}

void draw_trigger_fill(gs_effect_t *effect, gs_texture_t *tex, float x, float y,
		       float w, float h, TriggerDirection dir, float value)
{
	if (!tex || w <= 0.0f || h <= 0.0f || value <= 0.0f) {
		return;
	}

	const uint32_t tex_w = gs_texture_get_width(tex);
	const uint32_t tex_h = gs_texture_get_height(tex);
	if (tex_w == 0 || tex_h == 0) {
		return;
	}

	uint32_t sub_x = 0;
	uint32_t sub_y = 0;
	uint32_t sub_cx = tex_w;
	uint32_t sub_cy = tex_h;

	switch (dir) {
	case TriggerDirection::Up:
		sub_cy = static_cast<uint32_t>(std::clamp<long>(
			std::lround(static_cast<float>(tex_h) * value), 0L,
			static_cast<long>(tex_h)));
		sub_y = tex_h - sub_cy;
		break;
	case TriggerDirection::Down:
		sub_cy = static_cast<uint32_t>(std::clamp<long>(
			std::lround(static_cast<float>(tex_h) * value), 0L,
			static_cast<long>(tex_h)));
		sub_y = 0;
		break;
	case TriggerDirection::Left:
		sub_cx = static_cast<uint32_t>(std::clamp<long>(
			std::lround(static_cast<float>(tex_w) * value), 0L,
			static_cast<long>(tex_w)));
		sub_x = tex_w - sub_cx;
		break;
	case TriggerDirection::Right:
		sub_cx = static_cast<uint32_t>(std::clamp<long>(
			std::lround(static_cast<float>(tex_w) * value), 0L,
			static_cast<long>(tex_w)));
		sub_x = 0;
		break;
	}

	if (sub_cx == 0 || sub_cy == 0) {
		return;
	}

	const float scale_x = w / static_cast<float>(tex_w);
	const float scale_y = h / static_cast<float>(tex_h);
	const float dst_x = x + static_cast<float>(sub_x) * scale_x;
	const float dst_y = y + static_cast<float>(sub_y) * scale_y;

	gs_matrix_push();
	gs_matrix_translate3f(dst_x, dst_y, 0.0f);
	gs_matrix_scale3f(scale_x, scale_y, 1.0f);
	gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"),
			      tex);
	while (gs_effect_loop(effect, "Draw")) {
		gs_draw_sprite_subregion(tex, 0, sub_x, sub_y, sub_cx, sub_cy);
	}
	gs_matrix_pop();
}

void draw_centered_label(gs_effect_t *effect, const PreparedElement &elem,
			 float x, float y, bool pressed)
{
	const CachedTexture *ct =
		(pressed && texture_of(elem.label_pressed))
			? elem.label_pressed
			: elem.label_normal;
	gs_texture_t *lbl = texture_of(ct);
	if (!lbl || ct->width == 0 || ct->height == 0) {
		return;
	}
	const uint32_t lw = ct->width;
	const uint32_t lh = ct->height;

	const float lx =
		std::round(x + (elem.w - static_cast<float>(lw)) * 0.5f);
	const float ly =
		std::round(y + (elem.h - static_cast<float>(lh)) * 0.5f);
	draw_texture(effect, lbl, lx, ly, static_cast<float>(lw),
		     static_cast<float>(lh));
}

// Exception-safe wrappers for the property callbacks above.
bool on_skin_selection_changed(void *priv, obs_properties_t *props, obs_property_t *prop,
	obs_data_t *settings)
{
	return run_guarded("on_skin_selection_changed", false, [&] {
		return on_skin_selection_changed_impl(priv, props, prop, settings);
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

const char *input_overlay_get_name(void *)
{
	return obs_module_text("Source.InputOverlay");
}

void input_overlay_get_defaults(obs_data_t *settings)
{
	const auto skins = discover_skins(overlay_skin_types());
	if (!skins.empty()) {
		obs_data_set_default_string(settings, kPropSkinId,
					    skins.front().id.c_str());
	} else {
		obs_data_set_default_string(settings, kPropSkinId, "");
	}
	obs_data_set_default_string(settings, kPropThemeId, kDefaultThemeId);
	obs_data_set_default_int(settings, kPropScalePercent,
				 kDefaultScalePercent);
	obs_data_set_default_string(settings, kPropGamepadId, kGamepadIdAuto);
	obs_data_set_default_double(settings, kPropStickDeadzone,
				    kDefaultStickDeadzone);
	obs_data_set_default_double(
		settings, kPropMouseSensitivity,
		static_cast<double>(kDefaultMouseSensitivity));
	obs_data_set_default_bool(settings, kPropDebugLog, false);
}

obs_properties_t *input_overlay_get_properties(void *data)
{
	auto *ctx = static_cast<InputOverlaySource *>(data);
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

	// Refresh available skins when opening properties.
	std::vector<SkinSummary> skins = discover_skins(overlay_skin_types());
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

	// Gamepad selector.
	obs_property_t *gamepad_prop = obs_properties_add_list(
		props, kPropGamepadId, obs_module_text("Property.Gamepad"),
		OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(gamepad_prop,
				     obs_module_text("Property.Gamepad.Auto"),
				     kGamepadIdAuto);

	const auto gamepads = InputManager::instance().list_gamepads();
	std::unordered_map<std::string, int> name_counts;
	for (const auto &gp : gamepads) {
		++name_counts[gp.name];
	}

	bool selected_found =
		(!ctx || ctx->gamepad_id.empty() ||
		 ctx->gamepad_id == kGamepadIdAuto);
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

	// Stick deadzone slider.
	obs_property_t *deadzone_prop = obs_properties_add_float_slider(
		props, kPropStickDeadzone,
		obs_module_text("Property.StickDeadzone"), kMinStickDeadzone,
		kMaxStickDeadzone, kStepStickDeadzone);
	obs_property_set_long_description(
		deadzone_prop,
		obs_module_text("Property.StickDeadzone.Description"));

	// Mouse movement sensitivity slider.
	obs_property_t *mouse_sens_prop = obs_properties_add_float_slider(
		props, kPropMouseSensitivity,
		obs_module_text("Property.MouseSensitivity"),
		static_cast<double>(kMinMouseSensitivity),
		static_cast<double>(kMaxMouseSensitivity),
		kStepMouseSensitivity);
	obs_property_set_long_description(
		mouse_sens_prop,
		obs_module_text("Property.MouseSensitivity.Description"));

	// Reload Skin button.
	obs_properties_add_button2(props, kPropReloadSkin,
				   obs_module_text("Property.ReloadSkin"),
				   on_reload_skin_clicked, ctx);

	// Open Skins Folder button.
	obs_properties_add_button2(props, kPropOpenSkinsFolder,
				   obs_module_text("Property.OpenSkinsFolder"),
				   on_open_skins_folder_clicked, ctx);

	// Debug Log checkbox.
	obs_property_t *debug_prop = obs_properties_add_bool(
		props, kPropDebugLog, obs_module_text("Property.DebugLog"));
	obs_property_set_long_description(
		debug_prop, obs_module_text("Property.DebugLog.Description"));

	return props;
}

void input_overlay_update(void *data, obs_data_t *settings)
{
	auto *ctx = static_cast<InputOverlaySource *>(data);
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

	const char *gp_id = obs_data_get_string(settings, kPropGamepadId);
	const std::string new_gamepad_id =
		(gp_id && gp_id[0] != '\0') ? gp_id : kGamepadIdAuto;

	const bool skin_changed =
		(new_skin_id != ctx->skin_id) ||
		(new_theme_id != ctx->theme_id) ||
		(new_scale != ctx->scale_percent) ||
		(!ctx->loaded_skin && ctx->last_error.empty());

	ctx->skin_id = new_skin_id;
	ctx->theme_id = new_theme_id;
	ctx->scale_percent = new_scale;

	if (new_gamepad_id != ctx->gamepad_id) {
		ctx->gamepad_id = new_gamepad_id;
		const uint32_t selector = gamepad_selector_from_id(new_gamepad_id);
		std::lock_guard<std::mutex> lock(ctx->render_mutex);
		ctx->render_gamepad_selector = selector;
	}

	const double raw_deadzone =
		obs_data_get_double(settings, kPropStickDeadzone);
	const float new_deadzone = static_cast<float>(std::clamp(
		raw_deadzone, kMinStickDeadzone, kMaxStickDeadzone));
	if (new_deadzone != ctx->stick_deadzone) {
		ctx->stick_deadzone = new_deadzone;
		std::lock_guard<std::mutex> lock(ctx->render_mutex);
		ctx->render_stick_deadzone = new_deadzone;
	}

	const double raw_mouse_sens =
		obs_data_get_double(settings, kPropMouseSensitivity);
	const float new_mouse_sens = static_cast<float>(std::clamp(
		raw_mouse_sens > 0.0
			? raw_mouse_sens
			: static_cast<double>(kDefaultMouseSensitivity),
		static_cast<double>(kMinMouseSensitivity),
		static_cast<double>(kMaxMouseSensitivity)));
	if (new_mouse_sens != ctx->mouse_sensitivity) {
		ctx->mouse_sensitivity = new_mouse_sens;
		std::lock_guard<std::mutex> lock(ctx->render_mutex);
		ctx->mouse_tracker.set_sensitivity(new_mouse_sens);
	}

	if (skin_changed) {
		reload_skin_for_source(ctx, ctx->available_skins.empty());
	}

	const bool new_debug = obs_data_get_bool(settings, kPropDebugLog);
	if (new_debug != ctx->debug_log) {
		ctx->debug_log = new_debug;
		if (new_debug) {
			InputManager::instance().add_debug_log_ref();
		} else {
			InputManager::instance().remove_debug_log_ref();
		}
	}
}

void *input_overlay_create(obs_data_t *settings, obs_source_t *source)
{
	auto *ctx = new InputOverlaySource();
	ctx->source = source;
	InputManager::instance().acquire();
	run_guarded("update", [&] { input_overlay_update(ctx, settings); });
	return ctx;
}

void input_overlay_destroy(void *data)
{
	auto *ctx = static_cast<InputOverlaySource *>(data);
	{
		std::lock_guard<std::mutex> settings_lock(ctx->settings_mutex);
		if (ctx->debug_log) {
			InputManager::instance().remove_debug_log_ref();
			ctx->debug_log = false;
		}
		set_gamepad_use(ctx, false);
	}
	std::shared_ptr<LoadedSkin> old_skin;
	{
		std::lock_guard<std::mutex> lock(ctx->render_mutex);
		old_skin = std::move(ctx->loaded_skin);
	}
	old_skin.reset(); // outside render_mutex (see reload_skin_for_source)
	InputManager::instance().release();
	delete ctx;
}

uint32_t input_overlay_get_width(void *data)
{
	auto *ctx = static_cast<InputOverlaySource *>(data);
	std::lock_guard<std::mutex> lock(ctx->render_mutex);
	return ctx->loaded_skin ? ctx->loaded_skin->width : 0u;
}

uint32_t input_overlay_get_height(void *data)
{
	auto *ctx = static_cast<InputOverlaySource *>(data);
	std::lock_guard<std::mutex> lock(ctx->render_mutex);
	return ctx->loaded_skin ? ctx->loaded_skin->height : 0u;
}

void input_overlay_video_tick(void *data, float seconds)
{
	auto *ctx = static_cast<InputOverlaySource *>(data);
	const MouseMotionTotals totals =
		InputManager::instance().mouse_motion_totals();

	int64_t dx = 0;
	int64_t dy = 0;
	if (!ctx->mouse_totals_initialized) {
		ctx->mouse_totals_initialized = true;
		ctx->last_mouse_total_x = totals.x;
		ctx->last_mouse_total_y = totals.y;
	} else {
		dx = totals.x - ctx->last_mouse_total_x;
		dy = totals.y - ctx->last_mouse_total_y;
		ctx->last_mouse_total_x = totals.x;
		ctx->last_mouse_total_y = totals.y;
	}

	std::lock_guard<std::mutex> lock(ctx->render_mutex);
	if (!ctx->loaded_skin || !ctx->loaded_skin->has_mouse_move) {
		ctx->mouse_tracker.reset();
		ctx->render_mouse_motion = MouseMotionOutput{};
		return;
	}
	ctx->render_mouse_motion = ctx->mouse_tracker.update(dx, dy, seconds);
}

void input_overlay_video_render(void *data, gs_effect_t *effect)
{
	auto *ctx = static_cast<InputOverlaySource *>(data);

	std::shared_ptr<LoadedSkin> skin;
	uint32_t gamepad = kGamepadAuto;
	float stick_deadzone = static_cast<float>(kDefaultStickDeadzone);
	MouseMotionOutput mouse_motion{};
	{
		std::lock_guard<std::mutex> lock(ctx->render_mutex);
		skin = ctx->loaded_skin;
		gamepad = ctx->render_gamepad_selector;
		stick_deadzone = ctx->render_stick_deadzone;
		mouse_motion = ctx->render_mouse_motion;
	}

	if (!skin || skin->elements.empty()) {
		return;
	}

	if (!effect) {
		effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	}
	if (!effect) {
		return;
	}

	// Plain-data copy of the input state (no memory allocation).
	InputState snap;
	InputManager::instance().snapshot(snap);
	const auto now = InputState::Clock::now();

	gs_blend_state_push();
	gs_enable_blending(true);
	gs_blend_function(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA);

	for (const auto &elem : skin->elements) {
		switch (elem.kind) {
		case ElementKind::Image:
			draw_texture(effect, texture_of(elem.tex_normal), elem.x,
				     elem.y, elem.w, elem.h);
			break;

		case ElementKind::Button: {
			const bool pressed = snap.is_pressed(
				elem.input, gamepad, elem.flash_ms, now);
			gs_texture_t *bg = (pressed && texture_of(elem.tex_pressed))
						   ? texture_of(elem.tex_pressed)
						   : texture_of(elem.tex_normal);
			draw_texture(effect, bg, elem.x, elem.y, elem.w,
				     elem.h);
			draw_centered_label(effect, elem, elem.x, elem.y,
					    pressed);
			break;
		}

		case ElementKind::Stick: {
			StickAxis axis = snap.get_stick(elem.input, gamepad);
			const float mag =
				std::sqrt(axis.x * axis.x + axis.y * axis.y);
			if (!(mag >= stick_deadzone)) {
				axis.x = 0.0f;
				axis.y = 0.0f;
			} else if (mag > 1.0f) {
				axis.x /= mag;
				axis.y /= mag;
			}

			const float draw_x = elem.x + axis.x * elem.travel;
			const float draw_y = elem.y + axis.y * elem.travel;
			const bool pressed = snap.is_pressed(
				elem.press_input, gamepad, elem.flash_ms, now);
			gs_texture_t *bg = (pressed && texture_of(elem.tex_pressed))
						   ? texture_of(elem.tex_pressed)
						   : texture_of(elem.tex_normal);
			draw_texture(effect, bg, draw_x, draw_y, elem.w,
				     elem.h);
			draw_centered_label(effect, elem, draw_x, draw_y,
					    pressed);
			break;
		}

		case ElementKind::Trigger: {
			draw_texture(effect, texture_of(elem.tex_normal), elem.x,
				     elem.y, elem.w, elem.h);
			const float value = std::clamp(
				snap.get_trigger(elem.input, gamepad), 0.0f,
				1.0f);
			if (value > 0.0f && texture_of(elem.tex_fill)) {
				draw_trigger_fill(effect,
						  texture_of(elem.tex_fill),
						  elem.x, elem.y, elem.w, elem.h,
						  elem.direction, value);
			}
			draw_centered_label(effect, elem, elem.x, elem.y,
					    value > kTriggerPressedThreshold);
			break;
		}

		case ElementKind::MouseMove: {
			const float cx = elem.x + elem.w * 0.5f;
			const float cy = elem.y + elem.h * 0.5f;
			const float dx = mouse_motion.x * elem.travel;
			const float dy = mouse_motion.y * elem.travel;
			const float dist = std::hypot(dx, dy);
			const float speed =
				std::clamp(mouse_motion.speed, 0.0f, 1.0f);

			if (dist >= 1.0f && texture_of(elem.tex_tail)) {
				const float angle = std::atan2(dy, dx);
				const float tail_h =
					elem.h * (0.55f + 0.45f * speed);
				draw_mouse_tail(effect,
						texture_of(elem.tex_tail), cx,
						cy, dist, tail_h, angle);
			}

			const float ball_scale = 1.0f + 0.16f * speed;
			const float ball_w = elem.w * ball_scale;
			const float ball_h = elem.h * ball_scale;
			const float ball_x = cx + dx - ball_w * 0.5f;
			const float ball_y = cy + dy - ball_h * 0.5f;
			gs_texture_t *ball_tex =
				(mouse_motion.active &&
				 texture_of(elem.tex_pressed))
					? texture_of(elem.tex_pressed)
					: texture_of(elem.tex_normal);
			draw_texture_scaled(effect, ball_tex, ball_x, ball_y,
					    ball_w, ball_h);
			draw_centered_label(effect, elem, elem.x + dx,
					    elem.y + dy, mouse_motion.active);
			break;
		}
		}
	}

	gs_blend_state_pop();
}

} // namespace

void register_input_overlay_source()
{
	obs_source_info info = {};
	info.id = "ofg_input_overlay";
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
	info.get_name = input_overlay_get_name;
	// Every callback is wrapped so that no C++ exception reaches OBS.
	info.create = [](obs_data_t *settings, obs_source_t *source) -> void * {
		return run_guarded<void *>("create", nullptr, [&] {
			return input_overlay_create(settings, source);
		});
	};
	info.destroy = [](void *data) {
		run_guarded("destroy", [&] { input_overlay_destroy(data); });
	};
	info.get_defaults = [](obs_data_t *settings) {
		run_guarded("get_defaults",
			    [&] { input_overlay_get_defaults(settings); });
	};
	info.get_properties = [](void *data) -> obs_properties_t * {
		return run_guarded<obs_properties_t *>(
			"get_properties", nullptr,
			[&] { return input_overlay_get_properties(data); });
	};
	info.update = [](void *data, obs_data_t *settings) {
		run_guarded("update", [&] { input_overlay_update(data, settings); });
	};
	info.get_width = input_overlay_get_width;
	info.get_height = input_overlay_get_height;
	info.video_tick = [](void *data, float seconds) {
		run_guarded("video_tick",
			    [&] { input_overlay_video_tick(data, seconds); });
	};
	info.video_render = input_overlay_video_render;

	obs_register_source(&info);
}

} // namespace ofg
