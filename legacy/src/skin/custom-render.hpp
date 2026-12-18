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

#include "input/input-state.hpp"
#include "logic/custom-layout-budget.hpp"
#include "logic/custom-layout-errors.hpp"
#include "logic/custom-layout-format.hpp"
#include "logic/custom-layout-render.hpp"

#include <graphics/graphics.h>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// Drawing data of a custom layout (.ofg.json) in the input display source.
// Each button is an SVG built for the size it is shown at (dynamic SVG),
// normal and pressed; labels use stb_truetype. Images with the same look and
// pixel size are made once and shared, also with the display shown before
// (so changing only part of the layout reuses what it can).
//
// prepare_custom_render() does everything outside video_render: it
// estimates the memory first (logic/custom-layout-budget), then rasterizes
// on the CPU and creates the textures inside obs_enter_graphics() in
// batches. On any failure nothing of the old display is touched.

namespace ofg {

// One texture. Destroyed (inside the graphics context) when the last
// display that uses it goes away.
class CustomGpuImage {
public:
	CustomGpuImage(gs_texture_t *texture, uint32_t width, uint32_t height);
	~CustomGpuImage();
	CustomGpuImage(const CustomGpuImage &) = delete;
	CustomGpuImage &operator=(const CustomGpuImage &) = delete;

	gs_texture_t *texture() const { return texture_; }
	uint32_t width() const { return width_; }
	uint32_t height() const { return height_; }

private:
	gs_texture_t *texture_ = nullptr;
	uint32_t width_ = 0;
	uint32_t height_ = 0;
};

struct CustomRenderElement {
	// Top left corner and size in source pixels.
	float x = 0.0f;
	float y = 0.0f;
	float w = 0.0f;
	float h = 0.0f;
	bool is_stick = false;
	float ball_w = 0.0f;
	float ball_h = 0.0f;
	float stick_travel = 0.0f;
	InputRef input;
	// Owned by CustomRender::images (stable while the render lives).
	const CustomGpuImage *stick_base = nullptr;
	const CustomGpuImage *bg_normal = nullptr;
	const CustomGpuImage *bg_pressed = nullptr;
	const CustomGpuImage *label_normal = nullptr;
	const CustomGpuImage *label_pressed = nullptr;
	// Label position relative to (x, y), or relative to ball top-left when is_stick.
	float label_x = 0.0f;
	float label_y = 0.0f;
};

struct CustomRender {
	CustomRender() = default;
	~CustomRender(); // releases the textures inside the graphics context
	CustomRender(const CustomRender &) = delete;
	CustomRender &operator=(const CustomRender &) = delete;

	uint32_t width = 0; // source size in pixels
	uint32_t height = 0;
	// Back to front (later elements are drawn on top).
	std::vector<CustomRenderElement> elements;
	std::unordered_map<std::string, std::shared_ptr<CustomGpuImage>> images;

	// Elements whose label is hidden because it does not fit even at the
	// smallest font size, and elements shown smaller than 3 px (drawn as
	// plain rectangles). IDs as in the file.
	std::vector<std::string> hidden_label_ids;
	std::vector<std::string> tiny_ids;
};

struct CustomPrepareResult {
	bool ok = false;
	custom_layout::ErrorCode code = custom_layout::ErrorCode::RenderFailed;
	custom_layout::LimitKind limit_kind = custom_layout::LimitKind::None;
	uint64_t needed = 0;
	uint64_t limit = 0;
	std::shared_ptr<CustomRender> render;
};

// Must NOT be called inside obs_enter_graphics() by the caller (it enters
// the graphics context itself, only to create textures). `old_render` may
// be null; its images with the same look and size are reused. The GPU
// memory of the other sources is read from gpu-memory.hpp.
CustomPrepareResult
prepare_custom_render(const custom_layout::Layout &layout,
		      custom_layout::ButtonStyle style,
		      const custom_layout::ColorVars &vars,
		      uint32_t scale_percent, const CustomRender *old_render,
		      const custom_layout::RenderLimits &limits =
			      custom_layout::kDefaultRenderLimits);

// A one-line text image (the "editing" badge of the edit mode), made with the
// label font. Call outside video_render and outside obs_enter_graphics() (it
// enters the graphics context itself). Null when there is no font or the
// image could not be made.
std::shared_ptr<CustomGpuImage> make_text_image(std::string_view text,
						double font_px, uint8_t r,
						uint8_t g, uint8_t b, uint8_t a);

} // namespace ofg
