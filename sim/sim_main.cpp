#include <cstdint>
#include <iostream>
#include <random>

#include "orderbook/order_book.h"

using namespace orderbook;

int main() {
    const int kSteps = 10'000;
    std::mt19937_64 rng(42);  // fixed seed: reproducible runs
    std::uniform_int_distribution<int> coin(0, 1);

    Price truePrice = 10000;

    for (int step = 0; step < kSteps; ++step) {
        if (coin(rng)) {truePrice++;}
        else {truePrice--;}

        if (step % 1000 == 0) {
            std::cout << "step " << step << "  true price " << truePrice << "\n";
        }
    }
    std::cout << "final true price " << truePrice << "\n";
}