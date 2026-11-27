#include "orderbook/order_book.h"

#include <algorithm>  // std::min
#include <iterator>   // std::prev
#include <limits>     // std::numeric_limits

namespace orderbook {

// ---------------- Public order entry ----------------

std::vector<Trade> OrderBook::addLimitOrder(const Order& order) {
    return match(order, true);  // leftover rests in the book
}

std::vector<Trade> OrderBook::addMarketOrder(OrderId id, Side side, Quantity quantity) {
    // An extreme price means the price check in match() never stops the order:
    // no ask is above max(), and no bid is below min() (prices can be negative).
    Price extreme = (side == Side::Buy) ? std::numeric_limits<Price>::max()
                                        : std::numeric_limits<Price>::min();

    return match(Order{id, side, extreme, quantity}, false);  // leftover discarded
}

// ---------------- Shared matching loop ----------------

std::vector<Trade> OrderBook::match(const Order& order, bool restRemainder) {
    if (order.side == Side::Buy) {
        std::vector<Trade> trades;
        Quantity remaining = order.quantity;

        // Walk ask levels from the best (lowest) price upward.
        while (remaining > 0 && !asks_.empty()) {
            auto it = asks_.begin();
            Price levelPrice = it->first;
            if (levelPrice > order.price) {break;}  // too expensive for this buyer

            Level& level = it->second;  // reference: we modify the real list

            // Fill against the oldest order at this level, one at a time.
            while (remaining > 0 && !level.empty()) {
                Order& maker = level.front();
                Quantity fill = std::min(remaining, maker.quantity);

                trades.push_back(Trade{order.id, maker.id, levelPrice, fill});
                remaining -= fill;
                maker.quantity -= fill;

                if (maker.quantity == 0) {
                    index_.erase(maker.id);  // before pop_front: maker is invalid after it
                    level.pop_front();
                }
            }

            if (level.empty()) {
                asks_.erase(it);
            }
        }

        // Limit orders rest any unfilled part at the back of its price level.
        if (restRemainder && remaining > 0) {
            Level& level = bids_[order.price];  // one lookup; creates the level if missing
            level.push_back(Order{order.id, Side::Buy, order.price, remaining});
            index_[order.id] = OrderLocation{Side::Buy, order.price, std::prev(level.end())};
        }

        return trades;
    }
    else {
        std::vector<Trade> trades;
        Quantity remaining = order.quantity;

        // Walk bid levels from the best (highest) price downward.
        while (remaining > 0 && !bids_.empty()) {
            auto it = bids_.begin();
            Price levelPrice = it->first;
            if (levelPrice < order.price) {break;}  // too cheap for this seller

            Level& level = it->second;

            while (remaining > 0 && !level.empty()) {
                Order& maker = level.front();
                Quantity fill = std::min(remaining, maker.quantity);

                trades.push_back(Trade{order.id, maker.id, levelPrice, fill});
                remaining -= fill;
                maker.quantity -= fill;

                if (maker.quantity == 0) {
                    index_.erase(maker.id);
                    level.pop_front();
                }
            }

            if (level.empty()) {
                bids_.erase(it);
            }
        }

        if (restRemainder && remaining > 0) {
            Level& level = asks_[order.price];
            level.push_back(Order{order.id, Side::Sell, order.price, remaining});
            index_[order.id] = OrderLocation{Side::Sell, order.price, std::prev(level.end())};
        }

        return trades;
    }
}

// ---------------- Cancel ----------------

bool OrderBook::cancel(OrderId id) {
    auto location = index_.find(id);
    if (location == index_.end()) {return false;}  // not resting: already filled, cancelled, or unknown

    if (location->second.side == Side::Buy) {
        auto levelIt = bids_.find(location->second.price);
        Level& level = levelIt->second;
        level.erase(location->second.it);  // O(1): we already know exactly where it is

        if (level.empty()) {
            bids_.erase(levelIt);  // drop the empty price level
        }
    }
    else {
        auto levelIt = asks_.find(location->second.price);
        Level& level = levelIt->second;
        level.erase(location->second.it);

        if (level.empty()) {
            asks_.erase(levelIt);
        }
    }

    index_.erase(location);  // last: `location` is used above, so remove it only when done
    return true;
}

// ---------------- Queries ----------------

std::optional<Price> OrderBook::bestBid() const {
    if (bids_.empty()) {return std::nullopt;}
    return bids_.begin()->first;
}

std::optional<Price> OrderBook::bestAsk() const {
    if (asks_.empty()) {return std::nullopt;}
    return asks_.begin()->first;
}

Quantity OrderBook::volumeAt(Side side, Price price) const {
    Quantity x = 0;
    if (side == Side::Buy) {
        auto it = bids_.find(price);
        if (it == bids_.end()) {return 0;}

        for (const Order &o : it->second) {
            x += o.quantity;
        }
    }
    else {
        auto it = asks_.find(price);
        if (it == asks_.end()) {return 0;}

        for (const Order &o : it->second) {
            x += o.quantity;
        }
    }

    return x;
}

}  // namespace orderbook