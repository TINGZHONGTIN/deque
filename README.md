# deque

A hand-written block-based double-ended queue in C++20, header-only.

Layout: fixed-size nodes (`CAP = 1 << cap_digit` elements each) grouped into
arrays of `m_k` nodes. All arrays form a closed ring through node-level
links; two cursors walk outward from opposite sides of the ring. A
`std::vector<node*>` owns the arrays and keeps vector order identical to
ring order.

## Usage

```cpp
#include "deque-V2.hpp"

deque<int> d;                 // CAP = 256, ~1KB node arrays
deque<int, 6> e;              // CAP = 64 (cap_digit = log2(CAP))

d.push_right(1);              // back insert (copy)
d.push_right(std::move(x));   // back insert (move)
d.push_left(2);               // front insert (copy/move overloads)

d.left();   d.right();        // references to front/back (throws if empty)
d.move_left();  d.move_right(); // extract front/back by move (throws if empty)
d.pop_left();   d.pop_right();  // discard front/back (throws if empty)

d.size();   d.empty();
```

## Verified

- Randomized differential test vs `std::deque`: 300 trials x 20 000 ops x
  4 tiers (CAP = 2/4/8/256) — all pass.
- 8 scenario suites: one-sided growth to 500k, alternating both ends to
  200k, 50 fill/drain cycles, interleaved peek/pop, empty-state
  exception contract, CAP=2 micro stress (2000 reps), 2M-op mixed
  random — all pass.
- Benchmarks (`-O2`, vs `std::deque`): push_back 1.01x, push_front
  1.06x, pop_left 0.35x, mixed 0.98x (lower = faster).

## Key properties & caveats (read before using with non-trivial types)

- **No per-element construction/destruction.** Slots are created once by
  `new V[CAP]` (default-constructed) and freed by `delete[]` at node
  teardown. Insertion overwrites live objects via `operator=`; `move_*`
  leaves moved-from objects alive. Therefore `V` must be
  **default-constructible and copy/move-assignable**. Types that are
  non-assignable (e.g. holding `const`/reference members) are **not
  supported**. Elements requiring explicit construction arguments cannot
  be stored (no placement new / `std::construct_at` path).
- **Capacity never shrinks.** `_m_data` only grows via `add_cap`;
  drained space stays allocated. No shrink-to-fit.
- **Not thread-safe (lock-free in the "no synchronization at all"
  sense).** Single-threaded only; no atomics, no memory ordering
  guarantees.
- Empty-container access (`pop_*/move_*/left/right`) throws
  `std::out_of_range`.
- `operator[]` is **not implemented** (sketch commented out at the end
  of the header; the current ring layout has no O(1) index mapping —
  a chunked map like `std::deque::_M_map` would be the way in).
- `cap_digit` must keep `1 << cap_digit` in a sane range; CAP is always
  a power of two, and `m_k` is clamped to `[4, 256]` targeting ~1 KB per
  node array.

## Design notes / history

- v1 (`deque-V1.hpp`): append-only chain, per-side free-node counters.
  Correct everywhere but 3-6x slower than `std::deque` (one `new node`
  per block, scattered heap).
- v2 (`deque-V2.hpp`, this one): array batches + closed ring + index
  bookkeeping, matching `std::deque` speed. Two structural bugs were
  fixed during development, both recorded in comments:
  1. constructor linked `_m_data[i+1]` before it existed (OOB read ->
     corrupted ring edges);
  2. `add_cap` spliced new arrays at the *cursor nodes* instead of the
     *array boundaries*, desyncing vector order from ring order and
     eventually letting the two cursors overwrite each other (silent
     data corruption, only caught by randomized diff).
  With boundary splicing + boundary-node fullness guards the three
  bookkeeping systems (ring links, vector order, cursor indices) stay
  in sync by construction.

## Files

- `deque-V2.hpp` — main implementation (English comments inline).
- `deque-V1.hpp` — previous architecture, kept for reference.
- `check/` — differential tests and benchmarks vs `std::deque`.
- `main.cpp` — scratch playground (stale include; not part of the build).
