// Backrooms Iris - the game simulation: players, entities, items, sanity, exits.
//
// One GameSim runs the authoritative game. In single player / sandbox it lives in the client;
// in multiplayer it runs inside the host's game and everyone else renders snapshots of it. No rendering, no sockets, no SDL in here.
#pragma once
#include <cstdint>
#include <deque>
#include <string>
#include <unordered_set>
#include <vector>

#include "config.h"
#include "hash.h"
#include "player.h"
#include "world.h"

namespace iris {

enum class EntityType : uint8_t { Bacteria, Hound, Smiler, SkinStealer, Partygoer,
                                  Landlord, Faceling, Mangled, Animation, FallenAngel,
                                  MegMedic, MegScout,  // 1.2: M.E.G. officials (on your side)
                                  Deathmoth, DeathRat, Duller, Crawler, // 1.7: wiki Entities 4, 24, 6 and 17
                                  COUNT };
bool level_has_hostiles(LevelId id); // 1.6.1: the wiki-checked spawn tables put something hostile here
inline bool friendly(EntityType t) { return t == EntityType::MegMedic || t == EntityType::MegScout || t == EntityType::FallenAngel; }
// nothing you carry stops these: no stun, no damage, fire doesn't scare them
inline bool unstoppable(EntityType t) { return t == EntityType::Landlord || t == EntityType::Mangled || t == EntityType::FallenAngel ||
                                               t == EntityType::MegMedic || t == EntityType::MegScout; }
constexpr float SPAWN_SAFE_R = 14.0f;   // 1.2: nothing hostile comes this close to where you arrive
constexpr float OUTPOST_SAFE_R = 8.0f;  // ...or to a M.E.G. outpost
enum class EntState : uint8_t { Wander, Notice, Chase, Search, Stare, Charge, Retreat, Stunned };

const char* entity_name(EntityType t);

struct Entity {
    uint16_t id = 0;
    EntityType type = EntityType::Bacteria;
    EntState state = EntState::Wander;
    Vec2 pos;
    float y = 0;           // 1.4: height (the mall's stairs and upper floor)
    float yaw = 0;
    float state_t = 0;     // time in current state
    float anim = 0;        // walk cycle phase
    float speed = 0;       // current speed (for animation)
    int target = -1;       // player index
    Vec2 goal;             // where it's heading
    Vec2 last_seen;        // last known player position
    std::vector<int> path; // packed cells (cx, cz) to walk through
    float repath_t = 0;
    float attack_cd = 0;
    float stare_t = 0;     // smilers: how long they've been looked at
    float hp = 100;        // sandbox guns can kill things
    Vec2 home;             // M.E.G. officials: their outpost
    float fire_cd = 0;     // M.E.G. scout: rifle cooldown
};
float entity_max_hp(EntityType t);

// Things lying or burning in the world that aren't part of the level itself.
// Item: something to pick up. Flare: burning firesalt. Tape: objective pickup.
// Breaker: objective switch box on a wall (item = which wall side it hangs on, life 1 = switched on).
enum class PropKind : uint8_t { Item, Flare, Tape, Breaker, Glow, Lure, Mark, Key };
struct Prop {
    uint16_t id = 0;
    PropKind kind = PropKind::Item;
    ItemType item = ItemType::None;
    Vec2 pos;
    float life = 0;        // flares: seconds left
    float y = 0, vx = 0, vy = 0, vz = 0; // 1.5: a tossed item in flight
};

// One objective per level. Finishing it gives everyone a perk for the rest of the run.
enum class ObjType : uint8_t { None, Tapes, Breakers, Survive, Keys, COUNT };
struct Objective {
    ObjType type = ObjType::None;
    uint8_t have = 0, need = 0;   // Survive: seconds
    bool done = false;
    Perk reward = Perk::Stamina;
    bool required = false;        // 1.2: the exits stay locked until it's done
    uint8_t level = 0, theme = 0; // 1.5: which level it's on, and which of that level's versions it is
};
std::string objective_text(const Objective& o); // "FIND THE LOST TAPES 1/3"
std::string objective_label(const Objective& o); // 1.6: what one of the things is called ("TAPE", "PUMP")
bool furniture_in_front(const World& w, const PlayerState& p, bool doors, Furn& out, float reach); // 1.3: doors / drawers
constexpr float FLARE_TIME = 40.0f;
constexpr float FLARE_RADIUS = 6.5f;
constexpr float GLOW_TIME = 180.0f, GLOW_RADIUS = 5.0f;  // glow stick
constexpr float LURE_TIME = 20.0f, LURE_RANGE = 26.0f;   // music box

struct SimPlayer {
    bool active = false;
    std::string name;
    PlayerState st;
    InputCmd last_cmd;
    bool have_cmd = false;  // the first command only sets the counters' baseline
    float respawn_t = 0;    // multiplayer: seconds until respawn after dying
    uint8_t perks[PERK_COUNT] = {};  // kept through deaths: they're the run's
    std::string toast;      // short personal message ("PICKED UP CROWBAR")
    uint32_t toast_seq = 0;
};

struct SimEvent {
    uint32_t seq;
    std::string text;
};

class GameSim {
public:
    World world;
    uint32_t epoch = 0;        // bumps on every level change
    float level_time = 0;      // seconds since the level started
    bool multiplayer = false;  // respawn timers instead of a death screen
    Difficulty difficulty = Difficulty::Medium;
    SimPlayer players[IRIS_MAX_PLAYERS];
    std::vector<Entity> ents;
    std::vector<Prop> props;
    std::unordered_set<uint32_t> picked;  // level item ids taken this level
    std::vector<uint32_t> picked_order;   // same, in pick order (for snapshots)
    std::deque<SimEvent> events;          // recent messages for everyone's HUD
    Objective objective;
    uint32_t objectives_done = 0;         // this run
    uint32_t event_seq = 0;
    bool escaped = false;                 // 1.2: someone walked out through TH3 3ND: you won
    float won_t = 0;                      // seconds since (multiplayer: back to the lobby after a while)
    std::unordered_set<int> outposts_up;  // outposts whose officials have been sent out (packed centre cell)
    // 1.3: doors someone has swung away from how they started, jammed doors pried open, furniture
    // already gone through
    std::unordered_set<uint32_t> door_flip, pried, searched;

