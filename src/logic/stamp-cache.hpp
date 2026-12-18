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
#include <unordered_map>
#include <unordered_set>
#include <utility>

// Remembers what was read from a file, keyed by the file's path, together
// with a "stamp" of the file (last write time and size). A remembered value
// is used only while the stamp is the same, so a changed file is read again
// (0.6.0, A3: the skin list does not parse every layout.json each time).
//
// No OBS headers here (the test test-skin-catalog-logic checks it). There is
// no lock inside: the user of the cache holds its own mutex.

namespace ofg {

struct FileStamp {
	int64_t write_time = 0; // file clock ticks (only compared, never shown)
	uint64_t size = 0;

	bool operator==(const FileStamp &o) const
	{
		return write_time == o.write_time && size == o.size;
	}
	bool operator!=(const FileStamp &o) const { return !(*this == o); }
};

template<typename Value> class StampCache {
public:
	// The value stored for key when its stamp equals stamp, else nullptr.
	// The pointer is valid until the cache is next changed.
	const Value *find(const std::string &key, const FileStamp &stamp) const
	{
		const auto it = entries_.find(key);
		if (it == entries_.end() || it->second.stamp != stamp) {
			return nullptr;
		}
		return &it->second.value;
	}

	// Stores (or replaces) the value for key.
	void put(const std::string &key, const FileStamp &stamp, Value value)
	{
		Entry &e = entries_[key];
		e.stamp = stamp;
		e.value = std::move(value);
	}

	// Forgets every key that is not in keys (files that were not found
	// this time).
	void keep_only(const std::unordered_set<std::string> &keys)
	{
		for (auto it = entries_.begin(); it != entries_.end();) {
			if (keys.count(it->first) == 0) {
				it = entries_.erase(it);
			} else {
				++it;
			}
		}
	}

	void clear() { entries_.clear(); }

	size_t size() const { return entries_.size(); }

private:
	struct Entry {
		FileStamp stamp;
		Value value{};
	};
	std::unordered_map<std::string, Entry> entries_;
};

} // namespace ofg
