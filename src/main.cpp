#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "workload.hpp"

using Clock = std::chrono::steady_clock;

static std::uint64_t ns(Clock::duration d) {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(d).count());
}

static void report(const char* name, std::vector<std::uint64_t>& v) {
    std::sort(v.begin(), v.end());
    auto at = [&](double p) {
        return static_cast<unsigned long long>(v[static_cast<std::size_t>(v.size() * p)]);
    };
    std::printf("  %-16s p50 %llu ns   p99 %llu ns   p99.9 %llu ns   max %llu ns\n",
                name, at(0.50), at(0.99), at(0.999),
                static_cast<unsigned long long>(v.back()));
}

template <class Book>
void bench(const char* name, const std::vector<Command>& commands) {
    const std::size_t N = commands.size();
    std::uint64_t trades = 0;
    std::printf("%s\n", name);

    // Throughput: no per-order clock calls.
    {
        Book book(1'000'000, 100'000, N + 1);
        const auto start = Clock::now();
        for (const auto& c : commands) apply(book, c, trades);
        const double secs = static_cast<double>(ns(Clock::now() - start)) / 1e9;
        std::printf("  orders %zu, trades %llu\n", N, static_cast<unsigned long long>(trades));
        std::printf("  throughput       %.2f million orders/sec\n", static_cast<double>(N) / secs / 1e6);
    }

    // Per-order latency; the clock reading itself is timed separately.
    std::vector<std::uint64_t> overhead(N), latency(N);
    for (auto& x : overhead) {
        const auto start = Clock::now();
        x = ns(Clock::now() - start);
    }
    Book book(1'000'000, 100'000, N + 1);
    for (std::size_t i = 0; i < N; ++i) {
        const auto start = Clock::now();
        apply(book, commands[i], trades);
        latency[i] = ns(Clock::now() - start);
    }
    report("timer overhead", overhead);
    report("order latency", latency);
}

// Optional argument: workload seed (default 42).
int main(int argc, char** argv) {
    const unsigned seed = argc > 1 ? static_cast<unsigned>(std::strtoul(argv[1], nullptr, 10)) : 42;
    const auto commands = makeWorkload(1'000'000, seed);
    bench<OrderBook>("OrderBook (hash map ids)", commands);
    bench<FastOrderBook>("FastOrderBook (array ids)", commands);
}
