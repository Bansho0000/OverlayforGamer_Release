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

#include "logic/custom-layout-render.hpp"

#include "logic/custom-layout-json.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ofg::custom_layout {

namespace {

// JavaScript Math.round(): rounds .5 up (towards +infinity).
double js_round(double v)
{
	return std::floor(v + 0.5);
}

double round2(double v)
{
	return js_round(v * 100.0) / 100.0;
}

std::string num(double v)
{
	return format_svg_number(v);
}

const std::string &var(const ColorVars &vars, const char *name)
{
	static const std::string kEmpty;
	const auto it = vars.find(name);
	return it == vars.end() ? kEmpty : it->second;
}

using Attrs = std::vector<std::pair<std::string, std::string>>;

// render.js rect(): an inset rounded rectangle, or nothing if no room.
bool rect(double W, double H, double inset, double radius, const Attrs &extra,
	  SvgShape &out)
{
	const double w = W - 2 * inset;
	const double h = H - 2 * inset;
	if (w <= 0 || h <= 0) {
		return false;
	}
	const double r = std::min({radius, w / 2, h / 2});
	out.tag = "rect";
	out.attrs = {{"x", num(inset)},  {"y", num(inset)},
		     {"width", num(w)},  {"height", num(h)},
		     {"rx", num(r)},     {"ry", num(r)}};
	out.attrs.insert(out.attrs.end(), extra.begin(), extra.end());
	return true;
}

uint32_t decode_next(std::string_view s, size_t &i)
{
	const auto c = static_cast<unsigned char>(s[i]);
	if (c < 0x80) {
		i += 1;
		return c;
	}
	int extra = 0;
	uint32_t cp = 0;
	if ((c & 0xE0) == 0xC0) {
		extra = 1;
		cp = c & 0x1Fu;
	} else if ((c & 0xF0) == 0xE0) {
		extra = 2;
		cp = c & 0x0Fu;
	} else {
		extra = 3;
		cp = c & 0x07u;
	}
	i += 1;
	for (int k = 0; k < extra && i < s.size(); ++k, ++i) {
		cp = (cp << 6) | (static_cast<unsigned char>(s[i]) & 0x3Fu);
	}
	return cp;
}

} // namespace

const char *button_style_name(ButtonStyle style)
{
	return style == ButtonStyle::LiquidGlass ? "liquid-glass" : "standard";
}

bool button_style_from_name(std::string_view name, ButtonStyle &out)
{
	if (name == "standard") {
		out = ButtonStyle::Standard;
		return true;
	}
	if (name == "liquid-glass") {
		out = ButtonStyle::LiquidGlass;
		return true;
	}
	return false;
}

ButtonShape button_shape_from_name(std::string_view name)
{
	return name == "circle" ? ButtonShape::Circle : ButtonShape::Rect;
}

const std::vector<std::string> &button_style_vars(ButtonStyle style)
{
	static const std::vector<std::string> kStandard = {
		"key",          "keyTop", "keyBorder", "accent",
		"accentGlow",   "accentBorder", "text", "textOn"};
	static const std::vector<std::string> kGlass = {
		"glassLight",     "rim",           "keyTint",
		"keyTintOpacity", "sheenOpacity",  "bounceOpacity",
		"edgeOpacity",    "outline",       "outlineOpacity",
		"press",          "pressOpacity",  "pressGlow",
		"pressGlowOpacity", "text",        "textOn"};
	return style == ButtonStyle::LiquidGlass ? kGlass : kStandard;
}

std::string format_svg_number(double v)
{
	const double r = round2(v);
	if (r == 0.0) {
		return "0"; // also for -0 (JavaScript prints "0")
	}
	char buf[64];
	std::snprintf(buf, sizeof(buf), "%.2f", r);
	std::string s = buf;
	while (!s.empty() && s.back() == '0') {
		s.pop_back();
	}
	if (!s.empty() && s.back() == '.') {
		s.pop_back();
	}
	return s;
}

