#include <array>
#include <cstdint>
#include <deque>
#include <iostream>
#include <random>
#include <stdexcept>

#define private public
#include "double-ended queue.hpp"
#undef private

namespace
{
void require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

template <typename Actual, typename Expected>
void require_equal(const Actual& actual, const Expected& expected, const char* message)
{
    if (!(actual == expected))
        throw std::runtime_error(message);
}

template <typename V, std::size_t CAP>
void dump_state(const deque<V, CAP>& queue)
{
    const auto* node = queue._m_first_node;
    int index = 0;

    while (node != nullptr)
    {
        std::cerr << "node " << index++
                  << ": left=" << node->m_left_value
                  << ", right=" << node->m_right_value
                  << ", cap=" << node->cap()
                  << ", current-left=" << (node == queue._m_cur_left_node)
                  << ", current-right=" << (node == queue._m_cur_right_node)
                  << '\n';

        if (node == queue._m_last_node)
            break;
        node = node->_m_this_right_node;
    }

    std::cerr << "left bank=" << queue.m_left_cap_node
              << ", right bank=" << queue.m_right_cap_node
              << ", length=" << queue.m_len << '\n';
}
}

int main()
{
    int current_step = -1;
    int current_operation = -1;
    std::size_t current_expected_size = 0;
    std::array<int, 128> history{};
    deque<int, 32> actual;

    try
    {
        deque<int, 4> bank_transition;
        for (int i = 0; i < 33; ++i)
            bank_transition.push_right(i);
        bank_transition.pop_right();
        bank_transition.pop_left();
        try
        {
            bank_transition.pop_left();
        }
        catch (const char*)
        {
            std::cerr << "bank-transition reproduction failed with length="
                      << bank_transition.size() << '\n';
            dump_state(bank_transition);
            throw;
        }

        deque<std::int64_t> sample;
        sample.push_left(1);
        for (int i = 0; i < 10; ++i)
            sample.push_left(2);
        for (int i = 0; i < 10; ++i)
            sample.push_right(3);

        require_equal(sample.size(), 21, "sample size");
        require_equal(sample.left(), 2, "sample left");
        require_equal(sample.right(), 3, "sample right");

        while (!sample.empty())
            sample.pop_right();

        std::deque<int> expected;
        std::mt19937 rng(20261205);
        constexpr int operation_count = 200000;

        for (int step = 0; step < operation_count; ++step)
        {
            const int operation = static_cast<int>(rng() % 6);
            const int value = static_cast<int>(rng());
            current_step = step;
            current_operation = operation;
            current_expected_size = expected.size();
            history[static_cast<std::size_t>(step) % history.size()] = operation;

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
                if (!expected.empty())
                {
                    require_equal(actual.pop_left(), expected.front(), "pop_left value");
                    expected.pop_front();
                }
                break;
            case 3:
                if (!expected.empty())
                {
                    require_equal(actual.pop_right(), expected.back(), "pop_right value");
                    expected.pop_back();
                }
                break;
            case 4:
                require_equal(actual.empty(), expected.empty(), "empty state");
                if (!expected.empty())
                {
                    require_equal(actual.left(), expected.front(), "left value");
                    require_equal(actual.right(), expected.back(), "right value");
                }
                break;
            case 5:
                if (!expected.empty())
                {
                    require_equal(actual.left(), expected.front(), "front reference value");
                    require_equal(actual.right(), expected.back(), "back reference value");
                }
                break;
            }

            require_equal(actual.size(), expected.size(), "size mismatch");
        }

        while (!expected.empty())
        {
            require_equal(actual.pop_left(), expected.front(), "final drain value");
            expected.pop_front();
        }
        require(actual.empty(), "final empty state");

        std::cout << "all deque checks passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "check failed at step " << current_step
                  << ", operation " << current_operation
                  << ", expected size " << current_expected_size
                  << ": " << error.what() << '\n';
        dump_state(actual);
        std::cerr << "recent operations (oldest first; 0=push-left, "
                     "1=push-right, 2=pop-left, 3=pop-right, 4/5=peek):";
        const auto start = static_cast<std::size_t>(current_step + 1) % history.size();
        for (std::size_t i = 0; i < history.size() && static_cast<int>(i) <= current_step; ++i)
            std::cerr << ' ' << history[(start + i) % history.size()];
        std::cerr << '\n';
    }
    catch (const char* error)
    {
        std::cerr << "deque error at step " << current_step
                  << ", operation " << current_operation
                  << ", expected size " << current_expected_size
                  << ": " << error << '\n';
        dump_state(actual);
        std::cerr << "recent operations (oldest first; 0=push-left, "
                     "1=push-right, 2=pop-left, 3=pop-right, 4/5=peek):";
        const auto start = static_cast<std::size_t>(current_step + 1) % history.size();
        for (std::size_t i = 0; i < history.size() && static_cast<int>(i) <= current_step; ++i)
            std::cerr << ' ' << history[(start + i) % history.size()];
        std::cerr << '\n';
    }
    return 1;
}
