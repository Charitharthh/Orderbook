// Small demo: replays a classic example and prints the resulting trades and book.
#include <iostream>

#include "orderbook/order_book.h"

using namespace orderbook;

static void printTrades(const std::vector<Trade>& trades) {
    for (const Trade& t : trades) {
        std::cout << "  TRADE " << t.quantity << " @ " << t.price
                  << "  (taker #" << t.takerId << ", maker #" << t.makerId << ")\n";
    }
    if (trades.empty()) {std::cout << "  (no trades, order rests in the book)\n";}
}

static void printTop(const OrderBook& book) {
    std::cout << "  best bid: ";
    if (auto b = book.bestBid()) {std::cout << *b << " (" << book.volumeAt(Side::Buy, *b) << " units)";}
    else                         {std::cout << "none";}
    std::cout << ",  best ask: ";
    if (auto a = book.bestAsk()) {std::cout << *a << " (" << book.volumeAt(Side::Sell, *a) << " units)";}
    else                         {std::cout << "none";}
    std::cout << "\n";
}

int main() {
    OrderBook book;

    std::cout << "Resting orders:\n";
    book.addLimitOrder({1, Side::Sell, 101, 5});
    book.addLimitOrder({2, Side::Sell, 101, 3});
    book.addLimitOrder({3, Side::Sell, 102, 4});
    book.addLimitOrder({4, Side::Buy, 100, 2});
    printTop(book);

    std::cout << "\nOrder #5: buy 10 at up to 102\n";
    printTrades(book.addLimitOrder({5, Side::Buy, 102, 10}));
    printTop(book);

    std::cout << "\nCancel order #3\n";
    std::cout << "  cancelled: " << (book.cancel(3) ? "yes" : "no") << "\n";
    printTop(book);

    std::cout << "\nMarket order #6: sell 2\n";
    printTrades(book.addMarketOrder(6, Side::Sell, 2));
    printTop(book);
}