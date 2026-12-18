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

#include "skin/texture-cache.hpp"

#include "skin/gpu-memory.hpp"
#include "skin/skin-loader.hpp"

#include <obs-module.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif

#define NANOSVG_IMPLEMENTATION
#include <nanosvg/nanosvg.h>

#define NANOSVGRAST_IMPLEMENTATION
#include <nanosvg/nanosvgrast.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include <stb/stb_truetype.h>

#if defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace ofg {

namespace {

namespace fs = std::filesystem;

std::string to_lower_ascii(std::string s)
{
	std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
		return static_cast<char>(std::tolower(c));
	});
	return s;
}

bool read_file_bytes(const std::string &abs_path,
		     std::vector<unsigned char> &out_bytes)
{
	std::ifstream ifs(fs::u8path(abs_path),
			  std::ios::binary | std::ios::ate);
	if (!ifs) {
		return false;
	}
	const std::streampos size = ifs.tellg();
	if (size <= 0) {
		return false;
	}
	out_bytes.resize(static_cast<size_t>(size));
	ifs.seekg(0, std::ios::beg);
	return static_cast<bool>(
		ifs.read(reinterpret_cast<char *>(out_bytes.data()), size));
}

bool read_file_text(const std::string &abs_path, std::string &out_text)
{
	std::ifstream ifs(fs::u8path(abs_path), std::ios::binary);
	if (!ifs) {
		return false;
	}
	std::ostringstream oss;
	oss << ifs.rdbuf();
	out_text = oss.str();
	return true;
}

std::vector<uint32_t> decode_utf8(const std::string &str)
{
	std::vector<uint32_t> codepoints;
	const auto *bytes = reinterpret_cast<const unsigned char *>(str.data());
	const size_t len = str.size();
	size_t i = 0;

	while (i < len) {
		const unsigned char c = bytes[i];
		uint32_t cp = 0xFFFD;
		if (c < 0x80) {
			cp = c;
			i += 1;
		} else if ((c & 0xE0) == 0xC0 && i + 1 < len) {
			cp = ((c & 0x1Fu) << 6) | (bytes[i + 1] & 0x3Fu);
			i += 2;
		} else if ((c & 0xF0) == 0xE0 && i + 2 < len) {
			cp = ((c & 0x0Fu) << 12) |
			     ((bytes[i + 1] & 0x3Fu) << 6) |
			     (bytes[i + 2] & 0x3Fu);
			i += 3;
		} else if ((c & 0xF8) == 0xF0 && i + 3 < len) {
			cp = ((c & 0x07u) << 18) |
			     ((bytes[i + 1] & 0x3Fu) << 12) |
			     ((bytes[i + 2] & 0x3Fu) << 6) |
			     (bytes[i + 3] & 0x3Fu);
			i += 4;
		} else {
			i += 1;
		}
		codepoints.push_back(cp);
	}
	return codepoints;
}

struct GlyphLayout {
	int glyph = 0;
	int draw_x = 0;
	int draw_y = 0;
	int x0 = 0;
	int y0 = 0;
	int x1 = 0;
	int y1 = 0;
};

// Largest label outline in pixels: outlineWidth 16 at 400 %.
constexpr int kMaxLabelOutlinePixels =
	kMaxOutlineWidth * kMaxScalePercent / 100;

// Grows the glyph coverage by a disc of the given radius: every output
// pixel is the maximum of the input pixels (dx, dy) away with
// dx*dx + dy*dy <= radius*radius. Each disc row is a horizontal window,
// computed with a sliding-window maximum (monotonic queue).
std::vector<unsigned char>
dilate_coverage_disc(const std::vector<unsigned char> &src, int width,
		     int height, int radius)
{
	std::vector<unsigned char> dst(src.size(), 0);
	if (width <= 0 || height <= 0 || radius <= 0) {
		return dst;
	}

	std::vector<int> queue(static_cast<size_t>(width));
	for (int dy = -radius; dy <= radius; ++dy) {
		const int half = static_cast<int>(std::floor(std::sqrt(
			static_cast<double>(radius * radius - dy * dy))));
		for (int y = 0; y < height; ++y) {
			const int sy = y + dy;
			if (sy < 0 || sy >= height) {
				continue;
			}
			const unsigned char *row =
				src.data() + static_cast<size_t>(sy) *
						     static_cast<size_t>(width);
			unsigned char *out =
				dst.data() + static_cast<size_t>(y) *
						     static_cast<size_t>(width);
			size_t head = 0;
			size_t tail = 0;
			int next = 0;
			for (int x = 0; x < width; ++x) {
				const int right = std::min(width - 1, x + half);
				while (next <= right) {
					while (tail > head &&
					       row[queue[tail - 1]] <= row[next]) {
						--tail;
					}
					queue[tail++] = next;
					++next;
				}
				while (queue[head] < x - half) {
					++head;
				}
				const unsigned char v = row[queue[head]];
				if (v > out[x]) {
					out[x] = v;
				}
			}
		}
	}
	return dst;
}

