// Build:
// g++ -std=c++20 -O2 deque_benchmark.cpp -o deque_benchmark
// Run:
// deque_benchmark [operations-per-phase] [median-repeats]
//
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

struct benchmark_config
{
    std::size_t operations;
    int repeats;
};

enum class fill_end
{
    left,
    right
};

enum class drain_end
{
    left,
    right
};

enum class mode
{
    fill_right_drain_left,
    fill_left_drain_right,
    fill_right_drain_right,
    fill_left_drain_left
};

struct timing
{
    double fill_seconds;
    double drain_seconds;
};

template <typename V>
struct make_value
{
    static V create(std::size_t index)
    {
        return V{index + 1};
    }
};

template <>
struct make_value<std::uint32_t>
{
    static std::uint32_t create(std::size_t index)
    {
        return static_cast<std::uint32_t>(index + 1);
    }
};

template <>
struct make_value<std::uint64_t>
{
    static std::uint64_t create(std::size_t index)
    {
        return static_cast<std::uint64_t>(index + 1);
    }
};

template <>
struct make_value<value64>
{
    static value64 create(std::size_t index)
    {
        value64 value;
        value.words[0] = index + 1;
        value.words[7] = index ^ 0x9e3779b97f4a7c15ULL;
        return value;
    }
};

template <>
struct make_value<std::string>
{
    static std::string create(std::size_t index)
    {
        std::string value(63, 'a');
        value += static_cast<char>('0' + index % 10);
        return value;
    }
};

template <typename Container, typename V>
void push_left(Container& queue, V& value)
{
    if constexpr (std::is_same_v<Container, std::deque<V>>)
        queue.push_front(value);
    else
        queue.push_left(value);
}

template <typename Container, typename V>
void push_right(Container& queue, V& value)
{
    if constexpr (std::is_same_v<Container, std::deque<V>>)
        queue.push_back(value);
    else
        queue.push_right(value);
}

template <typename Container, typename V>
void pop_left(Container& queue)
{
    if constexpr (std::is_same_v<Container, std::deque<V>>)
        queue.pop_front();
    else
        queue.pop_left();
}

template <typename Container, typename V>
void pop_right(Container& queue)
{
    if constexpr (std::is_same_v<Container, std::deque<V>>)
        queue.pop_back();
    else
        queue.pop_right();
}

template <typename V>
std::uint64_t value_token(const V& value)
{
    if constexpr (std::is_same_v<V, std::string>)
    {
        return value.size() ^ static_cast<std::uint64_t>(value[0]);
    }
    else if constexpr (std::is_same_v<V, value64>)
    {
        return value.words[0] ^ value.words[7];
    }
    else
    {
        return static_cast<std::uint64_t>(value);
    }
}

template <typename Container, typename V>
const V& left_value(Container& queue)
{
    if constexpr (std::is_same_v<Container, std::deque<V>>)
        return queue.front();
    else
        return queue.left();
}

template <typename Container, typename V>
const V& right_value(Container& queue)
{
    if constexpr (std::is_same_v<Container, std::deque<V>>)
        return queue.back();
    else
        return queue.right();
}

template <typename F>
double measure(F&& function)
{
    const auto begin = Clock::now();
    function();
    const auto end = Clock::now();
    return std::chrono::duration<double>(end - begin).count();
}

template <typename V>
void fill(V& queue, V& value, std::size_t operations, fill_end end)
{
    if (end == fill_end::left)
    {
        for (std::size_t i = 0; i < operations; ++i)
            push_left(queue, value);
    }
    else
    {
        for (std::size_t i = 0; i < operations; ++i)
            push_right(queue, value);
    }
}

template <typename Queue, typename V>
timing run_once(
    std::size_t operations,
    V& value,
    fill_end fill_from,
    drain_end drain_from)
{
    Queue queue;
    const double fill_seconds = measure([&] {
        if (fill_from == fill_end::left)
        {
            for (std::size_t i = 0; i < operations; ++i)
                push_left(queue, value);
        }
        else
        {
            for (std::size_t i = 0; i < operations; ++i)
                push_right(queue, value);
        }
    });

    if (queue.size() != operations)
        throw std::runtime_error("fill size mismatch");

    std::uint64_t sink = 0;
    const double drain_seconds = measure([&] {
        if (drain_from == drain_end::left)
        {
            for (std::size_t i = 0; i < operations; ++i)
            {
                sink += value_token(left_value<Queue, V>(queue));
                pop_left<Queue, V>(queue);
            }
        }
        else
        {
            for (std::size_t i = 0; i < operations; ++i)
            {
                sink += value_token(right_value<Queue, V>(queue));
                pop_right<Queue, V>(queue);
            }
        }
    });

    if (!queue.empty())
        throw std::runtime_error("drain size mismatch");

    volatile std::uint64_t observed_sink = sink;
    (void)observed_sink;
    return {fill_seconds, drain_seconds};
}

double median(std::vector<double> samples)
{
    std::sort(samples.begin(), samples.end());
    const std::size_t middle = samples.size() / 2;
    if (samples.size() % 2 == 0)
        return (samples[middle - 1] + samples[middle]) / 2.0;
    return samples[middle];
}