double decoration_scale(double shown_w, double shown_h, double zoom)
{
	const double short_side = std::min(shown_w, shown_h);
	return std::min(zoom, short_side / kDesignSize);
}

std::vector<SvgShape> button_shapes(ButtonStyle style, const ColorVars &vars,
				    double W, double H, double zoom,
				    bool pressed, ButtonShape shape)
{
	std::vector<SvgShape> shapes;
	const double short_side = std::min(W, H);
	const bool glass = style == ButtonStyle::LiquidGlass;
	const bool circle = shape == ButtonShape::Circle;
	if (short_side < kTinyPx) {
		// Too small for any decoration: a plain rectangle that never
		// sticks out.
		const std::string &fill =
			glass ? (pressed ? var(vars, "press")
					 : var(vars, "glassLight"))
			      : (pressed ? var(vars, "accent") : var(vars, "key"));
		const std::string opacity =
			glass ? (pressed ? var(vars, "pressOpacity")
					 : std::string("0.35"))
			      : std::string("1");
		SvgShape s;
		s.tag = "rect";
		s.attrs = {{"x", "0"},
			   {"y", "0"},
			   {"width", num(W)},
			   {"height", num(H)},
			   {"fill", fill},
			   {"fill-opacity", opacity}};
		shapes.push_back(std::move(s));
		return shapes;
	}
	const double f = decoration_scale(W, H, zoom);
	const bool small = short_side < kSmallPx;
	const double full_r = std::max(W, H);
	auto rad = [&](double r) { return circle ? full_r : r; };
	auto add = [&](double inset, double radius, const Attrs &extra) {
		SvgShape s;
		if (rect(W, H, inset, rad(radius), extra, s)) {
			shapes.push_back(std::move(s));
		}
	};

	if (!glass) {
		if (!pressed) {
			add(2 * f, 9 * f,
			    {{"fill", var(vars, "key")},
			     {"stroke", var(vars, "keyBorder")},
			     {"stroke-width", num(2 * f)}});
			if (!small) {
				const double ix = 6 * f;
				const double iy = circle ? 6 * f : 5 * f;
				const double w = W - 12 * f;
				const double h = circle ? (H - 12 * f) : (H - 14 * f);
				if (w > 0 && h > 0) {
					const double r = std::min(
						{rad(6 * f), w / 2, h / 2});
					SvgShape s;
					s.tag = "rect";
					s.attrs = {{"x", num(ix)},
						   {"y", num(iy)},
						   {"width", num(w)},
						   {"height", num(h)},
						   {"rx", num(r)},
						   {"ry", num(r)},
						   {"fill", var(vars, "keyTop")},
						   {"fill-opacity", "0.85"}};
					shapes.push_back(std::move(s));
				}
			}
		} else {
			if (!small) {
				add(3 * f, 9 * f,
				    {{"fill", "none"},
				     {"stroke", var(vars, "accentGlow")},
				     {"stroke-width", num(5 * f)},
				     {"stroke-opacity", "0.35"}});
			}
			add(2 * f, 9 * f,
			    {{"fill", var(vars, "accent")},
			     {"stroke", var(vars, "accentBorder")},
			     {"stroke-width", num(2 * f)}});
		}
		return shapes;
	}

	// Liquid glass
	if (!pressed) {
		add(3 * f, 15 * f,
		    {{"fill", var(vars, "keyTint")},
		     {"fill-opacity", var(vars, "keyTintOpacity")}});
		if (!small) {
			add(3 * f, 15 * f, {{"fill", "url(#ofg-sheen)"}});
			add(3 * f, 15 * f, {{"fill", "url(#ofg-bounce)"}});
			add(3 * f, 15 * f,
			    {{"fill", "none"},
			     {"stroke", var(vars, "glassLight")},
			     {"stroke-width", num(5 * f)},
			     {"stroke-opacity", var(vars, "edgeOpacity")}});
		}
		add(3 * f, 15 * f,
		    {{"fill", "none"},
		     {"stroke", var(vars, "outline")},
		     {"stroke-width", num(2.5 * f)},
		     {"stroke-opacity", var(vars, "outlineOpacity")}});
		add(3 * f, 15 * f,
		    {{"fill", "none"},
		     {"stroke", "url(#ofg-rim)"},
		     {"stroke-width", num(1.5 * f)}});
	} else {
		if (!small) {
			add(2.5 * f, 15.5 * f,
			    {{"fill", "none"},
			     {"stroke", var(vars, "pressGlow")},
			     {"stroke-width", num(5 * f)},
			     {"stroke-opacity", var(vars, "pressGlowOpacity")}});
		}
		add(3 * f, 15 * f,
		    {{"fill", var(vars, "press")},
		     {"fill-opacity", var(vars, "pressOpacity")}});
		if (!small) {
			add(3 * f, 15 * f, {{"fill", "url(#ofg-sheen-on)"}});
		}
		add(3 * f, 15 * f,
		    {{"fill", "none"},
		     {"stroke", var(vars, "outline")},
		     {"stroke-width", num(2.5 * f)},
		     {"stroke-opacity", var(vars, "outlineOpacity")}});
		add(3 * f, 15 * f,
		    {{"fill", "none"},
		     {"stroke", "url(#ofg-rim-on)"},
		     {"stroke-width", num(1.5 * f)}});
	}
	return shapes;
}