// Draws the text (coverage text_a, color) over the outline (coverage
// outline_a, outline_color) into straight-alpha RGBA pixels.
void composite_outlined_label(const std::vector<unsigned char> &text_a,
			      const std::vector<unsigned char> &outline_a,
			      const ColorRGBA &color,
			      const ColorRGBA &outline_color,
			      std::vector<unsigned char> &rgba)
{
	for (size_t i = 0; i < text_a.size(); ++i) {
		const float ft = (static_cast<float>(text_a[i]) / 255.0f) *
				 (static_cast<float>(color.a) / 255.0f);
		const float fo = (static_cast<float>(outline_a[i]) / 255.0f) *
				 (static_cast<float>(outline_color.a) / 255.0f);
		const float out_a = ft + fo * (1.0f - ft);
		unsigned char *px = &rgba[i * 4u];
		if (out_a <= 0.0f) {
			// Transparent: keep the outline color so that texture
			// filtering does not pull in a different color.
			px[0] = outline_color.r;
			px[1] = outline_color.g;
			px[2] = outline_color.b;
			px[3] = 0;
			continue;
		}
		const float wo = fo * (1.0f - ft);
		auto mix = [&](uint8_t t, uint8_t o) -> unsigned char {
			const float v = (static_cast<float>(t) * ft +
					 static_cast<float>(o) * wo) /
					out_a;
			return static_cast<unsigned char>(
				std::clamp(std::lround(v), 0L, 255L));
		};
		px[0] = mix(color.r, outline_color.r);
		px[1] = mix(color.g, outline_color.g);
		px[2] = mix(color.b, outline_color.b);
		px[3] = static_cast<unsigned char>(
			std::clamp(std::lround(out_a * 255.0f), 0L, 255L));
	}
}

} // namespace

struct SkinTextureCache::FontImpl {
	std::vector<unsigned char> data;
	stbtt_fontinfo info{};
	bool loaded = false;
};

SkinTextureCache::SkinTextureCache() : font_(std::make_unique<FontImpl>()) {}

SkinTextureCache::~SkinTextureCache()
{
	clear();
}

bool SkinTextureCache::load_font_file(const std::string &abs_path)
{
	std::error_code ec;
	const fs::path font_path = fs::u8path(abs_path);
	if (!fs::exists(font_path, ec) || !fs::is_regular_file(font_path, ec)) {
		return false;
	}

	// stb_truetype does not validate font files thoroughly, so only
	// accept the usual font formats and a sane file size.
	const std::string ext = to_lower_ascii(font_path.extension().u8string());
	if (ext != ".ttf" && ext != ".otf" && ext != ".ttc") {
		blog(LOG_WARNING,
		     "[overlay-for-gamer] Font must be .ttf, .otf or .ttc: %s",
		     abs_path.c_str());
		return false;
	}
	const std::uintmax_t file_size = fs::file_size(font_path, ec);
	if (ec || file_size > kMaxFontFileBytes) {
		blog(LOG_WARNING,
		     "[overlay-for-gamer] Font file is larger than 30 MB (or unreadable): %s",
		     abs_path.c_str());
		return false;
	}

	std::vector<unsigned char> bytes;
	if (!read_file_bytes(abs_path, bytes)) {
		return false;
	}

	const int offset = stbtt_GetFontOffsetForIndex(bytes.data(), 0);
	if (offset < 0) {
		return false;
	}

	stbtt_fontinfo info{};
	if (!stbtt_InitFont(&info, bytes.data(), offset)) {
		return false;
	}

	font_->data = std::move(bytes);
	font_->info = info;
	font_->loaded = true;
	return true;
}

