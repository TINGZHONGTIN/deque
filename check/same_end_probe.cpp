// Isolated probe for push-right + read-right + pop-right.
// This file is an experimental copy; it does not modify the deque header.

#include "double-ended queue.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iomanip>
#include <iostream>
#include <type_traits>
#include <vector>

namespace
{

using Clock = std::chrono::steady_clock;

struct value64
{
    std::uint64_t words[8]{};
};

template <typename Container>
void push_right(Container& queue, const value64& value)
{
    if constexpr (std::is_same_v<Container, std::deque<value64>>)
        queue.push_back(value);
    else
        queue.push_right(value);
}

template <typename Container>
value64& right(Container& queue)
{
    if constexpr (std::is_same_v<Container, std::deque<value64>>)
        return queue.back();
    else
        return queue.right();
}

template <typename Container>
void pop_right(Container& queue)
{
    if constexpr (std::is_same_v<Container, std::deque<value64>>)
        queue.pop_back();
    else
        queue.pop_right();
}

template <typename Queue>
double run_once(
    std::size_t operations,
    std::size_t window,
    const value64& value)
{
    Queue queue;
    for (std::size_t i = 0; i < window; ++i)
        push_right(queue, value);

    std::uint64_t sink = 0;
    const auto begin = Clock::now();
    for (std::size_t i = 0; i < operations; ++i)
    {
        push_right(queue, value);
        const value64& current = right(queue);
        sink += current.words[0] ^ current.words[7];
        pop_right(queue);
    }
    const auto end = Clock::now();

    volatile std::uint64_t observed = sink;
    (void)observed;
    if (queue.size() != window)
        throw std::runtime_error("size mismatch");
    return std::chrono::duration<double>(end - begin).count();
}

template <typename Queue>
double benchmark(
    std::size_t operations,
    std::size_t window,
    int repeats,
    const value64& value)
{
    std::vector<double> samples;
    samples.reserve(static_cast<std::size_t>(repeats));
    for (int i = 0; i < repeats; ++i)
        samples.push_back(run_once<Queue>(operations, window, value));
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}

template <S cap_digit>
void test_cap(
    std::size_t operations,
    std::size_t window,
    int repeats,
    const value64& value)
{
    const double custom =
        benchmark<deque<value64, cap_digit>>(
            operations, window, repeats, value);
    const double standard =
        benchmark<std::deque<value64>>(
            operations, window, repeats, value);
    const double custom_ns = custom * 1e9 / operations;
    const double standard_ns = standard * 1e9 / operations;

    std::cout
        << std::left << std::setw(8) << (S{1} << cap_digit)
        << std::right << std::fixed << std::setprecision(3)
        << std::setw(16) << custom_ns
        << std::setw(16) << standard_ns
        << std::setw(12) << custom_ns / standard_ns
        << "x\n";
}

} // namespace

int main()
{
    constexpr std::size_t operations = 5'000'000;
    constexpr std::size_t window = 8'193;
    constexpr int repeats = 7;

    value64 value;
    value.words[0] = 0x1122334455667788ULL;
    value.words[7] = 0x8877665544332211ULL;

    std::cout
        << "operations=" << operations
        << ", window=" << window
        << ", repeats=" << repeats
        << ", per iteration=push-right/read-right/pop-right\n\n"
        << std::left << std::setw(8) << "CAP"
        << std::right
        << std::setw(16) << "custom ns/op"
        << std::setw(16) << "std ns/op"
        << std::setw(12) << "ratio"
        << '\n';

    test_cap<4>(operations, window, repeats, value);
    test_cap<6>(operations, window, repeats, value);
    test_cap<8>(operations, window, repeats, value);
    test_cap<10>(operations, window, repeats, value);
    return 0;
}
