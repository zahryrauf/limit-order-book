// Proves the matching path does not touch the heap.
#include <cstdio>
#include <cstdlib>
#include <new>
#include "workload.hpp"

static std::size_t allocations = 0;

void* operator new(std::size_t n) {
    ++allocations;
    if (void* p = std::malloc(n)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

int main() {
    const auto commands = makeWorkload(200'000);
    OrderBook book;
    std::uint64_t trades = 0;
    const std::size_t before = allocations;
    for (const auto& c : commands) apply(book, c, trades);
    const std::size_t used = allocations - before;
    std::printf("heap allocations while trading: %zu (trades: %llu)\n",
                used, static_cast<unsigned long long>(trades));
    return used == 0 && trades > 0 ? 0 : 1;
}
