<div align="center">

# Limit Order Book

**The matching engine at the heart of a stock exchange, in modern C++17.**

[![CI](https://github.com/Tarekhindi/order-book/actions/workflows/ci.yml/badge.svg)](https://github.com/Tarekhindi/order-book/actions/workflows/ci.yml)
![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus&logoColor=white)
![Dependencies: none](https://img.shields.io/badge/dependencies-none-2ea44f)
[![License: MIT](https://img.shields.io/badge/license-MIT-8250df)](LICENSE)

<img src="docs/matching.svg" alt="A buy order for 100 at 10150 takes all 80 for sale at 10100, and the remaining 20 become the new best buy at 10150" width="860">

</div>

Every time someone buys a share, something has to decide who sells it to them, at what price, and who was first in line. That something is an order book. The rules fit in one sentence, but making them fast, fair and exactly right is where it gets interesting.

This project is my take on it: small enough to read in one sitting, with no libraries to hide behind.

## At a glance

| | |
|---|---|
| ⚡ **Fast** | Around 8 million operations per second on one thread of a laptop |
| ⚖️ **Fair** | Strict price-time priority: best price first, then earliest arrival |
| 🔍 **Checked** | 50,000 random operations replayed against a simple reference book, comparing every trade |
| 🧼 **Clean** | Tests also run with AddressSanitizer and UndefinedBehaviorSanitizer |

It supports **limit** and **market** orders, **cancelling**, **reducing** an order without losing its place in the queue, and **market depth** at each price.

## Try it

You need CMake 3.16+ and a C++17 compiler.

```bash
git clone https://github.com/Tarekhindi/order-book.git
cd order-book
cmake -B build && cmake --build build -j

./build/ob examples/session.txt               # a short trading session
ctest --test-dir build --output-on-failure    # the tests
./build/ob_bench                              # the benchmark
```

Or run `./build/ob` and type orders yourself:

```
limit sell 1 10100 50
limit sell 2 10100 30
limit buy 3 10150 100
TRADE buy=3 sell=1 price=10100 qty=50
TRADE buy=3 sell=2 price=10100 qty=30
```

Order 1 fills before order 2 because it arrived first, and the buyer pays 10100 even though they offered 10150.

<details>
<summary><b>All commands</b></summary>

```
limit  <buy|sell> <id> <price> <qty>
market <buy|sell> <id> <qty>
cancel <id>
reduce <id> <qty>
book   [levels]
```

</details>

## How it works

```mermaid
flowchart LR
    I(["Index: order ID to place in queue"])
    subgraph Asks["Sells, lowest price first"]
        A1["Price 10100"] --> Q1["Order 1, 50 left"] --> Q2["Order 2, 30 left"]
        A2["Price 10200"] --> Q3["Order 3, 20 left"]
    end
    I -.-> Q1
    I -.-> Q2
    I -.-> Q3
```

Each side is a sorted map of prices, and each price holds a first-in, first-out queue of orders. A hash index points straight at every waiting order, so finding one never means searching a queue.

| Operation | Cost |
|---|---|
| Best buy or sell price | O(1) |
| Fill a waiting order | O(1) |
| Add an order | O(log P), where P is the number of price levels |
| Cancel an order | O(1) average to find it, O(log P) to reach its price level |

## Decisions worth explaining

**Prices are whole numbers.** A `double` cannot store 0.1 exactly, so two prices that should match might not. Counting in pence removes the problem.

**Each queue is a linked list.** `std::vector` is usually faster to read, but removing an order would move the others and break the index's pointers to them. `std::list` keeps them stable, at the cost of one allocation per order.

**You can shrink an order, but not grow it.** Otherwise someone could hold a place at the front with a tiny order and make it huge at the last moment.

## The bug that looked like a very rich customer

Entering a quantity of `-5` used to place an order for **18,446,744,073,709,551,611** shares. Quantities are unsigned, and C++ reads `-5` into an unsigned number by wrapping it round instead of failing. The input parser now rejects the minus sign before it reads the number.

## How it is tested

Fourteen tests cover specific rules, such as time priority and partial fills. The fifteenth takes a different approach: it sends random operations to this engine and to a [deliberately simple version](tests/test_orderbook.cpp) that scans a plain list every time. The simple one is slow but easy to check by eye, and the two must agree on every trade.

## Benchmark

One million operations over about 200 price levels: 70% limit orders, 10% market orders and 20% cancels. Built with `-O2` and run on one thread of an Apple M5 laptop.

```
1000000 operations in 125.55 ms
7964967 ops/sec, 125.55 ns/op
```

This measures the engine alone. A real exchange also has networking, storage and recovery to deal with.

## What's next

- [ ] Immediate-or-cancel and fill-or-kill orders
- [ ] A memory pool, to avoid an allocation for every order
- [ ] Replaying a real market data feed

---

<div align="center">

[Tarek Hindi](https://www.linkedin.com/in/tarekhindi), Computer Science student at King's College London

</div>
