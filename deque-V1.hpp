#pragma once

#include <cstddef>
#include <stdexcept>

using S = std::size_t;

template <typename V, S CAP = 1 << 8>
class deque
{
private:
    struct node
    {

        V *_m_data;
        S m_left_value;
        S m_right_value;

        node *_m_this_left_node;
        node *_m_this_right_node;

        node() { _m_data = new V[CAP]; }

        void new_left()
        {
            m_left_value = CAP;
            m_right_value = CAP - 1;
        }
        void new_right()
        {
            m_right_value = -1;
            m_left_value = 0;
        }

        auto push_left(const V &value, S &m_len) -> V &
        {
            V &slot = _m_data[m_left_value - 1];
            slot = value;
            ++m_len;
            --m_left_value;
            return slot;
        }
        auto push_right(const V &value, S &m_len) -> V &
        {
            V &slot = _m_data[m_right_value + 1];
            slot = value;
            ++m_len;
            ++m_right_value;
            return slot;
        }

        auto pop_left() { return _m_data[m_left_value++]; }
        auto pop_right() { return _m_data[m_right_value--]; }

        auto left() -> V& { return _m_data[m_left_value]; }
        auto right() -> V& { return _m_data[m_right_value]; }

        auto left() const noexcept -> const V & { return _m_data[m_left_value]; }
        auto right() const noexcept -> const V & { return _m_data[m_right_value]; }

        auto cap() const noexcept -> S { return CAP - (m_right_value - m_left_value + 1); }

        ~node() { delete[] _m_data; }
    };

    node *_m_first_node;
    node *_m_last_node;

    node *_m_cur_left_node;
    node *_m_cur_right_node;

    S m_left_cap_node;
    S m_right_cap_node;
    S m_k;
    S m_len;

    void push_left_cap()
    {
        if (_m_cur_left_node->m_left_value == 0)
        {
            if (m_left_cap_node == 0)
                while (m_left_cap_node < 2 * m_k)
                {
                    _m_first_node->_m_this_left_node = new node;
                    _m_first_node->_m_this_left_node->_m_this_right_node = _m_first_node;
                    _m_first_node = _m_first_node->_m_this_left_node;
                    _m_first_node->new_left();
                    ++m_left_cap_node;
                }

            _m_cur_left_node = _m_cur_left_node->_m_this_left_node;
            --m_left_cap_node;
        }
    }
    void pop_left_cap()
    {
        if (m_left_cap_node > 4 * m_k)
            while (m_left_cap_node > 2 * m_k)
            {
                _m_first_node = _m_first_node->_m_this_right_node;
                delete _m_first_node->_m_this_left_node;
                --m_left_cap_node;
            }
    }
    void push_right_cap()
    {
        if (_m_cur_right_node->m_right_value == CAP - 1)
        {
            if (m_right_cap_node == 0)
                while (m_right_cap_node < 2 * m_k)
                {
                    _m_last_node->_m_this_right_node = new node;
                    _m_last_node->_m_this_right_node->_m_this_left_node = _m_last_node;
                    _m_last_node = _m_last_node->_m_this_right_node;
                    _m_last_node->new_right();
                    ++m_right_cap_node;
                }

            _m_cur_right_node = _m_cur_right_node->_m_this_right_node;
            --m_right_cap_node;
        }
    }
    void pop_right_cap()
    {
        if (m_right_cap_node > 4 * m_k)
            while (m_right_cap_node > 2 * m_k)
            {
                _m_last_node = _m_last_node->_m_this_left_node;
                delete _m_last_node->_m_this_right_node;
                --m_right_cap_node;
            }
    }

public:
    deque()
    {
        _m_cur_left_node =
            _m_cur_right_node =
                _m_first_node =
                    _m_last_node = new node;

        m_left_cap_node = 0;
        m_right_cap_node = 0;

        m_len = 0;

        m_k = 1024 / (CAP * sizeof(V));
        if (m_k < 4)
            m_k = 4;
        if (m_k > 1 << 8)
            m_k = 1 << 8;

        //_m_first_node->_m_this_left_node = nullptr;   freely choose
        //_m_first_node->_m_this_right_node = nullptr;  freely choose
        _m_cur_left_node->m_left_value = CAP >> 1;
        _m_cur_right_node->m_right_value = (CAP >> 1) - 1;

        push_left_cap();
        push_right_cap();
    }

