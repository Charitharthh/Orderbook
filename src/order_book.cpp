#include "orderbook/order_book.h"

namespace orderbook {

// Placeholders: each returns a "nothing happened" value for now.
// We'll replace them with real logic one at a time.

std::vector<Trade> OrderBook::addLimitOrder(const Order& order) {
    (void)order;  // silences the "unused parameter" warning until we use it
    return {};
}

std::optional<Price> OrderBook::bestBid() const {
    return std::nullopt;  // "no value"
}

std::optional<Price> OrderBook::bestAsk() const {
    return std::nullopt;
}

Quantity OrderBook::volumeAt(Side side, Price price) const {
    (void)side;
    (void)price;
    return 0;
}

}  // namespace orderbook