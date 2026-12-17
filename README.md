# Limit Order Book

A single-symbol, single-threaded matching engine in C++20 with price-time priority.

## Build and run

    sudo apt install g++ cmake libgtest-dev
    cmake -S . -B build
    cmake --build build -j
    ctest --test-dir build --output-on-failure   # unit tests (ASan/UBSan) + no-allocation check
    ./build/lob_benchmark

Linux hardware counters: `perf stat -e cache-misses,cache-references,instructions,cycles ./build/lob_benchmark`

## Design

| Part | Choice |
|---|---|
| Orders | 32-byte structs in a fixed pool with a free list |
| Price levels | Flat arrays, FIFO lists linked by array index |
| Best price | Layered bitmap, so empty gaps are not scanned |
| Order id lookup | Flat open-addressing hash map |
| Trades | Callback, so nothing is collected on the heap |

Memory is allocated at construction only. `no_alloc_test` checks this.

## Benchmark

Fill in from your own machine:

| Throughput | p50 | p99 | p99.9 |
|---|---|---|---|
| | | | |

Workload: 1,000,000 commands, about 50% add, 40% cancel, 10% aggressive.
Latencies include the cost of reading the clock, which the benchmark prints separately.

## Limits

- One symbol, one thread, no networking or persistence.
- Prices are 1 to `max_price - 1` ticks.
- Order ids must be unique among resting orders.
