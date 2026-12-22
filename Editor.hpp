#pragma once
#include <Geode/Geode.hpp>
#include <string>
#include "Core.hpp"

namespace deco {
struct Job {
    std::string system, user;
    std::vector<core::Item> items;
    std::vector<core::Obstacle> obstacles;
    core::Rect area;
    size_t limit;
    std::vector<std::string> palette; // manual hex colours, may be empty
};
geode::Result<Job> prepare(std::string const& prompt, std::string const& style, int intensity,
    std::vector<std::string> const& palette);
geode::Result<int> apply(Job const& job, std::string const& modelText);
int undoLast();
int removeAll();
void reset();
}
