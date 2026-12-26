#pragma once
#include <bit>
#include <cstddef>
#include <vector>
#include "types.hpp"

// OrderId -> pool index. Flat open addressing (linear probing) with
// backward-shift deletion: no tombstones and no allocation after construction.
// std::unordered_map is not used because it allocates a node on every insert,
// even after reserve().
class IdMap {
public:
    // Holds at most max_entries; the table stays at most half full.
    explicit IdMap(std::size_t max_entries, std::size_t /*max_id, unused*/ = 0)
        : slots_(std::bit_ceil(max_entries * 2 + 2)),
          mask_(slots_.size() - 1),
          shift_(64 - std::countr_zero(slots_.size())) {}

    bool accepts(OrderId) const { return true; }

    Index find(OrderId key) const {
        for (std::size_t i = home(key);; i = (i + 1) & mask_) {
            const Slot& s = slots_[i];
            if (s.value == NULL_IDX) return NULL_IDX;
            if (s.key == key) return s.value;
        }
    }

    // Precondition: key is absent and fewer than max_entries are stored.
    void insert(OrderId key, Index value) {
        std::size_t i = home(key);
        while (slots_[i].value != NULL_IDX) i = (i + 1) & mask_;
        slots_[i] = {key, value};
    }

    void erase(OrderId key) {
        std::size_t hole = home(key);
        while (true) {
            if (slots_[hole].value == NULL_IDX) return;
            if (slots_[hole].key == key) break;
            hole = (hole + 1) & mask_;
        }
        for (std::size_t j = (hole + 1) & mask_; slots_[j].value != NULL_IDX;
             j = (j + 1) & mask_) {
            // Move j back only if the hole is on its probe path.
            if (((j - home(slots_[j].key)) & mask_) >= ((j - hole) & mask_)) {
                slots_[hole] = slots_[j];
                hole = j;
            }
        }
        slots_[hole].value = NULL_IDX;
    }

private:
    struct Slot {
        OrderId key   = 0;
        Index   value = NULL_IDX;  // NULL_IDX marks an empty slot
    };

    std::size_t home(OrderId key) const {
        return static_cast<std::size_t>((key * 0x9E3779B97F4A7C15ULL) >> shift_);
    }

    std::vector<Slot> slots_;
    std::size_t mask_;
    int shift_;
};
