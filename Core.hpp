// Pure C++ (no Geode): placement expansion and safety validation. Unit-tested.
#pragma once
#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

namespace core {
struct Rect {
    float x, y, w, h; // bottom-left + size
    bool hits(Rect const& o) const {
        return x < o.x + o.w && o.x < x + w && y < o.y + o.h && o.y < y + h;
    }
};
enum class Kind { Solid, Critical }; // Critical: hazards, orbs, pads, portals, triggers
struct Obstacle { Rect r; Kind kind; };
struct Item { int id; float w, h; bool surface; }; // surface: may sit on top of blocks
struct Op {
    int id = 0;
    float x = 0, y = 0, rot = 0, scale = 1, dx = 0, dy = 0;
    int nx = 1, ny = 1, color = 0, layer = -1, z = 0;
    bool flipX = false, flipY = false;
};

inline Rect footprint(Item const& it, Op const& o) {
    float w = it.w * o.scale, h = it.h * o.scale;
    float a = o.rot * 3.14159265f / 180.f;
    float rw = std::abs(w * std::cos(a)) + std::abs(h * std::sin(a));
    float rh = std::abs(w * std::sin(a)) + std::abs(h * std::cos(a));
    return { o.x - rw / 2, o.y - rh / 2, rw, rh };
}

// layer: -3..-1 far background, 1..3 background, 5..9 foreground (odd values)
inline bool safe(Rect const& r, Item const& it, int layer, std::vector<Obstacle> const& obs) {
    for (auto const& o : obs) {
        if (o.kind == Kind::Critical) {
            Rect pad{ o.r.x - 6, o.r.y - 6, o.r.w + 12, o.r.h + 12 };
            if (r.hits(pad)) return false;
        }
        else if (layer > 3 && !it.surface && r.hits(o.r)) return false;
    }
    return true;
}

inline std::vector<Op> validate(std::vector<Op> const& ops, std::vector<Item> const& catalog,
    std::vector<Obstacle> const& obs, Rect area, size_t limit) {
    std::vector<Op> out;
    std::set<long long> seen;
    size_t budget = 100000; // hard stop against absurd repeat counts
    for (auto op : ops) {
        auto it = std::find_if(catalog.begin(), catalog.end(), [&](Item const& i) { return i.id == op.id; });
        if (it == catalog.end()) continue;
        float nums[] = { op.x, op.y, op.rot, op.scale, op.dx, op.dy };
        if (!std::all_of(std::begin(nums), std::end(nums), [](float v) { return std::isfinite(v); })) continue;
        op.scale = std::clamp(op.scale, 0.25f, 4.f);
        op.color = std::clamp(op.color, 0, 2);
        op.layer = std::clamp(op.layer, -3, 9);
        if (op.layer % 2 == 0) op.layer -= 1;
        if (op.layer < -3) op.layer = -3;
        op.z = std::clamp(op.z, -100, 100);
        int nx = std::clamp(op.nx, 1, 500), ny = std::clamp(op.ny, 1, 50);
        for (int i = 0; i < nx; ++i) for (int j = 0; j < ny; ++j) {
            if (out.size() >= limit || budget == 0) return out;
            --budget;
            Op c = op;
            c.x += i * op.dx; c.y += j * op.dy; c.nx = c.ny = 1;
            if (c.x < area.x || c.x > area.x + area.w || c.y < area.y || c.y > area.y + area.h) continue;
            if (!safe(footprint(*it, c), *it, c.layer, obs)) continue;
            long long key = ((long long)std::llround(c.x) * 1000003LL + std::llround(c.y)) * 20011LL + c.id * 16 + c.layer + 3;
            if (seen.insert(key).second) out.push_back(c);
        }
    }
    return out;
}
}
