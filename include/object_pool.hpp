#pragma once
#include <cstddef>
#include <stdexcept>
#include <vector>
#include "types.hpp"

// Fixed pool of orders with an intrusive LIFO free list.
class OrderPool {
public:
    explicit OrderPool(std::size_t capacity) : pool_(checked(capacity)) {
        for (std::size_t i = 0; i + 1 < capacity; ++i) {
            pool_[i].next_idx = static_cast<Index>(i + 1);
        }
    }

    bool full() const { return free_head_ == NULL_IDX; }

    // Precondition: !full()
    Index acquire() {
        const Index idx = free_head_;
        free_head_ = pool_[idx].next_idx;
        pool_[idx].prev_idx = NULL_IDX;
        pool_[idx].next_idx = NULL_IDX;
        return idx;
    }

    void release(Index idx) {
        pool_[idx].next_idx = free_head_;
        free_head_ = idx;
    }

    Order& operator[](Index idx) { return pool_[idx]; }
    const Order& operator[](Index idx) const { return pool_[idx]; }

private:
    static std::size_t checked(std::size_t n) {
        if (n == 0 || n >= NULL_IDX) throw std::invalid_argument("bad pool capacity");
        return n;
    }

    std::vector<Order> pool_;
    Index free_head_ = 0;
};
