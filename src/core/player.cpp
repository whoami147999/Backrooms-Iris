#include "player.h"

#include "collision.h"
#include "config.h"

namespace iris {

const char* death_text(DeathCause c) {
    switch (c) {
        case DeathCause::Bacteria: return "THE BACTERIA CAUGHT YOU";
        case DeathCause::Hound: return "THE HOUNDS GOT YOU";
        case DeathCause::Smiler: return "YOU STARED AT THE SMILE TOO LONG";
        case DeathCause::SkinStealer: return "SOMETHING IS WEARING YOU NOW";
        case DeathCause::Partygoer: return "YOU JOINED THE PARTY =)";
        case DeathCause::Sanity: return "YOU LOST YOUR MIND";
        case DeathCause::MemoryJuice: return "YOU NEVER WOKE UP";
        case DeathCause::Landlord: return "THE LANDLORD DOESN'T TAKE TRESPASSERS";
        case DeathCause::Faceling: return "THEY TOOK EVERYTHING. THEN YOU";
        case DeathCause::Mangled: return "SOMETHING VERY BIG STEPPED ON YOU";
        case DeathCause::Animation: return "YOU BECAME PART OF THE CARTOON";
        case DeathCause::Heat: return "HEATSTROKE, IN THE SNOW";
        case DeathCause::Cold: return "YOU FROZE IN FROIDETOWN";
        case DeathCause::Toxic: return "THE SEA ATE THROUGH YOU";
        case DeathCause::Deathmoth: return "THE SWARM TOOK YOU APART";
        case DeathCause::DeathRat: return "THE RATS WERE NOT HARMLESS";
        case DeathCause::Duller: return "AN ARM CAME THROUGH THE WALL";
        case DeathCause::Crawler: return "STAGE FIVE";
        default: return "YOU DIED";
    }
}

const PerkInfo& perk_info(Perk p) {
    static const PerkInfo P[PERK_COUNT] = {
        {"BIG LUNGS", "+25% STAMINA"},
        {"SECOND WIND", "+35% STAMINA RECOVERY"},
        {"STEADY NERVES", "-20% SANITY LOSS"},
        {"THICK SKIN", "-15% DAMAGE TAKEN"},
        {"LIGHT FEET", "-20% NOISE"},
        {"SPARE CELLS", "+40% FLASHLIGHT BATTERY"},
    };
    return P[(int)p < PERK_COUNT ? (int)p : 0];
}

float PlayerState::eye_height() const { return lerpf(EYE_STAND, EYE_CROUCH, crouch); }

static float raw_noise(float speed, float crouch) {
    if (speed < 0.3f) return 0.5f;
    if (crouch > 0.5f) return 2.0f;
    if (speed > WALK_SPEED * 1.2f) return 17.0f;
    return 7.0f;
}

float PlayerState::noise() const {
    if (!alive || silent > 0) return 0;
    return raw_noise(speed, crouch) * (lucky > 0 ? 0.3f : 1.0f) * std::pow(0.8f, (float)perk(Perk::Quiet)); // lucky o' milk: nobody notices you
}

void player_tick(PlayerState& p, const InputCmd& cmd, const World& world, float dt) {
    p.yaw = cmd.yaw;
    p.pitch = clampf(cmd.pitch, -1.45f, 1.45f);
    if (!p.alive) { p.vel = {0, 0}; p.speed = 0; return; }

    bool crouching = (cmd.buttons & BTN_CROUCH) != 0;
    p.crouch = approach(p.crouch, crouching ? 1.0f : 0.0f, dt * 5.0f);

    float mx = clampf(cmd.move_x, -1, 1), mz = clampf(cmd.move_z, -1, 1);
    if (p.devf(PlayerState::DF_FROZEN)) { mx = mz = 0; } // 1.6 dev: frozen in place
    float mag = std::sqrt(mx * mx + mz * mz);
    if (mag > 1) { mx /= mag; mz /= mag; mag = 1; }

    bool juiced = p.juice >= 0;           // memory juice: you're fast, you don't get tired... for now
    bool boosted = p.boost > 0 || juiced;
    bool wants_sprint = (cmd.buttons & BTN_SPRINT) && !crouching && mz > 0.3f && mag > 0.5f;
    if (p.exhausted && p.stamina > 0.35f) p.exhausted = false;
    bool sprinting = wants_sprint && !p.exhausted;

    float speed = crouching ? CROUCH_SPEED : (sprinting ? SPRINT_SPEED : WALK_SPEED);
    if (boosted) speed *= juiced ? 1.65f : BOOST_MULT;
    speed *= clampf(p.speed_mult, 0.1f, 5.0f); // 1.6 dev: speed
    if (p.slow > 0) speed *= 0.72f;
    if (world.water(floor_to_int(p.pos.x / CELL), floor_to_int(p.pos.z / CELL))) speed *= 0.62f; // wading through the sea
    if (world.terrain()) {
        float wy = world.water_y(p.pos.x, p.pos.z);
        if (wy > -1e8f) speed *= 1.0f - 0.45f * clampf((wy - p.pos.y) / 1.2f, 0, 1); // wading, then swimming
    }
    Vec2 fwd = yaw_forward(p.yaw), right = yaw_right(p.yaw);
    Vec2 target = (fwd * mz + right * mx) * speed;

    // snappy but not instant: accelerate fast, decelerate a little faster (on the moon: floaty)
    float accel = (mag > 0.01f ? 14.0f : 18.0f) * dt * 1.0f;
    p.vel.x = approach(p.vel.x, target.x, accel * std::max(speed, 2.0f));
    p.vel.z = approach(p.vel.z, target.z, accel * std::max(speed, 2.0f));

    Vec2 before{p.pos.x, p.pos.z};
    Vec2 pos = before + p.vel * dt;
    if (!p.noclip) collide_circle(world, pos, PLAYER_RADIUS, world.multi_floor() ? world.furn_floor(p.pos.y - p.jump) : 0.0f); // (1.6: the floor you're on)
    float floor_h = 0;
    if (world.multi_floor() && !p.noclip) { // 1.4: stairs, walkways, railings (by where your feet would land)
        if (!multi_floor_move(world, before, pos, p.pos.y - p.jump, PLAYER_RADIUS, floor_h)) pos = before;
    }
    // 1.6 dev: flying. JUMP goes up, CROUCH goes down, no gravity
    if (p.devf(PlayerState::DF_FLY)) {
        float top = world.info().outdoor ? 40.0f : std::max(0.0f, world.ceiling_at(pos.x, pos.z) - p.eye_height() - 0.15f);
        if (p.noclip) top = 60.0f;
        float vy = ((cmd.buttons & BTN_JUMP) ? 1.0f : 0.0f) - (crouching ? 1.0f : 0.0f);
        p.vy = 0;
        p.jump = clampf(p.jump + vy * 4.0f * clampf(p.speed_mult, 0.3f, 5.0f) * dt, 0.0f, top);
        p.crouch = 0; // (crouch is "down" here)
    } else
    // 1.5: jumping. A hop of about half a metre (floaty on the moon); not while crouched or in deep water.
    {
        const float g = 14.0f * clampf(p.grav_mult, 0.05f, 4.0f);
        bool grounded = p.jump <= 1e-4f && p.vy <= 0;
        if (grounded && (cmd.buttons & BTN_JUMP) && p.crouch < 0.4f && !p.noclip)
            p.vy = 4.4f * clampf(p.jump_mult, 0.1f, 5.0f);
        if (p.jump > 0 || p.vy > 0) {
            p.vy -= g * dt;
            p.jump += p.vy * dt;
            if (!world.info().outdoor && p.eye_height() + p.jump + 0.12f > world.ceiling_at(pos.x, pos.z)) { // (bump your head)
                p.jump = std::max(0.0f, world.ceiling_at(pos.x, pos.z) - p.eye_height() - 0.12f);
                if (p.vy > 0) p.vy = 0;
            }
            if (p.jump <= 0) { p.jump = 0; p.vy = 0; }
        }
    }
    // 1.5: low ceilings (the attic's sloping roof, cave roofs): you duck under them instead of putting your
    // head through. Somewhere too low even crouched, you can't go.
    if (!world.info().outdoor && !p.noclip) {
        auto room = [&](Vec2 q) {
            float c = world.ceiling_at(q.x, q.z);
            const float R = PLAYER_RADIUS * 0.8f;
            c = std::min(c, std::min(world.ceiling_at(q.x + R, q.z), world.ceiling_at(q.x - R, q.z)));
            return std::min(c, std::min(world.ceiling_at(q.x, q.z + R), world.ceiling_at(q.x, q.z - R)));
        };
        if (room(pos) < EYE_CROUCH + 0.3f) pos = before;
        float c = room(pos);
        float need = clampf((EYE_STAND + 0.2f - c) / (EYE_STAND - EYE_CROUCH), 0.0f, 1.0f); // eye 20 cm under the ceiling
        if (p.crouch < need) p.crouch = need;
    }
    p.pos.x = pos.x;
    p.pos.z = pos.z;
    if (world.multi_floor()) {
        p.pos.y = p.noclip ? p.pos.y : floor_h + p.jump;
    } else if (world.terrain()) { // pools and hills: follow the ground (a little smoothing on the way down)
        float gy = world.floor_y(pos.x, pos.z);
        float feet = p.pos.y - p.jump; // (follow the ground, then add the jump on top)
        feet = gy > feet ? gy : approach(feet, gy, dt * 6.0f);
        p.pos.y = feet + p.jump;
    } else {
        p.pos.y = p.jump;
    }

    float moved = (pos - before).len();
    p.speed = moved / dt;
    // stamina, by how you actually moved (1.6: running into a wall used to drain it while you stood still)
    bool running = sprinting && p.speed > WALK_SPEED * 0.8f;
    bool blocked = sprinting && !running && std::sqrt(p.vel.x * p.vel.x + p.vel.z * p.vel.z) > WALK_SPEED * 0.8f;
    if (p.devf(PlayerState::DF_STAMINA)) { p.stamina = 1; p.exhausted = false; } // 1.6 dev
    else if (running && !boosted) {
        p.stamina -= STAMINA_DRAIN * dt / (1.0f + 0.25f * p.perk(Perk::Stamina));
        if (p.stamina <= 0) { p.stamina = 0; p.exhausted = true; }
    } else if (!sprinting || blocked) {
        p.stamina = std::min(1.0f, p.stamina + STAMINA_REGEN * dt * (mag < 0.1f || blocked ? 1.6f : 1.0f) * (1.0f + 0.35f * p.perk(Perk::Lungs)));
    }
    // bleed velocity that went into walls so you don't "stick"
    p.vel.x = (pos.x - before.x) / dt * 0.5f + p.vel.x * 0.5f;
    p.vel.z = (pos.z - before.z) / dt * 0.5f + p.vel.z * 0.5f;
    p.bob += moved * (sprinting ? 2.6f : 3.2f);
    if (p.bob > 2 * PI * 64) p.bob -= 2 * PI * 64;
}

// 1.4: moving on a level with more than one floor. Tries the full move, then sliding along x or z.
// Every point round the edge of the body has to be somewhere you could stand (no stepping off a walkway,
// through a railing or into the side of the stairs). Returns false if you can't move at all.
bool multi_floor_move(const World& w, Vec2 from, Vec2& to, float y, float r, float& h) {
    float hf;
    const float G = World::MALL_G;
    if (!w.surface(from.x, from.z, y, hf)) { // already somewhere you couldn't stand (spawned there): let them out
        float best = 0;
        auto take = [&](float c) { if (std::fabs(c - y) < std::fabs(best - y)) best = c; };
        if (w.mall_deck(to.x, to.z, 1)) take(G);
        if (w.mall_deck(to.x, to.z, 2)) take(2 * G);
        float s = w.mall_stair(to.x, to.z);
        if (s >= 0) take(s);
        h = best;
        return true;
    }
    auto ok = [&](Vec2 q, float& hh) {
        if (!w.surface(q.x, q.z, y, hh)) return false;
        const float R = r * 0.9f, DX[4] = {R, -R, 0, 0}, DZ[4] = {0, 0, R, -R};
        const float cs = w.mall_stair(q.x, q.z), cb = w.mall_stair_base(q.x, q.z);
        const bool on_c = cs >= 0 && std::fabs(hh - cs) < 1e-4f; // standing on a flight (not walking under the upper one)
        for (int k = 0; k < 4; k++) {
            float t;
            Vec2 pq{q.x + DX[k], q.z + DZ[k]};
            if (!w.surface(pq.x, pq.z, y, t)) return false;
            // 1.5: the stairs' sides are handrails all the way up: you get on at the foot and off at the top.
            // (Before, you could step on from the side at the bottom, climb hugging the edge and end up stuck.)
            // 1.6: two flights now; each one's foot and top are measured from where it starts.
            float ss = w.mall_stair(pq.x, pq.z), sb = w.mall_stair_base(pq.x, pq.z);
            bool on_s = ss >= 0 && std::fabs(t - ss) < 1e-4f;
            if (on_s && !on_c && ss - sb > 0.25f && !(ss > sb + G - 0.6f && w.mall_deck(q.x, q.z, sb > 0 ? 2 : 1))) return false; // into the side (not off the top)
            if (on_c && !on_s && cs - cb > 0.25f && !(cs > cb + G - 0.6f && w.mall_deck(pq.x, pq.z, cb > 0 ? 2 : 1))) return false; // out through the side
        }
        return true;
    };
    if (ok(to, h)) return true;
    Vec2 a{to.x, from.z}, b{from.x, to.z};
    if (ok(a, h)) { to = a; return true; }
    if (ok(b, h)) { to = b; return true; }
    to = from;
    if (!w.surface(from.x, from.z, y, h)) h = y; // (stuck somewhere odd: stay put)
    return false;
}

} // namespace iris
