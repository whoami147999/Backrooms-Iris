// Backrooms Iris - the levels.
//
// A level is never stored. Every query is a pure function of (level, seed, grid position),
// so chunks generate in any order (on any thread), there are no seams, and the server answers
// "is there a wall here?" without building a mesh. Same seed + level = same world everywhere.
//
// Grid: cell (cx, cz) covers x in [cx*CELL, (cx+1)*CELL], z in [cz*CELL, (cz+1)*CELL].
// Thin walls live on cell edges, posts/pillars on grid points, solid blocks fill a cell.
#pragma once
#include <cstdint>
#include <unordered_set>
#include <unordered_map>
#include <mutex>

#include "config.h"
#include "math.h"

namespace iris {

enum class LevelId : uint8_t {
    L0, L1, L2, L3, L4, L5, L6, L7, L8, L9, L10, L11, L13, L19,
    L20,                                      // 1.6: The Warehouse
    L21, L22, L24, L33, L36, L37, L51,
    L52,                                      // 1.6: School Halls
    L70, L94, L188,
    L290,                                     // 1.6: Multiplex
    LFun,
    LRun,                                     // Level ! - Run For Your Life
    // TH3 SH4DY GR3Y: the wiki's layers 0Zero .. 4Four, then L0ST H0P3, 2 F4R and TH3 3ND
    TSG0, TSG1, TSG2, TSG3, TSG4, TSGHope, TSGFar, TSGEnd,
    TheEnd,                                   // 1.3: THE END - the last level. Its door is the way out
    Hub,                                      // 1.2: the M.E.G. base - the multiplayer lobby
    COUNT
};
enum class LightState : uint8_t { None, On, Dead, Flicker };

enum class Difficulty : uint8_t { Easy, Medium, Hard, Nightmare, COUNT };
struct DiffInfo {
    const char* name;
    float ent_count;     // entity population multiplier
    float ent_speed;     // entity movement speed multiplier
    float damage;        // damage taken multiplier
    float sanity;        // sanity drain multiplier
    float items;         // item spawn rate multiplier
    float exits;         // chance that a 12x12 region has an exit door in it
    float grace;         // seconds on a new level before anything spawns
    float regen;         // health regeneration multiplier
    float battery;       // flashlight drain multiplier
    float hearing;       // how far entities hear and see you
    const char* blurb;
};
const DiffInfo& diff_info(Difficulty d);
bool difficulty_from_name(const char* s, Difficulty& out); // "easy", "nightmare", "2"

enum class ItemType : uint8_t {
    None,
    AlmondWater, EnergyDrink, MemoryJuice,            // drinks
    RoyalRation, LiquidPain, CashewWater, LuckyMilk,  // more from the wiki
    Firesalt,                                         // thrown: burns as a flare
    Flashlight, Crowbar,                              // tools / weapons (you carry one)
    SuperAlmond, MothJelly, LiquidSilence, MedKit,    // 0.5: more drinks and medicine
    FlashBulb, GlowStick, MusicBox,                   // thrown / dropped
    RabbitFoot,                                       // cheats death once (stacks)
    Compass, Radio,                                   // tools: point to the exit / pick up entities
    Batteries, NightVision, Chalk, Painkillers,       // 0.6
    Pistol, Shotgun, Rifle,                           // guns (the shotgun turns up, rarely; the rest are sandbox only)
    Shells,                                           // 1.2: shotgun ammo (a box of two)
    COUNT
};
constexpr int ITEM_COUNT = (int)ItemType::COUNT;

struct ItemInfo {
    const char* name;
    bool tool;           // flashlight / crowbar: you own it or you don't
    const char* blurb;   // one line for the HUD and the sandbox menu
    bool sandbox_only = false; // guns: never found lying around
};
inline bool is_gun(ItemType t) { return t == ItemType::Pistol || t == ItemType::Shotgun || t == ItemType::Rifle; }
inline bool is_weapon(ItemType t) { return t == ItemType::Crowbar || is_gun(t); }
const ItemInfo& item_info(ItemType t);

struct LevelInfo {
    const char* code;      // "LEVEL 0"
    const char* name;      // "THE LOBBY"
    const char* number;    // "0", "37", "FUN"
    float ceil_h;          // floor to ceiling (indoor levels)
    float wall_h;          // height of thin walls (cubicles are lower than the ceiling)
    bool outdoor;          // no ceiling, sky instead
    bool dark;             // no ambient light: you see by your own little light radius
    float fog[3];
    float fog_density;     // exp2 fog on PC
    float fog_density_vita;
    float ambient[3];      // baked ambient light colour
    float light_color[3];
    float light_power;
    float light_radius;
    float light_y;         // height of the light sources
    float pillar_size;
    float sanity_drain;    // per second; negative = this level calms you down
    float item_rate;       // chance per open cell of an item
    LevelId next;          // where the exit door takes you
};

// How a level's exits look. Doors are set into walls; the others stand free in a cell
// (ExitDoor::side is -1 and pos is the middle of the cell): walk onto them.
enum class ExitStyle : uint8_t { Door, Hole, Clock, Angel, LoneDoor };

// An exit door, set into a wall (or the face of a solid block) on one side of a cell.
struct ExitDoor {
    int cx = 0, cz = 0;
    int side = 0;        // 0 west (-x), 1 east (+x), 2 north (-z), 3 south (+z) edge of the cell
    Vec2 pos;            // centre of the door, on the wall surface, floor level
    Vec2 normal;         // points out of the wall, into the cell
};

// Furniture and doorway pieces inside a room (Level 5 guest rooms). Boxes are axis aligned,
// in world metres. `solid` pieces collide.
enum class FurnKind : uint8_t {
    WallPiece, Lintel, DoorLeaf, Bed, Headboard, Nightstand, Lamp, Dresser, Wardrobe, Painting, Rug,
    // props scattered through every level
    Chair, Table, RoundTable, Cabinet, Boxes, Barrel, Cone, Bench, Plant, Shelf, Bin, Locker, Pallet, Rubble,
    Tree, Mattress, Lantern, Counter, Car, Mailbox, FireBarrel,
    Couch, Tv, Fridge, Scarecrow,
    Clock, Fountain, Boat, Siren, Igloo, Stove, Sink, Radio, Bookcase, Snowman, Bush, Table2,
    // 1.2
    Lounger, Float, Slide, LifeguardChair, Palm, Ladder,              // the poolrooms
    Tent, Sandbags, Crate, Banner, Radio2, Floodlight, Cot,           // M.E.G. outposts
    Window, Desk, Escalator, Shutter, Planter, KioskSign, Rack,       // hotel / city / mall
    // 1.3
    DoorFrame, Elevator, Toilet, Bathtub, Mirror, Reception, Mailboxes, Sofa,   // buildings
    Boulder, Lander, Antenna, Flag,                                             // the moon
    Pine, Fence, WaterTower, PowerPole,                                         // outdoors
    SpiralStair, Bookshelf, SignBoard, Note,                                    // poolrooms, THE END, lore
    Cottage, GlassLift, Arch,                                                   // Motion's hills, the mall's lift, poolroom niches
    HayBale, Tractor,                                                           // 1.5: Level 10's farmyard
    Rowboat,                                                                    // 1.5: adrift on the clock sea
    Payphone, Arcade, Gumball, MallMap, PhotoBooth, NeonSign,                   // 1.6: the mall, as it was in 1989
    Forklift, Chalkboard, WaterFountain, CinemaSeat, Screen, Popcorn,          // 1.6: the warehouse, the school, the multiplex
    Collider,                                                                   // 1.8: blocks you, draws nothing (Blender tiles' COL boxes)
};
struct Furn {
    FurnKind kind;
    float x0, z0, x1, z1, y0, y1;
    bool solid;
    Vec2 face;           // which way the piece faces (into the room): drawers, paintings
    // 1.3 doors (DoorLeaf): the hinge, the width, and which way the leaf points shut / open
    Vec2 hinge;
    Vec2 shut_dir, open_dir;
    float width = 0;
};
// 1.3: a building you can walk into (Level 11, 4Four, Froidetown's towers): its footprint, what
// it is, its front door
struct Bldg {
    int x0 = 0, z0 = 0, w = 0, d = 0;  // corner cell and size in cells
    int kind = 0;                      // 0 shop, 1 flat, 2 office, 3 diner, 4 tower lobby
    int door_side = 0;                 // 0 west, 1 east, 2 north, 3 south
    int dcx = 0, dcz = 0;              // the cell the front door opens into
};
constexpr int MAX_FURN = 40;

const LevelInfo& level_info(LevelId id);
int note_count();
const char* note_text(int n);                // lines separated by '|'
const char* level_label(LevelId id);         // "LEVEL 9 - THE SUBURBS"
bool level_from_number(const char* s, LevelId& out); // "9", "37", "fun"

class World {
public:
    World(LevelId id = LevelId::L0, uint32_t seed = 1, Difficulty d = Difficulty::Medium) : id_(id), seed_(seed), diff_(d) {}
    LevelId id() const { return id_; }
    uint32_t seed() const { return seed_; }
    Difficulty difficulty() const { return diff_; }
    const DiffInfo& diff() const { return diff_info(diff_); }
    const LevelInfo& info() const { return level_info(id_); }

