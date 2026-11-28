#include "orderbook/order_book.h"

#include <algorithm>  // std::min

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
    pool_.reserve(expectedOrders);      // one allocation up front; grows only if exceeded
    freeList_.reserve(expectedOrders);
}

// ---------------- Node pool ----------------

OrderBook::NodeIdx OrderBook::allocNode(const Order& order) {
    NodeIdx idx;
    if (!freeList_.empty()) {
        idx = freeList_.back();   // reuse a slot freed earlier: no allocation
        freeList_.pop_back();
        pool_[idx] = Node{order, kNull, kNull};
    } else {
        idx = static_cast<NodeIdx>(pool_.size());  // no free slot: append a new one
        pool_.push_back(Node{order, kNull, kNull});
    }
    return idx;
}

void OrderBook::freeNode(NodeIdx idx) {
    freeList_.push_back(idx);  // the slot's old contents are simply overwritten on reuse
}

void OrderBook::pushBack(Level& level, NodeIdx idx) {
    Node& node = pool_[idx];
    node.prev = level.tail;
    node.next = kNull;

    if (level.tail != kNull) pool_[level.tail].next = idx;  // old tail now points to me
    else                     level.head = idx;              // level was empty: I'm also the head

    level.tail = idx;
}

void OrderBook::unlink(Level& level, NodeIdx idx) {
    Node& node = pool_[idx];

    if (node.prev != kNull) pool_[node.prev].next = node.next;  // someone before me: skip over me
    else                    level.head = node.next;             // I was the head: next becomes head

    if (node.next != kNull) pool_[node.next].prev = node.prev;  // someone after me: skip back over me
    else                    level.tail = node.prev;             // I was the tail: prev becomes tail
}

// ---------------- Public order entry ----------------

std::vector<Trade> OrderBook::addLimitOrder(const Order& order) {
    if (!inRange(order.price)) {
        throw std::invalid_argument("OrderBook: limit price outside book range");
    }
    return match(order, true);
}

std::vector<Trade> OrderBook::addMarketOrder(OrderId id, Side side, Quantity quantity) {
    Price extreme = (side == Side::Buy) ? maxPrice_ : minPrice_;
    return match(Order{id, side, extreme, quantity}, false);
}

// ---------------- Shared matching loop ----------------

std::vector<Trade> OrderBook::match(const Order& order, bool restRemainder) {
    std::vector<Trade> trades;
    Quantity remaining = order.quantity;

    if (order.side == Side::Buy) {
        while (remaining > 0 && bestAskIdx_ != kNone) {
            Price levelPrice = toPrice(bestAskIdx_);
            if (levelPrice > order.price) {break;}

            Level& level = asks_[bestAskIdx_];

            while (remaining > 0 && !level.empty()) {
                NodeIdx makerIdx = level.head;          // oldest order at this price
                Order& maker = pool_[makerIdx].order;
                Quantity fill = std::min(remaining, maker.quantity);

                trades.push_back(Trade{order.id, maker.id, levelPrice, fill});
                remaining -= fill;
                maker.quantity -= fill;

                if (maker.quantity == 0) {
                    index_.erase(maker.id);   // before freeing: the slot may be reused later
                    unlink(level, makerIdx);
                    freeNode(makerIdx);
                }
            }

            if (level.empty()) {
                refreshBestAsk();
            }
        }

        if (restRemainder && remaining > 0) {
            std::ptrdiff_t idx = toIndex(order.price);
            NodeIdx node = allocNode(Order{order.id, Side::Buy, order.price, remaining});
            pushBack(bids_[idx], node);
            index_[order.id] = node;

            if (bestBidIdx_ == kNone || idx > bestBidIdx_) {
                bestBidIdx_ = idx;
            }
        }
    }
    else {
        while (remaining > 0 && bestBidIdx_ != kNone) {
            Price levelPrice = toPrice(bestBidIdx_);
            if (levelPrice < order.price) {break;}

            Level& level = bids_[bestBidIdx_];

            while (remaining > 0 && !level.empty()) {
                NodeIdx makerIdx = level.head;
                Order& maker = pool_[makerIdx].order;
                Quantity fill = std::min(remaining, maker.quantity);

                trades.push_back(Trade{order.id, maker.id, levelPrice, fill});
                remaining -= fill;
                maker.quantity -= fill;

                if (maker.quantity == 0) {
                    index_.erase(maker.id);
                    unlink(level, makerIdx);
                    freeNode(makerIdx);
                }
            }

            if (level.empty()) {
                refreshBestBid();
            }
        }

        if (restRemainder && remaining > 0) {
            std::ptrdiff_t idx = toIndex(order.price);
            NodeIdx node = allocNode(Order{order.id, Side::Sell, order.price, remaining});
            pushBack(asks_[idx], node);
            index_[order.id] = node;

            if (bestAskIdx_ == kNone || idx < bestAskIdx_) {
                bestAskIdx_ = idx;
            }
        }
    }

    return trades;
}

// ---------------- Best-price maintenance ----------------

void OrderBook::refreshBestAsk() {
    const auto n = static_cast<std::ptrdiff_t>(asks_.size());
    for (std::ptrdiff_t i = bestAskIdx_ + 1; i < n; ++i) {
        if (!asks_[i].empty()) {
            bestAskIdx_ = i;
            return;
        }
    }
    bestAskIdx_ = kNone;
}

void OrderBook::refreshBestBid() {
    for (std::ptrdiff_t i = bestBidIdx_ - 1; i >= 0; --i) {
        if (!bids_[i].empty()) {
            bestBidIdx_ = i;
            return;
        }
    }
    bestBidIdx_ = kNone;
}

// ---------------- Cancel ----------------

bool OrderBook::cancel(OrderId id) {
    auto found = index_.find(id);
    if (found == index_.end()) {return false;}

    NodeIdx nodeIdx = found->second;
    const Order& o = pool_[nodeIdx].order;   // the node knows its own side and price
    std::ptrdiff_t idx = toIndex(o.price);

    if (o.side == Side::Buy) {
        unlink(bids_[idx], nodeIdx);
        if (bids_[idx].empty() && idx == bestBidIdx_) {
            refreshBestBid();
        }
    }
    else {
        unlink(asks_[idx], nodeIdx);
        if (asks_[idx].empty() && idx == bestAskIdx_) {
            refreshBestAsk();
        }
    }

    index_.erase(found);
    freeNode(nodeIdx);   // last: nothing reads this slot after this point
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
    for (NodeIdx i = level.head; i != kNull; i = pool_[i].next) {  // walk the linked list
        total += pool_[i].order.quantity;
    }
    return total;
}

}  // namespace orderbook