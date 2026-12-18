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

// Stage 2 of the custom layout editor: the OBS-independent parts of the
// custom display.
//  - Button shapes and label fitting must match the Web editor
//    (web/js/editor/render.js). The expected values below were produced by
//    render.js itself with the first colour of each style in
//    data/custom/themes.json.
//  - Error messages must match the Web editor (web/js/i18n.js formatError
//    with the "file" tail) when the texts come from data/locale/*.ini.
//  - Memory estimate (requirement N05 / T14).

#include "logic/custom-layout-budget.hpp"
#include "logic/custom-layout-errors.hpp"
#include "logic/custom-layout-format.hpp"
#include "logic/custom-layout-json.hpp"
#include "logic/custom-layout-messages.hpp"
#include "logic/custom-layout-render.hpp"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace cl = ofg::custom_layout;

namespace {

int g_failures = 0;
int g_checks = 0;

bool check(bool condition, const std::string &what)
{
	++g_checks;
	if (!condition) {
		std::cerr << "[FAIL] " << what << "\n";
		++g_failures;
	}
	return condition;
}

bool read_file(const fs::path &path, std::string &out)
{
	std::ifstream in(path, std::ios::binary);
	if (!in) {
		return false;
	}
	out.assign(std::istreambuf_iterator<char>(in),
		   std::istreambuf_iterator<char>());
	return true;
}

// ---------------------------------------------------------------------------
// Themes (first colour of each style)
// ---------------------------------------------------------------------------

bool load_first_colors(const fs::path &root,
		       std::map<std::string, std::pair<std::string, cl::ColorVars>> &out)
{
	std::string bytes;
	if (!read_file(root / "data" / "custom" / "themes.json", bytes)) {
		return false;
	}
	const auto doc = cl::read_json_document(
		reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size(),
		false);
	if (!doc.ok) {
		return false;
	}
	const cl::JsonValue *styles = doc.root.find("styles");
	if (!styles || styles->kind != cl::JsonValue::Kind::Array) {
		return false;
	}
	for (const auto &style : styles->items) {
		const cl::JsonValue *id = style.find("id");
		const cl::JsonValue *colors = style.find("colors");
		if (!id || !colors || colors->items.empty()) {
			return false;
		}
		const cl::JsonValue &first = colors->items.front();
		const cl::JsonValue *cid = first.find("id");
		const cl::JsonValue *vars = first.find("vars");
		if (!cid || !vars || vars->kind != cl::JsonValue::Kind::Object) {
			return false;
		}
		cl::ColorVars v;
		for (size_t i = 0; i < vars->keys.size(); ++i) {
			v[vars->keys[i]] = vars->values[i].text;
		}
		out[id->text] = {cid->text, v};
	}
	return true;
}

std::string shapes_text(const std::vector<cl::SvgShape> &shapes)
{
	std::string out;
	for (size_t i = 0; i < shapes.size(); ++i) {
		if (i > 0) {
			out += "|";
		}
		out += shapes[i].tag;
		for (const auto &a : shapes[i].attrs) {
			out += " " + a.first + "=" + a.second;
		}
	}
	return out;
}

// ---------------------------------------------------------------------------
// Button shapes (render.js buttonShapes)
// ---------------------------------------------------------------------------

struct ShapeCase {
	const char *style;
	const char *color;
	double w, h, zoom;
	bool pressed;
	const char *expected;
};

const ShapeCase kShapeCases[] = {
	{"standard", "default", 54, 54, 1, false, "rect x=2 y=2 width=50 height=50 rx=9 ry=9 fill=#1c2333 stroke=#3c4b6b stroke-width=2|rect x=6 y=5 width=42 height=40 rx=6 ry=6 fill=#263047 fill-opacity=0.85"},
	{"standard", "default", 54, 54, 1, true, "rect x=3 y=3 width=48 height=48 rx=9 ry=9 fill=none stroke=#00d4ff stroke-width=5 stroke-opacity=0.35|rect x=2 y=2 width=50 height=50 rx=9 ry=9 fill=#00d4ff stroke=#8ef0ff stroke-width=2"},
	{"standard", "default", 81, 81, 1.5, false, "rect x=3 y=3 width=75 height=75 rx=13.5 ry=13.5 fill=#1c2333 stroke=#3c4b6b stroke-width=3|rect x=9 y=7.5 width=63 height=60 rx=9 ry=9 fill=#263047 fill-opacity=0.85"},
	{"standard", "default", 81, 81, 1.5, true, "rect x=4.5 y=4.5 width=72 height=72 rx=13.5 ry=13.5 fill=none stroke=#00d4ff stroke-width=7.5 stroke-opacity=0.35|rect x=3 y=3 width=75 height=75 rx=13.5 ry=13.5 fill=#00d4ff stroke=#8ef0ff stroke-width=3"},
	{"standard", "default", 125, 37.5, 1.25, false, "rect x=1.39 y=1.39 width=122.22 height=34.72 rx=6.25 ry=6.25 fill=#1c2333 stroke=#3c4b6b stroke-width=1.39|rect x=4.17 y=3.47 width=116.67 height=27.78 rx=4.17 ry=4.17 fill=#263047 fill-opacity=0.85"},
	{"standard", "default", 125, 37.5, 1.25, true, "rect x=2.08 y=2.08 width=120.83 height=33.33 rx=6.25 ry=6.25 fill=none stroke=#00d4ff stroke-width=3.47 stroke-opacity=0.35|rect x=1.39 y=1.39 width=122.22 height=34.72 rx=6.25 ry=6.25 fill=#00d4ff stroke=#8ef0ff stroke-width=1.39"},
	{"standard", "default", 5, 20, 1, false, "rect x=0.19 y=0.19 width=4.63 height=19.63 rx=0.83 ry=0.83 fill=#1c2333 stroke=#3c4b6b stroke-width=0.19"},
	{"standard", "default", 5, 20, 1, true, "rect x=0.19 y=0.19 width=4.63 height=19.63 rx=0.83 ry=0.83 fill=#00d4ff stroke=#8ef0ff stroke-width=0.19"},
	{"standard", "default", 7.5, 30, 0.5, false, "rect x=0.28 y=0.28 width=6.94 height=29.44 rx=1.25 ry=1.25 fill=#1c2333 stroke=#3c4b6b stroke-width=0.28"},
	{"standard", "default", 7.5, 30, 0.5, true, "rect x=0.28 y=0.28 width=6.94 height=29.44 rx=1.25 ry=1.25 fill=#00d4ff stroke=#8ef0ff stroke-width=0.28"},
	{"standard", "default", 2, 40, 1, false, "rect x=0 y=0 width=2 height=40 fill=#1c2333 fill-opacity=1"},
	{"standard", "default", 2, 40, 1, true, "rect x=0 y=0 width=2 height=40 fill=#00d4ff fill-opacity=1"},
	{"standard", "default", 40, 2.5, 1, false, "rect x=0 y=0 width=40 height=2.5 fill=#1c2333 fill-opacity=1"},
	{"standard", "default", 40, 2.5, 1, true, "rect x=0 y=0 width=40 height=2.5 fill=#00d4ff fill-opacity=1"},
	{"standard", "default", 1, 1, 0.01, false, "rect x=0 y=0 width=1 height=1 fill=#1c2333 fill-opacity=1"},
	{"standard", "default", 1, 1, 0.01, true, "rect x=0 y=0 width=1 height=1 fill=#00d4ff fill-opacity=1"},
	{"standard", "default", 300, 60, 3, false, "rect x=2.22 y=2.22 width=295.56 height=55.56 rx=10 ry=10 fill=#1c2333 stroke=#3c4b6b stroke-width=2.22|rect x=6.67 y=5.56 width=286.67 height=44.44 rx=6.67 ry=6.67 fill=#263047 fill-opacity=0.85"},
	{"standard", "default", 300, 60, 3, true, "rect x=3.33 y=3.33 width=293.33 height=53.33 rx=10 ry=10 fill=none stroke=#00d4ff stroke-width=5.56 stroke-opacity=0.35|rect x=2.22 y=2.22 width=295.56 height=55.56 rx=10 ry=10 fill=#00d4ff stroke=#8ef0ff stroke-width=2.22"},
	{"liquid-glass", "default", 54, 54, 1, false, "rect x=3 y=3 width=48 height=48 rx=15 ry=15 fill=#10141e fill-opacity=0.14|rect x=3 y=3 width=48 height=48 rx=15 ry=15 fill=url(#ofg-sheen)|rect x=3 y=3 width=48 height=48 rx=15 ry=15 fill=url(#ofg-bounce)|rect x=3 y=3 width=48 height=48 rx=15 ry=15 fill=none stroke=#ffffff stroke-width=5 stroke-opacity=0.10|rect x=3 y=3 width=48 height=48 rx=15 ry=15 fill=none stroke=#000000 stroke-width=2.5 stroke-opacity=0|rect x=3 y=3 width=48 height=48 rx=15 ry=15 fill=none stroke=url(#ofg-rim) stroke-width=1.5"},
	{"liquid-glass", "default", 54, 54, 1, true, "rect x=2.5 y=2.5 width=49 height=49 rx=15.5 ry=15.5 fill=none stroke=#ffffff stroke-width=5 stroke-opacity=0.30|rect x=3 y=3 width=48 height=48 rx=15 ry=15 fill=#ffffff fill-opacity=0.78|rect x=3 y=3 width=48 height=48 rx=15 ry=15 fill=url(#ofg-sheen-on)|rect x=3 y=3 width=48 height=48 rx=15 ry=15 fill=none stroke=#000000 stroke-width=2.5 stroke-opacity=0|rect x=3 y=3 width=48 height=48 rx=15 ry=15 fill=none stroke=url(#ofg-rim-on) stroke-width=1.5"},
	{"liquid-glass", "default", 81, 81, 1.5, false, "rect x=4.5 y=4.5 width=72 height=72 rx=22.5 ry=22.5 fill=#10141e fill-opacity=0.14|rect x=4.5 y=4.5 width=72 height=72 rx=22.5 ry=22.5 fill=url(#ofg-sheen)|rect x=4.5 y=4.5 width=72 height=72 rx=22.5 ry=22.5 fill=url(#ofg-bounce)|rect x=4.5 y=4.5 width=72 height=72 rx=22.5 ry=22.5 fill=none stroke=#ffffff stroke-width=7.5 stroke-opacity=0.10|rect x=4.5 y=4.5 width=72 height=72 rx=22.5 ry=22.5 fill=none stroke=#000000 stroke-width=3.75 stroke-opacity=0|rect x=4.5 y=4.5 width=72 height=72 rx=22.5 ry=22.5 fill=none stroke=url(#ofg-rim) stroke-width=2.25"},
	{"liquid-glass", "default", 81, 81, 1.5, true, "rect x=3.75 y=3.75 width=73.5 height=73.5 rx=23.25 ry=23.25 fill=none stroke=#ffffff stroke-width=7.5 stroke-opacity=0.30|rect x=4.5 y=4.5 width=72 height=72 rx=22.5 ry=22.5 fill=#ffffff fill-opacity=0.78|rect x=4.5 y=4.5 width=72 height=72 rx=22.5 ry=22.5 fill=url(#ofg-sheen-on)|rect x=4.5 y=4.5 width=72 height=72 rx=22.5 ry=22.5 fill=none stroke=#000000 stroke-width=3.75 stroke-opacity=0|rect x=4.5 y=4.5 width=72 height=72 rx=22.5 ry=22.5 fill=none stroke=url(#ofg-rim-on) stroke-width=2.25"},
	{"liquid-glass", "default", 125, 37.5, 1.25, false, "rect x=2.08 y=2.08 width=120.83 height=33.33 rx=10.42 ry=10.42 fill=#10141e fill-opacity=0.14|rect x=2.08 y=2.08 width=120.83 height=33.33 rx=10.42 ry=10.42 fill=url(#ofg-sheen)|rect x=2.08 y=2.08 width=120.83 height=33.33 rx=10.42 ry=10.42 fill=url(#ofg-bounce)|rect x=2.08 y=2.08 width=120.83 height=33.33 rx=10.42 ry=10.42 fill=none stroke=#ffffff stroke-width=3.47 stroke-opacity=0.10|rect x=2.08 y=2.08 width=120.83 height=33.33 rx=10.42 ry=10.42 fill=none stroke=#000000 stroke-width=1.74 stroke-opacity=0|rect x=2.08 y=2.08 width=120.83 height=33.33 rx=10.42 ry=10.42 fill=none stroke=url(#ofg-rim) stroke-width=1.04"},
	{"liquid-glass", "default", 125, 37.5, 1.25, true, "rect x=1.74 y=1.74 width=121.53 height=34.03 rx=10.76 ry=10.76 fill=none stroke=#ffffff stroke-width=3.47 stroke-opacity=0.30|rect x=2.08 y=2.08 width=120.83 height=33.33 rx=10.42 ry=10.42 fill=#ffffff fill-opacity=0.78|rect x=2.08 y=2.08 width=120.83 height=33.33 rx=10.42 ry=10.42 fill=url(#ofg-sheen-on)|rect x=2.08 y=2.08 width=120.83 height=33.33 rx=10.42 ry=10.42 fill=none stroke=#000000 stroke-width=1.74 stroke-opacity=0|rect x=2.08 y=2.08 width=120.83 height=33.33 rx=10.42 ry=10.42 fill=none stroke=url(#ofg-rim-on) stroke-width=1.04"},
	{"liquid-glass", "default", 5, 20, 1, false, "rect x=0.28 y=0.28 width=4.44 height=19.44 rx=1.39 ry=1.39 fill=#10141e fill-opacity=0.14|rect x=0.28 y=0.28 width=4.44 height=19.44 rx=1.39 ry=1.39 fill=none stroke=#000000 stroke-width=0.23 stroke-opacity=0|rect x=0.28 y=0.28 width=4.44 height=19.44 rx=1.39 ry=1.39 fill=none stroke=url(#ofg-rim) stroke-width=0.14"},
	{"liquid-glass", "default", 5, 20, 1, true, "rect x=0.28 y=0.28 width=4.44 height=19.44 rx=1.39 ry=1.39 fill=#ffffff fill-opacity=0.78|rect x=0.28 y=0.28 width=4.44 height=19.44 rx=1.39 ry=1.39 fill=none stroke=#000000 stroke-width=0.23 stroke-opacity=0|rect x=0.28 y=0.28 width=4.44 height=19.44 rx=1.39 ry=1.39 fill=none stroke=url(#ofg-rim-on) stroke-width=0.14"},
	{"liquid-glass", "default", 7.5, 30, 0.5, false, "rect x=0.42 y=0.42 width=6.67 height=29.17 rx=2.08 ry=2.08 fill=#10141e fill-opacity=0.14|rect x=0.42 y=0.42 width=6.67 height=29.17 rx=2.08 ry=2.08 fill=none stroke=#000000 stroke-width=0.35 stroke-opacity=0|rect x=0.42 y=0.42 width=6.67 height=29.17 rx=2.08 ry=2.08 fill=none stroke=url(#ofg-rim) stroke-width=0.21"},
	{"liquid-glass", "default", 7.5, 30, 0.5, true, "rect x=0.42 y=0.42 width=6.67 height=29.17 rx=2.08 ry=2.08 fill=#ffffff fill-opacity=0.78|rect x=0.42 y=0.42 width=6.67 height=29.17 rx=2.08 ry=2.08 fill=none stroke=#000000 stroke-width=0.35 stroke-opacity=0|rect x=0.42 y=0.42 width=6.67 height=29.17 rx=2.08 ry=2.08 fill=none stroke=url(#ofg-rim-on) stroke-width=0.21"},
	{"liquid-glass", "default", 2, 40, 1, false, "rect x=0 y=0 width=2 height=40 fill=#ffffff fill-opacity=0.35"},
	{"liquid-glass", "default", 2, 40, 1, true, "rect x=0 y=0 width=2 height=40 fill=#ffffff fill-opacity=0.78"},
	{"liquid-glass", "default", 40, 2.5, 1, false, "rect x=0 y=0 width=40 height=2.5 fill=#ffffff fill-opacity=0.35"},
	{"liquid-glass", "default", 40, 2.5, 1, true, "rect x=0 y=0 width=40 height=2.5 fill=#ffffff fill-opacity=0.78"},
	{"liquid-glass", "default", 1, 1, 0.01, false, "rect x=0 y=0 width=1 height=1 fill=#ffffff fill-opacity=0.35"},
	{"liquid-glass", "default", 1, 1, 0.01, true, "rect x=0 y=0 width=1 height=1 fill=#ffffff fill-opacity=0.78"},
	{"liquid-glass", "default", 300, 60, 3, false, "rect x=3.33 y=3.33 width=293.33 height=53.33 rx=16.67 ry=16.67 fill=#10141e fill-opacity=0.14|rect x=3.33 y=3.33 width=293.33 height=53.33 rx=16.67 ry=16.67 fill=url(#ofg-sheen)|rect x=3.33 y=3.33 width=293.33 height=53.33 rx=16.67 ry=16.67 fill=url(#ofg-bounce)|rect x=3.33 y=3.33 width=293.33 height=53.33 rx=16.67 ry=16.67 fill=none stroke=#ffffff stroke-width=5.56 stroke-opacity=0.10|rect x=3.33 y=3.33 width=293.33 height=53.33 rx=16.67 ry=16.67 fill=none stroke=#000000 stroke-width=2.78 stroke-opacity=0|rect x=3.33 y=3.33 width=293.33 height=53.33 rx=16.67 ry=16.67 fill=none stroke=url(#ofg-rim) stroke-width=1.67"},
	{"liquid-glass", "default", 300, 60, 3, true, "rect x=2.78 y=2.78 width=294.44 height=54.44 rx=17.22 ry=17.22 fill=none stroke=#ffffff stroke-width=5.56 stroke-opacity=0.30|rect x=3.33 y=3.33 width=293.33 height=53.33 rx=16.67 ry=16.67 fill=#ffffff fill-opacity=0.78|rect x=3.33 y=3.33 width=293.33 height=53.33 rx=16.67 ry=16.67 fill=url(#ofg-sheen-on)|rect x=3.33 y=3.33 width=293.33 height=53.33 rx=16.67 ry=16.67 fill=none stroke=#000000 stroke-width=2.78 stroke-opacity=0|rect x=3.33 y=3.33 width=293.33 height=53.33 rx=16.67 ry=16.67 fill=none stroke=url(#ofg-rim-on) stroke-width=1.67"},
};

void test_shapes(const fs::path &root)
{
	std::map<std::string, std::pair<std::string, cl::ColorVars>> colors;
	if (!check(load_first_colors(root, colors), "themes.json readable")) {
		return;
	}
	for (const auto &c : kShapeCases) {
		cl::ButtonStyle style;
		if (!check(cl::button_style_from_name(c.style, style),
			   std::string("style name ") + c.style)) {
			continue;
		}
		const auto it = colors.find(c.style);
		if (!check(it != colors.end() && it->second.first == c.color,
			   std::string("first colour of ") + c.style +
				   " is still " + c.color)) {
			continue;
		}
		const std::string got = shapes_text(cl::button_shapes(
			style, it->second.second, c.w, c.h, c.zoom, c.pressed));
		check(got == c.expected,
		      std::string("shapes ") + c.style + " " +
			      std::to_string(c.w) + "x" + std::to_string(c.h) +
			      " zoom " + std::to_string(c.zoom) +
			      (c.pressed ? " pressed" : "") + "\n  got:      " +
			      got + "\n  expected: " + c.expected);
	}

	// Whole SVG: liquid glass has the shared gradients, standard has none.
	const auto &glass = colors["liquid-glass"].second;
	std::string svg;
	check(cl::button_svg(cl::ButtonStyle::LiquidGlass, glass, 54, 54, 1.0,
			     false, svg),
	      "liquid-glass svg");
	for (const char *id : {"ofg-sheen", "ofg-bounce", "ofg-rim",
			       "ofg-sheen-on", "ofg-rim-on"}) {
		check(svg.find(std::string("id=\"") + id + "\"") !=
			      std::string::npos,
		      std::string("liquid-glass svg has gradient ") + id);
	}
	check(svg.find("width=\"54\"") != std::string::npos &&
		      svg.find("height=\"54\"") != std::string::npos,
	      "svg document size");
	const auto &standard = colors["standard"].second;
	check(cl::button_svg(cl::ButtonStyle::Standard, standard, 10, 20, 0.5,
			     true, svg) &&
		      svg.find("linearGradient") == std::string::npos,
	      "standard svg has no gradient");

	// Colour variables are checked before they go into the SVG.
	cl::ColorVars bad = standard;
	bad["key"] = "red\" onload=\"x";
	check(!cl::button_svg(cl::ButtonStyle::Standard, bad, 54, 54, 1.0,
			      false, svg),
	      "unsafe colour value rejected");
	cl::ColorVars missing = standard;
	missing.erase("accent");
	check(!cl::button_svg(cl::ButtonStyle::Standard, missing, 54, 54, 1.0,
			      true, svg),
	      "missing colour variable rejected");
	check(cl::is_plain_svg_value("#1c2333") &&
		      cl::is_plain_svg_value("0.14") &&
		      !cl::is_plain_svg_value("") &&
		      !cl::is_plain_svg_value("url(#a)") &&
		      !cl::is_plain_svg_value("a b"),
	      "is_plain_svg_value");
}

// ---------------------------------------------------------------------------
// Labels (render.js fitLabel / autoLabelSize with approximateMeasure)
// ---------------------------------------------------------------------------

struct FitCase {
	const char *label;
	bool has_size;
	uint32_t size, w, h;
	double zoom;
	cl::LabelFit fit;
	double px;
};

const FitCase kFitCases[] = {
	{"W", false, 0, 54, 54, 1, cl::LabelFit::Shown, 28},
	{"W", false, 0, 54, 54, 0.5, cl::LabelFit::Shown, 14},
	{"W", false, 0, 54, 54, 0.25, cl::LabelFit::Shown, 7},
	{"W", false, 0, 54, 54, 2, cl::LabelFit::Shown, 56},
	{"W", false, 0, 54, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"W", true, 28, 54, 54, 1, cl::LabelFit::Shown, 28},
	{"W", true, 28, 54, 54, 0.5, cl::LabelFit::Shown, 14},
	{"W", true, 28, 54, 54, 0.25, cl::LabelFit::Shown, 7},
	{"W", true, 28, 54, 54, 2, cl::LabelFit::Shown, 56},
	{"W", true, 28, 54, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"W", false, 0, 120, 30, 1, cl::LabelFit::Shown, 16},
	{"W", false, 0, 120, 30, 0.5, cl::LabelFit::Shown, 8},
	{"W", false, 0, 120, 30, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"W", false, 0, 120, 30, 2, cl::LabelFit::Shown, 32},
	{"W", false, 0, 120, 30, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"W", false, 0, 20, 20, 1, cl::LabelFit::Shown, 10},
	{"W", false, 0, 20, 20, 0.5, cl::LabelFit::HiddenTooSmall, 0},
	{"W", false, 0, 20, 20, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"W", false, 0, 20, 20, 2, cl::LabelFit::Shown, 20},
	{"W", false, 0, 20, 20, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"W", true, 40, 30, 54, 1, cl::LabelFit::Shown, 35.2},
	{"W", true, 40, 30, 54, 0.5, cl::LabelFit::Shown, 17.6},
	{"W", true, 40, 30, 54, 0.25, cl::LabelFit::Shown, 8},
	{"W", true, 40, 30, 54, 2, cl::LabelFit::Shown, 70.5},
	{"W", true, 40, 30, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"W", true, 512, 200, 54, 1, cl::LabelFit::Shown, 43.2},
	{"W", true, 512, 200, 54, 0.5, cl::LabelFit::Shown, 21.6},
	{"W", true, 512, 200, 54, 0.25, cl::LabelFit::Shown, 10.8},
	{"W", true, 512, 200, 54, 2, cl::LabelFit::Shown, 86.4},
	{"W", true, 512, 200, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"Space", false, 0, 54, 54, 1, cl::LabelFit::Shown, 14.4},
	{"Space", false, 0, 54, 54, 0.5, cl::LabelFit::Shown, 7.2},
	{"Space", false, 0, 54, 54, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"Space", false, 0, 54, 54, 2, cl::LabelFit::Shown, 28.8},
	{"Space", false, 0, 54, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"Space", true, 28, 54, 54, 1, cl::LabelFit::Shown, 14.4},
	{"Space", true, 28, 54, 54, 0.5, cl::LabelFit::Shown, 7.2},
	{"Space", true, 28, 54, 54, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"Space", true, 28, 54, 54, 2, cl::LabelFit::Shown, 28.8},
	{"Space", true, 28, 54, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"Space", false, 0, 120, 30, 1, cl::LabelFit::Shown, 10},
	{"Space", false, 0, 120, 30, 0.5, cl::LabelFit::HiddenTooSmall, 0},
	{"Space", false, 0, 120, 30, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"Space", false, 0, 120, 30, 2, cl::LabelFit::Shown, 20},
	{"Space", false, 0, 120, 30, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"Space", false, 0, 20, 20, 1, cl::LabelFit::HiddenTooSmall, 0},
	{"Space", false, 0, 20, 20, 0.5, cl::LabelFit::HiddenTooSmall, 0},
	{"Space", false, 0, 20, 20, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"Space", false, 0, 20, 20, 2, cl::LabelFit::Shown, 10.6},
	{"Space", false, 0, 20, 20, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"Space", true, 40, 30, 54, 1, cl::LabelFit::Shown, 8},
	{"Space", true, 40, 30, 54, 0.5, cl::LabelFit::HiddenTooSmall, 0},
	{"Space", true, 40, 30, 54, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"Space", true, 40, 30, 54, 2, cl::LabelFit::Shown, 16},
	{"Space", true, 40, 30, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"Space", true, 512, 200, 54, 1, cl::LabelFit::Shown, 43.2},
	{"Space", true, 512, 200, 54, 0.5, cl::LabelFit::Shown, 21.6},
	{"Space", true, 512, 200, 54, 0.25, cl::LabelFit::Shown, 10.8},
	{"Space", true, 512, 200, 54, 2, cl::LabelFit::Shown, 86.4},
	{"Space", true, 512, 200, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"あ", false, 0, 54, 54, 1, cl::LabelFit::Shown, 28},
	{"あ", false, 0, 54, 54, 0.5, cl::LabelFit::Shown, 14},
	{"あ", false, 0, 54, 54, 0.25, cl::LabelFit::Shown, 7},
	{"あ", false, 0, 54, 54, 2, cl::LabelFit::Shown, 56},
	{"あ", false, 0, 54, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"あ", true, 28, 54, 54, 1, cl::LabelFit::Shown, 28},
	{"あ", true, 28, 54, 54, 0.5, cl::LabelFit::Shown, 14},
	{"あ", true, 28, 54, 54, 0.25, cl::LabelFit::Shown, 7},
	{"あ", true, 28, 54, 54, 2, cl::LabelFit::Shown, 56},
	{"あ", true, 28, 54, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"あ", false, 0, 120, 30, 1, cl::LabelFit::Shown, 16},
	{"あ", false, 0, 120, 30, 0.5, cl::LabelFit::Shown, 8},
	{"あ", false, 0, 120, 30, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"あ", false, 0, 120, 30, 2, cl::LabelFit::Shown, 32},
	{"あ", false, 0, 120, 30, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"あ", false, 0, 20, 20, 1, cl::LabelFit::Shown, 10},
	{"あ", false, 0, 20, 20, 0.5, cl::LabelFit::HiddenTooSmall, 0},
	{"あ", false, 0, 20, 20, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"あ", false, 0, 20, 20, 2, cl::LabelFit::Shown, 20},
	{"あ", false, 0, 20, 20, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"あ", true, 40, 30, 54, 1, cl::LabelFit::Shown, 24},
	{"あ", true, 40, 30, 54, 0.5, cl::LabelFit::Shown, 12},
	{"あ", true, 40, 30, 54, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"あ", true, 40, 30, 54, 2, cl::LabelFit::Shown, 48},
	{"あ", true, 40, 30, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"あ", true, 512, 200, 54, 1, cl::LabelFit::Shown, 43.2},
	{"あ", true, 512, 200, 54, 0.5, cl::LabelFit::Shown, 21.6},
	{"あ", true, 512, 200, 54, 0.25, cl::LabelFit::Shown, 10.8},
	{"あ", true, 512, 200, 54, 2, cl::LabelFit::Shown, 86.4},
	{"あ", true, 512, 200, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"Shift", false, 0, 54, 54, 1, cl::LabelFit::Shown, 14.4},
	{"Shift", false, 0, 54, 54, 0.5, cl::LabelFit::Shown, 7.2},
	{"Shift", false, 0, 54, 54, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"Shift", false, 0, 54, 54, 2, cl::LabelFit::Shown, 28.8},
	{"Shift", false, 0, 54, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"Shift", true, 28, 54, 54, 1, cl::LabelFit::Shown, 14.4},
	{"Shift", true, 28, 54, 54, 0.5, cl::LabelFit::Shown, 7.2},
	{"Shift", true, 28, 54, 54, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"Shift", true, 28, 54, 54, 2, cl::LabelFit::Shown, 28.8},
	{"Shift", true, 28, 54, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"Shift", false, 0, 120, 30, 1, cl::LabelFit::Shown, 10},
	{"Shift", false, 0, 120, 30, 0.5, cl::LabelFit::HiddenTooSmall, 0},
	{"Shift", false, 0, 120, 30, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"Shift", false, 0, 120, 30, 2, cl::LabelFit::Shown, 20},
	{"Shift", false, 0, 120, 30, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"Shift", false, 0, 20, 20, 1, cl::LabelFit::HiddenTooSmall, 0},
	{"Shift", false, 0, 20, 20, 0.5, cl::LabelFit::HiddenTooSmall, 0},
	{"Shift", false, 0, 20, 20, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"Shift", false, 0, 20, 20, 2, cl::LabelFit::Shown, 10.6},
	{"Shift", false, 0, 20, 20, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"Shift", true, 40, 30, 54, 1, cl::LabelFit::Shown, 8},
	{"Shift", true, 40, 30, 54, 0.5, cl::LabelFit::HiddenTooSmall, 0},
	{"Shift", true, 40, 30, 54, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"Shift", true, 40, 30, 54, 2, cl::LabelFit::Shown, 16},
	{"Shift", true, 40, 30, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"Shift", true, 512, 200, 54, 1, cl::LabelFit::Shown, 43.2},
	{"Shift", true, 512, 200, 54, 0.5, cl::LabelFit::Shown, 21.6},
	{"Shift", true, 512, 200, 54, 0.25, cl::LabelFit::Shown, 10.8},
	{"Shift", true, 512, 200, 54, 2, cl::LabelFit::Shown, 86.4},
	{"Shift", true, 512, 200, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"", false, 0, 54, 54, 1, cl::LabelFit::HiddenEmpty, 0},
	{"", false, 0, 54, 54, 0.5, cl::LabelFit::HiddenEmpty, 0},
	{"", false, 0, 54, 54, 0.25, cl::LabelFit::HiddenEmpty, 0},
	{"", false, 0, 54, 54, 2, cl::LabelFit::HiddenEmpty, 0},
	{"", false, 0, 54, 54, 0.1, cl::LabelFit::HiddenEmpty, 0},
	{"", true, 28, 54, 54, 1, cl::LabelFit::HiddenEmpty, 0},
	{"", true, 28, 54, 54, 0.5, cl::LabelFit::HiddenEmpty, 0},
	{"", true, 28, 54, 54, 0.25, cl::LabelFit::HiddenEmpty, 0},
	{"", true, 28, 54, 54, 2, cl::LabelFit::HiddenEmpty, 0},
	{"", true, 28, 54, 54, 0.1, cl::LabelFit::HiddenEmpty, 0},
	{"", false, 0, 120, 30, 1, cl::LabelFit::HiddenEmpty, 0},
	{"", false, 0, 120, 30, 0.5, cl::LabelFit::HiddenEmpty, 0},
	{"", false, 0, 120, 30, 0.25, cl::LabelFit::HiddenEmpty, 0},
	{"", false, 0, 120, 30, 2, cl::LabelFit::HiddenEmpty, 0},
	{"", false, 0, 120, 30, 0.1, cl::LabelFit::HiddenEmpty, 0},
	{"", false, 0, 20, 20, 1, cl::LabelFit::HiddenEmpty, 0},
	{"", false, 0, 20, 20, 0.5, cl::LabelFit::HiddenEmpty, 0},
	{"", false, 0, 20, 20, 0.25, cl::LabelFit::HiddenEmpty, 0},
	{"", false, 0, 20, 20, 2, cl::LabelFit::HiddenEmpty, 0},
	{"", false, 0, 20, 20, 0.1, cl::LabelFit::HiddenEmpty, 0},
	{"", true, 40, 30, 54, 1, cl::LabelFit::HiddenEmpty, 0},
	{"", true, 40, 30, 54, 0.5, cl::LabelFit::HiddenEmpty, 0},
	{"", true, 40, 30, 54, 0.25, cl::LabelFit::HiddenEmpty, 0},
	{"", true, 40, 30, 54, 2, cl::LabelFit::HiddenEmpty, 0},
	{"", true, 40, 30, 54, 0.1, cl::LabelFit::HiddenEmpty, 0},
	{"", true, 512, 200, 54, 1, cl::LabelFit::HiddenEmpty, 0},
	{"", true, 512, 200, 54, 0.5, cl::LabelFit::HiddenEmpty, 0},
	{"", true, 512, 200, 54, 0.25, cl::LabelFit::HiddenEmpty, 0},
	{"", true, 512, 200, 54, 2, cl::LabelFit::HiddenEmpty, 0},
	{"", true, 512, 200, 54, 0.1, cl::LabelFit::HiddenEmpty, 0},
	{"LongLabelText", false, 0, 54, 54, 1, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", false, 0, 54, 54, 0.5, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", false, 0, 54, 54, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", false, 0, 54, 54, 2, cl::LabelFit::Shown, 11},
	{"LongLabelText", false, 0, 54, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", true, 28, 54, 54, 1, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", true, 28, 54, 54, 0.5, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", true, 28, 54, 54, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", true, 28, 54, 54, 2, cl::LabelFit::Shown, 11},
	{"LongLabelText", true, 28, 54, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", false, 0, 120, 30, 1, cl::LabelFit::Shown, 10},
	{"LongLabelText", false, 0, 120, 30, 0.5, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", false, 0, 120, 30, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", false, 0, 120, 30, 2, cl::LabelFit::Shown, 20},
	{"LongLabelText", false, 0, 120, 30, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", false, 0, 20, 20, 1, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", false, 0, 20, 20, 0.5, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", false, 0, 20, 20, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", false, 0, 20, 20, 2, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", false, 0, 20, 20, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", true, 40, 30, 54, 1, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", true, 40, 30, 54, 0.5, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", true, 40, 30, 54, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", true, 40, 30, 54, 2, cl::LabelFit::Shown, 6.1},
	{"LongLabelText", true, 40, 30, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", true, 512, 200, 54, 1, cl::LabelFit::Shown, 23.4},
	{"LongLabelText", true, 512, 200, 54, 0.5, cl::LabelFit::Shown, 11.7},
	{"LongLabelText", true, 512, 200, 54, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"LongLabelText", true, 512, 200, 54, 2, cl::LabelFit::Shown, 46.9},
	{"LongLabelText", true, 512, 200, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"L2", false, 0, 54, 54, 1, cl::LabelFit::Shown, 18},
	{"L2", false, 0, 54, 54, 0.5, cl::LabelFit::Shown, 9},
	{"L2", false, 0, 54, 54, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"L2", false, 0, 54, 54, 2, cl::LabelFit::Shown, 36},
	{"L2", false, 0, 54, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"L2", true, 28, 54, 54, 1, cl::LabelFit::Shown, 28},
	{"L2", true, 28, 54, 54, 0.5, cl::LabelFit::Shown, 14},
	{"L2", true, 28, 54, 54, 0.25, cl::LabelFit::Shown, 7},
	{"L2", true, 28, 54, 54, 2, cl::LabelFit::Shown, 56},
	{"L2", true, 28, 54, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"L2", false, 0, 120, 30, 1, cl::LabelFit::Shown, 10},
	{"L2", false, 0, 120, 30, 0.5, cl::LabelFit::HiddenTooSmall, 0},
	{"L2", false, 0, 120, 30, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"L2", false, 0, 120, 30, 2, cl::LabelFit::Shown, 20},
	{"L2", false, 0, 120, 30, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"L2", false, 0, 20, 20, 1, cl::LabelFit::Shown, 7},
	{"L2", false, 0, 20, 20, 0.5, cl::LabelFit::HiddenTooSmall, 0},
	{"L2", false, 0, 20, 20, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"L2", false, 0, 20, 20, 2, cl::LabelFit::Shown, 14},
	{"L2", false, 0, 20, 20, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"L2", true, 40, 30, 54, 1, cl::LabelFit::Shown, 19},
	{"L2", true, 40, 30, 54, 0.5, cl::LabelFit::Shown, 9.5},
	{"L2", true, 40, 30, 54, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"L2", true, 40, 30, 54, 2, cl::LabelFit::Shown, 38},
	{"L2", true, 40, 30, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"L2", true, 512, 200, 54, 1, cl::LabelFit::Shown, 43.2},
	{"L2", true, 512, 200, 54, 0.5, cl::LabelFit::Shown, 21.6},
	{"L2", true, 512, 200, 54, 0.25, cl::LabelFit::Shown, 10.8},
	{"L2", true, 512, 200, 54, 2, cl::LabelFit::Shown, 86.4},
	{"L2", true, 512, 200, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"ホーム", false, 0, 54, 54, 1, cl::LabelFit::Shown, 14.4},
	{"ホーム", false, 0, 54, 54, 0.5, cl::LabelFit::Shown, 7.2},
	{"ホーム", false, 0, 54, 54, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"ホーム", false, 0, 54, 54, 2, cl::LabelFit::Shown, 28.8},
	{"ホーム", false, 0, 54, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"ホーム", true, 28, 54, 54, 1, cl::LabelFit::Shown, 14.4},
	{"ホーム", true, 28, 54, 54, 0.5, cl::LabelFit::Shown, 7.2},
	{"ホーム", true, 28, 54, 54, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"ホーム", true, 28, 54, 54, 2, cl::LabelFit::Shown, 28.8},
	{"ホーム", true, 28, 54, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"ホーム", false, 0, 120, 30, 1, cl::LabelFit::Shown, 10},
	{"ホーム", false, 0, 120, 30, 0.5, cl::LabelFit::HiddenTooSmall, 0},
	{"ホーム", false, 0, 120, 30, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"ホーム", false, 0, 120, 30, 2, cl::LabelFit::Shown, 20},
	{"ホーム", false, 0, 120, 30, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"ホーム", false, 0, 20, 20, 1, cl::LabelFit::HiddenTooSmall, 0},
	{"ホーム", false, 0, 20, 20, 0.5, cl::LabelFit::HiddenTooSmall, 0},
	{"ホーム", false, 0, 20, 20, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"ホーム", false, 0, 20, 20, 2, cl::LabelFit::Shown, 10.6},
	{"ホーム", false, 0, 20, 20, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"ホーム", true, 40, 30, 54, 1, cl::LabelFit::Shown, 8},
	{"ホーム", true, 40, 30, 54, 0.5, cl::LabelFit::HiddenTooSmall, 0},
	{"ホーム", true, 40, 30, 54, 0.25, cl::LabelFit::HiddenTooSmall, 0},
	{"ホーム", true, 40, 30, 54, 2, cl::LabelFit::Shown, 16},
	{"ホーム", true, 40, 30, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
	{"ホーム", true, 512, 200, 54, 1, cl::LabelFit::Shown, 43.2},
	{"ホーム", true, 512, 200, 54, 0.5, cl::LabelFit::Shown, 21.6},
	{"ホーム", true, 512, 200, 54, 0.25, cl::LabelFit::Shown, 10.8},
	{"ホーム", true, 512, 200, 54, 2, cl::LabelFit::Shown, 86.4},
	{"ホーム", true, 512, 200, 54, 0.1, cl::LabelFit::HiddenTooSmall, 0},
};

struct AutoCase {
	const char *label;
	uint32_t height;
	uint32_t expected;
};

const AutoCase kAutoCases[] = {
	{"W", 54, 28},
	{"Space", 54, 18},
	{"あ", 54, 28},
	{"", 54, 28},
	{"W", 4096, 512},
	{"Shift", 1, 1},
	{"😀", 30, 16},
};

void test_labels()
{
	for (const auto &c : kFitCases) {
		const auto r = cl::fit_label(c.label, c.has_size, c.size, c.w,
					     c.h, c.zoom, cl::approximate_measure,
					     6.0);
		check(r.fit == c.fit && std::fabs(r.font_px - c.px) < 1e-9,
		      std::string("fit_label \"") + c.label + "\" " +
			      std::to_string(c.w) + "x" + std::to_string(c.h) +
			      " size " + std::to_string(c.size) + " zoom " +
			      std::to_string(c.zoom) + ": got " +
			      std::to_string(r.font_px) + " expected " +
			      std::to_string(c.px));
	}
	for (const auto &c : kAutoCases) {
		check(cl::auto_label_size(c.label, c.height) == c.expected,
		      std::string("auto_label_size \"") + c.label + "\"");
	}
	// The plugin hides labels below the same minimum as the editor.
	check(cl::kDefaultRenderLimits.min_label_px == 6.0, "min label px 6");
}

void test_numbers()
{
	check(cl::format_svg_number(0) == "0", "number 0");
	check(cl::format_svg_number(-0.001) == "0", "number -0");
	check(cl::format_svg_number(2) == "2", "number 2");
	check(cl::format_svg_number(13.5) == "13.5", "number 13.5");
	check(cl::format_svg_number(1.005) == "1", "number 1.005 (JS rounding)");
	check(cl::format_svg_number(0.125) == "0.13", "number 0.125");
	check(cl::format_svg_number(4096 * 4.0) == "16384", "number 16384");
	check(cl::shown_pixels(54, 100) == 54, "shown 54 @100");
	check(cl::shown_pixels(54, 150) == 81, "shown 54 @150");
	check(cl::shown_pixels(55, 25) == 14, "shown 55 @25 rounds up");
	check(cl::shown_pixels(1, 10) == 1, "shown at least 1");
	check(cl::shown_pixels(4096, 400) == 16384, "shown 4096 @400");
	check(cl::decoration_scale(108, 54, 2.0) == 1.0, "decoration scale");
}

// ---------------------------------------------------------------------------
// Messages (format-v1.md 4.4; same text as web/js/i18n.js)
// ---------------------------------------------------------------------------

// Reads data/locale/*.ini like OBS does for these keys: Key="value" with
// \" \n \t \r.
std::map<std::string, std::string> read_ini(const fs::path &path)
{
	std::map<std::string, std::string> out;
	std::string text;
	if (!read_file(path, text)) {
		return out;
	}
	size_t pos = 0;
	while (pos < text.size()) {
		size_t end = text.find('\n', pos);
		if (end == std::string::npos) {
			end = text.size();
		}
		std::string line = text.substr(pos, end - pos);
		pos = end + 1;
		if (!line.empty() && line.back() == '\r') {
			line.pop_back();
		}
		const size_t eq = line.find('=');
		if (eq == std::string::npos) {
			continue;
		}
		std::string value = line.substr(eq + 1);
		if (value.size() >= 2 && value.front() == '"' &&
		    value.back() == '"') {
			value = value.substr(1, value.size() - 2);
		}
		std::string v;
		for (size_t i = 0; i < value.size(); ++i) {
			if (value[i] == '\\' && i + 1 < value.size()) {
				const char n = value[i + 1];
				if (n == '"' || n == 'n' || n == 't' || n == 'r') {
					v += n == '"' ? '"'
					     : n == 'n' ? '\n'
					     : n == 't' ? '\t'
							: '\r';
					++i;
					continue;
				}
			}
			v += value[i];
		}
		out[line.substr(0, eq)] = v;
	}
	return out;
}

struct MessageCase {
	const char *file;
	const char *ja;
	const char *en;
};

const MessageCase kMessageCases[] = {
	{"empty-elements.ofg.json",
	 "部品が 1 つもありません。部品を追加してから適用・書き出してください。元のファイル、今の配置、保存していない編集はそのままです。",
	 "There are no elements. Add one before applying or exporting. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-257-elements.ofg.json",
	 "部品が多すぎます（256 個まで）。元のファイル、今の配置、保存していない編集はそのままです。",
	 "Too many elements (limit: 256). The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-array-in-elements.ofg.json",
	 "4 番目の部品の種類が違います（オブジェクトで書いてください）。元のファイル、今の配置、保存していない編集はそのままです。",
	 "Element 4 has the wrong type (expected: an object). The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-bad-literal.ofg.json",
	 "8 行 73 列目の JSON の書き方が正しくありません。元のファイル、今の配置、保存していない編集はそのままです。",
	 "JSON syntax error at line 8, column 73. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-bom-only.ofg.json",
	 "ファイルが途中で終わっています。保存が最後まで終わっているか確かめてください。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The file ends too early. Check that it was saved completely. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-bom2.ofg.json",
	 "ファイルの先頭に BOM が 2 個以上あります。UTF-8 で保存し直してください。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The file starts with more than one BOM. Save it again as UTF-8. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-canvas-height-0.ofg.json",
	 "キャンバスの高さ（height）は 1〜4096 にしてください。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The canvas height (height) must be between 1 and 4096. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-canvas-height-1_6e2.ofg.json",
	 "キャンバスの高さ（height）は半角の整数で書いてください（小数・指数・マイナスは使えません）。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The canvas height (height) must be a plain whole number (no decimals, exponents or minus signs). The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-canvas-height-q160q.ofg.json",
	 "キャンバスの高さ（height）の種類が違います（整数で書いてください）。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The canvas height (height) has the wrong type (expected: a whole number). The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-canvas-too-small.ofg.json",
	 "3 番目の部品（ID：left）が右端を超えています。位置か幅を小さくしてください。元のファイル、今の配置、保存していない編集はそのままです。",
	 "Element 3 (ID: left) goes past the right edge. Move it or make it narrower. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-canvas-width--0.ofg.json",
	 "キャンバスの幅（width）は半角の整数で書いてください（小数・指数・マイナスは使えません）。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The canvas width (width) must be a plain whole number (no decimals, exponents or minus signs). The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-canvas-width-0.ofg.json",
	 "キャンバスの幅（width）は 1〜4096 にしてください。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The canvas width (width) must be between 1 and 4096. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-canvas-width-true.ofg.json",
	 "キャンバスの幅（width）の種類が違います（整数で書いてください）。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The canvas width (width) has the wrong type (expected: a whole number). The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-depth-32-unknown-field.ofg.json",
	 "項目「deep」はこの形式版にない項目です。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The member \"deep\" is not part of this format version. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-device-case.ofg.json",
	 "機器「KeyboardMouse」には対応していません（キーボード＋マウス／ゲームパッド）。元のファイル、今の配置、保存していない編集はそのままです。",
	 "Device \"KeyboardMouse\" is not supported (Keyboard + Mouse / Gamepad). The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-device-mismatch-key-on-gamepad.ofg.json",
	 "2 番目の部品（ID：lt）の入力（input）の入力「key.W」はこのレイアウトの機器では使えません。元のファイル、今の配置、保存していない編集はそのままです。",
	 "Input \"key.W\" at the input (input) of element 2 (ID: lt) does not belong to this layout's device. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-duplicate-before-bad-number.ofg.json",
	 "1 番目の部品のX 座標（x）が 2 回書かれています。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The X position (x) of element 1 is written twice. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-duplicate-id.ofg.json",
	 "2 番目の部品（ID：w）のID（id）の ID「w」がほかの部品と同じです。元のファイル、今の配置、保存していない編集はそのままです。",
	 "ID \"w\" at the ID (id) of element 2 (ID: w) is used by another element. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-duplicate-in-unknown-object.ofg.json",
	 "項目「z/k」が 2 回書かれています。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The member \"z/k\" is written twice. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-duplicate-name.ofg.json",
	 "レイアウト名（name）が 2 回書かれています。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The layout name (name) is written twice. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-duplicate-pointer-escape.ofg.json",
	 "項目「a/b~c」が 2 回書かれています。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The member \"a/b~c\" is written twice. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-element-height-0.ofg.json",
	 "1 番目の部品（ID：w）の高さ（height）は 1〜4096 にしてください。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The height (height) of element 1 (ID: w) must be between 1 and 4096. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-elements-null.ofg.json",
	 "部品の一覧（elements）の種類が違います（配列で書いてください）。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The element list (elements) has the wrong type (expected: a list (array)). The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-external-url.ofg.json",
	 "3 番目の部品（ID：left）の項目「image」はこの形式版にない項目です。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The member \"image\" of element 3 (ID: left) is not part of this format version. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-font-path.ofg.json",
	 "項目「font」はこの形式版にない項目です。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The member \"font\" is not part of this format version. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-high-surrogate-then-bmp.ofg.json",
	 "8 行 64 列目の文字列に、対になっていない \\u の文字があります。元のファイル、今の配置、保存していない編集はそのままです。",
	 "Unpaired surrogate escape at line 8, column 64. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-id-65.ofg.json",
	 "2 番目の部品（ID：aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa…）のID（id）は 1〜64 文字にしてください。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The ID (id) of element 2 (ID: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa…) must be 1 to 64 characters long. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-id-char-dot.ofg.json",
	 "2 番目の部品（ID：w.1）のID（id）の ID には半角英数字・「-」・「_」だけを使えます。元のファイル、今の配置、保存していない編集はそのままです。",
	 "IDs at the ID (id) of element 2 (ID: w.1) can only use letters, digits, \"-\" and \"_\". The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-invalid-escape.ofg.json",
	 "8 行 64 列目の文字列で「\\」の使い方が正しくありません。元のファイル、今の配置、保存していない編集はそのままです。",
	 "Invalid escape sequence at line 8, column 64. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-label-cr-escape.ofg.json",
	 "2 番目の部品（ID：space）のラベル（label）に改行・タブなどは使えません。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The label (label) of element 2 (ID: space) cannot contain line breaks, tabs or other control characters. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-label-size--1.ofg.json",
	 "1 番目の部品（ID：w）のラベルの文字サイズ（labelSize）は半角の整数で書いてください（小数・指数・マイナスは使えません）。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The label size (labelSize) of element 1 (ID: w) must be a plain whole number (no decimals, exponents or minus signs). The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-missing-device.ofg.json",
	 "機器（device）がありません。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The device (device) is missing. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-missing-element-height.ofg.json",
	 "2 番目の部品（ID：space）の高さ（height）がありません。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The height (height) of element 2 (ID: space) is missing. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-missing-elements.ofg.json",
	 "部品の一覧（elements）がありません。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The element list (elements) is missing. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-missing-height.ofg.json",
	 "キャンバスの高さ（height）がありません。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The canvas height (height) is missing. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-missing-name.ofg.json",
	 "レイアウト名（name）がありません。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The layout name (name) is missing. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-missing-width.ofg.json",
	 "キャンバスの幅（width）がありません。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The canvas width (width) is missing. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-name-65-code-points.ofg.json",
	 "レイアウト名（name）は 1〜64 文字にしてください。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The layout name (name) must be 1 to 64 characters long. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-name-newline-escape.ofg.json",
	 "レイアウト名（name）に改行・タブなどは使えません。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The layout name (name) cannot contain line breaks, tabs or other control characters. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-name-null.ofg.json",
	 "レイアウト名（name）の種類が違います（文字列で書いてください）。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The layout name (name) has the wrong type (expected: text). The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-number-01.ofg.json",
	 "8 行 73 列目の数値の書き方が正しくありません。元のファイル、今の配置、保存していない編集はそのままです。",
	 "Invalid number at line 8, column 73. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-out-bottom.ofg.json",
	 "2 番目の部品（ID：space）が下端を超えています。位置か高さを小さくしてください。元のファイル、今の配置、保存していない編集はそのままです。",
	 "Element 2 (ID: space) goes past the bottom edge. Move it or make it shorter. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-raw-newline-in-string.ofg.json",
	 "8 行 65 列目の文字列に、改行やタブがそのまま入っています。元のファイル、今の配置、保存していない編集はそのままです。",
	 "A line break or tab is written directly inside a string at line 8, column 65. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-root-array.ofg.json",
	 "ファイル全体の種類が違います（オブジェクトで書いてください）。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The file has the wrong type (expected: an object). The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-too-deep.ofg.json",
	 "2 行 42 列目の入れ子が深すぎます。元のファイル、今の配置、保存していない編集はそのままです。",
	 "Nesting is too deep at line 2, column 42. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-trailing-data.ofg.json",
	 "13 行 1 列目の後ろに余分な文字があります。元のファイル、今の配置、保存していない編集はそのままです。",
	 "Extra characters after the data at line 13, column 1. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-unknown-before-name.ofg.json",
	 "項目「zzz」はこの形式版にない項目です。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The member \"zzz\" is not part of this format version. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-unknown-input-empty.ofg.json",
	 "1 番目の部品（ID：w）の入力（input）の入力「」は登録されていません。一覧から選び直してください。元のファイル、今の配置、保存していない編集はそのままです。",
	 "Input \"\" at the input (input) of element 1 (ID: w) is not known. Choose it again from the list. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-unknown-root-field-unicode.ofg.json",
	 "項目「色」はこの形式版にない項目です。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The member \"色\" is not part of this format version. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-unknown-root-field.ofg.json",
	 "項目「theme」はこの形式版にない項目です。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The member \"theme\" is not part of this format version. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-unknown-type.ofg.json",
	 "2 番目の部品（ID：space）の種類（type）の部品の種類「gauge」には対応していません。元のファイル、今の配置、保存していない編集はそのままです。",
	 "Element type \"gauge\" at the type (type) of element 2 (ID: space) is not supported. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-utf16le-bom.ofg.json",
	 "1 行 1 列目に UTF-8 として読めない文字があります。UTF-8 で保存し直してください。元のファイル、今の配置、保存していない編集はそのままです。",
	 "Line 1, column 1 contains bytes that are not valid UTF-8. Save the file again as UTF-8. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-version-0.ofg.json",
	 "このファイルは形式版 0 です。この版が読めるのは形式版 1・2 です。新しいエディター／プラグインで開いてください。元のファイル、今の配置、保存していない編集はそのままです。",
	 "This file uses format version 0. This version reads format versions 1 and 2. Open it with a newer editor / plugin. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-version-1.0.ofg.json",
	 "形式版（formatVersion）は半角の整数で書いてください（小数・指数・マイナスは使えません）。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The format version (formatVersion) must be a plain whole number (no decimals, exponents or minus signs). The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-version-missing.ofg.json",
	 "形式版（formatVersion）がありません。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The format version (formatVersion) is missing. The original file, the current layout and your unsaved edits are unchanged."},
	{"ng-version-string.ofg.json",
	 "形式版（formatVersion）の種類が違います（整数で書いてください）。元のファイル、今の配置、保存していない編集はそのままです。",
	 "The format version (formatVersion) has the wrong type (expected: a whole number). The original file, the current layout and your unsaved edits are unchanged."},
};

void test_messages(const fs::path &root)
{
	const auto ja = read_ini(root / "data" / "locale" / "ja-JP.ini");
	const auto en = read_ini(root / "data" / "locale" / "en-US.ini");
	check(!ja.empty() && !en.empty(), "locale files readable");

	// Both languages have the same keys.
	for (const auto &kv : ja) {
		check(en.count(kv.first) == 1, "en-US.ini has " + kv.first);
	}
	for (const auto &kv : en) {
		check(ja.count(kv.first) == 1, "ja-JP.ini has " + kv.first);
	}

	std::set<std::string> missing;
	auto lookup_for = [&missing](const std::map<std::string, std::string> &m) {
		return cl::MessageLookup([&m, &missing](const std::string &key) {
			const auto it = m.find(key);
			if (it == m.end()) {
				missing.insert(key);
				return key;
			}
			return it->second;
		});
	};
	const cl::MessageLookup lja = lookup_for(ja);
	const cl::MessageLookup len = lookup_for(en);

	const fs::path samples = root / "tests" / "custom-layout" / "samples";
	for (const auto &c : kMessageCases) {
		std::string bytes;
		if (!check(read_file(samples / c.file, bytes),
			   std::string("read sample ") + c.file)) {
			continue;
		}
		const auto r = cl::parse_layout(bytes);
		if (!check(!r.ok, std::string("sample is rejected ") + c.file)) {
			continue;
		}
		const auto *data = reinterpret_cast<const uint8_t *>(bytes.data());
		const std::string gja = cl::format_layout_error(
			lja, r.error, data, bytes.size(), false);
		const std::string gen = cl::format_layout_error(
			len, r.error, data, bytes.size(), true);
		check(gja == c.ja, std::string("ja message ") + c.file +
					   "\n  got:      " + gja +
					   "\n  expected: " + c.ja);
		check(gen == c.en, std::string("en message ") + c.file +
					   "\n  got:      " + gen +
					   "\n  expected: " + c.en);
	}

	// Every error code has a message in both languages (render / io too).
	for (int i = 0;; ++i) {
		const auto code = static_cast<cl::ErrorCode>(i);
		const std::string name = cl::error_code_name(code);
		if (name.empty() || name == "unknown" || name == "UNKNOWN") {
			break;
		}
		cl::LayoutError e;
		e.code = code;
		for (const char *edge : {"right", "bottom"}) {
			e.edge = edge;
			const std::string key = cl::error_message_key(e);
			check(ja.count(key) == 1 && en.count(key) == 1,
			      "message for " + key);
		}
		if (code == cl::ErrorCode::IoWriteFailed) {
			break;
		}
	}
	for (const char *kind : {"none", "image-side", "image-bytes",
				 "source-gpu-peak", "total-gpu", "cpu-work",
				 "overflow"}) {
		const std::string key = std::string("CustomLayout.Limit.") + kind;
		check(ja.count(key) == 1, "limit text " + key);
	}
	check(missing.empty(), "every looked-up key exists" +
				       (missing.empty() ? std::string()
							: ": " + *missing.begin()));

	// Pieces used by the messages.
	check(cl::quote_file_text("a\nb\tc") == "a\\nb\\tc", "quote escapes");
	check(cl::quote_file_text(std::string(40, 'x')) ==
		      std::string(32, 'x') + "\xE2\x80\xA6",
	      "quote cuts at 32 characters");
	const std::string lc = "\xEF\xBB\xBF{\n  \"\xE3\x81\x82\": x";
	const auto pos = cl::line_column(
		reinterpret_cast<const uint8_t *>(lc.data()), lc.size(),
		lc.size() - 1);
	check(pos.line == 2 && pos.column == 8, "line/column after BOM, UTF-8");
	const auto tokens = cl::decode_json_pointer("/elements/3/a~1b~0c");
	check(tokens.size() == 3 && tokens[2] == "a/b~c", "json pointer");
	check(cl::fill_placeholders("{a}-{b}-{c}", {{"a", "1"}, {"b", "{a}"}}) ==
		      "1-{a}-{c}",
	      "placeholders are filled once");
	check(cl::describe_path(lja, "/elements/0/width", nullptr, 0) ==
		      "1 番目の部品の幅（width）",
	      "describe_path without file");
}

// ---------------------------------------------------------------------------
// Memory estimate (N05, T14)
// ---------------------------------------------------------------------------

cl::PlannedImage img(const std::string &key, uint32_t w, uint32_t h,
		     uint64_t work = 0)
{
	cl::PlannedImage p;
	p.key = key;
	p.width = w;
	p.height = h;
	p.work_bytes = work;
	return p;
}

constexpr uint64_t MiB = cl::kMiB;

void test_budget()
{
	const cl::RenderLimits &L = cl::kDefaultRenderLimits;
	check(L.max_image_side == 8192 && L.max_image_bytes == 64 * MiB &&
		      L.max_source_gpu_peak == 256 * MiB &&
		      L.max_total_gpu == 512 * MiB &&
		      L.max_cpu_work == 128 * MiB,
	      "provisional limits of stage 0 report 5.2");

	uint64_t b = 0;
	check(cl::rgba_bytes(100, 50, b) && b == 20000, "rgba bytes");
	check(!cl::rgba_bytes(0xFFFFFFFFu, 0xFFFFFFFFu, b), "rgba overflow");

	// Plain case.
	auto e = cl::estimate_render_memory({img("a", 100, 100),
					     img("b", 50, 20)},
					    {}, 0);
	check(e.ok && e.new_gpu_bytes == 44000 && e.images_to_create == 2 &&
		      e.source_peak_bytes == 44000 &&
		      e.total_gpu_bytes == 44000 && e.cpu_peak_bytes == 44000,
	      "plain estimate");

	// One side too long (checked before anything else).
	e = cl::estimate_render_memory({img("a", 10, 10), img("b", 8193, 1)},
				       {}, 0);
	check(!e.ok && e.exceeded == cl::LimitKind::ImageSide &&
		      e.needed == 8193 && e.limit == 8192 && e.image_index == 1,
	      "image side");
	e = cl::estimate_render_memory({img("a", 8192, 8192)}, {}, 0);
	check(!e.ok && e.exceeded == cl::LimitKind::ImageBytes &&
		      e.needed == 256 * MiB,
	      "image bytes (8192 x 8192)");
	e = cl::estimate_render_memory({img("a", 8192, 2048)}, {}, 0);
	check(e.ok && e.new_gpu_bytes == 64 * MiB, "image bytes at the limit");
	e = cl::estimate_render_memory({img("a", 8192, 2049)}, {}, 0);
	check(!e.ok && e.exceeded == cl::LimitKind::ImageBytes,
	      "image bytes just over");
	e = cl::estimate_render_memory({img("a", 0, 10)}, {}, 0);
	check(!e.ok && e.exceeded == cl::LimitKind::ImageSide, "empty image");

	// 4096 x 4096 canvas, one part of full size at 400 %: 16384 px side.
	const uint32_t side400 = cl::shown_pixels(4096, 400);
	e = cl::estimate_render_memory({img("bg", side400, side400)}, {}, 0);
	check(!e.ok && e.exceeded == cl::LimitKind::ImageSide,
	      "4096 square at 400 % is stopped before allocating");

	// 256 parts of 54 x 54 at 400 % (216 px): fine.
	std::vector<cl::PlannedImage> many;
	for (int i = 0; i < 256; ++i) {
		many.push_back(img("p" + std::to_string(i), 216, 216));
	}
	e = cl::estimate_render_memory(many, {}, 0);
	check(e.ok && e.images_to_create == 256 &&
		      e.new_gpu_bytes == 256ull * 216 * 216 * 4,
	      "256 parts at 400 %");

	// Old and new images live together until the new display is ready.
	const std::vector<cl::PlannedImage> old = {img("same", 1000, 1000),
						   img("old", 1000, 1000)};
	e = cl::estimate_render_memory({img("same", 1000, 1000),
					img("new", 1000, 1000)},
				       old, 0);
	check(e.ok && e.images_to_create == 1 &&
		      e.shared_gpu_bytes == 4000000 &&
		      e.new_gpu_bytes == 4000000 &&
		      e.source_peak_bytes == 12000000,
	      "shared image counted once, old kept until the switch");

	// Source peak: 4 old images of 64 MiB + a new one.
	std::vector<cl::PlannedImage> big_old;
	for (int i = 0; i < 4; ++i) {
		big_old.push_back(img("o" + std::to_string(i), 4096, 4096));
	}
	e = cl::estimate_render_memory({img("n", 16, 16)}, big_old, 0);
	check(!e.ok && e.exceeded == cl::LimitKind::SourceGpuPeak &&
		      e.needed == 256 * MiB + 1024 &&
		      e.limit == 256 * MiB,
	      "source GPU peak");
	e = cl::estimate_render_memory({img("o0", 4096, 4096)}, big_old, 0);
	check(e.ok && e.images_to_create == 0, "all shared: nothing to make");

	// Plugin total: other sources hold 500 MiB.
	e = cl::estimate_render_memory({img("a", 4096, 1024)}, {}, 500 * MiB);
	check(!e.ok && e.exceeded == cl::LimitKind::TotalGpu &&
		      e.needed == 516 * MiB && e.limit == 512 * MiB,
	      "plugin GPU total");
	e = cl::estimate_render_memory({img("a", 4096, 1024)}, {}, 496 * MiB);
	check(e.ok && e.total_gpu_bytes == 512 * MiB, "plugin total at limit");

	// CPU work: pixels wait for upload in batches of 64 MiB.
	e = cl::estimate_render_memory({img("a", 4096, 2048),
					img("b", 4096, 2048),
					img("c", 4096, 2048)},
				       {}, 0);
	check(e.ok && e.cpu_peak_bytes == 64 * MiB,
	      "CPU peak is one upload batch");
	e = cl::estimate_render_memory({img("a", 4096, 2048),
					img("b", 4096, 2047, 70 * MiB)},
				       {}, 0);
	check(!e.ok && e.exceeded == cl::LimitKind::CpuWork,
	      "CPU work limit");

	// Overflow is reported, never wrapped.
	cl::RenderLimits wide;
	wide.max_image_side = 0xFFFFFFFFu;
	e = cl::estimate_render_memory({img("a", 0xFFFFFFFFu, 0xFFFFFFFFu)},
				       {}, 0, wide);
	check(!e.ok && e.exceeded == cl::LimitKind::Overflow,
	      "overflow in image size");
	e = cl::estimate_render_memory(
		{img("a", 10, 10, std::numeric_limits<uint64_t>::max())}, {},
		0);
	check(!e.ok && e.exceeded == cl::LimitKind::Overflow,
	      "overflow in work bytes");
	e = cl::estimate_render_memory({img("a", 10, 10)}, {},
				       std::numeric_limits<uint64_t>::max());
	check(!e.ok && e.exceeded == cl::LimitKind::Overflow,
	      "overflow in plugin total");
	check(std::string(cl::limit_kind_name(cl::LimitKind::TotalGpu)) ==
		      "total-gpu",
	      "limit kind names");
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::cerr << "usage: test-custom-layout-render <project root>\n";
		return 2;
	}
	const fs::path root = fs::u8path(argv[1]);
	test_shapes(root);
	test_labels();
	test_numbers();
	test_messages(root);
	test_budget();
	std::cout << g_checks << " checks, " << g_failures << " failures ("
		  << std::size(kShapeCases) << " shape cases, "
		  << std::size(kFitCases) << " label cases, "
		  << std::size(kMessageCases) << " message cases)\n";
	return g_failures == 0 ? 0 : 1;
}
