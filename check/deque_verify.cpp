#include "double-ended queue.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <iostream>
#include <random>
#include <stdexcept>

namespace
{

void require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

template <typename V>
void require_equal(const V& actual, const V& expected, const char* message)
{
    if (actual != expected)
        throw std::runtime_error(message);
}

template <S cap_digit>
void verify_cap(std::uint32_t seed)
{
    deque<int, cap_digit> actual;
    std::deque<int> expected;
    std::mt19937 rng(seed);

    for (std::size_t step = 0; step < 200'000; ++step)
    {
        int operation = static_cast<int>(rng() % 6);
        if (expected.empty())
            operation = static_cast<int>(rng() % 2);

        const int value = static_cast<int>(rng());
        switch (operation)
        {
        case 0:
            actual.push_left(value);
            expected.push_front(value);
            break;
        case 1:
            actual.push_right(value);
            expected.push_back(value);
            break;
        case 2:
            require_equal(actual.left(), expected.front(), "left value");
            actual.pop_left();
            expected.pop_front();
            break;
        case 3:
            require_equal(actual.right(), expected.back(), "right value");
            actual.pop_right();
            expected.pop_back();
            break;
        case 4:
            require_equal(actual.left(), expected.front(), "left peek");
            require_equal(actual.right(), expected.back(), "right peek");
            break;
        case 5:
            require_equal(actual.empty(), expected.empty(), "empty state");
            break;
        }

        require_equal(actual.size(), expected.size(), "size");
    }

    while (!expected.empty())
    {
        require_equal(actual.left(), expected.front(), "final left value");
        actual.pop_left();
        expected.pop_front();
    }
    require(actual.empty(), "final empty state");
}

} // namespace

int main()
{
    try
    {
        verify_cap<4>(0x1234'5678u);
        verify_cap<6>(0x2345'6789u);
        verify_cap<8>(0x3456'789au);
        verify_cap<10>(0x4567'89abu);
        std::cout << "deque randomized verification passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "deque randomized verification failed: "
                  << error.what() << '\n';
        return 1;
    }
}