    bool solid(int cx, int cz) const;        // cell completely filled (rock, building, room, crates, desk)
    float block_h(int cx, int cz) const;     // height of a solid cell's block
    bool wall_x(int gx, int cz) const;       // thin wall on line x = gx*CELL, z in [cz, cz+1] cells
    bool wall_z(int cx, int gz) const;       // thin wall on line z = gz*CELL, x in [cx, cx+1] cells
    bool post(int gx, int gz) const;         // corner post where thin walls meet
    bool pillar(int gx, int gz) const;       // free-standing pillar on a grid point
    bool pole(int cx, int cz) const;         // streetlight pole in the middle of this cell
    LightState light(int cx, int cz) const;  // light source in this cell
    int floor_mat(int cx, int cz) const;     // 0 main floor, 1 and 2 = alternates
    uint32_t tint(int cx, int cz) const;     // per-block colour variation (0xRRGGBB)
    bool balloon(int cx, int cz) const;      // Level Fun decorations
    bool pipe_run(int cx, int cz, bool& along_x) const; // Level 2: pipes along this corridor cell
    // Furniture of the room this cell belongs to (every cell of a room returns the whole room).
    // `owner` is true for the one cell that should draw it.
    int furniture(int cx, int cz, Furn* out, bool* owner = nullptr) const;
    bool guest_room(int cx, int cz) const;   // inside an enterable room (hotel, apartment, mansion or house)
    bool hotel() const { return id_ == LevelId::L5 || id_ == LevelId::TSG1 || id_ == LevelId::L13; } // levels with rooms off the corridors
    bool court() const { return id_ == LevelId::L188; }   // 1.2: the hotel ring around the courtyards
    bool city() const { return id_ == LevelId::L11 || id_ == LevelId::TSG4 || id_ == LevelId::L70; } // buildings you can walk into
    bool houses() const { return id_ == LevelId::L9 || id_ == LevelId::L70 || id_ == LevelId::L94; } // enterable, furnished houses
    bool house(int cx, int cz) const;        // inside a house: indoors on an outdoor level (ceiling, warm)
    float house_h() const { return 2.9f; }   // house walls; the roof sits on top
    int house_lot(int cx, int cz, int& lx, int& lz, int& bx, int& bz) const; // 0 none, 1 house, 2 locked house (lx, lz: which of its 2x2 cells)
    bool town(int cx, int cz) const;         // Level 94: inside a town (not the hills)
    bool city4_building(int cx, int cz) const; // 4Four: a building stands on (or floats over) this cell
    bool crop(int cx, int cz) const;         // Level 10: wheat stands in this cell
    bool camp(int cx, int cz, int& ccx, int& ccz) const; // a wanderers' camp around (ccx, ccz) covers this cell
    bool water(int cx, int cz) const;        // wading: slow (the sea, the river, the clock ocean)
    bool toxic(int cx, int cz) const { return id_ == LevelId::TSG3 && water(cx, cz); } // 3Three: mercury and gasoline
    bool ice(int cx, int cz) const;          // Level 70: the frozen river
    bool greyscale() const { return id_ >= LevelId::TSG0 && id_ <= LevelId::TSGEnd; }
    // day and night: 0Zero switches instantly (only the shack's clock warns you), Froidetown and
    // Motion fade. darkness() is 0 at noon .. 1 at night; night() is the sim's view of it.
    float darkness(float level_time) const;
    bool night(float level_time) const { return darkness(level_time) > 0.5f; }
    ExitStyle exit_style() const;
    bool hill(int cx, int cz) const;         // Level 94: this solid cell is a grassy hill (drawn round)
    bool glitch(int cx, int cz, float& lift, float& tilt) const; // 4Four: a floating / leaning building
    bool floating_block(int cx, int cz, float& lift) const;     // 4Four: an open cell with a building hanging over it

