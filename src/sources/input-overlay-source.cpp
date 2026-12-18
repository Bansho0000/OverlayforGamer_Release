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
#include "logic/custom-layout-edit.hpp"
#include "logic/custom-layout-format.hpp"
#include "logic/custom-layout-json.hpp"
#include "logic/custom-layout-messages.hpp"
#include "logic/display-name-logic.hpp"
#include "logic/gamepad-demand-logic.hpp"
#include "logic/mouse-motion-logic.hpp"
#include "logic/skin-catalog-logic.hpp"
#include "skin/custom-render.hpp"
#include "skin/loaded-skin.hpp"
#include "skin/skin-loader.hpp"
#include "sources/callback-guard.hpp"
#include "sources/custom-layout-data.hpp"

#include <obs-module.h>
#include <graphics/vec4.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace ofg {

namespace {

namespace cl = custom_layout;

constexpr const char *kPropSkinError = "skin_error";
constexpr const char *kPropSkinId = "skin_id";
// 0.6.0 (A2): the design of the skin list. Always skin_design_key(skin_id)
// (written in create, by the design list and by design_sync_task), so that
// opening the properties never changes the settings.
constexpr const char *kPropSkinDesign = "skin_design";
constexpr const char *kPropThemeId = "theme_id";
constexpr const char *kPropScalePercent = "scale_percent";
constexpr const char *kPropGamepadId = "gamepad_id";
constexpr const char *kPropStickDeadzone = "stick_deadzone";
constexpr const char *kPropMouseSensitivity = "mouse_sensitivity";
constexpr const char *kPropReloadSkin = "reload_skin";
constexpr const char *kPropOpenSkinsFolder = "open_skins_folder";
constexpr const char *kPropDebugLog = "debug_log";

// ---- Custom layout (requirements O01-O05, Docs/custom-layout/) ----------
//
// Draft B: the keys the properties dialog edits (shown on the source).
// Committed A: written only when the properties dialog closes (and on Redo
// / save without a dialog). create() always replaces the draft with A, so
// a draft saved by a scene save while the dialog was open is thrown away
// (Docs/custom-layout/stage0-report.md 1.5, 2.1, chapter 6).
constexpr const char *kPropDisplayMode = "display_mode";
constexpr const char *kPropCustomLayout = "custom_layout"; // canonical JSON
constexpr const char *kPropCustomStyle = "custom_style";
constexpr const char *kPropCustomColor = "custom_color";

constexpr const char *kPropCommittedMode = "custom_committed_display_mode";
constexpr const char *kPropCommittedLayout = "custom_committed_layout";
constexpr const char *kPropCommittedStyle = "custom_committed_style";
constexpr const char *kPropCommittedColor = "custom_committed_color";
constexpr const char *kPropCommittedScale = "custom_committed_scale_percent";
constexpr const char *kPropCommittedGamepad = "custom_committed_gamepad_id";

// File dialogs: the chosen path is used once and cleared right away (the
// source never refers to the file afterwards).
constexpr const char *kPropCustomImport = "custom_import_file";
constexpr const char *kPropCustomExport = "custom_export_file";

// Properties without a value (texts and buttons).
constexpr const char *kPropCustomNotice = "custom_notice";
constexpr const char *kPropCustomState = "custom_state";
constexpr const char *kPropCustomMessage = "custom_message";
constexpr const char *kPropCustomLayoutInfo = "custom_layout_info";
constexpr const char *kPropCustomExportHelp = "custom_export_help";
constexpr const char *kPropCustomSmallNotice = "custom_small_notice";
constexpr const char *kPropCustomPaidNotice = "custom_paid_notice";
constexpr const char *kPropTemplatePrefix = "custom_template_";
constexpr const char *kPropWebEditorHelp = "custom_web_editor_help";
constexpr const char *kPropWebEditorOpen = "custom_web_editor_open";

// Opened by OBS itself (OBS_BUTTON_URL asks before starting the browser); the
// plugin does not connect anywhere.
constexpr const char *kWebEditorUrl =
	"https://bansho0000.github.io/OverlayforGamer-LayoutEditor/";

// Edit mode (requirements O02, O03, 3.2, 3.3). These keys are bound to the
// properties widgets but are not part of the draft / committed values: they
// never make "unconfirmed changes", are reset by create() and when the
// properties window closes, and are put back to the neutral values below
// (off, "", 0, 0) when edit mode is turned off, so that a window that only
// switched edit mode on and off closes without the "unsaved changes"
// question of OBS (stage0-report 8.1).
constexpr const char *kPropEditMode = "custom_edit_mode";
constexpr const char *kPropEditSelected = "custom_edit_selected"; // part ID
constexpr const char *kPropEditX = "custom_edit_x";
constexpr const char *kPropEditY = "custom_edit_y";
constexpr const char *kPropEditCaution = "custom_edit_caution";
constexpr const char *kPropEditState = "custom_edit_state";
constexpr const char *kPropEditHelp = "custom_edit_help";
constexpr const char *kPropEditListHelp = "custom_edit_list_help";

// "編集中" badge: text size in source pixels.
constexpr double kEditBadgePx = 13.0;

constexpr const char *kModeSkin = "skin";
constexpr const char *kModeCustom = "custom";
constexpr const char *kStyleStandard = "standard";
constexpr const char *kStyleGlass = "liquid-glass";
constexpr const char *kColorDefault = "default";
constexpr size_t kMaxListedIds = 10;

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

// Values the properties edit for the custom layout (one set for the draft,
// one for the committed copy). Read values are normalized.
struct CustomDraft {
	std::string mode = kModeSkin;
	std::string layout;
	std::string style = kStyleStandard;
	std::string color = kColorDefault;
	int scale = kDefaultScalePercent;
	std::string gamepad = kGamepadIdAuto;

	bool operator==(const CustomDraft &o) const
	{
		return mode == o.mode && layout == o.layout &&
		       style == o.style && color == o.color &&
		       scale == o.scale && gamepad == o.gamepad;
	}
	bool operator!=(const CustomDraft &o) const { return !(*this == o); }
};

struct DraftKeys {
	const char *mode;
	const char *layout;
	const char *style;
	const char *color;
	const char *scale;
	const char *gamepad;
};

constexpr DraftKeys kDraftKeys{kPropDisplayMode, kPropCustomLayout,
			       kPropCustomStyle, kPropCustomColor,
			       kPropScalePercent, kPropGamepadId};
constexpr DraftKeys kCommittedKeys{kPropCommittedMode,  kPropCommittedLayout,
				   kPropCommittedStyle, kPropCommittedColor,
				   kPropCommittedScale, kPropCommittedGamepad};

std::string get_string(obs_data_t *s, const char *key)
{
	const char *v = obs_data_get_string(s, key);
	return v ? v : "";
}

CustomDraft read_values(obs_data_t *s, const DraftKeys &keys)
{
	CustomDraft v;
	v.mode = get_string(s, keys.mode) == kModeCustom ? kModeCustom
							   : kModeSkin;
	v.layout = get_string(s, keys.layout);
	v.style = get_string(s, keys.style) == kStyleGlass ? kStyleGlass
							    : kStyleStandard;
	v.color = get_string(s, keys.color);
	if (v.color.empty()) {
		v.color = kColorDefault;
	}
	const long long raw = obs_data_get_int(s, keys.scale);
	v.scale = static_cast<int>(std::clamp<long long>(
		raw > 0 ? raw : kDefaultScalePercent, kMinScalePercent,
		kMaxScalePercent));
	v.gamepad = get_string(s, keys.gamepad);
	if (v.gamepad.empty()) {
		v.gamepad = kGamepadIdAuto;
	}
	return v;
}

CustomDraft read_draft(obs_data_t *s)
{
	return read_values(s, kDraftKeys);
}

CustomDraft read_committed(obs_data_t *s)
{
	return read_values(s, kCommittedKeys);
}

// with_shared = false leaves the size (%) and the gamepad untouched.
void write_values(obs_data_t *s, const CustomDraft &v, const DraftKeys &keys,
		  bool with_shared)
{
	obs_data_set_string(s, keys.mode, v.mode.c_str());
	obs_data_set_string(s, keys.layout, v.layout.c_str());
	obs_data_set_string(s, keys.style, v.style.c_str());
	obs_data_set_string(s, keys.color, v.color.c_str());
	if (with_shared) {
		obs_data_set_int(s, keys.scale, v.scale);
		obs_data_set_string(s, keys.gamepad, v.gamepad.c_str());
	}
}

bool is_custom(const CustomDraft &v)
{
	return v.mode == kModeCustom;
}

// Values that need new images when they change.
bool same_look(const CustomDraft &a, const CustomDraft &b)
{
	return a.mode == b.mode && a.layout == b.layout && a.style == b.style &&
	       a.color == b.color && a.scale == b.scale;
}

std::string T(const char *key)
{
	const char *v = obs_module_text(key);
	return v ? v : key;
}

std::string T(const std::string &key)
{
	return T(key.c_str());
}

const cl::MessageLookup &message_lookup()
{
	static const cl::MessageLookup lookup = [](const std::string &key) {
		return T(key);
	};
	return lookup;
}

std::string fill(const std::string &text,
		 const std::vector<std::pair<std::string, std::string>> &params)
{
	return cl::fill_placeholders(text, params);
}

// Error text for a file (bytes may be empty), format-v1.md 4.4.
std::string layout_error_text(const cl::LayoutError &error,
			      const std::string &bytes)
{
	return cl::format_layout_error(
		message_lookup(), error,
		reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size(),
		!custom_ui_is_japanese());
}

std::string layout_error_text(cl::ErrorCode code)
{
	cl::LayoutError e;
	e.code = code;
	return layout_error_text(e, std::string());
}

std::string format_bytes(uint64_t bytes)
{
	char buf[64];
	const double mib = static_cast<double>(bytes) / (1024.0 * 1024.0);
	if (mib >= 1024.0) {
		std::snprintf(buf, sizeof(buf), "%.1f GiB", mib / 1024.0);
	} else {
		std::snprintf(buf, sizeof(buf), "%.1f MiB", mib);
	}
	return buf;
}

std::string render_error_text(const CustomPrepareResult &res)
{
	cl::LayoutError e;
	e.code = res.code;
	std::string text = cl::format_layout_error(message_lookup(), e, nullptr,
						   0, !custom_ui_is_japanese(),
						   false);
	if (res.code == cl::ErrorCode::RenderLimitExceeded &&
	    res.limit_kind != cl::LimitKind::Overflow) {
		const bool px = res.limit_kind == cl::LimitKind::ImageSide;
		const std::string needed =
			px ? std::to_string(res.needed) + " px"
			   : format_bytes(res.needed);
		const std::string limit = px ? std::to_string(res.limit) + " px"
					     : format_bytes(res.limit);
		const std::string kind_key =
			std::string("CustomLayout.Limit.") +
			cl::limit_kind_name(res.limit_kind);
		text += fill(T("CustomLayout.Error.RenderDetail"),
			     {{"kind", T(kind_key)},
			      {"needed", needed},
			      {"limit", limit}});
	}
	if (!custom_ui_is_japanese()) {
		text += " ";
	}
	text += T("CustomLayout.Error.Tail");
	return text;
}

struct ParsedLayout {
	bool valid = false; // false until something was parsed
	std::string text;
	cl::ParseResult result;
};

struct CustomApplied {
	bool valid = false;
	std::string layout;
	std::string style;
	std::string color; // resolved colour ID
	int scale = kDefaultScalePercent;
};

struct CustomMessage {
	std::string text;
	bool error = false;
};

// Edit mode while it is on (UI thread, guarded by settings_mutex). Nothing
// of it is saved; it is dropped when edit mode ends (requirement N02).
struct EditSession {
	bool active = false;
	int selected = -1; // index into rects / the layout's elements
	uint32_t scale = kDefaultScalePercent;
	uint32_t canvas_w = 0;
	uint32_t canvas_h = 0;
	std::vector<cl::EditRect> rects; // the shown layout, back to front
	std::vector<std::string> ids;
	cl::DragTracker drag;
};

// What video_render needs of the edit mode (plain values, copied under
// render_mutex; no allocation).
struct EditRenderState {
	bool active = false;
	int selected = -1;
	int drag_index = -1;
	float drag_x = 0.0f; // source pixels of the dragged part
	float drag_y = 0.0f;
};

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
	// Held while this source asks for the gamepad thread: a skin with type
	// "gamepad", or a custom layout with device "gamepad" (never for
	// "keyboardMouse"). Only this source's own request is changed.
	UseClaim gamepad_claim;

