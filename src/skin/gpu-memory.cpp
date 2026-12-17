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

#include "skin/gpu-memory.hpp"

#include <atomic>

namespace ofg {

namespace {
std::atomic<uint64_t> g_gpu_bytes{0};
} // namespace

void gpu_memory_add(uint64_t bytes)
{
	g_gpu_bytes.fetch_add(bytes, std::memory_order_relaxed);
}

void gpu_memory_sub(uint64_t bytes)
{
	uint64_t cur = g_gpu_bytes.load(std::memory_order_relaxed);
	uint64_t next = 0;
	do {
		next = cur >= bytes ? cur - bytes : 0;
	} while (!g_gpu_bytes.compare_exchange_weak(cur, next,
						    std::memory_order_relaxed));
}

uint64_t gpu_memory_total()
{
	return g_gpu_bytes.load(std::memory_order_relaxed);
}

} // namespace ofg
