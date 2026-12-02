#include "app.h"

#include <cctype>

#if IRIS_MULTIPLAYER
namespace { const char* PASSWORD_CHARS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_"; }
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>

#include "../core/config.h"
#include "../core/hash.h"
#include "font.h"

namespace iris {
namespace {

std::vector<std::string> level_names() {
    std::vector<std::string> v;
    for (int i = 0; i < (int)LevelId::Hub; i++) v.push_back(level_label((LevelId)i)); // (the lobby is for multiplayer)
    return v;
}

std::string timestamp() {
    char buf[32];
    std::time_t t = std::time(nullptr);
    std::strftime(buf, sizeof buf, "%Y%m%d_%H%M%S", std::localtime(&t));
    return buf;
}

uint32_t random_seed() { return (uint32_t)std::time(nullptr) * 2654435761u + 7; }

} // namespace

// =================================================================== setup
// 2x on a 544p Vita / 720p, 4x on 1080p: always crisp, always readable
// Graphics presets. Everything here really changes what gets drawn: how far you see, texture
// resolution, how fine the baked lighting grid is, anti-aliasing, dust, model detail and the PC
// screen-warp effects. The Vita's presets sit lower: its LOW is the 30 fps one.
App::Quality App::quality_preset(int level, bool vita) {
    static const Quality PC[5] = {
        // view   tex   mesh msaa particles entity warp   shadows reflections
        {24.0f,  512,  1,   0,   0.0f,     0.7f,  false, false, false}, // LOW
        {30.0f,  512,  1,   2,   0.5f,     1.0f,  true,  true,  false}, // MEDIUM
        {34.0f,  1024, 2,   4,   1.0f,     1.0f,  true,  true,  true},  // HIGH
        {46.0f,  1024, 2,   8,   1.6f,     1.4f,  true,  true,  true},  // ULTRA
        {64.0f,  1024, 3,   8,   2.2f,     1.8f,  true,  true,  true},  // 1.6: EXTREME (finest lighting grid, longest view)
    };
    static const Quality VITA[4] = {
        {18.0f,  256,  1,   0,   0.0f,     0.7f,  false, false, false}, // NORMAL
        {22.0f,  512,  1,   0,   0.4f,     1.0f,  false, true,  true},  // ENHANCED
        {26.0f,  512,  1,   2,   0.8f,     1.0f,  false, true,  true},  // (dev only from here)
        {30.0f,  512,  2,   2,   1.0f,     1.1f,  false, true,  true},
    };
    return vita ? VITA[std::max(0, std::min(3, level))] : PC[std::max(0, std::min(4, level))];
}

void App::load_gfx_preset(int level, bool vita) {
    Quality q = quality_preset(level, vita);
    static const int ANISO[5] = {1, 4, 8, 16, 16};
    cfg_.gfx_view = q.view_dist;
    cfg_.gfx_texture = q.texture_size >= 1024 ? 2 : (q.texture_size >= 512 ? 1 : 0);
    cfg_.gfx_msaa = q.msaa;
    cfg_.gfx_aniso = vita ? 1 : ANISO[std::max(0, std::min(4, level))];
    cfg_.gfx_shadows = q.shadows;
    cfg_.gfx_reflections = q.reflections;
    cfg_.gfx_ao = q.mesh_detail >= 2;
    cfg_.gfx_particles = q.particles;
    cfg_.gfx_bloom = cfg_.gfx_grain = cfg_.gfx_fog = 1.0f;
    cfg_.gfx_motion_blur = !vita && level >= 4;
    cfg_.res_scale = 1.0f;
    cfg_.gfx_custom = false;
}

App::Quality App::effective_quality() {
    const bool vita = platform_is_vita() || dev_.vita_like;
    Quality q = quality_preset(cfg_.quality, vita);
    if (!cfg_.gfx_custom) load_gfx_preset(cfg_.quality, vita);
    q.view_dist = cfg_.gfx_view;
    q.texture_size = 256 << std::max(0, std::min(2, cfg_.gfx_texture));
    if (vita) q.texture_size = std::min(q.texture_size, 512); // (the Vita's memory)
    if (!vita) q.msaa = cfg_.gfx_msaa;
    q.mesh_detail = cfg_.gfx_ao ? std::max(2, q.mesh_detail) : 1;
    q.particles = cfg_.gfx_particles;
    q.shadows = cfg_.gfx_shadows;
    q.reflections = cfg_.gfx_reflections;
    return q;
}

void App::apply_quality() {
    const bool vita = platform_is_vita() || dev_.vita_like;
    Quality q = effective_quality();
    if ((platform_is_vita() && cfg_.safe_mode) || dev_.safe) { q.texture_size = 256; q.view_dist = std::min(q.view_dist, 20.0f); q.mesh_detail = 1; }
    rs_.view_dist = q.view_dist;
    rs_.texture_size = q.texture_size;
    rs_.mesh_detail = q.mesh_detail;
    rs_.particles = q.particles;
    rs_.entity_detail = q.entity_detail;
    rs_.shadows = q.shadows;
    rs_.reflections = q.reflections;
    ren_.set_quality(q.view_dist, q.texture_size, q.mesh_detail, q.particles, q.entity_detail);
    ren_.set_effects(q.shadows, q.reflections);
    ren_.set_extra(vita ? 1.0f : cfg_.res_scale, cfg_.gfx_fog, vita ? 1 : cfg_.gfx_aniso);
}

float App::ui() const { return std::max(1.0f, std::floor(ren_.height / 270.0f)); }

std::string App::key_hint(const char* kb, const char* pad) const {
    return in_.using_gamepad || platform_is_vita() ? pad : kb;
}

bool App::in_game() const {
    return session_ && std::find(stack_.begin(), stack_.end(), Screen::Playing) != stack_.end();
}

bool App::init(const DevOptions& dev) {
    dev_ = dev;
    data_dir_ = platform_data_dir();
    cfg_.load(data_dir_ + "settings.cfg");
    stats_.load(data_dir_ + "stats.cfg");
    single_level_ = std::clamp(cfg_.start_level, 0, (int)LevelId::COUNT - 1);
    join_ip_ = cfg_.last_ip;
    if (dev.camcorder >= 0) cfg_.camcorder = dev.camcorder != 0;
    if (dev.film >= 0) cfg_.film = dev.film != 0;
    if (dev.retro >= 0) cfg_.retro = dev.retro != 0;
    if (platform_is_vita()) {
        crash_note_ = platform_last_crash();
        if (!crash_note_.empty()) {
            std::printf("[iris] last run crashed during '%s': safe mode on\n", crash_note_.c_str());
            cfg_.safe_mode = true;
            cfg_.safe_mode_ver = IRIS_VERSION;
            save_settings();
        } else if (cfg_.safe_mode && cfg_.safe_mode_ver != IRIS_VERSION) {
            cfg_.safe_mode = false; // turned on by an older version: give the new one a clean start
            save_settings();
        }
    }
    const bool safe = (platform_is_vita() && cfg_.safe_mode) || dev.safe;
    const bool vita = platform_is_vita() || dev.vita_like;
    if (dev.quality >= 0) { cfg_.quality = std::min(4, dev.quality); cfg_.gfx_custom = false; }
    if (cfg_.quality < 0) cfg_.quality = vita ? 0 : 2; // Vita: NORMAL (speed first), PC: HIGH
    if (platform_is_vita() && dev.quality < 0 && cfg_.quality > 1) cfg_.quality = 1; // (the Vita menu has NORMAL / ENHANCED)
    const Quality q = effective_quality();

    PlatformConfig pc;
    pc.safe_mode = safe;
    pc.msaa = safe ? 0 : q.msaa;
    pc.fullscreen = cfg_.fullscreen && dev.shot_path.empty();
    pc.vsync = cfg_.vsync;
    pc.hidden = !dev.shot_path.empty();
    if (!platform_init(pc)) return false;
    std::printf("[iris] Backrooms Iris %s on %s\n", IRIS_VERSION, platform_name());

    rs_.view_dist = q.view_dist;
    rs_.texture_size = q.texture_size;
    rs_.mesh_detail = q.mesh_detail;
    rs_.particles = q.particles;
    rs_.entity_detail = q.entity_detail;
    rs_.post_effects = q.post_effects;
    rs_.shadows = q.shadows;
    rs_.reflections = q.reflections;
    if (vita) rs_.chunk_builds_per_frame = 1;
    if (safe) { // the bare minimum: no worker thread, no mipmaps, small textures
        rs_.threaded = false;
        rs_.mipmaps = false;
        rs_.texture_size = 256;
        rs_.view_dist = 20.0f;
        rs_.mesh_detail = 1;
        rs_.chunk_builds_per_frame = 1;
    }
    rs_.film = cfg_.film;
    rs_.camcorder = cfg_.camcorder;
    rs_.atmosphere = cfg_.atmosphere;
    rs_.retro = cfg_.retro;
    if (safe) std::printf("[iris] safe mode: no sound\n");
    else if (dev.shot_path.empty()) { // (screenshots stay silent)
        platform_boot_stage("audio init");
        if (audio_.init()) audio_.set_master(cfg_.volume);
    }
    std::printf("[iris] renderer init\n");
    platform_boot_stage("renderer init");
    ren_.init(rs_);
#if IRIS_MULTIPLAYER
    std::printf("[iris] net init\n");
    net_init();
#endif
    platform_boot_stage("menu setup");
    dev_setup();
    build_menu();
    std::printf("[iris] init done\n");
    // Show something right away: the first real frame generates a level's textures, which takes
    // a few seconds on a Vita. (If boot.txt ever stops at "loading screen", GL itself is stuck.)
    platform_boot_stage("loading screen");
    ren_.begin_frame(platform_is_vita() ? 960 : in_.width > 0 ? in_.width : 1280, platform_is_vita() ? 544 : in_.height > 0 ? in_.height : 720);
    ren_.begin_2d();
    ren_.text(ren_.width / 2.0f, ren_.height / 2.0f - 10 * ui(), ui() * 2, "BACKROOMS IRIS", rgba(0.95f, 0.88f, 0.6f), 1);
    ren_.text(ren_.width / 2.0f, ren_.height / 2.0f + 20 * ui(), ui(), "LOADING...", rgba(0.7f, 0.66f, 0.55f), 1);
    ren_.end_2d();
    platform_swap();
    stage("first frame");
    return true;
}

void App::shutdown() {
    audio_.shutdown();
    session_.reset();
#if IRIS_MULTIPLAYER
    browser_.scan_stop();
#endif
    ren_.shutdown();
    save_settings();
    platform_boot_stage("exit");
    platform_shutdown();
}

void App::apply_display_settings() {
    platform_set_fullscreen(cfg_.fullscreen);
    platform_set_vsync(cfg_.vsync);
    ren_.set_style(cfg_.film, cfg_.camcorder, cfg_.atmosphere, cfg_.retro);
    ren_.set_calm(cfg_.reduce_flashing);
}

// Command-line shortcuts for testing: jump straight into a level / screen / state.
void App::dev_setup() {
    if (!dev_.name.empty()) cfg_.name = dev_.name;
#if IRIS_MULTIPLAYER
    if (!dev_.password.empty()) cfg_.host_password = cfg_.join_password = dev_.password;
#endif
#if IRIS_MULTIPLAYER
    if (dev_.host) { host_level_ = std::max(0, dev_.level); if (dev_.difficulty >= 0) cfg_.difficulty = dev_.difficulty; start_host(); }
    else if (!dev_.join.empty()) start_join(dev_.join);
    else
#endif
    if (!dev_.screen.empty() && dev_.screen != "pause" && dev_.screen != "pause-settings" && dev_.screen.rfind("note", 0) != 0) {
        const std::string& s = dev_.screen;
        if (s == "single") go(Screen::Single);
        else if (s == "sandbox") go(Screen::Sandbox);
#if IRIS_MULTIPLAYER
        else if (s == "multi") go(Screen::Multi);
        else if (s == "join") { go(Screen::Multi); go(Screen::Join); }
        else if (s == "host") { go(Screen::Multi); go(Screen::Host); }
#endif
        else if (s == "settings") go(Screen::Settings);
        else if (s == "controls") go(Screen::Controls);
        else if (s == "graphics") { go(Screen::Settings); go(Screen::Graphics); }
        else if (s == "journal") go(Screen::Journal);
        return;
    } else if (dev_.level >= 0 || dev_.screen == "pause" || dev_.screen == "pause-settings") {
        start_session(make_single_player((LevelId)std::max(dev_.level, 0), dev_.seed ? dev_.seed : 1215, cfg_.name, dev_.sandbox,
                                         dev_.difficulty >= 0 ? (Difficulty)dev_.difficulty : (Difficulty)cfg_.difficulty));
        stack_ = {Screen::Title, Screen::Playing};
    }
    cmd_.yaw = dev_.yaw_deg * PI / 180.0f;
    cmd_.pitch = dev_.pitch_deg * PI / 180.0f;
    if (!session_) return;
    if (GameSim* sim = session_->sim()) { // poke the sim directly (screenshots / testing)
        PlayerState& p = sim->players[0].st;
        if (dev_.time >= 0) sim->level_time = dev_.time;
        if (dev_.has_pos) { p.pos.x = dev_.pos_x; p.pos.z = dev_.pos_z; if (dev_.pos_y > 0) p.pos.y = dev_.pos_y; }
        if (dev_.nv) { p.inv[(int)ItemType::NightVision] = 1; p.nv_on = true; }
        if (dev_.at_camp) {
            int pcx = floor_to_int(p.pos.x / CELL), pcz = floor_to_int(p.pos.z / CELL), ccx, ccz;
            bool found = false;
            for (int r = 0; r < 40 && !found; r++)
                for (int dz = -r; dz <= r && !found; dz++)
                    for (int dx = -r; dx <= r && !found; dx++)
                        if (sim->world.camp(pcx + dx, pcz + dz, ccx, ccz)) {
                            found = true;
                            p.pos.x = (ccx + 0.5f) * CELL + 3.2f;
                            p.pos.z = (ccz + 1.0f) * CELL + 1.0f;
                            cmd_.yaw = std::atan2(1.0f, 0.5f);
                        }
        }
        if (dev_.at_exit >= 0) {
            Vec2 at;
            ExitDoor door;
            if (sim->nearest_exit({p.pos.x, p.pos.z}, at, &door)) {
                Vec2 s = door.pos + door.normal * dev_.at_exit;
                p.pos.x = s.x;
                p.pos.z = s.z;
                cmd_.yaw = std::atan2(door.normal.x, door.normal.z);
                std::printf("[iris] dev: exit door at %.1f,%.1f side %d\n", door.pos.x, door.pos.z, door.side);
            }
        }
        InputCmd walk = cmd_;
        walk.move_z = dev_.walk > 0 ? 1.0f : 0.0f;
        for (int t = 0; t < (int)(std::max(dev_.walk, 0.05f) * TICK_RATE); t++) sim->apply_input(0, walk);
        cmd_.pickup_ctr = walk.pickup_ctr;
        if (dev_.juice >= 0) p.juice = dev_.juice;
        if (dev_.sanity >= 0) p.sanity = dev_.sanity;
        if (dev_.health >= 0) p.health = dev_.health;
        p.inv[(int)ItemType::AlmondWater] = 2;
        p.inv[(int)ItemType::Flashlight] = 1;
        if (dev_.give_all) for (int i = 1; i < ITEM_COUNT; i++) p.inv[i] = item_info((ItemType)i).tool ? 1 : 3;
        if (dev_.light) p.light_on = true;
        if (dev_.select > 0) selected_ = (ItemType)dev_.select;
        if (dev_.entity >= 0) {
            Vec2 f = yaw_forward(cmd_.yaw);
            Entity& e = sim->spawn_entity((EntityType)dev_.entity, Vec2{p.pos.x, p.pos.z} + f * dev_.entity_dist, cmd_.yaw + PI);
            e.state = dev_.stun ? EntState::Stunned : (e.type == EntityType::Hound ? EntState::Stare : EntState::Wander);
            e.anim = 1.0f;
            e.speed = 1.0f;
            sim->freeze_ents = true; // hold still for the camera
        }
        if (!dev_.prop.empty()) {
            Vec2 f = yaw_forward(cmd_.yaw);
            Prop pr;
            pr.id = 901;
            pr.kind = dev_.prop == "lure" ? PropKind::Lure : PropKind::Glow;
            pr.pos = Vec2{p.pos.x, p.pos.z} + f * 2.2f;
            pr.life = 60;
            sim->props.push_back(pr);
        }
        if (dev_.flare > 0) {
            Vec2 f = yaw_forward(cmd_.yaw);
            Prop pr;
            pr.id = 900;
            pr.kind = PropKind::Flare;
            pr.pos = Vec2{p.pos.x, p.pos.z} + f * (float)dev_.flare;
            pr.life = FLARE_TIME;
            sim->props.push_back(pr);
        }
        session_->resync();
    }
    if (dev_.screen == "pause") { paused_ = true; build_menu(); }
    if (dev_.screen.rfind("note", 0) == 0 && session_) { // dev: --screen note7 holds up note 7
        note_open_ = std::clamp(std::atoi(dev_.screen.c_str() + 4), 1, note_count());
        note_at_ = {session_->view().me.pos.x, session_->view().me.pos.z};
        note_t_ = -10;
    }
    if (dev_.screen == "pause-settings") { paused_ = true; go(Screen::Settings); }
    if (dev_.sandbox_menu) sb_open_ = true;
    if (dev_.dev_menu >= 0) { dev_unlocked_ = dev_open_ = true; dev_tab_ = std::min(5, dev_.dev_menu); dev_search_ = dev_.dev_search; }
}

// =================================================================== menus
void App::go(Screen s) {
    stack_.push_back(s);
    editing_ = false;
    menu_t_ = now_;
    menu_sel_y_ = -1;
    build_menu();
}

void App::back() {
    editing_ = false;
    menu_t_ = now_;
    menu_sel_y_ = -1;
    if (stack_.size() > 1) stack_.pop_back();
    if (screen() == Screen::Connecting) stack_.pop_back();
    save_settings();
    build_menu();
}

void App::build_menu() {
    Menu m;
    auto button = [&](const std::string& l, std::function<void()> f, const std::string& hint = "") {
        Item it; it.kind = Item::Button; it.label = l; it.on = f; it.hint = hint; m.items.push_back(it);
    };
    auto spacer = [&]() { Item it; it.kind = Item::Spacer; m.items.push_back(it); };
    auto label = [&](const std::string& l) { Item it; it.kind = Item::Label; it.label = l; m.items.push_back(it); };
    (void)label; // (only the PC multiplayer screens use it)
    auto level_choice = [&](int* v) {
        Item lv; lv.kind = Item::Choice; lv.label = "START IN"; lv.choices = level_names(); lv.choice = v; m.items.push_back(lv);
    };
    auto diff_choice = [&]() {
        Item d; d.kind = Item::Choice; d.label = "DIFFICULTY"; d.choice = &cfg_.difficulty;
        for (int i = 0; i < (int)Difficulty::COUNT; i++) {
            d.choices.push_back(diff_info((Difficulty)i).name);
            d.hints.push_back(diff_info((Difficulty)i).blurb);
        }
        m.items.push_back(d);
    };

    switch (screen()) {
        case Screen::Title:
            m.title = "BACKROOMS IRIS";
            m.subtitle = "CO-OP HORROR  -  " IRIS_VERSION;
            if (!crash_note_.empty()) {
                std::string up = crash_note_;
                for (char& c : up) c = (char)std::toupper((unsigned char)c);
                m.subtitle = "SAFE MODE - LAST RUN CRASHED AT: " + up;
            } else if (platform_is_vita() && cfg_.safe_mode) m.subtitle = "SAFE MODE  -  " IRIS_VERSION;
            button("SINGLE PLAYER", [this] { go(Screen::Single); });
            button("SANDBOX", [this] { go(Screen::Sandbox); }, "SPAWN ENTITIES, ITEMS AND WEAPONS. NOTHING COUNTS.");
#if IRIS_MULTIPLAYER
            button("MULTIPLAYER", [this] { go(Screen::Multi); }, "UP TO 4 PLAYERS. ONE OF YOU HOSTS, NO SERVERS");
#endif
            button("JOURNAL", [this] { go(Screen::Journal); }, "YOUR RUNS AND THE NOTES YOU'VE FOUND");
            button("SETTINGS", [this] { go(Screen::Settings); });
            button("CONTROLS", [this] { go(Screen::Controls); });
            button("QUIT", [this] { quit_requested_ = true; }); // (1.5: in_ is wiped every frame, so it can't carry this)
            break;
        case Screen::Single: {
            m.title = "SINGLE PLAYER";
            m.subtitle = "FIND THE EXIT. DON'T GET FOUND.";
            level_choice(&single_level_);
            diff_choice();
            Item sd; sd.kind = Item::Text; sd.label = "SEED"; sd.text = &single_seed_; sd.charset = "0123456789"; sd.maxlen = 10;
            sd.hint = "EMPTY = RANDOM WORLD";
            m.items.push_back(sd);
            spacer();
            button("START", [this] { start_single(false); });
            button("BACK", [this] { back(); });
            break;
        }
        case Screen::Sandbox:
            m.title = "SANDBOX";
            m.subtitle = std::string("PRESS ") + key_hint("TAB", "SELECT") + " IN GAME TO SPAWN THINGS";
            level_choice(&sandbox_level_);
            diff_choice();
            spacer();
            button("START", [this] { start_single(true); });
            button("BACK", [this] { back(); });
            break;
#if IRIS_MULTIPLAYER
        case Screen::Multi: {
            m.title = "MULTIPLAYER";
            m.subtitle = "UP TO 4 PLAYERS  -  ONE OF YOU HOSTS, EVERYONE ELSE JOINS";
            Item nm; nm.kind = Item::Text; nm.label = "YOUR NAME"; nm.text = &cfg_.name;
            nm.charset = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_"; nm.maxlen = 14;
            m.items.push_back(nm);
            spacer();
            button("HOST GAME", [this] { go(Screen::Host); }, "PLAY ON YOUR PC, FRIENDS CONNECT TO YOU");
            button("JOIN GAME", [this] { go(Screen::Join); }, "CONNECT TO A FRIEND'S GAME");
            spacer();
            button("BACK", [this] { back(); });
            break;
        }
        case Screen::Host: {
            m.title = "HOST GAME";
            m.subtitle = "FRIENDS CONNECT STRAIGHT TO YOUR PC  -  UDP PORT " + std::to_string(host_port());
            level_choice(&host_level_);
            diff_choice();
            Item pw; pw.kind = Item::Text; pw.label = "PASSWORD"; pw.text = &cfg_.host_password;
            pw.charset = PASSWORD_CHARS; pw.maxlen = 16;
            pw.hint = "OPTIONAL. LEAVE BLANK FOR NO PASSWORD. USE ONE IF YOU FORWARD A PORT";
            m.items.push_back(pw);
            Item po; po.kind = Item::Text; po.label = "UDP PORT"; po.text = &cfg_.host_port;
            po.charset = "0123456789"; po.maxlen = 5;
            po.hint = "DEFAULT 27315. FORWARD THIS UDP PORT ON YOUR ROUTER FOR INTERNET PLAY";
            m.items.push_back(po);
            {
                Item lb; lb.kind = Item::Toggle; lb.label = "START IN THE LOBBY"; lb.flag = &host_lobby_;
                lb.hint = "EVERYONE MEETS AT THE M.E.G. BASE FIRST. YOU PICK THE LEVEL FROM THE PAUSE MENU";
                m.items.push_back(lb);
            }
            spacer();
            if (tail_.running && !tail_.self_ip.empty()) {
                label("TAILSCALE: " + tail_.self_ip + "  (" + tail_.self_name + ")");
                label("FRIENDS ON YOUR TAILNET SEE THIS GAME IN THEIR JOIN LIST");
            } else if (tail_.available) label("TAILSCALE IS INSTALLED BUT NOT CONNECTED");
            else label("EASIEST ONLINE: TAILSCALE (SEE README). OR FORWARD THE UDP PORT");
            button("START HOSTING", [this] { start_host(); });
            button("BACK", [this] { back(); });
            break;
        }
        case Screen::Join: {
            m.title = "JOIN GAME";
            m.subtitle = browser_.found.empty() ? "SEARCHING YOUR NETWORK..." : "GAMES ON YOUR NETWORK AND TAILNET";
            for (const FoundServer& f : browser_.found) {
                std::string addr = net_addr_str(f.addr);
                char buf[160];
                std::snprintf(buf, sizeof buf, "%s  %d/%d%s%s", f.name.c_str(), f.players, f.max_players, f.locked ? "  [PASSWORD]" : "",
                              f.via.empty() ? "" : "  [TAILSCALE]");
                button(buf, [this, addr] { start_join(addr); },
                       f.level + "  " + (f.via.empty() ? addr : f.via + " " + addr) + (f.protocol != IRIS_PROTOCOL_VERSION ? "  (OTHER VERSION)" : ""));
            }
            if (browser_.found.empty()) label("NOTHING YET  -  SAME WIFI, OR BOTH ON TAILSCALE?");
            int online = 0;
            for (const TailPeer& p : tail_.peers) online += p.online;
            if (tail_.running) label("TAILSCALE: " + tail_.self_ip + "  -  " + std::to_string(online) + " FRIEND PC(S) ONLINE");
            else if (tail_.available) label("TAILSCALE: NOT CONNECTED (RUN TAILSCALE UP)");
            else label("TAILSCALE: NOT INSTALLED (LAN, OR TYPE THE HOST'S IP)");
            spacer();
            Item ip; ip.kind = Item::Text; ip.label = "IP OR NAME"; ip.text = &join_ip_;
            ip.charset = "0123456789.:ABCDEFGHIJKLMNOPQRSTUVWXYZ-";
            ip.maxlen = 40;
            ip.hint = "LAN IP, TAILSCALE IP / NAME, OR THE HOST'S PUBLIC IP. ADD :PORT IF IT'S NOT 27315";
            m.items.push_back(ip);
            Item pw; pw.kind = Item::Text; pw.label = "PASSWORD"; pw.text = &cfg_.join_password;
            pw.charset = PASSWORD_CHARS; pw.maxlen = 16;
            pw.hint = "ONLY IF THE HOST SET ONE";
            m.items.push_back(pw);
            button("CONNECT", [this] { start_join(join_ip_); });
            button("BACK", [this] { back(); });
            break;
        }
#else
        case Screen::Multi: case Screen::Host: case Screen::Join: break; // (PC only)
#endif
        case Screen::Settings: {
            m.title = "SETTINGS";
            auto slider = [&](const std::string& l, float* v, float lo, float hi, float step) {
                Item it; it.kind = Item::Slider; it.label = l; it.value = v; it.vmin = lo; it.vmax = hi; it.vstep = step; m.items.push_back(it);
            };
            auto toggle = [&](const std::string& l, bool* b, std::function<void()> on = nullptr) {
                Item it; it.kind = Item::Toggle; it.label = l; it.flag = b; it.on = on; m.items.push_back(it);
            };
            slider("VOLUME", &cfg_.volume, 0.0f, 1.0f, 0.1f);
            slider("MUSIC", &cfg_.music_volume, 0.0f, 1.0f, 0.1f);
            m.items.back().hint = "THE MENU THEME, THE QUIET PLACES, LEVEL !";
            slider("MOUSE SENSITIVITY", &cfg_.mouse_sens, 0.2f, 3.0f, 0.1f);
            slider("STICK SENSITIVITY", &cfg_.stick_sens, 0.2f, 3.0f, 0.1f);
            toggle("INVERT LOOK", &cfg_.invert_y);
            slider("FIELD OF VIEW", &cfg_.fov, 50, 110, 5);
            toggle("HEAD BOB", &cfg_.head_bob);
            if (!platform_is_vita()) {
                toggle("FULLSCREEN", &cfg_.fullscreen, [this] { apply_display_settings(); });
            }
            if (platform_is_vita()) { // 1.2: the Vita gets two modes
                Item gm; gm.kind = Item::Choice; gm.label = "GRAPHICS"; gm.choice = &cfg_.quality;
                gm.choices = {"NORMAL", "ENHANCED"};
                gm.hints = {"FASTEST. THE WAY IT ALWAYS RAN", "SHADOWS UNDER EVERYTHING, LAMPS REFLECTED IN THE FLOORS, SHARPER TEXTURES. SLOWER"};
                gm.on = [this] { apply_quality(); save_settings(); };
                if (cfg_.quality < 0 || cfg_.quality > 1) cfg_.quality = 0;
                m.items.push_back(gm);
            }
            button("GRAPHICS...", [this] { go(Screen::Graphics); }, "PRESETS, BRIGHTNESS, VIEW DISTANCE, SHADOWS, AA, FPS LIMIT AND THE REST");
            toggle("RETRO PS1 LOOK", &cfg_.retro, [this] { apply_display_settings(); });
            m.items.back().hint = platform_is_vita() ? "CRISP PIXEL TEXTURES" : "CHUNKY PIXELS, DITHERING, WOBBLY VERTICES, CRISP TEXTURES";
            toggle("FILM EFFECTS", &cfg_.film, [this] { apply_display_settings(); });
            m.items.back().hint = platform_is_vita() ? "FILM GRAIN AND A DARK VIGNETTE" : "BLOOM, FILM GRAIN, LENS FRINGING, COLOUR GRADING";
            toggle("CAMCORDER LOOK", &cfg_.camcorder, [this] { apply_display_settings(); });
            m.items.back().hint = "FOUND FOOTAGE: SCANLINES, TRACKING NOISE, REC";
            toggle("LIGHT HALOS + DUST", &cfg_.atmosphere, [this] { apply_display_settings(); });
            m.items.back().hint = "GLOWING LAMPS, LIGHT SHAFTS, FLICKERING TUBES, DUST";
            toggle("SHOW FPS", &cfg_.show_fps);
            toggle("REDUCE FLASHING", &cfg_.reduce_flashing, [this] { apply_display_settings(); });
            m.items.back().hint = "NO STROBING OR STUTTERING LIGHTS, SOFTER RED HURT FLASH";
#if IRIS_VOICE
            toggle("PROXIMITY CHAT", &cfg_.voice);
            m.items.back().hint = "TALK TO PLAYERS NEAR YOU. THE FURTHER AWAY, THE QUIETER. RADIOS CARRY IT";
            toggle("OPEN MIC", &cfg_.open_mic);
            m.items.back().hint = "OFF: HOLD V TO TALK. ON: YOUR MIC IS ALWAYS LIVE WHEN YOU MAKE NOISE";
            slider("VOICE VOLUME", &cfg_.voice_volume, 0.0f, 2.0f, 0.1f);
#endif
            if (platform_is_vita()) {
                toggle("SAFE MODE", &cfg_.safe_mode, [this] { cfg_.safe_mode_ver = IRIS_VERSION; save_settings(); });
                m.items.back().hint = "NO SOUND, MSAA OR MIPMAPS. FOR CRASHES. RESTART THE GAME TO APPLY";
            }
            spacer();
            button("BACK", [this] { back(); });
            break;
        }
        case Screen::Graphics: { // 1.6: every graphics setting, one by one
            m.title = "GRAPHICS";
            const bool vita = platform_is_vita() || dev_.vita_like;
            auto custom = [this] { cfg_.gfx_custom = true; apply_quality(); save_settings(); int sel = menu_.sel; build_menu(); menu_.sel = sel; };
            auto slider = [&](const std::string& l, float* v, float lo, float hi, float step, const std::string& hint, bool is_custom = true) {
                Item it; it.kind = Item::Slider; it.label = l; it.value = v; it.vmin = lo; it.vmax = hi; it.vstep = step; it.hint = hint;
                it.on = is_custom ? std::function<void()>(custom) : std::function<void()>([this] { apply_quality(); save_settings(); });
                m.items.push_back(it);
            };
            auto toggle = [&](const std::string& l, bool* b, const std::string& hint) {
                Item it; it.kind = Item::Toggle; it.label = l; it.flag = b; it.on = custom; it.hint = hint; m.items.push_back(it);
            };
            auto choice = [&](const std::string& l, int* c, std::vector<std::string> ch, std::function<void()> on, const std::string& hint) {
                Item it; it.kind = Item::Choice; it.label = l; it.choice = c; it.choices = std::move(ch); it.on = on; it.hint = hint; m.items.push_back(it);
            };
            int npre = vita ? 2 : 5;
            gi_preset_ = cfg_.gfx_custom ? npre : std::max(0, std::min(npre - 1, cfg_.quality));
            {
                std::vector<std::string> pre = vita ? std::vector<std::string>{"NORMAL", "ENHANCED"} : std::vector<std::string>{"LOW", "MEDIUM", "HIGH", "ULTRA", "EXTREME"};
                pre.push_back("CUSTOM");
                Item it; it.kind = Item::Choice; it.label = "PRESET"; it.choice = &gi_preset_; it.choices = pre;
                it.hints = vita ? std::vector<std::string>{"FASTEST. THE WAY IT ALWAYS RAN", "SHADOWS, REFLECTIONS, SHARPER TEXTURES. SLOWER", "YOUR OWN MIX"}
                                : std::vector<std::string>{"FASTEST. SHORT VIEW, NO DUST, NO AA", "BALANCED. SOFT SHADOWS", "SHARP TEXTURES, FINE LIGHTING, SHADOWS, REFLECTIONS",
                                                           "FURTHER VIEW, MORE DUST, SMOOTHER MODELS, 16X FILTERING", "EVERYTHING: LONGEST VIEW, FINEST LIGHT, MOTION BLUR. NEEDS A STRONG PC", "YOUR OWN MIX"};
                it.on = [this, npre, vita] {
                    if (gi_preset_ >= npre) gi_preset_ = 0; // (CUSTOM comes from changing a setting, not from here)
                    cfg_.quality = gi_preset_;
                    load_gfx_preset(cfg_.quality, vita);
                    apply_quality(); save_settings();
                    int sel = menu_.sel; build_menu(); menu_.sel = sel;
                };
                m.items.push_back(it);
            }
            slider("BRIGHTNESS", &cfg_.brightness, 0.6f, 1.8f, 0.1f, "LIGHTER DARKS. THE DARK LEVELS ARE MEANT TO BE DARK, BUT NOT BLACK", false);
            slider("RENDER DISTANCE", &cfg_.gfx_view, 12, vita ? 34 : 90, 2, "HOW FAR AWAY THINGS STILL GET DRAWN (METRES). FOG HIDES THE EDGE");
            choice("TEXTURES", &cfg_.gfx_texture, {"LOW", "MEDIUM", "HIGH"}, custom, vita ? "HIGH IS THE SAME AS MEDIUM ON THE VITA" : "TEXTURE RESOLUTION: 256 / 512 / 1024");
            toggle("SHADOWS", &cfg_.gfx_shadows, "SOFT SHADOWS UNDER FURNITURE, PEOPLE AND THINGS");
            toggle("REFLECTIONS", &cfg_.gfx_reflections, "LAMPS REFLECTED IN SHINY FLOORS AND WATER");
            toggle("AMBIENT OCCLUSION", &cfg_.gfx_ao, "FINER BAKED LIGHTING: CORNERS AND EDGES GO DARKER");
            slider("DUST + PARTICLES", &cfg_.gfx_particles, 0, 2.5f, 0.1f, "DUST IN THE LIGHT, FLOATING SPECKS");
            slider("FOG", &cfg_.gfx_fog, 0.5f, 1.5f, 0.1f, "LESS FOG SEES FURTHER. MORE IS SCARIER");
            if (!vita) {
                static const int MS[4] = {0, 2, 4, 8}, AN[5] = {1, 2, 4, 8, 16}, FPS[5] = {0, 30, 60, 120, 144};
                gi_msaa_ = 0; for (int k = 0; k < 4; k++) if (MS[k] == cfg_.gfx_msaa) gi_msaa_ = k;
                gi_aniso_ = 0; for (int k = 0; k < 5; k++) if (AN[k] == cfg_.gfx_aniso) gi_aniso_ = k;
                gi_fps_ = 0; for (int k = 0; k < 5; k++) if (FPS[k] == cfg_.fps_limit) gi_fps_ = k;
                choice("ANTI-ALIASING", &gi_msaa_, {"OFF", "2X", "4X", "8X"}, [this, custom] { cfg_.gfx_msaa = MS[gi_msaa_]; custom(); }, "SMOOTHER EDGES (MSAA). APPLIES AFTER A RESTART");
                choice("ANISOTROPIC FILTERING", &gi_aniso_, {"OFF", "2X", "4X", "8X", "16X"}, [this, custom] { cfg_.gfx_aniso = AN[gi_aniso_]; custom(); }, "SHARPER FLOORS AND CEILINGS AT A SLANT");
                slider("BLOOM", &cfg_.gfx_bloom, 0, 2, 0.1f, "GLOW AROUND BRIGHT LIGHTS (NEEDS FILM EFFECTS)");
                slider("FILM GRAIN", &cfg_.gfx_grain, 0, 2, 0.1f, "NOISE OVER THE PICTURE (NEEDS FILM EFFECTS)");
                toggle("MOTION BLUR", &cfg_.gfx_motion_blur, "A SMEAR WHEN YOU TURN QUICKLY (NEEDS FILM EFFECTS)");
                slider("RESOLUTION SCALE", &cfg_.res_scale, 0.5f, 1.0f, 0.05f, "DRAW THE 3D AT A LOWER RESOLUTION FOR SPEED (NEEDS FILM EFFECTS)");
                choice("FPS LIMIT", &gi_fps_, {"OFF", "30", "60", "120", "144"}, [this] { cfg_.fps_limit = FPS[gi_fps_]; save_settings(); }, "CAP THE FRAME RATE (SAVES POWER AND HEAT)");
                Item vs; vs.kind = Item::Toggle; vs.label = "VSYNC"; vs.flag = &cfg_.vsync; vs.on = [this] { apply_display_settings(); save_settings(); };
                vs.hint = "NO TEARING. CAPS TO YOUR SCREEN'S REFRESH RATE"; m.items.push_back(vs);
            } else {
                gi_fps_ = cfg_.fps_limit == 30 ? 1 : 0;
                choice("FPS LIMIT", &gi_fps_, {"OFF", "30"}, [this] { cfg_.fps_limit = gi_fps_ ? 30 : 0; save_settings(); }, "30: STEADIER, COOLER, LONGER BATTERY");
            }
            spacer();
            button("BACK", [this] { back(); });
            break;
        }
        case Screen::Controls:
            m.title = "CONTROLS";
            button("BACK", [this] { back(); });
            break;
        case Screen::Journal: { // 1.3
            m.title = "JOURNAL";
            int hrs = (int)(stats_.play_seconds / 3600), mins = (int)(stats_.play_seconds / 60) % 60;
            char buf[160];
            std::snprintf(buf, sizeof buf, "%d RUNS  -  %d DEATHS  -  %d ESCAPES  -  %dH %02dM", stats_.runs, stats_.deaths, stats_.escapes, hrs, mins);
            m.subtitle = buf;
            std::snprintf(buf, sizeof buf, "LEVELS SEEN: %d / %d    NOTES FOUND: %d / %d", stats_.levels_seen, (int)LevelId::Hub, stats_.notes_found(), note_count());
            label(buf);
            int shown = 0;
            for (int n = 1; n <= note_count(); n++) {
                if (!stats_.note(n)) continue;
                std::string first = note_text(n);
                first = first.substr(0, first.find('|'));
                if (first.size() > 34) first = first.substr(0, 32) + "..";
                char nb[16];
                std::snprintf(nb, sizeof nb, "%02d  ", n);
                button(nb + first, [this, n] { note_open_ = n; note_t_ = now_; audio_.play(SFX_PAPER, 0.6f); });
                shown++;
            }
            if (!shown) label("NOTHING YET. PEOPLE LEFT NOTES DOWN HERE. READ THEM");
            spacer();
            button("BACK", [this] { back(); });
            break;
        }
        case Screen::Connecting:
            m.title = "CONNECTING";
            button("CANCEL", [this] { leave_game(); });
            break;
        case Screen::Playing: // pause menu
            m.title = "PAUSED";
            m.subtitle = session_ ? std::string(level_label(session_->view().world.id())) + "  -  " + diff_info(session_->view().world.difficulty()).name +
                                        (session_->view().multiplayer ? "  -  THE GAME KEEPS GOING" : "")
                                  : "";
            button("RESUME", [this] { paused_ = false; build_menu(); });
            if (session_ && session_->view().multiplayer && session_->view().host) { // 1.2: the host runs the lobby
                label(session_->view().world.id() == LevelId::Hub ? "- LOBBY -" : "- HOST -");
                level_choice(&lobby_level_);
                m.items.back().label = "LEVEL";
                diff_choice();
                Item sb; sb.kind = Item::Toggle; sb.label = "SANDBOX MODE"; sb.flag = &lobby_sandbox_;
                sb.hint = "EVERYONE CAN SPAWN THINGS (TAB / SELECT). NOTHING COUNTS";
                m.items.push_back(sb);
                button(session_->view().world.id() == LevelId::Hub ? "START THE RUN" : "RESTART THE RUN HERE", [this] {
                    session_->host_start((LevelId)lobby_level_, (Difficulty)cfg_.difficulty, lobby_sandbox_);
                    save_settings();
                    paused_ = false; build_menu();
                }, "EVERYONE GOES. FRESH START, NOTHING CARRIED OVER");
                if (session_->view().world.id() != LevelId::Hub)
                    button("BACK TO THE LOBBY", [this] { session_->host_start(LevelId::Hub, (Difficulty)cfg_.difficulty, false); paused_ = false; build_menu(); },
                           "EVERYONE RETURNS TO THE M.E.G. BASE");
                spacer();
            }
            button("JOURNAL", [this] { go(Screen::Journal); });
            button("SETTINGS", [this] { go(Screen::Settings); });
            button("CONTROLS", [this] { go(Screen::Controls); });
            button("QUIT TO MENU", [this] { leave_game(); });
            break;
    }
    // keep the selection on a usable item
    m.sel = std::min(menu_.title == m.title ? menu_.sel : 0, (int)m.items.size() - 1);
    while (m.sel < (int)m.items.size() - 1 && (m.items[(size_t)m.sel].kind == Item::Spacer || m.items[(size_t)m.sel].kind == Item::Label)) m.sel++;
    menu_ = m;
}

// One layout for drawing the menu and for hit-testing the mouse, so they can't disagree. Long
// menus scroll to keep the selection in view.
void App::menu_geom(float& y0, float& row, int& first, int& vis) const {
    float s = ui(), H = (float)ren_.height;
    row = 13 * s;
    y0 = H * 0.36f;
    if (screen() == Screen::Controls) {
        float ry = row * 0.62f, top = H * 0.25f;
        y0 = top + ((IRIS_VOICE ? 16 : 15) + 2.2f) * ry; // (1.5: the number of rows in the list)
    }
    int n = (int)menu_.items.size();
    vis = std::max(3, (int)((H - 22 * s - y0) / row));
    first = 0;
    if (n > vis) {
        first = std::max(0, std::min(menu_.sel - vis / 2, n - vis));
        if (menu_scroll_ >= 0 && menu_.sel >= menu_scroll_ && menu_.sel < menu_scroll_ + vis) first = std::min(menu_scroll_, n - vis); // don't jump while the mouse moves inside
    }
}

void App::menu_input() {
    if (screen() == Screen::Controls && !dev_unlocked_ &&
        (in_.text.find('n') != std::string::npos || in_.text.find('N') != std::string::npos || (platform_is_vita() && in_.sandbox_menu))) {
        dev_unlocked_ = true; // 1.6: the secret way in. No message, just a click.
        audio_.play(SFX_CLICK, 0.5f, 0.0f, 0.6f);
    }
    int sel_before = menu_.sel;
    bool ui_activate = (in_.accept || in_.click) && !editing_ && error_.empty();
    struct UiSound { App* a; int before; bool act; ~UiSound() {
        a->audio_.set_master(a->cfg_.volume);
        if (a->menu_.sel != before) a->audio_.play(SFX_UI_MOVE, 0.5f);
        else if (act) a->audio_.play(SFX_UI_SELECT, 0.6f);
    } } ui_sound{this, sel_before, ui_activate};
    if (!error_.empty()) {
        if (in_.accept || in_.back || in_.click) error_.clear();
        return;
    }
    if (note_open_ && screen() == Screen::Journal) { // reading a note from the journal
        if ((in_.accept || in_.back || in_.click) && now_ - note_t_ > 0.15) note_open_ = 0;
        return;
    }
    auto& items = menu_.items;
    if (items.empty()) return;
    Item& it = items[(size_t)menu_.sel];

    if (editing_ && it.kind == Item::Text) {
        std::string& s = *it.text;
        cursor_ = std::min(cursor_, s.size());
        for (char c : in_.text) {
            char u = (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
            if (it.charset.find(u) != std::string::npos && (int)s.size() < it.maxlen) s.insert(cursor_++, 1, u);
        }
        if (in_.backspace && cursor_ > 0) s.erase(--cursor_, 1);
        if (in_.left && cursor_ > 0) cursor_--;
        if (in_.right && cursor_ < s.size()) cursor_++;
        else if (in_.right && in_.using_gamepad && (int)s.size() < it.maxlen) { // gamepad: grow the text
            s.push_back(it.charset[it.charset[0] == ' ' ? 1 : 0]);
            cursor_ = s.size() - 1;
        }
        // gamepad-friendly: up/down cycles the character under the cursor
        if ((in_.up || in_.down) && cursor_ < s.size()) {
            size_t p = it.charset.find(s[cursor_]);
            if (p == std::string::npos) p = 0;
            p = (p + it.charset.size() + (in_.up ? 1 : it.charset.size() - 1)) % it.charset.size();
            s[cursor_] = it.charset[p];
        } else if ((in_.up || in_.down) && cursor_ == s.size() && (int)s.size() < it.maxlen) {
            s.push_back(it.charset[in_.up ? (it.charset[0] == ' ' ? 1 : 0) : it.charset.size() - 1]);
        }
        if (in_.accept || in_.back || in_.click) { editing_ = false; save_settings(); }
        return;
    }

    auto move = [&](int d) {
        int n = (int)items.size();
        for (int k = 0; k < n; k++) {
            menu_.sel = (menu_.sel + d + n) % n;
            Item::Kind kd = items[(size_t)menu_.sel].kind;
            if (kd != Item::Spacer && kd != Item::Label) break;
        }
    };
    if (in_.up) move(-1);
    if (in_.down) move(1);
    if (!in_.using_gamepad && (in_.slot_prev || in_.slot_next)) move(in_.slot_prev ? -1 : 1); // mouse wheel

    // mouse: hover selects, a click selects AND activates (no need to move first), the wheel scrolls
    float s = ui();
    float y0, row;
    int first, vis;
    menu_geom(y0, row, first, vis);
    menu_scroll_ = first;
    int hover = first + (int)std::floor((in_.mouse_y - y0 + 3 * s) / row);
    bool in_rows = in_.mouse_y >= y0 - 3 * s && hover < first + vis;
    bool mouse_on = !in_.using_gamepad && in_rows && hover >= 0 && hover < (int)items.size() && in_.mouse_x > ren_.width * 0.2f &&
                    in_.mouse_x < ren_.width * 0.8f && items[(size_t)hover].kind != Item::Spacer && items[(size_t)hover].kind != Item::Label;
    if (mouse_on && (in_.mouse_moved || in_.click)) menu_.sel = hover;

    Item& cur = items[(size_t)menu_.sel];
    int dir = in_.left ? -1 : (in_.right ? 1 : 0);
    bool clicked = in_.click && mouse_on && hover == menu_.sel;
    bool activate = in_.accept || clicked;
    if (clicked && cur.kind == Item::Choice) { // click the left half of "< VALUE >" to go back, the right half to go on
        std::string val = "< " + cur.choices[(size_t)*cur.choice] + " >";
        float vx = ren_.width * 0.5f + 10 * s, vw = ren_.text_w(s, val);
        if (in_.mouse_x >= vx && in_.mouse_x < vx + vw * 0.5f) { dir = -1; activate = false; }
        else if (in_.mouse_x >= vx) { dir = 1; activate = false; }
    }
    switch (cur.kind) {
        case Item::Button: if (activate && cur.on) { auto f = cur.on; f(); return; } break;
        case Item::Choice:
            if (dir || activate) {
                int n = (int)cur.choices.size();
                *cur.choice = (*cur.choice + (dir ? dir : 1) + n) % n;
                if (cur.on) cur.on();
            }
            break;
        case Item::Slider: {
            float before = *cur.value;
            if (dir) *cur.value = clampf(std::round((*cur.value + dir * cur.vstep) / cur.vstep) * cur.vstep, cur.vmin, cur.vmax);
            { // click on the bar, or hold the button and drag along it
                float bx = ren_.width * 0.5f + 10 * s, bw = 80 * s;
                if (in_.click && mouse_on && in_.mouse_x >= bx - 4 * s) slider_drag_ = true;
                if (!in_.fire_held) slider_drag_ = false;
                if (slider_drag_ && !in_.using_gamepad) {
                    float t = clampf((in_.mouse_x - bx) / bw, 0, 1);
                    *cur.value = clampf(std::round((cur.vmin + t * (cur.vmax - cur.vmin)) / cur.vstep) * cur.vstep, cur.vmin, cur.vmax);
                }
            }
            if (*cur.value != before && cur.on && !slider_drag_) { auto f = cur.on; f(); return; } // (dragging: applied on release)
            if (*cur.value != before) slider_dirty_ = true;
            if (!slider_drag_ && slider_dirty_ && cur.on) { slider_dirty_ = false; auto f = cur.on; f(); return; }
            break;
        }
        case Item::Toggle:
            if (dir || activate) { *cur.flag = !*cur.flag; if (cur.on) cur.on(); }
            break;
        case Item::Text:
            if (activate) { editing_ = true; cursor_ = cur.text->size(); }
            break;
        default: break;
    }
    if (in_.back) {
        if (screen() == Screen::Playing && paused_) { paused_ = false; build_menu(); }
        else if (screen() != Screen::Title) back();
    }
}

void App::draw_menu_background() {
    ren_.set_darkness(0);
    // a slow look around the Level 0 spawn room (it's open in every direction, so the
    // camera never ends up inside a wall)
    ren_.set_world(menu_world_);
    float t = (float)now_;
    Camera cam;
    cam.eye = {CELL * 0.5f + std::sin(t * 0.05f) * 0.6f, 1.6f + std::sin(t * 0.7f) * 0.01f, CELL * 0.5f + std::cos(t * 0.04f) * 0.6f};
    cam.yaw = t * 0.06f;
    cam.pitch = -0.04f + std::sin(t * 0.13f) * 0.04f;
    cam.fov_deg = 70;
    ren_.update_chunks(menu_world_, cam.eye, 2);
    static const std::unordered_set<uint32_t> none;
    ren_.draw_world(menu_world_, cam, (float)now_, 1.0f, none, {}, {}, {}, {});
}

void App::draw_menu() {
    float s = ui();
    float W = (float)ren_.width, H = (float)ren_.height;
    ren_.rect(0, 0, W, H, rgba(0, 0, 0, 0.55f));
    ren_.sprite(SPR_VIGNETTE, 0, 0, W, H, rgba(1, 1, 1, 0.9f));
    // title, with a little VHS colour bleed
    float tp = s * 4;
    float ty = H * 0.11f;
    float jit = (hash01(1, (int)(now_ * 12), 0, 1) < 0.06f) ? s * 2 : 0;
    float neon = hash01(2, (int)(now_ * 15), 0, 1) < 0.03f ? 0.45f : 1.0f; // the sign stutters now and then
    ren_.sprite(SPR_GLOW, W / 2 - W * 0.32f, ty - 6 * tp, W * 0.64f, 20 * tp, rgba(1, 0.85f, 0.5f, 0.07f * neon), 0, true);
    ren_.text(W / 2 - s + jit, ty, tp, menu_.title, rgba(1, 0.2f, 0.15f, 0.5f * neon), 1);
    ren_.text(W / 2 + s, ty, tp, menu_.title, rgba(0.2f, 0.6f, 1, 0.4f * neon), 1);
    ren_.text(W / 2, ty, tp, menu_.title, rgba(0.95f * neon, 0.9f * neon, 0.7f * neon), 1);
    { // a faint band rolling down the screen, like an old tube
        float band = (float)std::fmod(now_ * 0.12, 1.3) * H - 0.15f * H;
        ren_.rect(0, band, W, 0.12f * H, rgba(1, 0.95f, 0.85f, 0.025f));
    }
    if (!menu_.subtitle.empty()) ren_.text(W / 2, ty + 9 * tp, s, menu_.subtitle, rgba(0.85f, 0.8f, 0.6f, 0.8f), 1);

    float y0 = H * 0.36f, row = 13 * s;
    if (screen() == Screen::Controls) {
        struct Row { const char* action; const char* kb; const char* pad; };
        static const Row rows[] = {
            {"MOVE", "W A S D", "LEFT STICK"}, {"LOOK", "MOUSE", "RIGHT STICK"}, {"SPRINT", "SHIFT", "R / R2"},
            {"CROUCH", "CTRL / C", "CIRCLE"}, {"PICK UP / OPEN / SEARCH / READ", "E", "CROSS"},
            {"USE ITEM / SWING", "LEFT CLICK / Q", "SQUARE"}, {"JUMP", "SPACE", "L"}, {"THROW WHAT YOU HOLD", "X", "D-PAD UP"}, {"PICK ITEM", "WHEEL / 1-9", "D-PAD LEFT RIGHT"},
            {"FLASHLIGHT", "F", "TRIANGLE"}, {"SANDBOX MENU", "TAB", "SELECT"},
            {"EMOTES (WAVE POINT SIT DANCE)", "G H J K", "D-PAD DOWN: DANCE"},
#if IRIS_VOICE
            {"PUSH TO TALK", "V", "-"},
#endif
            {"PAUSE", "ESC", "START"}, {"SCREENSHOT", "F12", "-"},
        };
        float cx[3] = {W * 0.10f, W * 0.40f, W * 0.66f};
        float ry = row * 0.62f;
        float top = H * 0.25f;
        ren_.text(cx[1], top - ry * 1.3f, s, "KEYBOARD + MOUSE", rgba(0.9f, 0.75f, 0.4f));
        ren_.text(cx[2], top - ry * 1.3f, s, platform_is_vita() ? "PS VITA" : "GAMEPAD / PS VITA", rgba(0.9f, 0.75f, 0.4f));
        int n = (int)(sizeof(rows) / sizeof(rows[0]));
        for (int i = 0; i < n; i++) {
            float y = top + i * ry;
            ren_.text(cx[0], y, s, rows[i].action, rgba(0.95f, 0.92f, 0.8f));
            ren_.text(cx[1], y, s, rows[i].kb, rgba(0.8f, 0.78f, 0.7f));
            ren_.text(cx[2], y, s, rows[i].pad, rgba(0.8f, 0.78f, 0.7f));
        }
        ren_.text(W / 2, top + (n + 0.6f) * ry, s, "SANITY DRAINS IN THE DARK AND NEAR THEM. STAY CLOSE TO YOUR FRIENDS.", rgba(0.7f, 0.65f, 0.55f), 1);
        y0 = top + (n + 2.2f) * ry;
    }
    if (screen() == Screen::Connecting) {
        const char* dots[] = {"", ".", "..", "..."};
        ren_.text(W / 2, y0 - row * 2, s * 2, std::string("PLEASE WAIT") + dots[(int)(now_ * 3) % 4], rgba(0.9f, 0.85f, 0.7f), 1);
    }
    int first = 0, vis = (int)menu_.items.size();
    {
        float gy0, grow;
        menu_geom(gy0, grow, first, vis);
        if (screen() != Screen::Connecting) y0 = gy0;
    }
    if (first > 0) ren_.text(W * 0.8f - 4 * s, y0 - row * 0.9f, s, "^ MORE", rgba(1, 0.9f, 0.6f, 0.7f), 2);
    if (first + vis < (int)menu_.items.size()) ren_.text(W * 0.8f - 4 * s, y0 + vis * row - row * 0.2f, s, "V MORE", rgba(1, 0.9f, 0.6f, 0.7f), 2);
    for (size_t i = (size_t)first; i < menu_.items.size() && (int)i < first + vis; i++) {
        const Item& it = menu_.items[i];
        float y = y0 + (i - first) * row;
        bool sel = (int)i == menu_.sel;
        if (it.kind == Item::Spacer) continue;
        uint32_t col = sel ? rgba(1, 0.95f, 0.65f) : rgba(0.78f, 0.74f, 0.62f);
        if (it.kind == Item::Label) { ren_.text(W / 2, y, s, it.label, rgba(0.6f, 0.58f, 0.5f), 1); continue; }
        if (sel) { // the selection bar glides to the item instead of jumping
            if (menu_sel_y_ < 0) menu_sel_y_ = y;
            menu_sel_y_ += (y - menu_sel_y_) * std::min(1.0f, (float)frame_dt_ * 18.0f);
            float gy = menu_sel_y_;
            ren_.rect(W * 0.2f, gy - 3 * s, W * 0.6f, 11 * s, rgba(0.9f, 0.8f, 0.4f, 0.12f));
            ren_.rect(W * 0.2f, gy - 3 * s, 2 * s, 11 * s, rgba(1, 0.9f, 0.5f, 0.9f));
            ren_.rect(W * 0.8f - 2 * s, gy - 3 * s, 2 * s, 11 * s, rgba(1, 0.9f, 0.5f, 0.35f));
        }
        if (it.kind == Item::Button) {
            ren_.text(W / 2, y, s, it.label, col, 1);
            continue;
        }
        ren_.text(W / 2 - 10 * s, y, s, it.label, col, 2);
        std::string val;
        if (it.kind == Item::Choice) val = "< " + it.choices[(size_t)*it.choice] + " >";
        if (it.kind == Item::Toggle) val = *it.flag ? "ON" : "OFF";
        if (it.kind == Item::Text) {
            val = *it.text;
            if (editing_ && sel) {
                if ((int)(now_ * 3) % 2 == 0) ren_.rect(W / 2 + 10 * s + cursor_ * 6 * s, y + 8 * s, 5 * s, s, col);
            } else if (val.empty()) val = "-";
        }
        if (it.kind == Item::Slider) {
            float bx = W / 2 + 10 * s, bw = 80 * s;
            float t = (*it.value - it.vmin) / (it.vmax - it.vmin);
            ren_.rect(bx, y + 2 * s, bw, 3 * s, rgba(1, 1, 1, 0.15f));
            ren_.rect(bx, y + 2 * s, bw * t, 3 * s, col);
            char buf[16];
            std::snprintf(buf, sizeof buf, it.vstep >= 1 ? "%.0f" : "%.1f", *it.value);
            ren_.text(bx + bw + 6 * s, y, s, buf, col);
        } else {
            ren_.text(W / 2 + 10 * s, y, s, val, col);
        }
    }
    { // each screen fades in
        float fade = clampf((float)(now_ - menu_t_) / 0.22f, 0, 1);
        if (fade < 1) ren_.rect(0, H * 0.3f, W, H * 0.7f, rgba(0, 0, 0, (1 - fade) * 0.85f));
    }
    // help line at the bottom
    const Item* cur = menu_.items.empty() ? nullptr : &menu_.items[(size_t)menu_.sel];
    std::string help;
    if (editing_) help = key_hint("TYPE  -  ENTER: DONE", "UP DOWN: CHANGE LETTER  LEFT RIGHT: MOVE  CROSS: DONE");
    else if (cur && cur->choice && !cur->hints.empty()) help = cur->hints[(size_t)std::clamp(*cur->choice, 0, (int)cur->hints.size() - 1)];
    else if (cur && !cur->hint.empty()) help = cur->hint;
    else help = key_hint("ARROWS / MOUSE: CHOOSE  -  ENTER: SELECT  -  ESC: BACK", "D-PAD: CHOOSE  -  CROSS: SELECT  -  CIRCLE: BACK");
    ren_.text(W / 2, H - 14 * s, s, help, rgba(0.7f, 0.66f, 0.55f, 0.9f), 1);
    if (!error_.empty()) {
        ren_.rect(0, H * 0.4f, W, H * 0.2f, rgba(0, 0, 0, 0.9f));
        ren_.text(W / 2, H * 0.45f, s * 1.5f, error_, rgba(1, 0.4f, 0.3f), 1);
        ren_.text(W / 2, H * 0.53f, s, key_hint("PRESS ENTER", "PRESS CROSS"), rgba(0.8f, 0.75f, 0.6f), 1);
    }
    if (note_open_ && screen() == Screen::Journal) draw_note(note_open_);
}

// 1.3: a note held up in front of you: a sheet of paper, the writing, how to put it down
void App::draw_note(int n) {
    float s = ui();
    float W = (float)ren_.width, H = (float)ren_.height;
    std::vector<std::string> lines;
    std::string t = note_text(n);
    size_t a = 0;
    while (a <= t.size()) {
        size_t b = t.find('|', a);
        if (b == std::string::npos) b = t.size();
        lines.push_back(t.substr(a, b - a));
        a = b + 1;
    }
    float lh = 11 * s;
    float pw = std::min(W * 0.86f, 300 * s), ph = (lines.size() + 4) * lh;
    float x0 = (W - pw) / 2, y0 = (H - ph) / 2;
    float k = clampf((float)(now_ - note_t_) / 0.18f, 0, 1);
    y0 += (1 - k) * 30 * s;
    ren_.rect(0, 0, W, H, rgba(0, 0, 0, 0.55f * k));
    ren_.rect(x0 + 3 * s, y0 + 4 * s, pw, ph, rgba(0, 0, 0, 0.5f * k));        // shadow
    ren_.rect(x0, y0, pw, ph, rgba(0.86f, 0.82f, 0.68f, k));                    // old paper
    ren_.rect(x0, y0, pw, 2 * s, rgba(0.7f, 0.64f, 0.48f, k));
    for (size_t i = 0; i < lines.size() + 2; i++)                               // ruled lines
        ren_.rect(x0 + 8 * s, y0 + (i + 1.85f) * lh, pw - 16 * s, std::max(1.0f, s * 0.5f), rgba(0.55f, 0.62f, 0.75f, 0.35f * k));
    char nb[24];
    std::snprintf(nb, sizeof nb, "NOTE %02d / %02d", n, note_count());
    ren_.text(x0 + pw - 8 * s, y0 + 0.5f * lh, s, nb, rgba(0.45f, 0.38f, 0.28f, k), 2);
    for (size_t i = 0; i < lines.size(); i++)
        ren_.text(x0 + 10 * s, y0 + (i + 1.4f) * lh, s, lines[i], rgba(0.16f, 0.14f, 0.18f, k));
    ren_.text(W / 2, y0 + ph + 8 * s, s, key_hint("E / ESC: PUT IT DOWN", platform_is_vita() ? "CROSS / CIRCLE: PUT IT DOWN" : "A / B: PUT IT DOWN"), rgba(0.85f, 0.8f, 0.65f, k), 1);
}

int App::note_in_front(const GameView& v, Vec2* at) const {
    const PlayerState& me = v.me;
    Vec2 p{me.pos.x, me.pos.z}, f = yaw_forward(me.yaw);
    int pcx = floor_to_int(p.x / CELL), pcz = floor_to_int(p.z / CELL);
    int best_n = 0;
    float best = 1.5f;
    for (int cz = pcz - 1; cz <= pcz + 1; cz++)
        for (int cx = pcx - 1; cx <= pcx + 1; cx++) {
            int n = v.world.note(cx, cz);
            if (!n) continue;
            Vec2 q = v.world.note_pos(cx, cz), to = q - p;
            float d = to.len();
            if (d > best || (d > 0.5f && (to.x * f.x + to.z * f.z) / d < 0.3f)) continue;
            best = d; best_n = n; if (at) *at = q;
        }
    return best_n;
}

void App::found_note(int n) {
    if (n < 1) return;
    if ((int)stats_.notes.size() < note_count()) stats_.notes.resize((size_t)note_count(), '0');
    if (stats_.notes[(size_t)n - 1] == '1') return;
    stats_.notes[(size_t)n - 1] = '1';
    save_stats();
    char buf[64];
    std::snprintf(buf, sizeof buf, "NOTE ADDED TO YOUR JOURNAL  (%d/%d)", stats_.notes_found(), note_count());
    feed_.push_back({buf, now_});
    if (feed_.size() > 6) feed_.erase(feed_.begin());
}

void App::track_stats(const GameView& v) {
    if (v.sandbox || !dev_.shot_path.empty()) return; // sandbox and screenshots don't count
    stats_.play_seconds += frame_dt_;
    LevelId id = v.world.id();
    if (v.epoch != stats_epoch_) {
        stats_epoch_ = v.epoch;
        if (id == LevelId::Hub) stats_new_run_ = true;
        else {
            if (stats_new_run_) { stats_.runs++; stats_new_run_ = false; }
            size_t li = (size_t)id;
            if (stats_.levels.size() <= li) stats_.levels.resize(li + 1, '0');
            if (stats_.levels[li] != '1') { stats_.levels[li] = '1'; stats_.levels_seen++; }
            save_stats();
        }
    }
    if (stats_alive_ && !v.me.alive) { stats_.deaths++; save_stats(); }
    stats_alive_ = v.me.alive;
    if (v.escaped && !stats_escaped_) { stats_.escapes++; save_stats(); }
    stats_escaped_ = v.escaped;
}

// =================================================================== starting / leaving
void App::start_session(std::unique_ptr<Session> s) {
    session_ = std::move(s);
    std::printf("[iris] session started\n");
    // a fresh game starts with fresh action counters (the sim also ignores the first command's)
    float yaw = cmd_.yaw;
    cmd_ = InputCmd{};
    cmd_.yaw = yaw;
    selected_ = ItemType::None;
    crouch_toggle_ = false;
    sb_open_ = false;
    paused_ = false;
    epoch_ = 0xFFFFFFFF;
    toast_seq_ = 0;
    toast_t_ = -100;
    feed_.clear();
    note_open_ = 0;
    stats_epoch_ = 0xFFFFFFFF;
    stats_alive_ = true;
    stats_escaped_ = false;
    stats_new_run_ = true;
    ambient_t_ = now_ + 40;
}

void App::start_single(bool sandbox) {
    int level = sandbox ? sandbox_level_ : single_level_;
    if (!sandbox) cfg_.start_level = single_level_;
    save_settings();
    uint32_t seed = (sandbox || single_seed_.empty()) ? random_seed() : (uint32_t)std::strtoul(single_seed_.c_str(), nullptr, 10);
    if (seed == 0) seed = 1;
    start_session(make_single_player((LevelId)level, seed, cfg_.name, sandbox, (Difficulty)cfg_.difficulty));
    std::printf("[iris] %s: %s, %s, seed %u\n", sandbox ? "sandbox" : "single player", level_label((LevelId)level),
                diff_info((Difficulty)cfg_.difficulty).name, seed);
    stack_ = {Screen::Title, Screen::Playing};
    build_menu();
}

#if IRIS_MULTIPLAYER
uint16_t App::host_port() const {
    long p = std::strtol(cfg_.host_port.c_str(), nullptr, 10);
    return (p >= 1024 && p <= 65535) ? (uint16_t)p : (uint16_t)IRIS_DEFAULT_PORT;
}

void App::start_host() {
    std::string err;
    cfg_.host_port = std::to_string(host_port()); // tidy up whatever was typed
    save_settings();
    auto s = make_multiplayer("", host_port(), cfg_.name, cfg_.host_password, true, (LevelId)host_level_, (Difficulty)cfg_.difficulty, now_, &err, host_lobby_);
    lobby_level_ = host_level_;
    if (!s) { error_ = err.empty() ? "COULDN'T HOST" : err; return; }
    start_session(std::move(s));
    stack_ = {Screen::Title, Screen::Connecting};
    build_menu();
}

// "1.2.3.4", "1.2.3.4:27316", "my-pc", "my-pc:27316"
void App::start_join(const std::string& addr_in) {
    std::string err, addr = addr_in;
    uint16_t port = IRIS_DEFAULT_PORT;
    size_t colon = addr.rfind(':');
    if (colon != std::string::npos) {
        long p = std::strtol(addr.c_str() + colon + 1, nullptr, 10);
        if (p > 0 && p <= 65535) port = (uint16_t)p;
        addr = addr.substr(0, colon);
    }
    if (addr.empty()) { error_ = "TYPE THE HOST'S IP FIRST"; return; }
    cfg_.last_ip = addr_in;
    save_settings();
    auto s = make_multiplayer(addr, port, cfg_.name, cfg_.join_password, false, LevelId::L0, Difficulty::Medium, now_, &err);
    if (!s) { error_ = err.empty() ? "COULDN'T CONNECT" : err; return; }
    start_session(std::move(s));
    stack_.push_back(Screen::Connecting);
    build_menu();
}
#endif

void App::leave_game() {
    save_stats();
    note_open_ = 0;
    audio_.stop_loops();
    session_.reset();
    paused_ = false;
    sb_open_ = false;
    stack_ = {Screen::Title};
    platform_set_mouse_capture(false);
    build_menu();
}

// =================================================================== in-game input
std::vector<ItemType> App::owned() const {
    std::vector<ItemType> out;
    if (!session_) return out;
    const PlayerState& me = session_->view().me;
    for (int i = 1; i < ITEM_COUNT; i++)
        if (me.inv[i] > 0) out.push_back((ItemType)i);
    return out;
}

void App::game_input() {
    const GameView& v = session_->view();
    bool alive = v.me.alive;
    track_stats(v);
    if (note_open_) { // reading: put it down with E / ESC, or by walking off
        if (((in_.interact || in_.accept || in_.pause || in_.back || in_.use_item) && now_ - note_t_ > 0.15) || !alive ||
            (Vec2{v.me.pos.x, v.me.pos.z} - note_at_).len() > 2.6f) {
            note_open_ = 0;
            audio_.play(SFX_PAPER, 0.35f);
            in_.pause = in_.interact = in_.use_item = false;
        }
    }
    if (dev_open_) { // 1.6: the dev console takes the keyboard while it's open
        dev_input();
        cmd_.move_x = cmd_.move_z = 0; cmd_.buttons = 0;
        return;
    }
    if (dev_unlocked_ && (in_.text.find('n') != std::string::npos || in_.text.find('N') != std::string::npos || (platform_is_vita() && in_.sandbox_menu && !v.sandbox))) { dev_open_ = true; dev_search_.clear(); return; }
    if (in_.pause && !paused_) { paused_ = true; sb_open_ = false; build_menu(); return; }
    if (in_.sandbox_menu && v.sandbox) { sb_open_ = !sb_open_; sb_sel_ = 0; }
    if (v.escaped && !v.multiplayer && v.won_t > 3.0f && (in_.accept || in_.interact || v.won_t > 30.0f)) { leave_game(); return; } // the end: back to the menu
    if (sb_open_) { sandbox_input(); cmd_.move_x = cmd_.move_z = 0; cmd_.buttons = 0; return; }
    if (freecam_) { freecam_input(); return; } // 1.6 dev: the camera flies, you stay put

    // look: mouse is applied every frame (no tick latency), stick is rate-based
    float inv = cfg_.invert_y ? -1.0f : 1.0f;
    cmd_.yaw -= in_.mouse_dx * 0.0022f * cfg_.mouse_sens;
    cmd_.pitch -= in_.mouse_dy * 0.0022f * cfg_.mouse_sens * inv;
    auto curve = [](float x) { return x * std::fabs(x); };
    cmd_.yaw -= curve(in_.look_x) * 2.8f * cfg_.stick_sens * (float)frame_dt_;
    cmd_.pitch -= curve(in_.look_y) * 1.9f * cfg_.stick_sens * inv * (float)frame_dt_;
    cmd_.pitch = clampf(cmd_.pitch, -1.45f, 1.45f);
    cmd_.yaw = std::remainder(cmd_.yaw, 2 * PI);
    cmd_.move_x = in_.move_x;
    cmd_.move_z = in_.move_z;
    if (dev_.autowalk) cmd_.move_z = 0.8f;
    if (in_.crouch_toggle) crouch_toggle_ = !crouch_toggle_;
    if (in_.sprint && in_.using_gamepad) crouch_toggle_ = false;
    bool jump = in_.jump || dev_jump_;
    if (dev_jump_ && now_ - dev_key_t_ > 0.25) dev_jump_ = false;
    cmd_.buttons = (uint8_t)((in_.sprint ? BTN_SPRINT : 0) | ((in_.crouch || crouch_toggle_) ? BTN_CROUCH : 0) |
                             (in_.fire_held && selected_ == ItemType::Rifle ? BTN_FIRE : 0) | (jump ? BTN_JUMP : 0));
    if ((in_.drop || dev_drop_) && selected_ != ItemType::None && v.me.alive) { cmd_.drop_item = (uint8_t)selected_; cmd_.drop_ctr++; use_anim_t_ = now_; use_anim_item_ = selected_; }
    dev_drop_ = false;
    cmd_.attack_item = is_weapon(selected_) ? (uint8_t)selected_ : 0;
    cmd_.held = (uint8_t)selected_;  // 1.3: what the others see in your hand
    if (in_.emote > 0 && in_.emote <= 4) { cmd_.emote = (uint8_t)in_.emote; cmd_.emote_ctr++; }

    // hotbar: the items you own, in a fixed order
    std::vector<ItemType> have = owned();
    auto idx = std::find(have.begin(), have.end(), selected_);
    if (idx == have.end()) selected_ = have.empty() ? ItemType::None : have[0];
    if (!have.empty()) {
        int i = (int)(std::find(have.begin(), have.end(), selected_) - have.begin());
        if (in_.slot_next) i = (i + 1) % (int)have.size();
        if (in_.slot_prev) i = (i + (int)have.size() - 1) % (int)have.size();
        if (in_.slot_num >= 0 && in_.slot_num < (int)have.size()) i = in_.slot_num;
        selected_ = have[(size_t)i];
    }
    if (alive) {
        if (in_.interact && !note_open_) {
            Vec2 at;
            int n = note_in_front(v, &at);
            if (n) { // 1.3: pick a note up and read it (it stays where it was for everyone else)
                note_open_ = n; note_at_ = at; note_t_ = now_;
                audio_.play(SFX_PAPER, 0.6f);
                found_note(n);
            } else cmd_.pickup_ctr++;
            reach_t_ = now_;
        }
        if (in_.light) cmd_.light_ctr++;
        if (in_.use_item && selected_ != ItemType::None) {
            if (is_weapon(selected_)) cmd_.attack_ctr++;
            else if (selected_ == ItemType::Flashlight) cmd_.light_ctr++;
            else if (selected_ == ItemType::Compass || selected_ == ItemType::Radio) {} // passive tools
            else {
                cmd_.use_item = (uint8_t)selected_; cmd_.use_ctr++; item_sound(selected_);
                if (selected_ != ItemType::NightVision) { use_anim_t_ = now_; use_anim_item_ = selected_; } // you see yourself drink it
            }
        }
    } else if (!v.multiplayer && (in_.accept || in_.interact)) {
        session_->request_respawn();
    }
}

// =================================================================== sandbox
namespace {
const char* SB_TABS[3] = {"ENTITIES", "ITEMS", "TOOLS"};
const int SB_TOOLS = 8;
}

void App::sandbox_input() {
    if (!session_->view().sandbox) { sb_open_ = false; return; }
    int count = sb_tab_ == 0 ? (int)EntityType::COUNT : sb_tab_ == 1 ? ITEM_COUNT - 1 : SB_TOOLS;
    if (in_.left) { sb_tab_ = (sb_tab_ + 2) % 3; sb_sel_ = 0; }
    if (in_.right) { sb_tab_ = (sb_tab_ + 1) % 3; sb_sel_ = 0; }
    if (in_.up) sb_sel_ = (sb_sel_ + count - 1) % count;
    if (in_.down) sb_sel_ = (sb_sel_ + 1) % count;
    if (in_.back) { sb_open_ = false; return; }
    if (!(in_.accept || in_.interact)) return;
    // (single player runs these right away; in multiplayer they go to the host)
    if (sb_tab_ == 0) {
        session_->sandbox(GameSim::SB_SPAWN_ENTITY, (uint8_t)sb_sel_, cmd_.yaw);
        if (!session_->view().multiplayer) feed_.push_back({std::string("SPAWNED ") + entity_name((EntityType)sb_sel_), now_});
    } else if (sb_tab_ == 1) {
        ItemType t = (ItemType)(sb_sel_ + 1);
        session_->sandbox(GameSim::SB_SPAWN_ITEM, (uint8_t)t, cmd_.yaw);
        feed_.push_back({std::string("SPAWNED ") + item_info(t).name, now_});
    } else {
        static const uint8_t ACT[SB_TOOLS] = {GameSim::SB_GOD, GameSim::SB_NOCLIP, GameSim::SB_AUTOSPAWN, GameSim::SB_FREEZE,
                                              GameSim::SB_CLEAR, GameSim::SB_HEAL, GameSim::SB_TO_EXIT, GameSim::SB_NEXT};
        session_->sandbox(ACT[sb_sel_], 0, cmd_.yaw);
        if (sb_sel_ == 5) feed_.push_back({"HEALED", now_});
        if (sb_sel_ == 7) sb_open_ = false;
    }
    if (feed_.size() > 5) feed_.erase(feed_.begin());
}

void App::draw_sandbox_menu() {
    const GameView& gv = session_->view();
    float s = ui(), W = (float)ren_.width, H = (float)ren_.height;
    float pw = 200 * s, ph = 136 * s, px = W - pw - 8 * s, py = 8 * s;
    ren_.rect(px, py, pw, ph, rgba(0, 0, 0, 0.75f));
    ren_.rect(px, py, pw, s, rgba(1, 0.85f, 0.4f, 0.8f));
    float tx = px + 4 * s;
    for (int t = 0; t < 3; t++) {
        uint32_t c = t == sb_tab_ ? rgba(1, 0.92f, 0.6f) : rgba(0.6f, 0.58f, 0.5f);
        tx += ren_.text(tx, py + 4 * s, s, SB_TABS[t], c) + 8 * s;
    }
    float y = py + 16 * s;
    const int VIS = 11; // rows that fit: the list scrolls with the selection
    int count = sb_tab_ == 0 ? (int)EntityType::COUNT : sb_tab_ == 1 ? ITEM_COUNT - 1 : SB_TOOLS;
    int first = std::clamp(sb_sel_ - VIS / 2, 0, std::max(0, count - VIS));
    auto row = [&](int i, const std::string& label, const std::string& value, Sprite icon) {
        if (i < first || i >= first + VIS) return;
        bool sel = i == sb_sel_;
        if (sel) ren_.rect(px + 2 * s, y - 2 * s, pw - 4 * s, 10 * s, rgba(0.9f, 0.8f, 0.4f, 0.18f));
        float x = px + 5 * s;
        if (icon != SPR_WHITE) { ren_.sprite(icon, x, y - 2 * s, 9 * s, 9 * s, rgba(1, 1, 1)); x += 11 * s; }
        ren_.text(x, y, s, label, sel ? rgba(1, 0.95f, 0.7f) : rgba(0.82f, 0.78f, 0.68f));
        if (!value.empty()) ren_.text(px + pw - 5 * s, y, s, value, value == "ON" ? rgba(0.5f, 1, 0.5f) : rgba(0.7f, 0.6f, 0.55f), 2);
        y += 10 * s;
    };
    if (sb_tab_ == 0) {
        for (int i = 0; i < (int)EntityType::COUNT; i++) row(i, entity_name((EntityType)i), "", SPR_WHITE);
    } else if (sb_tab_ == 1) {
        for (int i = 1; i < ITEM_COUNT; i++) row(i - 1, item_info((ItemType)i).name, is_gun((ItemType)i) ? "GUN" : "", item_sprite((ItemType)i));
        if (first > 0) ren_.text(px + pw - 6 * s, py + 16 * s, s, "^", rgba(1, 0.9f, 0.6f), 2);
        if (first + VIS < count) ren_.text(px + pw - 6 * s, py + ph - 20 * s, s, "V", rgba(1, 0.9f, 0.6f), 2);
    } else {
        const PlayerState& me = gv.me;
        row(0, "GOD MODE", gv.god ? "ON" : "OFF", SPR_WHITE);
        row(1, "NOCLIP", me.noclip ? "ON" : "OFF", SPR_WHITE);
        row(2, "AUTO SPAWNING", gv.auto_spawn ? "ON" : "OFF", SPR_WHITE);
        row(3, "FREEZE ENTITIES", gv.freeze ? "ON" : "OFF", SPR_WHITE);
        row(4, "CLEAR ALL ENTITIES", "", SPR_WHITE);
        row(5, "HEAL ME", "", SPR_WHITE);
        row(6, "GO TO NEAREST EXIT", "", SPR_WHITE);
        row(7, "NEXT LEVEL", "", SPR_WHITE);
    }
    ren_.text(px + pw / 2, py + ph - 9 * s, s, key_hint("ENTER: SPAWN   TAB: CLOSE", "CROSS: SPAWN   SELECT: CLOSE"), rgba(0.65f, 0.6f, 0.5f), 1);
    (void)H;
}

// =================================================================== HUD
void App::draw_fx_overlays(const ScreenFx& fx) {
    float W = (float)ren_.width, H = (float)ren_.height;
    if (fx.tint[3] > 0) ren_.rect(0, 0, W, H, rgba(fx.tint[0], fx.tint[1], fx.tint[2], fx.tint[3]));
    if (fx.grain > 0) {
        float ox = hash01(3, (int)(now_ * 30), 0, 1), oy = hash01(3, (int)(now_ * 30), 1, 1);
        ren_.tiled(SPR_NOISE, 0, 0, W, H, rgba(1, 1, 1, fx.grain * 0.3f), 128 * ui() * 0.5f, ox, oy);
    }
    if (fx.vignette > 0) {
        ren_.sprite(SPR_VIGNETTE, 0, 0, W, H, rgba(1, 1, 1, std::min(1.0f, fx.vignette)));
        if (fx.vignette > 0.6f) ren_.sprite(SPR_VIGNETTE, -W * 0.1f, -H * 0.1f, W * 1.2f, H * 1.2f, rgba(1, 1, 1, (fx.vignette - 0.6f) * 2.0f));
    }
    if (fx.red_flash > 0) ren_.sprite(SPR_VIGNETTE, 0, 0, W, H, rgba(0.8f, 0.05f, 0.02f, fx.red_flash * (cfg_.reduce_flashing ? 0.35f : 1.0f)));
    for (const auto& sp : fx.spiders) {
        float sz = sp.size * H;
        ren_.sprite(SPR_SPIDER, sp.x * W - sz / 2, sp.y * H - sz / 2, sz, sz, rgba(1, 1, 1, 0.95f), sp.rot);
    }
    if (fx.whisper_alpha > 0.01f && !fx.whisper.empty()) {
        float s = ui();
        float j = (hash01(9, (int)(now_ * 20), 0, 1) - 0.5f) * s;
        ren_.text(fx.wx * W + j, fx.wy * H, s * 1.5f, fx.whisper, rgba(0.9f, 0.85f, 0.85f, fx.whisper_alpha), 1);
    }
    if (fx.blackout > 0) ren_.rect(0, 0, W, H, rgba(0, 0, 0, fx.blackout));
}

void App::draw_hud(const GameView& v, const ScreenFx& fx) {
    float s = ui();
    float W = (float)ren_.width, H = (float)ren_.height;
    const PlayerState& me = v.me;
    bool pad = platform_is_vita() || in_.using_gamepad;

    if (me.alive) {
        // ----- held item, bottom right of the view (drawn first so the HUD sits on top)
        if (is_gun(selected_)) { // crosshair (the gun itself is a 3D view model now)
            ren_.rect(W / 2 - 4 * s, H / 2 - s * 0.5f, 3 * s, s, rgba(1, 1, 1, 0.8f));
            ren_.rect(W / 2 + 1 * s, H / 2 - s * 0.5f, 3 * s, s, rgba(1, 1, 1, 0.8f));
            ren_.rect(W / 2 - s * 0.5f, H / 2 - 4 * s, s, 3 * s, rgba(1, 1, 1, 0.8f));
            ren_.rect(W / 2 - s * 0.5f, H / 2 + 1 * s, s, 3 * s, rgba(1, 1, 1, 0.8f));
        }
        // compass: a needle toward the nearest exit door
        // compass (nerfed): only while you hold it, short range, a needle that won't sit still, no distance
        if (selected_ == ItemType::Compass && me.has(ItemType::Compass)) {
            if (now_ - compass_t_ > 2.0) {
                compass_t_ = now_;
                compass_ok_ = false;
                float best = 1e9f;
                int pcx = floor_to_int(me.pos.x / CELL), pcz = floor_to_int(me.pos.z / CELL);
                for (int cz = pcz - 16; cz <= pcz + 16; cz++)
                    for (int cx = pcx - 16; cx <= pcx + 16; cx++) {
                        ExitDoor d;
                        if (!v.world.exit_door(cx, cz, &d)) continue;
                        float dist = (d.pos - Vec2{me.pos.x, me.pos.z}).len();
                        if (dist < best) { best = dist; compass_to_ = d.pos; compass_ok_ = true; }
                    }
            }
            float cx = W / 2, cy = 22 * s, r = 12 * s;
            ren_.sprite(SPR_GLOW, cx - r * 1.4f, cy - r * 1.4f, r * 2.8f, r * 2.8f, rgba(0, 0, 0, 0.6f));
            if (compass_ok_) {
                Vec2 d = compass_to_ - Vec2{me.pos.x, me.pos.z};
                float ang = std::atan2(-d.x, -d.z) - cmd_.yaw; // relative to where you face
                float shake = 0.35f + clampf(1.0f - v.world.light_level(me.pos) * 2.0f, 0, 1) * 0.4f; // worse in the dark
                ang += (std::sin((float)now_ * 1.3f) * 0.6f + std::sin((float)now_ * 3.7f + 1.0f) * 0.4f) * shake;
                ren_.sprite(SPR_WHITE, cx - s * 0.75f, cy - r, 1.5f * s, 2 * r, rgba(0.5f, 0.5f, 0.5f, 0.8f), -ang);
                ren_.sprite(SPR_GLOW, cx + std::sin(-ang) * r - 3 * s, cy - std::cos(-ang) * r - 3 * s, 6 * s, 6 * s, rgba(0.4f, 1, 0.5f), 0, true);
                if (d.len() < 12.0f) ren_.text(cx, cy + r + 2 * s, s, "CLOSE", rgba(0.6f, 1, 0.65f, 0.85f), 1);
            } else {
                ren_.sprite(SPR_WHITE, cx - s * 0.75f, cy - r, 1.5f * s, 2 * r, rgba(0.6f, 0.6f, 0.6f), (float)now_ * 3.0f); // spinning: nothing near
                ren_.text(cx, cy + r + 2 * s, s, "...", rgba(0.7f, 0.7f, 0.7f, 0.7f), 1);
            }
        }
        // radio: static rises as something gets close
        if (me.has(ItemType::Radio)) {
            float nearest = 1e9f;
            for (const DrawEntity& e : v.ents) nearest = std::min(nearest, (e.pos - Vec2{me.pos.x, me.pos.z}).len());
            float sig = clampf(1.0f - nearest / 35.0f, 0, 1);
            if (sig > 0) {
                float ox = hash01(17, (int)(now_ * 30), 0, 1), oy = hash01(17, (int)(now_ * 30), 1, 1);
                ren_.tiled(SPR_NOISE, 0, 0, W, H, rgba(1, 1, 1, sig * sig * 0.18f), 128 * s * 0.5f, ox, oy);
            }
            float rx = W - 74 * s, ry = H - 62 * s;
            ren_.text(rx, ry, s, "RADIO", rgba(0.85f, 0.82f, 0.72f, 0.85f));
            for (int k = 0; k < 8; k++) {
                bool lit = k < (int)(sig * 8 + (hash01(19, (int)(now_ * 12), k, 1) - 0.5f) * 2 * sig);
                ren_.rect(rx + 32 * s + k * 4 * s, ry + 6 * s - k * 0.8f * s, 3 * s, 1 * s + k * 0.8f * s, lit ? rgba(1, 0.4f + 0.6f * (1 - sig), 0.2f, 0.9f) : rgba(0.3f, 0.3f, 0.3f, 0.6f));
            }
        }
        if (me.flash < 1.2f) ren_.rect(0, 0, W, H, rgba(1, 1, 0.95f, 1.0f - me.flash / 1.2f)); // flash bulb

        // ----- bars, bottom left
        float bx = 8 * s, by = H - 42 * s, bw = 64 * s, bh = 4 * s;
        { // a dark panel behind the vitals, with a thin warm rule on top
            bool lightbar = me.has(ItemType::Flashlight) || me.has(ItemType::NightVision);
            float ph = (lightbar ? 38.0f : 29.0f) * s;
            ren_.rect(bx - 5 * s, by - 6 * s, 122 * s, ph, rgba(0.02f, 0.02f, 0.02f, 0.42f));
            ren_.rect(bx - 5 * s, by - 6 * s, 122 * s, std::max(1.0f, 0.5f * s), rgba(0.95f, 0.82f, 0.5f, 0.3f));
        }
        auto bar = [&](float y, const char* name, float frac, uint32_t col, float shake) {
            float jx = shake > 0 ? (hash01(5, (int)(now_ * 25), (int)y, 1) - 0.5f) * shake * s * 2 : 0;
            frac = clampf(frac, 0, 1);
            bool low = frac < 0.25f;
            float pulse = low ? 0.55f + 0.45f * std::sin((float)now_ * 9.0f) : 1.0f; // low: it throbs
            ren_.text(bx + jx, y - 0.5f * s, s, name, low ? rgba(1, 0.55f, 0.45f, 0.95f) : rgba(0.85f, 0.82f, 0.72f, 0.85f));
            float x = bx + 46 * s + jx;
            ren_.rect(x - s, y - s, bw + 2 * s, bh + 2 * s, rgba(0.9f, 0.85f, 0.7f, 0.22f)); // frame
            ren_.rect(x, y, bw, bh, rgba(0, 0, 0, 0.7f));
            uint8_t a = (uint8_t)((col & 0xff) * pulse);
            ren_.rect(x, y, bw * frac, bh, (col & 0xffffff00u) | a);
            ren_.rect(x, y, bw * frac, bh * 0.4f, rgba(1, 1, 1, 0.16f * pulse)); // a little shine on top
            for (int k = 1; k < 10; k++) ren_.rect(x + bw * k / 10.0f, y, std::max(1.0f, 0.5f * s), bh, rgba(0, 0, 0, 0.35f)); // ticks
        };
        bar(by, "HEALTH", me.health / 100, rgba(0.85f, 0.2f, 0.15f, 0.9f), 0);
        bar(by + 9 * s, "STAMINA", me.stamina, me.exhausted ? rgba(0.7f, 0.3f, 0.2f, 0.9f) : (me.boost > 0 ? rgba(0.4f, 1, 0.3f, 0.9f) : rgba(0.95f, 0.85f, 0.5f, 0.9f)), 0);
        bar(by + 18 * s, "SANITY", me.sanity / 100, rgba(0.6f, 0.45f, 0.95f, 0.9f), me.sanity < 30 ? (30 - me.sanity) / 30 : 0);
        if (me.has(ItemType::Flashlight) || me.has(ItemType::NightVision)) bar(by + 27 * s, "LIGHT", me.battery, me.light_on ? rgba(1, 0.97f, 0.8f, 0.9f) : rgba(0.6f, 0.6f, 0.55f, 0.7f), 0);
        // active effects
        std::string fxline;
        char buf[48];
        if (me.boost > 0) { std::snprintf(buf, sizeof buf, "ENERGY %.0f  ", std::ceil(me.boost)); fxline += buf; }
        if (me.lucky > 0) { std::snprintf(buf, sizeof buf, "LUCKY %.0f  ", std::ceil(me.lucky)); fxline += buf; }
        if (me.slow > 0) { std::snprintf(buf, sizeof buf, "SLOW %.0f  ", std::ceil(me.slow)); fxline += buf; }
        if (!fxline.empty()) ren_.text(bx, by - 11 * s, s, fxline, rgba(0.6f, 1, 0.6f, 0.9f));

        // ----- hotbar, bottom right
        std::vector<ItemType> have = owned();
        float sz = 18 * s, gap = 3 * s;
        { // a long inventory shrinks to fit beside the vitals panel instead of running over it
            float room = W - (bx + 124 * s) - 6 * s;
            if (!have.empty() && have.size() * (sz + gap) > room) { sz = std::max(9 * s, room / have.size() - gap); gap = std::min(gap, sz * 0.15f); }
        }
        float hx = W - have.size() * (sz + gap) - 6 * s, hy = H - sz - 8 * s;
        for (size_t i = 0; i < have.size(); i++) {
            ItemType t = have[i];
            float x = hx + i * (sz + gap);
            bool sel = t == selected_;
            ren_.rect(x - (sel ? s : 0), hy - (sel ? s : 0), sz + (sel ? 2 * s : 0), sz + (sel ? 2 * s : 0), sel ? rgba(1, 0.85f, 0.45f, 0.85f) : rgba(0, 0, 0, 0.5f));
            ren_.rect(x, hy, sz, sz, rgba(0.05f, 0.05f, 0.05f, 0.75f));
            ren_.sprite(item_sprite(t), x + s, hy + s, sz - 2 * s, sz - 2 * s, rgba(1, 1, 1));
            // 1.6: the key number sits on a tab above the slot and the count has its own backing, so neither
            // covers the icon (they used to overlap it, and each other, at small sizes)
            if (!item_info(t).tool && me.inv[(int)t] > 1) {
                std::string n = std::to_string(me.inv[(int)t]);
                float tw = (6.0f * n.size() + 2) * s;
                ren_.rect(x + sz - tw, hy + sz - 8 * s, tw, 8 * s, rgba(0, 0, 0, 0.8f));
                ren_.text(x + sz - s, hy + sz - 7 * s, s, n, rgba(1, 1, 1), 2);
            }
            if (!pad && i < 9) {
                ren_.rect(x + sz * 0.5f - 4 * s, hy - 9 * s, 8 * s, 8 * s, rgba(0, 0, 0, sel ? 0.85f : 0.55f));
                ren_.text(x + sz * 0.5f, hy - 8 * s, s, std::to_string(i + 1), sel ? rgba(1, 0.85f, 0.45f) : rgba(1, 1, 1, 0.7f), 1);
            }
        }
        if (selected_ != ItemType::None) {
            const ItemInfo& info = item_info(selected_);
            std::string use = pad ? (platform_is_vita() ? "SQUARE" : "X") : "CLICK";
            ren_.text(W - 6 * s, hy - 29 * s, s, info.name, rgba(1, 0.92f, 0.7f), 2);
            ren_.text(W - 6 * s, hy - 20 * s, s, use + ": " + (selected_ == ItemType::Crowbar ? "SWING" : is_gun(selected_) ? (selected_ == ItemType::Rifle ? "HOLD TO FIRE" : "SHOOT")
  : selected_ == ItemType::Flashlight ? "LIGHT" : selected_ == ItemType::Compass ? "HOLD IT" : selected_ == ItemType::Radio ? "ALWAYS ON"
  : (selected_ == ItemType::Firesalt || selected_ == ItemType::FlashBulb || selected_ == ItemType::MusicBox) ? "THROW"
  : selected_ == ItemType::GlowStick ? "DROP" : selected_ == ItemType::NightVision ? (me.nv_on ? "TURN OFF" : "TURN ON")
  : selected_ == ItemType::Chalk ? "MARK THE FLOOR" : "USE"),
                      rgba(0.8f, 0.76f, 0.65f, 0.85f), 2);
        }

        // ----- pick-up prompt (same rules as the sim: level items + dropped props)
        ItemType t = ItemType::None;
        float best = PICKUP_RANGE;
        int pcx = floor_to_int(me.pos.x / CELL), pcz = floor_to_int(me.pos.z / CELL);
        for (int cz = pcz - 1; cz <= pcz + 1; cz++)
            for (int cx = pcx - 1; cx <= pcx + 1; cx++) {
                ItemType it = v.world.item(cx, cz);
                if (it == ItemType::None || (v.picked && v.picked->count(World::item_id(cx, cz)))) continue;
                if (v.world.decked() && std::fabs(v.world.item_y(cx, cz) - (me.pos.y - me.jump)) > 1.6f) continue; // (another deck)
                float d = (v.world.item_pos(cx, cz) - Vec2{me.pos.x, me.pos.z}).len();
                if (d < best) { best = d; t = it; }
            }
        for (const DrawProp& p : v.props) {
            if (p.kind != PropKind::Item) continue;
            float d = (p.pos - Vec2{me.pos.x, me.pos.z}).len();
            if (d < best) { best = d; t = p.item; }
        }
        // objective things take priority (same as the sim)
        std::string obj_prompt;
        for (const DrawProp& p : v.props) {
            float d = (p.pos - Vec2{me.pos.x, me.pos.z}).len();
            // 1.6: prompts use the objective's own words ("PICK UP THE TOKEN", "RESTART THE PUMP")
            if ((p.kind == PropKind::Tape || p.kind == PropKind::Key) && d < PICKUP_RANGE) obj_prompt = "PICK UP THE " + objective_label(v.objective);
            if (p.kind == PropKind::Breaker && d < 1.7f && p.life < 0.5f) {
                std::string l = objective_label(v.objective);
                obj_prompt = (l == "PUMP" ? "RESTART THE " : l == "VALVE" ? "OPEN THE " : l == "GENERATOR" ? "START THE " : "SWITCH ON THE ") + l;
            }
        }
        for (const DrawEntity& e : v.ents) // a M.E.G. official close by
            if ((e.type == EntityType::MegMedic || e.type == EntityType::MegScout) && (e.pos - Vec2{me.pos.x, me.pos.z}).len() < 2.2f)
                obj_prompt = e.type == EntityType::MegMedic ? "TALK TO THE M.E.G. MEDIC" : "TALK TO THE M.E.G. SCOUT";
        // 1.3: notes, doors and drawers (when there's nothing to pick up closer)
        std::string use_prompt, use_sub;
        if (obj_prompt.empty() && !note_open_) {
            if (note_in_front(v, nullptr)) use_prompt = "READ NOTE";
            else if (best > 1.0f) {
                Furn f;
                if (furniture_in_front(v.world, me, true, f, 1.7f)) {
                    uint32_t id = World::door_id(f);
                    bool open = v.world.door_open(id);
                    if (!open && v.world.door_jammed(f)) {
                        use_prompt = me.has(ItemType::Crowbar) ? "PRY THE DOOR OPEN" : "TRY THE DOOR";
                        use_sub = me.has(ItemType::Crowbar) ? "IT'S STUCK. THE CROWBAR SHOULD DO IT" : "IT LOOKS STUCK";
                    } else use_prompt = open ? "CLOSE THE DOOR" : "OPEN THE DOOR";
                } else if (furniture_in_front(v.world, me, false, f, 1.3f)) {
                    const char* what = "SEARCH";
                    switch (f.kind) {
                        case FurnKind::Fridge: what = "LOOK IN THE FRIDGE"; break;
                        case FurnKind::Locker: what = "OPEN THE LOCKER"; break;
                        case FurnKind::Crate: what = "OPEN THE CRATE"; break;
                        case FurnKind::Boxes: what = "LOOK THROUGH THE BOXES"; break;
                        case FurnKind::Wardrobe: what = "OPEN THE WARDROBE"; break;
                        case FurnKind::Desk: case FurnKind::Reception: what = "CHECK THE DRAWERS"; break;
                        default: what = "SEARCH THE DRAWERS"; break;
                    }
                    if (v.searched && v.searched->count(World::furn_id(f))) { use_prompt = what; use_sub = "ALREADY SEARCHED"; }
                    else use_prompt = what;
                }
            }
        }
        if (!obj_prompt.empty()) {
            std::string key = pad ? (platform_is_vita() ? "CROSS" : "A") : "E";
            ren_.rect(W / 2 - s, H / 2 - s, 2 * s, 2 * s, rgba(1, 1, 1, 0.8f));
            ren_.text(W / 2, H * 0.60f, s, key + "  " + obj_prompt, rgba(0.7f, 0.9f, 1.0f), 1);
        } else if (!use_prompt.empty()) {
            std::string key = pad ? (platform_is_vita() ? "CROSS" : "A") : "E";
            bool done = use_sub == "ALREADY SEARCHED";
            ren_.rect(W / 2 - s, H / 2 - s, 2 * s, 2 * s, rgba(1, 1, 1, done ? 0.4f : 0.8f));
            ren_.text(W / 2, H * 0.60f, s, key + "  " + use_prompt, done ? rgba(0.7f, 0.68f, 0.6f, 0.7f) : rgba(1, 0.97f, 0.88f), 1);
            if (!use_sub.empty()) ren_.text(W / 2, H * 0.60f + 9 * s, s, use_sub, rgba(0.75f, 0.72f, 0.62f, 0.8f), 1);
        } else if (t != ItemType::None) {
            std::string key = pad ? (platform_is_vita() ? "CROSS" : "A") : "E";
            ren_.rect(W / 2 - s, H / 2 - s, 2 * s, 2 * s, rgba(1, 1, 1, 0.8f));
            ren_.text(W / 2, H * 0.60f, s, key + "  PICK UP " + item_info(t).name, rgba(1, 0.95f, 0.75f), 1);
            ren_.text(W / 2, H * 0.60f + 9 * s, s, item_info(t).blurb, rgba(0.75f, 0.72f, 0.62f, 0.8f), 1);
        }
        // ----- personal messages ("PICKED UP ...", "CAN'T CARRY MORE ...")
        if (v.toast_seq != toast_seq_) { toast_seq_ = v.toast_seq; toast_ = v.toast; toast_t_ = now_; }
        double ta = now_ - toast_t_;
        if (ta < 2.5 && !toast_.empty()) ren_.text(W / 2, H * 0.70f, s, toast_, rgba(0.9f, 1, 0.8f, (float)std::min(1.0, 2.5 - ta)), 1);

        // ----- 1.3: the nearest thing the objective needs: a marker on the screen edge with how far it is
        // (only once you're within earshot of it, so you still have to look around)
        if (!v.objective.done && v.objective.type != ObjType::None && v.objective.type != ObjType::Survive) {
            const DrawProp* goal = nullptr;
            float gd = 60.0f; // (1.6: they're spread further out now)
            for (const DrawProp& p : v.props) {
                bool want = p.kind == PropKind::Tape || p.kind == PropKind::Key || (p.kind == PropKind::Breaker && p.life < 0.5f);
                if (!want) continue;
                float d = (p.pos - Vec2{me.pos.x, me.pos.z}).len();
                if (d < gd) { gd = d; goal = &p; }
            }
            if (goal && gd > 2.2f) {
                Vec2 d = goal->pos - Vec2{me.pos.x, me.pos.z};
                float ang = std::remainder(std::atan2(-d.x, -d.z) - cmd_.yaw, 2 * PI); // 0 = ahead, + = left
                float r = 14 * s;
                float cx = W / 2 - std::sin(ang) * W * 0.30f, cy = H * 0.15f + (std::fabs(ang) > 1.6f ? r : 0);
                float pulse = 0.65f + 0.35f * std::sin((float)now_ * 4.0f);
                std::string what_s = objective_label(v.objective); // 1.6: the same name the objective uses
                const char* what = what_s.c_str();
                ren_.sprite(SPR_GLOW, cx - r, cy - r, 2 * r, 2 * r, rgba(0.5f, 0.85f, 1.0f, 0.25f * pulse));
                ren_.rect(cx - 1.5f * s, cy - 1.5f * s, 3 * s, 3 * s, rgba(0.7f, 0.95f, 1.0f, 0.9f));
                char buf[32];
                std::snprintf(buf, sizeof buf, "%s %dM%s", what, (int)gd, std::fabs(ang) > 1.6f ? " (BEHIND)" : "");
                float tw = ren_.text_w(s, buf); // 1.6: a dark backing so it reads on the white tiles of the Poolrooms
                ren_.rect(cx - tw * 0.5f - 3 * s, cy + 3.5f * s, tw + 6 * s, 10 * s, rgba(0, 0, 0, 0.6f));
                ren_.text(cx, cy + 5 * s, s, buf, rgba(0.7f, 0.92f, 1.0f, 0.95f), 1);
            }
        }
    }
    if (note_open_ && !paused_) draw_note(note_open_);

    // ----- level title when you arrive
    double lt = now_ - level_title_t_;
    if (lt < 6.0 && !paused_) {
        float a = (float)std::min(std::min(lt / 1.0, 1.0), (6.0 - lt) / 1.5);
        const LevelInfo& li = v.world.info();
        ren_.text(W / 2, H * 0.26f, s * 3, li.code, rgba(0.95f, 0.9f, 0.7f, a), 1);
        ren_.text(W / 2, H * 0.26f + 26 * s, s * 1.5f, li.name, rgba(0.85f, 0.8f, 0.6f, a * 0.9f), 1);
        ren_.text(W / 2, H * 0.26f + 40 * s, s, diff_info(v.world.difficulty()).name, rgba(0.75f, 0.45f, 0.35f, a * 0.8f), 1);
    }

    // ----- event feed, top right (top left in multiplayer is the player list)
    for (size_t i = 0; i < feed_.size(); i++) {
        float a = clampf(6.0f - (float)(now_ - feed_[i].t), 0, 1);
        if (a <= 0) continue;
        ren_.text(W - 8 * s, (cfg_.camcorder ? 28 * s : 8 * s) + i * 9 * s, s, feed_[i].text, rgba(0.9f, 0.85f, 0.7f, a * 0.9f), 2);
    }
    if (v.multiplayer)
        for (size_t i = 0; i < v.roster.size(); i++) {
            bool talk = v.roster[i].find("(TALKING)") != std::string::npos;
            ren_.text(8 * s, 8 * s + i * 9 * s, s, v.roster[i], talk ? rgba(0.6f, 1.0f, 0.6f, 0.95f) : rgba(0.8f, 0.78f, 0.7f, 0.7f));
        }
#if IRIS_VOICE
    if (v.multiplayer && cfg_.voice && audio_.mic_ok()) { // 1.3: your mic, bottom left
        bool live = now_ - talking_t_ < 0.25;
        std::string m = live ? "MIC LIVE" : (cfg_.open_mic ? "OPEN MIC" : key_hint("HOLD V TO TALK", "HOLD V TO TALK"));
        ren_.text(8 * s, H - 30 * s, s, m, live ? rgba(0.55f, 1.0f, 0.55f, 0.95f) : rgba(0.7f, 0.68f, 0.6f, 0.45f));
        if (live) ren_.sprite(SPR_GLOW, 2 * s, H - 34 * s, 8 * s, 8 * s, rgba(0.3f, 1.0f, 0.3f, 0.6f));
    }
#endif
    float oy = 8 * s + (v.multiplayer ? v.roster.size() * 9 * s + 4 * s : 0);
    if (session_->sim() && session_->sim()->sandbox) {
        GameSim* sim = session_->sim();
        std::string tag = "SANDBOX";
        if (sim->god) tag += "  GOD";
        if (me.noclip) tag += "  NOCLIP";
        ren_.text(8 * s, oy, s, tag + "  -  " + key_hint("TAB", "SELECT") + ": SPAWN MENU", rgba(1, 0.85f, 0.4f, 0.8f));
        oy += 12 * s;
    }
    // ----- objective + perks, top left
    if (v.objective.type != ObjType::None) {
        const Objective& o = v.objective;
        const PerkInfo& pk = perk_info(o.reward);
        std::string l2 = o.done ? std::string("FIND THE EXIT WHEN YOU'RE READY") : objective_text(o);
        std::string l3 = std::string(o.done ? "GOT: " : "REWARD: ") + pk.name + "  " + pk.text;
        float bw = std::max(ren_.text_w(s, l2), ren_.text_w(s, l3)) + 8 * s;
        ren_.rect(6 * s, oy - 3 * s, bw, 30 * s, rgba(0, 0, 0, 0.72f)); // (1.6: darker: readable on the bright levels too)
        ren_.text(9 * s, oy, s, o.done ? "OBJECTIVE COMPLETE" : "OBJECTIVE", o.done ? rgba(0.5f, 1, 0.55f, 0.9f) : rgba(0.95f, 0.8f, 0.45f, 0.9f));
        ren_.text(9 * s, oy + 9 * s, s, l2, rgba(0.95f, 0.93f, 0.85f, 0.9f));
        ren_.text(9 * s, oy + 18 * s, s, l3, rgba(0.6f, 0.85f, 1.0f, 0.75f));
        oy += 32 * s;
    }
    std::string perks;
    for (int k = 0; k < PERK_COUNT; k++)
        if (me.perks[k]) perks += std::string(perks.empty() ? "" : "  ") + perk_info((Perk)k).name + (me.perks[k] > 1 ? " X" + std::to_string(me.perks[k]) : "");
    if (!perks.empty()) ren_.text(9 * s, oy, s, perks, rgba(0.6f, 0.85f, 1.0f, 0.6f));
    // name tags over other players
    for (const DrawPlayer& p : v.others) {
        float sx, sy;
        float d = (p.pos - me.pos).len();
        if (d < 25 && ren_.project(p.pos + Vec3{0, 2.0f, 0}, sx, sy) && !v.world.segment_blocked({me.pos.x, me.pos.z}, {p.pos.x, p.pos.z}))
            ren_.text(sx, sy, s, p.alive ? p.name : p.name + " (DOWN)", rgba(1, 1, 1, clampf(1.5f - d / 25, 0, 0.9f)), 1);
    }

    // ----- dead
    if (!me.alive) {
        if (death_t_ < 0) death_t_ = now_;
        float dt = (float)(now_ - death_t_);
        float a = clampf(dt / 1.4f, 0, 1), ta = clampf((dt - 0.7f) / 0.8f, 0, 1);
        ren_.rect(0, 0, W, H, rgba(0.06f, 0, 0, 0.7f * a));
        ren_.sprite(SPR_VIGNETTE, -W * 0.1f, -H * 0.1f, W * 1.2f, H * 1.2f, rgba(0.6f, 0.02f, 0.02f, 0.8f * a));
        ren_.text(W / 2, H * 0.38f - 16 * s, s, "Y O U   D I E D", rgba(0.75f, 0.7f, 0.65f, 0.8f * ta), 1);
        ren_.text(W / 2, H * 0.38f, s * 2, death_text(me.cause), rgba(0.95f, 0.3f, 0.25f, ta), 1);
        std::string sub = v.multiplayer ? "RESPAWNING IN " + std::to_string((int)std::ceil(std::max(0.0f, v.respawn_t)))
                                        : key_hint("PRESS ENTER TO TRY AGAIN", platform_is_vita() ? "PRESS CROSS TO TRY AGAIN" : "PRESS A TO TRY AGAIN");
        float sa = clampf((dt - 1.4f) / 0.6f, 0, 1);
        ren_.text(W / 2, H * 0.38f + 24 * s, s, sub, rgba(0.85f, 0.8f, 0.7f, sa), 1);
        ren_.text(W / 2, H * 0.38f + 34 * s, s, "YOUR THINGS ARE WHERE YOU FELL", rgba(0.6f, 0.55f, 0.5f, sa), 1);
    } else death_t_ = -1;
    // ----- the end: someone walked out through TH3 3ND
    if (v.escaped) {
        float t = v.won_t;
        float a = clampf(t / 2.5f, 0, 1), ta = clampf((t - 1.5f) / 1.5f, 0, 1), sa = clampf((t - 3.5f) / 1.0f, 0, 1);
        ren_.rect(0, 0, W, H, rgba(0.92f, 0.92f, 0.9f, a));
        ren_.sprite(SPR_GLOW, W * 0.2f, H * 0.1f, W * 0.6f, H * 0.8f, rgba(1, 1, 1, 0.5f * a), 0, true);
        ren_.text(W / 2, H * 0.34f, s * 3, "Y O U   M A D E   I T   O U T", rgba(0.12f, 0.12f, 0.12f, ta), 1);
        ren_.text(W / 2, H * 0.34f + 28 * s, s, "THROUGH EVERY LEVEL, PAST TH3 SH4DY GR3Y, OUT THE OTHER SIDE.", rgba(0.25f, 0.25f, 0.25f, ta), 1);
        ren_.text(W / 2, H * 0.34f + 40 * s, s, "OR THAT'S WHAT THE LAST LEVEL WANTS YOU TO THINK.", rgba(0.3f, 0.3f, 0.3f, ta), 1); // (1.6.1: THE END is a trap level on the wiki)
        char buf[96];
        std::snprintf(buf, sizeof buf, "OBJECTIVES COMPLETED THIS RUN: %u", (unsigned)session_->view().objective.have);
        std::string sub = v.multiplayer ? "BACK TO THE M.E.G. BASE IN " + std::to_string(std::max(0, (int)std::ceil(14.0f - t)))
                                        : key_hint("PRESS ENTER TO RETURN TO THE MENU", "PRESS CROSS TO RETURN TO THE MENU");
        ren_.text(W / 2, H * 0.34f + 62 * s, s, sub, rgba(0.2f, 0.2f, 0.2f, sa * (0.6f + 0.4f * std::sin((float)now_ * 3.0f))), 1);
        (void)buf;
    }
    // ----- the lobby
    if (v.world.id() == LevelId::Hub && v.multiplayer && !v.escaped && me.alive) {
        std::string l = v.host ? key_hint("LOBBY: PRESS ESC TO PICK A LEVEL AND START THE RUN", "LOBBY: PRESS START TO PICK A LEVEL")
                               : "LOBBY: WAITING FOR THE HOST TO START THE RUN";
        ren_.rect(W / 2 - ren_.text_w(s, l) / 2 - 6 * s, H * 0.18f - 4 * s, ren_.text_w(s, l) + 12 * s, 13 * s, rgba(0, 0, 0, 0.55f));
        ren_.text(W / 2, H * 0.18f, s, l, rgba(0.9f, 0.85f, 0.6f, 0.9f), 1);
    }
    if (cfg_.show_fps || debug_) {
        char buf[96];
        if (v.multiplayer) std::snprintf(buf, sizeof buf, "%.0f FPS  %d DRAWS  PING %.0f MS", fps_, ren_.draw_calls(), v.ping_ms);
        else std::snprintf(buf, sizeof buf, "%.0f FPS  %d DRAWS  %.0f,%.0f", fps_, ren_.draw_calls(), me.pos.x, me.pos.z);
        ren_.text(W / 2, 4 * s, s, buf, rgba(0.6f, 1, 0.6f, 0.8f), 1);
    }
    if (sb_open_) draw_sandbox_menu();
    if (dev_open_) draw_dev_menu();
    (void)fx;
}

void App::draw_game(bool overlay_menu) {
    const GameView& v = session_->view();
    // level changes: one "entering" frame first (texture generation takes a moment), then load
    if (v.epoch != epoch_) {
        if (!needs_load_) {
            needs_load_ = true;
            ren_.begin_2d();
            ren_.rect(0, 0, (float)ren_.width, (float)ren_.height, rgba(0, 0, 0, 1));
            ren_.text(ren_.width / 2.0f, ren_.height / 2.0f, ui() * 2, std::string("ENTERING ") + v.world.info().code, rgba(0.9f, 0.85f, 0.7f), 1);
            static const char* TIPS[] = {
                "HOUNDS HEAR YOU. CROUCH, OR STARE THEM DOWN",
                "DON'T LOOK AT THE SMILE FOR TOO LONG",
                "BACTERIA TURN SLOWLY. CORNERS ARE YOUR FRIENDS",
                "WANDERERS LEFT CAMPS BEHIND. THEY LEFT SUPPLIES TOO",
                "CHALK THE FLOOR SO YOU STOP WALKING IN CIRCLES",
                "THE EXIT IS ALWAYS IN A WALL. LOOK FOR THE GREEN SIGN",
                "OBJECTIVES MAKE YOU STRONGER FOR THE WHOLE RUN",
                "A MUSIC BOX BUYS YOU TWENTY SECONDS",
                "MEMORY JUICE MAKES YOU FAST AND UNKILLABLE. THEN IT KILLS YOU",
                "FLASH BULBS STUN EVERYTHING THAT SEES THEM. INCLUDING YOU",
                "NIGHT VISION AND THE FLASHLIGHT SHARE ONE BATTERY",
            };
            const int nt = (int)(sizeof(TIPS) / sizeof(TIPS[0]));
            ren_.text(ren_.width / 2.0f, ren_.height / 2.0f + 22 * ui(), ui(), std::string("TIP: ") + TIPS[(v.epoch * 7 + 3) % (uint32_t)nt], rgba(0.65f, 0.62f, 0.55f), 1);
            ren_.end_2d();
            return;
        }
        needs_load_ = false;
        epoch_ = v.epoch;
        ren_.set_world(v.world);
        level_title_t_ = now_;
        stage(std::string("level ") + v.world.info().number + " meshes");
        ren_.update_chunks(v.world, v.me.pos + Vec3{0, v.me.eye_height(), 0}, -1);
        std::printf("[iris] level %s loaded\n", v.world.info().number);
        stage(std::string("level ") + v.world.info().number + " playing");
    }
    ren_.set_world(v.world); // no-op unless something else (a menu) changed it

    float a = v.alpha;
    Vec3 pos = v.me_prev.pos + (v.me.pos - v.me_prev.pos) * a;
    float eye_h = lerpf(v.me_prev.eye_height(), v.me.eye_height(), a);
    float bob = lerpf(v.me_prev.bob, v.me.bob, a);
    float bob_amp = cfg_.head_bob ? clampf(v.me.speed / WALK_SPEED, 0, 1.5f) * (1.0f - v.me.crouch * 0.5f) : 0;
    Vec2 right = yaw_right(cmd_.yaw);
    float side = std::cos(bob * 0.5f) * 0.022f * bob_amp;
    Camera cam;
    cam.eye = pos + Vec3{right.x * side, eye_h + std::sin(bob) * 0.03f * bob_amp, right.z * side};
    if (!v.me.alive) cam.eye.y = 0.35f; // you're on the floor
    cam.yaw = cmd_.yaw;
    cam.pitch = cmd_.pitch;

    ScreenFx fx = compute_fx(v.me, cam.eye, cam.yaw, (float)now_, (int)v.epoch * 7919 + v.my_id);
    if (!overlay_menu || session_->view().multiplayer) update_audio(v, cam.eye, cam.yaw);
    if (v.multiplayer) update_voice(v, cam.eye, cam.yaw);
    else audio_.stop_loops();
    cam.roll = fx.roll;
    cam.fov_deg = (devcam_fov_ > 0 ? devcam_fov_ : cfg_.fov) + fx.fov_add;
    float fog = fx.fog_mult * v.dev_fog; // (1.6: the dev menu's fog, from the host)
    const LevelInfo& li = v.world.info();
    bool dark = li.dark || li.ambient[0] < 0.15f;
    if (li.dark) fog *= 1.0f + 0.06f * std::sin((float)now_ * 7.3f) * std::sin((float)now_ * 2.1f);
    // a flashlight lets you see further into the dark
    float flick = v.me.battery < 0.15f ? (hash01(4, (int)(now_ * 14), 0, 1) < 0.25f ? 0.2f : 1.0f) : 1.0f;
    if (v.me.light_on && dark) fog *= li.dark ? 0.55f : 0.8f;
    if (v.me.nv_on && v.me.alive) fog *= 0.35f; // night vision sees through the dark

    ren_.update_chunks(v.world, cam.eye, rs_.chunk_builds_per_frame);
    static const std::unordered_set<uint32_t> none;
    const float nightk = v.world.darkness(v.level_time);
    ren_.set_darkness(nightk);
    if ((nightk > 0.5f) != night_shown_ && v.world.darkness(0) == 0) { // tell everyone when the light changes
        night_shown_ = nightk > 0.5f;
        if (v.level_time > 2) feed_.push_back({night_shown_ ? (v.world.id() == LevelId::TSG0 ? "IT'S NIGHT. HIDE." : "NIGHT FALLS") : "THE SUN IS UP", now_});
    }
    ren_.set_searched(v.searched);
    ren_.set_objective_label(objective_label(v.objective));
    const std::vector<DrawPlayer>* others = &v.others;
    std::vector<DrawPlayer> with_puppet;
    // 1.5: emotes (dancing, waving...) pull the camera out behind you so you can see yourself doing it
    third_person_ = (v.me.alive && v.me.emote != 0 && v.me.emote_t < 8.0f) || (devcam_third_ && !freecam_);
    if (third_person_) {
        with_puppet = v.others;
        DrawPlayer self{v.my_id, v.me.pos, v.me.yaw, v.me.crouch, v.me.bob, true, cfg_.name, v.me.light_on};
        self.held = (uint8_t)selected_; self.emote = v.me.emote; self.emote_t = v.me.emote_t; self.use_t = v.me.use_t; self.speed = v.me.speed;
        with_puppet.push_back(self);
        others = &with_puppet;
        // the camera: behind and above, swinging slowly round, pulled in if a wall's in the way
        float ang = devcam_third_ && v.me.emote == 0 ? cmd_.yaw : cmd_.yaw + 0.6f + std::sin((float)v.me.emote_t * 0.4f) * 0.5f;
        Vec2 back = yaw_forward(ang) * -1.0f;
        Vec2 at{v.me.pos.x, v.me.pos.z};
        float dist = 2.8f;
        while (dist > 0.8f && v.world.segment_blocked(at, at + back * (dist + 0.3f))) dist -= 0.2f;
        cam.eye = Vec3{at.x + back.x * dist, v.me.pos.y + 1.55f, at.z + back.z * dist};
        cam.yaw = ang;
        cam.pitch = devcam_third_ && v.me.emote == 0 ? cmd_.pitch * 0.6f - 0.15f : -0.22f;
    }
    if (freecam_) { // 1.6 dev: free camera (you see yourself standing there)
        if (with_puppet.empty()) with_puppet = v.others;
        DrawPlayer self{v.my_id, v.me.pos, v.me.yaw, v.me.crouch, v.me.bob, true, cfg_.name, v.me.light_on};
        self.held = (uint8_t)selected_; self.speed = v.me.speed;
        with_puppet.push_back(self);
        others = &with_puppet;
        cam.eye = freecam_pos_;
        cam.yaw = cmd_.yaw; cam.pitch = cmd_.pitch;
    }
    if (!dev_.puppet.empty()) { // dev: a stand-in player to look at (animations, crouching, holding things)
        with_puppet = v.others;
        Vec2 f = yaw_forward(cmd_.yaw);
        DrawPlayer d{3, Vec3{v.me.pos.x + f.x * 2.6f, v.me.pos.y, v.me.pos.z + f.z * 2.6f}, cmd_.yaw + PI * 0.75f, 0, 0, true, "PUPPET"};
        const std::string& pp = dev_.puppet;
        bool moving = pp == "walk" || pp == "run" || pp == "crouchwalk";
        float spd = pp == "run" ? 5.0f : (pp == "crouchwalk" ? 1.3f : 2.4f);
        d.speed = moving ? spd : 0.0f;
        d.anim = moving ? (float)now_ * spd * (pp == "run" ? 2.6f : 3.2f) : 0.0f;
        d.crouch = (pp == "crouch" || pp == "crouchwalk") ? 1.0f : 0.0f;
        if (pp == "dance") { d.emote = 4; d.emote_t = (float)std::fmod(now_, 8.0); }
        if (pp == "wave") { d.emote = 1; d.emote_t = (float)std::fmod(now_, 8.0); }
        if (pp == "gun") d.held = (uint8_t)ItemType::Shotgun;
        if (pp == "light") d.light_on = true;
        with_puppet.push_back(d);
        others = &with_puppet;
    }
    ren_.draw_world(v.world, cam, (float)now_, fog, v.picked ? *v.picked : none, v.ents, *others, v.props, fx.phantoms);
    if (!overlay_menu || v.multiplayer) // 1.3: doors creak open and thud shut where they are
        for (const Renderer::DoorEvent& e : ren_.door_events())
            play_at(e.opening ? SFX_DOOR_OPEN : SFX_DOOR_CLOSE, e.pos, 0.75f, cam.eye, cam.yaw, v.world, 0.92f + hash01((uint32_t)(e.pos.x * 10), (int)(e.pos.z * 10), 0, 3) * 0.16f);
    ren_.night_dim(nightk * (v.world.id() == LevelId::TSG0 ? 0.8f : 0.55f));
    ren_.post_warp(fx.wobble, fx.ghost, (float)now_);
    // what's in your hands, in 3D
    if (v.me.alive && dev_.hud && !screenshot_mode_ && !freecam_) {
        ViewModel vm;
        if (is_weapon(selected_)) vm.item = selected_;
        else if (v.me.light_on) vm.item = ItemType::Flashlight;
        vm.light_on = v.me.light_on;
        vm.bob = v.me.bob;
        vm.kick = is_gun(selected_) ? clampf(1.0f - v.me.swing / 0.15f, 0, 1) : 0.0f;
        vm.swing = selected_ == ItemType::Crowbar && v.me.swing < 0.35f ? v.me.swing / 0.35f : 0.0f;
        float dyaw = std::remainder(cmd_.yaw - vm_last_yaw_, 2 * PI);
        vm_last_yaw_ = cmd_.yaw;
        vm_sway_ = lerpf(vm_sway_, clampf(dyaw * 0.6f, -0.03f, 0.03f), std::min(1.0f, (float)frame_dt_ * 10.0f));
        vm.sway_x = vm_sway_;
        vm.sway_y = -std::fabs(std::sin(v.me.bob * 0.5f)) * 0.01f * std::min(1.0f, v.me.speed / WALK_SPEED);
        vm.light = v.world.light_level(cam.eye) * 0.8f + 0.3f + (v.me.light_on ? 0.35f : 0.0f);
        vm.use = (float)((now_ - use_anim_t_) / 0.75);
        vm.use_item = use_anim_item_;
        vm.reach = (float)((now_ - reach_t_) / 0.5);
        if (!third_person_) ren_.draw_viewmodel(vm); // (1.5: not while the camera is behind you)
    }
    float beam = li.dark ? (li.ambient[0] < 0.4f ? 1.3f : 1.1f) : (dark ? 0.9f : 0.5f);
    if (v.me.light_on && v.me.alive) ren_.flashlight_overlay(beam, flick);

    // film look: grading per level, more fringing and grain as your mind goes
    FilmParams film;
    film.time = (float)now_;
    float insanity = clampf((60.0f - v.me.sanity) / 60.0f, 0, 1);
    film.grain = 0.045f + insanity * 0.08f + fx.grain * 0.2f;
    film.aberration = 1.2f + insanity * 4.0f + fx.wobble * 3.0f;
    film.vignette = 0.38f + insanity * 0.25f;
    film.bloom = li.ambient[0] > 0.4f ? 0.12f : (li.outdoor ? 0.35f : (v.me.light_on && li.dark ? 0.45f : 0.85f));
    film.saturation = v.world.greyscale() ? 0.0f : 0.88f - insanity * 0.3f; // TH3 SH4DY GR3Y has no colour at all
    film.contrast = 0.32f;
    film.distort = 0.06f + insanity * 0.08f;
    for (int k = 0; k < 3; k++) film.lift[k] = li.fog[k] * 0.12f + 0.006f;
    film.dim = ren_.flicker_dim();
    film.camcorder = cfg_.camcorder;
    // 1.6: the graphics settings: bloom and grain amounts, brightness, motion blur
    film.bloom *= cfg_.gfx_bloom;
    film.grain *= cfg_.gfx_grain;
    {
        // the darkest levels get a little lift so they read as dark, not as a black screen (QA: 3, 6, 8, 36, 51)
        float b = (li.ambient[0] + li.ambient[1] + li.ambient[2]) / 3.0f;
        float level_lift = li.dark ? 1.18f : (b < 0.2f ? 1.0f + (0.2f - b) * 0.9f : 1.0f);
        film.gamma = cfg_.brightness * level_lift;
    }
    {
        float dyaw = std::remainder(cam.yaw - last_cam_yaw_, 2 * PI), dpitch = cam.pitch - last_cam_pitch_;
        last_cam_yaw_ = cam.yaw; last_cam_pitch_ = cam.pitch;
        float fov = cfg_.fov * PI / 180.0f, k = cfg_.gfx_motion_blur && !overlay_menu ? 0.5f : 0.0f;
        float tx = clampf(-dyaw / (fov * 1.7f) * k, -0.04f, 0.04f), ty = clampf(dpitch / fov * k, -0.04f, 0.04f);
        blur_x_ = lerpf(blur_x_, tx, 0.6f); blur_y_ = lerpf(blur_y_, ty, 0.6f);
        if (std::fabs(blur_x_) < 0.0015f && std::fabs(blur_y_) < 0.0015f) blur_x_ = blur_y_ = 0;
        film.blur[0] = blur_x_; film.blur[1] = blur_y_;
    }
    if (cfg_.retro) { // PS1: ~360 lines of chunky pixels, 15-bit colour with ordered dither, a touch more colour
        film.pixel_h = 360;
        film.dither = 31;
        if (!v.world.greyscale()) film.saturation = std::min(1.0f, film.saturation + 0.12f);
        film.distort *= 0.5f;
    }
    if (v.me.nv_on && v.me.alive) {
        ren_.night_vision((float)now_);
        film.saturation = 0.25f;
        film.grain += 0.06f;
        film.bloom = 0.4f;
    }
    film_on_ = ren_.post_film(film);

    ren_.begin_2d();
    if (!film_on_) { // no shader (Vita): the cheap version of the same look
        float W = (float)ren_.width, H = (float)ren_.height;
        if (cfg_.film) {
            float ox = hash01(13, (int)(now_ * 24), 0, 1), oy = hash01(13, (int)(now_ * 24), 1, 1);
            ren_.tiled(SPR_NOISE, 0, 0, W, H, rgba(1, 1, 1, 0.05f), 128 * ui() * 0.5f, ox, oy);
            ren_.sprite(SPR_VIGNETTE, 0, 0, W, H, rgba(1, 1, 1, 0.55f));
        }
        if (cfg_.camcorder) { // 1.7: the no-shader (Vita) camcorder: light touches, not a wall of scanlines
            ren_.tiled(SPR_SCANLINES, 0, 0, W, H, rgba(1, 1, 1, 0.10f), 4, 0, 0);
            float fz = (float)(int)(now_ * 30.0);
            ren_.tiled(SPR_NOISE, 0, H * 0.94f, W, H * 0.06f, rgba(1, 1, 1, 0.55f), 128 * ui() * 0.5f, hash01(21, (int)fz, 0, 1), hash01(21, (int)fz, 1, 1)); // head-switching noise
            ren_.rect(0, H * 0.94f, W, 2 * ui(), rgba(0, 0, 0, 0.6f));
            float ph = (float)std::fmod(now_, 11.0) / 11.0;
            if (hash01(23, (int)(now_ / 11.0), 3, 1) > 0.45f && ph > 0.05f && ph < 0.55f) { // a tracking band rolls up now and then
                float by = H * (1.0f - (float)std::fmod(now_ * 0.13, 1.0));
                ren_.tiled(SPR_NOISE, 0, by - H * 0.04f, W, H * 0.08f, rgba(1, 1, 1, 0.45f), 128 * ui() * 0.5f, hash01(22, (int)fz, 0, 1), hash01(22, (int)fz, 1, 1));
            }
        }
        if (ren_.flicker_dim() > 0) ren_.rect(0, 0, W, H, rgba(0, 0, 0, ren_.flicker_dim()));
        // 1.6: brightness without the shader (Vita): a faint wash over the picture, or a darker veil
        float g = film.gamma;
        if (g > 1.02f) ren_.rect(0, 0, W, H, rgba(0.75f, 0.72f, 0.66f, clampf((g - 1.0f) * 0.09f, 0.0f, 0.08f)));
        else if (g < 0.98f) ren_.rect(0, 0, W, H, rgba(0, 0, 0, clampf((1.0f - g) * 0.6f, 0.0f, 0.3f)));
    }
    draw_fx_overlays(fx);
    { // 1.2: under the pool water: everything goes blue and soft
        float wy = v.world.water_y(cam.eye.x, cam.eye.z);
        if (wy > -1e8f && cam.eye.y < wy) {
            float W = (float)ren_.width, H = (float)ren_.height;
            ren_.rect(0, 0, W, H, rgba(0.12f, 0.42f, 0.55f, 0.45f));
            ren_.sprite(SPR_VIGNETTE, 0, 0, W, H, rgba(0.0f, 0.1f, 0.2f, 0.8f));
        }
    }
    { // a new level fades in from black
        double lf = now_ - level_title_t_;
        if (lf >= 0 && lf < 1.1) ren_.rect(0, 0, (float)ren_.width, (float)ren_.height, rgba(0, 0, 0, (float)std::max(0.0, 1.0 - lf / 1.1)));
    }
    if (cfg_.camcorder && dev_.hud) { // REC and a running clock, top right
        float s = ui(), W = (float)ren_.width;
        int t = (int)v.level_time;
        char buf[32];
        std::snprintf(buf, sizeof buf, "%02d:%02d:%02d", t / 3600, (t / 60) % 60, t % 60);
        if (std::fmod(now_, 1.0) < 0.6) ren_.sprite(SPR_GLOW, W - 62 * s, 6 * s, 7 * s, 7 * s, rgba(1, 0.1f, 0.05f, 1));
        ren_.text(W - 52 * s, 7 * s, s, "REC", rgba(1, 0.95f, 0.9f, 0.9f));
        ren_.text(W - 8 * s, 16 * s, s, buf, rgba(1, 0.95f, 0.9f, 0.8f), 2);
    }
    if (dev_.hud && !screenshot_mode_) draw_hud(v, fx);
    if (overlay_menu) draw_menu();
    ren_.end_2d();
}

// =================================================================== frame loop
void App::run() {
    double start = platform_time(), last = start;
    int shot_frames = 0;
    for (;;) {
        platform_poll(in_);
        if (!dev_.keys.empty() && now_ - dev_key_t_ > 0.3) { // dev: scripted input (automated playtests)
            dev_key_t_ = now_;
            size_t c = dev_.keys.find(',');
            std::string k = dev_.keys.substr(0, c);
            dev_.keys = c == std::string::npos ? "" : dev_.keys.substr(c + 1);
            std::printf("[iris] dev key: %s\n", k.c_str());
            if (k == "up") in_.up = true; else if (k == "down") in_.down = true;
            else if (k == "left") in_.left = true; else if (k == "right") in_.right = true;
            else if (k == "enter") in_.accept = true; else if (k == "esc") { in_.back = true; in_.pause = true; }
            else if (k == "e") in_.interact = true; else if (k == "f") in_.light = true;
            else if (k == "use") in_.use_item = true; else if (k == "jump") dev_jump_ = true;
            else if (k == "drop") dev_drop_ = true;
            else if (k == "c") in_.crouch_toggle = true;
            else if (k.size() > 1 && k[0] == 'w') dev_walk_until_ = now_ + std::atof(k.c_str() + 1);
            else if (k.size() > 1 && k[0] == 'g') in_.emote = std::atoi(k.c_str() + 1);
        }
        if (now_ < dev_walk_until_) in_.move_z = 1.0f;
        if (in_.quit || quit_requested_) break;
        now_ = platform_time();
        frame_dt_ = std::min(now_ - last, 0.25);
        last = now_;
        if (in_.toggle_debug) debug_ = !debug_;
        if (in_.toggle_fullscreen) { cfg_.fullscreen = !cfg_.fullscreen; apply_display_settings(); save_settings(); }

        bool playing = session_ && screen() == Screen::Playing;
        bool game = in_game();               // also true in Settings/Controls opened from the pause menu
        platform_set_mouse_capture(playing && !paused_ && !sb_open_ && !dev_open_ && dev_.shot_path.empty());

        // connecting -> playing / failed
        if (session_ && screen() == Screen::Connecting) {
            session_->update(cmd_, now_, (float)frame_dt_, false);
            std::string why;
            if (session_->failed(&why)) { leave_game(); error_ = why; }
            else if (session_->ready()) { stack_ = {Screen::Title, Screen::Playing}; build_menu(); }
        }
#if IRIS_MULTIPLAYER
        // Tailscale: ask who's on the tailnet every few seconds while the multiplayer screens are open
        if ((screen() == Screen::Join || screen() == Screen::Host || screen() == Screen::Multi)) {
            if (now_ - tail_t_ > 6.0) { tailscale_.refresh(); tail_t_ = now_; }
            if (!tailscale_.busy()) {
                TailStatus st = tailscale_.status();
                bool changed = st.running != tail_.running || st.self_ip != tail_.self_ip || st.peers.size() != tail_.peers.size() ||
                               st.available != tail_.available;
                tail_ = st;
                if (changed && screen() != Screen::Multi) { int sel = menu_.sel; build_menu(); menu_.sel = std::min(sel, (int)menu_.items.size() - 1); }
            }
        }
        if (screen() == Screen::Join) {
            if (now_ - browse_t_ > 1.0) {
                browser_.scan(now_);
                for (const TailPeer& p : tail_.peers) { // and knock on every friend's PC on the tailnet
                    NetAddr a;
                    if (p.online && net_resolve(p.ip, IRIS_DEFAULT_PORT, a)) browser_.scan_to(a, "TAILSCALE: " + p.name);
                }
                browse_t_ = now_;
            }
            size_t before = browser_.found.size();
            browser_.scan_poll(now_);
            if (browser_.found.size() != before) {
                int sel = menu_.sel;
                build_menu();
                menu_.sel = std::min(sel, (int)menu_.items.size() - 1);
            }
        }
#endif

        if (game) {
            if (playing && !paused_) game_input();
            else menu_input();
            if (session_) {
                InputCmd c = cmd_;
                bool frozen = paused_ || !playing;
                if (frozen) { c.move_x = c.move_z = 0; c.buttons = 0; }
                // keep the session running in submenus: multiplayer must keep talking to the server
                session_->update(c, now_, (float)frame_dt_, frozen && !session_->view().multiplayer);
                std::string why;
                if (session_->failed(&why)) { leave_game(); error_ = why; }
                else for (auto& e : session_->take_events()) {
                    if (e.rfind("ENTERED ", 0) == 0) continue; // the title card already says it
                    feed_.push_back({e, now_});
                    if (feed_.size() > 5) feed_.erase(feed_.begin());
                }
            }
        } else if (screen() != Screen::Connecting) {
            menu_input();
        } else if (in_.back) {
            leave_game();
        }

        { // 1.2: music: the theme in the menus and on the way out, something quiet in the safe places, a pulse for Level !
            audio_.set_music(cfg_.music_volume);
            Sfx track = bgm_track_;
            float mv = 0;
            if (!session_ || !in_game() || screen() == Screen::Connecting) { track = SFX_MUSIC_MENU; mv = 0.8f; }
            else {
                const GameView& gv = session_->view();
                LevelId lid = gv.world.id();
                if (gv.escaped) { track = SFX_MUSIC_MENU; mv = 0.9f; }
                else if (lid == LevelId::LRun) { track = SFX_MUSIC_RUN; mv = 0.65f; }
                else if (lid == LevelId::Hub || lid == LevelId::L37 || lid == LevelId::L11 || lid == LevelId::TheEnd) { track = SFX_MUSIC_CALM; mv = 0.55f; }
            }
            bgm_track_ = track;
            audio_.loop(LOOP_BGM, track, mv);
        }
        ren_.begin_frame(in_.width, in_.height);
        if (session_ && in_game()) {
            draw_game(paused_ || screen() != Screen::Playing);
        } else {
            draw_menu_background();
            ren_.begin_2d();
            draw_menu();
            ren_.end_2d();
        }
        platform_swap();
        if (cfg_.fps_limit > 0 && dev_.shot_path.empty()) { // 1.6: FPS limit
            double target = 1.0 / cfg_.fps_limit, spent = platform_time() - now_;
            if (spent < target) platform_sleep(target - spent - 0.0005);
        }
        if (frames_total_ < 3 && ++frames_total_ <= 2) std::printf("[iris] frame %d drawn\n", frames_total_);
        if (stage_pending_ && now_ - stage_t_ > 4.0) { // survived a few seconds: whatever ran last was fine
            platform_boot_stage(in_game() ? "play-ok" : "menu-ok");
            stage_pending_ = false;
        }

        if (in_.screenshot) {
            std::string path = data_dir_ + "iris_" + timestamp() + ".bmp";
            if (platform_save_screenshot(path)) {
                std::printf("[iris] screenshot: %s\n", path.c_str());
                feed_.push_back({"SCREENSHOT SAVED", now_});
            }
        }
        if (!dev_.shot_path.empty() && now_ - start >= dev_.shot_after && ++shot_frames > 3) {
            std::printf("[iris] dev: %d draw calls last frame\n", ren_.draw_calls());
            bool ok = platform_save_screenshot(dev_.shot_path);
            std::printf("[iris] %s %s\n", ok ? "saved" : "FAILED", dev_.shot_path.c_str());
            break;
        }

        frames_++;
        if (now_ - fps_t_ >= 1.0) {
            fps_ = (float)(frames_ / (now_ - fps_t_));
            if (debug_ && session_) {
                const GameView& v = session_->view();
                std::printf("[iris] %.0f fps | %s | pos %.1f %.1f | hp %.0f san %.0f | chunks %d | ents %zu\n", fps_,
                            v.world.info().code, v.me.pos.x, v.me.pos.z, v.me.health, v.me.sanity, ren_.chunks_loaded(), v.ents.size());
            }
            frames_ = 0;
            fps_t_ = now_;
        }
    }
}


// =================================================================== sound
void App::item_sound(ItemType t) {
    switch (t) {
        case ItemType::AlmondWater: case ItemType::EnergyDrink: case ItemType::MemoryJuice: case ItemType::LiquidPain:
        case ItemType::CashewWater: case ItemType::LuckyMilk: case ItemType::SuperAlmond: case ItemType::LiquidSilence:
            audio_.play(SFX_DRINK, 0.7f, 0, 0.95f + hash01(5, (int)(now_ * 10), 0, 1) * 0.1f); break;
        case ItemType::RoyalRation: case ItemType::MothJelly: case ItemType::MedKit: audio_.play(SFX_EAT, 0.7f); break;
        case ItemType::Firesalt: case ItemType::FlashBulb: case ItemType::MusicBox: case ItemType::GlowStick: audio_.play(SFX_THROW, 0.7f); break;
        default: break;
    }
}

// 1.3 proximity chat: send what the microphone hears (while you hold V, or whenever you're making
// noise with open mic), and play what the others say from where they're standing.
void App::update_voice(const GameView& v, Vec3 eye, float yaw) {
#if IRIS_VOICE
    bool want = cfg_.voice && v.multiplayer && audio_.ok() && session_ && session_->ready();
    if (want && !audio_.mic_ok() && !mic_failed_) {
        if (!audio_.mic_open()) {
            mic_failed_ = true;
            feed_.push_back({"NO MICROPHONE: YOU CAN STILL HEAR THE OTHERS", now_});
        }
        mic_pcm_.clear();
        mic_codec_ = AdpcmState{};
    }
    if (!want && audio_.mic_ok()) audio_.mic_close();
    if (audio_.mic_ok()) {
        int16_t buf[2048];
        int n;
        while ((n = audio_.mic_read(buf, 2048)) > 0) mic_pcm_.insert(mic_pcm_.end(), buf, buf + n);
        if (mic_pcm_.size() > (size_t)VOICE_FRAME * 25) mic_pcm_.erase(mic_pcm_.begin(), mic_pcm_.end() - VOICE_FRAME * 5); // (stalled: keep it short)
        size_t at = 0;
        while (mic_pcm_.size() - at >= (size_t)VOICE_FRAME) {
            const int16_t* fr = mic_pcm_.data() + at;
            at += VOICE_FRAME;
            double e = 0;
            for (int i = 0; i < VOICE_FRAME; i++) e += (double)fr[i] * fr[i];
            float rms = (float)std::sqrt(e / VOICE_FRAME) / 32768.0f;
            if (rms > 0.012f) vad_t_ = now_;
            bool live = cfg_.open_mic ? now_ - vad_t_ < 0.45 : (in_.talk && !paused_);
            if (!live) { mic_codec_ = AdpcmState{}; continue; }
            uint8_t bytes[VOICE_BYTES];
            AdpcmState start = mic_codec_;
            adpcm_encode(fr, VOICE_FRAME, mic_codec_, bytes);
            session_->send_voice(voice_seq_++, start, bytes);
            talking_t_ = now_;
        }
        mic_pcm_.erase(mic_pcm_.begin(), mic_pcm_.begin() + (long)at);
    }
#endif
    // what the others said, from where they are (the dead hear each other; radios carry it further)
    session_->take_voice(voice_frames_);
    if (!cfg_.voice) return;
    Vec2 e{eye.x, eye.z};
    Vec2 r = yaw_right(yaw);
    for (const VoiceFrame& f : voice_frames_) {
        const DrawPlayer* who = nullptr;
        for (const DrawPlayer& p : v.others) if (p.id == f.speaker) who = &p;
        float vol = cfg_.voice_volume, pan = 0, muffle = 0;
        if (who && who->alive && v.me.alive) {
            Vec2 d = Vec2{who->pos.x, who->pos.z} - e;
            float dist = d.len();
            pan = dist > 0.3f ? (d.x * r.x + d.z * r.z) / dist * 0.8f : 0.0f;
            bool blocked = dist > 1.0f && v.world.segment_blocked(e, Vec2{who->pos.x, who->pos.z});
            float fall = clampf(1.0f - dist / VOICE_RANGE, 0, 1);
            vol *= fall * fall * (2.2f / (1.0f + dist * 0.12f)) * (blocked ? 0.55f : 1.0f);
            muffle = blocked ? 0.75f : 0.0f;
            if (f.radio) { vol = std::max(vol, cfg_.voice_volume * 0.9f); pan = 0; muffle = 0; }
        }
        audio_.voice_push(f.speaker, f.pcm, VOICE_FRAME, vol, pan, muffle, f.radio);
    }
}

void App::play_at(Sfx s, Vec2 at, float vol, Vec3 eye, float yaw, const World& w, float pitch) {
    Vec2 e{eye.x, eye.z};
    Vec2 d = at - e;
    float dist = d.len();
    if (dist > 45.0f) return;
    Vec2 r = yaw_right(yaw);
    float pan = dist > 0.3f ? (d.x * r.x + d.z * r.z) / dist * 0.85f : 0.0f;
    bool blocked = dist > 1.0f && w.segment_blocked(e, at);
    float v = vol / (1.0f + dist * 0.22f) * (blocked ? 0.45f : 1.0f);
    audio_.play(s, v, pan, pitch, blocked ? 0.8f : 0.0f);
}

void App::update_audio(const GameView& v, Vec3 eye, float yaw) {
    if (!audio_.ok()) return;
    audio_.set_master(cfg_.volume);
    const PlayerState& me = v.me;
    const World& w = v.world;
    const LevelId id = w.id();
    Vec2 here{me.pos.x, me.pos.z};
    // ----- ambience: one main bed per level, a low dread drone under most of them
    Sfx amb = SFX_HUM;
    float av = 0.22f;
    switch (id) {
        case LevelId::L6: case LevelId::L8: case LevelId::L19: case LevelId::L51: case LevelId::L2: case LevelId::TSGHope:
            amb = SFX_DRONE; av = 0.4f; break;
        case LevelId::L9: case LevelId::L11: case LevelId::L24: case LevelId::L10: case LevelId::L70: case LevelId::TSG2:
        case LevelId::TSG0: case LevelId::TSG4: amb = SFX_WIND; av = 0.35f; break;
        case LevelId::L94: amb = v.world.night(v.level_time) ? SFX_WIND : SFX_MUSICBOX; av = v.world.night(v.level_time) ? 0.3f : 0.18f; break; // the sirens play music by day
        case LevelId::L7: case LevelId::L37: case LevelId::TSG3: amb = SFX_WATER; av = 0.4f; break;
        case LevelId::TSGFar: case LevelId::TSGEnd: amb = SFX_WHISPERS; av = 0.22f; break;
        case LevelId::L188: amb = SFX_HUM; av = 0.12f; break; // nothing but the air conditioning
        case LevelId::LRun: amb = SFX_ALARM; av = 0.3f; break;
        default: break;
    }
    if (amb == SFX_HUM) av *= 1.0f - ren_.flicker_dim() * 2.0f; // the hum stutters with the lights
    { // 1.4: how each place sounds: tiles and concrete ring, carpet and offices are dry, outside barely echoes
        float wet = 0.12f, size = 0.09f;
        switch (id) {
            case LevelId::L37: wet = 0.42f; size = 0.21f; break;                     // tiles and water
            case LevelId::L33: case LevelId::L36: wet = 0.32f; size = 0.26f; break;  // the mall, the terminal
            case LevelId::L22: case LevelId::L2: case LevelId::L3: case LevelId::L8: wet = 0.34f; size = 0.17f; break; // concrete, pipes, caves
            case LevelId::L7: case LevelId::TSG3: wet = 0.3f; size = 0.3f; break;
            case LevelId::L188: case LevelId::TheEnd: case LevelId::Hub: wet = 0.22f; size = 0.2f; break;
            case LevelId::L0: case LevelId::L1: case LevelId::LFun: case LevelId::LRun: wet = 0.16f; size = 0.11f; break;
            case LevelId::L4: case LevelId::L5: case LevelId::L13: case LevelId::L21: case LevelId::L19: wet = 0.07f; size = 0.07f; break; // furnished, carpeted
            default: break;
        }
        if (w.info().outdoor) { wet = 0.04f; size = 0.3f; }
        if (w.indoors(floor_to_int(here.x / CELL), floor_to_int(here.z / CELL)) && w.info().outdoor) { wet = 0.08f; size = 0.06f; } // inside a house
        audio_.set_room(wet, size);
    }
    audio_.loop(LOOP_AMB1, amb, id == LevelId::L3 ? av * 1.8f : av, 0, id == LevelId::L3 ? 0.5f : 1.0f); // Level 3: transformers drone
    bool safe = id == LevelId::L11 || id == LevelId::L37;
    audio_.loop(LOOP_AMB2, id == LevelId::L7 ? SFX_WIND : SFX_DRONE, safe ? 0.0f : (amb == SFX_DRONE ? 0.0f : 0.12f), 0, 0.98f);
    // ----- 1.3: you're not alone down here. Now and then a door slams somewhere, something creaks, a drawer rattles
    if (now_ > ambient_t_) {
        uint32_t r = (uint32_t)(now_ * 1000.0);
        ambient_t_ = now_ + 35.0 + hash01(r, 1, 2, 9) * 55.0;
        bool quiet = safe || id == LevelId::Hub || id == LevelId::TheEnd || !me.alive;
        if (!quiet) {
            float ang = hash01(r, 3, 4, 9) * 2 * PI, dist = 14.0f + hash01(r, 5, 6, 9) * 12.0f;
            Vec2 at = here + Vec2{std::cos(ang), std::sin(ang)} * dist;
            float pick = hash01(r, 7, 8, 9);
            if (pick < 0.45f) play_at(SFX_DOOR_CLOSE, at, 1.0f, eye, yaw, w, 0.8f);        // a slam
            else if (pick < 0.75f) play_at(SFX_DOOR_OPEN, at, 0.8f, eye, yaw, w, 0.7f);    // a long creak
            else play_at(SFX_DRAWER, at, 0.8f, eye, yaw, w, 0.85f);                         // someone going through drawers
        }
    }
    // ----- fire nearby (flares, fire barrels, lanterns) and the music box
    if (now_ - as_.scan_t > 0.5) {
        as_.scan_t = now_;
        as_.fire_d = 1e9f;
        int pcx = floor_to_int(here.x / CELL), pcz = floor_to_int(here.z / CELL);
        for (int cz = pcz - 4; cz <= pcz + 4; cz++)
            for (int cx = pcx - 4; cx <= pcx + 4; cx++) {
                Furn fs[MAX_FURN];
                bool owner = false;
                int n = w.furniture(cx, cz, fs, &owner);
                for (int k = 0; owner && k < n; k++)
                    if (fs[k].kind == FurnKind::FireBarrel) {
                        Vec2 c{(fs[k].x0 + fs[k].x1) * 0.5f, (fs[k].z0 + fs[k].z1) * 0.5f};
                        float d = (c - here).len();
                        if (d < as_.fire_d) { as_.fire_d = d; as_.fire_at = c; }
                    }
            }
    }
    float fire_d = as_.fire_d;
    Vec2 fire_at = as_.fire_at;
    Vec2 lure_at{0, 0};
    float lure_d = 1e9f;
    for (const DrawProp& p : v.props) {
        float d = (p.pos - here).len();
        if (p.kind == PropKind::Flare && d < fire_d) { fire_d = d; fire_at = p.pos; }
        if (p.kind == PropKind::Lure && d < lure_d) { lure_d = d; lure_at = p.pos; }
    }
    auto pan_of = [&](Vec2 at) {
        Vec2 d = at - here;
        float l = d.len();
        Vec2 r = yaw_right(yaw);
        return l > 0.3f ? (d.x * r.x + d.z * r.z) / l * 0.8f : 0.0f;
    };
    audio_.loop(LOOP_FIRE, SFX_FIRE, fire_d < 12 ? 0.6f / (1.0f + fire_d * 0.5f) : 0.0f, pan_of(fire_at));
    audio_.loop(LOOP_MUSIC, SFX_MUSICBOX, lure_d < 30 ? 0.7f / (1.0f + lure_d * 0.25f) : 0.0f, pan_of(lure_at));
    // ----- your body: heartbeat when you're in trouble, whispers on memory juice, radio static
    float trouble = std::max(clampf((35.0f - me.sanity) / 35.0f, 0, 1), clampf((30.0f - me.health) / 30.0f, 0, 1));
    audio_.loop(LOOP_HEART, SFX_HEART, me.alive ? trouble * 0.8f : 0.0f, 0, 1.0f + trouble * 0.6f);
    audio_.loop(LOOP_JUICE, SFX_WHISPERS, me.alive && me.juice >= 0 ? 0.25f + clampf(me.juice / JUICE_TIME, 0, 1) * 0.5f : 0.0f);
    float sig = 0;
    if (me.has(ItemType::Radio)) {
        float nearest = 1e9f;
        for (const DrawEntity& e : v.ents) nearest = std::min(nearest, (e.pos - here).len());
        sig = clampf(1.0f - nearest / 35.0f, 0, 1);
    }
    audio_.loop(LOOP_STATIC, SFX_STATIC, sig * sig * 0.5f);
    // ----- footsteps: by what you're walking on
    int step = (int)std::floor(me.bob / PI);
    if (step != as_.step && me.alive && me.speed > 0.4f) {
        int cx = floor_to_int(here.x / CELL), cz = floor_to_int(here.z / CELL);
        int fm = w.floor_mat(cx, cz);
        Sfx s = SFX_STEP_HARD;
        switch (id) {
            case LevelId::L0: case LevelId::L4: case LevelId::L6: case LevelId::L21: case LevelId::LFun: case LevelId::TSGFar:
                s = SFX_STEP_CARPET; break;
            case LevelId::L5: case LevelId::TSG1: s = fm == 1 ? SFX_STEP_WOOD : SFX_STEP_CARPET; break;
            case LevelId::L2: s = fm == 1 ? SFX_STEP_METAL : SFX_STEP_HARD; break;
            case LevelId::L19: s = SFX_STEP_WOOD; break;
            case LevelId::L7: s = w.water(cx, cz) ? SFX_STEP_WATER : SFX_STEP_WOOD; break;
            case LevelId::L37: s = fm == 1 ? SFX_STEP_WATER : SFX_STEP_HARD; break;
            case LevelId::L1: s = fm == 1 ? SFX_STEP_WATER : SFX_STEP_HARD; break;
            case LevelId::L33: s = fm == 1 ? SFX_STEP_CARPET : SFX_STEP_HARD; break;
            case LevelId::L36: s = fm == 0 ? SFX_STEP_CARPET : SFX_STEP_HARD; break;
            case LevelId::L9: case LevelId::L70: case LevelId::L94: s = fm == 3 ? SFX_STEP_WOOD : (fm == 1 ? SFX_STEP_HARD : SFX_STEP_CARPET); break; // (grass, snow: soft)
            case LevelId::TSG0: case LevelId::TSG2: s = fm == 2 ? SFX_STEP_WOOD : (w.water(cx, cz) ? SFX_STEP_WATER : SFX_STEP_CARPET); break;
            case LevelId::TSG3: case LevelId::TSG4: s = w.water(cx, cz) ? SFX_STEP_WATER : SFX_STEP_HARD; break;
            case LevelId::L188: s = fm == 1 ? SFX_STEP_WOOD : SFX_STEP_HARD; break;
            default: break;
        }
        float vol = me.crouch > 0.5f ? 0.12f : (me.speed > WALK_SPEED * 1.2f ? 0.55f : 0.32f);
        if (me.silent > 0) vol = 0;
        audio_.play(s, vol, (step & 1) ? 0.12f : -0.12f, 0.9f + hash01(77, step, 0, 1) * 0.2f);
    }
    as_.step = step;
    for (const DrawPlayer& o : v.others) { // friends' footsteps
        int st = (int)std::floor(o.anim / PI);
        int& last = as_.other_step[o.id];
        if (st != last && o.alive) play_at(SFX_STEP_HARD, {o.pos.x, o.pos.z}, 0.3f, eye, yaw, w, 0.95f);
        last = st;
    }
    // ----- entities: idle noises, and a sting when something comes for you
    for (const DrawEntity& e : v.ents) {
        float d = (e.pos - here).len();
        if (d > 40) continue;
        int& last = as_.state[e.id];
        double& next = as_.next[e.id];
        int st = (int)e.state;
        if (st != last) {
            if (e.type == EntityType::Bacteria && e.state == EntState::Notice) { play_at(SFX_BACTERIA_SCREECH, e.pos, 1.2f, eye, yaw, w); if (d < 25) audio_.play(SFX_STING, 0.5f); }
            if (e.type == EntityType::Smiler && e.state == EntState::Charge) { play_at(SFX_SMILER_CHARGE, e.pos, 1.3f, eye, yaw, w); audio_.play(SFX_STING, 0.5f); }
            if (e.type == EntityType::Hound && e.state == EntState::Chase && last != (int)EntState::Stare) play_at(SFX_HOUND_GROWL, e.pos, 1.1f, eye, yaw, w, 1.15f);
            if (e.type == EntityType::SkinStealer && e.state == EntState::Chase && d < 25) audio_.play(SFX_STING, 0.4f);
            if ((e.type == EntityType::Deathmoth || e.type == EntityType::Crawler) && e.state == EntState::Chase && d < 25) audio_.play(SFX_STING, 0.35f);
            if (e.type == EntityType::DeathRat && e.state == EntState::Chase) play_at(SFX_HOUND_GROWL, e.pos, 0.5f, eye, yaw, w, 2.0f);
            last = st;
        }
        if (now_ < next) continue;
        float r = hash01(e.id, (int)(now_ * 3), 9, 1);
        switch (e.type) {
            case EntityType::Bacteria: if (e.speed > 0.2f) play_at(SFX_BACTERIA_CLICK, e.pos, 0.9f, eye, yaw, w, 0.9f + r * 0.2f); next = now_ + 1.5 + r * 2.5; break;
            case EntityType::Hound:
                if (e.state == EntState::Chase || e.state == EntState::Stare) play_at(SFX_HOUND_GROWL, e.pos, 0.9f, eye, yaw, w, 0.9f + r * 0.2f);
                next = now_ + 2.5 + r * 2.5;
                break;
            case EntityType::Smiler: if (e.state == EntState::Stare) play_at(SFX_SMILER_WHISPER, e.pos, 0.8f, eye, yaw, w); next = now_ + 3.5 + r * 3; break;
            case EntityType::Partygoer: play_at(SFX_PARTY_GIGGLE, e.pos, e.state == EntState::Chase ? 1.0f : 0.6f, eye, yaw, w, 0.95f + r * 0.1f); next = now_ + 3 + r * 4; break;
            case EntityType::SkinStealer: play_at(SFX_SKIN_GROAN, e.pos, 0.8f, eye, yaw, w, 0.9f + r * 0.2f); next = now_ + 5 + r * 4; break;
            case EntityType::Deathmoth: play_at(SFX_BACTERIA_CLICK, e.pos, e.state == EntState::Chase ? 0.8f : 0.4f, eye, yaw, w, 2.2f + r * 0.5f); next = now_ + 0.5 + r * 0.6; break; // wing buzz (a fast click)
            case EntityType::Crawler: play_at(SFX_BACTERIA_CLICK, e.pos, 0.7f, eye, yaw, w, 0.55f + r * 0.1f); next = now_ + 1.2 + r * 1.3; break; // dragging, scratching
            case EntityType::Duller: if (e.state == EntState::Chase) play_at(SFX_SKIN_GROAN, e.pos, 0.5f, eye, yaw, w, 0.55f); next = now_ + 6 + r * 4; break;
            default: next = now_ + 5; break;
        }
    }
    if (as_.state.size() > 200) { as_.state.clear(); as_.next.clear(); }
    // ----- things you did (or that happened to you)
    // 1.6: every shot, swing and dry click is an event (a counter on the player), so none go silent, and other
    // players' shots play from where they are
    auto shot_sfx = [&](uint8_t item, bool dry, float& vol, float& pitch) {
        pitch = 0.95f + hash01(3, (int)(now_ * 50), (int)item, 1) * 0.1f;
        if (dry) { vol = 0.6f; return SFX_CLICK; }
        switch ((ItemType)item) {
            case ItemType::Pistol: vol = 0.9f; return SFX_PISTOL;
            case ItemType::Shotgun: vol = 1.0f; return SFX_SHOTGUN;
            case ItemType::Rifle: vol = 0.8f; return SFX_RIFLE;
            case ItemType::Crowbar: vol = 0.7f; return SFX_SWING;
            default: vol = 0; return SFX_CLICK;
        }
    };
    if (as_.shots_seen && me.shots != as_.my_shots) {
        int n = std::min(3, (int)(uint8_t)(me.shots - as_.my_shots));
        for (int k = 0; k < n; k++) { float vol, pitch; Sfx s = shot_sfx(me.shot_item, me.shot_dry, vol, pitch); if (vol > 0) audio_.play(s, vol, 0.1f, pitch); shot_events_++; }
    }
    as_.my_shots = me.shots;
    for (const DrawPlayer& o : v.others) {
        auto it = as_.other_shots.find(o.id);
        if (it != as_.other_shots.end() && it->second != o.shots) {
            int n = std::min(3, (int)(uint8_t)(o.shots - it->second));
            for (int k = 0; k < n; k++) { float vol, pitch; Sfx s = shot_sfx(o.shot_item, o.shot_dry, vol, pitch); if (vol > 0) play_at(s, {o.pos.x, o.pos.z}, vol * 1.6f, eye, yaw, w, pitch); shot_events_++; }
        }
        as_.other_shots[o.id] = o.shots;
    }
    as_.shots_seen = true;
    as_.swing = me.swing;
    if (me.light_on != as_.light) audio_.play(SFX_CLICK, 0.6f);
    as_.light = me.light_on;
    if (me.flash < as_.flash - 0.2f) audio_.play(SFX_FLASH, 0.9f);
    as_.flash = me.flash;
    if (me.alive && me.health < as_.health - 3.0f) audio_.play(SFX_HURT, 0.8f);
    as_.health = me.health;
    if (!me.alive && as_.alive) audio_.play(SFX_DEATH, 0.9f);
    as_.alive = me.alive;
    if (v.epoch != as_.epoch) {
        if (as_.epoch != 0xFFFFFFFF) audio_.play(SFX_EXIT, 0.8f);
        as_.epoch = v.epoch;
        as_.state.clear();
        as_.next.clear();
    }
    if (v.toast_seq != as_.toast_seq) {
        const std::string& t = v.toast;
        if (t.rfind("PICKED UP", 0) == 0) audio_.play(SFX_PICKUP, 0.6f);
        else if (t.rfind("FOUND: ", 0) == 0) audio_.play(SFX_TAPE, 0.8f);
        else if (t.rfind("ON: ", 0) == 0) audio_.play(SFX_BREAKER, 0.8f);
        else if (t.rfind("OBJECTIVE DONE", 0) == 0) audio_.play(SFX_OBJECTIVE, 0.8f);
        else if (t.find("RABBIT") != std::string::npos) audio_.play(SFX_STING, 0.7f);
        else if (t.find("JAMMED") != std::string::npos) audio_.play(SFX_DOOR_JAM, 0.8f);
        else if (t.rfind("YOU PRY", 0) == 0) { audio_.play(SFX_DOOR_JAM, 0.9f); audio_.play(SFX_SWING, 0.6f); }
        else if (t.rfind("FOUND", 0) == 0 || t.rfind("NOTHING INSIDE", 0) == 0) audio_.play(SFX_DRAWER, 0.7f);
        as_.toast_seq = v.toast_seq;
    }
}

} // namespace iris