	std::string last_error;
	std::vector<SkinSummary> available_skins;

	// ---- custom layout (guarded by settings_mutex) ----
	// Display mode applied by update() (the draft value).
	OverlayDisplayMode display_mode = OverlayDisplayMode::Skin;
	// The draft as the properties last saw it (the "B before a failure").
	CustomDraft seen_draft;
	CustomApplied custom_applied;
	ParsedLayout parsed_draft;
	CustomMessage custom_message;
	// The current draft could not be drawn (restore / Cancel / Undo);
	// the message stays until it can be drawn again.
	bool custom_restore_failed = false;
	std::string ui_signature;

	// Properties windows that are open now (obs_properties_t objects
	// alive); 0 means the dialog closed.
	std::atomic<int> props_open{0};
	std::atomic<bool> commit_queued{false};

	// Edit mode (settings_mutex). edit_active mirrors edit.active so that
	// the Interact callbacks return at once when edit mode is off (skin
	// mode included) without taking a lock.
	EditSession edit;
	std::atomic<bool> edit_active{false};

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
	OverlayDisplayMode render_mode = OverlayDisplayMode::Skin;
	std::shared_ptr<CustomRender> custom_render;
	EditRenderState render_edit;
	std::shared_ptr<CustomGpuImage> edit_badge; // only while edit mode is on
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
	switch (ctx->gamepad_claim.want(use)) {
	case UseClaim::Action::Add:
		InputManager::instance().acquire_gamepad();
		break;
	case UseClaim::Action::Remove:
		InputManager::instance().release_gamepad();
		break;
	case UseClaim::Action::None:
		break;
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

// ---------------------------------------------------------------------------
// Custom layout: drawing data (callers hold settings_mutex)
// ---------------------------------------------------------------------------

// The draft layout, parsed once per text (strict format-1 reader).
const cl::ParseResult &parse_draft_layout(InputOverlaySource *ctx,
					  const std::string &text)
{
	if (!ctx->parsed_draft.valid || ctx->parsed_draft.text != text) {
		ctx->parsed_draft.result = cl::parse_layout(text);
		ctx->parsed_draft.text = text;
		ctx->parsed_draft.valid = true;
	}
	return ctx->parsed_draft.result;
}

void release_custom_render(InputOverlaySource *ctx)
{
	std::shared_ptr<CustomRender> old;
	{
		std::lock_guard<std::mutex> lock(ctx->render_mutex);
		old = std::move(ctx->custom_render);
	}
	old.reset(); // outside render_mutex (enters the graphics context)
	ctx->custom_applied = CustomApplied{};
}

// Makes the custom display match `d` (layout, style, colour, size). Order:
// check the file -> estimate memory -> rasterize -> swap. On failure the
// display shown now is kept and `err` says why (format-v1.md 4.4).
bool ensure_custom_render(InputOverlaySource *ctx, const CustomDraft &d,
			  std::string &err)
{
	if (d.layout.empty()) {
		release_custom_render(ctx);
		ctx->custom_applied.valid = true;
		ctx->custom_applied.scale = d.scale;
		return true;
	}
	const cl::ParseResult &parsed = parse_draft_layout(ctx, d.layout);
	if (!parsed.ok) {
		err = layout_error_text(parsed.error, d.layout);
		return false;
	}
	const auto themes = custom_themes();
	const CustomStyle *style = themes ? themes->find_style(d.style) : nullptr;
	if (!style && themes) {
		style = themes->find_style(themes->default_style);
	}
	if (!style) {
		err = T("CustomLayout.Error.DataMissing");
		return false;
	}
	const std::string color_id = themes->resolve_color(style->id, d.color);
	const CustomColor *color = themes->find_color(style->id, color_id);
	cl::ButtonStyle button_style = cl::ButtonStyle::Standard;
	if (!color || !cl::button_style_from_name(style->id, button_style)) {
		err = T("CustomLayout.Error.DataMissing");
		return false;
	}

	std::shared_ptr<CustomRender> old;
	{
		std::lock_guard<std::mutex> lock(ctx->render_mutex);
		old = ctx->custom_render;
	}
	const CustomApplied &a = ctx->custom_applied;
	if (a.valid && old && a.layout == d.layout && a.style == style->id &&
	    a.color == color_id && a.scale == d.scale) {
		return true; // already shown
	}

	CustomPrepareResult res = prepare_custom_render(
		parsed.layout, button_style, color->vars,
		static_cast<uint32_t>(d.scale), old.get());
	if (!res.ok) {
		err = render_error_text(res);
		return false;
	}
	{
		std::lock_guard<std::mutex> lock(ctx->render_mutex);
		ctx->custom_render = res.render;
	}
	old.reset(); // outside render_mutex
	ctx->custom_applied.valid = true;
	ctx->custom_applied.layout = d.layout;
	ctx->custom_applied.style = style->id;
	ctx->custom_applied.color = color_id;
	ctx->custom_applied.scale = d.scale;
	return true;
}

// Custom mode: ask for the gamepad thread only for a "gamepad" layout.
void refresh_custom_gamepad(InputOverlaySource *ctx, const CustomDraft &d)
{
	if (!is_custom(d)) {
		return; // skin mode: decided by reload_skin_for_source()
	}
	bool has_layout = false;
	bool is_pad = false;
	if (!d.layout.empty()) {
		const cl::ParseResult &parsed = parse_draft_layout(ctx, d.layout);
		has_layout = parsed.ok;
		is_pad = parsed.ok &&
			 parsed.layout.device == cl::LayoutDevice::Gamepad;
	}
	set_gamepad_use(ctx, overlay_needs_gamepad(OverlayDisplayMode::Custom,
						   false, has_layout, is_pad));
}

// Writes back the look values of `good` where `d` differs ("keep the B
// before the failure").
void revert_draft(obs_data_t *settings, const CustomDraft &d,
		  const CustomDraft &good)
{
	if (d.mode != good.mode) {
		obs_data_set_string(settings, kPropDisplayMode, good.mode.c_str());
	}
	if (d.layout != good.layout) {
		obs_data_set_string(settings, kPropCustomLayout,
				    good.layout.c_str());
	}
	if (d.style != good.style) {
		obs_data_set_string(settings, kPropCustomStyle,
				    good.style.c_str());
	}
	if (d.color != good.color) {
		obs_data_set_string(settings, kPropCustomColor,
				    good.color.c_str());
	}
	if (d.scale != good.scale) {
		obs_data_set_int(settings, kPropScalePercent, good.scale);
	}
}

// ---------------------------------------------------------------------------
// Custom layout: edit mode (callers hold settings_mutex unless noted)
// ---------------------------------------------------------------------------

// The draft layout when it is exactly what the source shows now (only then
// can its parts be picked by clicking). Null otherwise.
const cl::Layout *editable_layout(InputOverlaySource *ctx, const CustomDraft &d)
{
	if (!is_custom(d) || d.layout.empty()) {
		return nullptr;
	}
	const CustomApplied &a = ctx->custom_applied;
	if (!a.valid || a.layout != d.layout || a.scale != d.scale) {
		return nullptr;
	}
	const cl::ParseResult &parsed = parse_draft_layout(ctx, d.layout);
	return parsed.ok ? &parsed.layout : nullptr;
}

// Copies the edit session into what video_render reads.
void publish_edit_render(InputOverlaySource *ctx)
{
	const EditSession &e = ctx->edit;
	EditRenderState r;
	r.active = e.active;
	r.selected = e.active ? e.selected : -1;
	if (e.active && e.drag.active()) {
		r.drag_index = e.drag.index();
		r.drag_x = static_cast<float>(
			cl::shown_position(e.drag.x(), e.scale));
		r.drag_y = static_cast<float>(
			cl::shown_position(e.drag.y(), e.scale));
	}
	std::lock_guard<std::mutex> lock(ctx->render_mutex);
	ctx->render_edit = r;
}

// Turns the edit session on for the shown `layout`, or off (null). Off
// drops the drag, the guides and the badge texture: nothing of the edit
// mode keeps running afterwards (requirement N02).
void set_edit_runtime(InputOverlaySource *ctx, const cl::Layout *layout,
		      int selected, uint32_t scale)
{
	EditSession &e = ctx->edit;
	const bool on = layout != nullptr;
	const bool was_on = e.active;
	if (on) {
		e.rects = cl::edit_rects(*layout);
		e.ids.clear();
		for (const auto &el : layout->elements) {
			e.ids.push_back(el.id);
		}
		e.canvas_w = layout->width;
		e.canvas_h = layout->height;
		e.scale = scale;
		e.selected = selected;
		if (e.drag.active() &&
		    static_cast<size_t>(e.drag.index()) >= e.rects.size()) {
			e.drag.cancel();
		}
	} else {
		e.drag.cancel();
		std::vector<cl::EditRect>().swap(e.rects);
		std::vector<std::string>().swap(e.ids);
		e.selected = -1;
	}
	e.active = on;
	ctx->edit_active = on;
	publish_edit_render(ctx);

	if (on == was_on) {
		return;
	}
	// The "editing" badge is made here (UI thread), never in video_render.
	std::shared_ptr<CustomGpuImage> badge;
	if (on) {
		badge = make_text_image(T("CustomLayout.Edit.Badge"),
					kEditBadgePx, 0x1a, 0x1a, 0x1a, 0xff);
	}
	std::shared_ptr<CustomGpuImage> old;
	{
		std::lock_guard<std::mutex> lock(ctx->render_mutex);
		old = std::move(ctx->edit_badge);
		ctx->edit_badge = std::move(badge);
	}
	old.reset(); // outside render_mutex (enters the graphics context)
	blog(LOG_INFO, "[overlay-for-gamer] custom layout: edit mode %s",
	     on ? "on" : "off");
}

// Writes the neutral edit values (create(): every key gets a value).
void write_neutral_edit_keys(obs_data_t *settings)
{
	obs_data_set_bool(settings, kPropEditMode, false);
	obs_data_set_string(settings, kPropEditSelected, "");
	obs_data_set_int(settings, kPropEditX, 0);
	obs_data_set_int(settings, kPropEditY, 0);
}

// Puts the edit keys back to the neutral values, writing only what differs.
void reset_edit_keys(obs_data_t *settings)
{
	if (obs_data_get_bool(settings, kPropEditMode)) {
		obs_data_set_bool(settings, kPropEditMode, false);
	}
	if (!get_string(settings, kPropEditSelected).empty()) {
		obs_data_set_string(settings, kPropEditSelected, "");
	}
	if (obs_data_get_int(settings, kPropEditX) != 0) {
		obs_data_set_int(settings, kPropEditX, 0);
	}
	if (obs_data_get_int(settings, kPropEditY) != 0) {
		obs_data_set_int(settings, kPropEditY, 0);
	}
}

bool edit_keys_neutral(obs_data_t *settings)
{
	return !obs_data_get_bool(settings, kPropEditMode) &&
	       get_string(settings, kPropEditSelected).empty() &&
	       obs_data_get_int(settings, kPropEditX) == 0 &&
	       obs_data_get_int(settings, kPropEditY) == 0;
}

// Makes the edit keys and the edit session match the draft: edit mode only
// with a shown custom layout while the properties window is open, the
// selection only with an existing part, X/Y = the selected part's position.
// Writes settings only where they differ (UI thread).
void sync_edit_state(InputOverlaySource *ctx, obs_data_t *settings)
{
	const CustomDraft d = read_draft(settings);
	const cl::Layout *layout = editable_layout(ctx, d);
	bool flag = obs_data_get_bool(settings, kPropEditMode);
	if (flag && !layout) {
		obs_data_set_bool(settings, kPropEditMode, false);
		flag = false;
	}
	const bool on = cl::edit_mode_allowed(flag, ctx->props_open.load() > 0,
					      is_custom(d), layout != nullptr);
	if (!on) {
		reset_edit_keys(settings);
		set_edit_runtime(ctx, nullptr, -1,
				 static_cast<uint32_t>(d.scale));
		return;
	}
	const int idx = cl::find_element(
		*layout, get_string(settings, kPropEditSelected));
	std::string sel;
	long long x = 0;
	long long y = 0;
	if (idx >= 0) {
		const cl::LayoutElement &el =
			layout->elements[static_cast<size_t>(idx)];
		sel = el.id;
		x = el.x;
		y = el.y;
	}
	if (get_string(settings, kPropEditSelected) != sel) {
		obs_data_set_string(settings, kPropEditSelected, sel.c_str());
	}
	if (obs_data_get_int(settings, kPropEditX) != x) {
		obs_data_set_int(settings, kPropEditX, x);
	}
	if (obs_data_get_int(settings, kPropEditY) != y) {
		obs_data_set_int(settings, kPropEditY, y);
	}
	set_edit_runtime(ctx, layout, idx, static_cast<uint32_t>(d.scale));
}

// Moves part `index` of the draft to (x, y) (logical, clamped). Only the
// position changes; the textures are reused (prepare_custom_render shares
// every image of the same look and size). On failure the draft and the
// display stay as they were and the message says why.
bool move_in_draft(InputOverlaySource *ctx, obs_data_t *settings, int index,
		   uint32_t x, uint32_t y)
{
	CustomDraft d = read_draft(settings);
	if (d.layout.empty() || index < 0) {
		return false;
	}
	cl::Layout moved;
	{
		const cl::ParseResult &parsed = parse_draft_layout(ctx, d.layout);
		if (!parsed.ok ||
		    static_cast<size_t>(index) >= parsed.layout.elements.size()) {
			return false;
		}
		moved = parsed.layout; // copy: the cache changes below
	}
	cl::move_element(moved, static_cast<size_t>(index), x, y);
	const cl::WriteResult out = cl::write_layout(moved);
	if (!out.ok) {
		ctx->custom_message = {
			layout_error_text(out.error, std::string()), true};
		return false;
	}
	if (out.bytes == d.layout) {
		return true; // already there
	}
	d.layout = out.bytes;
	std::string err;
	if (!ensure_custom_render(ctx, d, err)) {
		ctx->custom_message = {err, true};
		return false;
	}
	obs_data_set_string(settings, kPropCustomLayout, d.layout.c_str());
	ctx->seen_draft = read_draft(settings);
	ctx->custom_restore_failed = false;
	return true;
}

// The X / Y fields of the properties: move the selected part. Returns true
// when the dialog must show other values than the user typed.
bool handle_numeric_move(InputOverlaySource *ctx, obs_data_t *settings)
{
	if (!ctx->edit.active) {
		return false;
	}
	const CustomDraft d = read_draft(settings);
	const cl::Layout *layout = editable_layout(ctx, d);
	if (!layout) {
		return false;
	}
	const int idx = cl::find_element(
		*layout, get_string(settings, kPropEditSelected));
	if (idx < 0) {
		return false;
	}
	const cl::LayoutElement &el = layout->elements[static_cast<size_t>(idx)];
	const long long want_x = obs_data_get_int(settings, kPropEditX);
	const long long want_y = obs_data_get_int(settings, kPropEditY);
	const uint32_t nx = cl::clamp_position(want_x, el.width, layout->width);
	const uint32_t ny =
		cl::clamp_position(want_y, el.height, layout->height);
	const bool clamped = nx != want_x || ny != want_y;
	if (nx == el.x && ny == el.y) {
		return clamped;
	}
	return !move_in_draft(ctx, settings, idx, nx, ny) || clamped;
}

// Ends the drag (if any) at its last valid position and puts that position
// into the draft. Returns true when the properties window should be
// refreshed (the position changed).
bool finish_drag_locked(InputOverlaySource *ctx)
{
	const cl::DragTracker::Result r = ctx->edit.drag.end();
	if (!r.ended) {
		return false;
	}
	if (r.moved && ctx->edit.active) {
		obs_data_t *s = obs_source_get_settings(ctx->source);
		move_in_draft(ctx, s, r.index, r.x, r.y);
		sync_edit_state(ctx, s);
		obs_data_release(s);
	} else {
		publish_edit_render(ctx);
	}
	return r.moved;
}

// --- Interact window (UI thread). Do nothing unless edit mode is on. ----
// obs_source_update_properties() reloads the open properties window at
// once on this thread (it calls get_properties and the modified callbacks),
// so it is always called without settings_mutex held.

void finish_drag(InputOverlaySource *ctx)
{
	bool refresh = false;
	{
		std::lock_guard<std::mutex> lock(ctx->settings_mutex);
		refresh = finish_drag_locked(ctx);
	}
	if (refresh) {
		obs_source_update_properties(ctx->source);
	}
}

void edit_mouse_down(InputOverlaySource *ctx, int64_t x, int64_t y)
{
	{
		std::lock_guard<std::mutex> lock(ctx->settings_mutex);
		if (!ctx->edit.active) {
			return;
		}
		// A release that never arrived: end that drag first.
		finish_drag_locked(ctx);
		if (!ctx->edit.active) {
			return;
		}
		EditSession &e = ctx->edit;
		// Front-most part under the pointer (later parts are on top).
		const int hit = cl::hit_test_shown(e.rects, e.scale, x, y);
		obs_data_t *s = obs_source_get_settings(ctx->source);
		const std::string id =
			hit >= 0 ? e.ids[static_cast<size_t>(hit)] : std::string();
		if (get_string(s, kPropEditSelected) != id) {
			obs_data_set_string(s, kPropEditSelected, id.c_str());
		}
		if (hit >= 0) {
			e.drag.begin(hit, e.rects[static_cast<size_t>(hit)],
				     cl::to_logical(x, e.scale),
				     cl::to_logical(y, e.scale));
		}
		sync_edit_state(ctx, s); // X/Y fields, selection frame
		obs_data_release(s);
	}
	obs_source_update_properties(ctx->source);
}

void edit_mouse_move(InputOverlaySource *ctx, const struct obs_mouse_event *event,
		     bool mouse_leave)
{
	bool release = false;
	{
		std::lock_guard<std::mutex> lock(ctx->settings_mutex);
		EditSession &e = ctx->edit;
		if (!e.active || !e.drag.active()) {
			return;
		}
		const bool left_held =
			(event->modifiers & INTERACT_MOUSE_LEFT) != 0;
		switch (cl::classify_pointer_move(left_held, mouse_leave,
						  event->x, event->y)) {
		case cl::PointerMove::Ignore:
			return;
		case cl::PointerMove::Release:
			release = true;
			break;
		case cl::PointerMove::Drag:
			// Coordinates only: no settings, no textures (N01).
			if (e.drag.move(cl::to_logical(event->x, e.scale),
					cl::to_logical(event->y, e.scale),
					e.canvas_w, e.canvas_h)) {
				publish_edit_render(ctx);
			}
			break;
		}
	}
	if (release) {
		finish_drag(ctx);
	}
}

void input_overlay_mouse_click(void *data, const struct obs_mouse_event *event,
			       int32_t type, bool mouse_up, uint32_t)
{
	auto *ctx = static_cast<InputOverlaySource *>(data);
	if (!ctx || !event || type != MOUSE_LEFT || !ctx->edit_active.load()) {
		return;
	}
	if (mouse_up) {
		finish_drag(ctx);
	} else {
		edit_mouse_down(ctx, event->x, event->y);
	}
}

void input_overlay_mouse_move(void *data, const struct obs_mouse_event *event,
			      bool mouse_leave)
{
	auto *ctx = static_cast<InputOverlaySource *>(data);
	if (!ctx || !event || !ctx->edit_active.load()) {
		return;
	}
	edit_mouse_move(ctx, event, mouse_leave);
}

// Focus loss (also when the Interact window is closed; OBS sends nothing
// else then): the drag stops at the last valid position.
void input_overlay_focus(void *data, bool focus)
{
	auto *ctx = static_cast<InputOverlaySource *>(data);
	if (!ctx || focus || !ctx->edit_active.load()) {
		return;
	}
	finish_drag(ctx);
}

// A checked file (template or .ofg.json) becomes the draft layout, but only
// when it can be drawn. Called on the UI thread.
void load_layout_bytes(InputOverlaySource *ctx, obs_data_t *settings,
		       const std::string &bytes)
{
	const cl::ParseResult parsed = cl::parse_layout(bytes);
	if (!parsed.ok) {
		ctx->custom_message = {layout_error_text(parsed.error, bytes),
				       true};
		blog(LOG_INFO,
		     "[overlay-for-gamer] custom layout: file rejected (%s)",
		     cl::error_code_name(parsed.error.code));
		return;
	}
	// The layout is kept in format 1; the look of a format-2 file goes to
	// the style and colour of the draft instead.
	cl::Layout layout = parsed.layout;
	const bool has_look = layout.format_version == cl::kFormatVersionWithLook;
	const std::string file_style = layout.style;
	const std::string file_color = layout.color;
	layout.format_version = cl::kFormatVersion;
	layout.style.clear();
	layout.color.clear();
	const cl::WriteResult canonical = cl::write_layout(layout);
	if (!canonical.ok) {
		ctx->custom_message = {
			layout_error_text(canonical.error, std::string()), true};
		return;
	}
	CustomDraft d = read_draft(settings);
	d.layout = canonical.bytes;
	bool look_missing = false;
	if (has_look) {
		// A style or colour this plugin does not have is not an error:
		// the current look (or the style's default colour) is kept.
		const auto themes = custom_themes();
		if (themes && themes->find_style(file_style)) {
			d.style = file_style;
			d.color = themes->resolve_color(file_style, file_color);
			look_missing = d.color != file_color;
		} else {
			look_missing = true;
		}
	}
	std::string err;
	if (!ensure_custom_render(ctx, d, err)) {
		ctx->custom_message = {err, true};
		return;
	}
	obs_data_set_string(settings, kPropCustomLayout, d.layout.c_str());
	obs_data_set_string(settings, kPropCustomStyle, d.style.c_str());
	obs_data_set_string(settings, kPropCustomColor, d.color.c_str());
	ctx->custom_restore_failed = false;
	std::string loaded =
		fill(T("CustomLayout.Loaded"),
		     {{"name", cl::quote_file_text(parsed.layout.name)}});
	if (look_missing) {
		loaded += "\n" + fill(T("CustomLayout.LookMissing"),
				      {{"style", cl::quote_file_text(file_style)},
				       {"color", cl::quote_file_text(file_color)}});
	}
	ctx->custom_message = {loaded, false};
	refresh_custom_gamepad(ctx, d);
	blog(LOG_INFO,
	     "[overlay-for-gamer] custom layout: loaded into the draft (%zu elements)",
	     parsed.layout.elements.size());
}

void import_layout_file(InputOverlaySource *ctx, obs_data_t *settings,
			const std::string &path)
{
	std::string bytes;
	switch (read_file_limited(path, cl::kMaxFileBytes, bytes)) {
	case FileReadStatus::Ok:
		load_layout_bytes(ctx, settings, bytes);
		break;
	case FileReadStatus::TooLarge:
		ctx->custom_message = {
			layout_error_text(cl::ErrorCode::FileTooLarge), true};
		break;
	case FileReadStatus::Failed:
		ctx->custom_message = {
			layout_error_text(cl::ErrorCode::IoReadFailed), true};
		break;
	}
}

void load_template(InputOverlaySource *ctx, obs_data_t *settings,
		   const std::string &id)
{
	for (const auto &t : custom_templates()) {
		if (t.id != id) {
			continue;
		}
		std::string bytes;
		const std::string path = custom_template_path(t);
		if (path.empty() ||
		    read_file_limited(path, cl::kMaxFileBytes, bytes) !=
			    FileReadStatus::Ok) {
			ctx->custom_message = {
				T("CustomLayout.Error.DataMissing"), true};
			return;
		}
		load_layout_bytes(ctx, settings, bytes);
		return;
	}
	ctx->custom_message = {T("CustomLayout.Error.DataMissing"), true};
}

// "名前を付けて書き出す": only the committed layout, only when there is no
// unconfirmed change (requirements 3.2). Written to a temporary file in the
// same folder first; the existing file is replaced only after that worked.
void export_committed_layout(InputOverlaySource *ctx, obs_data_t *settings,
			     const std::string &path)
{
	const CustomDraft d = read_draft(settings);
	const CustomDraft c = read_committed(settings);
	if (obs_data_get_bool(settings, kPropEditMode)) {
		ctx->custom_message = {T("CustomLayout.Export.Disabled.Editing"),
				       true};
		return;
	}
	if (d != c) {
		ctx->custom_message = {T("CustomLayout.Export.Disabled.Dirty"),
				       true};
		return;
	}
	if (c.layout.empty()) {
		ctx->custom_message = {T("CustomLayout.Export.Disabled.NoLayout"),
				       true};
		return;
	}
	const cl::ParseResult parsed = cl::parse_layout(c.layout);
	if (!parsed.ok) {
		ctx->custom_message = {layout_error_text(parsed.error, c.layout),
				       true};
		return;
	}
	// Format 2: the file carries the look shown now (the committed style
	// and colour, as drawn).
	cl::Layout layout = parsed.layout;
	layout.format_version = cl::kFormatVersionWithLook;
	layout.style = c.style;
	layout.color = c.color;
	if (const auto themes = custom_themes()) {
		if (!themes->find_style(layout.style)) {
			layout.style = themes->default_style;
		}
		layout.color = themes->resolve_color(layout.style, layout.color);
	}
	const cl::WriteResult out = cl::write_layout(layout);
	if (!out.ok) {
		ctx->custom_message = {layout_error_text(out.error, c.layout),
				       true};
		return;
	}
	std::string target = path;
	if (file_name_of(target).find('.') == std::string::npos) {
		target += ".ofg.json";
		if (file_exists(target)) {
			ctx->custom_message = {
				fill(T("CustomLayout.Export.Exists"),
				     {{"file", file_name_of(target)}}),
				true};
			return;
		}
	}
	if (!write_file_replacing(target, out.bytes)) {
		ctx->custom_message = {
			layout_error_text(cl::ErrorCode::IoWriteFailed), true};
		blog(LOG_WARNING,
		     "[overlay-for-gamer] custom layout: export failed (the existing file was not changed)");
		return;
	}
	ctx->custom_message = {fill(T("CustomLayout.Export.Done"),
				    {{"file", file_name_of(target)}}),
			       false};
	blog(LOG_INFO, "[overlay-for-gamer] custom layout: exported (%zu bytes)",
	     out.bytes.size());
}

// ---------------------------------------------------------------------------
// Custom layout: commit (A <- B) when the properties dialog closes
// ---------------------------------------------------------------------------

void clear_dialog_paths(obs_data_t *settings)
{
	if (!get_string(settings, kPropCustomImport).empty()) {
		obs_data_set_string(settings, kPropCustomImport, "");
	}
	if (!get_string(settings, kPropCustomExport).empty()) {
		obs_data_set_string(settings, kPropCustomExport, "");
	}
}

// OK / "保存" leave the draft B in the settings, Cancel / "破棄" put A back
// before the dialog goes away; either way the draft now is the result.
// UI thread only (writes the live settings).
void commit_now(InputOverlaySource *ctx, obs_data_t *settings, const char *why)
{
	std::lock_guard<std::mutex> lock(ctx->settings_mutex);
	const CustomDraft d = read_draft(settings);
	const CustomDraft c = read_committed(settings);
	const bool changed = d != c;
	if (changed) {
		write_values(settings, d, kCommittedKeys, true);
	}
	clear_dialog_paths(settings);
	// OK and Cancel both end edit mode (requirement 3.2). A drag that is
	// still active is dropped (after Cancel the draft is A again).
	reset_edit_keys(settings);
	set_edit_runtime(ctx, nullptr, -1, static_cast<uint32_t>(d.scale));
	ctx->seen_draft = d;
	if (!ctx->custom_restore_failed) {
		ctx->custom_message = CustomMessage{};
	}
	if (is_custom(d) || is_custom(c)) {
		blog(LOG_INFO, "[overlay-for-gamer] custom layout: %s -> %s",
		     why, changed ? "draft committed" : "no change");
	}
}

InputOverlaySource *ctx_from_source(obs_source_t *source)
{
	return source ? static_cast<InputOverlaySource *>(
				obs_obj_get_data(source))
		      : nullptr;
}

struct PropsToken {
	obs_weak_source_t *weak = nullptr;
};

void on_props_destroyed(void *param)
{
	auto *tok = static_cast<PropsToken *>(param);
	run_guarded("props destroyed", [&] {
		obs_source_t *src = obs_weak_source_get_source(tok->weak);
		if (!src) {
			return;
		}
		InputOverlaySource *ctx = ctx_from_source(src);
		if (ctx && --ctx->props_open == 0) {
			obs_data_t *s = obs_source_get_settings(src);
			commit_now(ctx, s, "properties closed");
			obs_data_release(s);
		}
		obs_source_release(src);
	});
	obs_weak_source_release(tok->weak);
	delete tok;
}

// A draft without an open dialog (Redo of a properties change, or a tool
// that changes the settings): commit it on the UI thread.
void commit_task(void *param)
{
	auto *weak = static_cast<obs_weak_source_t *>(param);
	run_guarded("commit task", [&] {
		obs_source_t *src = obs_weak_source_get_source(weak);
		if (!src) {
			return;
		}
		InputOverlaySource *ctx = ctx_from_source(src);
		if (ctx) {
			ctx->commit_queued = false;
			if (ctx->props_open.load() == 0) {
				obs_data_t *s = obs_source_get_settings(src);
				commit_now(ctx, s, "settings changed without the dialog");
				obs_data_release(s);
			}
		}
		obs_source_release(src);
	});
	obs_weak_source_release(weak);
}

// ---------------------------------------------------------------------------
// Custom layout: properties that change with the state
// ---------------------------------------------------------------------------

std::string join_ids(const std::vector<std::string> &ids)
{
	std::string out;
	const std::string sep = T("CustomLayout.ListSeparator");
	for (size_t i = 0; i < ids.size() && i < kMaxListedIds; ++i) {
		if (i > 0) {
			out += sep;
		}
		out += cl::quote_file_text(ids[i]);
	}
	if (ids.size() > kMaxListedIds) {
		out += sep;
		out += fill(T("CustomLayout.More"),
			    {{"n", std::to_string(ids.size() - kMaxListedIds)}});
	}
	return out;
}

void populate_custom_color_list(obs_property_t *list,
				const std::string &style_id,
				const std::string &color_id)
{
	obs_property_list_clear(list);
	const auto themes = custom_themes();
	const CustomStyle *style = themes ? themes->find_style(style_id) : nullptr;
	const bool ja = custom_ui_is_japanese();
	bool found = false;
	if (style) {
		for (const auto &c : style->colors) {
			const std::string &name = ja ? c.name_ja : c.name_en;
			obs_property_list_add_string(
				list, name.empty() ? c.id.c_str() : name.c_str(),
				c.id.c_str());
			found = found || c.id == color_id;
		}
	}
	if (!found) {
		const size_t idx = obs_property_list_add_string(
			list, color_id.c_str(), color_id.c_str());
		obs_property_list_item_disable(list, idx, true);
	}
}

void set_visible(obs_properties_t *props, const char *name, bool visible,
		 std::string &sig)
{
	if (obs_property_t *p = obs_properties_get(props, name)) {
		obs_property_set_visible(p, visible);
	}
	sig += visible ? '1' : '0';
}

void set_text(obs_properties_t *props, const char *name,
	      const std::string &text, enum obs_text_info_type type,
	      std::string &sig)
{
	if (obs_property_t *p = obs_properties_get(props, name)) {
		obs_property_set_description(p, text.c_str());
		obs_property_text_set_info_type(p, type);
	}
	sig += text;
	sig += '\x1f';
	sig += static_cast<char>('0' + static_cast<int>(type));
}

// The edit mode part of the properties: its state (shown apart from the
// "unconfirmed changes" line), the part list (IDs) and the X / Y fields.
// Callers hold settings_mutex and have run sync_edit_state.
void refresh_edit_ui(obs_properties_t *props, InputOverlaySource *ctx,
		     obs_data_t *settings, bool custom, const CustomDraft &d,
		     std::string &sig)
{
	if (!custom) {
		return;
	}
	const cl::Layout *layout = editable_layout(ctx, d);
	const bool flag = obs_data_get_bool(settings, kPropEditMode);
	const bool active = ctx->edit.active;

	const char *state = !layout ? "CustomLayout.Edit.State.NoLayout"
			    : active ? "CustomLayout.Edit.State.On"
				     : "CustomLayout.Edit.State.Off";
	set_text(props, kPropEditState, T(state),
		 active ? OBS_TEXT_INFO_WARNING : OBS_TEXT_INFO_NORMAL, sig);
	if (obs_property_t *p = obs_properties_get(props, kPropEditMode)) {
		obs_property_set_enabled(p, layout != nullptr || flag);
	}

	// Part list: every part by ID, also those hidden behind others or too
	// small to click (requirement O03).
	if (obs_property_t *p = obs_properties_get(props, kPropEditSelected)) {
		obs_property_list_clear(p);
		obs_property_list_add_string(
			p, T("CustomLayout.Edit.Selected.None").c_str(), "");
		if (layout) {
			const std::string fmt = T("CustomLayout.Edit.Element");
			for (const auto &el : layout->elements) {
				const std::string item = fill(
					fmt, {{"id", el.id},
					      {"width", std::to_string(el.width)},
					      {"height",
					       std::to_string(el.height)}});
				obs_property_list_add_string(p, item.c_str(),
							     el.id.c_str());
				sig += el.id;
				sig += '\x1f';
			}
		}
		obs_property_set_enabled(p, active);
	}
	sig += active ? 'A' : 'a';

	const int sel = active ? ctx->edit.selected : -1;
	uint32_t max_x = 0;
	uint32_t max_y = 0;
	if (layout && sel >= 0 &&
	    static_cast<size_t>(sel) < layout->elements.size()) {
		const cl::LayoutElement &el =
			layout->elements[static_cast<size_t>(sel)];
		max_x = cl::max_position(el.width, layout->width);
		max_y = cl::max_position(el.height, layout->height);
	}
	for (const char *name : {kPropEditX, kPropEditY}) {
		if (obs_property_t *p = obs_properties_get(props, name)) {
			obs_property_set_enabled(p, sel >= 0);
			obs_property_int_set_limits(
				p, 0,
				static_cast<int>(name == kPropEditX ? max_x
								    : max_y),
				1);
		}
	}
	sig += std::to_string(sel >= 0 ? 1 : 0) + ":" + std::to_string(max_x) +
	       "," + std::to_string(max_y);
}

// Visibility and texts that depend on the draft. Returns a signature of what
// it shows (the dialog is refreshed only when it changed, so that a slider
// can still be dragged). Callers hold settings_mutex. In skin mode nothing
// of the existing properties changes.
std::string refresh_custom_ui(obs_properties_t *props, InputOverlaySource *ctx,
			      obs_data_t *settings)
{
	std::string sig;
	if (!props || !ctx || !settings) {
		return sig;
	}
	const CustomDraft d = read_draft(settings);
	const CustomDraft c = read_committed(settings);
	const bool custom = is_custom(d);
	const bool involved = custom || is_custom(c);
	const bool dirty = d != c;

	static const char *kSkinOnly[] = {kPropSkinDesign,    kPropSkinId,
					  kPropThemeId,       kPropStickDeadzone,
					  kPropMouseSensitivity, kPropReloadSkin,
					  kPropOpenSkinsFolder};
	for (const char *name : kSkinOnly) {
		set_visible(props, name, !custom, sig);
	}
	if (custom) {
		set_visible(props, kPropSkinError, false, sig);
	}

	static const char *kCustomOnly[] = {kPropCustomNotice,
					    kPropCustomLayoutInfo,
					    kPropCustomImport,
					    kPropCustomExport,
					    kPropCustomStyle,
					    kPropCustomColor,
					    kPropCustomPaidNotice,
					    kPropEditCaution,
					    kPropEditMode,
					    kPropEditState,
					    kPropEditHelp,
					    kPropEditSelected,
					    kPropEditX,
					    kPropEditY,
					    kPropEditListHelp,
					    kPropWebEditorHelp,
					    kPropWebEditorOpen};
	for (const char *name : kCustomOnly) {
		set_visible(props, name, custom, sig);
	}
	for (obs_property_t *p = obs_properties_first(props); p;
	     obs_property_next(&p)) {
		const char *name = obs_property_name(p);
		if (name && std::strncmp(name, kPropTemplatePrefix,
					 std::strlen(kPropTemplatePrefix)) == 0) {
			obs_property_set_visible(p, custom);
		}
	}

	// Layout summary and the gamepad selector.
	const cl::ParseResult *parsed =
		d.layout.empty() ? nullptr : &parse_draft_layout(ctx, d.layout);
	const bool is_pad = parsed && parsed->ok &&
			    parsed->layout.device == cl::LayoutDevice::Gamepad;
	set_visible(props, kPropGamepadId, !custom || is_pad, sig);

	if (!involved) {
		// Skin mode only: the custom texts are hidden; nothing to do.
		set_visible(props, kPropCustomState, false, sig);
		set_visible(props, kPropCustomMessage, false, sig);
		set_visible(props, kPropCustomExportHelp, false, sig);
		set_visible(props, kPropCustomSmallNotice, false, sig);
		return sig;
	}

	set_visible(props, kPropCustomState, true, sig);
	set_text(props, kPropCustomState,
		 T(dirty ? "CustomLayout.State.Dirty"
			 : "CustomLayout.State.Clean"),
		 dirty ? OBS_TEXT_INFO_WARNING : OBS_TEXT_INFO_NORMAL, sig);

	const bool show_message = custom && !ctx->custom_message.text.empty();
	set_visible(props, kPropCustomMessage, show_message, sig);
	if (show_message) {
		set_text(props, kPropCustomMessage, ctx->custom_message.text,
			 ctx->custom_message.error ? OBS_TEXT_INFO_ERROR
						   : OBS_TEXT_INFO_NORMAL,
			 sig);
	}

	std::string info;
	if (!parsed) {
		info = T("CustomLayout.Info.NoLayout");
	} else if (!parsed->ok) {
		info = T("CustomLayout.Info.Broken");
	} else {
		const cl::Layout &l = parsed->layout;
		info = fill(T("CustomLayout.Info.Layout"),
			    {{"name", cl::quote_file_text(l.name)},
			     {"device",
			      T(std::string("CustomLayout.Device.") +
				cl::device_name(l.device))},
			     {"count", std::to_string(l.elements.size())},
			     {"width", std::to_string(l.width)},
			     {"height", std::to_string(l.height)}});
	}
	set_text(props, kPropCustomLayoutInfo, info, OBS_TEXT_INFO_NORMAL, sig);

	// Hidden labels / tiny elements of what is drawn now (only when the
	// drawing belongs to this draft).
	std::string small;
	if (custom && ctx->custom_applied.valid &&
	    ctx->custom_applied.layout == d.layout &&
	    ctx->custom_applied.scale == d.scale) {
		std::shared_ptr<CustomRender> r;
		{
			std::lock_guard<std::mutex> lock(ctx->render_mutex);
			r = ctx->custom_render;
		}
		if (r && (!r->hidden_label_ids.empty() || !r->tiny_ids.empty())) {
			if (!r->hidden_label_ids.empty()) {
				small += fill(T("CustomLayout.Small.HiddenLabels"),
					      {{"ids", join_ids(r->hidden_label_ids)}});
				small += "\n";
			}
			if (!r->tiny_ids.empty()) {
				small += fill(T("CustomLayout.Small.Tiny"),
					      {{"ids", join_ids(r->tiny_ids)}});
				small += "\n";
			}
			small += T("CustomLayout.Small.Howto");
		}
	}
	set_visible(props, kPropCustomSmallNotice, !small.empty(), sig);
	if (!small.empty()) {
		set_text(props, kPropCustomSmallNotice, small,
			 OBS_TEXT_INFO_WARNING, sig);
	}

	refresh_edit_ui(props, ctx, settings, custom, d, sig);

	// Export: committed layout, edit mode off, no unconfirmed change.
	const bool editing = obs_data_get_bool(settings, kPropEditMode);
	const bool can_export =
		cl::export_allowed(editing, dirty, !c.layout.empty());
	if (obs_property_t *p = obs_properties_get(props, kPropCustomExport)) {
		obs_property_set_enabled(p, can_export);
	}
	sig += can_export ? 'E' : 'e';
	set_visible(props, kPropCustomExportHelp, custom && !can_export, sig);
	if (custom && !can_export) {
		const char *why = editing ? "CustomLayout.Export.Disabled.Editing"
				  : dirty ? "CustomLayout.Export.Disabled.Dirty"
					  : "CustomLayout.Export.Disabled.NoLayout";
		set_text(props, kPropCustomExportHelp, T(why),
			 OBS_TEXT_INFO_NORMAL, sig);
	}

	if (obs_property_t *p = obs_properties_get(props, kPropCustomColor)) {
		populate_custom_color_list(p, d.style, d.color);
	}
	sig += d.style;
	return sig;
}

// ---- Design list (0.6.0, A2) ----------------------------------------------

// The design of a skin ID; "" when there is no skin at all.
std::string design_key_of(const std::string &skin_id)
{
	return skin_id.empty() ? std::string() : skin_design_key(skin_id);
}

std::vector<SkinDesignGroup>
design_groups(const std::vector<SkinSummary> &skins)
{
	std::vector<CatalogSkin> catalog;
	catalog.reserve(skins.size());
	for (const SkinSummary &s : skins) {
		catalog.push_back(CatalogSkin{s.id, !s.is_user_skin});
	}
	return group_skins_by_design(catalog);
}

// Name of a design in the list: "スタンダード" / "その他", or the part in
// brackets of the first skin's name ("キーマウ広域（透過）" -> "透過"; in
// English "Keyboard + Mouse Compact (Liquid Glass)" -> "Liquid Glass").
std::string design_label(const std::string &key,
			 const std::vector<SkinDesignGroup> &groups,
			 const std::vector<SkinSummary> &skins,
			 const std::string &locale)
{
	if (key == kDesignStandard) {
		return T("Property.Design.Standard");
	}
	if (key == kDesignOther) {
		return T("Property.Design.Other");
	}
	for (const SkinDesignGroup &g : groups) {
		if (g.key != key || g.skin_ids.empty()) {
			continue;
		}
		if (const SkinSummary *s =
			    find_skin_by_id(skins, g.skin_ids.front())) {
			const std::string name = design_name_from_display_name(
				skin_display_name(s->id, s->name, locale));
			if (!name.empty()) {
				return name;
			}
		}
		break;
	}
	return title_case_id(key);
}

void populate_design_list_property(obs_property_t *design_prop,
				   const std::vector<SkinDesignGroup> &groups,
				   const std::vector<SkinSummary> &skins,
				   const std::string &current_design)
{
	obs_property_list_clear(design_prop);
	const std::string locale = obs_get_locale();
	bool found = false;
	for (const SkinDesignGroup &g : groups) {
		const std::string label = design_label(g.key, groups, skins, locale);
		obs_property_list_add_string(design_prop, label.c_str(),
					     g.key.c_str());
		found = found || g.key == current_design;
	}
	// The current skin is missing and its design has no skin left.
	if (!current_design.empty() && !found) {
		const std::string label =
			design_label(current_design, groups, skins, locale);
		const size_t idx = obs_property_list_add_string(
			design_prop, label.c_str(), current_design.c_str());
		obs_property_list_item_disable(design_prop, idx, true);
	}
}

// The theme to use after the skin changed by a design change: the same ID
// when the new skin has it, otherwise "default", otherwise the first one
// (what load_skin_theme() would show).
std::string theme_for_skin(const std::string &skin_dir,
			   const std::string &theme_id)
{
	const auto themes = list_skin_themes(skin_dir);
	const auto has = [&](const std::string &id) {
		return std::any_of(themes.begin(), themes.end(),
				   [&](const SkinThemeInfo &t) {
					   return t.id == id;
				   });
	};
	if (!theme_id.empty() && has(theme_id)) {
		return theme_id;
	}
	if (themes.empty() || has(kDefaultThemeId)) {
		return kDefaultThemeId;
	}
	return themes.front().id;
}

// The skin list shows the skins of the design of current_skin_id only.
void populate_skin_list_property(obs_property_t *skin_prop,
				 const std::vector<SkinSummary> &skins,
				 const std::vector<SkinDesignGroup> &groups,
				 const std::string &current_skin_id)
{
	obs_property_list_clear(skin_prop);
	const std::string locale = obs_get_locale();
	const std::string design = design_key_of(current_skin_id);
	bool found = false;
	for (const SkinDesignGroup &g : groups) {
		if (g.key != design) {
			continue;
		}
		for (const std::string &id : g.skin_ids) {
			const SkinSummary *s = find_skin_by_id(skins, id);
			if (!s) {
				continue;
			}
			const std::string label =
				skin_display_name(s->id, s->name, locale);
			obs_property_list_add_string(skin_prop, label.c_str(),
						     s->id.c_str());
			found = found || s->id == current_skin_id;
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
	// Custom mode hides the skin properties (and the skin error).
	sync_edit_state(ctx, settings);
	ctx->ui_signature = refresh_custom_ui(props, ctx, settings);
	return true;
}

// Modified callback of the design list (0.6.0, A2). OBS also calls it each
// time the dialog builds its list; then skin_design already matches skin_id
// and nothing is written (so closing the dialog with × asks nothing). Only a
// design that differs from the skin's own is a choice of the user.
bool on_design_selection_changed_impl(void *priv, obs_properties_t *props,
				      obs_property_t *, obs_data_t *settings)
{
	auto *ctx = static_cast<InputOverlaySource *>(priv);
	if (!ctx) {
		return false;
	}
	std::lock_guard<std::mutex> settings_lock(ctx->settings_mutex);

	std::string skin_id = get_string(settings, kPropSkinId);
	std::string theme_id = get_string(settings, kPropThemeId);
	if (theme_id.empty()) {
		theme_id = kDefaultThemeId;
	}
	const std::string selected = get_string(settings, kPropSkinDesign);
	const auto groups = design_groups(ctx->available_skins);

	if (selected != design_key_of(skin_id)) {
		const std::string next =
			pick_skin_for_design(groups, selected, skin_id);
		if (!next.empty()) {
			skin_id = next;
			std::string dir;
			if (const SkinSummary *s =
				    find_skin_by_id(ctx->available_skins, next)) {
				dir = s->dir_path;
			}
			theme_id = theme_for_skin(dir, theme_id);
			obs_data_set_string(settings, kPropSkinId, skin_id.c_str());
			obs_data_set_string(settings, kPropThemeId,
					    theme_id.c_str());
		}
	}

	if (obs_property_t *p = obs_properties_get(props, kPropSkinDesign)) {
		populate_design_list_property(p, groups, ctx->available_skins,
					      design_key_of(skin_id));
	}
	if (obs_property_t *p = obs_properties_get(props, kPropSkinId)) {
		populate_skin_list_property(p, ctx->available_skins, groups,
					    skin_id);
	}
	if (obs_property_t *p = obs_properties_get(props, kPropThemeId)) {
		std::string dir;
		if (const SkinSummary *s =
			    find_skin_by_id(ctx->available_skins, skin_id)) {
			dir = s->dir_path;
		}
		populate_theme_list_property(p, dir, theme_id);
	}

	update_error_property(props, ctx);
	sync_edit_state(ctx, settings);
	ctx->ui_signature = refresh_custom_ui(props, ctx, settings);
	return true;
}

// update() saw a skin_id whose design is not skin_design (a tool changed
// skin_id only): set skin_design on the UI thread (update() never writes
// the settings). Same source lifetime handling as commit_task.
void design_sync_task(void *param)
{
	auto *weak = static_cast<obs_weak_source_t *>(param);
	run_guarded("design sync task", [&] {
		obs_source_t *src = obs_weak_source_get_source(weak);
		if (!src) {
			return;
		}
		if (InputOverlaySource *ctx = ctx_from_source(src)) {
			std::lock_guard<std::mutex> lock(ctx->settings_mutex);
			obs_data_t *s = obs_source_get_settings(src);
			const std::string want =
				design_key_of(get_string(s, kPropSkinId));
			// Check again: it may have been fixed in the meantime.
			if (!want.empty() &&
			    get_string(s, kPropSkinDesign) != want) {
				obs_data_set_string(s, kPropSkinDesign,
						    want.c_str());
			}
			obs_data_release(s);
		}
		obs_source_release(src);
	});
	obs_weak_source_release(weak);
}

// Modified callback of the custom layout properties and of the shared ones
// (display mode, size, gamepad). OBS also calls it for every property each
// time the dialog builds its list, so it does work only when a value really
// differs from what is shown (stage0-report 1.1).
bool on_custom_modified_impl(void *priv, obs_properties_t *props,
			     obs_property_t *prop, obs_data_t *settings)
{
	auto *ctx = static_cast<InputOverlaySource *>(priv);
	if (!ctx) {
		return false;
	}
	std::lock_guard<std::mutex> settings_lock(ctx->settings_mutex);
	const std::string name = obs_property_name(prop);
	bool force = false;

	if (name == kPropEditMode || name == kPropEditSelected) {
		// Handled by sync_edit_state below (turn on / off, select). The
		// X / Y fields must show the newly selected part: refresh.
		force = true;
	} else if (name == kPropEditX || name == kPropEditY) {
		force = handle_numeric_move(ctx, settings);
	} else if (name == kPropCustomImport || name == kPropCustomExport) {
		const std::string path = get_string(settings, name.c_str());
		if (!path.empty()) {
			// Used once; the source never keeps the path.
			obs_data_set_string(settings, name.c_str(), "");
			if (name == kPropCustomImport) {
				import_layout_file(ctx, settings, path);
			} else {
				export_committed_layout(ctx, settings, path);
			}
			force = true;
		}
	} else {
		CustomDraft d = read_draft(settings);
		if (name == kPropCustomStyle) {
			// Keep the colour ID when the new style has it.
			if (const auto themes = custom_themes()) {
				const std::string resolved =
					themes->resolve_color(d.style, d.color);
				if (resolved != d.color) {
					obs_data_set_string(settings,
							    kPropCustomColor,
							    resolved.c_str());
					d.color = resolved;
				}
			}
		}
		if (is_custom(d)) {
			const bool changed = !same_look(d, ctx->seen_draft);
			std::string err;
			if (ensure_custom_render(ctx, d, err)) {
				if (changed) {
					ctx->custom_message = CustomMessage{};
				}
				ctx->custom_restore_failed = false;
			} else {
				ctx->custom_message = {err, true};
				if (changed) {
					// Keep the draft from before this change.
					revert_draft(settings, d, ctx->seen_draft);
					force = true;
				}
			}
			refresh_custom_gamepad(ctx, read_draft(settings));
		}
		force = force || name == kPropDisplayMode ||
			name == kPropCustomStyle;
	}

	ctx->seen_draft = read_draft(settings);
	sync_edit_state(ctx, settings);
	const std::string sig = refresh_custom_ui(props, ctx, settings);
	const bool ui_changed = sig != ctx->ui_signature;
	ctx->ui_signature = sig;
	return force || ui_changed;
}

bool on_template_clicked_impl(obs_properties_t *props, obs_property_t *prop,
			      void *priv)
{
	auto *ctx = static_cast<InputOverlaySource *>(priv);
	if (!ctx) {
		return false;
	}
	std::lock_guard<std::mutex> settings_lock(ctx->settings_mutex);
	const std::string name = obs_property_name(prop);
	const std::string id = name.substr(std::strlen(kPropTemplatePrefix));
	obs_data_t *settings = obs_source_get_settings(ctx->source);
	load_template(ctx, settings, id);
	ctx->seen_draft = read_draft(settings);
	sync_edit_state(ctx, settings);
	ctx->ui_signature = refresh_custom_ui(props, ctx, settings);
	obs_data_release(settings);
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

	clear_skin_scan_cache();
	reload_skin_for_source(ctx, true);

	const auto groups = design_groups(ctx->available_skins);
	if (obs_property_t *design_prop =
		    obs_properties_get(props, kPropSkinDesign)) {
		populate_design_list_property(design_prop, groups,
					      ctx->available_skins,
					      design_key_of(ctx->skin_id));
	}
	if (obs_property_t *skin_prop = obs_properties_get(props, kPropSkinId)) {
		populate_skin_list_property(skin_prop, ctx->available_skins,
					    groups, ctx->skin_id);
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

bool on_design_selection_changed(void *priv, obs_properties_t *props,
				 obs_property_t *prop, obs_data_t *settings)
{
	return run_guarded("on_design_selection_changed", false, [&] {
		return on_design_selection_changed_impl(priv, props, prop,
							settings);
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

bool on_custom_modified(void *priv, obs_properties_t *props,
			obs_property_t *prop, obs_data_t *settings)
{
	return run_guarded("on_custom_modified", false, [&] {
		return on_custom_modified_impl(priv, props, prop, settings);
	});
}

bool on_template_clicked(obs_properties_t *props, obs_property_t *prop,
			 void *priv)
{
	return run_guarded("on_template_clicked", false, [&] {
		return on_template_clicked_impl(props, prop, priv);
	});
}

obs_property_t *add_info(obs_properties_t *props, const char *name,
			 const std::string &text, enum obs_text_info_type type)
{
	obs_property_t *p = obs_properties_add_text(props, name, text.c_str(),
						    OBS_TEXT_INFO);
	obs_property_text_set_info_type(p, type);
	obs_property_text_set_info_word_wrap(p, true);
	return p;
}

// Properties of the custom display (shown only in custom mode), upper part:
// loading a file made in the web editor and its look come first; editing in
// OBS is secondary and sits below (add_custom_lower_properties).
void add_custom_upper_properties(obs_properties_t *props,
				 InputOverlaySource *ctx)
{
	const std::string filter = T("CustomLayout.FileFilter");
	obs_property_t *p = obs_properties_add_path(
		props, kPropCustomImport, T("CustomLayout.Import").c_str(),
		OBS_PATH_FILE, filter.c_str(), nullptr);
	obs_property_set_modified_callback2(p, on_custom_modified, ctx);
	add_info(props, kPropCustomMessage, "", OBS_TEXT_INFO_NORMAL);
	add_info(props, kPropCustomLayoutInfo, T("CustomLayout.Info.NoLayout"),
		 OBS_TEXT_INFO_NORMAL);
	add_info(props, kPropCustomSmallNotice, "", OBS_TEXT_INFO_WARNING);

	add_info(props, kPropWebEditorHelp, T("CustomLayout.WebEditor.Help"),
		 OBS_TEXT_INFO_NORMAL);
	p = obs_properties_add_button2(props, kPropWebEditorOpen,
				       T("CustomLayout.WebEditor.Open").c_str(),
				       nullptr, nullptr);
	obs_property_button_set_type(p, OBS_BUTTON_URL);
	obs_property_button_set_url(p, const_cast<char *>(kWebEditorUrl));

	const bool ja = custom_ui_is_japanese();
	p = obs_properties_add_list(props, kPropCustomStyle,
				    T("CustomLayout.Style").c_str(),
				    OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_STRING);
	const auto themes = custom_themes();
	if (themes) {
		for (const auto &s : themes->styles) {
			const std::string &label = ja ? s.name_ja : s.name_en;
			obs_property_list_add_string(
				p, label.empty() ? s.id.c_str() : label.c_str(),
				s.id.c_str());
		}
	} else {
		obs_property_list_add_string(p, kStyleStandard, kStyleStandard);
		obs_property_list_add_string(p, kStyleGlass, kStyleGlass);
	}
	obs_property_set_modified_callback2(p, on_custom_modified, ctx);

	p = obs_properties_add_list(props, kPropCustomColor,
				    T("CustomLayout.Color").c_str(),
				    OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_STRING);
	obs_property_set_modified_callback2(p, on_custom_modified, ctx);

	add_info(props, kPropCustomState, T("CustomLayout.State.Clean"),
		 OBS_TEXT_INFO_NORMAL);
	add_info(props, kPropCustomNotice, T("CustomLayout.Notice"),
		 OBS_TEXT_INFO_WARNING);
}

// Lower part of the custom properties: templates, export and edit mode.
void add_custom_lower_properties(obs_properties_t *props,
				 InputOverlaySource *ctx)
{
	const bool ja = custom_ui_is_japanese();
	for (const auto &t : custom_templates()) {
		const std::string name = kPropTemplatePrefix + t.id;
		const std::string label =
			fill(T("CustomLayout.Template"),
			     {{"name", ja ? t.name_ja : t.name_en}});
		obs_properties_add_button2(props, name.c_str(), label.c_str(),
					   on_template_clicked, ctx);
	}

	const std::string filter = T("CustomLayout.FileFilter");
	obs_property_t *p = obs_properties_add_path(
		props, kPropCustomExport, T("CustomLayout.Export").c_str(),
		OBS_PATH_FILE_SAVE, filter.c_str(), nullptr);
	obs_property_set_modified_callback2(p, on_custom_modified, ctx);
	add_info(props, kPropCustomExportHelp,
		 T("CustomLayout.Export.Disabled.NoLayout"),
		 OBS_TEXT_INFO_NORMAL);

	// Edit mode: the caution comes before the check box (3.3); how to end
	// it is always shown because closing the Interact window cannot be
	// detected (stage0-report 1.4).
	add_info(props, kPropEditCaution, T("CustomLayout.Edit.Caution"),
		 OBS_TEXT_INFO_WARNING);
	p = obs_properties_add_bool(props, kPropEditMode,
				    T("CustomLayout.Edit.Mode").c_str());
	obs_property_set_modified_callback2(p, on_custom_modified, ctx);
	// Edit mode state, shown apart from the unconfirmed changes (3.2).
	add_info(props, kPropEditState, T("CustomLayout.Edit.State.Off"),
		 OBS_TEXT_INFO_NORMAL);
	add_info(props, kPropEditHelp, T("CustomLayout.Edit.Help"),
		 OBS_TEXT_INFO_NORMAL);
	p = obs_properties_add_list(props, kPropEditSelected,
				    T("CustomLayout.Edit.Selected").c_str(),
				    OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(
		p, T("CustomLayout.Edit.Selected.None").c_str(), "");
	obs_property_set_modified_callback2(p, on_custom_modified, ctx);
	p = obs_properties_add_int(props, kPropEditX,
				   T("CustomLayout.Edit.X").c_str(), 0,
				   static_cast<int>(cl::kMaxCoordinate), 1);
	obs_property_set_modified_callback2(p, on_custom_modified, ctx);
	p = obs_properties_add_int(props, kPropEditY,
				   T("CustomLayout.Edit.Y").c_str(), 0,
				   static_cast<int>(cl::kMaxCoordinate), 1);
	obs_property_set_modified_callback2(p, on_custom_modified, ctx);
	add_info(props, kPropEditListHelp, T("CustomLayout.Edit.ListHelp"),
		 OBS_TEXT_INFO_NORMAL);

	add_info(props, kPropCustomPaidNotice, T("CustomLayout.PaidNotice"),
		 OBS_TEXT_INFO_NORMAL);
}

const char *input_overlay_get_name(void *)
{
	return obs_module_text("Source.InputOverlay");
}

std::vector<std::string> skin_ids(const std::vector<SkinSummary> &skins)
{
	std::vector<std::string> ids;
	ids.reserve(skins.size());
	for (const SkinSummary &s : skins) {
		ids.push_back(s.id);
	}
	return ids;
}

void input_overlay_get_defaults(obs_data_t *settings)
{
	// 0.6.0 (A1): a new source starts with "ow-wasd" when it is installed
	// (discover_skins() lists in ID order, so the fallback is the old one).
	const std::string default_skin =
		preferred_default_skin_id(skin_ids(discover_skins(
			overlay_skin_types())));
	obs_data_set_default_string(settings, kPropSkinId,
				    default_skin.c_str());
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

	// Custom layout (draft and committed copies). Existing scenes have
	// none of these keys and stay in skin mode.
	for (const DraftKeys *keys : {&kDraftKeys, &kCommittedKeys}) {
		obs_data_set_default_string(settings, keys->mode, kModeSkin);
		obs_data_set_default_string(settings, keys->layout, "");
		obs_data_set_default_string(settings, keys->style,
					    kStyleStandard);
		obs_data_set_default_string(settings, keys->color,
					    kColorDefault);
	}
	obs_data_set_default_int(settings, kPropCommittedScale,
				 kDefaultScalePercent);
	obs_data_set_default_string(settings, kPropCommittedGamepad,
				    kGamepadIdAuto);
	obs_data_set_default_string(settings, kPropCustomImport, "");
	obs_data_set_default_string(settings, kPropCustomExport, "");
	obs_data_set_default_bool(settings, kPropEditMode, false);
	obs_data_set_default_string(settings, kPropEditSelected, "");
	obs_data_set_default_int(settings, kPropEditX, 0);
	obs_data_set_default_int(settings, kPropEditY, 0);
}

// True when at least one key of settings has a stored (user) value.
bool has_any_user_value(obs_data_t *settings)
{
	for (obs_data_item_t *item = obs_data_first(settings); item;
	     obs_data_item_next(&item)) {
		if (obs_data_item_has_user_value(item)) {
			obs_data_item_release(&item);
			return true;
		}
	}
	return false;
}

// create(), before restore_committed() (0.6.0, A1): skin_id is always
// stored as a user value, so that a source made with 0.6.0 is never taken
// for an old one. OBS does not save values equal to the default, so a
// source saved by 0.5.0 or earlier without choosing a skin has no skin_id;
// it keeps the skin it showed then (the first one in ID order).
void ensure_skin_id_saved(obs_data_t *settings)
{
	if (obs_data_has_user_value(settings, kPropSkinId)) {
		return;
	}
	const bool old_source = has_any_user_value(settings);
	const auto skins = discover_skins(overlay_skin_types());
	if (skins.empty()) {
		return;
	}
	if (old_source) {
		const std::string &id = skins.front().id;
		obs_data_set_string(settings, kPropSkinId, id.c_str());
		blog(LOG_INFO,
		     "[overlay-for-gamer] skin kept from the previous version: %s",
		     id.c_str());
	} else {
		const std::string id =
			preferred_default_skin_id(skin_ids(skins));
		obs_data_set_string(settings, kPropSkinId, id.c_str());
	}
}

// create(): only the committed values survive a reload, restart, duplicate
// or scene collection switch; a stored draft is thrown away. Every key is
// written explicitly so that it is part of the copy OBS takes when the
// dialog opens ("破棄" does not remove keys that copy lacks).
void restore_committed(InputOverlaySource *ctx, obs_data_t *settings)
{
	const CustomDraft draft = read_draft(settings);
	// Scenes from before the custom layout have no committed copy yet:
	// what they have now is committed.
	CustomDraft committed = obs_data_has_user_value(settings,
							kPropCommittedMode)
					? read_committed(settings)
					: draft;
	const bool involved = is_custom(committed) || is_custom(draft);
	CustomDraft next = committed;
	if (!involved) {
		// Skin mode stays exactly as before: size and gamepad are
		// used as stored.
		next.scale = draft.scale;
		next.gamepad = draft.gamepad;
		committed.scale = draft.scale;
		committed.gamepad = draft.gamepad;
	}
	write_values(settings, committed, kCommittedKeys, true);
	write_values(settings, next, kDraftKeys, involved);
	obs_data_set_string(settings, kPropCustomImport, "");
	obs_data_set_string(settings, kPropCustomExport, "");
	// Edit mode, selection and X/Y are never carried over (O05, 3.2).
	const bool stale_edit = !edit_keys_neutral(settings);
	write_neutral_edit_keys(settings);
	if (stale_edit) {
		blog(LOG_INFO,
		     "[overlay-for-gamer] custom layout: edit mode from the last session was turned off");
	}
	ctx->seen_draft = read_draft(settings);
	if (next != draft) {
		blog(LOG_INFO,
		     "[overlay-for-gamer] custom layout: unconfirmed changes from the last session were discarded");
	}
}

obs_properties_t *input_overlay_get_properties(void *data)
{
	auto *ctx = static_cast<InputOverlaySource *>(data);
	std::unique_lock<std::mutex> settings_lock;
	if (ctx) {
		settings_lock = std::unique_lock<std::mutex>(ctx->settings_mutex);
	}

	obs_properties_t *props = obs_properties_create();

	// Know when the properties dialog closes: the props object is destroyed
	// then (stage0-report 1.3). Its draft is committed at that moment.
	if (ctx) {
		auto *tok = new PropsToken();
		tok->weak = obs_source_get_weak_source(ctx->source);
		obs_properties_set_param(props, tok, on_props_destroyed);
		++ctx->props_open;
	}

	// Display mode: existing skin (default) or custom layout.
	obs_property_t *mode_prop = obs_properties_add_list(
		props, kPropDisplayMode, obs_module_text("Property.DisplayMode"),
		OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(mode_prop,
				     obs_module_text("Property.DisplayMode.Skin"),
				     kModeSkin);
	obs_property_list_add_string(
		mode_prop, obs_module_text("Property.DisplayMode.Custom"),
		kModeCustom);
	obs_property_set_modified_callback2(mode_prop, on_custom_modified, ctx);

	add_custom_upper_properties(props, ctx);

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

	// Design selector (0.6.0, A2), then the skins of that design.
	const auto groups = design_groups(skins);
	obs_property_t *design_prop = obs_properties_add_list(
		props, kPropSkinDesign, obs_module_text("Property.Design"),
		OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	populate_design_list_property(design_prop, groups, skins,
				      design_key_of(current_skin));
	obs_property_set_modified_callback2(design_prop,
					    on_design_selection_changed, ctx);

	// Skin selector.
	obs_property_t *skin_prop = obs_properties_add_list(
		props, kPropSkinId, obs_module_text("Property.Skin"),
		OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	populate_skin_list_property(skin_prop, skins, groups, current_skin);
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

	// Scale (%) slider. In custom mode a change is checked (memory) and
	// drawn before it is kept; in skin mode the callback does nothing.
	obs_property_t *scale_prop = obs_properties_add_int_slider(
		props, kPropScalePercent,
		obs_module_text("Property.ScalePercent"), kMinScalePercent,
		kMaxScalePercent, 1);
	obs_property_set_modified_callback2(scale_prop, on_custom_modified, ctx);

	// Gamepad selector.
	obs_property_t *gamepad_prop = obs_properties_add_list(
		props, kPropGamepadId, obs_module_text("Property.Gamepad"),
		OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_set_modified_callback2(gamepad_prop, on_custom_modified,
					    ctx);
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

	// Custom mode only (hidden in skin mode, so the skin-mode order is
	// unchanged).
	add_custom_lower_properties(props, ctx);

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

	if (ctx) {
		obs_data_t *settings = obs_source_get_settings(ctx->source);
		ctx->seen_draft = read_draft(settings);
		ctx->ui_signature = refresh_custom_ui(props, ctx, settings);
		obs_data_release(settings);
	} else {
		// No source (list of default properties): skin mode.
		for (const char *name :
		     {kPropCustomNotice, kPropCustomState, kPropCustomMessage,
		      kPropCustomLayoutInfo, kPropCustomImport, kPropCustomExport,
		      kPropCustomExportHelp, kPropCustomStyle, kPropCustomColor,
		      kPropCustomSmallNotice, kPropCustomPaidNotice,
		      kPropEditCaution, kPropEditMode, kPropEditState,
		      kPropEditHelp, kPropEditSelected, kPropEditX, kPropEditY,
		      kPropEditListHelp, kPropWebEditorHelp,
		      kPropWebEditorOpen}) {
			if (obs_property_t *p = obs_properties_get(props, name)) {
				obs_property_set_visible(p, false);
			}
		}
		for (obs_property_t *p = obs_properties_first(props); p;
		     obs_property_next(&p)) {
			const char *name = obs_property_name(p);
			if (name &&
			    std::strncmp(name, kPropTemplatePrefix,
					 std::strlen(kPropTemplatePrefix)) == 0) {
				obs_property_set_visible(p, false);
			}
		}
	}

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

	const OverlayDisplayMode new_mode =
		get_string(settings, kPropDisplayMode) == kModeCustom
			? OverlayDisplayMode::Custom
			: OverlayDisplayMode::Skin;
	const bool mode_changed = new_mode != ctx->display_mode;
	ctx->display_mode = new_mode;

	// Skin mode: exactly the old rule (plus a reload when coming back
	// from custom mode).
	const bool skin_changed =
		new_mode == OverlayDisplayMode::Skin &&
		(mode_changed || (new_skin_id != ctx->skin_id) ||
		 (new_theme_id != ctx->theme_id) ||
		 (new_scale != ctx->scale_percent) ||
		 (!ctx->loaded_skin && ctx->last_error.empty()));

	// 0.6.0 (A2): skin_id changed without skin_design (e.g. by a tool).
	// Fixed on the UI thread; update() never writes the settings.
	if (new_skin_id != ctx->skin_id && !new_skin_id.empty() &&
	    get_string(settings, kPropSkinDesign) !=
		    design_key_of(new_skin_id)) {
		obs_queue_task(OBS_TASK_UI, design_sync_task,
			       obs_source_get_weak_source(ctx->source), false);
	}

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

	if (new_mode == OverlayDisplayMode::Custom) {
		if (mode_changed) {
			// The fixed skin is not drawn in custom mode.
			std::shared_ptr<LoadedSkin> old_skin;
			{
				std::lock_guard<std::mutex> lock(
					ctx->render_mutex);
				old_skin = std::move(ctx->loaded_skin);
			}
			old_skin.reset(); // outside render_mutex
		}
		// Normally already drawn by the properties; this covers
		// Cancel, Undo / Redo, create and tools that change settings.
		const CustomDraft d = read_draft(settings);
		std::string err;
		if (ensure_custom_render(ctx, d, err)) {
			if (ctx->custom_restore_failed) {
				ctx->custom_restore_failed = false;
				ctx->custom_message = CustomMessage{};
			}
		} else {
			// Keep what is shown now and the stored data; the
			// properties show why (lower the size and try again).
			ctx->custom_restore_failed = true;
			ctx->custom_message = {err, true};
			blog(LOG_WARNING,
			     "[overlay-for-gamer] custom layout: could not prepare the display; the saved layout is kept");
		}
		refresh_custom_gamepad(ctx, d);
	} else if (mode_changed) {
		release_custom_render(ctx);
		ctx->custom_restore_failed = false;
	}
	{
		std::lock_guard<std::mutex> lock(ctx->render_mutex);
		ctx->render_mode = new_mode;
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

	// Edit mode exists only while the properties window is open.
	if (ctx->props_open.load() == 0 && ctx->edit.active) {
		set_edit_runtime(ctx, nullptr, -1, static_cast<uint32_t>(new_scale));
	}

	// Settings that differ from the committed copy, or edit mode left on,
	// while no dialog is open (Redo of a properties change): commit them
	// and end edit mode on the UI thread.
	if (ctx->props_open.load() == 0 &&
	    (read_draft(settings) != read_committed(settings) ||
	     !edit_keys_neutral(settings)) &&
	    !ctx->commit_queued.exchange(true)) {
		obs_queue_task(OBS_TASK_UI, commit_task,
			       obs_source_get_weak_source(ctx->source), false);
	}
}

void *input_overlay_create(obs_data_t *settings, obs_source_t *source)
{
	auto *ctx = new InputOverlaySource();
	ctx->source = source;
	InputManager::instance().acquire();
	run_guarded("skin_id", [&] {
		ensure_skin_id_saved(settings);
		// 0.6.0 (A2): the design list matches the skin before any
		// dialog opens (no change made by just opening it).
		const std::string design =
			design_key_of(get_string(settings, kPropSkinId));
		if (!design.empty()) {
			obs_data_set_string(settings, kPropSkinDesign,
					    design.c_str());
		}
	});
	run_guarded("restore", [&] { restore_committed(ctx, settings); });
	run_guarded("update", [&] { input_overlay_update(ctx, settings); });
	return ctx;
}

void input_overlay_destroy(void *data)
{
	auto *ctx = static_cast<InputOverlaySource *>(data);
	// The properties window holds the source, so when the source goes away
	// with edit mode still on (scene collection switch, OBS exit, or OK /
	// Cancel on the window of a source deleted from its scenes), the source
	// can already be gone when the window's property list is destroyed, and
	// then "properties closed" does not run (on_props_destroyed finds no
	// source). Close the "edit mode on" line of the log here; the edit
	// session itself goes away with ctx. A forced exit logs nothing: the
	// next create() logs "edit mode from the last session was turned off".
	if (ctx->edit_active.load()) {
		blog(LOG_INFO,
		     "[overlay-for-gamer] custom layout: edit mode off (source destroyed)");
	}
	{
		std::lock_guard<std::mutex> settings_lock(ctx->settings_mutex);
		if (ctx->debug_log) {
			InputManager::instance().remove_debug_log_ref();
			ctx->debug_log = false;
		}
		set_gamepad_use(ctx, false);
	}
	std::shared_ptr<LoadedSkin> old_skin;
	std::shared_ptr<CustomRender> old_custom;
	std::shared_ptr<CustomGpuImage> old_badge;
	{
		std::lock_guard<std::mutex> lock(ctx->render_mutex);
		old_skin = std::move(ctx->loaded_skin);
		old_custom = std::move(ctx->custom_render);
		old_badge = std::move(ctx->edit_badge);
	}
	old_skin.reset(); // outside render_mutex (see reload_skin_for_source)
	old_custom.reset();
	old_badge.reset();
	InputManager::instance().release();
	delete ctx;
}

// save(): with no dialog open there must be no draft (safety net, e.g.
// Redo just before saving).
void input_overlay_save(void *data, obs_data_t *settings)
{
	auto *ctx = static_cast<InputOverlaySource *>(data);
	if (ctx->props_open.load() == 0 &&
	    (read_draft(settings) != read_committed(settings) ||
	     !edit_keys_neutral(settings))) {
		commit_now(ctx, settings, "saved without the dialog");
	}
}

uint32_t input_overlay_get_width(void *data)
{
	auto *ctx = static_cast<InputOverlaySource *>(data);
	std::lock_guard<std::mutex> lock(ctx->render_mutex);
	if (ctx->render_mode == OverlayDisplayMode::Custom) {
		return ctx->custom_render ? ctx->custom_render->width : 0u;
	}
	return ctx->loaded_skin ? ctx->loaded_skin->width : 0u;
}

uint32_t input_overlay_get_height(void *data)
{
	auto *ctx = static_cast<InputOverlaySource *>(data);
	std::lock_guard<std::mutex> lock(ctx->render_mutex);
	if (ctx->render_mode == OverlayDisplayMode::Custom) {
		return ctx->custom_render ? ctx->custom_render->height : 0u;
	}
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

// Custom layout: every button from its prepared textures (no allocation,
// no file access, no rasterizing here). Later elements are drawn on top.
// A button lights while its input is pressed; all buttons with the same
// input light together. Wheel inputs light for 120 ms after the last notch
// of that direction.
void render_custom_layout(gs_effect_t *effect, const CustomRender *custom,
			  uint32_t gamepad, float stick_deadzone,
			  const EditRenderState &edit)
{
	if (!custom || custom->elements.empty()) {
		return;
	}
	if (!effect) {
		effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	}
	if (!effect) {
		return;
	}

	InputState snap;
	InputManager::instance().snapshot(snap);
	const auto now = InputState::Clock::now();

	gs_blend_state_push();
	gs_enable_blending(true);
	gs_blend_function(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA);

	for (size_t i = 0; i < custom->elements.size(); ++i) {
		const CustomRenderElement &e = custom->elements[i];
		// The part being dragged is drawn where the pointer put it
		// (only its position changes; same textures).
		const bool dragged = edit.active &&
				     edit.drag_index == static_cast<int>(i);
		const float x = dragged ? edit.drag_x : e.x;
		const float y = dragged ? edit.drag_y : e.y;
		if (e.is_stick) {
			if (e.stick_base) {
				draw_texture(effect, e.stick_base->texture(), x,
					     y, e.w, e.h);
			}
			StickAxis axis = snap.get_stick(e.input, gamepad);
			const float mag =
				std::sqrt(axis.x * axis.x + axis.y * axis.y);
			if (!(mag >= stick_deadzone)) {
				axis.x = 0.0f;
				axis.y = 0.0f;
			} else if (mag > 1.0f) {
				axis.x /= mag;
				axis.y /= mag;
			}
			const bool pressed = (axis.x != 0.0f || axis.y != 0.0f);
			const float bx = x + (e.w - e.ball_w) * 0.5f +
					 axis.x * e.stick_travel;
			const float by = y + (e.h - e.ball_h) * 0.5f +
					 axis.y * e.stick_travel;
			const CustomGpuImage *ball =
				pressed ? e.bg_pressed : e.bg_normal;
			if (ball) {
				draw_texture(effect, ball->texture(), bx, by,
					     e.ball_w, e.ball_h);
			}
			const CustomGpuImage *label =
				pressed ? e.label_pressed : e.label_normal;
			if (label) {
				draw_texture(effect, label->texture(),
					     bx + e.label_x, by + e.label_y,
					     static_cast<float>(label->width()),
					     static_cast<float>(
						     label->height()));
			}
			continue;
		}
		const bool pressed =
			snap.is_pressed(e.input, gamepad, kDefaultWheelFlashMs, now);
		const CustomGpuImage *bg = pressed ? e.bg_pressed : e.bg_normal;
		if (bg) {
			draw_texture(effect, bg->texture(), x, y, e.w, e.h);
		}
		const CustomGpuImage *label =
			pressed ? e.label_pressed : e.label_normal;
		if (label) {
			draw_texture(effect, label->texture(), x + e.label_x,
				     y + e.label_y,
				     static_cast<float>(label->width()),
				     static_cast<float>(label->height()));
		}
	}

	gs_blend_state_pop();
}

// ---- Edit mode guides (drawn only while edit mode is on) ----------------

struct GuideColor {
	float r, g, b, a;
};

constexpr GuideColor kGuideDark = {0.0f, 0.0f, 0.0f, 0.65f};
constexpr GuideColor kGuideLight = {1.0f, 1.0f, 1.0f, 0.85f};
constexpr GuideColor kGuideSelected = {1.0f, 0.92f, 0.10f, 1.0f};
constexpr GuideColor kGuideFrame = {1.0f, 0.55f, 0.0f, 1.0f};
constexpr GuideColor kGuideStripe = {0.0f, 0.0f, 0.0f, 0.85f};

void fill_rect(gs_effect_t *solid, gs_eparam_t *color, float x, float y,
	       float w, float h, const GuideColor &c)
{
	if (w <= 0.0f || h <= 0.0f) {
		return;
	}
	struct vec4 v;
	vec4_set(&v, c.r, c.g, c.b, c.a);
	gs_effect_set_vec4(color, &v);
	gs_matrix_push();
	gs_matrix_translate3f(x, y, 0.0f);
	gs_matrix_scale3f(w, h, 1.0f);
	while (gs_effect_loop(solid, "Solid")) {
		gs_draw_sprite(nullptr, 0, 1, 1);
	}
	gs_matrix_pop();
}

void outline_rect(gs_effect_t *solid, gs_eparam_t *color, float x, float y,
		  float w, float h, float t, const GuideColor &c)
{
	fill_rect(solid, color, x, y, w, t, c);
	fill_rect(solid, color, x, y + h - t, w, t, c);
	fill_rect(solid, color, x, y + t, t, h - 2.0f * t, c);
	fill_rect(solid, color, x + w - t, y + t, t, h - 2.0f * t, c);
}

// Frames of every part (hidden ones too), the selected part, the canvas
// frame and the "editing" badge (or a striped bar when it does not fit).
// Source pixels; no allocation, no texture is made here.
void draw_edit_guides(gs_effect_t *draw_effect, const CustomRender *custom,
		      const EditRenderState &edit, const CustomGpuImage *badge)
{
	if (!custom || !edit.active) {
		return;
	}
	gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
	if (!solid) {
		return;
	}
	gs_eparam_t *color = gs_effect_get_param_by_name(solid, "color");

	gs_blend_state_push();
	gs_enable_blending(true);
	gs_blend_function(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA);

	const auto pos_of = [&](size_t i, float &x, float &y) {
		const CustomRenderElement &e = custom->elements[i];
		const bool dragged = edit.drag_index == static_cast<int>(i);
		x = dragged ? edit.drag_x : e.x;
		y = dragged ? edit.drag_y : e.y;
	};
	for (size_t i = 0; i < custom->elements.size(); ++i) {
		const CustomRenderElement &e = custom->elements[i];
		float x = 0.0f, y = 0.0f;
		pos_of(i, x, y);
		outline_rect(solid, color, x - 1.0f, y - 1.0f, e.w + 2.0f,
			     e.h + 2.0f, 1.0f, kGuideDark);
		outline_rect(solid, color, x, y, e.w, e.h, 1.0f, kGuideLight);
	}
	if (edit.selected >= 0 &&
	    static_cast<size_t>(edit.selected) < custom->elements.size()) {
		const size_t i = static_cast<size_t>(edit.selected);
		const CustomRenderElement &e = custom->elements[i];
		float x = 0.0f, y = 0.0f;
		pos_of(i, x, y);
		outline_rect(solid, color, x - 2.0f, y - 2.0f, e.w + 4.0f,
			     e.h + 4.0f, 2.0f, kGuideSelected);
		const float hs = 3.0f; // corner marks, 6 px
		fill_rect(solid, color, x - hs, y - hs, 2 * hs, 2 * hs,
			  kGuideSelected);
		fill_rect(solid, color, x + e.w - hs, y - hs, 2 * hs, 2 * hs,
			  kGuideSelected);
		fill_rect(solid, color, x - hs, y + e.h - hs, 2 * hs, 2 * hs,
			  kGuideSelected);
		fill_rect(solid, color, x + e.w - hs, y + e.h - hs, 2 * hs,
			  2 * hs, kGuideSelected);
	}

	// "Editing" marker: orange canvas frame and a badge at the top left.
	const float cw = static_cast<float>(custom->width);
	const float ch = static_cast<float>(custom->height);
	outline_rect(solid, color, 0.0f, 0.0f, cw, ch, 2.0f, kGuideFrame);
	const float bw = badge ? static_cast<float>(badge->width()) + 8.0f : 0.0f;
	const float bh = badge ? static_cast<float>(badge->height()) + 4.0f : 0.0f;
	const bool badge_fits = badge && badge->texture() && bw + 4.0f <= cw &&
				bh + 4.0f <= ch;
	if (badge_fits) {
		fill_rect(solid, color, 2.0f, 2.0f, bw, bh, kGuideFrame);
	} else {
		const float bar_h = (std::min)(6.0f, ch);
		const float stripe_w = cw / 16.0f;
		for (int s = 0; s < 16; ++s) {
			fill_rect(solid, color, s * stripe_w, 0.0f, stripe_w,
				  bar_h, (s % 2) ? kGuideStripe : kGuideFrame);
		}
	}
	gs_blend_state_pop();

	if (badge_fits) {
		gs_effect_t *effect =
			draw_effect ? draw_effect
				    : obs_get_base_effect(OBS_EFFECT_DEFAULT);
		if (effect) {
			gs_blend_state_push();
			gs_enable_blending(true);
			gs_blend_function(GS_BLEND_SRCALPHA,
					  GS_BLEND_INVSRCALPHA);
			draw_texture(effect, badge->texture(), 6.0f, 4.0f,
				     static_cast<float>(badge->width()),
				     static_cast<float>(badge->height()));
			gs_blend_state_pop();
		}
	}
}

void input_overlay_video_render(void *data, gs_effect_t *effect)
{
	auto *ctx = static_cast<InputOverlaySource *>(data);

	std::shared_ptr<LoadedSkin> skin;
	std::shared_ptr<CustomRender> custom;
	OverlayDisplayMode mode = OverlayDisplayMode::Skin;
	uint32_t gamepad = kGamepadAuto;
	float stick_deadzone = static_cast<float>(kDefaultStickDeadzone);
	MouseMotionOutput mouse_motion{};
	EditRenderState edit;
	std::shared_ptr<CustomGpuImage> badge;
	{
		std::lock_guard<std::mutex> lock(ctx->render_mutex);
		skin = ctx->loaded_skin;
		mode = ctx->render_mode;
		if (mode == OverlayDisplayMode::Custom) {
			custom = ctx->custom_render;
			edit = ctx->render_edit;
			if (edit.active) {
				badge = ctx->edit_badge;
			}
		}
		gamepad = ctx->render_gamepad_selector;
		stick_deadzone = ctx->render_stick_deadzone;
		mouse_motion = ctx->render_mouse_motion;
	}

	if (mode == OverlayDisplayMode::Custom) {
		render_custom_layout(effect, custom.get(), gamepad,
				     stick_deadzone, edit);
		draw_edit_guides(effect, custom.get(), edit, badge.get());
		return;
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
			const bool pressed =
				(elem.press_input.kind == InputRefKind::PadStick)
					? (axis.x != 0.0f || axis.y != 0.0f)
					: snap.is_pressed(elem.press_input,
							  gamepad,
							  elem.flash_ms, now);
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
	// OBS_SOURCE_INTERACTION adds "Interact" to every input display source.
	// Only a custom layout in edit mode reacts to it; a skin source ignores
	// the mouse (stage0-report 6.7). key_click is not registered: no key
	// input is handled or recorded through this window.
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW |
			    OBS_SOURCE_INTERACTION;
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
	info.save = [](void *data, obs_data_t *settings) {
		run_guarded("save", [&] { input_overlay_save(data, settings); });
	};
	info.mouse_click = [](void *data, const struct obs_mouse_event *event,
			      int32_t type, bool mouse_up, uint32_t click_count) {
		run_guarded("mouse_click", [&] {
			input_overlay_mouse_click(data, event, type, mouse_up,
						  click_count);
		});
	};
	info.mouse_move = [](void *data, const struct obs_mouse_event *event,
			     bool mouse_leave) {
		run_guarded("mouse_move", [&] {
			input_overlay_mouse_move(data, event, mouse_leave);
		});
	};
	info.focus = [](void *data, bool focus) {
		run_guarded("focus", [&] { input_overlay_focus(data, focus); });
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
