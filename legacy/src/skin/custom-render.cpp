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

#include "skin/custom-render.hpp"

#include "logic/custom-layout-edit.hpp"

#include "skin/gpu-memory.hpp"
#include "skin/skin-loader.hpp"
#include "skin/skin-types.hpp"

#include <obs-module.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <mutex>
#include <new>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
// The implementations are compiled in texture-cache.cpp.
#include <nanosvg/nanosvg.h>
#include <nanosvg/nanosvgrast.h>
#include <stb/stb_truetype.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace ofg {

namespace cl = custom_layout;

namespace {

namespace fs = std::filesystem;

// ---------------------------------------------------------------------------
// Label font (Windows system fonts, loaded once, read-only afterwards)
// ---------------------------------------------------------------------------

struct LabelFont {
	std::vector<unsigned char> data;
	stbtt_fontinfo info{};
	bool loaded = false;
};

bool load_font_file(const char *path, LabelFont &font)
{
	std::error_code ec;
	const fs::path p = fs::u8path(path);
	if (!fs::is_regular_file(p, ec)) {
		return false;
	}
	const std::uintmax_t size = fs::file_size(p, ec);
	if (ec || size == 0 || size > kMaxFontFileBytes) {
		return false;
	}
	std::ifstream ifs(p, std::ios::binary);
	if (!ifs) {
		return false;
	}
	std::vector<unsigned char> bytes(static_cast<size_t>(size));
	if (!ifs.read(reinterpret_cast<char *>(bytes.data()),
		      static_cast<std::streamsize>(size))) {
		return false;
	}
	const int offset = stbtt_GetFontOffsetForIndex(bytes.data(), 0);
	if (offset < 0) {
		return false;
	}
	font.data = std::move(bytes);
	if (!stbtt_InitFont(&font.info, font.data.data(), offset)) {
		font.data.clear();
		return false;
	}
	font.loaded = true;
	return true;
}

const LabelFont &label_font()
{
	static LabelFont font;
	static std::once_flag once;
	std::call_once(once, [] {
		// Same order as the fixed skins (SkinTextureCache::init_font):
		// bold first, labels are often shown small.
		static constexpr const char *kFonts[] = {
			"C:\\Windows\\Fonts\\YuGothB.ttc",
			"C:\\Windows\\Fonts\\meiryob.ttc",
			"C:\\Windows\\Fonts\\segoeuib.ttf",
			"C:\\Windows\\Fonts\\YuGothM.ttc",
			"C:\\Windows\\Fonts\\YuGothR.ttc",
			"C:\\Windows\\Fonts\\meiryo.ttc",
			"C:\\Windows\\Fonts\\segoeui.ttf",
		};
		for (const char *path : kFonts) {
			try {
				if (load_font_file(path, font)) {
					return;
				}
			} catch (const std::exception &) {
				font = LabelFont{};
			}
		}
		blog(LOG_WARNING,
		     "[overlay-for-gamer] Custom layout: no font for labels; labels are not drawn");
	});
	return font;
}

std::vector<uint32_t> decode_utf8(std::string_view s)
{
	std::vector<uint32_t> out;
	size_t i = 0;
	while (i < s.size()) {
		const auto c = static_cast<unsigned char>(s[i]);
		uint32_t cp = c;
		size_t len = 1;
		if (c >= 0xF0) {
			cp = c & 0x07u;
			len = 4;
		} else if (c >= 0xE0) {
			cp = c & 0x0Fu;
			len = 3;
		} else if (c >= 0xC0) {
			cp = c & 0x1Fu;
			len = 2;
		}
		for (size_t k = 1; k < len && i + k < s.size(); ++k) {
			cp = (cp << 6) |
			     (static_cast<unsigned char>(s[i + k]) & 0x3Fu);
		}
		i += len;
		out.push_back(cp);
	}
	return out;
}

// Width of the text in px (advances and kerning), like a browser measures.
double measure_text(const LabelFont &font, std::string_view text, double px)
{
	if (!font.loaded || px <= 0.0) {
		return 0.0;
	}
	const float scale =
		stbtt_ScaleForPixelHeight(&font.info, static_cast<float>(px));
	double pen = 0.0;
	int prev = 0;
	bool has_prev = false;
	for (uint32_t cp : decode_utf8(text)) {
		const int glyph =
			stbtt_FindGlyphIndex(&font.info, static_cast<int>(cp));
		if (has_prev) {
			pen += stbtt_GetGlyphKernAdvance(&font.info, prev, glyph) *
			       static_cast<double>(scale);
		}
		int advance = 0;
		int lsb = 0;
		stbtt_GetGlyphHMetrics(&font.info, glyph, &advance, &lsb);
		pen += advance * static_cast<double>(scale);
		prev = glyph;
		has_prev = true;
	}
	return pen;
}

struct GlyphBox {
	int glyph = 0;
	int x = 0; // left of the glyph bitmap (pen position + x0)
	int y0 = 0;
	int w = 0;
	int h = 0;
};

// Tight bitmap box of the label (1 px padding), without drawing it.
bool label_layout(const LabelFont &font, std::string_view text, double px,
		  std::vector<GlyphBox> &glyphs, int &min_x, int &min_y,
		  int &tex_w, int &tex_h)
{
	glyphs.clear();
	if (!font.loaded) {
		return false;
	}
	const float scale =
		stbtt_ScaleForPixelHeight(&font.info, static_cast<float>(px));
	float pen = 0.0f;
	int prev = 0;
	bool has_prev = false;
	min_x = std::numeric_limits<int>::max();
	min_y = std::numeric_limits<int>::max();
	int max_x = std::numeric_limits<int>::min();
	int max_y = std::numeric_limits<int>::min();
	for (uint32_t cp : decode_utf8(text)) {
		const int glyph =
			stbtt_FindGlyphIndex(&font.info, static_cast<int>(cp));
		if (has_prev) {
			pen += static_cast<float>(stbtt_GetGlyphKernAdvance(
				       &font.info, prev, glyph)) *
			       scale;
		}
		int advance = 0;
		int lsb = 0;
		stbtt_GetGlyphHMetrics(&font.info, glyph, &advance, &lsb);
		int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
		stbtt_GetGlyphBitmapBox(&font.info, glyph, scale, scale, &x0,
					&y0, &x1, &y1);
		GlyphBox g;
		g.glyph = glyph;
		g.x = static_cast<int>(std::floor(pen)) + x0;
		g.y0 = y0;
		g.w = x1 - x0;
		g.h = y1 - y0;
		if (g.w > 0 && g.h > 0) {
			min_x = std::min(min_x, g.x);
			min_y = std::min(min_y, g.y0);
			max_x = std::max(max_x, g.x + g.w);
			max_y = std::max(max_y, g.y0 + g.h);
		}
		glyphs.push_back(g);
		pen += static_cast<float>(advance) * scale;
		prev = glyph;
		has_prev = true;
	}
	if (min_x >= max_x || min_y >= max_y) {
		return false;
	}
	tex_w = (max_x - min_x) + 2;
	tex_h = (max_y - min_y) + 2;
	return true;
}

bool rasterize_label(const LabelFont &font, std::string_view text, double px,
		     const ColorRGBA &color, uint32_t want_w, uint32_t want_h,
		     std::vector<uint8_t> &rgba)
{
	std::vector<GlyphBox> glyphs;
	int min_x = 0, min_y = 0, tex_w = 0, tex_h = 0;
	if (!label_layout(font, text, px, glyphs, min_x, min_y, tex_w,
			  tex_h) ||
	    static_cast<uint32_t>(tex_w) != want_w ||
	    static_cast<uint32_t>(tex_h) != want_h) {
		return false;
	}
	const float scale =
		stbtt_ScaleForPixelHeight(&font.info, static_cast<float>(px));
	std::vector<uint8_t> alpha(static_cast<size_t>(tex_w) * tex_h, 0);
	for (const auto &g : glyphs) {
		if (g.w <= 0 || g.h <= 0) {
			continue;
		}
		int bw = 0, bh = 0;
		unsigned char *bmp = stbtt_GetGlyphBitmap(
			&font.info, scale, scale, g.glyph, &bw, &bh, nullptr,
			nullptr);
		if (!bmp) {
			continue;
		}
		const int dx0 = g.x - min_x + 1;
		const int dy0 = g.y0 - min_y + 1;
		for (int y = 0; y < bh; ++y) {
			const int dy = dy0 + y;
			if (dy < 0 || dy >= tex_h) {
				continue;
			}
			for (int x = 0; x < bw; ++x) {
				const int dx = dx0 + x;
				if (dx < 0 || dx >= tex_w) {
					continue;
				}
				uint8_t &dst = alpha[static_cast<size_t>(dy) *
							     tex_w +
						     dx];
				dst = std::max<uint8_t>(dst, bmp[y * bw + x]);
			}
		}
		stbtt_FreeBitmap(bmp, nullptr);
	}
	rgba.assign(alpha.size() * 4u, 0);
	for (size_t i = 0; i < alpha.size(); ++i) {
		rgba[i * 4 + 0] = color.r;
		rgba[i * 4 + 1] = color.g;
		rgba[i * 4 + 2] = color.b;
		rgba[i * 4 + 3] = static_cast<uint8_t>(
			(static_cast<uint32_t>(alpha[i]) * color.a + 127u) /
			255u);
	}
	return true;
}

bool rasterize_svg(NSVGrasterizer *rast, const std::string &svg, uint32_t w,
		   uint32_t h, std::vector<uint8_t> &rgba)
{
	std::vector<char> text(svg.begin(), svg.end());
	text.push_back('\0');
	NSVGimage *image = nsvgParse(text.data(), "px", 96.0f);
	if (!image) {
		return false;
	}
	rgba.assign(static_cast<size_t>(w) * h * 4u, 0);
	nsvgRasterize(rast, image, 0.0f, 0.0f, 1.0f, rgba.data(),
		      static_cast<int>(w), static_cast<int>(h),
		      static_cast<int>(w * 4u));
	nsvgDelete(image);
	return true;
}

// ---------------------------------------------------------------------------
// Plan: every image the display needs (unique keys, creation order)
// ---------------------------------------------------------------------------

enum class ImageKind { Background, StickBase, Label };

struct PlanImage {
	cl::PlannedImage planned;
	ImageKind kind = ImageKind::Background;
	cl::ButtonShape shape = cl::ButtonShape::Rect;
	bool pressed = false;
	// Label only
	std::string text;
	double font_px = 0.0;
	ColorRGBA color;
};

struct PlanElement {
	bool is_stick = false;
	size_t stick_base = 0;
	size_t bg_normal = 0;
	size_t bg_pressed = 0;
	bool has_label = false;
	size_t label_normal = 0;
	size_t label_pressed = 0;
	uint32_t w = 0;
	uint32_t h = 0;
	uint32_t ball_d = 0;
};

std::string color_key(const ColorRGBA &c)
{
	char buf[16];
	std::snprintf(buf, sizeof(buf), "%02x%02x%02x%02x", c.r, c.g, c.b, c.a);
	return buf;
}

struct GraphicsGuard {
	GraphicsGuard() { obs_enter_graphics(); }
	~GraphicsGuard() { obs_leave_graphics(); }
	GraphicsGuard(const GraphicsGuard &) = delete;
	GraphicsGuard &operator=(const GraphicsGuard &) = delete;
};

struct Pending {
	size_t index = 0;
	std::vector<uint8_t> pixels;
};

// Creates the textures of the pending images. Must run inside the graphics
// context. Returns false if one could not be created.
bool upload(std::vector<Pending> &pending, const std::vector<PlanImage> &plan,
	    std::vector<std::shared_ptr<CustomGpuImage>> &made)
{
	for (auto &p : pending) {
		const auto &img = plan[p.index].planned;
		const uint8_t *data = p.pixels.data();
		gs_texture_t *tex = gs_texture_create(img.width, img.height,
						      GS_RGBA, 1, &data, 0);
		if (!tex) {
			return false;
		}
		made[p.index] = std::make_shared<CustomGpuImage>(
			tex, img.width, img.height);
		std::vector<uint8_t>().swap(p.pixels);
	}
	pending.clear();
	return true;
}

CustomPrepareResult failed(cl::ErrorCode code)
{
	CustomPrepareResult r;
	r.ok = false;
	r.code = code;
	return r;
}

} // namespace

