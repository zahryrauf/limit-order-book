#pragma once
#include <algorithm>
#include <cstddef>
#include <vector>
#include "direct_id_map.hpp"
#include "id_map.hpp"
#include "object_pool.hpp"
#include "price_bitmap.hpp"
#include "types.hpp"

enum class Status {
    Ok,
    Rejected,   // zero qty, price or id out of range, duplicate or unknown id
    BookFull    // matched what it could; the remainder was dropped
};

// Single-symbol, single-threaded limit order book with price-time priority.
// Valid prices are 1 .. max_price-1. Trades are reported through a callback,
// which must not call back into the book.
template <class Ids>
class BasicOrderBook {
public:
    // max_id only matters for the array version: ids must be 0..max_id.
    // 0 means "same as capacity".
    explicit BasicOrderBook(std::size_t capacity = 1'000'000, Price max_price = 100'000,
                            std::size_t max_id = 0)
        : max_price_(max_price), pool_(capacity), ids_(capacity, max_id ? max_id : capacity),
          bids_(max_price), asks_(max_price),
          bid_prices_(max_price), ask_prices_(max_price), best_ask_(max_price) {}

    template <class OnTrade>
    Status addOrder(OrderId id, Side side, Price price, Qty qty, OnTrade&& on_trade) {
        if (qty == 0 || !validPrice(price) || !ids_.accepts(id) || ids_.find(id) != NULL_IDX) {
            return Status::Rejected;
        }
        if (side == Side::Buy) {
            while (qty > 0 && best_ask_ <= price) {  // price < max_price_
                matchLevel(asks_[best_ask_], id, side, qty, on_trade);
                refreshBestAsk();
            }
        } else {
            while (qty > 0 && best_bid_ >= price) {  // price > 0
                matchLevel(bids_[best_bid_], id, side, qty, on_trade);
                refreshBestBid();
            }
        }
        return qty > 0 ? rest(id, side, price, qty) : Status::Ok;
    }

    Status addOrder(OrderId id, Side side, Price price, Qty qty) {
        return addOrder(id, side, price, qty, [](const Trade&) {});
    }

    // Returns false if the order is unknown (already filled or cancelled).
    bool cancelOrder(OrderId id) {
        const Index idx = ids_.find(id);
        if (idx == NULL_IDX) return false;
        const Order& order = pool_[idx];
        const Side side = order.side;
        PriceLevel& level = levels(side)[order.price];
        level.total_volume -= order.qty;
        remove(level, idx);
        // The best price moves if its level just emptied.
        if (side == Side::Buy) refreshBestBid(); else refreshBestAsk();
        return true;
    }

    // Smaller or equal qty at the same price keeps queue position.
    // Anything else is cancel + add, which loses priority and may trade.
    // new_qty == 0 cancels.
    template <class OnTrade>
    Status modifyOrder(OrderId id, Price new_price, Qty new_qty, OnTrade&& on_trade) {
        const Index idx = ids_.find(id);
        if (idx == NULL_IDX) return Status::Rejected;
        if (new_qty == 0) {
            cancelOrder(id);
            return Status::Ok;
        }
        if (!validPrice(new_price)) return Status::Rejected;  // keep the original
        Order& order = pool_[idx];
        if (new_price == order.price && new_qty <= order.qty) {
            levels(order.side)[order.price].total_volume -= order.qty - new_qty;
            order.qty = new_qty;
            return Status::Ok;
        }
        const Side side = order.side;  // copy before the slot is released
        cancelOrder(id);
        return addOrder(id, side, new_price, new_qty, on_trade);
    }

    Status modifyOrder(OrderId id, Price new_price, Qty new_qty) {
        return modifyOrder(id, new_price, new_qty, [](const Trade&) {});
    }

    bool  hasBid() const { return best_bid_ != 0; }
    bool  hasAsk() const { return best_ask_ != max_price_; }
    Price bestBid() const { return best_bid_; }  // 0 when there are no bids
    Price bestAsk() const { return best_ask_; }  // max_price when there are no asks
    bool  contains(OrderId id) const { return ids_.find(id) != NULL_IDX; }

    Qty volumeAt(Side side, Price price) const {
        if (!validPrice(price)) return 0;
        return (side == Side::Buy ? bids_ : asks_)[price].total_volume;
    }

private:
    bool validPrice(Price p) const { return p > 0 && p < max_price_; }

    std::vector<PriceLevel>& levels(Side s) { return s == Side::Buy ? bids_ : asks_; }

    template <class OnTrade>
    void matchLevel(PriceLevel& level, OrderId taker, Side side, Qty& qty, OnTrade& on_trade) {
        while (qty > 0 && level.head_idx != NULL_IDX) {
            const Index idx = level.head_idx;
            Order& maker = pool_[idx];
            const Qty fill = std::min(qty, maker.qty);
            const Trade trade{side == Side::Buy ? taker : maker.id,
                              side == Side::Buy ? maker.id : taker,
                              maker.price, fill};
            qty -= fill;
            maker.qty -= fill;
            level.total_volume -= fill;
            if (maker.qty == 0) remove(level, idx);
            on_trade(trade);
        }
    }

    // Unlink in O(1), forget the id and free the slot.
    void remove(PriceLevel& level, Index idx) {
        const Order& o = pool_[idx];
        if (o.prev_idx != NULL_IDX) pool_[o.prev_idx].next_idx = o.next_idx;
        else level.head_idx = o.next_idx;
        if (o.next_idx != NULL_IDX) pool_[o.next_idx].prev_idx = o.prev_idx;
        else level.tail_idx = o.prev_idx;
        if (level.head_idx == NULL_IDX) occupied(o.side).clear(o.price);
        ids_.erase(o.id);
        pool_.release(idx);
    }

    Status rest(OrderId id, Side side, Price price, Qty qty) {
        if (pool_.full()) return Status::BookFull;
        const Index idx = pool_.acquire();
        Order& o = pool_[idx];
        o.id = id;
        o.price = price;
        o.qty = qty;
        o.side = side;

        PriceLevel& level = levels(side)[price];
        o.prev_idx = level.tail_idx;
        if (level.tail_idx != NULL_IDX) pool_[level.tail_idx].next_idx = idx;
        else level.head_idx = idx;
        level.tail_idx = idx;
        level.total_volume += qty;
        occupied(side).set(price);

        if (side == Side::Buy) best_bid_ = std::max(best_bid_, price);
        else best_ask_ = std::min(best_ask_, price);
        ids_.insert(id, idx);
        return Status::Ok;
    }

    PriceBitmap& occupied(Side s) { return s == Side::Buy ? bid_prices_ : ask_prices_; }

    void refreshBestAsk() {
        const std::size_t p = ask_prices_.lowest();
        best_ask_ = p == PriceBitmap::NONE ? max_price_ : static_cast<Price>(p);
    }
    void refreshBestBid() {
        const std::size_t p = bid_prices_.highest();
        best_bid_ = p == PriceBitmap::NONE ? 0 : static_cast<Price>(p);
    }

    Price max_price_;
    OrderPool pool_;
    Ids ids_;
    std::vector<PriceLevel> bids_;
    std::vector<PriceLevel> asks_;
    PriceBitmap bid_prices_;
    PriceBitmap ask_prices_;
    Price best_bid_ = 0;
    Price best_ask_;
};

// Hash-map ids: any 64-bit id. Safe default.
using OrderBook = BasicOrderBook<IdMap>;
// Array ids: faster, but ids must be 0..max_id (pass max_id to the constructor).
using FastOrderBook = BasicOrderBook<DirectIdMap>;
