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

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Look of one button of the free custom-layout styles ("standard" and
// "liquid-glass") as an SVG built for the size the button is shown at
// (dynamic SVG, Docs/custom-layout/stage0-report.md chapter 4), and the
// label fitting rule. This is the same rule as the Web editor
// (web/js/editor/render.js); keep both in step. No OBS headers here.

namespace ofg::custom_layout {

constexpr double kDesignSize = 54.0;
// Below this short side (shown px) only a plain rectangle is drawn.
constexpr double kTinyPx = 3.0;
// Below this short side (shown px) the inner decorations are left out.
constexpr double kSmallPx = 8.0;

enum class ButtonStyle { Standard, LiquidGlass };
enum class ButtonShape { Rect, Circle };

// "standard" / "liquid-glass"
const char *button_style_name(ButtonStyle style);
bool button_style_from_name(std::string_view name, ButtonStyle &out);
ButtonShape button_shape_from_name(std::string_view name);

// Colour variables of the chosen colour (data/custom/themes.json).
using ColorVars = std::map<std::string, std::string>;

// Names of the variables a style needs (all must be present).
const std::vector<std::string> &button_style_vars(ButtonStyle style);

struct SvgShape {
	std::string tag; // "rect"
	// Attributes in the same order as render.js writes them.
	std::vector<std::pair<std::string, std::string>> attrs;
};

// Math.round(v * 100) / 100 written like JavaScript's String(number).
std::string format_svg_number(double v);

// Scale of the 54 px design for a button shown at W x H pixels.
double decoration_scale(double shown_w, double shown_h, double zoom);

// render.js buttonShapes(): shapes relative to the button's top left.
std::vector<SvgShape> button_shapes(ButtonStyle style, const ColorVars &vars,
				    double shown_w, double shown_h,
				    double zoom, bool pressed,
				    ButtonShape shape = ButtonShape::Rect);

// A whole SVG document of one button, W x H pixels (rasterize at scale 1).
// Returns false when a colour variable is missing or not a plain value.
bool button_svg(ButtonStyle style, const ColorVars &vars, uint32_t width_px,
		uint32_t height_px, double zoom, bool pressed,
		std::string &out_svg, ButtonShape shape = ButtonShape::Rect);

// Arcade stick geometry inside a W x H bounding box (always stays inside).
uint32_t stick_ball_diameter(uint32_t width_px, uint32_t height_px);
double stick_travel(double shown_w, double shown_h);

// Static base / gate / dust-washer SVG shapes of a stick element.
std::vector<SvgShape> stick_base_shapes(ButtonStyle style,
					const ColorVars &vars, double shown_w,
					double shown_h, double zoom);
bool stick_base_svg(ButtonStyle style, const ColorVars &vars, uint32_t width_px,
		    uint32_t height_px, double zoom, std::string &out_svg);

// True when a colour variable is safe to put into an SVG attribute
// ("#1c2333", "0.14"): only ASCII letters, digits, '#' and '.'.
bool is_plain_svg_value(std::string_view value);

// Automatic label size (logical px): 28 for one letter and 18 for words on
// a 54 px key. render.js autoLabelSize().
uint32_t auto_label_size(std::string_view label, uint32_t element_height);

enum class LabelFit { Shown, HiddenEmpty, HiddenTooSmall };

struct LabelFitResult {
	LabelFit fit = LabelFit::HiddenEmpty;
	double font_px = 0.0; // valid when Shown (1 decimal place)
};

// Width of `text` in px at font size `px`.
using MeasureFn = std::function<double(std::string_view text, double px)>;

// render.js fitLabel(): the label shrinks to fit the button shown at `zoom`;
// below `min_px` it is hidden. Saved values are never changed by this.
LabelFitResult fit_label(std::string_view label, bool has_label_size,
			 uint32_t label_size, uint32_t element_width,
			 uint32_t element_height, double zoom,
			 const MeasureFn &measure, double min_px);

// render.js approximateMeasure(): rough bold sans-serif width (for tests).
double approximate_measure(std::string_view text, double px);

// Pixel size of a part shown at scale_percent: ceil(size * scale / 100),
// at least 1 (stage 0 report 5.1).
uint32_t shown_pixels(uint32_t logical, uint32_t scale_percent);

} // namespace ofg::custom_layout
