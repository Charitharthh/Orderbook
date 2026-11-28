#pragma once

#include <cstddef>      // std::size_t
#include <list>
#include <optional>
#include <stdexcept>    // std::invalid_argument
#include <unordered_map>
#include <vector>

#include "orderbook/order.h"

namespace orderbook {

class OrderBook {
public:
    // Prices must lie in [minPrice, maxPrice]. Each side gets one array slot per tick in that range.
    // expectedOrders: capacity hint; reserving the index up front avoids rehashing mid-trading.
    explicit OrderBook(Price minPrice = 0, Price maxPrice = 20000, std::size_t expectedOrders = 0);

    // Match the incoming limit order against the opposite side; any remainder rests.
    // Throws std::invalid_argument if the price is outside [minPrice, maxPrice].
    std::vector<Trade> addLimitOrder(const Order& order);

    // Match immediately at any price in range. Any unfilled remainder is discarded, never rested.
    std::vector<Trade> addMarketOrder(OrderId id, Side side, Quantity quantity);

    // Remove a resting order by ID. Returns false if it isn't resting.
    bool cancel(OrderId id);

    // Read-only queries.
    std::optional<Price> bestBid() const;
    std::optional<Price> bestAsk() const;
    Quantity volumeAt(Side side, Price price) const;

private:
    using Level = std::list<Order>;  // FIFO queue of orders at one price

    static constexpr std::ptrdiff_t kNone = -1;  // "no level": that side of the book is empty

    std::vector<Trade> match(const Order& order, bool restRemainder);

    // Helpers for the array layout.
    std::ptrdiff_t toIndex(Price price) const { return static_cast<std::ptrdiff_t>(price - minPrice_); }
    Price toPrice(std::ptrdiff_t idx) const { return minPrice_ + static_cast<Price>(idx); }
    bool inRange(Price price) const { return price >= minPrice_ && price <= maxPrice_; }

    // After the best level empties, scan outward to the next non-empty level (or kNone).
    void refreshBestBid();
    void refreshBestAsk();

    Price minPrice_;
    Price maxPrice_;

    // One slot per tick: bids_[toIndex(p)] holds all resting buys at price p.
    // Sized once in the constructor and never resized, so list iterators into it stay valid.
    std::vector<Level> bids_;
    std::vector<Level> asks_;

    std::ptrdiff_t bestBidIdx_ = kNone;  // index of highest non-empty bid level
    std::ptrdiff_t bestAskIdx_ = kNone;  // index of lowest non-empty ask level

    struct OrderLocation {
        Side side;
        Price price;
        Level::iterator it;
    };
    std::unordered_map<OrderId, OrderLocation> index_;
};

}  // namespace orderbook