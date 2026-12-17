#pragma once
#include <cstdint>
#include <limits>

using OrderId = std::uint64_t;
using Price   = std::uint32_t;   // integer ticks: $150.25 -> 15025
using Qty     = std::uint32_t;
using Index   = std::uint32_t;

inline constexpr Index NULL_IDX = std::numeric_limits<Index>::max();

enum class Side : std::uint8_t { Buy, Sell };

// 32 bytes, so two orders share one 64-byte cache line.
struct alignas(32) Order {
    OrderId id       = 0;
    Price   price    = 0;
    Qty     qty      = 0;
    Index   prev_idx = NULL_IDX;
    Index   next_idx = NULL_IDX;
    Side    side     = Side::Buy;
};
static_assert(sizeof(Order) == 32);

struct PriceLevel {
    Qty   total_volume = 0;
    Index head_idx     = NULL_IDX;  // oldest (FIFO front)
    Index tail_idx     = NULL_IDX;  // newest (FIFO back)
};

struct Trade {
    OrderId buy_order_id;
    OrderId sell_order_id;
    Price   price;                  // always the resting order's price
    Qty     qty;
};
