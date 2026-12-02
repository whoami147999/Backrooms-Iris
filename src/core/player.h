// Backrooms Iris - player movement. Pure simulation: (state, input, dt) -> state.
// The same function runs on the client (prediction) and on the server (authority).
#pragma once
#include <cstdint>

#include "math.h"
#include "world.h"

namespace iris {

enum InputButtons : uint8_t { BTN_SPRINT = 1, BTN_CROUCH = 2, BTN_FIRE = 4 /* held: automatic weapons */, BTN_JUMP = 8 /* 1.5 */ };

// One tick of player intent. This is exactly what goes over the network.
struct InputCmd {
    float move_x = 0;  // strafe, -1..1 (right positive)
    float move_z = 0;  // forward, -1..1 (forward positive)
    float yaw = 0;     // radians
    float pitch = 0;   // radians
    uint8_t buttons = 0;
    // Action counters: the client bumps one per press and the sim acts on every change.
    // Counters (not edges) survive packet loss: any later packet still carries the bump.
    uint8_t pickup_ctr = 0;
    uint8_t use_ctr = 0;
    uint8_t use_item = 0;   // ItemType to use when use_ctr changes
    uint8_t light_ctr = 0;  // flashlight toggle
    uint8_t attack_ctr = 0; // crowbar swing / gun shot
    uint8_t attack_item = 0; // ItemType of the weapon in hand (crowbar or gun)
    uint8_t held = 0;       // 1.3: the item in your hand (what the others see you holding)
    uint8_t emote_ctr = 0;  // 1.3: wave / point / sit / dance
    uint8_t emote = 0;
    uint8_t drop_ctr = 0;   // 1.5: toss the item in your hand
    uint8_t drop_item = 0;
};

// Rewards for objectives: they last the whole run (and stack up to PERK_MAX).
enum class Perk : uint8_t { Stamina, Lungs, Nerves, Tough, Quiet, Battery, COUNT };
constexpr int PERK_COUNT = (int)Perk::COUNT;
constexpr int PERK_MAX = 3;
struct PerkInfo { const char* name; const char* text; };
const PerkInfo& perk_info(Perk p);

enum class DeathCause : uint8_t { None, Bacteria, Hound, Smiler, SkinStealer, Partygoer, Sanity, MemoryJuice,
                                  Landlord, Faceling, Mangled, Animation, Heat, Cold, Toxic,
                                  Deathmoth, DeathRat, Duller, Crawler, LAST = Crawler };
const char* death_text(DeathCause c);

struct PlayerState {
    Vec3 pos;          // feet
    Vec2 vel;
    float yaw = 0, pitch = 0;
    float crouch = 0;  // 0 standing .. 1 crouched
    float jump = 0, vy = 0; // 1.5: height off the ground in a jump, and upward speed
    // 1.6: one tick per shot / swing / dry click, with what made it. The sound (yours and everyone else's)
    // plays off this counter, not off guessing from the cooldown timer (which missed fast shots)
    uint8_t shots = 0, shot_item = 0;
    bool shot_dry = false;
    float stamina = 1; // 0..1
    bool exhausted = false;
    float bob = 0;     // head-bob phase (radians), advances with distance walked
    float speed = 0;   // current horizontal speed

    // survival
    float health = 100;
    float sanity = 100;
    float boost = 0;       // energy drink seconds left
    float slow = 0;        // cashew water seconds left
    float lucky = 0;       // lucky o' milk seconds left
    float juice = -1;      // seconds since drinking memory juice (-1 = sober)
    float hurt = 99;       // seconds since last damage (regen + red flash)
    float swing = 99;      // seconds since the last crowbar swing
    float battery = 1;     // flashlight charge 0..1
    float regen = 0;       // moth jelly seconds left
    float silent = 0;      // liquid silence seconds left
    float flash = 99;      // seconds since you set off a flash bulb (screen flash)
    float painkill = 0;    // painkillers seconds left
    bool nv_on = false;    // night vision goggles
    bool light_on = false; // flashlight
    bool noclip = false;   // sandbox: walk through walls
    // 1.6: the developer sandbox, per player (set by the host's sim, sent to everyone so prediction agrees)
    enum DevFlag : uint8_t { DF_GOD = 1, DF_STAMINA = 2, DF_SANITY = 4, DF_NOFALL = 8, DF_FLY = 16, DF_INVISIBLE = 32, DF_FROZEN = 64 };
    uint8_t dev = 0;
    float speed_mult = 1.0f, jump_mult = 1.0f, grav_mult = 1.0f;
    bool devf(uint8_t f) const { return (dev & f) != 0; }
    uint8_t inv[ITEM_COUNT] = {};
    uint8_t perks[PERK_COUNT] = {};
    bool alive = true;
    DeathCause cause = DeathCause::None;
    uint8_t held = 0;      // 1.3: what's in your hand (others draw it)
    uint8_t emote = 0;     // 1.3: 0 none, 1 wave, 2 point, 3 sit, 4 dance
    float emote_t = 99;    // seconds since it started
    float use_t = 99;      // seconds since you last used / drank / threw something (others see it)

    float eye_height() const;
    float noise() const;   // how far away hounds can hear you, metres
    bool has(ItemType t) const { return inv[(int)t] > 0; }
    int perk(Perk p) const { return perks[(int)p]; }
};

void player_tick(PlayerState& p, const InputCmd& cmd, const World& world, float dt);

bool multi_floor_move(const World& w, Vec2 from, Vec2& to, float y, float r, float& h); // 1.4: stairs and walkways

} // namespace iris