    // 1.2: ground height (round pools you can walk into, Motion's big hills). 0 almost everywhere.
    float floor_y(float x, float z) const;
    bool terrain() const { return id_ == LevelId::L37 || id_ == LevelId::L94 || id_ == LevelId::L24 || id_ == LevelId::L7; }
    float flood7(float x, float z) const;     // 1.5: Level 7: how deep the water is here
    float water_y(float x, float z) const;    // pool water surface (or -1e9 where there is none)
    bool pool(int cx, int cz) const;          // Level 37: this cell holds part of a pool
    // M.E.G. outposts: a tent, sandbags, crates and two officials, one per region on some levels
    bool outpost(int cx, int cz, int& ocx, int& ocz) const;
    bool outpost_region(int rx, int rz, int& ocx, int& ocz) const;
    bool has_outposts() const;
    // a building you can walk into (Level 11, 4Four, Froidetown): rooms inside, a real front door
    bool building(int cx, int cz, Bldg& b) const;
    bool city_room(int cx, int cz, int& qx, int& qz, int& kind, int& door_side) const; // (qx, qz: the room's corner cell)
    static int city_quarter(int c) { int b = c >= 0 ? c / 10 : -((-c + 9) / 10); int m = c - b * 10; return b * 2 + (m >= 6 ? 1 : 0); } // one building per quarter of a city block
    bool indoors(int cx, int cz) const;       // under a roof on an outdoor level (houses, shops, the hotel ring)
    float indoor_h(int cx, int cz) const;     // ceiling height there
    bool window_edge(int line, int along, bool vertical) const; // Level 188: this thin wall has a window in it
    int court_cell(int cx, int cz) const;     // Level 188: 0 atrium, 1 corridor, 2 room, 3 passage, 4 solid core / locked room / outside

