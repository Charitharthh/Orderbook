#include <algorithm>  // std::clamp, std::min
#include <cmath>      // std::lround
#include <cstdint>
#include <deque>
#include <fstream>    // std::ofstream
#include <iostream>
#include <optional>
#include <random>
#include <string>     // std::stod
#include <unordered_map>
#include <utility>    // std::pair
#include <vector>

#include "orderbook/order_book.h"

using namespace orderbook;

// ---------------- Market maker strategy ----------------

struct Quotes {
    std::optional<Price> bid;  // empty = don't post a bid this step
    std::optional<Price> ask;  // empty = don't post an ask this step
};

// mid: current mid price of the book. inventory: units the maker holds (can be negative).
Quotes computeQuotes(double mid, Quantity inventory) {
    const double halfSpread = 2.0;  // ticks either side of the mid
    const double skew = 0.04;       // ticks of shift per unit of inventory
    const Quantity limit = 100;     // stop adding to a position beyond this

    Quotes q;
    double shift = -skew * static_cast<double>(inventory);
    if (inventory < limit) {q.bid = std::lround(mid - halfSpread + shift);}
    if (inventory > -limit) {q.ask = std::lround(mid + halfSpread + shift);}
    return q;
}

// ---------------- Market maker accounting ----------------

struct MakerState {
    Quantity inventory = 0;   // units held (negative = short)
    std::int64_t cash = 0;    // running cash balance, in ticks, relative to the start
};

// Update the maker if it was on either side of this trade.
// Returns the side the maker traded on, or nothing if it wasn't involved.
std::optional<Side> onTrade(const Trade& t, const std::unordered_map<OrderId, Side>& mmOrders, MakerState& mm) {
    auto it = mmOrders.find(t.takerId);      // were we the taker?
    if (it == mmOrders.end()) {
        it = mmOrders.find(t.makerId);       // or the resting maker?
        if (it == mmOrders.end()) {return std::nullopt;}  // neither: noise vs noise
    }

    const std::int64_t value = t.price * t.quantity;
    if (it->second == Side::Buy) {           // we bought
        mm.inventory += t.quantity;
        mm.cash -= value;
    } else {                                 // we sold
        mm.inventory -= t.quantity;
        mm.cash += value;
    }
    return it->second;
}

// ---------------- Simulation ----------------

