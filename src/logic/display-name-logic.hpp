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

#include <string>

namespace ofg {

// Skins and colours only have Japanese names. When OBS is shown in another
// language, these make an English name from the skin / theme id instead, e.g.
// "fps-wide-liquid-glass" -> "Keyboard + Mouse Wide (Liquid Glass)" and
// "dark-blue" -> "Dark Blue". The name is returned as is when OBS is in
// Japanese, when it has no Japanese (or Chinese) characters, or when the id is
// not plain ASCII. `locale` is the OBS locale, e.g. "ja-JP".
std::string skin_display_name(const std::string &id, const std::string &name,
			      const std::string &locale);
std::string theme_display_name(const std::string &id, const std::string &name,
			       const std::string &locale);

// The English name made from an id: "cyber-white" -> "Cyber White" (also
// used for a design key when no design name can be taken from a skin name).
std::string title_case_id(const std::string &id);

} // namespace ofg
