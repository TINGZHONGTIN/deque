#include "double-ended queue.hpp"
#include <iostream>
using std::cout;
int main ()
{
    deque<int> a;

    a.push_left(1);
    for (int i = 0; i < 10; ++i)
        a.push_left(2);
    for (int i = 0; i < 10; ++i)
        a.push_right(3);

        cout << a.pop_right();
}