int main(int argc, char* argv[]) {
    // ---- Parameters ----
    const int kSteps = 10'000;
    const double kArrivalRate = 3.0;   // average noise orders per step (Poisson)
    const int kOrderLifetime = 20;     // steps before an unfilled noise limit order is cancelled
    const Price kMinPrice = 9000;
    const Price kMaxPrice = 11000;
    const Quantity kQuoteSize = 5;     // units on each side of the maker's quotes

    // Informed traders: each step, with probability kInformedProb, one trader sees the
    // true price kLookahead steps ahead and trades towards it.
    const double kInformedProb = (argc > 1) ? std::stod(argv[1]) : 0.0;
    const int kLookahead = 10;
    const Quantity kInformedSize = 5;
    const int kMarkoutHorizon = 10;    // judge each maker trade by the true price this many steps later

    // ---- Randomness (fixed seeds: reproducible runs) ----
    std::mt19937_64 priceRng(7);   // its own generator: the price path never depends on the traders
    std::mt19937_64 rng(42);       // everything else
    std::uniform_int_distribution<int> coin(0, 1);
    std::poisson_distribution<int> arrivals(kArrivalRate);
    std::uniform_int_distribution<int> percent(0, 99);
    std::uniform_int_distribution<Price> buyOffset(-10, 2);
    std::uniform_int_distribution<Price> sellOffset(-2, 10);
    std::uniform_int_distribution<Quantity> qty(1, 10);
    std::uniform_real_distribution<double> unit(0.0, 1.0);

    // ---- True price path, generated in full up front (informed traders need the future) ----
    std::vector<Price> truePath(kSteps);
    Price p = 10000;
    for (int s = 0; s < kSteps; ++s) {
        p += coin(priceRng) ? 1 : -1;
        truePath[s] = p;
    }

    // ---- State ----
    OrderBook book(kMinPrice, kMaxPrice, 100'000);
    Price truePrice = 10000;
    double lastMid = 10000.0;          // fallback if one side of the book is empty
    OrderId nextId = 1;
    std::deque<std::pair<int, OrderId>> expiries;
    std::size_t tradeCount = 0;
    std::size_t informedOrders = 0;
    Quantity informedVolume = 0;       // units informed traders traded in total
    Quantity informedVsMaker = 0;      // of those, units traded against the market maker
    std::int64_t markoutInformed = 0;  // maker's markout on trades against informed traders
    std::int64_t markoutOther = 0;     // maker's markout on all its other trades

    MakerState mm;
    std::unordered_map<OrderId, Side> mmOrders;  // the maker's live quote IDs -> side

    // ---- Output files (overwritten each run) ----
    std::ofstream stepsCsv("results/steps.csv");
    std::ofstream tradesCsv("results/trades.csv");
    stepsCsv << "step,true_price,mid,inventory,cash,pnl\n";
    tradesCsv << "step,side,price,quantity\n";
    int step = 0;  // shared with the trade logger below

    // Every trade goes through here: count it, let the maker account for it, log the maker's trades.
    // fromInformed = true when these trades came from an informed trader's order.
    auto handle = [&](const std::vector<Trade>& trades, bool fromInformed = false) {
        for (const Trade& t : trades) {
            auto side = onTrade(t, mmOrders, mm);
            if (side) {
                tradesCsv << step << ',' << (*side == Side::Buy ? "buy" : "sell") << ','
                          << t.price << ',' << t.quantity << '\n';

                // Markout: was this a good trade, judged by the true price a little later?
                Price later = truePath[std::min(step + kMarkoutHorizon, kSteps - 1)];
                std::int64_t markout = (*side == Side::Buy)
                                           ? (later - t.price) * t.quantity   // bought: good if price rose
                                           : (t.price - later) * t.quantity;  // sold: good if price fell
                if (fromInformed) {markoutInformed += markout;}
                else              {markoutOther += markout;}
            }
            if (fromInformed) {
                informedVolume += t.quantity;
                if (side) {informedVsMaker += t.quantity;}  // the maker was the other side
            }
            ++tradeCount;
        }
    };

    for (step = 0; step < kSteps; ++step) {
        // 1. True price: read from the pre-generated path.
        truePrice = truePath[step];

        // 2. Expire old noise orders.
        while (!expiries.empty() && expiries.front().first <= step) {
            book.cancel(expiries.front().second);
            expiries.pop_front();
        }

        // 3. Maker pulls its old quotes, then reads the mid without them.
        for (const auto& [id, side] : mmOrders) {
            book.cancel(id);  // false if it already filled: fine
        }
        mmOrders.clear();

        auto bb = book.bestBid();
        auto ba = book.bestAsk();
        if (bb && ba) {
            lastMid = (static_cast<double>(*bb) + static_cast<double>(*ba)) / 2.0;
        }

        // 4. Maker posts fresh quotes. Record the ID BEFORE sending, so a quote that
        //    trades immediately is already recognised as the maker's.
        Quotes q = computeQuotes(lastMid, mm.inventory);
        if (q.bid) {
            OrderId id = nextId++;
            mmOrders[id] = Side::Buy;
            handle(book.addLimitOrder(Order{id, Side::Buy, std::clamp(*q.bid, kMinPrice, kMaxPrice), kQuoteSize}));
        }
        if (q.ask) {
            OrderId id = nextId++;
            mmOrders[id] = Side::Sell;
            handle(book.addLimitOrder(Order{id, Side::Sell, std::clamp(*q.ask, kMinPrice, kMaxPrice), kQuoteSize}));
        }

        // 5. Noise traders.
        int n = arrivals(rng);
        for (int i = 0; i < n; ++i) {
            Side side = coin(rng) ? Side::Buy : Side::Sell;
            Quantity size = qty(rng);
            OrderId id = nextId++;

            if (percent(rng) < 15) {
                handle(book.addMarketOrder(id, side, size));
            } else {
                Price offset = (side == Side::Buy) ? buyOffset(rng) : sellOffset(rng);
                Price price = std::clamp(truePrice + offset, kMinPrice, kMaxPrice);
                handle(book.addLimitOrder(Order{id, side, price, size}));
                expiries.push_back({step + kOrderLifetime, id});
            }
        }

        // 6. Informed trader: sees the future true price and trades towards it.
        if (unit(rng) < kInformedProb) {
            Price future = truePath[std::min(step + kLookahead, kSteps - 1)];
            auto bid = book.bestBid();
            auto ask = book.bestAsk();
            if (ask && future > *ask) {          // price will rise above what sellers ask: buy now
                handle(book.addMarketOrder(nextId++, Side::Buy, kInformedSize), true);
                ++informedOrders;
            } else if (bid && future < *bid) {   // price will fall below what buyers bid: sell now
                handle(book.addMarketOrder(nextId++, Side::Sell, kInformedSize), true);
                ++informedOrders;
            }
        }

        // 7. Log this step.
        std::int64_t stepPnl = mm.cash + mm.inventory * truePrice;
        stepsCsv << step << ',' << truePrice << ',' << lastMid << ','
                 << mm.inventory << ',' << mm.cash << ',' << stepPnl << '\n';

        if (step % 1000 == 0) {
            std::cout << "step " << step
                      << "  true " << truePrice
                      << "  mid " << lastMid
                      << "  inv " << mm.inventory
                      << "  pnl " << stepPnl << "\n";
        }
    }

    std::int64_t pnl = mm.cash + mm.inventory * truePrice;
    std::cout << "final: informed prob " << kInformedProb
              << ", informed orders " << informedOrders
              << ", true " << truePrice
              << ", inventory " << mm.inventory
              << ", PnL " << pnl << " ticks"
              << ", trades " << tradeCount << "\n";
    if (informedVolume > 0) {
        std::cout << "informed volume " << informedVolume
                  << ", against maker " << informedVsMaker
                  << " (" << 100.0 * static_cast<double>(informedVsMaker) / static_cast<double>(informedVolume)
                  << "%)\n";
    }
    std::cout << "markout: vs informed " << markoutInformed
              << ", vs others " << markoutOther << "\n";
}