// ---------------------------------------------------------------------------

CustomGpuImage::CustomGpuImage(gs_texture_t *texture, uint32_t width,
			       uint32_t height)
	: texture_(texture), width_(width), height_(height)
{
	gpu_memory_add(static_cast<uint64_t>(width_) * height_ * 4u);
}

CustomGpuImage::~CustomGpuImage()
{
	if (texture_) {
		obs_enter_graphics();
		gs_texture_destroy(texture_);
		obs_leave_graphics();
		texture_ = nullptr;
	}
	gpu_memory_sub(static_cast<uint64_t>(width_) * height_ * 4u);
}

CustomRender::~CustomRender()
{
	// One graphics enter for all textures (CustomGpuImage enters again,
	// which is cheap inside the context).
	if (!images.empty()) {
		obs_enter_graphics();
		elements.clear();
		images.clear();
		obs_leave_graphics();
	}
}

CustomPrepareResult prepare_custom_render(const cl::Layout &layout,
					  cl::ButtonStyle style,
					  const cl::ColorVars &vars,
					  uint32_t scale_percent,
					  const CustomRender *old_render,
					  const cl::RenderLimits &limits)
{
	try {
		const uint32_t scale = std::clamp<uint32_t>(
			scale_percent, kMinScalePercent, kMaxScalePercent);
		const double zoom = static_cast<double>(scale) / 100.0;

		// Colours: every variable the style needs, plain values only.
		std::string probe;
		if (!cl::button_svg(style, vars, 1, 1, zoom, false, probe)) {
			blog(LOG_WARNING,
			     "[overlay-for-gamer] Custom layout: colour data is incomplete");
			return failed(cl::ErrorCode::RenderFailed);
		}
		std::string vars_key = cl::button_style_name(style);
		for (const auto &name : cl::button_style_vars(style)) {
			vars_key += "|";
			vars_key += vars.at(name);
		}
		const ColorRGBA text_color =
			parse_hex_color(vars.at("text"), "custom layout text");
		const ColorRGBA text_on_color =
			parse_hex_color(vars.at("textOn"), "custom layout textOn");

		bool needs_font = false;
		for (const auto &e : layout.elements) {
			if (!e.label.empty()) {
				needs_font = true;
				break;
			}
		}
		const LabelFont *font = needs_font ? &label_font() : nullptr;
		const cl::MeasureFn measure = [font](std::string_view t,
						     double px) {
			return font ? measure_text(*font, t, px) : 0.0;
		};

		auto render = std::make_shared<CustomRender>();
		render->width = cl::shown_pixels(layout.width, scale);
		render->height = cl::shown_pixels(layout.height, scale);

		// ---- plan ----------------------------------------------------
		std::vector<PlanImage> plan;
		std::unordered_map<std::string, size_t> index_of;
		auto add_image = [&](PlanImage img) -> size_t {
			const auto it = index_of.find(img.planned.key);
			if (it != index_of.end()) {
				return it->second;
			}
			const size_t i = plan.size();
			index_of.emplace(img.planned.key, i);
			plan.push_back(std::move(img));
			return i;
		};

		std::vector<PlanElement> plan_elements;
		plan_elements.reserve(layout.elements.size());
		std::vector<GlyphBox> glyphs;
		for (const auto &e : layout.elements) {
			PlanElement pe;
			pe.is_stick = e.type == "stick";
			pe.w = cl::shown_pixels(e.width, scale);
			pe.h = cl::shown_pixels(e.height, scale);
			if (pe.is_stick) {
				const std::string base_size =
					std::to_string(pe.w) + "x" +
					std::to_string(pe.h);
				PlanImage base;
				base.kind = ImageKind::StickBase;
				base.planned.key = "stickbase|" + vars_key +
						   "|" + base_size;
				base.planned.width = pe.w;
				base.planned.height = pe.h;
				base.planned.work_bytes =
					static_cast<uint64_t>(pe.w) * 16u +
					65536u;
				pe.stick_base = add_image(std::move(base));

				pe.ball_d = cl::stick_ball_diameter(pe.w, pe.h);
				const std::string ball_size =
					std::to_string(pe.ball_d) + "x" +
					std::to_string(pe.ball_d);
				for (int s = 0; s < 2; ++s) {
					PlanImage img;
					img.kind = ImageKind::Background;
					img.shape = cl::ButtonShape::Circle;
					img.pressed = s == 1;
					img.planned.key =
						"bg|circle|" + vars_key + "|" +
						ball_size +
						(s ? "|on" : "|off");
					img.planned.width = pe.ball_d;
					img.planned.height = pe.ball_d;
					img.planned.work_bytes =
						static_cast<uint64_t>(
							pe.ball_d) *
							16u +
						65536u;
					(s ? pe.bg_pressed : pe.bg_normal) =
						add_image(std::move(img));
				}
			} else {
				const cl::ButtonShape bshape =
					e.has_shape
						? cl::button_shape_from_name(
							  e.shape)
						: cl::ButtonShape::Rect;
				const std::string shape_tag =
					bshape == cl::ButtonShape::Circle
						? "circle|"
						: "rect|";
				const std::string size_key =
					std::to_string(pe.w) + "x" +
					std::to_string(pe.h);
				for (int s = 0; s < 2; ++s) {
					PlanImage img;
					img.kind = ImageKind::Background;
					img.shape = bshape;
					img.pressed = s == 1;
					img.planned.key =
						"bg|" + shape_tag + vars_key +
						"|" + size_key +
						(s ? "|on" : "|off");
					img.planned.width = pe.w;
					img.planned.height = pe.h;
					// nanosvg keeps edge and scanline buffers.
					img.planned.work_bytes =
						static_cast<uint64_t>(pe.w) *
							16u +
						65536u;
					(s ? pe.bg_pressed : pe.bg_normal) =
						add_image(std::move(img));
				}
			}

			const double shown_w = e.width * zoom;
			const double shown_h = e.height * zoom;
			if (std::min(shown_w, shown_h) < cl::kTinyPx) {
				render->tiny_ids.push_back(e.id);
			}
			const cl::LabelFitResult fit = cl::fit_label(
				e.label, e.has_label_size, e.label_size, e.width,
				e.height, zoom, measure, limits.min_label_px);
			if (fit.fit == cl::LabelFit::HiddenTooSmall) {
				render->hidden_label_ids.push_back(e.id);
			}
			int min_x = 0, min_y = 0, lw = 0, lh = 0;
			if (fit.fit == cl::LabelFit::Shown && font &&
			    label_layout(*font, e.label, fit.font_px, glyphs,
					 min_x, min_y, lw, lh)) {
				pe.has_label = true;
				const std::string px_key = std::to_string(
					static_cast<long long>(
						std::llround(fit.font_px * 10)));
				for (int s = 0; s < 2; ++s) {
					PlanImage img;
					img.kind = ImageKind::Label;
					img.pressed = s == 1;
					img.text = e.label;
					img.font_px = fit.font_px;
					img.color = s ? text_on_color : text_color;
					img.planned.key = "label|" + px_key +
							  "|" +
							  color_key(img.color) +
							  "|" + e.label;
					img.planned.width =
						static_cast<uint32_t>(lw);
					img.planned.height =
						static_cast<uint32_t>(lh);
					// alpha buffer of the label
					img.planned.work_bytes =
						static_cast<uint64_t>(lw) * lh;
					(s ? pe.label_pressed : pe.label_normal) =
						add_image(std::move(img));
				}
			}
			plan_elements.push_back(pe);
		}

		// ---- estimate (before any allocation of pixels) -------------
		std::vector<cl::PlannedImage> new_images;
		new_images.reserve(plan.size());
		for (const auto &p : plan) {
			new_images.push_back(p.planned);
		}
		std::vector<cl::PlannedImage> old_images;
		uint64_t old_bytes = 0;
		if (old_render) {
			old_images.reserve(old_render->images.size());
			for (const auto &kv : old_render->images) {
				cl::PlannedImage o;
				o.key = kv.first;
				o.width = kv.second->width();
				o.height = kv.second->height();
				old_bytes += static_cast<uint64_t>(o.width) *
					     o.height * 4u;
				old_images.push_back(std::move(o));
			}
		}
		const uint64_t total = gpu_memory_total();
		const uint64_t others = total > old_bytes ? total - old_bytes : 0;
		const cl::RenderEstimate est = cl::estimate_render_memory(
			new_images, old_images, others, limits);
		if (!est.ok) {
			CustomPrepareResult r =
				failed(cl::ErrorCode::RenderLimitExceeded);
			r.limit_kind = est.exceeded;
			r.needed = est.needed;
			r.limit = est.limit;
			blog(LOG_WARNING,
			     "[overlay-for-gamer] Custom layout: drawing needs too much memory (%s: %llu > %llu)",
			     cl::limit_kind_name(est.exceeded),
			     static_cast<unsigned long long>(est.needed),
			     static_cast<unsigned long long>(est.limit));
			return r;
		}

		// ---- make the images ----------------------------------------
		std::vector<std::shared_ptr<CustomGpuImage>> made(plan.size());
		std::vector<Pending> pending;
		uint64_t pending_bytes = 0;
		NSVGrasterizer *rast = nsvgCreateRasterizer();
		if (!rast) {
			return failed(cl::ErrorCode::RenderFailed);
		}
		bool ok = true;
		try {
			for (size_t i = 0; i < plan.size() && ok; ++i) {
				const PlanImage &p = plan[i];
				if (old_render) {
					const auto it = old_render->images.find(
						p.planned.key);
					if (it != old_render->images.end()) {
						made[i] = it->second; // shared
						continue;
					}
				}
				Pending item;
				item.index = i;
				if (p.kind == ImageKind::Background) {
					std::string svg;
					ok = cl::button_svg(style, vars,
							    p.planned.width,
							    p.planned.height,
							    zoom, p.pressed,
							    svg, p.shape) &&
					     rasterize_svg(rast, svg,
							   p.planned.width,
							   p.planned.height,
							   item.pixels);
				} else if (p.kind == ImageKind::StickBase) {
					std::string svg;
					ok = cl::stick_base_svg(
						     style, vars,
						     p.planned.width,
						     p.planned.height, zoom,
						     svg) &&
					     rasterize_svg(rast, svg,
							   p.planned.width,
							   p.planned.height,
							   item.pixels);
				} else {
					ok = font &&
					     rasterize_label(*font, p.text,
							     p.font_px, p.color,
							     p.planned.width,
							     p.planned.height,
							     item.pixels);
				}
				if (!ok) {
					break;
				}
				pending_bytes += static_cast<uint64_t>(
							 p.planned.width) *
						 p.planned.height * 4u;
				pending.push_back(std::move(item));
				if (pending_bytes >= limits.upload_batch_bytes) {
					GraphicsGuard gfx;
					ok = upload(pending, plan, made);
					pending_bytes = 0;
				}
			}
			if (ok && !pending.empty()) {
				GraphicsGuard gfx;
				ok = upload(pending, plan, made);
			}
		} catch (...) {
			nsvgDeleteRasterizer(rast);
			throw;
		}
		nsvgDeleteRasterizer(rast);

		// Keep every image in the render so that the textures made so
		// far are released (inside the graphics context) on failure.
		for (size_t i = 0; i < plan.size(); ++i) {
			if (made[i]) {
				render->images.emplace(plan[i].planned.key,
						       made[i]);
			}
		}
		if (!ok) {
			blog(LOG_WARNING,
			     "[overlay-for-gamer] Custom layout: preparing the images failed");
			return failed(cl::ErrorCode::RenderFailed);
		}

		// ---- elements -----------------------------------------------
		render->elements.reserve(layout.elements.size());
		for (size_t i = 0; i < layout.elements.size(); ++i) {
			const auto &e = layout.elements[i];
			const PlanElement &pe = plan_elements[i];
			CustomRenderElement re;
			// Same rounding as the edit mode's click test.
			re.x = static_cast<float>(cl::shown_position(e.x, scale));
			re.y = static_cast<float>(cl::shown_position(e.y, scale));
			re.w = static_cast<float>(pe.w);
			re.h = static_cast<float>(pe.h);
			re.is_stick = pe.is_stick;
			if (pe.is_stick) {
				re.stick_base = made[pe.stick_base].get();
				re.ball_w = static_cast<float>(pe.ball_d);
				re.ball_h = static_cast<float>(pe.ball_d);
				re.stick_travel = static_cast<float>(
					cl::stick_travel(re.w, re.h));
			}
			re.input = resolve_input_ref(e.input);
			re.bg_normal = made[pe.bg_normal].get();
			re.bg_pressed = made[pe.bg_pressed].get();
			if (pe.has_label) {
				re.label_normal = made[pe.label_normal].get();
				re.label_pressed = made[pe.label_pressed].get();
				const auto *lbl = re.label_normal;
				const float box_w = pe.is_stick ? re.ball_w : re.w;
				const float box_h = pe.is_stick ? re.ball_h : re.h;
				re.label_x = std::round(
					(box_w - static_cast<float>(lbl->width())) *
					0.5f);
				re.label_y = std::round(
					(box_h - static_cast<float>(lbl->height())) *
					0.5f);
			}
			render->elements.push_back(re);
		}

		CustomPrepareResult r;
		r.ok = true;
		r.render = std::move(render);
		return r;
	} catch (const std::bad_alloc &) {
		blog(LOG_ERROR,
		     "[overlay-for-gamer] Custom layout: out of memory while preparing the display");
		return failed(cl::ErrorCode::RenderFailed);
	} catch (const std::exception &e) {
		blog(LOG_ERROR,
		     "[overlay-for-gamer] Custom layout: preparing the display failed: %s",
		     e.what());
		return failed(cl::ErrorCode::RenderFailed);
	}
}

