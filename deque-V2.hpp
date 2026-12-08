#pragma once

#include <cstddef>
#include <stdexcept>
#include <vector>

using S = std::size_t;
using P = std::ptrdiff_t;

// Block-based double-ended queue.
//
// Layout: nodes (fixed-size buffers of CAP elements) are organized into
// arrays of m_k nodes. All arrays form a closed ring through node-level
// left/right links. Two cursors (_m_cur_left_node / _m_cur_right_node)
// mark the boundaries between "owned by left growth", "owned by right
// growth", and "free" regions on the ring:
//
//   ring order (walking right from curR):
//     [free arc] curR ... (right-grown nodes) ... (left-grown nodes) ... curL [free arc]
//
// Left grows leftward (curL moves to node.left), right grows rightward
// (curR moves to node.right). The vector _m_data keeps every allocated
// array for ownership; its element order is kept identical to the ring
// order, so per-cursor indices (data_index = which array, nodes_index =
// which node inside that array) can be advanced with pure wrap-around
// arithmetic instead of pointer chasing.
//
// Key invariants:
//   1. vector order == ring order (add_cap must splice at ARRAY BOUNDARIES,
//      never at cursor nodes, or the two diverge).
//   2. add_cap() is only reached when the pushing cursor sits on its
//      array's boundary node (guarded by nodes_index checks in push_*),
//      i.e. there is no whole spare array between the cursors.
//   3. Each node belongs to exactly one side while it is being filled:
//      a left-owned node stores elements in [m_left_value, CAP-1]
//      (grown downward from CAP); a right-owned node stores elements
//      in [0, m_right_value] (grown upward from -1).
template <typename V, S cap_digit = 8>

class deque
{

    // elements per node; always a power of two (1 << cap_digit)
    static constexpr S CAP = 1<<cap_digit;

        private:

// One fixed-size block plus its position in the ring.
struct node
{


    V* _m_data;
    // Left side occupies [m_left_value, CAP-1]; empty-when-initialized
    // sentinel is m_left_value == CAP (see new_left).
    S m_left_value;
    // Right side occupies [0, m_right_value]; empty-when-initialized
    // sentinel is m_right_value == (S)-1 (see new_right). Relies on
    // unsigned wraparound: -1 becomes SIZE_MAX, so m_right_value -
    // m_left_value + 1 == 0 for an untouched node.
    S m_right_value;

    node* _m_this_left_node;
    node* _m_this_right_node;



node() { _m_data = new V[CAP]; }

// Claim this node for the LEFT side: next push writes at CAP-1 and
// moves downward. m_right_value = CAP-1 marks "no right-side elements".
void new_left() { m_left_value = CAP; m_right_value = CAP-1; }
// Claim this node for the RIGHT side: next push writes at 0 and moves
// upward. m_left_value = 0 marks "no left-side elements";
// m_right_value = -1 (SIZE_MAX) is the empty sentinel.
void new_right() { m_right_value = -1; m_left_value = 0; }

// Copy/move into the next free slot on the left, then shrink the
// left boundary. Element lands at the returned/old m_left_value - 1.
auto push_left(const V& value)
    {
        V& slot = _m_data[m_left_value-1];
        slot = value;
        --m_left_value;
    }
auto push_left(V&& value)
    {
        V& slot = _m_data[m_left_value-1];
        slot = static_cast<V&&>(value);
        --m_left_value;
    }
// Copy/move into the next free slot on the right, then grow the
// right boundary.
auto push_right(const V& value)
    {
        V& slot = _m_data[m_right_value+1];
        slot = value;
        ++m_right_value;
    }
auto push_right(V&& value)
    {
        V& slot = _m_data[m_right_value+1];
        slot = static_cast<V&&>(value);
        ++m_right_value;
    }

// Extract by move: returns the element and advances the boundary.
// move_left pops the front (smallest index of the left range),
// move_right pops the back (largest index of the right range).
auto move_left() { return static_cast<V&&>(_m_data[m_left_value++]); }
auto move_right() { return static_cast<V&&>(_m_data[m_right_value--]); }

// Discard-only variants (no value returned).
auto pop_left() { ++m_left_value; }
auto pop_right() { --m_right_value; }

// References to the first/last element of this node's ranges.
auto left() -> V& { return _m_data[m_left_value]; }
auto right() -> V& { return _m_data[m_right_value]; }

auto left() const noexcept -> const V& { return _m_data[m_left_value]; }
auto right() const noexcept -> const V& { return _m_data[m_right_value]; }

// Free slots in this node = CAP - used, where used is the span
// [m_left_value, m_right_value]. An untouched/empty node reports CAP.
auto cap() const noexcept -> S { return CAP - (m_right_value - m_left_value + 1); }

~node() { delete[] _m_data; }


};


