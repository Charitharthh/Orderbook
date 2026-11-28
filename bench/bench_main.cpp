#include <algorithm>  // std::sort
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

// Run one operation against the book; returns the number of trades it caused.
static std::size_t runOp(OrderBook& book, const Op& op) {
    switch (op.type) {
        case OpType::Limit:
            return book.addLimitOrder(op.order).size();
        case OpType::Market:
            return book.addMarketOrder(op.order.id, op.order.side, op.order.quantity).size();
        case OpType::Cancel:
            book.cancel(op.cancelId);
            return 0;
    }
    return 0;
}

// Value at the given percentile (0-100) of an already sorted vector.
static long long percentile(const std::vector<long long>& sorted, double p) {
    std::size_t idx = static_cast<std::size_t>(p / 100.0 * (sorted.size() - 1));
    return sorted[idx];
}

int main() {
    const std::size_t N = 1'000'000;
    std::vector<Op> ops = generateOps(N, 42);

    // ---- Pass 1: throughput (one timer around the whole loop) ----
    {
        OrderBook book(9900, 10100, N);
        std::size_t tradeCount = 0;

        auto start = std::chrono::steady_clock::now();
        for (const Op& op : ops) {
            tradeCount += runOp(book, op);
        }
        auto end = std::chrono::steady_clock::now();

        double seconds = std::chrono::duration<double>(end - start).count();
        std::cout << "Operations: " << N << "\n";
        std::cout << "Trades:     " << tradeCount << "\n";
        std::cout << "Time:       " << seconds << " s\n";
        std::cout << "Throughput: " << (N / seconds) / 1e6 << " million ops/sec\n\n";
    }

    // ---- Pass 2: latency (a timer around every single operation) ----
    {
        OrderBook book(9900, 10100, N);  // fresh book: same starting state as pass 1
        std::vector<long long> latencies;
        latencies.reserve(N);
        std::size_t tradeCount = 0;

        for (const Op& op : ops) {
            auto t0 = std::chrono::steady_clock::now();
            tradeCount += runOp(book, op);
            auto t1 = std::chrono::steady_clock::now();
            latencies.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        }

        std::sort(latencies.begin(), latencies.end());

        std::cout << "Latency per operation (ns), " << tradeCount << " trades:\n";
        std::cout << "  p50   (median): " << percentile(latencies, 50.0) << "\n";
        std::cout << "  p90           : " << percentile(latencies, 90.0) << "\n";
        std::cout << "  p99           : " << percentile(latencies, 99.0) << "\n";
        std::cout << "  p99.9         : " << percentile(latencies, 99.9) << "\n";
        std::cout << "  max           : " << latencies.back() << "\n";
    }
}