    // sandbox / dev switches
    bool sandbox = false;
    bool god = false;           // nobody takes damage
    bool auto_spawn = true;     // entities show up on their own
    bool freeze_ents = false;   // entities hold still

    explicit GameSim(uint32_t seed = 1) : rng_(seed ? seed : 1) {}

    // 1.6: level changes go through one state machine, so a door can't fire twice, a locked door can't
    // be walked through from behind, and nothing triggers mid-load.
    //   Normal -> (touch checked) -> Requested -> (host approves at the end of the tick) -> Loading
    //   -> (world built, everyone put at the spawn) -> Resumed (a short grace, no exits) -> Normal
    enum class Transit : uint8_t { Normal, Requested, Loading, Resumed };
    enum class ExitResult : uint8_t { Ok, Locked, WrongSide, TooFar, BadPlayer, BadLevel, Busy, Grace };
    Transit transit = Transit::Normal;
    float transit_t = 0;          // seconds in the current state (Resumed counts the grace)
    uint32_t transitions = 0;     // levels changed this run (tests check there are no doubles)
    ExitResult request_exit(int player, const ExitDoor& door); // a player walked into this door
    ExitResult request_level(LevelId id, int player = -1);     // host / sandbox: go to a level

    void start_level(LevelId id, uint32_t seed);
    void next_level();
    int add_player(const std::string& name);  // -1 when full
    void remove_player(int i);
    void respawn(int i);                      // fresh stats at the level spawn

    // One player input step (1/TICK_RATE seconds): movement + actions.
    void apply_input(int i, const InputCmd& cmd);
    // Everything else: entities, sanity, timers, deaths, exits, spawning.
    void tick(float dt);

