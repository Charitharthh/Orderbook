#include <gtest/gtest.h>
#include "orderbook/order_book.h"

using namespace orderbook;

// ---------------- Matching tests ----------------

TEST(Matching, BuySweepsMultipleLevels) {
    OrderBook book;
    book.addLimitOrder({1, Side::Sell, 101, 5});
    book.addLimitOrder({2, Side::Sell, 101, 3});
    book.addLimitOrder({3, Side::Sell, 102, 4});
    book.addLimitOrder({4, Side::Buy, 100, 2});

    auto trades = book.addLimitOrder({5, Side::Buy, 102, 10});

    ASSERT_EQ(trades.size(), 3u);  // ASSERT stops the test if wrong, so trades[2] below is safe

    EXPECT_EQ(trades[0].makerId, 1u);
    EXPECT_EQ(trades[0].price, 101);
    EXPECT_EQ(trades[0].quantity, 5);

    EXPECT_EQ(trades[1].makerId, 2u);
    EXPECT_EQ(trades[1].price, 101);
    EXPECT_EQ(trades[1].quantity, 3);

    EXPECT_EQ(trades[2].makerId, 3u);
    EXPECT_EQ(trades[2].price, 102);
    EXPECT_EQ(trades[2].quantity, 2);

    // Book after: 2 left at 102 (order 3), bid at 100 untouched, nothing at 101.
    EXPECT_EQ(book.volumeAt(Side::Sell, 102), 2);
    EXPECT_EQ(book.volumeAt(Side::Sell, 101), 0);
    EXPECT_EQ(book.bestAsk(), 102);
    EXPECT_EQ(book.bestBid(), 100);
}

TEST(Matching, NoCrossRestsBothSides) {
    OrderBook book;
    book.addLimitOrder({1, Side::Sell, 101, 5});

    auto trades = book.addLimitOrder({2, Side::Buy, 100, 5});
    EXPECT_TRUE(trades.empty());

    // Book after: sell at 101 untouched, bid at 100 untouched
    EXPECT_EQ(book.volumeAt(Side::Sell, 101), 5);
    EXPECT_EQ(book.volumeAt(Side::Buy, 100), 5);
    EXPECT_EQ(book.bestAsk(), 101);
    EXPECT_EQ(book.bestBid(), 100);
}

TEST(Matching, PartialFillRestsRemainder) {
    OrderBook book;
    book.addLimitOrder({1, Side::Sell, 100, 5});

    auto trades = book.addLimitOrder({2, Side::Buy, 100, 8});

    ASSERT_EQ(trades.size(), 1u);  // ASSERT stops the test if wrong, so trades[0] below is safe

    EXPECT_EQ(trades[0].makerId, 1u);
    EXPECT_EQ(trades[0].price, 100);
    EXPECT_EQ(trades[0].quantity, 5);

    // Book after: 3 left at 100 (order 2), asks empty
    EXPECT_EQ(book.volumeAt(Side::Sell, 100), 0);
    EXPECT_EQ(book.volumeAt(Side::Buy, 100), 3);
    EXPECT_FALSE(book.bestAsk().has_value());
    EXPECT_EQ(book.bestBid(), 100);
}

TEST(Matching, SamePriceFillsOldestFirst) {
    OrderBook book;
    book.addLimitOrder({1, Side::Sell, 101, 3});
    book.addLimitOrder({2, Side::Sell, 101, 3});

    auto trades = book.addLimitOrder({3, Side::Buy, 101, 4});

    ASSERT_EQ(trades.size(), 2u);  // ASSERT stops the test if wrong, so trades[1] below is safe

    EXPECT_EQ(trades[0].makerId, 1u);
    EXPECT_EQ(trades[0].price, 101);
    EXPECT_EQ(trades[0].quantity, 3);

    EXPECT_EQ(trades[1].makerId, 2u);
    EXPECT_EQ(trades[1].price, 101);
    EXPECT_EQ(trades[1].quantity, 1);

    // Book after: 2 left at 101 (order 2)
    EXPECT_EQ(book.volumeAt(Side::Sell, 101), 2);
    EXPECT_EQ(book.bestAsk(), 101);
    EXPECT_FALSE(book.bestBid().has_value());
}

