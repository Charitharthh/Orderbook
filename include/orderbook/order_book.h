#pragma once

#include <functional>  // std::greater
#include <limits>      // std::numeric_limits
#include <list>
#include <map>
#include <optional>
#include <unordered_map>
#include <vector>
#include <cstddef>

#include "orderbook/order.h"

namespace orderbook {

class OrderBook {
public:

    // expectedOrders: optional capacity hint. Reserving space in the order index
    // up front avoids rehashing (rebuilding the whole table) in the middle of trading.
    explicit OrderBook(std::size_t expectedOrders = 0) {
        index_.reserve(expectedOrders);
    }

    // Match the incoming limit order against the opposite side.
    // Any unfilled remainder rests in the book.
    // Returns the trades that happened, in the order they happened.
    std::vector<Trade> addLimitOrder(const Order& order);

    // Match immediately at any price. Any unfilled remainder is discarded, never rested.
    std::vector<Trade> addMarketOrder(OrderId id, Side side, Quantity quantity);

    // Remove a resting order by ID. Returns true if it was found and removed,
    // false if no such order is resting (already filled, cancelled, or never existed).
    bool cancel(OrderId id);

    // Read-only queries (const: they never change the book).
    std::optional<Price> bestBid() const;  // empty if there are no bids
    std::optional<Price> bestAsk() const;  // empty if there are no asks
    Quantity volumeAt(Side side, Price price) const;  // total units resting at that price

private:
    // Shared matching loop. restRemainder = true for limit orders, false for market orders.
    std::vector<Trade> match(const Order& order, bool restRemainder);

    // One price level = a FIFO queue of orders (oldest at the front).
    using Level = std::list<Order>;

    // Bids: highest price first, so begin() is the best bid.
    std::map<Price, Level, std::greater<Price>> bids_;

    // Asks: lowest price first (the default), so begin() is the best ask.
    std::map<Price, Level> asks_;

    // Where a resting order lives, so cancel can find it in O(1).
    struct OrderLocation {
        Side side;
        Price price;
        Level::iterator it;  // stays valid: std::list never moves its elements
    };

    // Every resting order's ID -> its location. Must be kept in sync with bids_/asks_.
    std::unordered_map<OrderId, OrderLocation> index_;
};

}  // namespace orderbook