    // 1.3: doors swing on hinges. Each has a default (most are shut) and the game keeps the set of
    // doors someone has changed; furniture() and collision see that set through this pointer.
    const std::unordered_set<uint32_t>* door_flip = nullptr;
    static uint32_t door_id(const Furn& f);
    bool door_default_open(uint32_t id) const;
    bool door_jammed(uint32_t id) const;     // stuck: needs a crowbar
    // 1.5: ...never near where you arrive (a jammed door could shut you in the room you spawned in)
    bool door_jammed(const Furn& d) const { return d.hinge.len() > 25.0f && door_jammed(door_id(d)); }
    bool door_open(uint32_t id) const { return door_default_open(id) != (door_flip && door_flip->count(id) > 0); }
    // searchable furniture (drawers, cabinets, lockers, crates, fridges): what's inside
    static bool searchable(FurnKind k);
    static uint32_t furn_id(const Furn& f);
    ItemType container_item(const Furn& f) const;
    // notes left lying around (pure: like items). 0 = none, else 1 + which note
    int note(int cx, int cz) const;
    Vec2 note_pos(int cx, int cz) const;

    bool exit_door(int cx, int cz, ExitDoor* out = nullptr) const; // an exit door opens into this cell
    bool exit_clear(const ExitDoor& d) const;  // 1.5: nothing in the doorway, a wall behind it
    float ceiling_at(float x, float z) const;  // 1.5: the ceiling's height here (sloped roofs and caves aren't flat)
    // 1.5: Level 10's farm: the barn (4 x 3 cells, its doors to the south), the silo, the yard round them
    bool barn10(int cx, int cz) const { return id_ == LevelId::L10 && cx >= 3 && cx <= 6 && cz >= -6 && cz <= -4; }
    bool yard10(int cx, int cz) const { return id_ == LevelId::L10 && ((cx >= 1 && cx <= 9 && cz >= -8 && cz <= -2) || (cx >= 0 && cx <= 1 && cz >= -2 && cz <= 1)); }
    // 1.4: the mall's upper floor. A walkway rings every block of shops at MALL_G, bridges cross the halls,
    // and a staircase in every block climbs from the hall floor to the middle of a bridge.
    static constexpr float MALL_G = 4.6f;
    // 1.4: pillars are square on a few levels and round everywhere else; this is the radius they're drawn
    // (and collide) at, or 0 for square ones
    float pillar_round_r() const {
        if (id_ == LevelId::L0 || id_ == LevelId::L6 || id_ == LevelId::LFun || id_ == LevelId::TSGFar || id_ == LevelId::L1 || id_ == LevelId::TheEnd) return 0;
        return info().pillar_size * 0.5f * 1.1f;
    }
    bool multi_floor() const { return id_ == LevelId::L33 || decked() || storeyed(); }
    // 1.7: the city's buildings and the big hotel have real upper floors. A building is F storeys of 3.2 m; one cell of it
    // is a spiral stair (a round flight, one turn per storey, entered from a neighbouring cell). Floors above are copies
    // of the ground floor's plan.
    bool storeyed() const { return city() || court(); }
    float storey_h() const { return 3.2f; }
    int storeys(int cx, int cz) const;                                     // 1 where there is nothing above the ground floor
    bool stair_cell(int cx, int cz, Vec2& centre, Vec2& entry) const;      // the spiral stair's cell, and the way into it
    static constexpr float STAIR_R0 = 0.28f, STAIR_R1 = 1.12f;
    // 1.6.1: levels built as identical decks stacked up (the car park, the Terror Hotel's floors)
    // 1.8: Blender-authored tiles (tiles.h). For a tiled level, the tile the seed put in block (bx, bz): its index in
    // the level's table, its quarter turns, its north-west cell and its size in cells. False on other levels.
    bool tile_at(int bx, int bz, int& tile, int& rot, int& cx0, int& cz0, int& n) const;
    int tile_grid_size() const; // 1.9: cells per block on a tiled level (0: not tiled); tiles sit `hall` cells in
    int tile_hall() const;
    bool decked() const { return id_ == LevelId::L22 || id_ == LevelId::L5; }
    float deck_h() const { return id_ == LevelId::L5 ? 3.3f : 3.2f; } // floor to floor
    // 1.6: Level 22, three decks of car park 3.2 m apart, joined by round ramp towers: a helix that climbs one
    // deck per turn, inside a round wall with an opening on every deck (facing +x)
    static constexpr float PARK_D = 3.2f;
#if defined(__vita__)
    int decks() const { return 3; }                           // (the Vita's vertex budget: three floors in the hotel too)
#else
    int decks() const { return id_ == LevelId::L5 ? 5 : 3; } // 1.7: the hotel has five floors on PC, the car park three
#endif
    static constexpr float PARK_R0 = 1.3f, PARK_R1 = 4.6f; // the core, the outer wall
    bool park_tower(int cx, int cz, Vec2* centre = nullptr) const; // this cell is part of a ramp tower
    bool park_tower_at(float x, float z, Vec2& centre) const;
    // the height furniture collision is measured from: the car park's decks are copies of the ground deck
    float furn_floor(float y) const {
        if (decked()) return y - std::floor(y / deck_h() + 0.05f) * deck_h();
        if (storeyed()) return y - std::floor(y / storey_h() + 0.05f) * storey_h();
        return y;
    }
    // 1.6.1: which deck an item lies on (decked levels share them out over every floor)
    int item_deck(int cx, int cz) const;
    // entities: where to head to change deck (up or down) from here
    Vec2 park_route(Vec2 from, float y, bool up) const;
    bool mall_upper(float x, float z) const { return mall_deck(x, z, 1); } // the first-floor walkway is over this point
    bool mall_deck(float x, float z, int floor) const; // 1.6: floor 1 (MALL_G) or floor 2 (2 x MALL_G) walks here
    float mall_stair(float x, float z) const;    // on the stairs: the height of the steps here, else -1
    float mall_stair_base(float x, float z) const; // 1.6: which flight: 0 (ground to 1) or MALL_G (1 to 2), else -1
    static constexpr int MALL_HALF = 3;          // 1.6: the mall is finite: 6 x 6 blocks of 20 m, walled in
    bool mall_inside(int cx, int cz) const;
    // 1.7: every 20 m block of the mall is its own thing: a store, an anchor store, an open court, a food court,
    // a cramped arcade, a collapsed wing or a shuttered one. The block next to the start is always open.
    enum MallKind { MK_STORE, MK_SHUTTER, MK_ANCHOR, MK_COURT, MK_ARCADE, MK_FOOD, MK_DEAD };
    int mall_kind(int bx, int bz) const;
    bool mall_shop_solid(int cx, int cz) const;  // the walls and shelves of the block's 5 x 5 cells
    bool mall_stair_cell(int cx, int cz) const;  // the stairs pass through this cell (nothing else is put there)
    // multi-floor levels: the height you'd stand at here, coming from height y. false: you can't go there
    // (a railing, the side of the stairs, a drop)
    bool surface(float x, float z, float y, float& h) const;
    Vec2 mall_stair_end(Vec2 near, bool top, int flight = 0) const; // the nearest staircase's foot (or head): flight 0 ground-1, 1 for 1-2
    struct Rect { float x0, z0, x1, z1; };
    static int mall_upper_rects(const Rect*& out, int floor = 1);  // the walkway, in one 20 m tile (local metres)
    bool exit_cell(int cx, int cz) const { return exit_door(cx, cz); }
    bool exit_on_edge(int gx, int gz, bool vertical) const; // the door sits on this thin wall
    bool wall_face(int cx, int cz, int side, float* offset = nullptr) const; // full-height surface on that side
    ItemType item(int cx, int cz) const;     // item lying in this cell (before anyone picked it up)
    Vec2 item_pos(int cx, int cz) const;
    float item_y(int cx, int cz) const;      // on a table, a shelf, a bed... or the floor
    bool item_spot(int cx, int cz, Vec2& pos, float& y) const; // both at once (true: on furniture)
    bool item_spot_raw(int cx, int cz, Vec2& pos, float& y) const; // (1.6.1: before the deck offset)
    static uint32_t item_id(int cx, int cz) { return ((uint32_t)(uint16_t)cx << 16) | (uint16_t)cz; }
    static void item_cell(uint32_t id, int& cx, int& cz) { cx = (int16_t)(id >> 16); cz = (int16_t)(id & 0xFFFF); }

