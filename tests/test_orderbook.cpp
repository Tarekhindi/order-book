// Minimal self-contained test runner: no external test framework needed.
#include "orderbook/OrderBook.hpp"

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using namespace ob;

static int failures = 0;

#define CHECK(cond)                                                                 \
    do {                                                                            \
        if (!(cond)) {                                                              \
            std::cerr << "  FAIL " << __FILE__ << ":" << __LINE__ << "  " #cond "\n"; \
            ++failures;                                                             \
        }                                                                           \
    } while (0)

template <typename F>
static bool throws(F f) {
    try { f(); } catch (const std::invalid_argument&) { return true; }
    return false;
}

// A deliberately simple book: one vector in arrival order, scanned in full for every match.
// Slow but easy to check by eye, so the real engine is compared against it.
struct NaiveBook {
    std::vector<Order> orders;

    std::vector<Trade> add(Order in, bool market) {
        std::vector<Trade> trades;
        const bool buying = in.side == Side::Buy;
        while (in.quantity > 0) {
            auto best = orders.end();
            for (auto it = orders.begin(); it != orders.end(); ++it) {
                if (it->side == in.side) continue;
                if (!market && (buying ? it->price > in.price : it->price < in.price)) continue;
                // Strict comparison: on equal prices the earlier order wins.
                if (best == orders.end() ||
                    (buying ? it->price < best->price : it->price > best->price))
                    best = it;
            }
            if (best == orders.end()) break;
            const Quantity fill = std::min(in.quantity, best->quantity);
            trades.push_back({buying ? in.id : best->id, buying ? best->id : in.id, best->price, fill});
            in.quantity -= fill;
            best->quantity -= fill;
            if (best->quantity == 0) orders.erase(best);
        }
        if (!market && in.quantity > 0) orders.push_back(in);
        return trades;
    }

    std::vector<Order>::iterator locate(OrderId id) {
        return std::find_if(orders.begin(), orders.end(), [id](const Order& o) { return o.id == id; });
    }

    bool cancel(OrderId id) {
        auto it = locate(id);
        if (it == orders.end()) return false;
        orders.erase(it);
        return true;
    }

    bool reduce(OrderId id, Quantity quantity) {
        auto it = locate(id);
        if (it == orders.end() || quantity >= it->quantity) return false;
        if (quantity == 0) orders.erase(it);
        else it->quantity = quantity;
        return true;
    }
};

static bool sameTrades(const std::vector<Trade>& a, const std::vector<Trade>& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const Trade& x, const Trade& y) {
        return x.buyId == y.buyId && x.sellId == y.sellId && x.price == y.price &&
               x.quantity == y.quantity;
    });
}

