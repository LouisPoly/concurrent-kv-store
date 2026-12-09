#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <unordered_map>

namespace kv {

constexpr size_t CACHE_LINE_SIZE = 64;

struct StringHash {
    using is_transparent = void;
    size_t operator()(std::string_view sv) const noexcept {
        return std::hash<std::string_view>{}(sv);
    }
    size_t operator()(const std::string& s) const noexcept {
        return std::hash<std::string_view>{}(s);
    }
};

struct alignas(CACHE_LINE_SIZE) TableShard {
    mutable std::shared_mutex rwLock;
    std::unordered_map<std::string, std::string, StringHash, std::equal_to<>> map;
};

static_assert(alignof(TableShard) == CACHE_LINE_SIZE,
              "TableShard must be 64-byte cache-line aligned to prevent false sharing");
static_assert(sizeof(TableShard) % CACHE_LINE_SIZE == 0,
              "TableShard size must be a multiple of 64 bytes");

class ShardedTable {
public:
    static constexpr size_t NUM_SHARDS = 64;

    void set(std::string_view key, std::string_view value) {
        TableShard& shard = shards_[getShardIndex(key)];
        std::unique_lock<std::shared_mutex> lock(shard.rwLock);
        auto it = shard.map.find(key);
        if (it != shard.map.end()) {
            it->second.assign(value.data(), value.size());
        } else {
            shard.map.emplace(std::string(key), std::string(value));
        }
    }

    std::optional<std::string> get(std::string_view key) const {
        const TableShard& shard = shards_[getShardIndex(key)];
        std::shared_lock<std::shared_mutex> lock(shard.rwLock);
        auto it = shard.map.find(key);
        if (it == shard.map.end()) return std::nullopt;
        return it->second;
    }

    bool del(std::string_view key) {
        TableShard& shard = shards_[getShardIndex(key)];
        std::unique_lock<std::shared_mutex> lock(shard.rwLock);
        auto it = shard.map.find(key);
        if (it == shard.map.end()) return false;
        shard.map.erase(it);
        return true;
    }

    bool exists(std::string_view key) const {
        const TableShard& shard = shards_[getShardIndex(key)];
        std::shared_lock<std::shared_mutex> lock(shard.rwLock);
        return shard.map.find(key) != shard.map.end();
    }

    size_t size() const {
        size_t total = 0;
        for (const auto& shard : shards_) {
            std::shared_lock<std::shared_mutex> lock(shard.rwLock);
            total += shard.map.size();
        }
        return total;
    }

private:
    std::array<TableShard, NUM_SHARDS> shards_{};

    static size_t getShardIndex(std::string_view key) noexcept {
        return std::hash<std::string_view>{}(key) & (NUM_SHARDS - 1);
    }
};

} // namespace kv