uint32_t stick_ball_diameter(uint32_t width_px, uint32_t height_px)
{
	const double s = static_cast<double>(std::min(width_px, height_px));
	return static_cast<uint32_t>(std::max(1.0, js_round(s * 0.50)));
}

double stick_travel(double shown_w, double shown_h)
{
	return std::min(shown_w, shown_h) * 0.23;
}

std::vector<SvgShape> stick_base_shapes(ButtonStyle style,
					const ColorVars &vars, double W,
					double H, double zoom)
{
	std::vector<SvgShape> shapes;
	const double s = std::min(W, H);
	if (s < kTinyPx) {
		return shapes;
	}
	const double cx = W * 0.5;
	const double cy = H * 0.5;
	const double f = std::min(zoom, s / 152.0);
	const bool glass = style == ButtonStyle::LiquidGlass;
	const double outer_r = std::max(0.5, s * 0.46);
	const double inner_r = std::max(0.5, s * 0.19);
	const bool small = s < kSmallPx * 2.0;

	auto add_circle = [&](double r, const Attrs &extra) {
		SvgShape sh;
		sh.tag = "circle";
		sh.attrs = {{"cx", num(cx)}, {"cy", num(cy)}, {"r", num(r)}};
		sh.attrs.insert(sh.attrs.end(), extra.begin(), extra.end());
		shapes.push_back(std::move(sh));
	};

	if (!glass) {
		add_circle(outer_r,
			   {{"fill", var(vars, "key")},
			    {"fill-opacity", "0.75"},
			    {"stroke", var(vars, "keyBorder")},
			    {"stroke-width", num(2 * f)}});
		if (!small) {
			add_circle(inner_r,
				   {{"fill", var(vars, "keyTop")},
				    {"fill-opacity", "0.9"},
				    {"stroke", var(vars, "keyBorder")},
				    {"stroke-width", num(1.5 * f)}});
		}
	} else {
		add_circle(outer_r,
			   {{"fill", var(vars, "keyTint")},
			    {"fill-opacity", var(vars, "keyTintOpacity")}});
		add_circle(outer_r,
			   {{"fill", "none"},
			    {"stroke", var(vars, "outline")},
			    {"stroke-width", num(2.5 * f)},
			    {"stroke-opacity", var(vars, "outlineOpacity")}});
		add_circle(outer_r,
			   {{"fill", "none"},
			    {"stroke", "url(#ofg-rim)"},
			    {"stroke-width", num(1.5 * f)}});
		if (!small) {
			add_circle(inner_r,
				   {{"fill", var(vars, "keyTint")},
				    {"fill-opacity", var(vars, "keyTintOpacity")},
				    {"stroke", "url(#ofg-rim)"},
				    {"stroke-width", num(1.2 * f)}});
		}
	}

	// Subtle 4-way gate tick marks on the outer ring
	if (!small) {
		const double r0 = outer_r - 7 * f;
		const double r1 = outer_r - 2.5 * f;
		const std::string &tick_col =
			glass ? var(vars, "rim") : var(vars, "keyBorder");
		const std::string tick_op = glass ? "0.45" : "0.75";
		const double dirs[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
		for (const auto &d : dirs) {
			SvgShape line;
			line.tag = "line";
			line.attrs = {{"x1", num(cx + d[0] * r0)},
				      {"y1", num(cy + d[1] * r0)},
				      {"x2", num(cx + d[0] * r1)},
				      {"y2", num(cy + d[1] * r1)},
				      {"stroke", tick_col},
				      {"stroke-width", num(1.8 * f)},
				      {"stroke-opacity", tick_op},
				      {"stroke-linecap", "round"}};
			shapes.push_back(std::move(line));
		}
	}
	return shapes;
}

bool is_plain_svg_value(std::string_view value)
{
	if (value.empty() || value.size() > 32) {
		return false;
	}
	for (char c : value) {
		const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
				(c >= 'A' && c <= 'Z') || c == '#' || c == '.';
		if (!ok) {
			return false;
		}
	}
	return true;
}

static bool wrap_svg_shapes(ButtonStyle style, const ColorVars &vars,
			    uint32_t width_px, uint32_t height_px,
			    const std::vector<SvgShape> &shapes,
			    std::string &out_svg)
{
	for (const auto &name : button_style_vars(style)) {
		const auto it = vars.find(name);
		if (it == vars.end() || !is_plain_svg_value(it->second)) {
			return false;
		}
	}

	std::string svg;
	svg.reserve(1024);
	svg += "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"";
	svg += std::to_string(width_px);
	svg += "\" height=\"";
	svg += std::to_string(height_px);
	svg += "\" viewBox=\"0 0 ";
	svg += std::to_string(width_px);
	svg += " ";
	svg += std::to_string(height_px);
	svg += "\">";

	if (style == ButtonStyle::LiquidGlass) {
		// render.js styleDefs() (objectBoundingBox units).
		const std::string &g = var(vars, "glassLight");
		const std::string &r = var(vars, "rim");
		struct Stop {
			const char *offset;
			const std::string *color;
			std::string opacity;
		};
		struct Grad {
			const char *id;
			const char *x1, *y1, *x2, *y2;
			std::vector<Stop> stops;
		};
		const std::vector<Grad> grads = {
			{"ofg-sheen", "0", "0", "0", "1",
			 {{"0", &g, var(vars, "sheenOpacity")}, {"0.45", &g, "0"}}},
			{"ofg-bounce", "0", "1", "0", "0",
			 {{"0", &g, var(vars, "bounceOpacity")}, {"0.4", &g, "0"}}},
			{"ofg-rim", "0", "0", "1", "1",
			 {{"0", &r, "0.95"},
			  {"0.3", &r, "0.2"},
			  {"0.62", &r, "0.08"},
			  {"1", &r, "0.6"}}},
			{"ofg-sheen-on", "0", "0", "0", "1",
			 {{"0", &g, "0.55"}, {"0.5", &g, "0"}}},
			{"ofg-rim-on", "0", "0", "1", "1",
			 {{"0", &r, "1"},
			  {"0.35", &r, "0.55"},
			  {"0.65", &r, "0.35"},
			  {"1", &r, "0.85"}}},
		};
		svg += "<defs>";
		for (const auto &gr : grads) {
			svg += "<linearGradient id=\"";
			svg += gr.id;
			svg += "\" x1=\"";
			svg += gr.x1;
			svg += "\" y1=\"";
			svg += gr.y1;
			svg += "\" x2=\"";
			svg += gr.x2;
			svg += "\" y2=\"";
			svg += gr.y2;
			svg += "\">";
			for (const auto &st : gr.stops) {
				svg += "<stop offset=\"";
				svg += st.offset;
				svg += "\" stop-color=\"";
				svg += *st.color;
				svg += "\" stop-opacity=\"";
				svg += st.opacity;
				svg += "\"/>";
			}
			svg += "</linearGradient>";
		}
		svg += "</defs>";
	}

	for (const auto &shape : shapes) {
		svg += "<";
		svg += shape.tag;
		for (const auto &kv : shape.attrs) {
			svg += " ";
			svg += kv.first;
			svg += "=\"";
			svg += kv.second;
			svg += "\"";
		}
		svg += "/>";
	}
	svg += "</svg>";
	out_svg = std::move(svg);
	return true;
}

bool button_svg(ButtonStyle style, const ColorVars &vars, uint32_t width_px,
		uint32_t height_px, double zoom, bool pressed,
		std::string &out_svg, ButtonShape shape)
{
	return wrap_svg_shapes(
		style, vars, width_px, height_px,
		button_shapes(style, vars, static_cast<double>(width_px),
			      static_cast<double>(height_px), zoom, pressed,
			      shape),
		out_svg);
}

bool stick_base_svg(ButtonStyle style, const ColorVars &vars, uint32_t width_px,
		    uint32_t height_px, double zoom, std::string &out_svg)
{
	return wrap_svg_shapes(
		style, vars, width_px, height_px,
		stick_base_shapes(style, vars, static_cast<double>(width_px),
				  static_cast<double>(height_px), zoom),
		out_svg);
}

uint32_t auto_label_size(std::string_view label, uint32_t element_height)
{
	const double factor = utf8_code_point_count(label) <= 1 ? 0.52 : 0.34;
	const double v = js_round(static_cast<double>(element_height) * factor);
	return static_cast<uint32_t>(std::max(1.0, std::min(512.0, v)));
}

LabelFitResult fit_label(std::string_view label, bool has_label_size,
			 uint32_t label_size, uint32_t element_width,
			 uint32_t element_height, double zoom,
			 const MeasureFn &measure, double min_px)
{
	LabelFitResult out;
	if (label.empty()) {
		out.fit = LabelFit::HiddenEmpty;
		return out;
	}
	const double W = static_cast<double>(element_width) * zoom;
	const double H = static_cast<double>(element_height) * zoom;
	const double base = static_cast<double>(
		has_label_size ? label_size
			       : auto_label_size(label, element_height));
	double px = base * zoom;
	const double pad_x = std::max(1.0, std::min(W * 0.1, 8 * zoom));
	const double avail_w = W - 2 * pad_x;
	const double avail_h = H * 0.8;
	if (avail_w <= 0 || avail_h <= 0) {
		out.fit = LabelFit::HiddenTooSmall;
		return out;
	}
	const double width = measure ? measure(label, px) : 0.0;
	if (width > avail_w) {
		px *= avail_w / width;
	}
	px = std::min(px, avail_h);
	px = std::floor(px * 10) / 10;
	if (px < min_px) {
		out.fit = LabelFit::HiddenTooSmall;
		return out;
	}
	out.fit = LabelFit::Shown;
	out.font_px = px;
	return out;
}

double approximate_measure(std::string_view text, double px)
{
	double units = 0;
	size_t i = 0;
	while (i < text.size()) {
		const uint32_t c = decode_next(text, i);
		if (c >= 0x2e80) {
			units += 1;
		} else if (c >= 0x41 && c <= 0x5a) {
			units += 0.68;
		} else {
			units += 0.58;
		}
	}
	return units * px;
}

uint32_t shown_pixels(uint32_t logical, uint32_t scale_percent)
{
	const uint64_t v = (static_cast<uint64_t>(logical) * scale_percent + 99u) /
			   100u;
	if (v < 1) {
		return 1;
	}
	if (v > 0xFFFFFFFFull) {
		return 0xFFFFFFFFu;
	}
	return static_cast<uint32_t>(v);
}

} // namespace ofg::custom_layout