TEST(Matching, TradesAtMakerPrice) {
    OrderBook book;
    book.addLimitOrder({1, Side::Sell, 100, 5});

    auto trades = book.addLimitOrder({2, Side::Buy, 105, 5});

    ASSERT_EQ(trades.size(), 1u);  // ASSERT stops the test if wrong, so trades[0] below is safe

    EXPECT_EQ(trades[0].makerId, 1u);
    EXPECT_EQ(trades[0].price, 100);
    EXPECT_EQ(trades[0].quantity, 5);

    // Book after: nothing left
    EXPECT_FALSE(book.bestAsk().has_value());
    EXPECT_FALSE(book.bestBid().has_value());
}

TEST(Matching, SellSweepsMultipleBids) {
    OrderBook book;
    book.addLimitOrder({1, Side::Buy, 100, 4});
    book.addLimitOrder({2, Side::Buy, 99, 4});

    auto trades = book.addLimitOrder({3, Side::Sell, 99, 6});

    ASSERT_EQ(trades.size(), 2u);  // ASSERT stops the test if wrong, so trades[1] below is safe

    EXPECT_EQ(trades[0].makerId, 1u);
    EXPECT_EQ(trades[0].takerId, 3u);
    EXPECT_EQ(trades[0].price, 100);
    EXPECT_EQ(trades[0].quantity, 4);

    EXPECT_EQ(trades[1].makerId, 2u);
    EXPECT_EQ(trades[1].takerId, 3u);
    EXPECT_EQ(trades[1].price, 99);
    EXPECT_EQ(trades[1].quantity, 2);

    // Book after: 2 left at 99 (order 2)
    EXPECT_EQ(book.volumeAt(Side::Buy, 99), 2);
    EXPECT_EQ(book.volumeAt(Side::Buy, 100), 0);
    EXPECT_FALSE(book.bestAsk().has_value());
    EXPECT_EQ(book.bestBid(), 99);
}

TEST(Matching, EmptyBookHasNoPrices) {
    OrderBook book;

    EXPECT_FALSE(book.bestBid().has_value());
    EXPECT_FALSE(book.bestAsk().has_value());
}

// ---------------- Cancel tests ----------------

TEST(Cancel, RemovesRestingOrder) {
    OrderBook book;
    book.addLimitOrder({1, Side::Sell, 101, 5});

    EXPECT_TRUE(book.cancel(1));

    EXPECT_EQ(book.volumeAt(Side::Sell, 101), 0);
    EXPECT_FALSE(book.bestAsk().has_value());  // level removed, not left empty
}

TEST(Cancel, UnknownIdReturnsFalse) {
    OrderBook book;

    EXPECT_FALSE(book.cancel(42));
}

TEST(Cancel, TwiceReturnsFalseSecondTime) {
    OrderBook book;
    book.addLimitOrder({1, Side::Sell, 101, 5});

    EXPECT_TRUE(book.cancel(1));
    EXPECT_FALSE(book.cancel(1));  // already gone: must not crash or double-erase
}

TEST(Cancel, FilledOrderCannotBeCancelled) {
    OrderBook book;
    book.addLimitOrder({1, Side::Sell, 100, 5});
    book.addLimitOrder({2, Side::Buy, 100, 5});  // fully fills order 1

    EXPECT_FALSE(book.cancel(1));  // filled: removed from index_ during matching
    EXPECT_FALSE(book.cancel(2));  // fully filled on arrival: never rested
}

TEST(Cancel, AfterPartialFill) {
    OrderBook book;
    book.addLimitOrder({1, Side::Sell, 100, 5});
    book.addLimitOrder({2, Side::Buy, 100, 2});  // order 1 has 3 left

    EXPECT_TRUE(book.cancel(1));

    EXPECT_EQ(book.volumeAt(Side::Sell, 100), 0);
    EXPECT_FALSE(book.bestAsk().has_value());
}

