// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <optional>
#include <bit>

namespace MM3D::SunDepthExperiment {
// 0: upstream tiles; 1: accurate row prefetch; 2/3: experimental timed reuse.
// Not persisted; each launch starts with accurate row prefetch.
inline std::atomic<int> mode{1};
inline std::atomic<std::uint64_t> hits{0}, misses{0};
// Modes 4: ablation, 5/6: asynchronous snapshots (2/4 native swaps maximum age).
inline std::atomic<std::uint64_t> frame{0}, epoch{1}, issued{0}, not_ready{0}, null_reads{0};
inline constexpr std::uint32_t depth_width = 512, depth_height = 400;
inline constexpr std::uint32_t row_bytes = depth_width * 8 * 4;
inline constexpr std::uint32_t snapshot_bytes = 3 * row_bytes;

struct ReadOverride {
    std::uint32_t paddr;
    int selected;
    std::optional<std::uint32_t> value;
    bool bypass{};
};
inline thread_local ReadOverride* active_read = nullptr;
class ReadOverrideScope {
    ReadOverride* previous;
public:
    explicit ReadOverrideScope(ReadOverride& read) : previous(active_read) { active_read = &read; }
    ~ReadOverrideScope() { active_read = previous; }
};

// Inverse Morton order, then the same bottom-up row orientation as MortonCopy.
constexpr std::uint32_t LinearWordIndex(std::uint32_t byte_offset, std::uint32_t rows) {
    const auto tile = byte_offset / 256;
    const auto morton = (byte_offset % 256) / 4;
    const auto x = (morton & 1u) | ((morton >> 1) & 2u) | ((morton >> 2) & 4u);
    const auto y = ((morton >> 1) & 1u) | ((morton >> 2) & 2u) | ((morton >> 3) & 4u);
    return (rows * 8 - 1 - ((tile / (depth_width / 8)) * 8 + y)) * depth_width +
           (tile % (depth_width / 8)) * 8 + x;
}
constexpr std::uint32_t GuestDepthWord(std::uint32_t word) { return std::rotr(word, 8); }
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
