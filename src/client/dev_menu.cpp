// Backrooms Iris - 1.6: the developer sandbox.
//
// A console-style overlay with tabs and a search box. Nothing here changes the game directly: every row
// sends a request through the session (single player: straight to the sim; multiplayer: a PKT_DEV to the
// host), and the host's sim checks who's asking and whether the numbers make sense. The camera tab is
// the exception: it only moves your own camera.
#include "app.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

#include "../core/config.h"
#include "../core/hash.h"

namespace iris {

namespace {
const char* DEV_TABS[6] = {"PLAYER", "WORLD", "ENTITIES", "ITEMS", "CAMERA", "MULTIPLAYER"};

std::string on_off(bool b) { return b ? "ON" : "OFF"; }
std::string num(float v, const char* fmt = "%.2f") { char b[32]; std::snprintf(b, sizeof b, fmt, v); return b; }
std::string upper(std::string s) { for (char& c : s) c = (char)std::toupper((unsigned char)c); return s; }
} // namespace

std::vector<App::DevRow> App::dev_rows() {
    std::vector<DevRow> r;
    const GameView& v = session_->view();
    const PlayerState& me = v.me;
    auto dev = [this](uint8_t a, int32_t i = 0, float x = 0, float y = 0) { session_->dev(a, i, x, y); };
    auto row = [&](int tab, const std::string& label, std::function<std::string()> value, std::function<void(int, bool)> act, const std::string& hint) {
        r.push_back(DevRow{tab, label, hint, std::move(value), std::move(act)});
    };
    auto toggle = [&](int tab, const std::string& label, std::function<bool()> state, uint8_t action, const std::string& hint) {
        row(tab, label, [state] { return on_off(state()); }, [dev, action](int dir, bool go) { if (dir || go) dev(action); }, hint);
    };
    auto button = [&](int tab, const std::string& label, std::function<void()> f, const std::string& hint) {
        row(tab, label, [] { return std::string(); }, [f](int, bool go) { if (go) f(); }, hint);
    };
    auto mult = [&](int tab, const std::string& label, float cur, float lo, float hi, float step, uint8_t action, const std::string& hint) {
        row(tab, label, [cur] { return "X" + num(cur); }, [=](int dir, bool go) {
            float n = go ? 1.0f : clampf(std::round((cur + dir * step) / step) * step, lo, hi); // ENTER puts it back to normal
            if (dir || go) dev(action, 0, n);
        }, hint);
    };

    // ----- PLAYER
    toggle(0, "GOD MODE", [&me] { return me.devf(PlayerState::DF_GOD); }, GameSim::DEV_GOD, "NOTHING CAN HURT YOU");
    toggle(0, "INFINITE STAMINA", [&me] { return me.devf(PlayerState::DF_STAMINA); }, GameSim::DEV_STAMINA, "SPRINT FOREVER");
    toggle(0, "INFINITE SANITY", [&me] { return me.devf(PlayerState::DF_SANITY); }, GameSim::DEV_SANITY, "YOUR MIND STAYS AT 100");
    mult(0, "SPEED", me.speed_mult, 0.25f, 5.0f, 0.25f, GameSim::DEV_SPEED, "< > CHANGE, ENTER RESETS");
    mult(0, "JUMP HEIGHT", me.jump_mult, 0.25f, 5.0f, 0.25f, GameSim::DEV_JUMP, "< > CHANGE, ENTER RESETS");
    toggle(0, "FLY", [&me] { return me.devf(PlayerState::DF_FLY); }, GameSim::DEV_FLY, "JUMP GOES UP, CROUCH GOES DOWN");
    toggle(0, "NOCLIP", [&me] { return me.noclip; }, GameSim::DEV_NOCLIP, "WALK THROUGH WALLS");
    toggle(0, "INVISIBLE", [&me] { return me.devf(PlayerState::DF_INVISIBLE); }, GameSim::DEV_INVISIBLE, "ENTITIES DON'T SEE OR HEAR YOU");
    toggle(0, "FREEZE ME", [&me] { return me.devf(PlayerState::DF_FROZEN); }, GameSim::DEV_FREEZE_ME, "YOU CAN'T MOVE (LOOKING STILL WORKS)");
    button(0, "HEAL", [dev] { dev(GameSim::DEV_HEAL); }, "HEALTH, SANITY AND STAMINA BACK TO FULL");

    // ----- WORLD
    toggle(1, "PAUSE SIMULATION", [&v] { return v.dev_paused; }, GameSim::DEV_PAUSE, "ENTITIES, TIMERS AND SPAWNING STOP. PLAYERS CAN STILL MOVE");
    row(1, "TIME OF DAY", [&v] { int t = (int)v.level_time; return num((float)(t / 60), "%.0f") + "M " + num((float)(t % 60), "%02.0f") + "S"; },
        [&v, dev](int dir, bool go) { if (dir) dev(GameSim::DEV_TIME, 0, std::max(0.0f, v.level_time + dir * 60.0f)); if (go) dev(GameSim::DEV_TIME, 0, 0); },
        "< > A MINUTE AT A TIME (DAY AND NIGHT ON THE OUTDOOR LEVELS). ENTER: BACK TO 0");
    mult(1, "FOG / WEATHER", v.dev_fog, 0.2f, 3.0f, 0.1f, GameSim::DEV_FOG, "THICKER OR THINNER FOR EVERYONE");
    mult(1, "GRAVITY", v.dev_gravity, 0.1f, 4.0f, 0.1f, GameSim::DEV_GRAVITY, "LOWER: HIGHER, FLOATIER JUMPS");
    row(1, "TELEPORT X", [this] { return num(dev_tp_x_, "%.1f"); }, [this, &me](int dir, bool go) { dev_tp_x_ += dir * 3.0f; if (go) dev_tp_x_ = me.pos.x; }, "< > MOVE 3 M. ENTER: WHERE YOU STAND");
    row(1, "TELEPORT Z", [this] { return num(dev_tp_z_, "%.1f"); }, [this, &me](int dir, bool go) { dev_tp_z_ += dir * 3.0f; if (go) dev_tp_z_ = me.pos.z; }, "< > MOVE 3 M. ENTER: WHERE YOU STAND");
    button(1, "TELEPORT THERE", [this, dev] { dev(GameSim::DEV_TELEPORT, 0, dev_tp_x_, dev_tp_z_); }, "JUMP TO THE X / Z ABOVE");
    button(1, "TELEPORT TO THE EXIT", [this, dev, &v, &me] {
        ExitDoor door; Vec2 ex;
        int cx = floor_to_int(me.pos.x / CELL), cz = floor_to_int(me.pos.z / CELL);
        for (int rr = 0; rr < 60 && ex.x == 0 && ex.z == 0; rr++)
            for (int dz = -rr; dz <= rr; dz++) for (int dx = -rr; dx <= rr; dx++)
                if ((std::abs(dx) == rr || std::abs(dz) == rr) && v.world.exit_door(cx + dx, cz + dz, &door) && ex.x == 0 && ex.z == 0)
                    ex = door.pos + Vec2{door.normal.x, door.normal.z} * 1.2f;
        if (ex.x != 0 || ex.z != 0) dev(GameSim::DEV_TELEPORT, 0, ex.x, ex.z);
    }, "IN FRONT OF THE NEAREST EXIT DOOR");
    row(1, "LEVEL", [this] { return std::string(level_info((LevelId)dev_level_).code); },
        [this](int dir, bool) { int n = (int)LevelId::COUNT; dev_level_ = (dev_level_ + dir + n) % n; }, "< > PICK ONE, THEN GO TO LEVEL");
    button(1, "GO TO LEVEL", [this, dev] { dev(GameSim::DEV_LEVEL, dev_level_); }, "EVERYONE GOES");
    row(1, "SEED", [this] { return dev_seed_ ? std::to_string(dev_seed_) : std::string("RANDOM"); },
        [this](int dir, bool go) { dev_seed_ = std::max(0, dev_seed_ + dir); if (go) dev_seed_ = 0; }, "< > PICK A SEED (0 = RANDOM)");
    button(1, "REBUILD THIS LEVEL WITH THE SEED", [this, dev] { dev(GameSim::DEV_SEED, dev_seed_); }, "A NEW MAP FOR EVERYONE");

    // ----- ENTITIES
    row(2, "TYPE", [this] { return std::string(entity_name((EntityType)dev_ent_type_)); },
        [this](int dir, bool) { int n = (int)EntityType::COUNT; dev_ent_type_ = (dev_ent_type_ + dir + n) % n; }, "< > WHICH ONE");
    row(2, "HOW MANY", [this] { return std::to_string(dev_ent_count_); }, [this](int dir, bool) { dev_ent_count_ = std::clamp(dev_ent_count_ + dir, 1, 10); }, "1 TO 10 AT ONCE");
    button(2, "SPAWN", [this, dev] { dev(GameSim::DEV_ENT_SPAWN, dev_ent_type_, (float)dev_ent_count_); }, "IN FRONT OF YOU");
    button(2, "REMOVE THE NEAREST", [dev] { dev(GameSim::DEV_ENT_REMOVE_NEAR); }, "");
    button(2, "REMOVE ALL", [dev] { dev(GameSim::DEV_ENT_CLEAR); }, "");
    toggle(2, "FREEZE ALL", [&v] { return v.freeze; }, GameSim::DEV_ENT_FREEZE, "THEY STOP WHERE THEY ARE");
    toggle(2, "PASSIVE", [&v] { return v.dev_passive; }, GameSim::DEV_ENT_PASSIVE, "THEY WANDER AND NEVER ATTACK");
    mult(2, "AGGRESSION", v.dev_aggro, 0.0f, 3.0f, 0.25f, GameSim::DEV_ENT_AGGRO, "HOW FAR AWAY THEY NOTICE YOU");
    mult(2, "ENTITY SPEED", v.dev_ent_speed, 0.25f, 3.0f, 0.25f, GameSim::DEV_ENT_SPEED, "");
    toggle(2, "SPAWN ON THEIR OWN", [&v] { return v.auto_spawn; }, GameSim::DEV_AUTOSPAWN, "");
    button(2, "BRING THE NEAREST TO ME", [dev] { dev(GameSim::DEV_ENT_BRING); }, "");
    button(2, "TELEPORT TO THE NEAREST", [dev] { dev(GameSim::DEV_ENT_GOTO); }, "");

    // ----- ITEMS
    row(3, "ITEM", [this] { return std::string(item_info((ItemType)dev_item_).name); },
        [this](int dir, bool) { int n = ITEM_COUNT - 1; dev_item_ = (dev_item_ - 1 + dir + n) % n + 1; }, "< > WHICH ONE (EVERY ITEM, GUNS TOO)");
    row(3, "HOW MANY", [this] { return std::to_string(dev_item_count_); }, [this](int dir, bool) { dev_item_count_ = std::clamp(dev_item_count_ + dir, 1, 9); }, "");
    button(3, "GIVE IT TO ME", [this, dev] { dev(GameSim::DEV_GIVE, dev_item_, (float)dev_item_count_); }, "STRAIGHT INTO YOUR INVENTORY");
    button(3, "DROP IT ON THE FLOOR", [this, dev] { dev(GameSim::DEV_DROP_ITEM, dev_item_); }, "IN FRONT OF YOU, FOR ANYONE");
    button(3, "GIVE ALL WEAPONS", [dev] { dev(GameSim::DEV_GIVE_WEAPONS); }, "CROWBAR, PISTOL, SHOTGUN, RIFLE AND SHELLS");
    button(3, "GIVE RARE ITEMS", [dev] { dev(GameSim::DEV_GIVE_RARE); }, "MEMORY JUICE, ROYAL RATION, NIGHT VISION, MUSIC BOX, COMPASS");
    toggle(3, "INFINITE AMMO", [&v] { return v.dev_inf_ammo; }, GameSim::DEV_INF_AMMO, "THE SHOTGUN NEVER RUNS OUT");
    button(3, "EMPTY MY INVENTORY", [dev] { dev(GameSim::DEV_CLEAR_INV); }, "");

    // ----- CAMERA (only yours)
    row(4, "FREE CAMERA", [this] { return on_off(freecam_); }, [this, &me](int dir, bool go) {
        if (!(dir || go)) return;
        freecam_ = !freecam_;
        if (freecam_) freecam_pos_ = Vec3{me.pos.x, me.pos.y + me.eye_height(), me.pos.z};
    }, "FLY THE CAMERA (WASD, JUMP / CROUCH). YOU STAY WHERE YOU ARE");
    row(4, "THIRD PERSON", [this] { return on_off(devcam_third_); }, [this](int dir, bool go) { if (dir || go) devcam_third_ = !devcam_third_; }, "THE CAMERA BEHIND YOU");
    row(4, "FIELD OF VIEW", [this] { return devcam_fov_ > 0 ? num(devcam_fov_, "%.0f") : std::string("SETTINGS"); },
        [this](int dir, bool go) { if (go) devcam_fov_ = 0; else if (dir) devcam_fov_ = clampf((devcam_fov_ > 0 ? devcam_fov_ : cfg_.fov) + dir * 5.0f, 20, 150); },
        "< > 20 TO 150. ENTER: BACK TO YOUR SETTING");
    row(4, "CAMERA SPEED", [this] { return num(freecam_speed_, "%.0f") + " M/S"; }, [this](int dir, bool) { freecam_speed_ = clampf(freecam_speed_ + dir * 2.0f, 1, 40); }, "THE FREE CAMERA");
    row(4, "HIDE HUD", [this] { return on_off(!dev_.hud); }, [this](int dir, bool go) { if (dir || go) dev_.hud = !dev_.hud; }, "");
    row(4, "SCREENSHOT MODE", [this] { return on_off(screenshot_mode_); }, [this](int dir, bool go) { if (dir || go) screenshot_mode_ = !screenshot_mode_; },
        "NO HUD, NO HANDS. F12 TAKES THE PICTURE");

    // ----- MULTIPLAYER
    if (!v.multiplayer) {
        row(5, "SINGLE PLAYER", [] { return std::string(); }, [](int, bool) {}, "YOU'RE THE HOST: EVERYTHING IS ALLOWED");
    } else if (v.host) {
        row(5, "YOU'RE THE HOST", [] { return std::string("ALL RIGHTS"); }, [](int, bool) {}, "EVERY REQUEST GOES THROUGH YOUR GAME AND GETS CHECKED THERE");
        for (const DrawPlayer& o : v.others) {
            int id = o.id;
            row(5, upper(o.name), [&v, id] { return std::string(((v.dev_mask >> id) & 1) ? "CAN USE IT" : "CAN'T"); },
                [dev, id](int dir, bool go) { if (dir || go) dev(GameSim::DEV_PERMIT, id); }, "ENTER: LET THEM USE THE DEV MENU, OR TAKE IT BACK");
        }
        if (v.others.empty()) row(5, "NOBODY ELSE HERE", [] { return std::string(); }, [](int, bool) {}, "");
    } else {
        row(5, "THE HOST DECIDES", [&v] { return std::string(v.dev_rights() ? "YOU CAN USE IT" : "YOU CAN'T"); }, [](int, bool) {},
            "ONLY THE HOST CAN LET YOU USE THIS. ANYTHING ELSE IS REFUSED BY THEIR GAME");
    }
    return r;
}

void App::freecam_input() {
    float inv = cfg_.invert_y ? -1.0f : 1.0f;
    cmd_.yaw = std::remainder(cmd_.yaw - in_.mouse_dx * 0.0022f * cfg_.mouse_sens - in_.look_x * std::fabs(in_.look_x) * 2.8f * (float)frame_dt_, 2 * PI);
    cmd_.pitch = clampf(cmd_.pitch - (in_.mouse_dy * 0.0022f * cfg_.mouse_sens + in_.look_y * std::fabs(in_.look_y) * 1.9f * (float)frame_dt_) * inv, -1.5f, 1.5f);
    Vec2 f = yaw_forward(cmd_.yaw), r = yaw_right(cmd_.yaw);
    float sp = freecam_speed_ * (in_.sprint ? 3.0f : 1.0f) * (float)frame_dt_;
    float up = (in_.jump ? 1.0f : 0.0f) - (in_.crouch ? 1.0f : 0.0f);
    freecam_pos_.x += (f.x * in_.move_z * std::cos(cmd_.pitch) + r.x * in_.move_x) * sp;
    freecam_pos_.z += (f.z * in_.move_z * std::cos(cmd_.pitch) + r.z * in_.move_x) * sp;
    freecam_pos_.y += (std::sin(cmd_.pitch) * in_.move_z + up) * sp;
    cmd_.move_x = cmd_.move_z = 0;
    cmd_.buttons = 0;
}

void App::dev_input() {
    const GameView& v = session_->view();
    std::vector<DevRow> rows = dev_rows();
    // the search box: letters and spaces (digits pick a tab)
    for (char c : in_.text) {
        if (std::isalpha((unsigned char)c) || c == ' ') { if (dev_search_.size() < 24) dev_search_ += (char)std::toupper((unsigned char)c); }
    }
    if (in_.backspace && !dev_search_.empty()) dev_search_.pop_back();
    if (in_.slot_num >= 0 && in_.slot_num < 6) { dev_tab_ = in_.slot_num; dev_sel_ = 0; dev_search_.clear(); }
    if (in_.slot_next) { dev_tab_ = (dev_tab_ + 1) % 6; dev_sel_ = 0; }
    if (in_.slot_prev) { dev_tab_ = (dev_tab_ + 5) % 6; dev_sel_ = 0; }
    std::vector<int> vis;
    for (int i = 0; i < (int)rows.size(); i++) {
        if (!dev_search_.empty()) { if (rows[(size_t)i].label.find(dev_search_) != std::string::npos) vis.push_back(i); }
        else if (rows[(size_t)i].tab == dev_tab_) vis.push_back(i);
    }
    if (in_.back || in_.pause) {
        if (!dev_search_.empty()) dev_search_.clear();
        else dev_open_ = false;
        return;
    }
    if (vis.empty()) return;
    int n = (int)vis.size();
    dev_sel_ = std::clamp(dev_sel_, 0, n - 1);
    if (in_.up) dev_sel_ = (dev_sel_ + n - 1) % n;
    if (in_.down) dev_sel_ = (dev_sel_ + 1) % n;
    // the mouse: tabs along the top, rows below (same layout as draw_dev_menu)
    float s = ui(), W = (float)ren_.width, H = (float)ren_.height;
    float pw = std::min(W - 16 * s, 300 * s), px = (W - pw) / 2, py = 12 * s;
    bool clicked = false;
    if (in_.click) {
        float tx = px + 6 * s, ty = py + 26 * s;
        for (int t = 0; t < 6; t++) {
            float w = ren_.text_w(s, DEV_TABS[t]);
            if (in_.mouse_y >= ty - 2 * s && in_.mouse_y < ty + 9 * s && in_.mouse_x >= tx - 2 * s && in_.mouse_x < tx + w + 2 * s) { dev_tab_ = t; dev_sel_ = 0; dev_search_.clear(); return; }
            tx += w + 9 * s;
        }
        float ry = py + 42 * s, rh = 11 * s;
        int k = (int)std::floor((in_.mouse_y - ry + 2 * s) / rh) + dev_first_;
        if (in_.mouse_x > px && in_.mouse_x < px + pw && k >= dev_first_ && k < n && in_.mouse_y >= ry - 2 * s) { dev_sel_ = k; clicked = true; }
    }
    (void)H;
    int dir = in_.left ? -1 : (in_.right ? 1 : 0);
    bool go = in_.accept || clicked;
    if (!v.dev_rights() && rows[(size_t)vis[(size_t)dev_sel_]].tab != 4) { // (the camera is yours either way)
        if (dir || go) feed_.push_back({"THE HOST HASN'T LET YOU USE THE DEV MENU", now_});
        if (feed_.size() > 5) feed_.erase(feed_.begin());
        return;
    }
    if (dir || go) rows[(size_t)vis[(size_t)dev_sel_]].act(dir, go);
}

void App::draw_dev_menu() {
    const GameView& v = session_->view();
    std::vector<DevRow> rows = dev_rows();
    float s = ui(), W = (float)ren_.width, H = (float)ren_.height;
    float pw = std::min(W - 16 * s, 300 * s), px = (W - pw) / 2, py = 12 * s, ph = H - 24 * s;
    // 1.6.1: an amber phosphor screen, the colour of the Lobby's lights (it was a stock green terminal)
    const uint32_t GREEN = rgba(1.0f, 0.8f, 0.38f), DIM = rgba(0.6f, 0.47f, 0.26f), AMBER = rgba(1.0f, 0.95f, 0.75f);
    ren_.rect(0, 0, W, H, rgba(0, 0, 0, 0.35f));
    ren_.rect(px, py, pw, ph, rgba(0.05f, 0.035f, 0.015f, 0.94f));
    ren_.rect(px, py, pw, s, GREEN);
    ren_.rect(px, py + ph - s, pw, s, rgba(0.6f, 0.45f, 0.2f, 0.6f));
    ren_.text(px + 6 * s, py + 5 * s, s, "// DEV SANDBOX", GREEN);
    std::string who = !v.multiplayer ? "LOCAL" : (v.host ? "HOST" : (v.dev_rights() ? "ALLOWED BY THE HOST" : "READ ONLY"));
    ren_.text(px + pw - 6 * s, py + 5 * s, s, who, v.dev_rights() ? DIM : rgba(1, 0.4f, 0.35f), 2);
    // search
    std::string q = "> " + dev_search_ + ((int)(now_ * 2) % 2 ? "_" : " ");
    ren_.rect(px + 4 * s, py + 14 * s, pw - 8 * s, 10 * s, rgba(0.16f, 0.11f, 0.04f, 0.85f));
    ren_.text(px + 7 * s, py + 15 * s, s, dev_search_.empty() ? std::string("> TYPE TO SEARCH") + ((int)(now_ * 2) % 2 ? "_" : "") : q, dev_search_.empty() ? DIM : GREEN);
    // tabs
    float tx = px + 6 * s, ty = py + 28 * s;
    for (int t = 0; t < 6; t++) {
        bool on = dev_search_.empty() && t == dev_tab_;
        float w = ren_.text_w(s, DEV_TABS[t]);
        if (on) ren_.rect(tx - 2 * s, ty - 2 * s, w + 4 * s, 10 * s, rgba(1.0f, 0.75f, 0.3f, 0.2f));
        ren_.text(tx, ty, s, DEV_TABS[t], on ? GREEN : DIM);
        tx += w + 9 * s;
    }
    // rows
    std::vector<int> vis;
    for (int i = 0; i < (int)rows.size(); i++) {
        if (!dev_search_.empty()) { if (rows[(size_t)i].label.find(dev_search_) != std::string::npos) vis.push_back(i); }
        else if (rows[(size_t)i].tab == dev_tab_) vis.push_back(i);
    }
    float ry = py + 42 * s, rh = 11 * s;
    int fit = std::max(3, (int)((py + ph - 36 * s - ry) / rh)); // (room for a two-line hint)
    int n = (int)vis.size();
    dev_sel_ = std::clamp(dev_sel_, 0, std::max(0, n - 1));
    if (dev_sel_ < dev_first_) dev_first_ = dev_sel_;
    if (dev_sel_ >= dev_first_ + fit) dev_first_ = dev_sel_ - fit + 1;
    dev_first_ = std::clamp(dev_first_, 0, std::max(0, n - fit));
    if (n == 0) ren_.text(px + 8 * s, ry, s, "NOTHING MATCHES", DIM);
    for (int k = dev_first_; k < n && k < dev_first_ + fit; k++) {
        const DevRow& row = rows[(size_t)vis[(size_t)k]];
        bool sel = k == dev_sel_;
        float y = ry + (k - dev_first_) * rh;
        if (sel) ren_.rect(px + 3 * s, y - 2 * s, pw - 6 * s, 10 * s, rgba(1.0f, 0.75f, 0.3f, 0.16f));
        std::string label = (sel ? "> " : "  ") + row.label;
        if (!dev_search_.empty()) label += std::string("   [") + DEV_TABS[row.tab] + "]";
        ren_.text(px + 6 * s, y, s, label, sel ? GREEN : rgba(0.86f, 0.74f, 0.52f));
        std::string val = row.value ? row.value() : "";
        if (!val.empty()) ren_.text(px + pw - 7 * s, y, s, val, val == "ON" ? AMBER : (val == "OFF" ? DIM : rgba(0.95f, 0.88f, 0.7f)), 2);
    }
    if (dev_first_ > 0) ren_.text(px + pw - 4 * s, ry - 6 * s, s, "^", DIM, 2);
    if (dev_first_ + fit < n) ren_.text(px + pw - 4 * s, ry + fit * rh - 6 * s, s, "V", DIM, 2);
    // the selected row's hint, and the keys
    if (n > 0) {
        const std::string& hint = rows[(size_t)vis[(size_t)dev_sel_]].hint;
        if (!hint.empty()) { // (1.6.1: long hints wrap onto a second line instead of running off the panel)
            std::string a = hint, b;
            while (ren_.text_w(s, a) > pw - 12 * s && a.find(' ') != std::string::npos) {
                size_t k = a.rfind(' ');
                b = a.substr(k + 1) + (b.empty() ? "" : " " + b);
                a = a.substr(0, k);
            }
            ren_.text(px + 6 * s, py + ph - (b.empty() ? 21 : 31) * s, s, a, AMBER);
            if (!b.empty()) ren_.text(px + 6 * s, py + ph - 21 * s, s, b, AMBER);
        }
    }
    ren_.text(px + 6 * s, py + ph - 11 * s, s, platform_is_vita() ? "UP/DOWN PICK   LEFT/RIGHT CHANGE   X DO IT   O CLOSE"
                                                                 : "1-6 TABS  ARROWS PICK/CHANGE  ENTER: DO IT  ESC", DIM);
}

} // namespace iris