bool SkinTextureCache::init_font(const std::string &skin_dir,
				 const std::string &font_rel_path)
{
	font_->loaded = false;
	font_->data.clear();

	if (!font_rel_path.empty()) {
		std::string candidate;
		std::string path_err;
		if (!resolve_path_in_skin(skin_dir, font_rel_path, candidate,
					  path_err)) {
			blog(LOG_WARNING,
			     "[overlay-for-gamer] %s (falling back to Windows system fonts)",
			     path_err.c_str());
		} else if (load_font_file(candidate)) {
			return true;
		} else {
			blog(LOG_WARNING,
			     "[overlay-for-gamer] Skin font not found or invalid: %s (falling back to Windows system fonts)",
			     candidate.c_str());
		}
	}

	// Bold first: labels are often shown small on stream overlays.
	static constexpr const char *kFallbackFonts[] = {
		"C:\\Windows\\Fonts\\YuGothB.ttc",
		"C:\\Windows\\Fonts\\meiryob.ttc",
		"C:\\Windows\\Fonts\\segoeuib.ttf",
		"C:\\Windows\\Fonts\\YuGothM.ttc",
		"C:\\Windows\\Fonts\\YuGothR.ttc",
		"C:\\Windows\\Fonts\\meiryo.ttc",
		"C:\\Windows\\Fonts\\segoeui.ttf",
	};

	for (const char *path : kFallbackFonts) {
		if (load_font_file(path)) {
			return true;
		}
	}

	blog(LOG_WARNING,
	     "[overlay-for-gamer] Could not load any font for label rendering");
	return false;
}

