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

#include "skin/loaded-skin.hpp"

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


} // namespace

std::shared_ptr<LoadedSkin> load_prepared_skin(const std::string &skin_dir,
					       const std::string &theme_id,
					       int scale_percent,
					       std::string &out_error)
{
	out_error.clear();

	const int clamped_scale = std::clamp(scale_percent, kMinScalePercent,
					     kMaxScalePercent);
	const float scale = static_cast<float>(clamped_scale) / 100.0f;

	SkinLayout layout;
	if (!load_skin_layout(skin_dir, layout, out_error)) {
		blog(LOG_ERROR, "[overlay-for-gamer] %s", out_error.c_str());
		return nullptr;
	}

	SkinTheme theme;
	if (!load_skin_theme(skin_dir, theme_id, theme, out_error)) {
		blog(LOG_ERROR, "[overlay-for-gamer] %s", out_error.c_str());
		return nullptr;
	}

	auto loaded = std::make_shared<LoadedSkin>();
	loaded->skin_id = layout.id;
	loaded->skin_dir = skin_dir;
	loaded->theme_id = theme.id;
	loaded->scale_percent = clamped_scale;
	loaded->width = static_cast<uint32_t>(
		std::max<long>(1L, std::lround(layout.width * scale)));
	loaded->height = static_cast<uint32_t>(
		std::max<long>(1L, std::lround(layout.height * scale)));

	// Check if any element uses a label before loading a font.
	bool needs_font = false;
	for (const auto &elem : layout.elements) {
		if (elem.label.enabled && !elem.label.text.empty()) {
			needs_font = true;
			break;
		}
	}
	if (needs_font) {
		loaded->texture_cache.init_font(skin_dir, layout.font);
	}

	loaded->elements.reserve(layout.elements.size());

	// Phase 1 (no graphics context): read files, rasterize SVGs, decode
	// PNGs and render labels into CPU pixel buffers.
	auto load_tex = [&](const std::string &rel_path, int target_w,
			    int target_h, const CachedTexture *&out_tex) -> bool {
		out_tex = nullptr;
		if (rel_path.empty()) {
			return true;
		}
		std::string abs_path;
		if (!resolve_path_in_skin(skin_dir, rel_path, abs_path,
					  out_error)) {
			blog(LOG_ERROR, "[overlay-for-gamer] %s",
			     out_error.c_str());
			return false;
		}
		std::string tex_err;
		out_tex = loaded->texture_cache.get_or_load_image(
			abs_path, target_w, target_h, theme, tex_err);
		if (!out_tex) {
			out_error = tex_err;
			blog(LOG_ERROR, "[overlay-for-gamer] %s",
			     out_error.c_str());
			return false;
		}
		return true;
	};

	for (const auto &src_elem : layout.elements) {
		PreparedElement pe;
		pe.kind = src_elem.kind;
		pe.x = static_cast<float>(src_elem.x) * scale;
		pe.y = static_cast<float>(src_elem.y) * scale;
		pe.w = static_cast<float>(src_elem.w) * scale;
		pe.h = static_cast<float>(src_elem.h) * scale;
		pe.input = resolve_input_ref(src_elem.input);
		pe.press_input = resolve_input_ref(src_elem.press_input);
		pe.flash_ms = src_elem.flash_ms;
		pe.travel = static_cast<float>(src_elem.travel) * scale;
		pe.direction = src_elem.direction;

		const int tex_w =
			std::max<int>(1, static_cast<int>(std::lround(pe.w)));
		const int tex_h =
			std::max<int>(1, static_cast<int>(std::lround(pe.h)));

		if (src_elem.kind == ElementKind::Image) {
			if (!load_tex(src_elem.src, tex_w, tex_h,
				      pe.tex_normal)) {
				return nullptr;
			}
		} else if (src_elem.kind == ElementKind::MouseMove) {
			loaded->has_mouse_move = true;
			const int tail_w = std::clamp<int>(
				static_cast<int>(
					std::lround(std::fabs(pe.travel) * 2.0f)),
				1, kMaxTextureSize);
			if (!load_tex(src_elem.normal, tex_w, tex_h,
				      pe.tex_normal) ||
			    !load_tex(src_elem.pressed, tex_w, tex_h,
				      pe.tex_pressed) ||
			    !load_tex(src_elem.tail, tail_w, tex_h,
				      pe.tex_tail)) {
				return nullptr;
			}
		} else {
			if (!load_tex(src_elem.normal, tex_w, tex_h,
				      pe.tex_normal) ||
			    !load_tex(src_elem.pressed, tex_w, tex_h,
				      pe.tex_pressed) ||
			    !load_tex(src_elem.fill, tex_w, tex_h,
				      pe.tex_fill)) {
				return nullptr;
			}
		}

		if (src_elem.label.enabled && !src_elem.label.text.empty()) {
			const int label_px = std::max<int>(
				4, static_cast<int>(std::lround(
					   src_elem.label.size * scale)));
			const std::string ctx_label =
				layout.id + " label '" + src_elem.label.text +
				"'";

			const std::string normal_color_str =
				substitute_theme_vars(src_elem.label.color,
						      theme, ctx_label);
			const ColorRGBA normal_color =
				parse_hex_color(normal_color_str, ctx_label);

			const std::string pressed_raw =
				src_elem.label.pressed_color.empty()
					? src_elem.label.color
					: src_elem.label.pressed_color;
			const std::string pressed_color_str =
				substitute_theme_vars(pressed_raw, theme,
						      ctx_label);
			const ColorRGBA pressed_color =
				parse_hex_color(pressed_color_str, ctx_label);

			pe.label_normal = loaded->texture_cache.get_or_create_label(
				src_elem.label.text, label_px, normal_color);
			pe.label_pressed =
				loaded->texture_cache.get_or_create_label(
					src_elem.label.text, label_px,
					pressed_color);
		}

		loaded->elements.push_back(std::move(pe));
	}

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
