// Throughput benchmark: a random mix of limit orders, market orders and cancels.
#include "orderbook/OrderBook.hpp"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <random>
#include <vector>

using namespace ob;

int main(int argc, char** argv) {
    const std::size_t n = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 1'000'000;

    std::mt19937_64 rng(42);  // fixed seed so runs are comparable
    std::uniform_int_distribution<int> action(0, 99), price(9'900, 10'100), qty(1, 100);
    std::bernoulli_distribution buy(0.5);

    OrderBook book;
    std::vector<OrderId> live;
    std::size_t trades = 0, cancels = 0;

    const auto start = std::chrono::steady_clock::now();
    for (OrderId id = 1; id <= n; ++id) {
        const int a = action(rng);
        const Side side = buy(rng) ? Side::Buy : Side::Sell;
        if (a < 70) {
            trades += book.addLimit(id, side, price(rng), qty(rng)).size();
            live.push_back(id);
        } else if (a < 80) {
            trades += book.addMarket(id, side, qty(rng)).size();
        } else if (!live.empty()) {
            const std::size_t i = rng() % live.size();
            cancels += book.cancel(live[i]);
            live[i] = live.back();
            live.pop_back();
        }
    }
    const double secs =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

    std::cout << n << " operations in " << secs * 1000 << " ms\n"
              << static_cast<long>(n / secs) << " ops/sec, "
              << secs * 1e9 / n << " ns/op\n"
              << trades << " trades, " << cancels << " cancels, " << book.size()
              << " orders resting\n";
}