    // ownership list of node arrays; order == ring order (invariant 1)
    std::vector<node*> _m_data;

    // unused (kept from earlier designs); the ring needs no head/tail
    node* _m_first_node;
    node* _m_last_node;

    // boundary cursors: front-most element lives at curL, back-most at curR
    node* _m_cur_left_node;
    node* _m_cur_right_node;

    // per-cursor position in _m_data terms (see invariants above)
    S m_left_data_index;     // array index of curL's node
    P m_left_nodes_index;    // node index of curL within that array (signed: wrap uses -1)
    S m_right_data_index;    // array index of curR's node
    P m_right_nodes_index;   // node index of curR within that array

    S m_element_count;       // total live elements
    S m_k_digit;             // log2 hint of m_k (reserved for operator[])
    S m_k;                   // nodes per array, chosen so one array ~ 1 KB

// Insert one new array of m_k nodes into the ring at the array
// boundary between curR's array and curL's array (invariant 2), and
// register it in _m_data at the matching vector position.
//
// The splice point MUST be the boundary nodes, not the cursors:
//   ...endR(=[RDI][m_k-1]) -> new[0..m_k-1] -> startL(=[LDI][0])...
// Splicing at the cursor nodes would cut the still-free remainder of
// the boundary arrays out of the ring, breaking the
// "vector order == ring order" invariant and desyncing every index
// update afterwards (this was the corruption bug fixed here).
auto add_cap()
    {
        node* startL = &_m_data[m_left_data_index][0];      // curL array's first node (captured before insert shifts it)
        _m_data.insert(_m_data.begin() + m_left_data_index ,new node[m_k]);

        // keep indices pointing at the right arrays after the shift
        if (m_left_data_index < m_right_data_index)
            ++m_right_data_index;

        node* endR = &_m_data[m_right_data_index][m_k - 1]; // curR array's last node
        node* na  = _m_data[m_left_data_index];             // the freshly inserted array

        // link the new array internally
        for (auto i = 1; i < m_k - 1; ++i)
        {
            na[i]._m_this_left_node = &na[i - 1];
            na[i]._m_this_right_node = &na[i + 1];
        }
        na[0]._m_this_right_node = &na[1];
        na[m_k - 1]._m_this_left_node = &na[m_k - 2];

        // splice into the ring AT the array boundary:
        na[0]._m_this_left_node = endR;
        endR->_m_this_right_node = &na[0];
        na[m_k - 1]._m_this_right_node = startL;
        startL->_m_this_left_node = &na[m_k - 1];

        ++m_left_data_index;   // curL's own array moved one slot right
    }


