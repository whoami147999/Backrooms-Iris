#include "collision.h"

namespace iris {
namespace {

struct Box { float x0, z0, x1, z1; };

void push_out(Vec2& p, float r, const Box& b) {
    float cx = clampf(p.x, b.x0, b.x1);
    float cz = clampf(p.z, b.z0, b.z1);
    float dx = p.x - cx, dz = p.z - cz;
    float d2 = dx * dx + dz * dz;
    if (d2 >= r * r) return;
    if (d2 > 1e-10f) {
        float d = std::sqrt(d2);
        float push = r - d;
        p.x += dx / d * push;
        p.z += dz / d * push;
    } else {
        // centre is inside the box: leave through the nearest side
        float l = p.x - b.x0, rr = b.x1 - p.x, t = p.z - b.z0, bb = b.z1 - p.z;
        float m = std::min(std::min(l, rr), std::min(t, bb));
        if (m == l) p.x = b.x0 - r;
        else if (m == rr) p.x = b.x1 + r;
        else if (m == t) p.z = b.z0 - r;
        else p.z = b.z1 + r;
    }
}

} // namespace

// circle vs circle (round columns): push out along the line between the centres
static void push_out_round(Vec2& p, float r, float cx, float cz, float pr) {
    float dx = p.x - cx, dz = p.z - cz, d2 = dx * dx + dz * dz, rr = r + pr;
    if (d2 >= rr * rr) return;
    if (d2 < 1e-10f) { p.x = cx + rr; return; }
    float d = std::sqrt(d2);
    p.x = cx + dx / d * rr;
    p.z = cz + dz / d * rr;
}

void collide_circle(const World& W, Vec2& pos, float r, float floor_y) {
    const float hw = WALL_T * 0.5f, hp = POST_T * 0.5f, hl = W.info().pillar_size * 0.5f;
    // 1.4: round columns collide as circles the size they're drawn (they used to be a smaller square: you
    // sank into their faces and bumped into corners that weren't there). The mall's have a wider foot.
    const float pr = W.pillar_round_r() * (W.id() == LevelId::L33 ? 1.12f : 1.0f);
    for (int pass = 0; pass < 3; pass++) {
        int cx0 = floor_to_int((pos.x - r) / CELL) - 1, cx1 = floor_to_int((pos.x + r) / CELL) + 1;
        int cz0 = floor_to_int((pos.z - r) / CELL) - 1, cz1 = floor_to_int((pos.z + r) / CELL) + 1;
        for (int gx = cx0; gx <= cx1; gx++) {
            for (int gz = cz0; gz <= cz1; gz++) {
                float x = gx * CELL, z = gz * CELL;
                if (W.solid(gx, gz)) push_out(pos, r, {x, z, x + CELL, z + CELL});
                if (W.wall_x(gx, gz)) push_out(pos, r, {x - hw, z, x + hw, z + CELL});
                if (W.wall_z(gx, gz)) push_out(pos, r, {x, z - hw, x + CELL, z + hw});
                if (W.post(gx, gz)) push_out(pos, r, {x - hp, z - hp, x + hp, z + hp});
                else if (W.pillar(gx, gz)) {
                    if (pr > 0) push_out_round(pos, r, x, z, pr);
                    else push_out(pos, r, {x - hl, z - hl, x + hl, z + hl});
                }
                { // guest-room furniture and doorway jambs
                    Furn f[MAX_FURN];
                    int n = W.furniture(gx, gz, f); // (every cell of a room repeats it: harmless)
                    for (int k = 0; k < n; k++)
                        if (f[k].solid && f[k].y1 > floor_y + 0.15f && f[k].y0 < floor_y + 1.9f &&
                            !(floor_y > 0.5f && f[k].kind == FurnKind::DoorLeaf)) // (1.6: only what's at your height; 1.7: no doors upstairs)
                            push_out(pos, r, {f[k].x0, f[k].z0, f[k].x1, f[k].z1});
                }
                if (W.pole(gx, gz)) { // streetlight pole in the middle of the cell
                    float mx = x + CELL * 0.5f, mz = z + CELL * 0.5f;
                    push_out(pos, r, {mx - 0.09f, mz - 0.09f, mx + 0.09f, mz + 0.09f});
                }
            }
        }
        // 1.6: the car park's ramp towers: the round core, the round outer wall (open toward +x on every deck)
        Vec2 tc;
        if (W.decked() && W.park_tower_at(pos.x, pos.z, tc)) {
            const float R0 = World::PARK_R0, R1 = World::PARK_R1, WT = 0.18f, OPEN = 0.45f;
            Vec2 d = pos - tc;
            float rr = d.len();
            if (rr > 1e-4f) {
                Vec2 u = d * (1.0f / rr);
                if (rr < R0 + r) pos = tc + u * (R0 + r);
                float a = std::atan2(d.z, d.x);
                bool in_gap = std::fabs(a) < OPEN - r / R1; // (narrowed by your radius so you don't clip the wall's ends)
                if (!in_gap && std::fabs(rr - (R1 + WT * 0.5f)) < WT * 0.5f + r)
                    pos = tc + u * (rr < R1 + WT * 0.5f ? R1 - r : R1 + WT + r);
            }
        }
    }
}

} // namespace iris
