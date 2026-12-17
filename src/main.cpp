#include <algorithm>
#include <chrono>
#include <cstdio>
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
    std::printf("%-22s p50 %llu ns   p99 %llu ns   p99.9 %llu ns   max %llu ns\n",
                name, at(0.50), at(0.99), at(0.999),
                static_cast<unsigned long long>(v.back()));
}

int main() {
    constexpr std::size_t N = 1'000'000;
    const auto commands = makeWorkload(N);
    std::uint64_t trades = 0;

    // Throughput: no per-order clock calls.
    {
        OrderBook book;
        const auto start = Clock::now();
        for (const auto& c : commands) apply(book, c, trades);
        const double secs = static_cast<double>(ns(Clock::now() - start)) / 1e9;
        std::printf("orders %zu, trades %llu\n", N, static_cast<unsigned long long>(trades));
        std::printf("throughput             %.2f million orders/sec\n", N / secs / 1e6);
    }

    // Cost of the two clock calls on their own, to read the latencies against.
    std::vector<std::uint64_t> overhead(N), latency(N);
    for (auto& x : overhead) {
        const auto start = Clock::now();
        x = ns(Clock::now() - start);
    }

    OrderBook book;
    for (std::size_t i = 0; i < N; ++i) {
        const auto start = Clock::now();
        apply(book, commands[i], trades);
        latency[i] = ns(Clock::now() - start);
    }
    report("timer overhead", overhead);
    report("order latency", latency);
}
