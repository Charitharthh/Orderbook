#include <gtest/gtest.h>
#include "orderbook/order.h"

using namespace orderbook;  // fine in a .cpp file: it only affects this file

TEST(OrderTypes, CanCreateOrder) {
    Order o{1, Side::Buy, 10100, 5};  // id=1, buy, price 101.00 in ticks, 5 units

    EXPECT_EQ(o.id, 1u);
    EXPECT_EQ(o.side, Side::Buy);
    EXPECT_EQ(o.price, 10100);
    EXPECT_EQ(o.quantity, 5);
}