    // (1.5: Level 188's is off to the side of the square: the middle has the fountain in it)
    Vec3 spawn_point() const { return id_ == LevelId::L188 ? Vec3{CELL * 0.5f, 0.0f, CELL * 3.5f} : Vec3{CELL * 0.5f, 0.0f, CELL * 0.5f}; }

    // Navigation / line of sight
    bool open(int cx, int cz) const { return !solid(cx, cz); }
    bool can_step(int cx, int cz, int dx, int dz) const; // from cell to a 4-neighbour
    bool segment_blocked(Vec2 a, Vec2 b) const;          // low walls (cubicles) don't block sight
    float light_level(Vec3 p) const;         // ~0 (pitch black) .. 1+ (well lit), static lights only

    enum class District : uint8_t { Rooms, Hall, Maze, Corridors, COUNT };
    District district(int cx, int cz) const; // room-style levels (0, 6, Fun)

private:
    int tile_furniture(int cx, int cz, Furn* out, int n) const; // 1.9
    LevelId id_;
    uint32_t seed_;
    Difficulty diff_;
    bool near_spawn(int cx, int cz, int r) const { return cx >= -r && cx <= r && cz >= -r && cz <= r; }
    bool edge_wall_rooms(int line, int along, bool vertical) const;
    bool edge_wall_l1(int line, int along, bool vertical) const;
    bool edge_wall_l37(int line, int along, bool vertical) const;
    bool office_wall(int line, int along, bool vertical) const;
    bool exit_for_region(int rx, int rz, ExitDoor& out) const;
    bool exit_for_region_uncached(int rx, int rz, ExitDoor& out) const;
    struct ExitCache { // (copies of a World start with an empty cache)
        std::mutex m;
        std::unordered_map<uint64_t, std::pair<bool, ExitDoor>> map;
        ExitCache() {}
        ExitCache(const ExitCache&) {}
        ExitCache& operator=(const ExitCache&) { std::lock_guard<std::mutex> l(m); map.clear(); return *this; }
    };
    mutable ExitCache exit_cache_;
    float hill_h(float x, float z) const;     // Level 94: the hills' height field
    float moon_h(float x, float z) const;     // Level 24: craters
    float pool_depth(float x, float z) const; // Level 37: 0 on the deck .. ~2 m in the deep end
    float exit_chance() const;
    struct Room { int bx, bz, qx, qz; float x0, z0, x1, z1; int door_side; int dcx, dcz; };
    bool hotel_room(int cx, int cz, Room& r) const;
    bool house_room(int cx, int cz, Room& r) const; // Levels 9, 70, 94: 2x2 houses with a front door
    bool court_room(int cx, int cz, Room& r) const; // Level 188: rooms between the corridor and a courtyard
    bool room_at(int cx, int cz, Room& r) const { return hotel_room(cx, cz, r) || house_room(cx, cz, r) || court_room(cx, cz, r); }
    bool city_wall(int line, int along, bool vertical) const;
    bool run_block(int cx, int cz) const;     // Level !: an obstacle in the corridor
    int hotel_block(int bx, int bz) const;   // 0 solid, 1 ballroom, 2 guest rooms
    bool hotel_wall(int line, int along, bool vertical) const;
    int cell_props(int cx, int cz, Furn* out) const;
    int furniture_raw(int cx, int cz, Furn* out, bool* owner) const;
    bool door_room(int cx, int cz, int& bx, int& bz, bool& north) const; // Level 21: this cell is inside a room behind a door
    bool door_room_block(int bx, int bz, bool& north) const;
    bool door_room_wall(int line, int along, bool vertical) const;
};

float vnoise_world(uint32_t seed, float x, float z, uint32_t salt); // smooth value noise in world units

} // namespace iris