        public:

// Initial state: 4 arrays (16-ish nodes) form the ring; curL starts at
// the last node of the last array, curR at the first node of the first
// array, both pointing into an empty interior.
deque()
    {
        // aim for ~1 KB of elements per array; clamp m_k to [4, 256]
        m_k = (1 << 10) / (sizeof(V) << cap_digit);
        m_k_digit = (10 - cap_digit) / sizeof(V);

        if (m_k < 1 << 2)  { m_k = 1 << 2;  m_k_digit = 2; }

        if (m_k > 1 << 8)  { m_k = 1 << 8;  m_k_digit = 8; }


        auto need_data = 4;
        // allocate arrays one by one; link inside each array as we go.
        // NOTE: cross-array links are made with indices i-1 / i-2 that
        // are already allocated at this point -- do NOT reference
        // _m_data[i+1] here, it does not exist yet (that OOB read was
        // the corrupted-ring bug).
        for (auto i = 0; i < need_data; ++i)
        {
            _m_data.push_back(new node[m_k]);
            for (auto u = 1; u < m_k-1; ++u)
            {
                _m_data[i][u]._m_this_left_node  = &_m_data[i][u-1];
                _m_data[i][u]._m_this_right_node = &_m_data[i][u+1];
            }
            _m_data[i][0]._m_this_right_node = &_m_data[i][1];
            _m_data[i][m_k-1]._m_this_left_node = &_m_data[i][m_k-2];
            if (1 < i && i < need_data)
            {
                _m_data[i-1][0]    ._m_this_left_node  = &_m_data[i-2][m_k-1];
                _m_data[i-1][m_k-1]._m_this_right_node = &_m_data[i]  [0];
            }
        }

        // close the ring (wrap edges between first/last arrays)
        _m_data.front()[0]    ._m_this_left_node  = &_m_data.back() [m_k-1];
        _m_data.back() [m_k-1]._m_this_right_node = &_m_data.front()[0];
        _m_data.front()[m_k-1]._m_this_right_node = &_m_data[1]            [0];
        _m_data.back() [0]    ._m_this_left_node  = &_m_data[need_data - 2][m_k-1];

        // cursors: left end at the ring tail array's last node,
        // right end at the head array's first node
        _m_cur_left_node  = &_m_data.back() [m_k - 1];
        _m_cur_right_node = &_m_data.front()[0];
        _m_cur_left_node ->new_left();
        _m_cur_right_node->new_right();

        m_left_data_index = need_data-1;
        m_right_data_index = 0;

        m_left_nodes_index = m_k-1;
        m_right_nodes_index = 0;

        m_element_count = 0;
    }

// Discard the front element. If curL's node is exhausted, advance
// curL rightward (that direction walks over older-left nodes toward
// the interior of the occupied arc) and update its indices.
auto pop_left()
    {
        if (m_element_count == 0)
            throw std::out_of_range("deque::pop_left() on empty deque!");

        if (_m_cur_left_node->cap() == CAP)
        {
            _m_cur_left_node = _m_cur_left_node->_m_this_right_node;
            ++m_left_nodes_index;
            if (m_left_nodes_index == m_k)
            {
                m_left_nodes_index = 0;
                ++m_left_data_index;
                if (m_left_data_index == _m_data.size())
                    m_left_data_index = 0;   // ring wrap in vector order
            }
        }

        _m_cur_left_node->pop_left();
        --m_element_count;
    }

// Discard the back element; mirror image of pop_left.
auto pop_right()
    {
        if (m_element_count == 0)
            throw std::out_of_range("deque::pop_right() on empty deque!");

        if (_m_cur_right_node->cap() == CAP)
        {
            _m_cur_right_node = _m_cur_right_node->_m_this_left_node;
            --m_right_nodes_index;
            if (m_right_nodes_index == -1)
            {
                m_right_nodes_index = m_k - 1;
                if (m_right_data_index == 0)
                    m_right_data_index = _m_data.size();
                --m_right_data_index;
            }
        }

        _m_cur_right_node->pop_right();
        --m_element_count;
    }


// Move the front element out and return it; same cursor advance as pop_left.
auto move_left()
    {
        if (_m_cur_left_node->cap() == CAP)
        {
            if (m_element_count == 0)
                throw std::out_of_range("deque::move_left() on empty deque!");

            _m_cur_left_node = _m_cur_left_node->_m_this_right_node;
            ++m_left_nodes_index;
            if (m_left_nodes_index == m_k)
            {
                m_left_nodes_index = 0;
                ++m_left_data_index;
                if (m_left_data_index == _m_data.size())
                    m_left_data_index = 0;
            }
        }
        --m_element_count;
        return _m_cur_left_node->move_left();
    }
// Move the back element out and return it; mirror of move_left.
auto move_right()
    {
        if (_m_cur_right_node->cap() == CAP)
        {
            if (m_element_count == 0)
                throw std::out_of_range("deque::move_right() on empty deque!");

            _m_cur_right_node = _m_cur_right_node->_m_this_left_node;
            --m_right_nodes_index;
            if (m_right_nodes_index == -1)
            {
                m_right_nodes_index = m_k-1;
                if (m_right_data_index == 0)
                    m_right_data_index = _m_data.size();
                --m_right_data_index;
            }
            //++m_right_cap_node;

            //pop_right_cap();
        }

        --m_element_count;
        return _m_cur_right_node->move_right();
    }

// Insert at the front. When curL's node is full (m_left_value == 0),
// step left onto the next ring node. The capacity check only applies
// at the array boundary (nodes_index == 0): add_cap is needed when no
// whole spare array separates the cursors (invariant 2).
auto push_left(const V& value)
    {
        if (_m_cur_left_node->m_left_value == 0)
        {
            if (m_left_nodes_index == 0)
                if (m_left_data_index - m_right_data_index == 1
                    ||
                    m_left_data_index == 0 && m_right_data_index == _m_data.size() - 1)
                    add_cap();

            _m_cur_left_node = _m_cur_left_node->_m_this_left_node;
            --m_left_nodes_index;
            if (m_left_nodes_index == -1)
            {
                m_left_nodes_index = m_k-1;
                if (m_left_data_index == 0)
                    m_left_data_index = _m_data.size();
                --m_left_data_index;
            }

            _m_cur_left_node->new_left();   // claim the node for the left side
        }

        _m_cur_left_node->push_left(value);
        ++m_element_count;
    }
auto push_left(V&& value)
    {
        if (_m_cur_left_node->m_left_value == 0)
        {
            if (m_left_nodes_index == 0)
                if (m_left_data_index - m_right_data_index == 1
                    ||
                    m_left_data_index == 0 && m_right_data_index == _m_data.size() - 1)
                    add_cap();

            _m_cur_left_node = _m_cur_left_node->_m_this_left_node;
            --m_left_nodes_index;
            if (m_left_nodes_index == -1)
            {
                m_left_nodes_index = m_k-1;
                if (m_left_data_index == 0)
                    m_left_data_index = _m_data.size();
                --m_left_data_index;
            }

            _m_cur_left_node->new_left();
        }

        _m_cur_left_node->push_left(static_cast<V&&>(value));
        ++m_element_count;
    }
// Insert at the back; mirror of push_left (boundary guard is
// nodes_index == m_k-1, the last node of curR's array).
auto push_right(const V& value)
    {
        if (_m_cur_right_node->m_right_value == CAP-1)
        {
            if (m_right_nodes_index == m_k-1)
                if (m_left_data_index - m_right_data_index == 1
                    ||
                    m_left_data_index == 0 && m_right_data_index == _m_data.size() - 1)
                    add_cap();

            _m_cur_right_node = _m_cur_right_node->_m_this_right_node;
            ++m_right_nodes_index;
            if (m_right_nodes_index == m_k)
            {
                m_right_nodes_index = 0;
                ++m_right_data_index;
                if (m_right_data_index == _m_data.size())
                    m_right_data_index = 0;
            }
            _m_cur_right_node->new_right();
        }

        _m_cur_right_node->push_right(value);
        ++m_element_count;
    }
auto push_right(V&& value)
    {
        if (_m_cur_right_node->m_right_value == CAP-1)
        {
            if (m_right_nodes_index == m_k-1)
                if (m_left_data_index - m_right_data_index == 1
                    ||
                    m_left_data_index == 0 && m_right_data_index == _m_data.size() - 1)
                    add_cap();

            _m_cur_right_node = _m_cur_right_node->_m_this_right_node;
            ++m_right_nodes_index;
            if (m_right_nodes_index == m_k)
            {
                m_right_nodes_index = 0;
                ++m_right_data_index;
                if (m_right_data_index == _m_data.size())
                    m_right_data_index = 0;
            }
            _m_cur_right_node->new_right();
        }

        _m_cur_right_node->push_right(static_cast<V&&>(value));
        ++m_element_count;
    }



// Reference to the front element; advances curL if its node is spent
// (this mutates cursor state, so left() is not const-usable on a
// fully-drained node without the throw).
auto left() -> V&
    {
        if (_m_cur_left_node->cap() == CAP)
        {
            if (m_element_count == 0)
                throw std::out_of_range("deque::left() on empty deque");

            _m_cur_left_node = _m_cur_left_node->_m_this_right_node;
            ++m_left_nodes_index;
            if (m_left_nodes_index == m_k)
            {
                m_left_nodes_index = 0;
                ++m_left_data_index;
                if (m_left_data_index == _m_data.size())
                    m_left_data_index = 0;
            }
        }

        return _m_cur_left_node->left();
    }
// Reference to the back element; mirror of left().
auto right() -> V&
    {
        if (_m_cur_right_node->cap() == CAP)
        {
            if (m_element_count == 0)
                throw std::out_of_range("deque::right() on empty deque!");

            _m_cur_right_node = _m_cur_right_node->_m_this_left_node;
            --m_right_nodes_index;
            if (m_right_nodes_index == -1)
            {
                m_right_nodes_index = m_k-1;
                if (m_right_data_index == 0)
                    m_right_data_index = _m_data.size();
                --m_right_data_index;
            }
            //++m_right_cap_node;
        }

        return _m_cur_right_node->right();
    }

// Non-mutating peek: steps one node further (without recording it)
// if the cursor node is empty. Correct only while the deque is
// non-empty (throws otherwise).
auto left() const -> const V&
    {
        const node *_cur = _m_cur_left_node;

        if (_cur->cap() == CAP)
        {
            if (m_element_count == 0)
                throw std::out_of_range("deque::left() on empty deque!");

            _cur = _cur->_m_this_right_node;
        }

        return _cur->left();
    }
auto right() const -> const V&
    {
        const node *_cur = _m_cur_right_node;

        if (_cur->cap() == CAP)
        {
            if (m_element_count == 0)
                throw std::out_of_range("deque::right() on empty deque!");

            _cur = _cur->_m_this_left_node;
        }

        return _cur->right();
    }

auto empty() const { return m_element_count == static_cast<S>(0); }
auto size() const { return m_element_count; }

/*
 * WIP random access. The ring + boundary-array layout does not give
 * O(1) index -> (array, node, slot) mapping yet; sketch kept here as a
 * note for a future redesign (chunked map like std::deque's _M_map).
auto operator[](S index) -> V&
    {
        index &= m_element_count;
        P v_index;
        P node_index;
        P data_index;
        if (index > 1 << cap_digit + m_k_digit)
        {
            index -= CAP - _m_cur_left_node->cap();
            index -= (m_k-m_left_data_index-1)*CAP;
            data_index = m_left_nodes_index + index>>(cap_digit + m_k_digit) + 1;
            index -= index>>(cap_digit + m_k_digit)<<(cap_digit + m_k_digit);
            if (data_index >= _data.size();)
                data_index -= _data.size();
        }
        if (index > 1 << cap_digit)
        {
            index -= CAP - _m_cur_left_node->cap();
            if (index <= (m_k-m_left_data_index-1)*)
            i = index >> digit;
            index -= i << digit;
            if (index == 0)
                return right();
            return
        }
    }
*/


// Free every node array registered in _m_data (vector order owns all
// of them, ring links are not needed for teardown).
~deque()
    {
        for (auto i : _m_data)
                delete[] i;
    }


};