TEST(Cancel, KeepsLevelWhenOthersRemain) {
    OrderBook book;
    book.addLimitOrder({1, Side::Sell, 101, 3});
    book.addLimitOrder({2, Side::Sell, 101, 4});

    EXPECT_TRUE(book.cancel(1));

    EXPECT_EQ(book.volumeAt(Side::Sell, 101), 4);  // only order 2 left
    EXPECT_EQ(book.bestAsk(), 101);                 // level still exists
}

TEST(Cancel, MiddleOrderKeepsTimePriority) {
    OrderBook book;
    book.addLimitOrder({1, Side::Sell, 101, 1});
    book.addLimitOrder({2, Side::Sell, 101, 1});
    book.addLimitOrder({3, Side::Sell, 101, 1});

    EXPECT_TRUE(book.cancel(2));  // remove from the middle of the queue

    auto trades = book.addLimitOrder({4, Side::Buy, 101, 2});

    ASSERT_EQ(trades.size(), 2u);
    EXPECT_EQ(trades[0].makerId, 1u);  // oldest first
    EXPECT_EQ(trades[1].makerId, 3u);  // order 2 skipped, 3 keeps its place
    EXPECT_EQ(book.volumeAt(Side::Sell, 101), 0);
}

// ---------------- Market order tests ----------------

TEST(Market, BuySweepsAnyPrice) {
    OrderBook book;
    book.addLimitOrder({1, Side::Sell, 101, 2});
    book.addLimitOrder({2, Side::Sell, 105, 3});  // far above 101: a limit buy at 101 would stop here

    auto trades = book.addMarketOrder(3, Side::Buy, 4);

    ASSERT_EQ(trades.size(), 2u);
    EXPECT_EQ(trades[0].makerId, 1u);
    EXPECT_EQ(trades[0].price, 101);
    EXPECT_EQ(trades[0].quantity, 2);
    EXPECT_EQ(trades[1].makerId, 2u);
    EXPECT_EQ(trades[1].price, 105);
    EXPECT_EQ(trades[1].quantity, 2);

    EXPECT_EQ(book.volumeAt(Side::Sell, 105), 1);  // order 2 has 1 left
}

TEST(Market, LeftoverIsDiscardedNotRested) {
    OrderBook book;
    book.addLimitOrder({1, Side::Sell, 101, 2});

    auto trades = book.addMarketOrder(2, Side::Buy, 5);  // wants 5, only 2 available

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades[0].quantity, 2);

    EXPECT_FALSE(book.bestBid().has_value());  // the 3 unfilled units did NOT rest
    EXPECT_FALSE(book.bestAsk().has_value());  // the ask side is used up
    EXPECT_FALSE(book.cancel(2));              // not in the index either
}

TEST(Market, OnEmptyBookDoesNothing) {
    OrderBook book;

    auto trades = book.addMarketOrder(1, Side::Buy, 5);

    EXPECT_TRUE(trades.empty());
    EXPECT_FALSE(book.bestBid().has_value());
    EXPECT_FALSE(book.bestAsk().has_value());
}

TEST(Market, SellSweepsBids) {
    OrderBook book;
    book.addLimitOrder({1, Side::Buy, 100, 2});
    book.addLimitOrder({2, Side::Buy, 90, 2});

    auto trades = book.addMarketOrder(3, Side::Sell, 3);

    ASSERT_EQ(trades.size(), 2u);
    EXPECT_EQ(trades[0].makerId, 1u);
    EXPECT_EQ(trades[0].takerId, 3u);
    EXPECT_EQ(trades[0].price, 100);
    EXPECT_EQ(trades[0].quantity, 2);
    EXPECT_EQ(trades[1].makerId, 2u);
    EXPECT_EQ(trades[1].takerId, 3u);
    EXPECT_EQ(trades[1].price, 90);
    EXPECT_EQ(trades[1].quantity, 1);

    EXPECT_EQ(book.volumeAt(Side::Buy, 90), 1);  // order 2 has 1 left
    EXPECT_FALSE(book.bestAsk().has_value());    // nothing rested on the sell side
}

