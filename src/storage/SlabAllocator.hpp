#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

namespace kv {

/**
 * Fixed-block slab allocator with 5 size classes (32B..1024B) for O(1) allocation
 * without hitting global malloc locks on every request.
 */
class SlabAllocator {
public:
    static constexpr std::array<size_t, 5> SIZE_CLASSES = {32, 64, 128, 256, 1024};

    explicit SlabAllocator(size_t blocksPerClass = 4096)
        : blocksPerClass_(blocksPerClass) {
        for (size_t c = 0; c < SIZE_CLASSES.size(); ++c) {
            const size_t blockSize = SIZE_CLASSES[c];
            arenas_[c].resize(blockSize * blocksPerClass_);
            freeLists_[c].reserve(blocksPerClass_);
            for (size_t i = blocksPerClass_; i > 0; --i) {
                freeLists_[c].push_back(arenas_[c].data() + (i - 1) * blockSize);
            }
        }
    }

    void* allocate(size_t bytes) {
        const int cls = classForSize(bytes);
        if (cls < 0) {
            fallbackAllocs_.fetch_add(1, std::memory_order_relaxed);
            return ::operator new(bytes);
        }

        std::lock_guard<std::mutex> lock(classMutexes_[static_cast<size_t>(cls)]);
        auto& freeList = freeLists_[static_cast<size_t>(cls)];
        if (freeList.empty()) {
            fallbackAllocs_.fetch_add(1, std::memory_order_relaxed);
            return ::operator new(bytes);
        }
        uint8_t* ptr = freeList.back();
        freeList.pop_back();
        poolHits_.fetch_add(1, std::memory_order_relaxed);
        return ptr;
    }

    void deallocate(void* ptr, size_t bytes) {
        if (!ptr) return;
        const int cls = classForSize(bytes);
        if (cls < 0) {
            ::operator delete(ptr);
            return;
        }
        auto* bytePtr = static_cast<uint8_t*>(ptr);
        const auto& arena = arenas_[static_cast<size_t>(cls)];
        if (bytePtr >= arena.data() && bytePtr < arena.data() + arena.size()) {
            std::lock_guard<std::mutex> lock(classMutexes_[static_cast<size_t>(cls)]);
            freeLists_[static_cast<size_t>(cls)].push_back(bytePtr);
            return;
        }
        ::operator delete(ptr);
    }

    uint64_t poolHits() const { return poolHits_.load(std::memory_order_relaxed); }
    uint64_t fallbackAllocs() const { return fallbackAllocs_.load(std::memory_order_relaxed); }

private:
    size_t blocksPerClass_;
    std::array<std::vector<uint8_t>, 5> arenas_;
    std::array<std::vector<uint8_t*>, 5> freeLists_;
    std::array<std::mutex, 5> classMutexes_;
    std::atomic<uint64_t> poolHits_{0};
    std::atomic<uint64_t> fallbackAllocs_{0};

    static int classForSize(size_t bytes) {
        for (size_t i = 0; i < SIZE_CLASSES.size(); ++i) {
            if (bytes <= SIZE_CLASSES[i]) return static_cast<int>(i);
        }
        return -1;
    }
};

} // namespace kv
