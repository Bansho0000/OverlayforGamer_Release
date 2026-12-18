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

#include "skin/skin-types.hpp"

#include <graphics/graphics.h>
#include <graphics/image-file.h>

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace ofg {

struct CachedTexture {
	// GPU texture. nullptr until SkinTextureCache::upload_pending() runs.
	gs_texture_t *texture = nullptr;
	uint32_t width = 0;
	uint32_t height = 0;
	bool uses_image_file = false;
	// Legacy: gs_image_file4_t (OBS 30-32; removed in OBS 33).
	gs_image_file4_t image_file{}; // decoded PNG (CPU side until upload)
	std::vector<uint8_t> pixels;     // RGBA pixels waiting for upload
};

inline gs_texture_t *texture_of(const CachedTexture *ct)
{
	return ct ? ct->texture : nullptr;
}

// Loading is split in two phases so that the render thread is not blocked:
//   1. get_or_load_image() / get_or_create_label(): file reading, SVG
//      rasterization, PNG decoding and glyph rendering. CPU only — call
//      OUTSIDE obs_enter_graphics().
//   2. upload_pending(): creates the GPU textures. Call INSIDE
//      obs_enter_graphics(); it only copies prepared pixels to the GPU.
class SkinTextureCache {
public:
	SkinTextureCache();
	~SkinTextureCache();

	SkinTextureCache(const SkinTextureCache &) = delete;
	SkinTextureCache &operator=(const SkinTextureCache &) = delete;

	// Loads font from skin_dir/font_rel_path or falls back to Windows system fonts.
	bool init_font(const std::string &skin_dir,
		       const std::string &font_rel_path);

	// Phase 1 (outside the graphics context).
	const CachedTexture *get_or_load_image(const std::string &abs_path,
					       int target_w, int target_h,
					       const SkinTheme &theme,
					       std::string &out_error);

	// Phase 1 (outside the graphics context).
	const CachedTexture *get_or_create_label(const std::string &text,
						 int pixel_size,
						 const ColorRGBA &color);

	// Phase 1 (outside the graphics context). Same as above, with an
	// outline of outline_width pixels in outline_color around the text
	// (the text coverage grown by a disc, drawn under the text). With
	// outline_width <= 0 the result is exactly the plain label above.
	const CachedTexture *get_or_create_label(const std::string &text,
						 int pixel_size,
						 const ColorRGBA &color,
						 const ColorRGBA &outline_color,
						 int outline_width);

	// Phase 2: must be called inside obs_enter_graphics() /
	// obs_leave_graphics(). Returns false if an image texture could not be
	// created (labels that fail are only logged).
	bool upload_pending(std::string &out_error);

	// Releases all GPU textures (enters graphics context internally).
	void clear();

private:
	struct FontImpl;

	bool load_font_file(const std::string &abs_path);

	std::unique_ptr<FontImpl> font_;
	std::unordered_map<std::string, std::unique_ptr<CachedTexture>>
		image_cache_;
	std::unordered_map<std::string, std::unique_ptr<CachedTexture>>
		label_cache_;
	// RGBA bytes of the textures created by upload_pending() (counted in
	// gpu-memory.hpp for the custom layout memory check; clear() removes).
	uint64_t uploaded_bytes_ = 0;
};

} // namespace ofg