const CachedTexture *SkinTextureCache::get_or_load_image(
	const std::string &abs_path, int target_w, int target_h,
	const SkinTheme &theme, std::string &out_error)
{
	out_error.clear();
	if (abs_path.empty()) {
		return nullptr;
	}

	const int safe_w = std::max(1, target_w);
	const int safe_h = std::max(1, target_h);
	if (safe_w > kMaxTextureSize || safe_h > kMaxTextureSize) {
		out_error = "Image size is too large (" + std::to_string(safe_w) +
			    "x" + std::to_string(safe_h) + "): " + abs_path;
		return nullptr;
	}

	const fs::path file_path = fs::u8path(abs_path);
	const std::string ext = to_lower_ascii(file_path.extension().u8string());
	const bool is_svg = (ext == ".svg");

	const std::string cache_key =
		is_svg ? (abs_path + "|" + std::to_string(safe_w) + "x" +
			  std::to_string(safe_h) + "|" + theme.id)
		       : abs_path;

	const auto it = image_cache_.find(cache_key);
	if (it != image_cache_.end()) {
		return it->second.get();
	}

	std::error_code ec;
	if (!fs::exists(file_path, ec) || !fs::is_regular_file(file_path, ec)) {
		out_error = "Image file not found: " + abs_path;
		return nullptr;
	}

	auto entry = std::make_unique<CachedTexture>();

	if (is_svg) {
		const std::uintmax_t svg_size = fs::file_size(file_path, ec);
		if (ec || svg_size > kMaxSvgFileBytes) {
			out_error = "SVG file is larger than 1 MB (or unreadable): " +
				    abs_path;
			return nullptr;
		}

		std::string svg_text;
		if (!read_file_text(abs_path, svg_text)) {
			out_error = "Failed to read SVG file: " + abs_path;
			return nullptr;
		}

		std::string substituted =
			substitute_theme_vars(svg_text, theme, abs_path);
		// nsvgParse mutates the input string in-place.
		std::vector<char> mutable_svg(substituted.begin(),
					      substituted.end());
		mutable_svg.push_back('\0');

		NSVGimage *image = nsvgParse(mutable_svg.data(), "px", 96.0f);
		if (!image) {
			out_error = "Failed to parse SVG file: " + abs_path;
			return nullptr;
		}

		NSVGrasterizer *rast = nsvgCreateRasterizer();
		if (!rast) {
			nsvgDelete(image);
			out_error = "Failed to create SVG rasterizer";
			return nullptr;
		}

		std::vector<unsigned char> pixels(
			static_cast<size_t>(safe_w) *
				static_cast<size_t>(safe_h) * 4u,
			0);

		float scale = 1.0f;
		float tx = 0.0f;
		float ty = 0.0f;
		if (image->width > 0.0f && image->height > 0.0f) {
			const float sx =
				static_cast<float>(safe_w) / image->width;
			const float sy =
				static_cast<float>(safe_h) / image->height;
			scale = std::min(sx, sy);
			tx = (static_cast<float>(safe_w) -
			      image->width * scale) *
			     0.5f;
			ty = (static_cast<float>(safe_h) -
			      image->height * scale) *
			     0.5f;
		}

		nsvgRasterize(rast, image, tx, ty, scale, pixels.data(), safe_w,
			      safe_h, safe_w * 4);
		nsvgDeleteRasterizer(rast);
		nsvgDelete(image);

		// The GPU texture is created later by upload_pending().
		entry->pixels = std::move(pixels);
		entry->width = static_cast<uint32_t>(safe_w);
		entry->height = static_cast<uint32_t>(safe_h);
		entry->uses_image_file = false;
	} else {
		// Decoding happens here (CPU only); the texture is created
		// later by upload_pending().
		// Legacy: gs_image_file4_* (OBS 30-32; removed in OBS 33).
		gs_image_file4_init(&entry->image_file, abs_path.c_str(),
				    GS_IMAGE_ALPHA_STRAIGHT);
		if (!entry->image_file.image3.image2.image.loaded) {
			// Not loaded: no texture exists yet, so this only frees
			// CPU-side buffers and needs no graphics context.
			gs_image_file4_free(&entry->image_file); // Legacy
			out_error = "Failed to load image file: " + abs_path;
			return nullptr;
		}
		// Legacy: gs_image_file4 nests the data as image3.image2.image.
		entry->width = entry->image_file.image3.image2.image.cx;
		entry->height = entry->image_file.image3.image2.image.cy;
		entry->uses_image_file = true;
	}

	const CachedTexture *ptr = entry.get();
	image_cache_.emplace(cache_key, std::move(entry));
	return ptr;
}

const CachedTexture *SkinTextureCache::get_or_create_label(
	const std::string &text, int pixel_size, const ColorRGBA &color)
{
	return get_or_create_label(text, pixel_size, color, ColorRGBA{}, 0);
}