// ---------------- Flat-array book tests ----------------

TEST(Range, LimitOutsideRangeThrows) {
    OrderBook book(100, 200);

    EXPECT_THROW(book.addLimitOrder({1, Side::Buy, 99, 5}), std::invalid_argument);
    EXPECT_THROW(book.addLimitOrder({2, Side::Sell, 201, 5}), std::invalid_argument);
    EXPECT_FALSE(book.bestBid().has_value());  // rejected orders leave no trace
    EXPECT_FALSE(book.bestAsk().has_value());
}

TEST(Range, EdgesOfRangeAreAccepted) {
    OrderBook book(100, 200);

    book.addLimitOrder({1, Side::Buy, 100, 5});   // lowest valid price
    book.addLimitOrder({2, Side::Sell, 200, 5});  // highest valid price

    EXPECT_EQ(book.bestBid(), 100);
    EXPECT_EQ(book.bestAsk(), 200);
}

TEST(BestPrice, CancelBestAskMovesToNextLevel) {
    OrderBook book;
    book.addLimitOrder({1, Side::Sell, 101, 5});
    book.addLimitOrder({2, Side::Sell, 105, 5});  // gap of several empty ticks

    EXPECT_TRUE(book.cancel(1));

    EXPECT_EQ(book.bestAsk(), 105);  // skipped the empty 102-104 slots
}

TEST(BestPrice, CancelNonBestLevelKeepsBest) {
    OrderBook book;
    book.addLimitOrder({1, Side::Buy, 100, 5});
    book.addLimitOrder({2, Side::Buy, 95, 5});

    EXPECT_TRUE(book.cancel(2));  // a deeper level, not the best

    EXPECT_EQ(book.bestBid(), 100);
}

TEST(BestPrice, FillThroughLevelsUpdatesBest) {
    OrderBook book;
    book.addLimitOrder({1, Side::Buy, 100, 2});
    book.addLimitOrder({2, Side::Buy, 97, 2});
    book.addLimitOrder({3, Side::Buy, 94, 2});

    book.addLimitOrder({4, Side::Sell, 97, 4});  // takes the 100 and 97 levels

    EXPECT_EQ(book.bestBid(), 94);
}

TEST(BestPrice, NewBetterOrderBecomesBest) {
    OrderBook book;
    book.addLimitOrder({1, Side::Sell, 105, 5});
    book.addLimitOrder({2, Side::Sell, 103, 5});  // better (lower) ask

    EXPECT_EQ(book.bestAsk(), 103);
}

TEST(BestPrice, EmptyingWholeSideClearsBest) {
    OrderBook book;
    book.addLimitOrder({1, Side::Buy, 100, 3});

    book.addMarketOrder(2, Side::Sell, 3);  // consumes the only bid

    EXPECT_FALSE(book.bestBid().has_value());
}

// ---------------- Node pool tests ----------------

TEST(Pool, ReusedSlotIsNotReachableByOldId) {
    OrderBook book;
    book.addLimitOrder({1, Side::Sell, 101, 5});
    EXPECT_TRUE(book.cancel(1));                   // slot for order 1 goes to the free list

    book.addLimitOrder({2, Side::Buy, 95, 7});     // likely reuses order 1's slot

    EXPECT_FALSE(book.cancel(1));                  // old ID must not reach the new order
    EXPECT_EQ(book.volumeAt(Side::Buy, 95), 7);    // order 2 untouched
    EXPECT_EQ(book.bestBid(), 95);
    EXPECT_FALSE(book.bestAsk().has_value());

    EXPECT_TRUE(book.cancel(2));                   // and the new order is cancellable by its own ID
    EXPECT_FALSE(book.bestBid().has_value());
}