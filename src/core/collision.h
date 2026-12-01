// Backrooms Iris - circle vs world collision (2D: floors are flat).
#pragma once
#include "math.h"
#include "world.h"

namespace iris {

// Pushes a circle out of every wall, post, pillar and solid block it overlaps.
// floor_y (1.6): the floor you're walking on (the mall's walkways): furniture down below doesn't block you up there
void collide_circle(const World& world, Vec2& pos, float radius, float floor_y = 0.0f);

} // namespace iris
