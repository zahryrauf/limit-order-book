#include <gtest/gtest.h>
#include <list>
#include <map>
#include <random>
#include <unordered_map>
#include <vector>
#include "order_book.hpp"

namespace {
template <class B>
std::vector<Trade> add(B& b, OrderId id, Side s, Price p, Qty q) {
    std::vector<Trade> t;
    b.addOrder(id, s, p, q, [&](const Trade& x) { t.push_back(x); });
    return t;
}
}  // namespace

template <class B>
class Book : public ::testing::Test {};
using Books = ::testing::Types<OrderBook, FastOrderBook>;
TYPED_TEST_SUITE(Book, Books);

TYPED_TEST(Book, RestingUpdatesBest) {
    TypeParam b(16, 100'000, 1000);
    add(b, 1, Side::Buy, 100, 5);
    add(b, 2, Side::Sell, 105, 5);
    EXPECT_EQ(b.bestBid(), 100u);
    EXPECT_EQ(b.bestAsk(), 105u);
}

TYPED_TEST(Book, FifoAtSamePrice) {
    TypeParam b(16, 100'000, 1000);
    add(b, 1, Side::Sell, 100, 5);
    add(b, 2, Side::Sell, 100, 5);
    const auto t = add(b, 3, Side::Buy, 100, 7);
    ASSERT_EQ(t.size(), 2u);
    EXPECT_EQ(t[0].sell_order_id, 1u);
    EXPECT_EQ(t[0].qty, 5u);
    EXPECT_EQ(t[1].sell_order_id, 2u);
    EXPECT_EQ(t[1].qty, 2u);
    EXPECT_EQ(b.volumeAt(Side::Sell, 100), 3u);
}

TYPED_TEST(Book, SweepsThreeLevelsAndRestsRemainder) {
    TypeParam b(16, 100'000, 1000);
    add(b, 1, Side::Sell, 100, 5);
    add(b, 2, Side::Sell, 101, 5);
    add(b, 3, Side::Sell, 103, 5);
    const auto t = add(b, 4, Side::Buy, 103, 20);
    ASSERT_EQ(t.size(), 3u);
    EXPECT_EQ(t[0].price, 100u);
    EXPECT_EQ(t[2].price, 103u);
    EXPECT_FALSE(b.hasAsk());
    EXPECT_EQ(b.bestBid(), 103u);
    EXPECT_EQ(b.volumeAt(Side::Buy, 103), 5u);
}

TYPED_TEST(Book, CancelHeadMiddleTail) {
    for (OrderId victim = 1; victim <= 3; ++victim) {
        TypeParam b(16, 100'000, 1000);
        for (OrderId id = 1; id <= 3; ++id) add(b, id, Side::Sell, 100, 1);
        EXPECT_TRUE(b.cancelOrder(victim));
        const auto t = add(b, 9, Side::Buy, 100, 10);
        ASSERT_EQ(t.size(), 2u);
        EXPECT_EQ(t[0].sell_order_id, victim == 1 ? 2u : 1u);
        EXPECT_EQ(t[1].sell_order_id, victim == 3 ? 2u : 3u);
    }
}

TYPED_TEST(Book, CancelBestLevelMovesBest) {
    TypeParam b(16, 100'000, 1000);
    add(b, 1, Side::Buy, 99, 1);
    add(b, 2, Side::Buy, 100, 1);
    add(b, 3, Side::Sell, 105, 1);
    b.cancelOrder(2);
    b.cancelOrder(3);
    EXPECT_EQ(b.bestBid(), 99u);
    EXPECT_FALSE(b.hasAsk());
}

TYPED_TEST(Book, CancelFilledOrderDoesNothing) {
    TypeParam b(16, 100'000, 1000);
    add(b, 1, Side::Sell, 100, 5);
    add(b, 2, Side::Buy, 100, 5);
    EXPECT_FALSE(b.cancelOrder(1));
    EXPECT_FALSE(b.cancelOrder(2));
}

TYPED_TEST(Book, ModifyPriority) {
    TypeParam b(16, 100'000, 1000);
    add(b, 1, Side::Sell, 100, 5);
    add(b, 2, Side::Sell, 100, 5);
    b.modifyOrder(1, 100, 3);  // smaller: stays first
    EXPECT_EQ(add(b, 3, Side::Buy, 100, 1)[0].sell_order_id, 1u);
    b.modifyOrder(1, 100, 9);  // bigger: goes to the back
    EXPECT_EQ(add(b, 4, Side::Buy, 100, 1)[0].sell_order_id, 2u);
}

TYPED_TEST(Book, RejectsBadInput) {
    TypeParam b(16, 1000, 1000);
    EXPECT_EQ(b.addOrder(1, Side::Buy, 0, 1), Status::Rejected);
    EXPECT_EQ(b.addOrder(1, Side::Buy, 1000, 1), Status::Rejected);
    EXPECT_EQ(b.addOrder(1, Side::Buy, 10, 0), Status::Rejected);
    EXPECT_EQ(b.addOrder(1, Side::Buy, 10, 1), Status::Ok);
    EXPECT_EQ(b.addOrder(1, Side::Buy, 11, 1), Status::Rejected);
    EXPECT_EQ(b.modifyOrder(1, 5000, 1), Status::Rejected);
    EXPECT_TRUE(b.contains(1));
}

TYPED_TEST(Book, BestPriceAcrossWideGaps) {
    TypeParam b(16, 100'000, 1000);
    add(b, 1, Side::Sell, 5, 1);
    add(b, 2, Side::Sell, 99'999, 1);
    add(b, 3, Side::Buy, 1, 1);
    add(b, 4, Side::Buy, 4, 1);
    b.cancelOrder(1);
    b.cancelOrder(4);
    EXPECT_EQ(b.bestAsk(), 99'999u);
    EXPECT_EQ(b.bestBid(), 1u);
}

TYPED_TEST(Book, FullPool) {
    TypeParam b(1, 1000, 1000);
    EXPECT_EQ(b.addOrder(1, Side::Sell, 10, 1), Status::Ok);
    EXPECT_EQ(b.addOrder(2, Side::Sell, 11, 1), Status::BookFull);
    EXPECT_EQ(b.addOrder(3, Side::Buy, 10, 2), Status::Ok);  // fill frees the slot
    EXPECT_EQ(b.volumeAt(Side::Buy, 10), 1u);
}

// Random operations checked against a slow but obviously correct book.
TYPED_TEST(Book, MatchesReferenceModel) {
    struct Ref { OrderId id; Qty qty; };
    struct Loc { Side side; Price price; };
    std::map<Price, std::list<Ref>> bids, asks;
    std::unordered_map<OrderId, Loc> where;
    TypeParam book(64, 128, 1000);  // small, so ids collide and the pool fills
    std::mt19937 rng(7);

    auto side_of = [&](Side s) -> auto& { return s == Side::Buy ? bids : asks; };
    auto find = [&](OrderId id) {
        auto& q = side_of(where.at(id).side)[where.at(id).price];
        auto it = q.begin();
        while (it->id != id) ++it;
        return it;
    };
    auto cancel = [&](OrderId id) {
        if (!where.count(id)) return;
        const Loc l = where.at(id);
        side_of(l.side)[l.price].erase(find(id));
        if (side_of(l.side)[l.price].empty()) side_of(l.side).erase(l.price);
        where.erase(id);
    };
    auto submit = [&](OrderId id, Side s, Price p, Qty q, std::vector<Trade>& out) {
        auto& other = side_of(s == Side::Buy ? Side::Sell : Side::Buy);
        while (q > 0 && !other.empty()) {
            const auto lvl = s == Side::Buy ? other.begin() : std::prev(other.end());
            if (s == Side::Buy ? lvl->first > p : lvl->first < p) break;
            Ref& m = lvl->second.front();
            const Qty f = std::min(q, m.qty);
            out.push_back({s == Side::Buy ? id : m.id, s == Side::Buy ? m.id : id, lvl->first, f});
            q -= f;
            m.qty -= f;
            if (m.qty == 0) { where.erase(m.id); lvl->second.pop_front(); }
            if (lvl->second.empty()) other.erase(lvl);
        }
        if (q > 0 && where.size() < 64) {
            side_of(s)[p].push_back({id, q});
            where[id] = {s, p};
        }
    };

    for (int step = 0; step < 200'000; ++step) {
        const OrderId id = rng() % 200;
        const Side s = rng() % 2 ? Side::Buy : Side::Sell;
        const Price p = 40 + rng() % 40;
        const Qty q = 1 + rng() % 20;
        std::vector<Trade> got, want;
        auto sink = [&](const Trade& t) { got.push_back(t); };
        switch (rng() % 4) {
            case 0:
            case 1:
                if (!where.count(id)) submit(id, s, p, q, want);
                book.addOrder(id, s, p, q, sink);
                break;
            case 2:
                cancel(id);
                book.cancelOrder(id);
                break;
            default:
                if (where.count(id)) {
                    const Loc l = where.at(id);
                    const Price np = rng() % 2 ? l.price : p;
                    if (np == l.price && q <= find(id)->qty) {
                        find(id)->qty = q;
                    } else {
                        cancel(id);
                        submit(id, l.side, np, q, want);
                    }
                    book.modifyOrder(id, np, q, sink);
                }
        }
        ASSERT_EQ(got.size(), want.size()) << "step " << step;
        for (std::size_t i = 0; i < got.size(); ++i) {
            ASSERT_EQ(got[i].buy_order_id, want[i].buy_order_id) << step;
            ASSERT_EQ(got[i].sell_order_id, want[i].sell_order_id) << step;
            ASSERT_EQ(got[i].price, want[i].price) << step;
            ASSERT_EQ(got[i].qty, want[i].qty) << step;
        }
        ASSERT_EQ(book.bestBid(), bids.empty() ? 0u : bids.rbegin()->first) << step;
        ASSERT_EQ(book.bestAsk(), asks.empty() ? 128u : asks.begin()->first) << step;
        for (auto [side, m] : {std::pair{Side::Buy, &bids}, std::pair{Side::Sell, &asks}}) {
            Qty total = 0;
            if (m->count(p)) for (const Ref& r : m->at(p)) total += r.qty;
            ASSERT_EQ(book.volumeAt(side, p), total) << step;
        }
        ASSERT_EQ(book.contains(id), where.count(id) == 1) << step;
    }
}

TEST(FastBook, RejectsIdsAboveMax) {
    FastOrderBook b(16, 1000, 50);
    EXPECT_EQ(b.addOrder(51, Side::Buy, 10, 1), Status::Rejected);
    EXPECT_EQ(b.addOrder(50, Side::Buy, 10, 1), Status::Ok);
    EXPECT_FALSE(b.contains(1'000'000));
    EXPECT_FALSE(b.cancelOrder(1'000'000));
    EXPECT_EQ(b.modifyOrder(1'000'000, 10, 1), Status::Rejected);
}
