// Command-line front end: reads orders from stdin (or a file) and prints trades.
//
//   limit  <buy|sell> <id> <price> <qty>
//   market <buy|sell> <id> <qty>
//   cancel <id>
//   reduce <id> <qty>
//   book   [levels]
//   # comment
#include "orderbook/OrderBook.hpp"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

using namespace ob;

static Side parseSide(const std::string& s) {
    if (s == "buy") return Side::Buy;
    if (s == "sell") return Side::Sell;
    throw std::invalid_argument("side must be buy or sell");
}

// Reading "-5" straight into an unsigned type wraps to a huge number, so check the sign first.
static bool readUnsigned(std::istream& in, std::uint64_t& out) {
    return (in >> std::ws) && in.peek() != '-' && (in >> out);
}

static void printBook(const OrderBook& book, std::size_t levels) {
    auto asks = book.depth(Side::Sell, levels);
    auto bids = book.depth(Side::Buy, levels);
    std::cout << "  ---- ASKS ----\n";
    for (auto it = asks.rbegin(); it != asks.rend(); ++it)
        std::cout << "  " << std::setw(8) << it->price << "  x " << std::setw(6) << it->quantity
                  << "  (" << it->orders << ")\n";
    std::cout << "  ---- BIDS ----\n";
    for (const auto& l : bids)
        std::cout << "  " << std::setw(8) << l.price << "  x " << std::setw(6) << l.quantity
                  << "  (" << l.orders << ")\n";
}

static void printTrades(const std::vector<Trade>& trades) {
    for (const auto& t : trades)
        std::cout << "TRADE buy=" << t.buyId << " sell=" << t.sellId << " price=" << t.price
                  << " qty=" << t.quantity << "\n";
}

static void run(std::istream& in) {
    OrderBook book;
    std::string line;
    int lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        std::istringstream words(line);
        std::string cmd;
        if (!(words >> cmd) || cmd[0] == '#') continue;
        try {
            std::string side;
            OrderId id{};
            Price price{};
            Quantity qty{};
            if (cmd == "limit" && words >> side && readUnsigned(words, id) &&
                words >> price && readUnsigned(words, qty)) {
                printTrades(book.addLimit(id, parseSide(side), price, qty));
            } else if (cmd == "market" && words >> side &&
                       readUnsigned(words, id) && readUnsigned(words, qty)) {
                printTrades(book.addMarket(id, parseSide(side), qty));
            } else if (cmd == "cancel" && readUnsigned(words, id)) {
                std::cout << (book.cancel(id) ? "CANCELLED " : "UNKNOWN ") << id << "\n";
            } else if (cmd == "reduce" && readUnsigned(words, id) &&
                       readUnsigned(words, qty)) {
                std::cout << (book.reduce(id, qty) ? "REDUCED " : "REJECTED ") << id << "\n";
            } else if (cmd == "book") {
                std::size_t levels = 5;
                words >> levels;
                printBook(book, levels);
            } else {
                throw std::invalid_argument("bad command: " + line);
            }
        } catch (const std::exception& e) {
            std::cerr << "line " << lineNo << ": " << e.what() << "\n";
        }
    }
}

int main(int argc, char** argv) {
    if (argc > 1) {
        std::ifstream file(argv[1]);
        if (!file) {
            std::cerr << "cannot open " << argv[1] << "\n";
            return 1;
        }
        run(file);
    } else {
        run(std::cin);
    }
}
