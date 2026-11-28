#include <chrono>
#include <cstdint>
#include <iostream>
#include <random>
#include <vector>

#include "orderbook/order_book.h"

using namespace orderbook;

// One pre-generated operation for the benchmark to replay.
enum class OpType { Limit, Market, Cancel };

struct Op {
    OpType type;
    Order order;       // used by Limit and Market (Market ignores the price)
    OrderId cancelId;  // used by Cancel
};

// Build a realistic, reproducible stream of operations.
std::vector<Op> generateOps(std::size_t count, std::uint64_t seed) {
    std::mt19937_64 rng(seed);  // fixed seed: identical stream every run

    std::uniform_int_distribution<int> percent(0, 99);
    std::uniform_int_distribution<int> coin(0, 1);
    std::uniform_int_distribution<Price> buyOffset(-50, 5);   // buys mostly below mid, a few cross
    std::uniform_int_distribution<Price> sellOffset(-5, 50);  // sells mostly above mid, a few cross
    std::uniform_int_distribution<Quantity> limitQty(1, 100);
    std::uniform_int_distribution<Quantity> marketQty(1, 20);

    const Price mid = 10000;
    std::vector<Op> ops;
    ops.reserve(count);  // allocate once, not a million times
    OrderId nextId = 1;

    for (std::size_t i = 0; i < count; ++i) {
        int roll = percent(rng);

        if (roll < 60 || nextId == 1) {  // ~60% limit orders (and always first, so cancels have targets)
            Side side = coin(rng) ? Side::Buy : Side::Sell;
            Price price = mid + (side == Side::Buy ? buyOffset(rng) : sellOffset(rng));
            ops.push_back({OpType::Limit, Order{nextId++, side, price, limitQty(rng)}, 0});
        }
        else if (roll < 95) {  // ~35% cancels of a random earlier order
            std::uniform_int_distribution<OrderId> pick(1, nextId - 1);
            ops.push_back({OpType::Cancel, Order{}, pick(rng)});
        }
        else {  // ~5% market orders
            Side side = coin(rng) ? Side::Buy : Side::Sell;
            ops.push_back({OpType::Market, Order{nextId++, side, 0, marketQty(rng)}, 0});
        }
    }
    return ops;
}

int main() {
    const std::size_t N = 1'000'000;
    std::vector<Op> ops = generateOps(N, 42);

    OrderBook book;
    std::size_t tradeCount = 0;  // using the results stops the compiler skipping the work

    auto start = std::chrono::steady_clock::now();

    for (const Op& op : ops) {
        switch (op.type) {
            case OpType::Limit:
                tradeCount += book.addLimitOrder(op.order).size();
                break;
            case OpType::Market:
                tradeCount += book.addMarketOrder(op.order.id, op.order.side, op.order.quantity).size();
                break;
            case OpType::Cancel:
                book.cancel(op.cancelId);
                break;
        }
    }

    auto end = std::chrono::steady_clock::now();
    double seconds = std::chrono::duration<double>(end - start).count();

    std::cout << "Operations: " << N << "\n";
    std::cout << "Trades:     " << tradeCount << "\n";
    std::cout << "Time:       " << seconds << " s\n";
    std::cout << "Throughput: " << (N / seconds) / 1e6 << " million ops/sec\n";
}