// Build:
// g++ -std=c++20 -O2 interleaved_deque_benchmark.cpp -o interleaved_deque_benchmark
// Run:
// interleaved_deque_benchmark [pairs] [median-repeats] [window]
//
// Each timed iteration performs one push and one pop.
// ratio = custom time / std::deque time; lower is faster.

#include "double-ended queue.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{

using Clock = std::chrono::steady_clock;

struct value64
{
    std::uint64_t words[8]{};
};

enum class side
{
    left,
    right
};

enum class mode
{
    push_right_pop_left,
    push_left_pop_right,
    push_right_pop_right,
    push_left_pop_left
};

struct config
{
    std::size_t pairs;
    int repeats;
    std::size_t window;
};

template <typename V>
V make_value(std::size_t index)
{
    if constexpr (std::is_same_v<V, std::string>)
    {
        std::string value(63, 'a');
        value += static_cast<char>('0' + index % 10);
        return value;
    }
    else if constexpr (std::is_same_v<V, value64>)
    {
        value64 value;
        value.words[0] = index + 1;
        value.words[7] = index ^ 0x9e3779b97f4a7c15ULL;
        return value;
    }
    else
    {
        return static_cast<V>(index + 1);
    }
}

template <typename V>
std::uint64_t token(const V& value)
{
    if constexpr (std::is_same_v<V, std::string>)
        return value.size() ^ static_cast<std::uint64_t>(value[0]);
    else if constexpr (std::is_same_v<V, value64>)
        return value.words[0] ^ value.words[7];
    else
        return static_cast<std::uint64_t>(value);
}

template <typename Container, typename V>
void push(Container& queue, const V& value, side where)
{
    if constexpr (std::is_same_v<Container, std::deque<V>>)
    {
        if (where == side::left)
            queue.push_front(value);
        else
            queue.push_back(value);
    }
    else
    {
        if (where == side::left)
            queue.push_left(value);
        else
            queue.push_right(value);
    }
}

template <typename Container, typename V>
void pop(Container& queue, side where)
{
    if constexpr (std::is_same_v<Container, std::deque<V>>)
    {
        if (where == side::left)
            queue.pop_front();
        else
            queue.pop_back();
    }
    else
    {
        if (where == side::left)
            queue.pop_left();
        else
            queue.pop_right();
    }
}

template <typename Container, typename V>
const V& endpoint(Container& queue, side where)
{
    if constexpr (std::is_same_v<Container, std::deque<V>>)
    {
        if (where == side::left)
            return queue.front();
        else
            return queue.back();
    }
    else
    {
        if (where == side::left)
            return queue.left();
        else
            return queue.right();
    }
}

std::pair<side, side> endpoints(mode value)
{
    switch (value)
    {
    case mode::push_right_pop_left:
        return {side::right, side::left};
    case mode::push_left_pop_right:
        return {side::left, side::right};
    case mode::push_right_pop_right:
        return {side::right, side::right};
    case mode::push_left_pop_left:
        return {side::left, side::left};
    }
    throw std::runtime_error("invalid mode");
}

const char* mode_name(mode value)
{
    switch (value)
    {
    case mode::push_right_pop_left:
        return "push-right / pop-left ";
    case mode::push_left_pop_right:
        return "push-left  / pop-right";
    case mode::push_right_pop_right:
        return "push-right / pop-right";
    case mode::push_left_pop_left:
        return "push-left  / pop-left ";
    }
    return "unknown";
}

template <typename Queue, typename V>
double run_once(
    const config& current,
    const std::vector<V>& pool,
    side push_side,
    side pop_side)
{
    Queue queue;
    for (std::size_t i = 0; i < current.window; ++i)
    {
        const V& value = pool[i % pool.size()];
        push<Queue, V>(queue, value, push_side);
    }

    std::uint64_t sink = 0;
    const auto begin = Clock::now();
    for (std::size_t i = 0; i < current.pairs; ++i)
    {
        const V& value = pool[i % pool.size()];
        push<Queue, V>(queue, value, push_side);
        sink += token(endpoint<Queue, V>(queue, pop_side));
        pop<Queue, V>(queue, pop_side);
    }
    const auto end = Clock::now();

    if (queue.size() != current.window)
        throw std::runtime_error("steady-state size mismatch");

    volatile std::uint64_t observed = sink;
    (void)observed;
    return std::chrono::duration<double>(end - begin).count();
}

