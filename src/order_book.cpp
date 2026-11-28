#include "orderbook/order_book.h"

#include <algorithm>  // std::min
#include <iterator>   // std::prev

namespace orderbook {

// ---------------- Construction ----------------

OrderBook::OrderBook(Price minPrice, Price maxPrice, std::size_t expectedOrders)
    : minPrice_(minPrice), maxPrice_(maxPrice) {
    if (maxPrice < minPrice) {
        throw std::invalid_argument("OrderBook: maxPrice must be >= minPrice");
    }
    const auto slots = static_cast<std::size_t>(maxPrice - minPrice + 1);  // inclusive range
    bids_.resize(slots);
    asks_.resize(slots);
    index_.reserve(expectedOrders);
}

// ---------------- Public order entry ----------------

std::vector<Trade> OrderBook::addLimitOrder(const Order& order) {
    if (!inRange(order.price)) {
        throw std::invalid_argument("OrderBook: limit price outside book range");
    }
    return match(order, true);  // leftover rests in the book
}

std::vector<Trade> OrderBook::addMarketOrder(OrderId id, Side side, Quantity quantity) {
    // The edge of the range is "any price": every level in the array passes the check.
    Price extreme = (side == Side::Buy) ? maxPrice_ : minPrice_;
    return match(Order{id, side, extreme, quantity}, false);  // leftover discarded
}

// ---------------- Shared matching loop ----------------

std::vector<Trade> OrderBook::match(const Order& order, bool restRemainder) {
    std::vector<Trade> trades;
    Quantity remaining = order.quantity;

    if (order.side == Side::Buy) {
        // Walk ask levels from the best (lowest) price upward.
        while (remaining > 0 && bestAskIdx_ != kNone) {
            Price levelPrice = toPrice(bestAskIdx_);
            if (levelPrice > order.price) {break;}  // too expensive for this buyer

            Level& level = asks_[bestAskIdx_];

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
                refreshBestAsk();  // move best ask to the next non-empty level
            }
        }

        // Limit orders rest any unfilled part at the back of its price level.
        if (restRemainder && remaining > 0) {
            std::ptrdiff_t idx = toIndex(order.price);
            Level& level = bids_[idx];
            level.push_back(Order{order.id, Side::Buy, order.price, remaining});
            index_[order.id] = OrderLocation{Side::Buy, order.price, std::prev(level.end())};

            if (bestBidIdx_ == kNone || idx > bestBidIdx_) {
                bestBidIdx_ = idx;  // new best bid (higher index = higher price)
            }
        }
    }
    else {
        // Walk bid levels from the best (highest) price downward.
        while (remaining > 0 && bestBidIdx_ != kNone) {
            Price levelPrice = toPrice(bestBidIdx_);
            if (levelPrice < order.price) {break;}  // too cheap for this seller

            Level& level = bids_[bestBidIdx_];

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
                refreshBestBid();
            }
        }

        if (restRemainder && remaining > 0) {
            std::ptrdiff_t idx = toIndex(order.price);
            Level& level = asks_[idx];
            level.push_back(Order{order.id, Side::Sell, order.price, remaining});
            index_[order.id] = OrderLocation{Side::Sell, order.price, std::prev(level.end())};

            if (bestAskIdx_ == kNone || idx < bestAskIdx_) {
                bestAskIdx_ = idx;  // new best ask (lower index = lower price)
            }
        }
    }

    return trades;
}

// ---------------- Best-price maintenance ----------------

// Called when the best ask level has just emptied: scan upward for the next non-empty level.
void OrderBook::refreshBestAsk() {
    const auto n = static_cast<std::ptrdiff_t>(asks_.size());
    for (std::ptrdiff_t i = bestAskIdx_ + 1; i < n; ++i) {
        if (!asks_[i].empty()) {
            bestAskIdx_ = i;
            return;
        }
    }
    bestAskIdx_ = kNone;  // no asks left at all
}

// Called when the best bid level has just emptied: scan downward for the next non-empty level.
void OrderBook::refreshBestBid() {
    for (std::ptrdiff_t i = bestBidIdx_ - 1; i >= 0; --i) {
        if (!bids_[i].empty()) {
            bestBidIdx_ = i;
            return;
        }
    }
    bestBidIdx_ = kNone;  // no bids left at all
}

// ---------------- Cancel ----------------

bool OrderBook::cancel(OrderId id) {
    auto location = index_.find(id);
    if (location == index_.end()) {return false;}  // not resting: filled, cancelled, or unknown

    const OrderLocation& loc = location->second;
    std::ptrdiff_t idx = toIndex(loc.price);

    if (loc.side == Side::Buy) {
        Level& level = bids_[idx];   // direct index: no tree walk
        level.erase(loc.it);
        if (level.empty() && idx == bestBidIdx_) {
            refreshBestBid();        // only matters if we emptied the best level
        }
    }
    else {
        Level& level = asks_[idx];
        level.erase(loc.it);
        if (level.empty() && idx == bestAskIdx_) {
            refreshBestAsk();
        }
    }

    index_.erase(location);  // last: `loc` refers into this entry
    return true;
}

// ---------------- Queries ----------------

std::optional<Price> OrderBook::bestBid() const {
    if (bestBidIdx_ == kNone) {return std::nullopt;}
    return toPrice(bestBidIdx_);
}

std::optional<Price> OrderBook::bestAsk() const {
    if (bestAskIdx_ == kNone) {return std::nullopt;}
    return toPrice(bestAskIdx_);
}

Quantity OrderBook::volumeAt(Side side, Price price) const {
    if (!inRange(price)) {return 0;}

    const Level& level = (side == Side::Buy) ? bids_[toIndex(price)] : asks_[toIndex(price)];
    Quantity total = 0;
    for (const Order& o : level) {
        total += o.quantity;
    }
    return total;
}

}  // namespace orderbook