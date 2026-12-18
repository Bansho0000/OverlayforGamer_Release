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

// Approximate GPU memory (RGBA bytes of the textures) the whole plugin holds
// now: fixed skins (input display and input history) and custom layouts.
// Used only for the custom layout memory check (requirements N05); fixed
// skins are counted but never blocked by it.

namespace ofg {

void gpu_memory_add(uint64_t bytes);
void gpu_memory_sub(uint64_t bytes);
uint64_t gpu_memory_total();

} // namespace ofg
