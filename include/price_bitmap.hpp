#pragma once
#include <bit>
#include <cstddef>
#include <cstdint>
#include <vector>

// One bit per price, plus summary layers (one bit per non-zero word below), so
// finding the next occupied price costs a few word operations however big the gap.
class PriceBitmap {
public:
    static constexpr std::size_t NONE = static_cast<std::size_t>(-1);

    explicit PriceBitmap(std::size_t bits) {
        do {
            bits = (bits + 63) / 64;
            layers_.emplace_back(bits, 0);
        } while (bits > 1);
    }

    void set(std::size_t i) {
        for (auto& layer : layers_) {
            layer[i / 64] |= 1ULL << (i % 64);
            i /= 64;
        }
    }

    void clear(std::size_t i) {
        for (auto& layer : layers_) {
            layer[i / 64] &= ~(1ULL << (i % 64));
            if (layer[i / 64] != 0) return;
            i /= 64;
        }
    }

    // Lowest set bit, or NONE.
    std::size_t lowest() const {
        if (layers_.back()[0] == 0) return NONE;
        std::size_t i = 0;
        for (std::size_t l = layers_.size(); l-- > 0;) {
            i = i * 64 + static_cast<std::size_t>(std::countr_zero(layers_[l][i]));
        }
        return i;
    }

    // Highest set bit, or NONE.
    std::size_t highest() const {
        if (layers_.back()[0] == 0) return NONE;
        std::size_t i = 0;
        for (std::size_t l = layers_.size(); l-- > 0;) {
            i = i * 64 + 63 - static_cast<std::size_t>(std::countl_zero(layers_[l][i]));
        }
        return i;
    }

private:
    std::vector<std::vector<std::uint64_t>> layers_;
};
