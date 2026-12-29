#pragma once

#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ob {

using OrderId = std::uint64_t;
using Price = std::int64_t;     // integer ticks (e.g. pence), never floating point
using Quantity = std::uint64_t;

enum class Side { Buy, Sell };

struct Order {
    OrderId id;
    Side side;
    Price price;
    Quantity quantity;  // remaining quantity
};

struct Trade {
    OrderId buyId;
    OrderId sellId;
    Price price;  // always the resting order's price
    Quantity quantity;
};

struct Level {
    Price price;
    Quantity quantity;  // total resting quantity at this price
    std::size_t orders;
};

// Limit order book with price-time priority matching.
// add/cancel are O(log P) for P price levels; cancel finds the order in O(1).
class OrderBook {
public:
    // Matches a limit order; any unfilled remainder rests on the book.
    // Throws std::invalid_argument on a duplicate id, zero quantity or non-positive price.
    std::vector<Trade> addLimit(OrderId id, Side side, Price price, Quantity quantity);

    // Matches a market order against the book; any unfilled remainder is discarded.
    std::vector<Trade> addMarket(OrderId id, Side side, Quantity quantity);

    // Returns false if the id is not resting on the book.
    bool cancel(OrderId id);

    // Reduces a resting order's quantity in place, keeping its queue position.
    // Increasing quantity would jump the queue, so it is rejected (returns false).
    bool reduce(OrderId id, Quantity newQuantity);

    std::optional<Price> bestBid() const;
    std::optional<Price> bestAsk() const;
    std::optional<Order> find(OrderId id) const;
    std::size_t size() const { return index_.size(); }

    // Top `levels` price levels on one side, best price first.
    std::vector<Level> depth(Side side, std::size_t levels) const;

private:
    using Queue = std::list<Order>;
    using Bids = std::map<Price, Queue, std::greater<>>;  // highest first
    using Asks = std::map<Price, Queue, std::less<>>;     // lowest first

    struct Locator {
        Side side;
        Price price;
        Queue::iterator it;
    };

    template <typename Book, typename Crosses>
    void match(Order& incoming, Book& book, Crosses crosses, std::vector<Trade>& trades);

    template <typename Book>
    void rest(Book& book, const Order& order);

    template <typename Book>
    static std::vector<Level> levelsOf(const Book& book, std::size_t levels);

    Bids bids_;
    Asks asks_;
    std::unordered_map<OrderId, Locator> index_;
};

}  // namespace ob
