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

// Shared tests of the custom layout format (stage 1 of the custom layout
// editor). Reads the same samples and expected results as the Web test
// (web/tests/layout-format.test.js):
//   tests/custom-layout/expected.json, tests/custom-layout/samples/
// and checks the shared data in data/custom/ (inputs, themes, templates).
// Usage: test-custom-layout-format <project root>

#include "input/input-state.hpp"
#include "logic/custom-layout-format.hpp"
#include "logic/custom-layout-json.hpp"
#include "logic/display-name-logic.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace cl = ofg::custom_layout;
using cl::JsonValue;

namespace {

int g_failures = 0;
int g_checks = 0;

void fail(const std::string &where, const std::string &what)
{
	std::cerr << "[FAIL] " << where << ": " << what << "\n";
	++g_failures;
}

bool check(bool condition, const std::string &where, const std::string &what)
{
	++g_checks;
	if (!condition) {
		fail(where, what);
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

bool read_json_file(const fs::path &path, JsonValue &out)
{
	std::string bytes;
	if (!read_file(path, bytes)) {
		fail(path.u8string(), "cannot read");
		return false;
	}
	cl::JsonReadResult r = cl::read_json_document(
		reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size(),
		false);
	if (!r.ok) {
		fail(path.u8string(), std::string("not JSON: ") +
					      cl::error_code_name(r.error.code));
		return false;
	}
	out = std::move(r.root);
	return true;
}

const std::string &str(const JsonValue *v)
{
	static const std::string empty;
	return v && v->kind == JsonValue::Kind::String ? v->text : empty;
}

uint32_t num(const JsonValue *v)
{
	return v && v->kind == JsonValue::Kind::Number
		       ? static_cast<uint32_t>(std::stoul(v->text))
		       : 0;
}

bool boolean(const JsonValue *v)
{
	return v && v->kind == JsonValue::Kind::Bool && v->boolean;
}

cl::LayoutOptions options_of(const JsonValue &c)
{
	cl::LayoutOptions options;
	if (const JsonValue *o = c.find("options")) {
		options.allow_empty_elements =
			boolean(o->find("allowEmptyElements"));
	}
	return options;
}

// The "layout" objects of expected.json, in the C++ form.
cl::Layout layout_from_json(const JsonValue &j)
{
	cl::Layout layout;
	layout.format_version = num(j.find("formatVersion"));
	layout.name = str(j.find("name"));
	cl::device_from_name(str(j.find("device")), layout.device);
	if (const JsonValue *style = j.find("style")) {
		layout.style = str(style);
	}
	if (const JsonValue *color = j.find("color")) {
		layout.color = str(color);
	}
	layout.width = num(j.find("width"));
	layout.height = num(j.find("height"));
	for (const JsonValue &e : j.find("elements")->items) {
		cl::LayoutElement el;
		el.id = str(e.find("id"));
		el.type = str(e.find("type"));
		if (const JsonValue *sh = e.find("shape")) {
			el.has_shape = true;
			el.shape = str(sh);
		}
		el.input = str(e.find("input"));
		el.label = str(e.find("label"));
		if (const JsonValue *size = e.find("labelSize")) {
			el.has_label_size = true;
			el.label_size = num(size);
		}
		el.x = num(e.find("x"));
		el.y = num(e.find("y"));
		el.width = num(e.find("width"));
		el.height = num(e.find("height"));
		layout.elements.push_back(el);
	}
	return layout;
}

std::string describe(const cl::LayoutError &e)
{
	std::ostringstream s;
	s << cl::error_code_name(e.code) << " ("
	  << cl::error_category_name(cl::error_category(e.code)) << ") path=";
	if (e.has_path) {
		s << "\"" << e.path << "\"";
	} else {
		s << "null";
	}
	s << " offset=";
	if (e.has_offset) {
		s << e.offset;
	} else {
		s << "null";
	}
	if (!e.edge.empty()) {
		s << " edge=" << e.edge;
	}
	return s.str();
}

std::string describe_expected(const JsonValue &e)
{
	cl::LayoutError x;
	std::ostringstream s;
	s << str(e.find("code")) << " (" << str(e.find("category"))
	  << ") path=";
	const JsonValue *path = e.find("path");
	if (path && path->kind == JsonValue::Kind::String) {
		s << "\"" << path->text << "\"";
	} else {
		s << "null";
	}
	s << " offset=";
	const JsonValue *offset = e.find("offset");
	if (offset && offset->kind == JsonValue::Kind::Number) {
		s << offset->text;
	} else {
		s << "null";
	}
	if (const JsonValue *edge = e.find("edge")) {
		s << " edge=" << edge->text;
	}
	return s.str();
}

bool error_matches(const cl::LayoutError &actual, const JsonValue &expected,
		   bool compare_offset)
{
	if (str(expected.find("code")) != cl::error_code_name(actual.code)) {
		return false;
	}
	if (str(expected.find("category")) !=
	    cl::error_category_name(cl::error_category(actual.code))) {
		return false;
	}
	const JsonValue *path = expected.find("path");
	const bool want_path = path && path->kind == JsonValue::Kind::String;
	if (want_path != actual.has_path ||
	    (want_path && path->text != actual.path)) {
		return false;
	}
	if (compare_offset) {
		const JsonValue *offset = expected.find("offset");
		const bool want_offset =
			offset && offset->kind == JsonValue::Kind::Number;
		if (want_offset != actual.has_offset ||
		    (want_offset && std::stoull(offset->text) != actual.offset)) {
			return false;
		}
	}
	const JsonValue *edge = expected.find("edge");
	if ((edge ? edge->text : std::string()) != actual.edge) {
		return false;
	}
	return true;
}

bool case_bytes(const fs::path &samples, const JsonValue &c, std::string &out)
{
	if (const JsonValue *file = c.find("file")) {
		return read_file(samples / fs::u8path(file->text), out);
	}
	const JsonValue *gen = c.find("generate");
	if (!gen) {
		return false;
	}
	std::string base;
	if (!read_file(samples / fs::u8path(str(gen->find("base"))), base)) {
		return false;
	}
	const size_t total = std::stoull(gen->find("totalBytes")->text);
	out.clear();
	if (boolean(gen->find("bom"))) {
		out += "\xEF\xBB\xBF";
	}
	out += base;
	if (out.size() > total) {
		return false;
	}
	out.append(total - out.size(), ' ');
	return true;
}

void test_samples(const fs::path &root, int &accepted, int &rejected,
		  int &writer_cases)
{
	const fs::path dir = root / "tests" / "custom-layout";
	const fs::path samples = dir / "samples";
	JsonValue expected;
	if (!read_json_file(dir / "expected.json", expected)) {
		return;
	}
	check(num(expected.find("maxFileBytes")) == cl::kMaxFileBytes,
	      "expected.json", "maxFileBytes differs from kMaxFileBytes");

	for (const JsonValue &c : expected.find("cases")->items) {
		const std::string name = str(c.find("name"));
		std::string bytes;
		if (!case_bytes(samples, c, bytes)) {
			fail(name, "cannot read the sample");
			continue;
		}
		const cl::LayoutOptions options = options_of(c);
		const cl::ParseResult r = cl::parse_layout(bytes, options);
		if (str(c.find("expect")) == "reject") {
			++rejected;
			const JsonValue &want = *c.find("error");
			if (r.ok) {
				fail(name, "accepted, expected " +
						   describe_expected(want));
				continue;
			}
			check(error_matches(r.error, want, true), name,
			      "got " + describe(r.error) + ", expected " +
				      describe_expected(want));
			continue;
		}

		++accepted;
		if (!check(r.ok, name, "rejected: " + describe(r.error))) {
			continue;
		}
		const cl::Layout want = layout_from_json(*c.find("layout"));
		check(cl::layouts_equal(r.layout, want), name,
		      "layout differs from expected.json");

		// Writer: canonical bytes, no BOM.
		std::string canonical;
		read_file(samples / fs::u8path(str(c.find("canonical"))),
			  canonical);
		const cl::WriteResult w = cl::write_layout(r.layout, options);
		if (!check(w.ok, name, "write failed: " + describe(w.error))) {
			continue;
		}
		check(w.bytes == canonical, name,
		      "written bytes differ from the canonical file");
		check(w.bytes.compare(0, 3, "\xEF\xBB\xBF") != 0, name,
		      "written bytes start with a BOM");
		// Round trip: read -> write -> read keeps every value, the
		// order and whether labelSize is there.
		const cl::ParseResult again = cl::parse_layout(w.bytes, options);
		check(again.ok && cl::layouts_equal(again.layout, r.layout),
		      name, "round trip changed the layout");
		const cl::WriteResult w2 = cl::write_layout(again.layout, options);
		check(w2.ok && w2.bytes == w.bytes, name,
		      "second write differs");
	}

	for (const JsonValue &c : expected.find("writeCases")->items) {
		++writer_cases;
		const std::string name = str(c.find("name"));
		const cl::WriteResult w = cl::write_layout(
			layout_from_json(*c.find("layout")), options_of(c));
		if (w.ok) {
			fail(name, "writer accepted an invalid layout");
			continue;
		}
		check(error_matches(w.error, *c.find("error"), false), name,
		      "got " + describe(w.error) + ", expected " +
			      describe_expected(*c.find("error")));
	}
	for (const JsonValue &c : expected.find("writeAcceptCases")->items) {
		++writer_cases;
		const std::string name = str(c.find("name"));
		const cl::WriteResult w = cl::write_layout(
			layout_from_json(*c.find("layout")), options_of(c));
		std::string canonical;
		read_file(samples / fs::u8path(str(c.find("canonical"))),
			  canonical);
		check(w.ok && w.bytes == canonical, name,
		      "writer output differs from the canonical file");
	}
}

void test_templates(const fs::path &root, int &count)
{
	const fs::path dir = root / "data" / "custom" / "templates";
	JsonValue index;
	if (!read_json_file(dir / "index.json", index)) {
		return;
	}
	for (const JsonValue &t : index.find("templates")->items) {
		++count;
		const std::string file = str(t.find("file"));
		std::string bytes;
		if (!check(read_file(dir / fs::u8path(file), bytes), file,
			   "cannot read")) {
			continue;
		}
		const cl::ParseResult r = cl::parse_layout(bytes);
		if (!check(r.ok, file, "template rejected: " + describe(r.error))) {
			continue;
		}
		check(str(t.find("device")) == cl::device_name(r.layout.device),
		      file, "device differs from index.json");
		check(!str(t.find("name")->find("ja")).empty() &&
			      !str(t.find("name")->find("en")).empty(),
		      file, "template name needs ja and en");
		const cl::WriteResult w = cl::write_layout(r.layout);
		check(w.ok && w.bytes == bytes, file,
		      "template is not in the canonical form");
	}
}

void test_inputs(const fs::path &root, int &count)
{
	JsonValue doc;
	if (!read_json_file(root / "data" / "custom" / "inputs.json", doc)) {
		return;
	}
	size_t table_count = 0;
	const cl::InputInfo *table = cl::input_table(table_count);
	const auto &items = doc.find("inputs")->items;
	check(items.size() == table_count, "inputs",
	      "data/custom/inputs.json has " + std::to_string(items.size()) +
		      " inputs, custom-layout-inputs.cpp has " +
		      std::to_string(table_count));
	for (size_t i = 0; i < items.size() && i < table_count; ++i) {
		++count;
		const std::string id = str(items[i].find("id"));
		const std::string device = str(items[i].find("device"));
		check(id == table[i].id &&
			      device == cl::device_name(table[i].device),
		      "inputs", "entry " + std::to_string(i) + " (" + id +
					"/" + device + ") differs from the C++ table");
		// Every input must be one the plugin can show as a button or stick.
		const ofg::InputRef ref = ofg::resolve_input_ref(id);
		const bool supported_kind =
			ref.kind == ofg::InputRefKind::Button ||
			ref.kind == ofg::InputRefKind::WheelUp ||
			ref.kind == ofg::InputRefKind::WheelDown ||
			ref.kind == ofg::InputRefKind::PadButton ||
			ref.kind == ofg::InputRefKind::PadTrigger ||
			ref.kind == ofg::InputRefKind::PadStick;
		check(supported_kind, "inputs",
		      id + " is not a supported input of the plugin");
		const bool is_pad = ref.kind == ofg::InputRefKind::PadButton ||
				    ref.kind == ofg::InputRefKind::PadTrigger ||
				    ref.kind == ofg::InputRefKind::PadStick;
		check(is_pad == (device == "gamepad"), "inputs",
		      id + " has the wrong device");
		const JsonValue *name = items[i].find("name");
		check(name && !str(name->find("ja")).empty() &&
			      !str(name->find("en")).empty(),
		      "inputs", id + " needs a ja and en name");
	}
}

void test_themes(const fs::path &root, int &count)
{
	JsonValue doc;
	if (!read_json_file(root / "data" / "custom" / "themes.json", doc)) {
		return;
	}
	const std::map<std::string, size_t> expected_counts = {
		{"standard", 34}, {"liquid-glass", 19}};
	const fs::path skins = root / "data" / "skins";
	for (const JsonValue &style : doc.find("styles")->items) {
		const std::string id = str(style.find("id"));
		const auto &colors = style.find("colors")->items;
		const auto want = expected_counts.find(id);
		check(want != expected_counts.end() &&
			      colors.size() == want->second,
		      "themes", id + ": " + std::to_string(colors.size()) +
					" colours");
		const bool glass = id == "liquid-glass";

		// Every free skin of this style is either a source or excluded
		// because it lacks one of the style's variables.
		std::set<std::string> listed;
		for (const char *key : {"sourceSkins", "excludedSkins"}) {
			for (const JsonValue &s : style.find(key)->items) {
				listed.insert(s.text);
			}
		}
		std::set<std::string> on_disk;
		for (const auto &entry : fs::directory_iterator(skins)) {
			const std::string name = entry.path().filename().u8string();
			const bool is_glass =
				name.size() > 13 &&
				name.compare(name.size() - 13, 13,
					     "-liquid-glass") == 0;
			if (entry.is_directory() && name != "history-basic" &&
			    is_glass == glass) {
				on_disk.insert(name);
			}
		}
		check(listed == on_disk, "themes",
		      id + ": source / excluded skins do not match data/skins");

		std::vector<std::string> vars;
		for (const JsonValue &v : style.find("vars")->items) {
			vars.push_back(v.text);
		}
		for (const JsonValue &skin : style.find("sourceSkins")->items) {
			const fs::path theme_dir = skins / fs::u8path(skin.text) /
						   "themes";
			size_t files = 0;
			for (const auto &entry :
			     fs::directory_iterator(theme_dir)) {
				files += entry.path().extension() == ".json";
			}
			check(files == colors.size(), "themes",
			      skin.text + ": number of theme files differs");
			for (const JsonValue &color : colors) {
				++count;
				const std::string cid = str(color.find("id"));
				const std::string where =
					skin.text + "/themes/" + cid + ".json";
				JsonValue src;
				if (!read_json_file(theme_dir /
							    fs::u8path(cid + ".json"),
						    src)) {
					continue;
				}
				const std::string ja =
					str(color.find("name")->find("ja"));
				check(ja == str(src.find("name")), where,
				      "Japanese name differs");
				check(str(color.find("name")->find("en")) ==
					      ofg::theme_display_name(cid, ja,
								      "en-US"),
				      where,
				      "English name differs from display-name-logic");
				const JsonValue *src_vars = src.find("vars");
				const JsonValue *got = color.find("vars");
				check(got->keys.size() == vars.size(), where,
				      "wrong number of variables");
				for (const std::string &var : vars) {
					check(src_vars && src_vars->find(var) &&
						      got->find(var) &&
						      src_vars->find(var)->text ==
							      got->find(var)->text,
					      where, "value of " + var + " differs");
				}
			}
		}
		// Order: default first, then by id (as the plugin lists themes).
		for (size_t i = 0; i + 1 < colors.size(); ++i) {
			const std::string a = str(colors[i].find("id"));
			const std::string b = str(colors[i + 1].find("id"));
			check(i == 0 ? a == "default" && b != "default" : a < b,
			      "themes", id + ": colour order");
		}
	}
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::cerr << "usage: test-custom-layout-format <project root>\n";
		return 2;
	}
	const fs::path root = fs::u8path(argv[1]);
	int accepted = 0, rejected = 0, writer_cases = 0, templates = 0,
	    inputs = 0, theme_checks = 0;
	test_samples(root, accepted, rejected, writer_cases);
	test_templates(root, templates);
	test_inputs(root, inputs);
	test_themes(root, theme_checks);

	std::cout << "samples: " << accepted << " accepted, " << rejected
		  << " rejected; writer cases: " << writer_cases
		  << "; templates: " << templates << "; inputs: " << inputs
		  << "; theme colours checked: " << theme_checks
		  << "; checks: " << g_checks << "\n";
	if (accepted + rejected == 0 || templates == 0 || inputs == 0 ||
	    theme_checks == 0) {
		std::cerr << "[FAIL] nothing was tested\n";
		return 1;
	}
	if (g_failures > 0) {
		std::cerr << g_failures << " failure(s)\n";
		return 1;
	}
	std::cout << "all custom layout tests passed\n";
	return 0;
}
