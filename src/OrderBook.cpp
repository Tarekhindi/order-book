#include "orderbook/OrderBook.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace ob {

template <typename Book, typename Crosses>
void OrderBook::match(Order& incoming, Book& book, Crosses crosses, std::vector<Trade>& trades) {
    while (incoming.quantity > 0 && !book.empty()) {
        auto level = book.begin();
        if (!crosses(level->first)) break;

        Queue& queue = level->second;
        while (incoming.quantity > 0 && !queue.empty()) {
            Order& resting = queue.front();
            const Quantity fill = std::min(incoming.quantity, resting.quantity);
            const bool buying = incoming.side == Side::Buy;
            trades.push_back({buying ? incoming.id : resting.id,
                              buying ? resting.id : incoming.id, resting.price, fill});
            incoming.quantity -= fill;
            resting.quantity -= fill;
            if (resting.quantity == 0) {
                index_.erase(resting.id);
                queue.pop_front();
            }
        }
        if (queue.empty()) book.erase(level);
    }
}

template <typename Book>
void OrderBook::rest(Book& book, const Order& order) {
    Queue& queue = book[order.price];
    queue.push_back(order);
    index_.emplace(order.id, Locator{order.side, order.price, std::prev(queue.end())});
}

std::vector<Trade> OrderBook::addLimit(OrderId id, Side side, Price price, Quantity quantity) {
    if (quantity == 0) throw std::invalid_argument("quantity must be positive");
    if (price <= 0) throw std::invalid_argument("price must be positive");
    if (index_.count(id)) throw std::invalid_argument("duplicate order id");

    Order order{id, side, price, quantity};
    std::vector<Trade> trades;
    if (side == Side::Buy) {
        match(order, asks_, [price](Price ask) { return ask <= price; }, trades);
        if (order.quantity > 0) rest(bids_, order);
    } else {
        match(order, bids_, [price](Price bid) { return bid >= price; }, trades);
        if (order.quantity > 0) rest(asks_, order);
    }
    return trades;
}

std::vector<Trade> OrderBook::addMarket(OrderId id, Side side, Quantity quantity) {
    if (quantity == 0) throw std::invalid_argument("quantity must be positive");
    if (index_.count(id)) throw std::invalid_argument("duplicate order id");

    Order order{id, side, side == Side::Buy ? std::numeric_limits<Price>::max() : 0, quantity};
    std::vector<Trade> trades;
    auto any = [](Price) { return true; };
    if (side == Side::Buy) match(order, asks_, any, trades);
    else match(order, bids_, any, trades);
    return trades;
}

bool OrderBook::cancel(OrderId id) {
    auto found = index_.find(id);
    if (found == index_.end()) return false;
    const Locator& loc = found->second;

    auto erase = [&](auto& book) {
        auto level = book.find(loc.price);
        level->second.erase(loc.it);
        if (level->second.empty()) book.erase(level);
    };
    if (loc.side == Side::Buy) erase(bids_);
    else erase(asks_);

    index_.erase(found);
    return true;
}

bool OrderBook::reduce(OrderId id, Quantity newQuantity) {
    auto found = index_.find(id);
    if (found == index_.end()) return false;
    Order& order = *found->second.it;
    if (newQuantity >= order.quantity) return false;
    if (newQuantity == 0) return cancel(id);
    order.quantity = newQuantity;
    return true;
}

std::optional<Price> OrderBook::bestBid() const {
    if (bids_.empty()) return std::nullopt;
    return bids_.begin()->first;
}

std::optional<Price> OrderBook::bestAsk() const {
    if (asks_.empty()) return std::nullopt;
    return asks_.begin()->first;
}

std::optional<Order> OrderBook::find(OrderId id) const {
    auto found = index_.find(id);
    if (found == index_.end()) return std::nullopt;
    return *found->second.it;
}

template <typename Book>
std::vector<Level> OrderBook::levelsOf(const Book& book, std::size_t levels) {
    std::vector<Level> out;
    for (auto it = book.begin(); it != book.end() && out.size() < levels; ++it) {
        Quantity total = 0;
        for (const Order& o : it->second) total += o.quantity;
        out.push_back({it->first, total, it->second.size()});
    }
    return out;
}

std::vector<Level> OrderBook::depth(Side side, std::size_t levels) const {
    return side == Side::Buy ? levelsOf(bids_, levels) : levelsOf(asks_, levels);
}

}  // namespace ob