const CachedTexture *SkinTextureCache::get_or_create_label(
	const std::string &text, int pixel_size, const ColorRGBA &color,
	const ColorRGBA &outline_color, int outline_width)
{
	if (text.empty() || !font_->loaded) {
		return nullptr;
	}

	const int safe_size = std::max(4, pixel_size);
	// 0 = no outline (identical to the plain label, same cache entry).
	const int outline_px =
		std::clamp(outline_width, 0, kMaxLabelOutlinePixels);

	char color_buf[16];
	std::snprintf(color_buf, sizeof(color_buf), "%02x%02x%02x%02x", color.r,
		      color.g, color.b, color.a);
	std::string cache_key = text + "|" + std::to_string(safe_size) + "|" +
				std::string(color_buf);
	if (outline_px > 0) {
		char outline_buf[16];
		std::snprintf(outline_buf, sizeof(outline_buf),
			      "%02x%02x%02x%02x", outline_color.r,
			      outline_color.g, outline_color.b,
			      outline_color.a);
		cache_key += "|o" + std::string(outline_buf) + "x" +
			     std::to_string(outline_px);
	}

	const auto it = label_cache_.find(cache_key);
	if (it != label_cache_.end()) {
		return it->second.get();
	}

	const std::vector<uint32_t> codepoints = decode_utf8(text);
	if (codepoints.empty()) {
		return nullptr;
	}

	const float scale = stbtt_ScaleForPixelHeight(
		&font_->info, static_cast<float>(safe_size));

	std::vector<GlyphLayout> glyphs;
	glyphs.reserve(codepoints.size());

	float pen_x = 0.0f;
	int prev_glyph = 0;
	bool has_prev = false;

	int min_x = std::numeric_limits<int>::max();
	int min_y = std::numeric_limits<int>::max();
	int max_x = std::numeric_limits<int>::min();
	int max_y = std::numeric_limits<int>::min();

	for (uint32_t cp : codepoints) {
		const int glyph =
			stbtt_FindGlyphIndex(&font_->info, static_cast<int>(cp));
		if (has_prev) {
			const int kern = stbtt_GetGlyphKernAdvance(
				&font_->info, prev_glyph, glyph);
			pen_x += static_cast<float>(kern) * scale;
		}

		int advance = 0;
		int lsb = 0;
		stbtt_GetGlyphHMetrics(&font_->info, glyph, &advance, &lsb);

		int x0 = 0;
		int y0 = 0;
		int x1 = 0;
		int y1 = 0;
		stbtt_GetGlyphBitmapBox(&font_->info, glyph, scale, scale, &x0,
					&y0, &x1, &y1);

		const int gx = static_cast<int>(std::floor(pen_x)) + x0;
		const int gy = y0;
		const int gw = x1 - x0;
		const int gh = y1 - y0;

		if (gw > 0 && gh > 0) {
			min_x = std::min(min_x, gx);
			min_y = std::min(min_y, gy);
			max_x = std::max(max_x, gx + gw);
			max_y = std::max(max_y, gy + gh);
		}

		GlyphLayout gl;
		gl.glyph = glyph;
		gl.draw_x = gx;
		gl.draw_y = gy;
		gl.x0 = x0;
		gl.y0 = y0;
		gl.x1 = x1;
		gl.y1 = y1;
		glyphs.push_back(gl);

		pen_x += static_cast<float>(advance) * scale;
		prev_glyph = glyph;
		has_prev = true;
	}

	if (min_x >= max_x || min_y >= max_y) {
		return nullptr;
	}

	// The outline needs outline_px more room on every side.
	const int kPad = 1 + outline_px;
	const int tex_w = (max_x - min_x) + kPad * 2;
	const int tex_h = (max_y - min_y) + kPad * 2;
	if (tex_w > kMaxTextureSize || tex_h > kMaxTextureSize) {
		blog(LOG_WARNING,
		     "[overlay-for-gamer] Label '%s' is too large to draw (%dx%d)",
		     text.c_str(), tex_w, tex_h);
		return nullptr;
	}

	std::vector<unsigned char> alpha_buf(
		static_cast<size_t>(tex_w) * static_cast<size_t>(tex_h), 0);

	for (const auto &gl : glyphs) {
		const int gw = gl.x1 - gl.x0;
		const int gh = gl.y1 - gl.y0;
		if (gw <= 0 || gh <= 0) {
			continue;
		}

		int bmp_w = 0;
		int bmp_h = 0;
		unsigned char *bmp = stbtt_GetGlyphBitmap(
			&font_->info, scale, scale, gl.glyph, &bmp_w, &bmp_h,
			nullptr, nullptr);
		if (!bmp) {
			continue;
		}

		const int dst_x0 = (gl.draw_x - min_x) + kPad;
		const int dst_y0 = (gl.draw_y - min_y) + kPad;

		for (int y = 0; y < bmp_h; ++y) {
			const int dy = dst_y0 + y;
			if (dy < 0 || dy >= tex_h) {
				continue;
			}
			for (int x = 0; x < bmp_w; ++x) {
				const int dx = dst_x0 + x;
				if (dx < 0 || dx >= tex_w) {
					continue;
				}
				const unsigned char src_a =
					bmp[y * bmp_w + x];
				unsigned char &dst_a =
					alpha_buf[static_cast<size_t>(dy) *
							  static_cast<size_t>(
								  tex_w) +
						  static_cast<size_t>(dx)];
				if (src_a > dst_a) {
					dst_a = src_a;
				}
			}
		}

		stbtt_FreeBitmap(bmp, nullptr);
	}

	std::vector<unsigned char> rgba(static_cast<size_t>(tex_w) *
					static_cast<size_t>(tex_h) * 4u);
	if (outline_px <= 0) {
		for (size_t i = 0; i < alpha_buf.size(); ++i) {
			const uint32_t out_a =
				(static_cast<uint32_t>(alpha_buf[i]) * color.a +
				 127u) /
				255u;
			rgba[i * 4u + 0u] = color.r;
			rgba[i * 4u + 1u] = color.g;
			rgba[i * 4u + 2u] = color.b;
			rgba[i * 4u + 3u] = static_cast<unsigned char>(out_a);
		}
	} else {
		const std::vector<unsigned char> outline_buf =
			dilate_coverage_disc(alpha_buf, tex_w, tex_h,
					     outline_px);
		composite_outlined_label(alpha_buf, outline_buf, color,
					 outline_color, rgba);
	}

	// The GPU texture is created later by upload_pending().
	auto entry = std::make_unique<CachedTexture>();
	entry->pixels = std::move(rgba);
	entry->width = static_cast<uint32_t>(tex_w);
	entry->height = static_cast<uint32_t>(tex_h);
	entry->uses_image_file = false;

	const CachedTexture *ptr = entry.get();
	label_cache_.emplace(cache_key, std::move(entry));
	return ptr;
}

