#include <structured_layout/array.hpp>

struct point {
    int x, y;
};

static_assert(urd::member_index(&point::y) == 1);

int main() {}