    deque(const V &value)
    {
        _m_cur_left_node =
            _m_cur_right_node =
                _m_first_node =
                    _m_last_node = new node;

        m_left_cap_node = 0;
        m_right_cap_node = 0;

        m_len = 1;

        m_k = 1024 / (CAP * sizeof(V));
        if (m_k < 4)
            m_k = 4;
        if (m_k > 1 << 8)
            m_k = 1 << 8;

        //_m_first_node->_m_this_left_node = nullptr;
        //_m_first_node->_m_this_right_node = nullptr;
        _m_cur_left_node->m_left_value = CAP >> 1;
        _m_cur_right_node->m_right_value = CAP >> 1;

        push_left_cap();
        push_right_cap();

        _m_cur_left_node->_m_data[CAP >> 1] = value;
    }

    auto pop_left()
    {
        if (_m_cur_left_node->cap() == CAP)
        {
            if (m_len == 0)
                throw std::out_of_range("deque::pop_left() on empty deque!");

            _m_cur_left_node = _m_cur_left_node->_m_this_right_node;
            ++m_left_cap_node;

            pop_left_cap();
        }
        --m_len;
        return _m_cur_left_node->pop_left();
    }
    auto pop_right()
    {
        if (_m_cur_right_node->cap() == CAP)
        {
            if (m_len == 0)
                throw std::out_of_range("deque::pop_right() on empty deque!");

            _m_cur_right_node = _m_cur_right_node->_m_this_left_node;
            ++m_right_cap_node;

            pop_right_cap();
        }

        --m_len;
        return _m_cur_right_node->pop_right();
    }

    auto push_left(const V &value) -> V &
    {
        push_left_cap();
        return _m_cur_left_node->push_left(value, m_len);
    }
    auto push_right(const V &value) -> V &
    {
        push_right_cap();
        return _m_cur_right_node->push_right(value, m_len);
    }

    auto left() -> V &
    {
        if (_m_cur_left_node->cap() == CAP)
        {
            if (m_len == 0)
                throw std::out_of_range("deque::left() on empty deque");

            _m_cur_left_node = _m_cur_left_node->_m_this_right_node;
            ++m_left_cap_node;
        }

        return _m_cur_left_node->left();
    }
    auto right() -> V &
    {
        if (_m_cur_right_node->cap() == CAP)
        {
            if (m_len == 0)
                throw std::out_of_range("deque::right() on empty deque!");

            _m_cur_right_node = _m_cur_right_node->_m_this_left_node;
            ++m_right_cap_node;
        }

        return _m_cur_right_node->right();
    }

    auto left() const -> const V &
    {
        const node *_cur = _m_cur_left_node;

        if (_cur->cap() == CAP)
        {
            if (m_len == 0)
                throw std::out_of_range("deque::left() on empty deque!");

            _cur = _cur->_m_this_right_node;
        }

        return _cur->left();
    }
    auto right() const -> const V &
    {
        const node *_cur = _m_cur_right_node;

        if (_cur->cap() == CAP)
        {
            if (m_len == 0)
                throw std::out_of_range("deque::right() on empty deque!");

            _cur = _cur->_m_this_left_node;
        }

        return _cur->right();
    }

    auto empty() const -> bool { return m_len == static_cast<S>(0); }
    auto size() const -> S { return m_len; }

    ~deque()
    {
        auto i = _m_last_node;
        while (true)
        {
            auto next = i->_m_this_left_node;
            delete i;

            if (i == _m_first_node)
                break;

            i = next;
        }
    }
};
