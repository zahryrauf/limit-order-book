#pragma once
#include <cstddef>
#include <random>
#include <vector>
#include "order_book.hpp"

struct Command {
    enum class Type : std::uint8_t { Add, Cancel, Aggress };
    Type    type;
    Side    side;
    OrderId id;
    Price   price;
    Qty     qty;
};

template <class Book>
inline void apply(Book& book, const Command& c, std::uint64_t& trades) {
    if (c.type == Command::Type::Cancel) {
        book.cancelOrder(c.id);
    } else {
        book.addOrder(c.id, c.side, c.price, c.qty, [&](const Trade&) { ++trades; });
    }
}

// About 50% passive adds, 40% cancels, 10% aggressive orders. A shadow book is
// run while generating so that cancels hit orders that are actually resting.
inline std::vector<Command> makeWorkload(std::size_t n, unsigned seed = 42) {
    std::mt19937_64 rng(seed);
    auto pick = [&](std::uint64_t lo, std::uint64_t hi) {
        return std::uniform_int_distribution<std::uint64_t>(lo, hi)(rng);
    };
    OrderBook shadow(n + 1);
    std::vector<OrderId> live;
    std::vector<Command> out;
    out.reserve(n);
    OrderId next_id = 1;
    std::uint64_t trades = 0;
    constexpr Price mid = 50'000;

    while (out.size() < n) {
        const auto roll = pick(0, 99);
        const Side side = pick(0, 1) ? Side::Buy : Side::Sell;
        Command c{Command::Type::Add, side, 0, 0, 0};

        if (roll >= 50 && roll < 90) {
            OrderId target = 0;
            while (!live.empty() && target == 0) {
                const auto i = pick(0, live.size() - 1);
                if (shadow.contains(live[i])) target = live[i];
                live[i] = live.back();
                live.pop_back();
            }
            if (target != 0) {
                c = {Command::Type::Cancel, side, target, 0, 0};
                apply(shadow, c, trades);
                out.push_back(c);
                continue;
            }
        }
        c.id = next_id++;
        const Price offset = static_cast<Price>(pick(1, 50));
        if (roll >= 90) {
            c.type = Command::Type::Aggress;
            c.price = side == Side::Buy ? mid + 50 : mid - 50;
            c.qty = static_cast<Qty>(pick(50, 500));
        } else {
            c.price = side == Side::Buy ? mid - offset : mid + offset;
            c.qty = static_cast<Qty>(pick(1, 100));
        }
        apply(shadow, c, trades);
        if (shadow.contains(c.id)) live.push_back(c.id);
        out.push_back(c);
    }
    return out;
}