    // sandbox tools (single player calls these directly; multiplayer sends them to the host)
    enum SandboxAction : uint8_t { SB_SPAWN_ENTITY, SB_SPAWN_ITEM, SB_GOD, SB_NOCLIP, SB_AUTOSPAWN, SB_FREEZE, SB_CLEAR, SB_HEAL, SB_TO_EXIT, SB_NEXT, SB_COUNT };
    void sandbox_cmd(int player, uint8_t action, uint8_t arg, float yaw);
    // 1.6: the developer sandbox (Settings > Controls > N). Host-authoritative: every command comes in through
    // dev_cmd, is checked (allowed? action and numbers in range?) and applied here; the state goes out to everyone.
    enum DevAction : uint8_t {
        DEV_GOD, DEV_STAMINA, DEV_SANITY, DEV_NOFALL, DEV_SPEED, DEV_JUMP, DEV_FLY, DEV_NOCLIP, DEV_INVISIBLE, DEV_FREEZE_ME, DEV_HEAL,
        DEV_PAUSE, DEV_TIME, DEV_FOG, DEV_GRAVITY, DEV_TELEPORT, DEV_LEVEL, DEV_SEED,
        DEV_ENT_SPAWN, DEV_ENT_CLEAR, DEV_ENT_REMOVE_NEAR, DEV_ENT_FREEZE, DEV_ENT_PASSIVE, DEV_ENT_AGGRO, DEV_ENT_SPEED, DEV_ENT_BRING, DEV_ENT_GOTO, DEV_AUTOSPAWN,
        DEV_GIVE, DEV_DROP_ITEM, DEV_INF_AMMO, DEV_CLEAR_INV, DEV_GIVE_WEAPONS, DEV_GIVE_RARE,
        DEV_PERMIT, DEV_COUNT
    };
    enum class DevResult : uint8_t { Ok, Denied, BadAction, BadArg, BadPlayer };
    // player: who asked; host: it came from the host's own game (full rights); a: an integer argument
    // (type, count, level, player slot...), x / y: numbers (multiplier, seconds, coordinates)
    DevResult dev_cmd(int player, bool host, uint8_t action, int32_t a, float x, float y);
    bool dev_allowed[IRIS_MAX_PLAYERS] = {}; // the host can hand the dev menu to other players
    bool dev_paused = false, dev_passive = false, dev_inf_ammo = false;
    float dev_gravity = 1.0f, dev_fog = 1.0f, dev_ent_speed = 1.0f, dev_aggro = 1.0f;
    uint32_t dev_seed = 0;   // the seed the next DEV_LEVEL / DEV_SEED uses (0: a fresh one)

    // the host starts a run from the lobby (or sends everyone back to it)
    void start_run(LevelId level, Difficulty d, bool sandbox_mode, uint32_t seed);
    Entity& spawn_entity(EntityType t, Vec2 pos, float yaw);
    void spawn_item(ItemType t, Vec2 pos);
    void clear_entities() { ents.clear(); }
    bool nearest_exit(Vec2 from, Vec2& out, ExitDoor* door = nullptr) const;

    // helpers shared with the client (prompts, HUD)
    bool looking_at(const PlayerState& p, Vec2 target, float max_dist, float cos_fov) const;
    float light_at(Vec3 p) const;              // static lights + flares + flashlights pointed at it
    void event(const std::string& text);
    void damage(int i, float amount, DeathCause c);

private:
    Rng rng_;
    uint16_t next_ent_id_ = 1, next_prop_id_ = 1;
    float spawn_t_ = 0;
    LevelId pending_level_ = LevelId::COUNT;

    void setup_objective();
    void spawn_outposts();
    bool use_door(int i, bool quiet);    // open / close the door in front of player i
    bool search_furniture(int i);        // go through the drawer / cabinet / locker in front of player i
    void toss_item(int i, ItemType t);   // 1.5: throw the item in your hand
    void entity_doors(Entity& e);        // things push doors open when they walk into them
    bool keep_out(Entity& e);           // hostile things stay away from the spawn and the outposts
    void meg_talk(int i, Entity& e);
    void update_meg(Entity& e, float dt);
    float exit_msg_t_[IRIS_MAX_PLAYERS] = {};
    void complete_objective();
    bool reachable_cells(std::vector<std::pair<int, int>>& out, int min_depth, int max_depth, std::vector<int>* depths = nullptr, size_t limit = 4000);
    void use_item(int i, ItemType t);
    void try_pickup(int i);
    void swing(int i);
    void attack(int i, ItemType weapon);
    void shoot(int i, ItemType gun);
    void hurt_entity(size_t k, float dmg, int by);
    Vec2 throw_point(const PlayerState& p, float max_d) const;
    void add_prop(PropKind k, Vec2 pos, float life, ItemType item = ItemType::None);
    bool lure_for(const Entity& e, Vec2& out) const;
    void toast(int i, const std::string& s);
    void kill(int i, DeathCause c);
    void lethal_touch(int i, Entity& e, DeathCause c); // kills, except on easy where it badly hurts
    void update_player_stats(int i, float dt);
    void update_entity(Entity& e, float dt);
    void spawn_entities();
    bool find_spawn_cell(Vec2& out, float min_d, float max_d, bool need_dark);
    int closest_player(Vec2 p, float* dist) const;
    void move_entity(Entity& e, Vec2 goal, float speed, float dt);
    bool plan_path(Entity& e, Vec2 goal);
    bool flee_flares(Entity& e, float dt);
};

} // namespace iris