std::shared_ptr<CustomGpuImage> make_text_image(std::string_view text,
						double font_px, uint8_t r,
						uint8_t g, uint8_t b, uint8_t a)
{
	try {
		if (text.empty() || font_px <= 0.0) {
			return nullptr;
		}
		const LabelFont &font = label_font();
		if (!font.loaded) {
			return nullptr;
		}
		std::vector<GlyphBox> glyphs;
		int min_x = 0, min_y = 0, w = 0, h = 0;
		if (!label_layout(font, text, font_px, glyphs, min_x, min_y, w,
				  h)) {
			return nullptr;
		}
		ColorRGBA color;
		color.r = r;
		color.g = g;
		color.b = b;
		color.a = a;
		std::vector<uint8_t> rgba;
		if (!rasterize_label(font, text, font_px, color,
				     static_cast<uint32_t>(w),
				     static_cast<uint32_t>(h), rgba)) {
			return nullptr;
		}
		GraphicsGuard gfx;
		const uint8_t *data = rgba.data();
		gs_texture_t *tex = gs_texture_create(static_cast<uint32_t>(w),
						      static_cast<uint32_t>(h),
						      GS_RGBA, 1, &data, 0);
		if (!tex) {
			return nullptr;
		}
		try {
			return std::make_shared<CustomGpuImage>(
				tex, static_cast<uint32_t>(w),
				static_cast<uint32_t>(h));
		} catch (...) {
			gs_texture_destroy(tex);
			return nullptr;
		}
	} catch (const std::exception &) {
		return nullptr;
	}
}

} // namespace ofg
