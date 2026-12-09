# Concurrent In-Memory Key-Value Store (C++20)

**Tech Stack:** C++20, Linux POSIX Sockets, `epoll` (Edge-Triggered), `std::shared_mutex`, `std::atomic`, CMake, Docker

---

## Overview

A low-latency, multi-threaded in-memory key-value store written in **C++20** speaking the Redis Serialization Protocol (**RESP2**). Combines an edge-triggered Linux `epoll` network reactor, a 64-byte cache-line aligned sharded hash table, a zero-copy `std::string_view` parser, a fixed-block slab allocator, and a CRC-32 Write-Ahead Log.

### Key Features
* **Edge-Triggered `epoll` Reactor:** Non-blocking TCP sockets (`EPOLLET | EPOLLIN | EPOLLRDHUP`, `TCP_NODELAY`, `SO_REUSEPORT`) with `eventfd` wakeups for cross-thread response flushing.
* **Cache-Line Aligned Sharded Hash Table:** 64 shards (`alignas(64)`) protected by per-shard `std::shared_mutex` (`shared_lock` for `GET`/`EXISTS`, `unique_lock` for `SET`/`DEL`) to prevent false sharing across CPU cores.
* **Zero-Copy RESP2 Parser:** Parses pipelined, inline, and fragmented TCP buffers in-place using `std::string_view` without intermediate string allocations (`PING`, `SET`, `GET`, `DEL`, `EXISTS`, `DBSIZE`, `QUIT`).
* **Fixed-Block Slab Allocator:** Five size classes (`32B`–`1024B`) with $O(1)$ intrusive free-list reuse.
* **CRC-32 Write-Ahead Log (WAL):** Atomic sequence numbering (`std::memory_order_acq_rel`), background 10 ms batch flushing with `fdatasync()`, and startup crash-recovery replay.
* **Core-Pinned Thread Pool:** Dispatches parsed RESP commands across worker threads pinned via `pthread_setaffinity_np`.

---

## Quickstart & Build

### 1. Build, Test & Benchmark (Linux / WSL2)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/kv_bench
```

### 2. Run ThreadSanitizer (`-fsanitize=thread`) Race Check
```bash
cmake -B build-tsan -DENABLE_TSAN=ON
cmake --build build-tsan --target kv_tests -j
./build-tsan/kv_tests
```

### 3. Run Server (RESP2 Compatible on Port 6379)
```bash
./build/kv_store --port 6379 --threads 4 --wal kv_store.wal
# Or via Docker:
docker build -t concurrent-kv-store . && docker run -p 6379:6379 concurrent-kv-store
```

---

## System Architecture

```mermaid
flowchart TD
    subgraph Client_Fleet ["TCP Clients (RESP2)"]
        CLIENT["Clients / redis-cli / redis-benchmark"]
    end

    subgraph Network_Subsystem ["Edge-Triggered Reactor (epoll)"]
        LISTEN["Listening Socket (SO_REUSEPORT)"]
        EPOLL["epoll_wait Loop (EPOLLET + TCP_NODELAY)"]
        WAKEUP["eventfd Cross-Thread Wakeup"]
    end

    subgraph Worker_ThreadPool ["Core-Pinned Thread Pool"]
        WORKERS["Worker Threads (pthread_setaffinity_np)"]
    end

    subgraph Storage_Engine ["Concurrent Storage Engine"]
        PARSER["Zero-Copy RESP2 Parser (std::string_view)"]
        SHARDS["64-Shard Hash Table\n(alignas(64) + std::shared_mutex)"]
        SLAB["Fixed-Block Slab Allocator\n(32B / 64B / 128B / 256B / 1024B)"]
    end

    subgraph Durability ["Write-Ahead Log"]
        WAL["CRC-32 Append Buffer + 10ms fdatasync()"]
    end

    CLIENT -- "TCP" --> LISTEN --> EPOLL
    EPOLL -- "Batch Requests" --> WORKERS
    WORKERS --> PARSER --> SHARDS
    SHARDS -. "SET / DEL" .-> WAL
    WORKERS -- "RESP Replies" --> WAKEUP --> EPOLL
```

---

## Benchmarks & ThreadSanitizer

Measured on Ubuntu 22.04 (GCC 11.4.0, `-O3`):
* **4-Thread Mixed Workload (80% GET / 20% SET):** `29,193,685 ops/s` vs. `9,998,306 ops/s` global mutex (**2.92x speedup**).
* **8-Thread Mixed Workload:** `18,974,359 ops/s` vs. `7,180,914 ops/s` global mutex (**2.64x speedup**).
* **Zero-Copy RESP2 Parser:** `42,324,756 cmds/s`.
* **ThreadSanitizer (`-fsanitize=thread`):** All unit and `epoll` loopback tests pass with zero data-race warnings.

### Repository Layout

```text
concurrent-kv-store/
├── CMakeLists.txt
├── Dockerfile
├── src/
│   ├── main.cpp
│   ├── concurrency/   # ThreadPool (core-pinned) & SpinLock
│   ├── engine/        # CommandExecutor
│   ├── net/           # EpollReactor (EPOLLET + eventfd)
│   ├── protocol/      # Zero-copy RespParser
│   └── storage/       # ShardedTable, SlabAllocator, WalEngine
├── tests/
│   └── test_kv_store.cpp
└── benchmarks/
    └── bench_storage.cpp
```