static std::vector<std::pair<std::string, std::function<void()>>> tests = {
    {"empty book has no prices", [] {
        OrderBook b;
        CHECK(!b.bestBid() && !b.bestAsk());
        CHECK(b.size() == 0);
    }},
    {"non-crossing orders rest", [] {
        OrderBook b;
        CHECK(b.addLimit(1, Side::Buy, 99, 10).empty());
        CHECK(b.addLimit(2, Side::Sell, 101, 10).empty());
        CHECK(*b.bestBid() == 99 && *b.bestAsk() == 101);
        CHECK(b.size() == 2);
    }},
    {"crossing order trades at resting price", [] {
        OrderBook b;
        b.addLimit(1, Side::Sell, 100, 10);
        auto t = b.addLimit(2, Side::Buy, 105, 10);
        CHECK(t.size() == 1);
        CHECK(t[0].buyId == 2 && t[0].sellId == 1 && t[0].price == 100 && t[0].quantity == 10);
        CHECK(b.size() == 0);
    }},
    {"partial fill leaves remainder resting", [] {
        OrderBook b;
        b.addLimit(1, Side::Sell, 100, 4);
        auto t = b.addLimit(2, Side::Buy, 100, 10);
        CHECK(t.size() == 1 && t[0].quantity == 4);
        CHECK(*b.bestBid() == 100 && !b.bestAsk());
        CHECK(b.find(2)->quantity == 6);
    }},
    {"time priority within a price level", [] {
        OrderBook b;
        b.addLimit(1, Side::Sell, 100, 5);
        b.addLimit(2, Side::Sell, 100, 5);
        auto t = b.addLimit(3, Side::Buy, 100, 7);
        CHECK(t.size() == 2);
        CHECK(t[0].sellId == 1 && t[0].quantity == 5);
        CHECK(t[1].sellId == 2 && t[1].quantity == 2);
        CHECK(b.find(2)->quantity == 3);
    }},
    {"price priority sweeps best levels first", [] {
        OrderBook b;
        b.addLimit(1, Side::Buy, 98, 5);
        b.addLimit(2, Side::Buy, 100, 5);
        b.addLimit(3, Side::Buy, 99, 5);
        auto t = b.addLimit(4, Side::Sell, 99, 12);
        CHECK(t.size() == 2);
        CHECK(t[0].buyId == 2 && t[0].price == 100);
        CHECK(t[1].buyId == 3 && t[1].price == 99);
        CHECK(*b.bestBid() == 98 && *b.bestAsk() == 99);  // 2 left resting at 99
    }},
    {"market order fills what it can and never rests", [] {
        OrderBook b;
        b.addLimit(1, Side::Sell, 100, 3);
        b.addLimit(2, Side::Sell, 200, 3);
        auto t = b.addMarket(3, Side::Buy, 10);
        CHECK(t.size() == 2 && t[1].price == 200);
        CHECK(b.size() == 0 && !b.find(3));
    }},
    {"market sell hits bids", [] {
        OrderBook b;
        b.addLimit(1, Side::Buy, 100, 3);
        auto t = b.addMarket(2, Side::Sell, 2);
        CHECK(t.size() == 1 && t[0].buyId == 1 && t[0].sellId == 2);
        CHECK(b.find(1)->quantity == 1);
    }},
    {"cancel removes order and empty level", [] {
        OrderBook b;
        b.addLimit(1, Side::Buy, 100, 5);
        b.addLimit(2, Side::Buy, 99, 5);
        CHECK(b.cancel(1));
        CHECK(!b.cancel(1));
        CHECK(*b.bestBid() == 99);
        CHECK(!b.cancel(42));
    }},
    {"cancelled order is skipped by matching", [] {
        OrderBook b;
        b.addLimit(1, Side::Sell, 100, 5);
        b.addLimit(2, Side::Sell, 100, 5);
        b.cancel(1);
        auto t = b.addLimit(3, Side::Buy, 100, 5);
        CHECK(t.size() == 1 && t[0].sellId == 2);
    }},
    {"reduce keeps queue position, rejects increase", [] {
        OrderBook b;
        b.addLimit(1, Side::Sell, 100, 10);
        b.addLimit(2, Side::Sell, 100, 10);
        CHECK(b.reduce(1, 3));
        CHECK(!b.reduce(1, 50));
        auto t = b.addLimit(3, Side::Buy, 100, 3);
        CHECK(t.size() == 1 && t[0].sellId == 1);
        CHECK(!b.find(1));
    }},
    {"reduce to zero cancels", [] {
        OrderBook b;
        b.addLimit(1, Side::Buy, 100, 10);
        CHECK(b.reduce(1, 0));
        CHECK(b.size() == 0 && !b.bestBid());
    }},
    {"depth aggregates levels best first", [] {
        OrderBook b;
        b.addLimit(1, Side::Sell, 101, 5);
        b.addLimit(2, Side::Sell, 101, 7);
        b.addLimit(3, Side::Sell, 103, 1);
        b.addLimit(4, Side::Sell, 102, 2);
        auto d = b.depth(Side::Sell, 2);
        CHECK(d.size() == 2);
        CHECK(d[0].price == 101 && d[0].quantity == 12 && d[0].orders == 2);
        CHECK(d[1].price == 102);
    }},
    {"invalid input is rejected", [] {
        OrderBook b;
        b.addLimit(1, Side::Buy, 100, 5);
        CHECK(throws([&] { b.addLimit(1, Side::Buy, 100, 5); }));
        CHECK(throws([&] { b.addLimit(2, Side::Buy, 100, 0); }));
        CHECK(throws([&] { b.addLimit(3, Side::Buy, 0, 5); }));
        CHECK(throws([&] { b.addMarket(1, Side::Sell, 5); }));
        CHECK(b.size() == 1);
    }},
    {"random orders match the naive book exactly", [] {
        std::mt19937_64 rng(7);  // fixed seed so a failure can be reproduced
        auto pick = [&rng](std::uint64_t lo, std::uint64_t hi) { return lo + rng() % (hi - lo + 1); };
        for (int session = 0; session < 50; ++session) {
            OrderBook real;
            NaiveBook naive;
            for (OrderId id = 1; id <= 1000; ++id) {
                const auto action = pick(0, 99);
                const Side side = pick(0, 1) ? Side::Buy : Side::Sell;
                const Price price = static_cast<Price>(pick(95, 105));
                const Quantity qty = pick(1, 50);
                const OrderId target = pick(1, id);
                bool same = true;
                if (action < 60)
                    same = sameTrades(real.addLimit(id, side, price, qty),
                                      naive.add({id, side, price, qty}, false));
                else if (action < 70)
                    same = sameTrades(real.addMarket(id, side, qty),
                                      naive.add({id, side, 0, qty}, true));
                else if (action < 85)
                    same = real.cancel(target) == naive.cancel(target);
                else
                    same = real.reduce(target, qty - 1) == naive.reduce(target, qty - 1);
                CHECK(same);
                CHECK(real.size() == naive.orders.size());
                if (!same) return;
            }
            for (const Order& o : naive.orders) {
                const auto found = real.find(o.id);
                CHECK(found && found->quantity == o.quantity && found->price == o.price);
            }
        }
    }},
};

int main() {
    for (auto& [name, test] : tests) {
        const int before = failures;
        test();
        std::cout << (failures == before ? "[ OK ] " : "[FAIL] ") << name << "\n";
    }
    std::cout << "\n" << tests.size() << " tests, " << failures << " failed checks\n";
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
