#include <algorithm>  // std::clamp
#include <cstdint>
#include <deque>
#include <iostream>
#include <random>
#include <utility>    // std::pair

#include "orderbook/order_book.h"

using namespace orderbook;

int main() {
    // ---- Parameters ----
    const int kSteps = 10'000;
    const double kArrivalRate = 3.0;   // average noise orders per step (Poisson)
    const int kOrderLifetime = 20;     // steps before an unfilled noise limit order is cancelled
    const Price kMinPrice = 9000;      // wide enough for the true price to wander
    const Price kMaxPrice = 11000;

    // ---- Randomness (fixed seed: reproducible runs) ----
    std::mt19937_64 rng(42);
    std::uniform_int_distribution<int> coin(0, 1);
    std::poisson_distribution<int> arrivals(kArrivalRate);
    std::uniform_int_distribution<int> percent(0, 99);
    std::uniform_int_distribution<Price> buyOffset(-10, 2);   // buys mostly below true price
    std::uniform_int_distribution<Price> sellOffset(-2, 10);  // sells mostly above true price
    std::uniform_int_distribution<Quantity> qty(1, 10);

    // ---- State ----
    OrderBook book(kMinPrice, kMaxPrice, 100'000);
    Price truePrice = 10000;
    OrderId nextId = 1;
    std::deque<std::pair<int, OrderId>> expiries;  // (step to cancel at, order id), oldest first
    std::size_t tradeCount = 0;

    for (int step = 0; step < kSteps; ++step) {
        // 1. True price: random walk, one tick up or down.
        truePrice += coin(rng) ? 1 : -1;

        // 2. Expire noise orders whose lifetime is up.
        while (!expiries.empty() && expiries.front().first <= step) {
            book.cancel(expiries.front().second);  // returns false if it already filled: fine
            expiries.pop_front();
        }

        // 3. Noise traders: a Poisson number of new orders this step.
        int n = arrivals(rng);
        for (int i = 0; i < n; ++i) {
            Side side = coin(rng) ? Side::Buy : Side::Sell;
            Quantity q = qty(rng);
            OrderId id = nextId++;

            if (percent(rng) < 15) {  // ~15% market orders
                tradeCount += book.addMarketOrder(id, side, q).size();
            } else {                  // ~85% limit orders around the true price
                Price offset = (side == Side::Buy) ? buyOffset(rng) : sellOffset(rng);
                Price price = std::clamp(truePrice + offset, kMinPrice, kMaxPrice);
                tradeCount += book.addLimitOrder(Order{id, side, price, q}).size();
                expiries.push_back({step + kOrderLifetime, id});
            }
        }

        if (step % 1000 == 0) {
            std::cout << "step " << step
                      << "  true " << truePrice
                      << "  bid " << book.bestBid().value_or(-1)
                      << "  ask " << book.bestAsk().value_or(-1)
                      << "  trades " << tradeCount << "\n";
        }
    }

    std::cout << "final true price " << truePrice
              << ", orders sent " << (nextId - 1)
              << ", trades " << tradeCount << "\n";
}