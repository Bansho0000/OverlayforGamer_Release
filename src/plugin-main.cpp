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

#include <obs-module.h>
#include <plugin-support.h>

#include "input/input-manager.hpp"
#include "sources/input-history-source.hpp"
#include "sources/input-overlay-source.hpp"

#ifdef OFG_CUSTOM_PROTOTYPE
#include "custom-prototype-source.hpp"
#endif

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

bool obs_module_load(void)
{
	ofg::register_input_overlay_source();
	ofg::register_input_history_source();
#ifdef OFG_CUSTOM_PROTOTYPE
	ofg::register_custom_prototype_source();
#endif

	blog(LOG_INFO, "[overlay-for-gamer] loaded");
	return true;
}

void obs_module_unload(void)
{
	ofg::InputManager::instance().shutdown();
#ifdef OFG_CUSTOM_PROTOTYPE
	ofg::shutdown_custom_prototype();
#endif
	blog(LOG_INFO, "[overlay-for-gamer] unloaded");
}
