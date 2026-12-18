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

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Memory estimate for drawing a custom layout (requirements N05 and
// chapter 7 "描画用メモリの判定"; design: Docs/custom-layout/stage0-report.md
// chapter 5). Everything is checked BEFORE any image is rasterized or any
// texture is created. Pure 64-bit integer arithmetic with overflow checks.
// No OBS headers here.

namespace ofg::custom_layout {

constexpr uint64_t kMiB = 1024ull * 1024ull;

// All limits in one place (stage 0 report, section 5.2). Confirmed without
// change by the measurements of 2026-12-17 (stage4-recheck.md, chapter 4).
struct RenderLimits {
	uint32_t max_image_side = 8192;           // px, one side of one image
	uint64_t max_image_bytes = 64 * kMiB;     // one RGBA image
	uint64_t max_source_gpu_peak = 256 * kMiB; // one source, old + new
	uint64_t max_total_gpu = 512 * kMiB;      // the whole plugin
	uint64_t max_cpu_work = 128 * kMiB;       // CPU memory of one update
	// Prepared pixels are sent to the GPU whenever this much is waiting.
	uint64_t upload_batch_bytes = 64 * kMiB;
	// Smallest label font size that is still drawn (shown px).
	double min_label_px = 6.0;
};

inline constexpr RenderLimits kDefaultRenderLimits{};

// One image the update needs. Images with the same key are the same image
// (shared); give each key only once in a list.
struct PlannedImage {
	std::string key;
	uint32_t width = 0;
	uint32_t height = 0;
	// Extra CPU memory while making this image (rasterizer buffers).
	uint64_t work_bytes = 0;
};

enum class LimitKind {
	None,
	ImageSide,     // width or height above max_image_side
	ImageBytes,    // one image above max_image_bytes
	SourceGpuPeak, // this source (old + new images) above the limit
	TotalGpu,      // other sources + this source above the limit
	CpuWork,       // CPU memory of the update above the limit
	Overflow,      // a size calculation overflowed 64 bits
};

const char *limit_kind_name(LimitKind kind);

struct RenderEstimate {
	bool ok = false;
	LimitKind exceeded = LimitKind::None;
	// When !ok: what was needed and the limit it went over (bytes, or px
	// for ImageSide). `image_index` is the index into new_images.
	uint64_t needed = 0;
	uint64_t limit = 0;
	size_t image_index = 0;

	uint64_t new_gpu_bytes = 0;    // images to create (not shared)
	uint64_t shared_gpu_bytes = 0; // images reused from the old set
	uint64_t source_peak_bytes = 0;
	uint64_t total_gpu_bytes = 0;
	uint64_t cpu_peak_bytes = 0;
	size_t images_to_create = 0;
};

// Bytes of one RGBA image; false on overflow.
bool rgba_bytes(uint32_t width, uint32_t height, uint64_t &out);

// new_images: every image the new display needs, in the order they will be
// made. old_images: the images of the display shown now (kept until the
// new one is ready). Images in both lists (same key) are reused, counted
// once and not made again. other_gpu_bytes: GPU memory the other sources
// of the plugin hold now.
//
// Checks, in this order: image side, image bytes (both per new image),
// source GPU peak (old + new to create), plugin GPU total (other + peak),
// CPU work (pixels waiting for upload in batches of upload_batch_bytes +
// the work buffer of the image being made).
RenderEstimate estimate_render_memory(
	const std::vector<PlannedImage> &new_images,
	const std::vector<PlannedImage> &old_images, uint64_t other_gpu_bytes,
	const RenderLimits &limits = kDefaultRenderLimits);

} // namespace ofg::custom_layout