template <typename V, S cap_digit>
double benchmark_custom(
    const config& current,
    const std::vector<V>& pool,
    side push_side,
    side pop_side)
{
    std::vector<double> samples;
    samples.reserve(current.repeats);
    for (int repeat = 0; repeat < current.repeats; ++repeat)
    {
        samples.push_back(
            run_once<deque<V, cap_digit>, V>(
                current, pool, push_side, pop_side));
    }
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}

template <typename V>
double benchmark_std(
    const config& current,
    const std::vector<V>& pool,
    side push_side,
    side pop_side)
{
    std::vector<double> samples;
    samples.reserve(current.repeats);
    for (int repeat = 0; repeat < current.repeats; ++repeat)
    {
        samples.push_back(
            run_once<std::deque<V>, V>(
                current, pool, push_side, pop_side));
    }
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}

template <typename V, S cap_digit>
void run_type(
    const config& current,
    const char* type_name,
    const std::vector<V>& pool)
{
    constexpr std::array<mode, 4> modes{
        mode::push_right_pop_left,
        mode::push_left_pop_right,
        mode::push_right_pop_right,
        mode::push_left_pop_left};

    for (const mode current_mode : modes)
    {
        const auto [push_side, pop_side] = endpoints(current_mode);
        const double custom =
            benchmark_custom<V, cap_digit>(
                current, pool, push_side, pop_side);
        const double standard =
            benchmark_std<V>(
                current, pool, push_side, pop_side);
        const double custom_ns = custom * 1e9 / current.pairs;
        const double standard_ns = standard * 1e9 / current.pairs;

        std::cout << std::left
                  << std::setw(5) << (S{1} << cap_digit)
                  << std::setw(10) << type_name
                  << std::setw(30) << mode_name(current_mode)
                  << std::right << std::fixed << std::setprecision(3)
                  << std::setw(13) << custom_ns
                  << std::setw(13) << standard_ns
                  << std::setw(10) << custom_ns / standard_ns
                  << "x\n";
    }
    std::cout << '\n';
}

template <typename V>
void run_caps(
    const config& current,
    const char* type_name,
    const std::vector<V>& pool)
{
    run_type<V, 4>(current, type_name, pool);
    run_type<V, 6>(current, type_name, pool);
    run_type<V, 8>(current, type_name, pool);
    run_type<V, 10>(current, type_name, pool);
}

template <typename V>
std::vector<V> make_pool()
{
    std::vector<V> pool;
    pool.reserve(256);
    for (std::size_t i = 0; i < 256; ++i)
        pool.push_back(make_value<V>(i));
    return pool;
}

} // namespace

int main(int argc, char** argv)
{
    std::cout << std::unitbuf;
    config current{300'000, 5, 8'192};
    if (argc >= 2)
        current.pairs = static_cast<std::size_t>(std::stoull(argv[1]));
    if (argc >= 3)
        current.repeats = std::stoi(argv[2]);
    if (argc >= 4)
        current.window = static_cast<std::size_t>(std::stoull(argv[3]));

    if (current.pairs == 0 || current.repeats <= 0 || current.window == 0)
    {
        std::cerr << "usage: interleaved_deque_benchmark "
                     "[pairs>=1] [repeats>=1] [window>=1]\n";
        return 1;
    }

    std::cout
        << "push+pop pairs: " << current.pairs
        << ", repeats: " << current.repeats
        << ", steady-state window: " << current.window
        << ", compiler: " << __VERSION__
        << "\n\n"
        << std::left << std::setw(5) << "CAP"
        << std::setw(10) << "V"
        << std::setw(30) << "interleaved push / pop"
        << std::right
        << std::setw(13) << "custom ns/pair"
        << std::setw(13) << "std ns/pair"
        << std::setw(10) << "ratio"
        << '\n';

    const auto u32_pool = make_pool<std::uint32_t>();
    const auto u64_pool = make_pool<std::uint64_t>();
    const auto value64_pool = make_pool<value64>();
    const auto string_pool = make_pool<std::string>();

    run_caps(current, "u32", u32_pool);
    run_caps(current, "u64", u64_pool);
    run_caps(current, "value64", value64_pool);
    run_caps(current, "string", string_pool);

    std::cout << "ratio < 1 means custom deque is faster; each iteration "
                 "reads the drain endpoint before pop to prevent dead-code "
                 "elimination.\n";
    return 0;
}
