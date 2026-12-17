# Limit Order Book

A small C++20 version of the part of an exchange that matches buyers with sellers.
Single symbol, single thread, price-time priority.

## Features

- Add, cancel and modify limit orders
- Best price first, then first come, first served
- Partial fills: unfilled quantity waits in the book
- No heap allocation while matching

## Setup

macOS (Homebrew):

```
brew install cmake googletest
```

Ubuntu / WSL2:

```
sudo apt install g++ cmake libgtest-dev
```

## Build, test, run

```
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/lob_benchmark
```

If CMake cannot find GTest on macOS:

```
rm -rf build
cmake -S . -B build -DCMAKE_PREFIX_PATH="$(brew --prefix)"
cmake --build build -j
```

## Usage

Prices are whole cents: $100.00 is `10000`.

```cpp
#include <cstdio>
#include "order_book.hpp"

int main() {
    OrderBook book;
    auto print = [](const Trade& t) {
        std::printf("trade: %u shares at %u\n", t.qty, t.price);
    };

    book.addOrder(1, Side::Sell, 10000, 10, print);  // waits
    book.addOrder(2, Side::Sell, 10100, 10, print);  // waits
    book.addOrder(3, Side::Buy, 10100, 25, print);   // buys 20, 5 wait

    book.cancelOrder(3);                             // removes the waiting 5
}
```

Output:

```
trade: 10 shares at 10000
trade: 10 shares at 10100
```

![How an incoming buy order is matched](assets/order-matching.png)

| Call | What it does |
|---|---|
| `addOrder(id, side, price, qty, onTrade)` | Trades what it can; the rest waits |
| `cancelOrder(id)` | Removes the unfilled part |
| `modifyOrder(id, price, qty, onTrade)` | Changes a waiting order; `qty` is the new remaining amount |
| `bestBid()`, `bestAsk()` | Best waiting prices (check `hasBid()`, `hasAsk()` first) |
| `volumeAt(side, price)` | Total quantity waiting at a price |

`onTrade` is optional. `addOrder` and `modifyOrder` return `Ok`, `Rejected`
(bad input, duplicate or unknown id) or `BookFull` (the unfilled part was dropped).

## Matching rules

1. The best price goes first: cheapest seller, highest buyer.
2. At the same price, the oldest order goes first.
3. The trade happens at the waiting order's price.
4. Reducing quantity keeps your place in the queue. Raising it or changing
   price moves you to the back, and a new price may trade immediately.

## Design

| Part | Choice | Why |
|---|---|---|
| Orders | 32-byte structs in a fixed pool | No allocation while matching |
| Price levels | Flat arrays with index-linked queues | Fast, cache-friendly |
| Best price | Layered bitmap | Skips empty price gaps |
| Id lookup | Flat hash map | `std::unordered_map` allocates on insert |

## Files

| Path | Contents |
|---|---|
| `include/order_book.hpp` | Matching engine |
| `include/object_pool.hpp`, `id_map.hpp`, `price_bitmap.hpp` | Data structures |
| `include/types.hpp` | Order, trade and price types |
| `include/workload.hpp` | Random order generator |
| `src/main.cpp` | Benchmark |
| `tests/` | Unit tests and allocation check |

## Testing

Unit tests run with AddressSanitizer and UndefinedBehaviorSanitizer, including
200,000 random operations compared against a simple reference book. A separate
check confirms no heap allocation during matching.

## Benchmark

| Throughput | p50 | p99 | p99.9 |
|---|---|---|---|
| 14.5M orders/sec | 143 ns | 318 ns | 719 ns |

Measured on a Mac (add your chip). 1,000,000 synthetic commands: about 50% add,
40% cancel, 10% aggressive. Latencies include clock reading (about 49 ns at p50).

## Limits

- No networking, persistence or user interface
- One symbol, one thread, limit orders only
- Prices from 1 to 99999 cents by default ($999.99)
- Up to 1,000,000 waiting orders by default
- Order ids must be unique among waiting orders
