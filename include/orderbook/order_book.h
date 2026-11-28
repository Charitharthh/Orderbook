#pragma once

#include <cstddef>      // std::size_t, std::ptrdiff_t
#include <cstdint>      // std::uint32_t
#include <limits>       // std::numeric_limits
#include <optional>
#include <stdexcept>    // std::invalid_argument
#include <unordered_map>
#include <vector>

#include "orderbook/order.h"

namespace orderbook {

class OrderBook {
public:
    // Prices must lie in [minPrice, maxPrice]. Each side gets one array slot per tick in that range.
    // expectedOrders: capacity hint for the order index and the node pool.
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
    // ---- Node pool: every resting order lives in one contiguous vector ----
    using NodeIdx = std::uint32_t;
    static constexpr NodeIdx kNull = std::numeric_limits<NodeIdx>::max();  // "no node"

    struct Node {
        Order order;   // id, side, price, quantity (quantity = unfilled units)
        NodeIdx prev;  // previous (older) node at the same price, or kNull
        NodeIdx next;  // next (newer) node at the same price, or kNull
    };

    // One price level = a doubly linked FIFO of nodes, oldest at head.
    struct Level {
        NodeIdx head = kNull;  // oldest: matched first
        NodeIdx tail = kNull;  // newest: new arrivals attach here
        bool empty() const { return head == kNull; }
    };

    NodeIdx allocNode(const Order& order);        // take a free slot (or grow) and fill it
    void freeNode(NodeIdx idx);                   // return a slot for reuse
    void pushBack(Level& level, NodeIdx idx);     // attach at the tail
    void unlink(Level& level, NodeIdx idx);       // detach from anywhere in the level

    // ---- Price array ----
    static constexpr std::ptrdiff_t kNone = -1;  // "no level": that side is empty

    std::vector<Trade> match(const Order& order, bool restRemainder);

    std::ptrdiff_t toIndex(Price price) const { return static_cast<std::ptrdiff_t>(price - minPrice_); }
    Price toPrice(std::ptrdiff_t idx) const { return minPrice_ + static_cast<Price>(idx); }
    bool inRange(Price price) const { return price >= minPrice_ && price <= maxPrice_; }

    void refreshBestBid();
    void refreshBestAsk();

    Price minPrice_;
    Price maxPrice_;

    std::vector<Level> bids_;  // bids_[toIndex(p)] = resting buys at price p
    std::vector<Level> asks_;

    std::ptrdiff_t bestBidIdx_ = kNone;
    std::ptrdiff_t bestAskIdx_ = kNone;

    std::vector<Node> pool_;               // storage for every order, contiguous
    std::vector<NodeIdx> freeList_;        // slots in pool_ that are free to reuse
    std::unordered_map<OrderId, NodeIdx> index_;  // resting order ID -> its slot
};

}  // namespace orderbook