template <typename V, S cap_digit>
timing benchmark_custom(
    const benchmark_config& config,
    V& value,
    fill_end fill_from,
    drain_end drain_from)
{
    std::vector<double> fills;
    std::vector<double> drains;
    fills.reserve(config.repeats);
    drains.reserve(config.repeats);

    for (int repeat = 0; repeat < config.repeats; ++repeat)
    {
        const timing result =
            run_once<deque<V, cap_digit>>(
                config.operations, value, fill_from, drain_from);
        fills.push_back(result.fill_seconds);
        drains.push_back(result.drain_seconds);
    }

    return {median(std::move(fills)), median(std::move(drains))};
}

template <typename V>
timing benchmark_std(
    const benchmark_config& config,
    V& value,
    fill_end fill_from,
    drain_end drain_from)
{
    std::vector<double> fills;
    std::vector<double> drains;
    fills.reserve(config.repeats);
    drains.reserve(config.repeats);

    for (int repeat = 0; repeat < config.repeats; ++repeat)
    {
        const timing result =
            run_once<std::deque<V>>(
                config.operations, value, fill_from, drain_from);
        fills.push_back(result.fill_seconds);
        drains.push_back(result.drain_seconds);
    }

    return {median(std::move(fills)), median(std::move(drains))};
}

const char* mode_name(mode value)
{
    switch (value)
    {
    case mode::fill_right_drain_left:
        return "fill-right / drain-left ";
    case mode::fill_left_drain_right:
        return "fill-left  / drain-right";
    case mode::fill_right_drain_right:
        return "fill-right / drain-right";
    case mode::fill_left_drain_left:
        return "fill-left  / drain-left ";
    }
    return "unknown";
}

std::pair<fill_end, drain_end> endpoints(mode value)
{
    switch (value)
    {
    case mode::fill_right_drain_left:
        return {fill_end::right, drain_end::left};
    case mode::fill_left_drain_right:
        return {fill_end::left, drain_end::right};
    case mode::fill_right_drain_right:
        return {fill_end::right, drain_end::right};
    case mode::fill_left_drain_left:
        return {fill_end::left, drain_end::left};
    }
    throw std::runtime_error("unknown mode");
}

double ratio(double custom, double standard)
{
    if (standard == 0.0)
        return 0.0;
    return custom / standard;
}

void print_header(std::size_t operations, int repeats)
{
    std::cout
        << "operations per phase: " << operations
        << ", repeats: " << repeats
        << ", compiler: " << __VERSION__
        << "\n\n"
        << std::left << std::setw(5) << "CAP"
        << std::setw(10) << "V"
        << std::setw(30) << "fill / drain"
        << std::right
        << std::setw(12) << "custom ms"
        << std::setw(12) << "std ms"
        << std::setw(10) << "ratio"
        << '\n';
}

template <typename V, S cap_digit>
void run_type(
    const benchmark_config& config,
    const char* type_name,
    const std::array<mode, 4>& modes)
{
    V value = make_value<V>::create(0);

    for (const mode current_mode : modes)
    {
        const auto [fill_from, drain_from] = endpoints(current_mode);
        const timing custom =
            benchmark_custom<V, cap_digit>(
                config, value, fill_from, drain_from);
        const timing standard =
            benchmark_std<V>(config, value, fill_from, drain_from);

        std::cout << std::left
                  << std::setw(5) << (S{1} << cap_digit)
                  << std::setw(10) << type_name
                  << std::setw(30) << mode_name(current_mode)
                  << std::right << std::fixed << std::setprecision(3)
                  << std::setw(12) << custom.fill_seconds * 1000.0
                  << std::setw(12) << standard.fill_seconds * 1000.0
                  << std::setw(9)
                  << ratio(custom.fill_seconds, standard.fill_seconds)
                  << "x\n"
                  << std::left << std::setw(5) << ""
                  << std::setw(10) << ""
                  << std::setw(30) << "  drain phase"
                  << std::right
                  << std::setw(12) << custom.drain_seconds * 1000.0
                  << std::setw(12) << standard.drain_seconds * 1000.0
                  << std::setw(9)
                  << ratio(custom.drain_seconds, standard.drain_seconds)
                  << "x\n";
    }
    std::cout << '\n';
}

template <typename V>
void run_caps(
    const benchmark_config& config,
    const char* type_name,
    const std::array<mode, 4>& modes)
{
    run_type<V, 4>(config, type_name, modes);
    run_type<V, 6>(config, type_name, modes);
    run_type<V, 8>(config, type_name, modes);
    run_type<V, 10>(config, type_name, modes);
}

} // namespace

int main(int argc, char** argv)
{
    std::cout << std::unitbuf;

    benchmark_config config{300'000, 5};
    if (argc >= 2)
        config.operations = static_cast<std::size_t>(std::stoull(argv[1]));
    if (argc >= 3)
        config.repeats = std::stoi(argv[2]);

    if (config.operations == 0 || config.repeats <= 0)
    {
        std::cerr << "usage: deque_benchmark [operations>=1] [repeats>=1]\n";
        return 1;
    }

    constexpr std::array<mode, 4> modes{
        mode::fill_right_drain_left,
        mode::fill_left_drain_right,
        mode::fill_right_drain_right,
        mode::fill_left_drain_left};

    print_header(config.operations, config.repeats);

    run_caps<std::uint32_t>(config, "u32", modes);
    run_caps<std::uint64_t>(config, "u64", modes);
    run_caps<value64>(config, "value64", modes);
    run_caps<std::string>(config, "string", modes);

    std::cout << "ratio < 1 means custom deque is faster; "
                 "each drain iteration reads one endpoint before pop "
                 "to prevent dead-code elimination.\n";
    return 0;
}
