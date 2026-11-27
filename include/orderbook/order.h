#pragma once  // include this file only once per compilation, even if #included many times

#include <cstdint>  // fixed-width integer types: std::int64_t, std::uint64_t

namespace orderbook {

// Type aliases: clearer names for plain integers.
using OrderId = std::uint64_t; // unique ID per order; never negative
using Price = std::int64_t; // price in ticks (integer units), e.g. 101.25 -> 10125
using Quantity = std::int64_t; // number of units

// Which side of the book an order is on.
// enum class (not plain enum) can't be silently mixed with integers.
enum class Side {
    Buy,
    Sell
};

// A request to buy or sell.
struct Order {
    OrderId id;
    Side side;
    Price price; // worst price the trader accepts (max for Buy, min for Sell)
    Quantity quantity; // units still unfilled
};

// A match between an incoming order (taker) and a resting order (maker).
struct Trade {
    OrderId takerId; // the order that just arrived
    OrderId makerId; // the order that was waiting in the book
    Price price; // always the maker's price
    Quantity quantity; // units exchanged
};

} // namespace orderbook