bool SkinTextureCache::upload_pending(std::string &out_error)
{
	for (auto &kv : image_cache_) {
		CachedTexture &ct = *kv.second;
		if (ct.texture) {
			continue;
		}
		if (ct.uses_image_file) {
			// Legacy: gs_image_file4_* (OBS 30-32).
			gs_image_file4_init_texture(&ct.image_file);
			ct.texture = ct.image_file.image3.image2.image.texture;
		} else if (!ct.pixels.empty()) {
			const uint8_t *data_ptr = ct.pixels.data();
			ct.texture = gs_texture_create(ct.width, ct.height,
						       GS_RGBA, 1, &data_ptr, 0);
		}
		if (ct.texture) {
			const uint64_t bytes = static_cast<uint64_t>(ct.width) *
					       ct.height * 4u;
			uploaded_bytes_ += bytes;
			gpu_memory_add(bytes);
		}
		if (!ct.texture) {
			const size_t sep = kv.first.find('|');
			out_error = "Failed to create GPU texture for image: " +
				    kv.first.substr(0, sep);
			return false;
		}
		std::vector<uint8_t>().swap(ct.pixels); // free the CPU copy
	}

	for (auto &kv : label_cache_) {
		CachedTexture &ct = *kv.second;
		if (ct.texture || ct.pixels.empty()) {
			continue;
		}
		const uint8_t *data_ptr = ct.pixels.data();
		ct.texture = gs_texture_create(ct.width, ct.height, GS_RGBA, 1,
					       &data_ptr, 0);
		if (ct.texture) {
			const uint64_t bytes = static_cast<uint64_t>(ct.width) *
					       ct.height * 4u;
			uploaded_bytes_ += bytes;
			gpu_memory_add(bytes);
		}
		if (!ct.texture) {
			blog(LOG_WARNING,
			     "[overlay-for-gamer] Failed to create label texture (%ux%u)",
			     ct.width, ct.height);
		}
		std::vector<uint8_t>().swap(ct.pixels);
	}
	return true;
}

void SkinTextureCache::clear()
{
	if (image_cache_.empty() && label_cache_.empty()) {
		return;
	}

	obs_enter_graphics();
	for (auto &kv : image_cache_) {
		if (!kv.second) {
			continue;
		}
		if (kv.second->uses_image_file) {
			// Frees the decoded data and the texture (if uploaded).
			gs_image_file4_free(&kv.second->image_file); // Legacy
		} else if (kv.second->texture) {
			gs_texture_destroy(kv.second->texture);
		}
		kv.second->texture = nullptr;
	}
	for (auto &kv : label_cache_) {
		if (kv.second && kv.second->texture) {
			gs_texture_destroy(kv.second->texture);
			kv.second->texture = nullptr;
		}
	}
	obs_leave_graphics();

	image_cache_.clear();
	label_cache_.clear();
	gpu_memory_sub(uploaded_bytes_);
	uploaded_bytes_ = 0;
}

} // namespace ofg
