#pragma once
#include <cstddef>
#include <vector>
#include "types.hpp"

// OrderId -> pool index using the id itself as the array position.
// Fastest lookup, but needs ids in 0..max_id and uses 4 bytes per possible id,
// however few orders are waiting.
class DirectIdMap {
public:
    DirectIdMap(std::size_t /*capacity*/, std::size_t max_id) : slots_(max_id + 1, NULL_IDX) {}

    bool accepts(OrderId id) const { return id < slots_.size(); }

    Index find(OrderId key) const { return key < slots_.size() ? slots_[key] : NULL_IDX; }

    // Precondition: accepts(key) and key is absent.
    void insert(OrderId key, Index value) { slots_[key] = value; }

    void erase(OrderId key) { slots_[key] = NULL_IDX; }

private:
    std::vector<Index> slots_;
};
