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

#include <util/base.h>

#include <exception>
#include <utility>

namespace ofg {

// OBS calls our source callbacks from C code. A C++ exception that escapes
// into OBS terminates the whole process, so every callback body is run
// through one of these helpers: the error is logged and OBS keeps running.

template<typename F> void run_guarded(const char *where, F &&fn) noexcept
{
	try {
		std::forward<F>(fn)();
	} catch (const std::exception &e) {
		blog(LOG_ERROR, "[overlay-for-gamer] %s: unexpected error: %s",
		     where, e.what());
	} catch (...) {
		blog(LOG_ERROR, "[overlay-for-gamer] %s: unexpected error",
		     where);
	}
}

template<typename R, typename F>
R run_guarded(const char *where, R fallback, F &&fn) noexcept
{
	try {
		return std::forward<F>(fn)();
	} catch (const std::exception &e) {
		blog(LOG_ERROR, "[overlay-for-gamer] %s: unexpected error: %s",
		     where, e.what());
	} catch (...) {
		blog(LOG_ERROR, "[overlay-for-gamer] %s: unexpected error",
		     where);
	}
	return fallback;
}

} // namespace ofg
