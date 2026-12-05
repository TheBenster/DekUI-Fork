// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <optional>

namespace MM3D::SunDepthExperiment {
// 0: upstream tiles; 1: accurate row prefetch; 2/3: experimental timed reuse.
// Not persisted; each launch starts with accurate row prefetch.
inline std::atomic<int> mode{1};
inline std::atomic<std::uint64_t> hits{0}, misses{0};
constexpr std::uint64_t LifetimeNs(int selected) {
    return selected == 2 ? 50000000ULL : selected == 3 ? 100000000ULL : 0;
}

class ReadCache {
    struct Entry {
        std::uint32_t address{}, context{}, value{};
        std::uint64_t timestamp{};
        bool valid{};
    };
    std::array<Entry, 1024> entries{};
    int previous_mode = -1;
    Entry& Slot(std::uint32_t address) {
        return entries[((address >> 2) ^ (address >> 12)) & (entries.size() - 1)];
    }
public:
    void Select(int selected) {
        if (selected != previous_mode) {
            entries = {};
            previous_mode = selected;
        }
    }
    std::optional<std::uint32_t> Find(std::uint32_t address, std::uint32_t context,
                                      std::uint64_t now, std::uint64_t lifetime) {
        const auto& e = Slot(address);
        if (lifetime && e.valid && e.address == address && e.context == context &&
            now >= e.timestamp && now - e.timestamp < lifetime) {
            return e.value;
        }
        return std::nullopt;
    }
    void Store(std::uint32_t address, std::uint32_t context, std::uint32_t value,
               std::uint64_t now) {
        Slot(address) = {address, context, value, now, true};
    }
};
} // namespace MM3D::SunDepthExperiment
