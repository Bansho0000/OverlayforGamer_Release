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

#include "logic/custom-layout-budget.hpp"

#include <limits>
#include <unordered_set>

namespace ofg::custom_layout {

namespace {

constexpr uint64_t kMax = std::numeric_limits<uint64_t>::max();

bool mul(uint64_t a, uint64_t b, uint64_t &out)
{
	if (a != 0 && b > kMax / a) {
		return false;
	}
	out = a * b;
	return true;
}

bool add(uint64_t a, uint64_t b, uint64_t &out)
{
	if (b > kMax - a) {
		return false;
	}
	out = a + b;
	return true;
}

RenderEstimate fail(RenderEstimate e, LimitKind kind, uint64_t needed,
		    uint64_t limit, size_t index = 0)
{
	e.ok = false;
	e.exceeded = kind;
	e.needed = needed;
	e.limit = limit;
	e.image_index = index;
	return e;
}

} // namespace

const char *limit_kind_name(LimitKind kind)
{
	switch (kind) {
	case LimitKind::None:
		return "none";
	case LimitKind::ImageSide:
		return "image-side";
	case LimitKind::ImageBytes:
		return "image-bytes";
	case LimitKind::SourceGpuPeak:
		return "source-gpu-peak";
	case LimitKind::TotalGpu:
		return "total-gpu";
	case LimitKind::CpuWork:
		return "cpu-work";
	case LimitKind::Overflow:
		return "overflow";
	}
	return "unknown";
}

bool rgba_bytes(uint32_t width, uint32_t height, uint64_t &out)
{
	uint64_t px = 0;
	return mul(width, height, px) && mul(px, 4, out);
}

RenderEstimate estimate_render_memory(const std::vector<PlannedImage> &new_images,
				      const std::vector<PlannedImage> &old_images,
				      uint64_t other_gpu_bytes,
				      const RenderLimits &limits)
{
	RenderEstimate e;

	std::unordered_set<std::string> old_keys;
	old_keys.reserve(old_images.size());
	uint64_t old_bytes = 0;
	for (const auto &img : old_images) {
		uint64_t b = 0;
		if (!rgba_bytes(img.width, img.height, b) ||
		    !add(old_bytes, b, old_bytes)) {
			return fail(e, LimitKind::Overflow, kMax, 0);
		}
		old_keys.insert(img.key);
	}

	// 1-2: every image on its own.
	for (size_t i = 0; i < new_images.size(); ++i) {
		const PlannedImage &img = new_images[i];
		const uint32_t side = img.width > img.height ? img.width
							      : img.height;
		if (img.width == 0 || img.height == 0 ||
		    side > limits.max_image_side) {
			return fail(e, LimitKind::ImageSide, side,
				    limits.max_image_side, i);
		}
		uint64_t b = 0;
		if (!rgba_bytes(img.width, img.height, b)) {
			return fail(e, LimitKind::Overflow, kMax, 0, i);
		}
		if (b > limits.max_image_bytes) {
			return fail(e, LimitKind::ImageBytes, b,
				    limits.max_image_bytes, i);
		}
	}

	// 3-5: totals. Shared images are already on the GPU (old set).
	uint64_t pending = 0;
	uint64_t cpu_peak = 0;
	for (size_t i = 0; i < new_images.size(); ++i) {
		const PlannedImage &img = new_images[i];
		uint64_t b = 0;
		rgba_bytes(img.width, img.height, b); // checked above
		if (old_keys.count(img.key) != 0) {
			if (!add(e.shared_gpu_bytes, b, e.shared_gpu_bytes)) {
				return fail(e, LimitKind::Overflow, kMax, 0, i);
			}
			continue;
		}
		++e.images_to_create;
		if (!add(e.new_gpu_bytes, b, e.new_gpu_bytes) ||
		    !add(pending, b, pending)) {
			return fail(e, LimitKind::Overflow, kMax, 0, i);
		}
		uint64_t now = 0;
		if (!add(pending, img.work_bytes, now)) {
			return fail(e, LimitKind::Overflow, kMax, 0, i);
		}
		if (now > cpu_peak) {
			cpu_peak = now;
		}
		if (pending >= limits.upload_batch_bytes) {
			pending = 0; // sent to the GPU, CPU copy freed
		}
	}
	e.cpu_peak_bytes = cpu_peak;

	if (!add(old_bytes, e.new_gpu_bytes, e.source_peak_bytes) ||
	    !add(other_gpu_bytes, e.source_peak_bytes, e.total_gpu_bytes)) {
		return fail(e, LimitKind::Overflow, kMax, 0);
	}
	if (e.source_peak_bytes > limits.max_source_gpu_peak) {
		return fail(e, LimitKind::SourceGpuPeak, e.source_peak_bytes,
			    limits.max_source_gpu_peak);
	}
	if (e.total_gpu_bytes > limits.max_total_gpu) {
		return fail(e, LimitKind::TotalGpu, e.total_gpu_bytes,
			    limits.max_total_gpu);
	}
	if (e.cpu_peak_bytes > limits.max_cpu_work) {
		return fail(e, LimitKind::CpuWork, e.cpu_peak_bytes,
			    limits.max_cpu_work);
	}
	e.ok = true;
	return e;
}

} // namespace ofg::custom_layout
