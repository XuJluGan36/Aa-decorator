#include "../src/Core.hpp"
#include <cassert>
#include <cstdio>
using namespace core;
int main() {
    std::vector<Item> cat{ {10, 30, 30, false}, {11, 30, 4, true} };
    std::vector<Obstacle> obs{ {{0, 90, 30, 30}, Kind::Solid}, {{90, 90, 30, 30}, Kind::Critical} };
    Rect area{ -100, 0, 1000, 500 };
    auto op = [](int id, float x, float y, int layer) { Op o; o.id = id; o.x = x; o.y = y; o.layer = layer; return o; };
    assert(validate({ op(999, 200, 200, 1) }, cat, obs, area, 9).empty());   // unknown ID
    assert(validate({ op(10, 105, 105, -3) }, cat, obs, area, 9).empty());   // hazard: never
    assert(validate({ op(10, 15, 105, 5) }, cat, obs, area, 9).empty());     // foreground over block
    assert(validate({ op(10, 15, 105, 1) }, cat, obs, area, 9).size() == 1); // behind block
    assert(validate({ op(11, 15, 118, 5) }, cat, obs, area, 9).size() == 1); // outline on block
    Op r = op(10, 200, 300, 1); r.nx = 100000; r.dx = 30;
    assert(validate({ r }, cat, obs, area, 5).size() == 5);                  // object limit
    assert(validate({ r, r }, cat, obs, area, 999).size() == 24);            // area + dedupe
    Op n = op(10, NAN, 1, 1);
    assert(validate({ n }, cat, obs, area, 9).empty());
    std::puts("core tests passed");
}
