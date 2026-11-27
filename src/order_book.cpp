#include "orderbook/order_book.h"
#include <algorithm> // for std::min

namespace orderbook {

std::vector<Trade> OrderBook::addLimitOrder(const Order& order) {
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
                    level.pop_front();
                }
            }

            if (level.empty()) {
                asks_.erase(it);
            }
        }

        // Rest any unfilled part at the back of its price level (time priority).
        if (remaining > 0) {
            bids_[order.price].push_back(Order{order.id, Side::Buy, order.price, remaining});
        }

        return trades;
    }
    else {
        std::vector<Trade> trades;
        Quantity remaining = order.quantity;

        while (remaining > 0 && !bids_.empty()) {
            auto it = bids_.begin();
            Price levelPrice = it->first;

            if (levelPrice < order.price) {break;}

            Level& level = it->second;

            while (remaining > 0 && !level.empty()) {
                Order& maker = level.front();
                Quantity fill = std::min(remaining, maker.quantity);

                trades.push_back(Trade{order.id, maker.id, levelPrice, fill});
                remaining -= fill;
                maker.quantity -= fill;

                if (maker.quantity == 0) {
                    level.pop_front();
                }
            }

            if (level.empty()) {
                bids_.erase(it);
            }
        }

        if (remaining > 0) {
            asks_[order.price].push_back(Order{order.id, Side::Sell, order.price, remaining});
        }

        return trades;
    }
}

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