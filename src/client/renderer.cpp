#include "renderer.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <exception>

#include "../core/config.h"
#include "../core/hash.h"
#include "../platform/platform.h"
#include "font.h"
#include "gl.h"
#include "models.h"

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif

namespace iris {

uint32_t rgba(float r, float g, float b, float a) {
    auto c = [](float v) { return (uint32_t)(clampf(v, 0, 1) * 255.0f + 0.5f); };
    return (c(r) << 24) | (c(g) << 16) | (c(b) << 8) | c(a);
}

namespace {

void unpack(uint32_t c, uint8_t& r, uint8_t& g, uint8_t& b, uint8_t& a) {
    r = (uint8_t)(c >> 24); g = (uint8_t)(c >> 16); b = (uint8_t)(c >> 8); a = (uint8_t)c;
}

#if !defined(IRIS_GL_VITA) // (PC builds mip levels itself; vitaGL does glGenerateMipmap)
Image half(const Image& src) {
    Image d(std::max(1, src.w / 2), std::max(1, src.h / 2));
    for (int y = 0; y < d.h; y++)
        for (int x = 0; x < d.w; x++)
            for (int c = 0; c < 4; c++) {
                int sx = std::min(x * 2, src.w - 1), sy = std::min(y * 2, src.h - 1);
                int sx1 = std::min(sx + 1, src.w - 1), sy1 = std::min(sy + 1, src.h - 1);
                int sum = src.rgba[((size_t)sy * src.w + sx) * 4 + c] + src.rgba[((size_t)sy * src.w + sx1) * 4 + c] +
                          src.rgba[((size_t)sy1 * src.w + sx) * 4 + c] + src.rgba[((size_t)sy1 * src.w + sx1) * 4 + c];
                d.rgba[((size_t)y * d.w + x) * 4 + c] = (uint8_t)((sum + 2) / 4);
            }
    return d;
}
#endif

static float g_aniso = 8.0f; // 1.6: the anisotropic filtering setting

uint32_t upload_texture(const Image& img, bool mips, bool nearest, bool repeat) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, nearest ? GL_NEAREST : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, nearest ? GL_NEAREST : (mips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR));
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, img.w, img.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.rgba.data());
    if (mips) {
#if defined(IRIS_GL_VITA)
        glGenerateMipmap(GL_TEXTURE_2D);
#else
        Image cur = img;
        int level = 0;
        while (cur.w > 1 || cur.h > 1) {
            cur = half(cur);
            glTexImage2D(GL_TEXTURE_2D, ++level, GL_RGBA, cur.w, cur.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, cur.rgba.data());
        }
        if (g_glcaps.anisotropic)
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::max(1.0f, std::min(g_aniso, g_glcaps.max_aniso)));
#endif
    }
    return t;
}

void set_pointers(const Vertex* base) {
    glVertexPointer(3, GL_FLOAT, sizeof(Vertex), (const char*)base + offsetof(Vertex, x));
    glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), (const char*)base + offsetof(Vertex, u));
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vertex), (const char*)base + offsetof(Vertex, r));
}

} // namespace

// =================================================================== setup
bool Renderer::init(const RenderSettings& s) {
    s_ = s;
    for (int i = 0; i < SPR_COUNT; i++) {
        bool nearest = i == SPR_FONT || i == SPR_PARTY_FACE || i == SPR_EXIT_SIGN;
        spr_[i] = upload_texture(make_sprite((Sprite)i), false, nearest, i == SPR_NOISE || i == SPR_SKIN || i == SPR_GRIT);
    }
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glShadeModel(GL_SMOOTH);
    glFogi(GL_FOG_MODE, GL_EXP2);
#ifdef GL_FOG_HINT
    glHint(GL_FOG_HINT, GL_NICEST); // (vitaGL doesn't have it)
#endif
    glAlphaFunc(GL_GREATER, 0.02f);
    if (!s_.threaded) threaded_ = false;
    else try {
        worker_ = std::thread(&Renderer::worker_loop, this);
        threaded_ = true;
    } catch (const std::exception& e) {
        std::printf("[iris] chunk worker thread failed (%s): building on the main thread\n", e.what());
        threaded_ = false;
    }
    std::printf("[iris] renderer ready (%s)\n", threaded_ ? "worker thread" : "single thread");
    return true;
}

void Renderer::worker_loop() {
    platform_thread_background(1);
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lk(mu_);
            cv_.wait(lk, [&] { return stop_ || !jobs_.empty(); });
            if (stop_) return;
            job = jobs_.front();
            jobs_.pop_front();
        }
        Done d;
        d.kx = job.kx;
        d.kz = job.kz;
        d.gen = job.gen;
        build_chunk_mesh(job.world, job.kx, job.kz, d.mesh, s_.mesh_detail);
        std::lock_guard<std::mutex> lk(mu_);
        done_.push_back(std::move(d));
    }
}

void Renderer::shutdown() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        stop_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
    for (auto& kv : chunks_) {
        glDeleteBuffers(1, &kv.second.vbo);
        glDeleteBuffers(1, &kv.second.ibo);
    }
    chunks_.clear();
    if (tex_[0]) glDeleteTextures(MAT_COUNT, tex_);
    glDeleteTextures(SPR_COUNT, spr_);
    if (grab_tex_) glDeleteTextures(1, &grab_tex_);
}

void Renderer::set_world(const World& w) {
    if (level_ == w.id() && seed_ == w.seed()) return;
    for (auto& kv : chunks_) {
        glDeleteBuffers(1, &kv.second.vbo);
        glDeleteBuffers(1, &kv.second.ibo);
    }
    chunks_.clear();
    {
        std::lock_guard<std::mutex> lk(mu_);
        jobs_.clear();
        done_.clear();
        gen_++;
    }
    inflight_.clear();
    if (level_ != w.id()) {
        if (tex_[0]) glDeleteTextures(MAT_COUNT, tex_);
        std::printf("[iris] textures: level %s\n", level_info(w.id()).number);
        Image imgs[MAT_COUNT];
        platform_boot_stage((std::string("level ") + level_info(w.id()).number + " textures").c_str());
        make_level_textures(w.id(), s_.texture_size, imgs);
        platform_boot_stage((std::string("level ") + level_info(w.id()).number + " texture upload").c_str());
        for (int i = 0; i < MAT_COUNT; i++) tex_[i] = upload_texture(imgs[i], s_.mipmaps, false, true);
        apply_texture_filtering();
        std::printf("[iris] textures uploaded\n");
        platform_boot_stage((std::string("level ") + level_info(w.id()).number + " first draw").c_str());
    }
    level_ = w.id();
    seed_ = w.seed();
    pending_ = 1;
}

void Renderer::upload(GpuChunk& g, const ChunkMesh& m) {
    glGenBuffers(1, &g.vbo);
    glGenBuffers(1, &g.ibo);
    glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(m.verts.size() * sizeof(Vertex)), m.verts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(m.idx.size() * sizeof(uint32_t)), m.idx.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    for (int i = 0; i < MAT_COUNT; i++) { g.first[i] = m.first[i]; g.count[i] = m.count[i]; }
    g.exits = m.exits;
    g.items = m.items;
    g.balloons = m.balloons;
    g.lights = m.lights;
    g.water = m.water;
    g.shadows = m.shadows;
    g.doors = m.doors;
    g.containers = m.containers;
    g.notes = m.notes;
}

void Renderer::update_chunks(const World& w, Vec3 eye, int budget) {
    const float load = s_.view_dist + CHUNK_SIZE * 0.75f;
    int ekx = floor_to_int(eye.x / CHUNK_SIZE), ekz = floor_to_int(eye.z / CHUNK_SIZE);
    int r = (int)(load / CHUNK_SIZE) + 1;
    auto dist = [&](int kx, int kz) {
        float x0 = kx * CHUNK_SIZE, z0 = kz * CHUNK_SIZE;
        float dx = std::max(std::max(x0 - eye.x, eye.x - (x0 + CHUNK_SIZE)), 0.0f);
        float dz = std::max(std::max(z0 - eye.z, eye.z - (z0 + CHUNK_SIZE)), 0.0f);
        return std::sqrt(dx * dx + dz * dz);
    };
    for (auto it = chunks_.begin(); it != chunks_.end();) {
        if (dist(it->second.kx, it->second.kz) > load + CHUNK_SIZE) {
            glDeleteBuffers(1, &it->second.vbo);
            glDeleteBuffers(1, &it->second.ibo);
            it = chunks_.erase(it);
        } else ++it;
    }
    struct Want { float d; int kx, kz; };
    std::vector<Want> want;
    for (int kz = ekz - r; kz <= ekz + r; kz++)
        for (int kx = ekx - r; kx <= ekx + r; kx++) {
            float d = dist(kx, kz);
            if (d <= load && !chunks_.count(key(kx, kz))) want.push_back({d, kx, kz});
        }
    std::sort(want.begin(), want.end(), [](const Want& a, const Want& b) { return a.d < b.d; });
    if (budget < 0 || !threaded_) {
        // build right now on this thread: everything (level load, screenshots), or the closest
        // few per frame when there's no worker thread
        int n = 0;
        for (const Want& wn : want) {
            if (budget >= 0 && n++ >= std::max(1, budget)) break;
            World wc = w;
            wc.door_flip = nullptr; // (meshes never depend on doors: they're drawn live)
            build_chunk_mesh(wc, wn.kx, wn.kz, scratch_, s_.mesh_detail);
            GpuChunk g;
            g.kx = wn.kx;
            g.kz = wn.kz;
            upload(g, scratch_);
            chunks_[key(wn.kx, wn.kz)] = std::move(g);
        }
        pending_ = budget < 0 ? 0 : (int)want.size();
        return;
    }
    // hand the closest missing chunks to the worker (a few at a time so it stays responsive)
    {
        std::lock_guard<std::mutex> lk(mu_);
        for (const Want& wn : want) {
            if (inflight_.size() >= 3) break;
            uint64_t k = key(wn.kx, wn.kz);
            if (inflight_.count(k)) continue;
            inflight_[k] = true;
            World wc = w;
            wc.door_flip = nullptr; // the worker must not read the game's door set
            jobs_.push_back({wn.kx, wn.kz, gen_, wc});
        }
    }
    cv_.notify_one();
    // upload what's finished
    int uploaded = 0;
    for (;;) {
        Done d;
        {
            std::lock_guard<std::mutex> lk(mu_);
            if (done_.empty() || uploaded >= std::max(1, budget)) break;
            d = std::move(done_.front());
            done_.pop_front();
        }
        uint64_t k = key(d.kx, d.kz);
        if (d.gen != gen_) continue;
        inflight_.erase(k);
        if (chunks_.count(k)) continue;
        GpuChunk g;
        g.kx = d.kx;
        g.kz = d.kz;
        upload(g, d.mesh);
        chunks_[k] = std::move(g);
        uploaded++;
    }
    pending_ = (int)want.size();
}

// =================================================================== dynamic geometry
void Renderer::push_quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, uint32_t col, float u0, float v0, float u1, float v1) {
    uint8_t r, g, bl, al;
    unpack(col, r, g, bl, al);
    Vertex va{a.x, a.y, a.z, u0, v1, r, g, bl, al}, vb{b.x, b.y, b.z, u1, v1, r, g, bl, al};
    Vertex vc{c.x, c.y, c.z, u1, v0, r, g, bl, al}, vd{d.x, d.y, d.z, u0, v0, r, g, bl, al};
    dyn_.insert(dyn_.end(), {va, vb, vc, va, vc, vd});
}

void Renderer::billboard(Vec3 c, float w, float h, uint32_t col, float u0, float v0, float u1, float v1) {
    Vec2 r2 = yaw_right(cam_.yaw);
    Vec3 r{r2.x * w * 0.5f, 0, r2.z * w * 0.5f};
    Vec3 up{0, h * 0.5f, 0};
    push_quad(c - r - up, c + r - up, c + r + up, c - r + up, col, u0, v0, u1, v1);
}

void Renderer::flush_dyn(uint32_t tex, bool additive, bool fog) {
    if (dyn_.empty()) return;
    glBindTexture(GL_TEXTURE_2D, tex);
    if (additive) glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    if (!fog) glDisable(GL_FOG);
    set_pointers(dyn_.data());
    draws_++; glDrawArrays(GL_TRIANGLES, 0, (GLsizei)dyn_.size());
    if (additive) glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (!fog) glEnable(GL_FOG);
    dyn_.clear();
}

// A box in an entity's local space: x right, y up, z forward. Optional limb swing around
// a pivot (by default the top of the box) by `swing` radians about local x. Parts of the same
// limb (hand, claws) share the limb's pivot so they move together.
struct Part {
    float x, y, z, w, h, d;
    float r, g, b;
    float swing;
    float pivot = -1;   // pivot height (y); < 0 = top of this box
    float pz = -99;     // pivot z; -99 = this box's z
};

static void add_part(std::vector<Vertex>& out, const Part& p, Vec2 pos, float yaw, float light) {
    float cy = std::cos(yaw), sy = std::sin(yaw);
    float cs = std::cos(p.swing), ss = std::sin(p.swing);
    float hx = p.w * 0.5f, hz = p.d * 0.5f;
    float py = p.pivot >= 0 ? p.pivot : p.y + p.h;
    float pz = p.pz > -98 ? p.pz : p.z;
    auto xf = [&](float lx, float ly, float lz) {
        float ry = ly - py, rz = lz - pz;
        float sy2 = ry * cs - rz * ss, sz2 = ry * ss + rz * cs;
        ly = py + sy2;
        lz = pz + sz2;
        // local x = right, local z = forward; world: right = (cos, -sin), forward = (-sin, -cos)
        float wx = lx * cy - lz * sy;
        float wz = -lx * sy - lz * cy;
        return Vec3{pos.x + wx, ly, pos.z + wz};
    };
    float x0 = p.x - hx, x1 = p.x + hx, y0 = p.y, y1 = p.y + p.h, z0 = p.z - hz, z1 = p.z + hz;
    Vec3 c[8] = {xf(x0, y0, z0), xf(x1, y0, z0), xf(x1, y1, z0), xf(x0, y1, z0),
                 xf(x0, y0, z1), xf(x1, y0, z1), xf(x1, y1, z1), xf(x0, y1, z1)};
    const int F[6][4] = {{1, 0, 3, 2}, {4, 5, 6, 7}, {0, 4, 7, 3}, {5, 1, 2, 6}, {3, 7, 6, 2}, {0, 1, 5, 4}};
    const float shade[6] = {0.72f, 0.88f, 0.68f, 0.8f, 1.0f, 0.45f};
    for (int f = 0; f < 6; f++) {
        float k = shade[f] * light;
        uint8_t r = (uint8_t)clampf(p.r * k * 255, 0, 255), g = (uint8_t)clampf(p.g * k * 255, 0, 255), b = (uint8_t)clampf(p.b * k * 255, 0, 255);
        // a soft gradient: darker toward the feet (cheap ambient occlusion)
        Vertex v[4];
        const float uv[4][2] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
        for (int i = 0; i < 4; i++) {
            Vec3 q = c[F[f][i]];
            float ao = clampf(0.55f + q.y * 0.45f, 0.55f, 1.0f);
            v[i] = {q.x, q.y, q.z, uv[i][0], uv[i][1], (uint8_t)(r * ao), (uint8_t)(g * ao), (uint8_t)(b * ao), 255};
        }
        out.insert(out.end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
    }
}

// 1.5: every item as a small 3D object (not a flat picture): sized like the real thing, lying where it was
// left. Up close only; further away (and sooner on the Vita) they're the old billboards.
static void item_model(ModelBuilder& m, ItemType t) {
    const Rgb cap{0.9f, 0.9f, 0.88f}, dark{0.12f, 0.12f, 0.13f}, steel{0.5f, 0.52f, 0.56f};
    const Rgb red{0.75f, 0.1f, 0.08f}, white{0.92f, 0.92f, 0.9f}, card{0.68f, 0.52f, 0.32f}, brass{0.75f, 0.6f, 0.3f};
    auto bottle = [&](Rgb liquid, float h) {
        m.tube({0, 0.0f, 0}, {0, h, 0}, 0.035f, liquid);
        m.capsule({0, h, 0}, {0, h + 0.035f, 0}, 0.035f, 0.016f, liquid, false);
        m.tube({0, h + 0.035f, 0}, {0, h + 0.06f, 0}, 0.017f, cap);
    };
    switch (t) {
        case ItemType::AlmondWater: bottle({0.82f, 0.9f, 0.96f}, 0.16f); m.tube({0, 0.05f, 0}, {0, 0.1f, 0}, 0.037f, {0.2f, 0.45f, 0.75f}); break; // with a label
        case ItemType::SuperAlmond: bottle({0.95f, 0.9f, 0.6f}, 0.16f); m.tube({0, 0.05f, 0}, {0, 0.1f, 0}, 0.037f, {0.85f, 0.65f, 0.1f}); break;
        case ItemType::CashewWater: bottle({0.86f, 0.78f, 0.6f}, 0.15f); break;
        case ItemType::LiquidPain: bottle({0.7f, 0.08f, 0.08f}, 0.13f); break;
        case ItemType::LiquidSilence: bottle({0.2f, 0.2f, 0.25f}, 0.13f); break;
        case ItemType::MemoryJuice: bottle({0.55f, 0.2f, 0.7f}, 0.12f); break;
        case ItemType::LuckyMilk: m.box({0, 0.08f, 0}, {0.035f, 0.08f, 0.035f}, white); m.box({0, 0.17f, 0}, {0.03f, 0.01f, 0.03f}, {0.3f, 0.7f, 0.3f}); break; // a carton
        case ItemType::EnergyDrink: m.tube({0, 0, 0}, {0, 0.12f, 0}, 0.032f, {0.15f, 0.75f, 0.3f}); m.tube({0, 0.12f, 0}, {0, 0.125f, 0}, 0.028f, steel); break; // a can
        case ItemType::RoyalRation: m.box({0, 0.035f, 0}, {0.09f, 0.035f, 0.06f}, {0.45f, 0.4f, 0.25f}); m.box({0, 0.071f, 0}, {0.05f, 0.002f, 0.03f}, white); break; // a ration pack
        case ItemType::MothJelly: m.tube({0, 0, 0}, {0, 0.08f, 0}, 0.04f, {0.85f, 0.7f, 0.3f}); m.tube({0, 0.08f, 0}, {0, 0.095f, 0}, 0.042f, {0.7f, 0.65f, 0.6f}); break; // a jar
        case ItemType::MedKit: m.box({0, 0.06f, 0}, {0.11f, 0.06f, 0.07f}, white);
                               m.box({0, 0.06f, 0.071f}, {0.035f, 0.011f, 0.002f}, red); m.box({0, 0.06f, 0.071f}, {0.011f, 0.035f, 0.002f}, red);
                               m.tube({-0.04f, 0.125f, 0}, {0.04f, 0.125f, 0}, 0.008f, dark); break; // and its handle
        case ItemType::Painkillers: m.tube({0, 0, 0}, {0, 0.08f, 0}, 0.025f, {0.9f, 0.55f, 0.2f}); m.tube({0, 0.08f, 0}, {0, 0.1f, 0}, 0.027f, white); break; // a pill bottle
        case ItemType::Firesalt: m.ellipsoid({0, 0.05f, 0}, {0.07f, 0.05f, 0.06f}, {0.85f, 0.42f, 0.15f}); m.tube({0, 0.09f, 0}, {0, 0.12f, 0}, 0.02f, card); break; // a tied pouch
        case ItemType::Flashlight: m.tube({-0.09f, 0.03f, 0}, {0.06f, 0.03f, 0}, 0.022f, dark); m.tube({0.06f, 0.03f, 0}, {0.1f, 0.03f, 0}, 0.032f, dark);
                                   m.tube({0.1f, 0.03f, 0}, {0.102f, 0.03f, 0}, 0.03f, {0.9f, 0.9f, 0.7f}); break;
        case ItemType::Crowbar: m.tube({-0.3f, 0.015f, 0}, {0.28f, 0.015f, 0}, 0.012f, red); m.tube({0.28f, 0.015f, 0}, {0.33f, 0.015f, 0.05f}, 0.011f, red);
                                m.tube({-0.3f, 0.015f, 0}, {-0.34f, 0.015f, -0.03f}, 0.011f, steel); break;
        case ItemType::FlashBulb: m.ellipsoid({0, 0.05f, 0}, {0.035f, 0.05f, 0.035f}, {0.95f, 0.95f, 0.9f}); m.tube({0, 0, 0}, {0, 0.02f, 0}, 0.02f, steel); break;
        case ItemType::GlowStick: m.tube({-0.08f, 0.012f, 0}, {0.08f, 0.012f, 0}, 0.012f, {0.3f, 1.0f, 0.4f}); break;
        case ItemType::MusicBox: m.box({0, 0.04f, 0}, {0.06f, 0.04f, 0.045f}, {0.45f, 0.28f, 0.16f}); m.tube({0.06f, 0.05f, 0}, {0.09f, 0.05f, 0}, 0.005f, brass);
                                 m.tube({0.09f, 0.05f, -0.02f}, {0.09f, 0.05f, 0.02f}, 0.005f, brass); break; // and its key
        case ItemType::RabbitFoot: m.capsule({-0.04f, 0.02f, 0}, {0.04f, 0.025f, 0}, 0.022f, 0.018f, {0.85f, 0.82f, 0.76f}); m.tube({-0.06f, 0.02f, 0}, {-0.04f, 0.02f, 0}, 0.008f, brass); break;
        case ItemType::Compass: m.tube({0, 0, 0}, {0, 0.02f, 0}, 0.04f, brass); m.tube({0, 0.02f, 0}, {0, 0.022f, 0}, 0.034f, white); m.box({0, 0.024f, 0}, {0.004f, 0.001f, 0.028f}, red); break;
        case ItemType::Radio: m.box({0, 0.08f, 0}, {0.04f, 0.08f, 0.025f}, dark); m.tube({0.02f, 0.16f, 0}, {0.02f, 0.27f, 0}, 0.006f, dark); m.box({0, 0.12f, 0.026f}, {0.025f, 0.015f, 0.001f}, {0.3f, 0.6f, 0.3f}); break;
        case ItemType::Batteries: m.tube({-0.015f, 0, 0}, {-0.015f, 0.05f, 0}, 0.013f, {0.85f, 0.65f, 0.15f}); m.tube({0.015f, 0, 0}, {0.015f, 0.05f, 0}, 0.013f, {0.85f, 0.65f, 0.15f}); break;
        case ItemType::NightVision: m.box({0, 0.04f, 0}, {0.07f, 0.035f, 0.04f}, dark); m.tube({-0.035f, 0.04f, 0.04f}, {-0.035f, 0.04f, 0.09f}, 0.02f, dark); m.tube({0.035f, 0.04f, 0.04f}, {0.035f, 0.04f, 0.09f}, 0.02f, dark); break;
        case ItemType::Chalk: m.box({0, 0.02f, 0}, {0.05f, 0.02f, 0.03f}, white); break;
        case ItemType::Shells: m.box({0, 0.025f, 0}, {0.05f, 0.025f, 0.035f}, {0.7f, 0.15f, 0.1f}); m.tube({0.06f, 0.012f, 0}, {0.06f, 0.012f, 0.06f}, 0.01f, red); break;
        case ItemType::Pistol: m.box({0, 0.02f, 0}, {0.1f, 0.02f, 0.017f}, dark); m.box({-0.06f, 0.02f, 0.05f}, {0.02f, 0.017f, 0.04f}, dark); break;
        case ItemType::Shotgun: case ItemType::Rifle:
            m.tube({-0.45f, 0.025f, 0}, {0.35f, 0.025f, 0}, 0.016f, dark); m.box({-0.5f, 0.03f, 0}, {0.12f, 0.03f, 0.02f}, t == ItemType::Shotgun ? Rgb{0.38f, 0.22f, 0.1f} : dark);
            m.box({0.0f, 0.03f, 0}, {0.1f, 0.03f, 0.022f}, dark); break;
        default: m.box({0, 0.04f, 0}, {0.05f, 0.04f, 0.05f}, card); break;
    }
}

// 1.5: a long gun held properly: the stock in the right shoulder, the right hand on the grip, the left hand
// under the handguard (both reached with IK), pointing along the aim line. `up` 0 = low ready (muzzle down),
// 1 = aimed. Call aim_gun before h.build (it sets the hand targets), then draw_gun after.
static Vec3 gun_dir(float up) {
    Vec3 d{-0.06f, -0.6f * (1.0f - up), 0.8f + 0.2f * up};
    return d * (1.0f / d.len());
}
static void aim_gun(Humanoid& h, float up, float len) {
    Vec3 stock{h.shoulder_w - 0.07f, -0.12f, 0.06f}, D = gun_dir(up);
    h.hand_ik[1] = h.hand_ik[0] = true;
    h.hand_rel[1] = stock + D * (0.17f * len) + Vec3{0, -0.06f, 0};   // the grip
    h.hand_rel[0] = stock + D * (0.42f * len) + Vec3{0, -0.035f, 0};  // under the handguard
    h.grip[0] = h.grip[1] = 0.9f;
}
static void draw_gun(ModelBuilder& m, const Humanoid& h, float up, float len, Rgb wood, Rgb dark) {
    Vec3 S = h.neck_base + Vec3{h.shoulder_w - 0.07f, -0.12f, 0.06f}, D = gun_dir(up);
    Vec3 dn{0, -1, 0};
    dn = dn - D * dn.dot(D);
    dn = dn * (1.0f / std::max(1e-4f, dn.len()));
    m.tube(S - D * 0.04f, S + D * (0.14f * len), 0.032f, wood);                                    // stock
    m.tube(S + D * (0.14f * len), S + D * (0.36f * len), 0.034f, dark);                            // receiver
    m.tube(S + D * (0.2f * len), S + D * (0.2f * len) + dn * 0.09f, 0.016f, dark);                // grip
    m.tube(S + D * (0.28f * len), S + D * (0.28f * len) + dn * 0.1f, 0.018f, dark);               // magazine
    m.tube(S + D * (0.36f * len), S + D * (0.56f * len), 0.03f, wood);                             // handguard
    m.tube(S + D * (0.56f * len), S + D * (0.82f * len), 0.011f, dark);                            // barrel
    m.tube(S + D * (0.3f * len) - dn * 0.035f, S + D * (0.3f * len) - dn * 0.06f, 0.008f, dark);  // sight
}

void Renderer::draw_entity(const World& w, const DrawEntity& e, float time) {
    float light = clampf(w.light_level({e.pos.x, 1.2f, e.pos.z}) * 0.75f + 0.12f, 0.08f, 0.95f);
    PoseSmooth& ps = pose_[e.id];
    ps.seen = time;
    const float cam_d = (Vec2{cam_.eye.x, cam_.eye.z} - e.pos).len();
    const bool lunge = e.state == EntState::Chase && cam_d < 2.4f; // about to grab you: arms out, body forward
    if (!ps.init) { ps.init = true; ps.stride = std::min(1.0f, e.speed / 2.2f); }
    float stride = ease(ps.stride, std::min(1.0f, e.speed / 2.2f), 10.0f);
    float breathe = std::sin(time * 1.6f + e.id) * 0.012f;
    const int seg = std::max(4, (int)std::lround((s_.mesh_detail >= 2 ? 10 : 6) * s_.entity_detail));
    ModelBuilder m(dyn_, seg);
    float gy = w.multi_floor() ? e.y : w.floor_y(e.pos.x, e.pos.z); // pools and hills (the mall: which floor)
    if (e.type == EntityType::Deathmoth) gy += 1.05f + std::sin(time * 2.1f + e.id) * 0.06f; // (it hovers)
    m.place(e.pos, e.yaw, gy);
    m.set_light(light, {0.35f, 0.85f, 0.45f});
    bool stunned = e.state == EntState::Stunned;
    if (stunned) m.push_pose({0, 0.12f, 0}, 0, 0, 1.35f); // knocked over onto its side
    Vec2 f = yaw_forward(e.yaw);
    switch (e.type) {
        case EntityType::Bacteria: {
            // 2.6 m of wet black limbs: arms to its knees, long claws, spines down its back
            Humanoid h;
            h.bare_head = false; // (1.4: no face of its own)
            float tw = e.state == EntState::Notice ? (hash01(e.id, (int)(time * 30), 0, 1) - 0.5f) * 0.5f : 0.0f;
            h.leg = 1.42f; h.torso = 0.72f; h.neck = 0.22f;
            h.hip_w = 0.075f; h.shoulder_w = 0.16f;
            h.upper_arm = 0.62f; h.forearm = 0.6f;
            h.limb_r = 0.04f; h.arm_r = 0.026f;
            h.chest = {0.13f, 0.17f, 0.08f}; h.belly = {0.08f, 0.15f, 0.065f}; h.head = {0.08f, 0.19f, 0.1f};
            Rgb k{0.035f, 0.035f, 0.045f}, k2{0.07f, 0.07f, 0.09f};
            h.skin = k; h.top = k; h.legs = k; h.feet = k2; h.hands = k2; h.has_hair = false;
            h.phase = e.anim; h.stride_len = 1.0f / 2.2f; /* (1.5: the sim advances anim 2.2 per metre) */ h.stride = stride;
            h.lean = ease(ps.lean, e.state == EntState::Chase ? (lunge ? 0.55f : 0.38f) : 0.1f, 5.0f) + breathe;
            h.arm_swing = 0.45f;
            h.arm_forward = ease(ps.arms, lunge ? 1.25f : (e.state == EntState::Notice ? 0.3f : 0.0f), 7.0f); // the claws come up
            h.head_tilt = ease(ps.head, e.state == EntState::Notice ? 0.0f : 0.25f, 4.0f) + tw;            // it straightens to look at you
            h.build(m);
            for (int s2 = 0; s2 < 2; s2++) // three long claws per hand
                for (int c = -1; c <= 1; c++) m.cone(h.hand[s2], h.hand[s2] + Vec3{c * 0.035f, -0.26f, 0.04f + std::fabs((float)c) * -0.02f}, 0.012f, k2);
            { // 1.4: its head splits into a maw of needle teeth
                m.push_pose(h.head_c, h.head_tilt);
                Vec3 mc = h.head_c + Vec3{0, -h.head.y * 0.35f, h.head.z * 0.7f};
                m.ellipsoid(mc, {h.head.x * 0.7f, h.head.y * 0.3f, 0.03f}, {0.25f, 0.02f, 0.03f}, 0.6f);
                for (int t = -2; t <= 2; t++) {
                    m.cone(mc + Vec3{t * 0.012f, h.head.y * 0.22f, 0.02f}, mc + Vec3{t * 0.012f, 0.0f, 0.03f}, 0.005f, {0.85f, 0.82f, 0.7f});
                    m.cone(mc + Vec3{t * 0.012f, -h.head.y * 0.22f, 0.02f}, mc + Vec3{t * 0.012f, -0.005f, 0.03f}, 0.005f, {0.85f, 0.82f, 0.7f});
                }
                m.pop_pose();
            }
            for (int k3 = 0; k3 < 4; k3++) { // spines
                Vec3 b = h.hip_c + Vec3{0, 0.28f + k3 * 0.16f, -0.05f - k3 * 0.02f + std::sin(h.lean) * (0.28f + k3 * 0.16f)};
                m.cone(b, b + Vec3{0, 0.08f, -0.13f}, 0.02f, k2);
            }
            break;
        }
        case EntityType::Hound: {
            // a person on all fours: grey, starved, ribs showing, black hair over its head and spine
            Rgb sk{0.52f, 0.5f, 0.47f}, dk{0.36f, 0.34f, 0.32f}, hair{0.03f, 0.03f, 0.03f};
            float head_up = ease(ps.head, e.state == EntState::Stare ? 0.18f : (lunge ? -0.08f : 0.0f), 6.0f);
            float y0 = 0.55f + breathe;
            if (ease(ps.lean, lunge ? 0.25f : 0.0f, 8.0f) > 0.01f) m.push_pose({0, 0, -0.3f}, ps.lean); // lunging: the front drops
            m.ellipsoid({0, y0, 0.0f}, {0.16f, 0.13f, 0.4f}, sk);
            m.ellipsoid({0, y0 + 0.03f, 0.2f}, {0.2f, 0.16f, 0.22f}, sk);           // ribcage
            for (int r = 0; r < 3; r++) m.ellipsoid({0, y0 + 0.02f, 0.12f + r * 0.08f}, {0.205f, 0.15f, 0.012f}, dk, 0.7f); // ribs
            m.ellipsoid({0, y0, -0.3f}, {0.15f, 0.13f, 0.16f}, sk);                // hips
            for (int s2 = 0; s2 < 4; s2++) { // legs: two segments, front knees back, hind knees forward
                bool front = s2 < 2;
                float side = (s2 & 1) ? 1.0f : -1.0f;
                float ph = e.anim + (s2 == 0 || s2 == 3 ? 0.0f : PI);
                float th = std::sin(ph) * 0.5f * stride;
                float bend = (front ? 1.0f : -1.0f) * (0.35f + std::max(0.0f, -std::cos(ph)) * 0.6f * stride);
                Vec3 top{side * 0.15f, y0 - 0.02f, front ? 0.3f : -0.3f};
                Vec3 knee = top + Vec3{0, -0.27f * std::cos(th - bend * 0.5f), 0.27f * std::sin(th - bend * 0.5f)};
                Vec3 foot = knee + Vec3{0, -std::max(0.05f, knee.y - 0.04f), 0.27f * std::sin(th + bend * 0.5f) * 0.5f};
                m.capsule(top, knee, 0.055f, 0.042f, sk);
                m.capsule(knee, foot, 0.04f, 0.035f, sk);
                m.ellipsoid(foot + Vec3{0, 0, 0.05f}, {0.05f, 0.025f, 0.08f}, dk, 0.6f);
            }
            Vec3 head{0, y0 + 0.08f + head_up, 0.62f};
            m.capsule({0, y0 + 0.04f, 0.38f}, head + Vec3{0, -0.02f, -0.08f}, 0.07f, 0.065f, sk, false);
            m.ellipsoid(head, {0.11f, 0.12f, 0.14f}, sk);
            float jaw = e.state == EntState::Chase ? 0.06f : 0.02f;
            m.ellipsoid(head + Vec3{0, -0.08f - jaw, 0.05f}, {0.08f, 0.035f, 0.1f}, dk, 0.7f);
            m.ellipsoid(head + Vec3{0, 0.06f, -0.03f}, {0.13f, 0.09f, 0.15f}, hair, 0.8f);  // matted hair
            m.ellipsoid({0, y0 + 0.13f, 0.05f}, {0.12f, 0.05f, 0.36f}, hair, 0.8f);
            for (int st = 0; st < 6; st++) { // hanging strands
                float sx = (st % 3 - 1) * 0.08f, sz = st < 3 ? 0.6f : 0.4f;
                Vec3 a{sx, st < 3 ? head.y + 0.02f : y0 + 0.12f, sz};
                m.capsule(a, a + Vec3{sx * 0.6f, -0.32f + std::sin(time * 2 + st) * 0.02f, 0.03f}, 0.018f, 0.008f, hair, false);
            }
            if (ps.lean > 0.01f) m.pop_pose();
            break;
        }
        case EntityType::SkinStealer: {
            // almost a person. The skin doesn't fit: patchy, stretched, raw at the seams
            Humanoid h;
            h.leg = 1.0f; h.torso = 0.62f; h.neck = 0.16f;
            h.upper_arm = 0.42f; h.forearm = 0.44f; h.shoulder_w = 0.21f;
            h.limb_r = 0.058f; h.arm_r = 0.042f;
            h.head = {0.11f, 0.15f, 0.125f};
            h.skin = {0.8f, 0.72f, 0.65f}; h.top = {0.74f, 0.58f, 0.52f}; h.legs = {0.78f, 0.68f, 0.62f}; // sallow, a size too big
            h.feet = {0.6f, 0.45f, 0.4f}; h.hands = {0.85f, 0.7f, 0.62f}; h.hair = {0.12f, 0.08f, 0.06f};
            h.phase = e.anim; h.stride_len = 1.0f / 2.2f; /* (1.5: the sim advances anim 2.2 per metre) */ h.stride = stride; h.lean = 0.18f + breathe;
            h.arm_forward = ease(ps.arms, e.state == EntState::Chase ? (lunge ? 1.1f : 0.5f) : 0.05f, 6.0f);
            h.head_tilt = 0.12f;
            h.build(m);
            Rgb raw{0.55f, 0.1f, 0.08f}, hole{0.02f, 0.0f, 0.0f};
            m.push_pose(h.head_c, h.head_tilt);
            for (int s2 = -1; s2 <= 1; s2 += 2) m.ellipsoid(h.head_c + Vec3{s2 * 0.045f, 0.025f, 0.1f}, {0.03f, 0.025f, 0.03f}, hole, 0.6f); // eye holes
            m.ellipsoid(h.head_c + Vec3{0, -0.06f, 0.105f}, {0.065f, 0.012f, 0.025f}, hole, 0.6f);                      // a mouth too wide
            m.pop_pose();
            m.ellipsoid(h.chest_c + Vec3{-0.07f, 0.0f, 0.1f}, {0.06f, 0.11f, 0.03f}, raw, 0.6f); // where the skin is stitched on
            m.ellipsoid(h.chest_c + Vec3{0.09f, -0.15f, 0.1f}, {0.05f, 0.05f, 0.025f}, raw, 0.6f);
            m.ellipsoid((h.shoulder[1] + h.hand[1]) * 0.5f, {0.05f, 0.08f, 0.05f}, raw, 0.6f);
            // 1.4: coarse black stitches across the seams, skin sagging at the throat
            const Rgb thread{0.05f, 0.03f, 0.03f};
            for (int k = 0; k < 5; k++) {
                Vec3 c = h.chest_c + Vec3{-0.07f, -0.09f + k * 0.045f, 0.13f};
                m.tube(c + Vec3{-0.035f, 0, 0}, c + Vec3{0.035f, 0.008f, 0}, 0.004f, thread, false, 0.4f);
            }
            for (int k = 0; k < 3; k++) {
                Vec3 c = h.chest_c + Vec3{0.09f, -0.18f + k * 0.03f, 0.125f};
                m.tube(c + Vec3{-0.03f, -0.005f, 0}, c + Vec3{0.03f, 0.005f, 0}, 0.004f, thread, false, 0.4f);
            }
            m.ellipsoid(h.neck_base + Vec3{0, 0.03f, 0.05f}, {0.06f, 0.05f, 0.045f}, h.skin, 0.6f); // a sagging fold
            break;
        }
        case EntityType::Partygoer: {
            // =) a round yellow party guest: white gloves, purple shoes, a party hat
            Humanoid h;
            h.bare_head = false; // (1.4: no face of its own)
            h.leg = 0.78f; h.torso = 0.55f; h.neck = 0.04f;
            h.hip_w = 0.13f; h.shoulder_w = 0.25f;
            h.upper_arm = 0.3f; h.forearm = 0.28f;
            h.limb_r = 0.075f; h.arm_r = 0.06f;
            h.chest = {0.25f, 0.21f, 0.17f}; h.belly = {0.25f, 0.24f, 0.19f}; h.head = {0.19f, 0.19f, 0.17f};
            Rgb y{0.95f, 0.8f, 0.2f};
            h.skin = y; h.top = y; h.legs = y; h.feet = {0.25f, 0.12f, 0.35f}; h.hands = {0.96f, 0.96f, 0.93f}; h.has_hair = false;
            h.phase = e.anim; h.stride_len = 1.0f / 2.2f; /* (1.5: the sim advances anim 2.2 per metre) */ h.stride = stride * 0.8f; h.arm_swing = 0.4f;
            h.arm_forward = ease(ps.arms, e.state == EntState::Chase ? 0.9f : 0.0f, 4.0f); // arms out for a hug
            h.build(m);
            Vec3 ht = h.head_c + Vec3{0, h.head.y * 0.85f, 0};
            m.cone(ht, ht + Vec3{0.02f, 0.3f, 0}, 0.11f, {0.85f, 0.15f, 0.2f});
            m.ellipsoid(ht + Vec3{0.02f, 0.31f, 0}, {0.03f, 0.03f, 0.03f}, {1, 0.9f, 0.3f}, 0.6f);
            break;
        }
        case EntityType::Landlord: {
            // a walking shadow in a good suit: fedora, briefcase, no face at all
            Humanoid h;
            h.bare_head = false; // (1.4: no face of its own)
            h.leg = 1.0f; h.torso = 0.66f; h.neck = 0.1f; h.shoulder_w = 0.23f;
            h.upper_arm = 0.34f; h.forearm = 0.32f; h.limb_r = 0.065f; h.arm_r = 0.05f;
            h.chest = {0.22f, 0.24f, 0.13f}; h.belly = {0.19f, 0.2f, 0.12f}; h.head = {0.105f, 0.13f, 0.115f};
            Rgb shadow{0.015f, 0.015f, 0.02f}, suit{0.07f, 0.07f, 0.08f};
            h.skin = shadow; h.top = suit; h.legs = suit; h.feet = {0.02f, 0.02f, 0.02f}; h.hands = shadow; h.has_hair = false;
            h.phase = e.anim; h.stride_len = 1.0f / 2.2f; /* (1.5: the sim advances anim 2.2 per metre) */ h.stride = stride; h.arm_swing = 0.35f;
            h.lean = ease(ps.lean, e.state == EntState::Chase ? 0.22f : 0.03f, 4.0f) + breathe;
            h.arm_forward = ease(ps.arms, lunge ? 1.0f : 0.0f, 6.0f);
            h.build(m);
            Vec3 hat = h.head_c + Vec3{0, h.head.y * 0.62f, 0};
            m.push_pose(h.head_c, h.head_tilt);
            m.ellipsoid(hat, {0.2f, 0.012f, 0.2f}, suit, 0.9f);                       // brim
            m.ellipsoid(hat + Vec3{0, 0.07f, 0}, {0.115f, 0.08f, 0.115f}, suit, 0.8f); // crown
            m.ellipsoid(hat + Vec3{0, 0.025f, 0}, {0.118f, 0.02f, 0.118f}, {0.2f, 0.02f, 0.02f}, 0.7f); // the band
            m.pop_pose();
            Vec3 hd = h.hand[1];
            m.box(hd + Vec3{0, -0.2f, 0.02f}, {0.06f, 0.16f, 0.21f}, {0.18f, 0.1f, 0.05f}); // the briefcase
            m.box(hd + Vec3{0, -0.02f, 0.02f}, {0.015f, 0.03f, 0.06f}, {0.3f, 0.25f, 0.1f});
            // 1.4: a shirt collar, a dark red tie, lapels
            m.push_pose(h.hip_c, h.lean, h.twist * 0.6f);
            {
                const float py = h.hip_c.y, T = h.torso, fz = h.chest.z * 1.02f;
                m.box({0, py + T * 0.9f, fz * 0.82f}, {0.035f, 0.025f, 0.01f}, {0.75f, 0.74f, 0.7f});
                m.capsule({0, py + T * 0.88f, fz * 0.85f + 0.006f}, {0, py + T * 0.42f, h.belly.z * 0.95f + 0.008f}, 0.016f, 0.024f, {0.3f, 0.03f, 0.04f}, false);
                for (int sd = -1; sd <= 1; sd += 2)
                    m.capsule({sd * 0.05f, py + T * 0.9f, fz * 0.88f}, {sd * 0.085f, py + T * 0.55f, fz + 0.004f}, 0.012f, 0.016f, {0.1f, 0.1f, 0.115f}, false);
            }
            m.pop_pose();
            break;
        }
        case EntityType::Deathmoth: {
            // 1.7 (modelled to the wiki's Entity 4): a dog-sized moth, grey coarse hair, dark brown carapace, four ragged wings
            // that beat fast, feathered antennae, a needle for a mouth. It hovers about a metre up.
            const bool female = (e.id % 3u) == 0;
            Rgb shell{0.23f, 0.16f, 0.12f}, fur{0.55f, 0.55f, 0.53f}, wing{0.5f, 0.5f, 0.47f}, wing2{0.36f, 0.35f, 0.33f};
            float beat = std::sin(time * (female ? 22.0f : 30.0f) + e.id) * 0.75f;
            float s = female ? 1.0f : 0.8f;
            m.push_pose({0, 0, 0}, ease(ps.lean, e.state == EntState::Chase ? 0.35f : 0.0f, 6.0f));
            m.ellipsoid({0, 0, -0.18f * s}, {0.1f * s, 0.1f * s, 0.24f * s}, shell);                 // abdomen
            for (int sg = 0; sg < 4; sg++) m.ellipsoid({0, 0.0f, (-0.1f - sg * 0.1f) * s}, {0.105f * s, 0.105f * s, 0.012f}, {0.36f, 0.3f, 0.24f}, 0.6f); // segments
            m.ellipsoid({0, 0.02f, 0.06f * s}, {0.1f * s, 0.095f * s, 0.12f * s}, fur);              // thorax
            m.ellipsoid({0, 0.03f, 0.2f * s}, {0.055f * s, 0.055f * s, 0.055f * s}, shell);          // head
            for (int sd = -1; sd <= 1; sd += 2) {
                m.ellipsoid({sd * 0.04f * s, 0.05f, 0.235f * s}, {0.028f * s, 0.032f * s, 0.022f * s}, {0.02f, 0.02f, 0.02f}, 0.7f); // compound eyes
                m.capsule({sd * 0.02f, 0.07f, 0.23f * s}, {sd * 0.11f * s, 0.2f, 0.34f * s}, 0.006f, 0.004f, shell, false);          // antennae
                for (int f = 0; f < 3; f++) m.capsule({sd * (0.07f + f * 0.014f) * s, 0.13f + f * 0.02f, (0.28f + f * 0.02f) * s}, {sd * (0.1f + f * 0.016f) * s, 0.2f, (0.32f + f * 0.02f) * s}, 0.004f, 0.002f, fur, false);
                // forewing and hindwing: flat triangles that rotate about the shoulder
                float a = beat * (female ? 0.5f : 0.6f);
                Vec3 sh{sd * 0.08f * s, 0.07f, 0.08f * s};
                Vec3 tip{sd * std::cos(a) * 0.42f * s, 0.07f + std::sin(a) * 0.42f * s, -0.04f * s};
                Vec3 back{sd * std::cos(a) * 0.3f * s, 0.07f + std::sin(a) * 0.3f * s, -0.34f * s};
                Vec3 nrm{0, 1, 0};
                m.tri(sh, nrm, tip, nrm, back, nrm, wing);
                m.tri(sh, nrm * -1.0f, back, nrm * -1.0f, tip, nrm * -1.0f, wing);
                Vec3 tip2{sd * std::cos(a * 0.8f) * 0.34f * s, 0.07f + std::sin(a * 0.8f) * 0.34f * s, -0.22f * s};
                m.tri(sh, nrm, back, nrm, tip2, nrm, wing2);
                m.tri(sh, nrm * -1.0f, tip2, nrm * -1.0f, back, nrm * -1.0f, wing2);
                for (int lg = 0; lg < 3; lg++) { // six clawed legs tucked under
                    Vec3 top{sd * 0.06f * s, -0.05f, (0.12f - lg * 0.1f) * s};
                    m.capsule(top, top + Vec3{sd * 0.07f, -0.17f, 0.02f - lg * 0.02f}, 0.012f, 0.006f, shell, false);
                }
            }
            m.cone({0, 0.0f, 0.24f * s}, {0, -0.03f, 0.36f * s}, 0.008f, {0.15f, 0.12f, 0.1f}); // the needle
            m.pop_pose();
            break;
        }
        case EntityType::DeathRat: {
            // 1.7 (Entity 24): a house rat, black fur, two brown horns with red glowing tips
            Rgb fur{0.09f, 0.07f, 0.06f}, horn{0.38f, 0.22f, 0.12f}, tail{0.35f, 0.24f, 0.22f};
            float run = e.state == EntState::Chase ? 1.0f : stride;
            float y0 = 0.1f;
            m.ellipsoid({0, y0 + 0.02f, -0.02f}, {0.07f, 0.065f, 0.17f}, fur);
            m.ellipsoid({0, y0 + 0.02f, 0.15f}, {0.05f, 0.05f, 0.07f}, fur);
            m.cone({0, y0 + 0.01f, 0.2f}, {0, y0 - 0.005f, 0.285f}, 0.035f, fur);                     // snout
            m.ellipsoid({0, y0 - 0.005f, 0.285f}, {0.012f, 0.012f, 0.012f}, {0.5f, 0.25f, 0.25f}, 0.5f);
            for (int sd = -1; sd <= 1; sd += 2) {
                m.ellipsoid({sd * 0.03f, y0 + 0.06f, 0.17f}, {0.018f, 0.018f, 0.012f}, {0.7f, 0.05f, 0.04f}, 0.6f); // eyes
                m.ellipsoid({sd * 0.055f, y0 + 0.07f, 0.1f}, {0.025f, 0.03f, 0.008f}, {0.45f, 0.3f, 0.3f}, 0.6f);   // ears
                Vec3 hb{sd * 0.03f, y0 + 0.07f, 0.13f};
                m.cone(hb, hb + Vec3{sd * 0.03f, 0.09f, -0.02f}, 0.014f, horn);                          // horns
                m.ellipsoid(hb + Vec3{sd * 0.03f, 0.09f, -0.02f}, {0.011f, 0.011f, 0.011f}, {1.0f, 0.2f + 0.2f * std::sin(time * 6.0f + sd), 0.1f}, 0.5f); // the red tips
                for (int lg = 0; lg < 2; lg++) {
                    float ph = e.anim * 1.6f + (lg ? PI : 0.0f) + (sd > 0 ? PI * 0.5f : 0.0f);
                    float fz = (lg ? -0.1f : 0.1f) + std::sin(ph) * 0.05f * run;
                    m.capsule({sd * 0.05f, y0 + 0.01f, lg ? -0.1f : 0.1f}, {sd * 0.06f, 0.0f, fz}, 0.012f, 0.008f, fur, false);
                }
            }
            for (int sg = 0; sg < 5; sg++) { // tail: five links that sway
                float t0 = sg * 0.07f, sway = std::sin(time * 5.0f + sg * 0.7f) * 0.03f * (sg + 1);
                Vec3 a{sway * (sg ? 1 : 0), y0 + 0.01f - sg * 0.004f, -0.19f - t0};
                m.capsule(a, a + Vec3{std::sin(time * 5.0f + (sg + 1) * 0.7f) * 0.03f * (sg + 2) - sway * (sg ? 1 : 0), -0.004f, -0.07f}, 0.009f - sg * 0.001f, 0.007f - sg * 0.001f, tail, false);
            }
            break;
        }
        case EntityType::Duller: {
            // 1.7 (Entity 6): 2.2 m, dark grey, thin, no face, arms far too long, an unsteady walk
            Humanoid h;
            h.bare_head = false;
            h.leg = 1.15f; h.torso = 0.85f; h.neck = 0.18f; h.hip_w = 0.1f; h.shoulder_w = 0.2f;
            h.upper_arm = 0.85f; h.forearm = 0.95f; h.limb_r = 0.05f; h.arm_r = 0.035f;
            h.chest = {0.17f, 0.3f, 0.1f}; h.belly = {0.13f, 0.28f, 0.09f}; h.head = {0.09f, 0.14f, 0.1f};
            Rgb sk{0.24f, 0.24f, 0.26f};
            h.skin = sk; h.top = sk; h.legs = {0.2f, 0.2f, 0.22f}; h.feet = {0.15f, 0.15f, 0.16f}; h.hands = {0.28f, 0.26f, 0.3f}; h.has_hair = false;
            h.phase = e.anim; h.stride_len = 1.0f / 1.6f; h.stride = std::min(1.0f, stride * 1.2f); h.arm_swing = 0.25f;
            h.arm_forward = ease(ps.arms, e.state == EntState::Chase ? 0.25f : 0.0f, 4.0f);
            h.lean = 0.08f + std::sin(time * 0.9f + e.id) * 0.05f; h.head_tilt = 0.18f; // swaying, head cocked
            h.build(m);
            m.push_pose(h.head_c, h.head_tilt);
            for (int sd = -1; sd <= 1; sd += 2) m.ellipsoid(h.head_c + Vec3{sd * 0.035f, h.head.y * 0.2f, h.head.z * 0.9f}, {0.018f, 0.025f, 0.01f}, {0.12f, 0.1f, 0.14f}, 0.6f); // shallow dents where eyes would be
            m.pop_pose();
            break;
        }
        case EntityType::Crawler: {
            // 1.7 (Entity 17): a stage five infected person: cut off at the waist, hauling itself along on long arms,
            // white fungus over the shoulders, sharpened nails
            Rgb skin{0.55f, 0.42f, 0.36f}, burnt{0.18f, 0.12f, 0.1f}, fungus{0.91f, 0.9f, 0.85f}, flesh{0.45f, 0.06f, 0.05f};
            float drag = std::sin(e.anim * 1.5f) * 0.5f * (e.speed > 0.1f ? 1.0f : 0.15f);
            float y0 = 0.2f + std::sin(time * 9.0f + e.id) * 0.006f * (e.state == EntState::Chase ? 1.0f : 0.0f);
            m.ellipsoid({0, y0, 0.0f}, {0.2f, 0.15f, 0.34f}, skin);                      // torso
            m.ellipsoid({0, y0 + 0.07f, 0.15f}, {0.22f, 0.13f, 0.2f}, burnt, 0.8f);      // charred back
            m.cone({0, y0 - 0.02f, -0.3f}, {0, y0 - 0.1f, -0.52f}, 0.16f, flesh);        // the ragged stump
            m.ellipsoid({0, y0 + 0.06f, 0.4f}, {0.13f, 0.14f, 0.14f}, skin);             // head
            for (int sd = -1; sd <= 1; sd += 2) {
                m.ellipsoid({sd * 0.05f, y0 + 0.1f, 0.5f}, {0.025f, 0.02f, 0.012f}, {0.75f, 0.05f, 0.05f}, 0.6f); // bloodshot eyes
                float ph = e.anim * 1.5f + (sd > 0 ? PI : 0.0f);
                Vec3 sh{sd * 0.2f, y0 + 0.06f, 0.2f};
                Vec3 hand{sd * 0.3f, 0.03f, 0.55f + std::sin(ph) * 0.3f * (0.3f + drag * drag * 2.0f)};
                Vec3 elbow{sd * 0.42f, y0 + 0.02f, (sh.z + hand.z) * 0.5f - 0.05f};
                m.capsule(sh, elbow, 0.05f, 0.04f, skin, true);
                m.capsule(elbow, hand, 0.04f, 0.03f, skin, true);
                for (int n = -1; n <= 1; n++) m.cone(hand + Vec3{n * 0.012f, 0, 0.015f}, hand + Vec3{n * 0.02f, -0.01f, 0.11f}, 0.007f, {0.85f, 0.82f, 0.7f}); // nails
                m.ellipsoid(sh + Vec3{sd * 0.03f, 0.07f, 0.0f}, {0.1f, 0.06f, 0.1f}, fungus, 0.8f); // fungus on the shoulder
            }
            m.ellipsoid({0.05f, y0 + 0.17f, 0.02f}, {0.09f, 0.04f, 0.12f}, fungus, 0.8f);
            m.ellipsoid({-0.06f, y0 + 0.14f, 0.28f}, {0.06f, 0.035f, 0.07f}, fungus, 0.8f);
            m.ellipsoid({0.0f, y0 + 0.18f + std::sin(time * 3.0f) * 0.004f, -0.12f}, {0.05f, 0.03f, 0.05f}, {1.0f, 0.55f, 0.15f}, 0.5f); // an ember
            break;
        }
        case EntityType::Faceling: {
            // a person-shaped blank: no eyes, no mouth. Black jacket, jeans, a beanie, a knife
            Humanoid h;
            h.bare_head = false; // (1.4: no face of its own)
            h.skin = {0.84f, 0.74f, 0.66f}; h.top = {0.05f, 0.05f, 0.06f}; h.legs = {0.2f, 0.25f, 0.35f};
            h.feet = {0.08f, 0.08f, 0.08f}; h.hands = h.skin; h.has_hair = false;
            h.phase = e.anim; h.stride_len = 1.0f / 2.2f; /* (1.5: the sim advances anim 2.2 per metre) */ h.stride = stride; h.arm_swing = 0.5f;
            h.arm_forward = ease(ps.arms, e.state == EntState::Chase ? (lunge ? 1.1f : 0.35f) : 0.0f, 6.0f);
            h.lean = 0.06f + breathe;
            h.build(m);
            m.push_pose(h.head_c, h.head_tilt);
            m.ellipsoid(h.head_c + Vec3{0, h.head.y * 0.45f, -0.01f}, {h.head.x * 1.08f, h.head.y * 0.62f, h.head.z * 1.08f}, {0.04f, 0.04f, 0.045f}, 0.8f);
            m.pop_pose();
            if (e.state == EntState::Chase) m.cone(h.hand[1], h.hand[1] + Vec3{0, 0.02f, 0.24f}, 0.02f, {0.75f, 0.75f, 0.78f});
            break;
        }
        case EntityType::Mangled: {
            // taller than the buildings: long grey limbs, a small head bent forward, it walks slowly
            Humanoid h;
            h.bare_head = false; // (1.4: no face of its own)
            h.leg = 4.4f; h.torso = 2.5f; h.neck = 0.5f; h.hip_w = 0.32f; h.shoulder_w = 0.62f;
            h.upper_arm = 2.2f; h.forearm = 2.4f; h.limb_r = 0.2f; h.arm_r = 0.14f;
            h.chest = {0.6f, 0.75f, 0.38f}; h.belly = {0.42f, 0.6f, 0.3f}; h.head = {0.32f, 0.42f, 0.36f};
            Rgb flesh{0.42f, 0.38f, 0.36f};
            h.skin = flesh; h.top = flesh; h.legs = {0.36f, 0.33f, 0.31f}; h.feet = {0.25f, 0.22f, 0.2f}; h.hands = flesh; h.has_hair = false;
            h.phase = e.anim * 0.5f; h.stride_len = 1.0f / 1.1f; h.stride = std::min(1.0f, e.speed / 1.2f); h.arm_swing = 0.3f;
            h.lean = 0.42f; h.head_tilt = 0.5f;
            h.build(m);
            for (int s2 = -1; s2 <= 1; s2 += 2) m.ellipsoid(h.head_c + Vec3{s2 * 0.12f, 0.02f, 0.3f}, {0.07f, 0.05f, 0.04f}, {0.02f, 0.0f, 0.0f}, 0.6f);
            break;
        }
        case EntityType::Animation: {
            // a 1930s cartoon: round black body, rubber-hose limbs, white gloves, pie-cut eyes, a grin
            Humanoid h;
            h.bare_head = false; // (1.4: no face of its own)
            h.leg = 0.72f; h.torso = 0.5f; h.neck = 0.02f; h.hip_w = 0.12f; h.shoulder_w = 0.2f;
            h.upper_arm = 0.34f; h.forearm = 0.32f; h.limb_r = 0.035f; h.arm_r = 0.03f;
            h.chest = {0.24f, 0.24f, 0.2f}; h.belly = {0.26f, 0.26f, 0.22f}; h.head = {0.22f, 0.22f, 0.2f};
            Rgb ink{0.03f, 0.03f, 0.03f};
            h.skin = ink; h.top = ink; h.legs = ink; h.feet = {0.35f, 0.18f, 0.1f}; h.hands = {0.97f, 0.97f, 0.95f}; h.has_hair = false;
            h.phase = e.anim; h.stride_len = 1.0f / 2.2f; /* (1.5: the sim advances anim 2.2 per metre) */ h.stride = std::min(1.0f, stride * 1.4f); h.arm_swing = 1.0f;
            h.arm_forward = e.state == EntState::Chase ? 0.7f : 0.0f; // (stop-motion: no easing, it snaps on purpose)
            h.build(m);
            for (int s2 = 0; s2 < 2; s2++) m.ellipsoid(h.hand[s2], {0.09f, 0.08f, 0.09f}, h.hands, 0.7f); // big gloves
            for (int s2 = 0; s2 < 2; s2++) m.ellipsoid(h.foot[s2] + Vec3{0, 0, 0.06f}, {0.09f, 0.06f, 0.15f}, h.feet, 0.7f);
            m.push_pose(h.head_c, h.head_tilt);
            for (int s2 = -1; s2 <= 1; s2 += 2) {
                m.ellipsoid(h.head_c + Vec3{s2 * 0.07f, 0.04f, 0.16f}, {0.055f, 0.08f, 0.05f}, {0.97f, 0.97f, 0.95f}, 0.6f);
                m.ellipsoid(h.head_c + Vec3{s2 * 0.07f, 0.03f, 0.205f}, {0.025f, 0.045f, 0.012f}, ink, 0.5f);
                m.ellipsoid(h.head_c + Vec3{s2 * 0.16f, 0.2f, 0.0f}, {0.1f, 0.1f, 0.03f}, ink, 0.6f); // round ears
            }
            m.ellipsoid(h.head_c + Vec3{0, -0.09f, 0.15f}, {0.12f, 0.035f, 0.06f}, {0.97f, 0.95f, 0.9f}, 0.6f); // grin
            m.pop_pose();
            break;
        }
        case EntityType::FallenAngel: {
            // blue robes, black wings, wounds that never closed. It watches you, head bowed
            Humanoid h;
            h.leg = 0.95f; h.torso = 0.62f;
            Rgb robe{0.22f, 0.3f, 0.5f};
            h.skin = {0.82f, 0.8f, 0.78f}; h.top = robe; h.legs = robe; h.feet = robe; h.hands = h.skin; h.hair = {0.1f, 0.1f, 0.1f};
            h.phase = 0; h.stride = 0; h.head_tilt = 0.35f; h.lean = breathe;
            h.chest = {0.21f, 0.22f, 0.13f}; h.belly = {0.24f, 0.24f, 0.15f}; // the robe widens
            h.build(m);
            m.ellipsoid(h.hip_c + Vec3{0, -0.45f, 0}, {0.26f, 0.5f, 0.2f}, robe, 0.8f);
            Rgb wing{0.03f, 0.03f, 0.035f};
            for (int s2 = -1; s2 <= 1; s2 += 2) { // folded black wings: a bony arm, then long feathers fanning down
                float flap = std::sin(time * 0.8f + e.id) * 0.04f;
                Vec3 root = h.chest_c + Vec3{s2 * 0.1f, 0.15f, -0.13f};
                Vec3 elbow = root + Vec3{s2 * 0.45f, 0.42f + flap, -0.14f};
                Vec3 tip = elbow + Vec3{s2 * 0.35f, 0.18f + flap, -0.04f};
                m.capsule(root, elbow, 0.035f, 0.03f, wing);
                m.capsule(elbow, tip, 0.03f, 0.015f, wing);
                for (int fth = 0; fth < 6; fth++) { // the feathers hang from the arm, longest at the tip
                    float t = fth / 5.0f;
                    Vec3 a = root + (tip - root) * (0.15f + t * 0.85f);
                    float len = 0.55f + t * 0.6f;
                    Vec3 b = a + Vec3{s2 * (0.05f + t * 0.15f), -len, -0.05f - t * 0.03f};
                    m.capsule(a, b, 0.05f - t * 0.012f, 0.008f, wing, false);
                }
            }
            m.ellipsoid(h.chest_c + Vec3{0.08f, -0.05f, 0.13f}, {0.05f, 0.05f, 0.02f}, {0.35f, 0.04f, 0.03f}, 0.6f); // the wound
            break;
        }
        case EntityType::MegMedic: case EntityType::MegScout: {
            // M.E.G. staff wear the same yellow hazmat suit as everyone else down here. The medic has a red
            // cross on a white armband and a bag; the scout carries a rifle (shouldered, or low-ready)
            const bool scout = e.type == EntityType::MegScout;
            const bool ready = scout && e.state == EntState::Chase;
            Humanoid h;
            h.phase = e.anim; h.stride_len = 1.0f / 2.2f; /* (1.5: the sim advances anim 2.2 per metre) */ h.stride = stride; h.lean = 0.04f + breathe;
            h.head_tilt = ease(ps.head, 0.05f, 4.0f);
            const float up = scout ? ease(ps.arms, ready ? 1.0f : 0.0f, 6.0f) : 0.0f;
            if (scout) aim_gun(h, up, 1.0f); // both hands on the rifle (1.5: IK, it doesn't float or poke out of the chest)
            hazmat_suit(m, h, scout ? Rgb{0.15f, 0.25f, 0.6f} : Rgb{0.85f, 0.1f, 0.08f}, (e.id % 3) * 0.3f, cam_d < (s_.entity_detail < 0.8f ? 4.5f : 9.0f)); // (Vita: details only really close)
            const Rgb dark{0.06f, 0.06f, 0.07f}, white{0.92f, 0.92f, 0.9f}, red{0.78f, 0.08f, 0.06f}, wood{0.25f, 0.18f, 0.1f};
            m.box(h.shoulder[0] + Vec3{-0.01f, -0.12f, 0}, {0.055f, 0.045f, 0.055f}, white); // armband
            if (!scout) {
                m.box(h.shoulder[0] + Vec3{-0.067f, -0.12f, 0}, {0.003f, 0.03f, 0.008f}, red);
                m.box(h.shoulder[0] + Vec3{-0.067f, -0.12f, 0}, {0.003f, 0.008f, 0.03f}, red);
                m.box(h.hand[1] + Vec3{0, -0.12f, 0}, {0.12f, 0.09f, 0.07f}, white); // the med bag
                m.box(h.hand[1] + Vec3{0, -0.12f, 0.072f}, {0.03f, 0.008f, 0.002f}, red);
                m.box(h.hand[1] + Vec3{0, -0.12f, 0.072f}, {0.008f, 0.03f, 0.002f}, red);
            } else { // the rifle, in both hands
                draw_gun(m, h, up, 1.0f, wood, dark);
            }
            break;
        }
        case EntityType::Smiler: break;
        default: break;
    }
    if (stunned) m.pop_pose();
    if (!dyn_.empty()) flush_dyn(spr_[SPR_GRIT]);
    if (e.type == EntityType::Partygoer && !stunned) {
        // the =) face, and a balloon on a string
        Vec2 r = yaw_right(e.yaw);
        Vec3 c{e.pos.x + f.x * 0.18f, 1.62f + gy, e.pos.z + f.z * 0.18f};
        Vec3 rr{r.x * 0.15f, 0, r.z * 0.15f}, up{0, 0.15f, 0};
        uint32_t lc = rgba(light, light, light);
        push_quad(c + rr - up, c - rr - up, c - rr + up, c + rr + up, lc);
        flush_dyn(spr_[SPR_PARTY_FACE]);
        Vec3 hand{e.pos.x + r.x * 0.33f, 1.0f + gy, e.pos.z + r.z * 0.33f};
        Vec3 bal{hand.x + std::sin(time * 1.3f + e.id) * 0.1f, 2.45f + gy, hand.z};
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        billboard(bal, 0.38f, 0.46f, rgba(0.85f * light + 0.15f, 0.08f, 0.12f, 1));
        flush_dyn(spr_[SPR_BALLOON]);
        push_quad({hand.x - 0.005f, hand.y, hand.z}, {hand.x + 0.005f, hand.y, hand.z}, {bal.x + 0.005f, bal.y - 0.22f, bal.z}, {bal.x - 0.005f, bal.y - 0.22f, bal.z}, rgba(0.8f, 0.8f, 0.8f));
        flush_dyn(spr_[SPR_WHITE]);
        glDisable(GL_BLEND);
    } else if (e.type == EntityType::Smiler) {
        // just the face: full bright, no fog, so it's the only thing you see in the dark
        float charge = ease(ps.arms, e.state == EntState::Charge ? 1.0f : 0.0f, 3.0f);
        float fade = ease(ps.alpha, e.state == EntState::Retreat ? 0.0f : 1.0f, e.state == EntState::Retreat ? 4.0f : 1.5f); // it fades into the dark
        float flick = (0.85f + 0.15f * std::sin(time * 11 + e.id)) * fade;
        float size = 1.35f + charge * 0.6f;
        Vec3 c{e.pos.x, 1.6f + gy + std::sin(time * 1.7f + e.id) * 0.05f, e.pos.z};
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        billboard(c, size * 2.2f, size * 1.6f, rgba(1, 1, 0.9f, 0.06f * flick));
        flush_dyn(spr_[SPR_GLOW], true, false);
        billboard(c, size, size, rgba(1, 1, 1, 0.9f * flick));
        flush_dyn(spr_[SPR_SMILER], false, false);
        glDepthMask(GL_TRUE);
    } else if (e.type == EntityType::Hound && e.state == EntState::Stare) {
        Vec2 r = yaw_right(e.yaw);
        for (int s2 = -1; s2 <= 1; s2 += 2) {
            Vec3 c{e.pos.x + f.x * 0.75f + r.x * 0.05f * s2, 0.66f + 0.18f + gy, e.pos.z + f.z * 0.75f + r.z * 0.05f * s2};
            billboard(c, 0.06f, 0.06f, rgba(1, 0.9f, 0.6f, 0.9f));
        }
        flush_dyn(spr_[SPR_GLOW], true, false);
    } else if (e.type == EntityType::Bacteria && e.state == EntState::Chase) {
        Vec2 r = yaw_right(e.yaw);
        for (int s2 = -1; s2 <= 1; s2 += 2) {
            Vec3 c{e.pos.x + f.x * 0.55f + r.x * 0.035f * s2, 2.45f + gy, e.pos.z + f.z * 0.55f + r.z * 0.035f * s2};
            billboard(c, 0.05f, 0.05f, rgba(1, 1, 1, 0.8f));
        }
        flush_dyn(spr_[SPR_GLOW], true, false);
    }
}

// Everyone down here wears the same yellow hazmat suit: hood, respirator, visor, black gloves and
// boots, an air tank. `accent` marks who's who (a stripe on the tank and the arm); `wear` adds grime.
// 1.4: a proper hazmat suit, built around the Humanoid body: a baggy coverall with seams, a zip and cargo
// pockets; a full-face mask with a rubber-framed lens, a respirator and two screw-in filters, held on by head
// straps; an air tank on a harness with its valve and a hose round to the mask; a belt with pouches; heavy
// gloves and boots taped at the cuffs. Close up you get every detail; further away the small parts go.
void Renderer::hazmat_suit(ModelBuilder& m, Humanoid& h, Rgb accent, float wear, bool close) {
    const float g = 1.0f - wear * 0.22f;
    const Rgb suit{0.86f * g, 0.71f * g, 0.13f * g}, suit2{0.78f * g, 0.63f * g, 0.11f * g}, seam{0.6f * g, 0.48f * g, 0.08f * g};
    const Rgb rubber{0.06f, 0.06f, 0.065f}, rubber2{0.11f, 0.11f, 0.115f}, tape{0.5f, 0.5f, 0.48f}, steel{0.62f, 0.63f, 0.66f};
    const Rgb webbing{0.1f, 0.1f, 0.1f}, glass{0.06f, 0.09f, 0.11f}, filter{0.24f, 0.26f, 0.2f};
    h.top = suit; h.legs = suit2; h.feet = rubber; h.hands = rubber; h.skin = suit; h.has_hair = false; h.bare_head = false;
    h.head = {0.12f, 0.14f, 0.125f};
    h.chest = {0.2f, 0.2f, 0.13f}; h.belly = {0.175f, 0.175f, 0.12f};
    h.limb_r = 0.066f; h.arm_r = 0.047f; h.bulk = 1.1f;
    h.fingers = close;
    h.build(m);
    const float B = h.bulk;
    // ----- on the body (in the body's own frame: it leans and turns with the walk)
    m.push_pose(h.hip_c, h.lean, h.twist * 0.6f);
    const float py = h.hip_c.y, T = h.torso;
    const float fz = h.chest.z * 1.02f * B, bz = -h.chest.z * 1.0f * B; // front and back of the chest
    m.tube({0, py + T * 0.22f, h.belly.z * 0.95f * B + 0.004f}, {0, py + T * 0.9f, h.chest.z * 0.82f * B + 0.004f}, 0.007f, rubber2, false, 0.5f); // the zip
    if (close) {
        m.box({0.0f, py + T * 0.88f, h.chest.z * 0.82f * B + 0.012f}, {0.008f, 0.014f, 0.004f}, steel);                       // its pull
        for (int sd = -1; sd <= 1; sd += 2) {
            m.tube({sd * h.belly.x * 0.98f * B, py + 0.05f, 0}, {sd * h.chest.x * 1.04f * B, py + T * 0.8f, 0}, 0.006f, seam, false, 0.5f); // side seams
            m.box({sd * 0.085f, py + T * 0.7f, fz + 0.006f}, {0.045f, 0.05f, 0.01f}, suit2);                                       // chest pockets
            m.box({sd * 0.085f, py + T * 0.745f, fz + 0.013f}, {0.047f, 0.012f, 0.006f}, seam);                                     // their flaps
        }
    }
    // the harness: straps over both shoulders down to the belt, a chest strap and a buckle
    for (int sd = -1; sd <= 1; sd += 2) {
        m.capsule({sd * 0.09f, py + T * 0.35f, fz * 0.92f}, {sd * 0.1f, py + T * 0.86f, fz * 0.95f}, 0.012f, 0.012f, webbing, false);
        m.capsule({sd * 0.1f, py + T * 0.86f, fz * 0.95f}, {sd * 0.12f, py + T + 0.02f, 0.0f}, 0.012f, 0.012f, webbing, false);
        m.capsule({sd * 0.12f, py + T + 0.02f, 0.0f}, {sd * 0.09f, py + T * 0.8f, bz - 0.01f}, 0.012f, 0.012f, webbing, false);
    }
    m.box({0, py + T * 0.68f, fz + 0.012f}, {0.1f, 0.012f, 0.006f}, webbing);
    m.box({0, py + T * 0.68f, fz + 0.02f}, {0.02f, 0.016f, 0.006f}, steel);
    // the biohazard patch
    m.ellipsoid({0.0f, py + T * 0.56f, fz * 0.97f}, {0.045f, 0.045f, 0.012f}, rubber, 0.6f);
    m.ellipsoid({0.0f, py + T * 0.56f, fz * 0.97f + 0.006f}, {0.028f, 0.028f, 0.01f}, suit, 0.5f);
    // the air tank: a cylinder with domed ends on a back plate, a valve, a regulator, a stripe
    const Rgb tank{0.78f * g, 0.78f * g, 0.74f * g};
    const float tz = bz - 0.085f;
    m.box({0, py + T * 0.62f, bz - 0.012f}, {0.11f, 0.19f, 0.014f}, rubber2);
    m.tube({0, py + T * 0.32f, tz}, {0, py + T * 0.92f, tz}, 0.072f, tank, false);
    m.ellipsoid({0, py + T * 0.92f, tz}, {0.072f, 0.05f, 0.072f}, tank, 0.6f);
    m.ellipsoid({0, py + T * 0.32f, tz}, {0.072f, 0.04f, 0.072f}, tank, 0.6f);
    const ModelBuilder::Ring stripe[2] = {{{0, py + T * 0.7f, tz}, 0.075f, 0.075f}, {{0, py + T * 0.74f, tz}, 0.075f, 0.075f}};
    m.loft(stripe, 2, accent);                                                                                                            // stripe
    m.tube({0, py + T * 0.92f + 0.04f, tz}, {0, py + T * 0.92f + 0.08f, tz}, 0.016f, steel);                                              // valve
    if (close) {
        m.torus({0, py + T * 0.92f + 0.09f, tz}, {0, 1, 0}, 0.026f, 0.006f, rubber2);                                                    // its hand wheel
        m.box({0.035f, py + T * 0.92f + 0.06f, tz}, {0.02f, 0.016f, 0.016f}, steel);                                                      // regulator
    }
    for (int sd = -1; sd <= 1; sd += 2) m.box({sd * 0.075f, py + T * 0.5f, tz}, {0.008f, 0.012f, 0.08f}, webbing);                        // tank straps
    // the belt, its buckle, a pouch on each hip
    m.torus({0, py + 0.07f, 0.0f}, {0, 1, 0}, (h.hip_w + h.limb_r * 1.2f) * B, 0.016f, webbing);
    m.box({0, py + 0.07f, h.belly.z * 0.98f * B + 0.012f}, {0.03f, 0.02f, 0.008f}, steel);
    for (int sd = -1; sd <= 1; sd += 2) {
        m.box({sd * (h.hip_w + h.limb_r * 1.2f) * B, py + 0.03f, 0.04f}, {0.025f, 0.05f, 0.05f}, suit2);
        if (close) m.box({sd * ((h.hip_w + h.limb_r * 1.2f) * B + 0.005f), py + 0.075f, 0.04f}, {0.026f, 0.012f, 0.052f}, seam);
    }
    m.pop_pose();
    // ----- the hose from the regulator over the right shoulder round to the mask's side
    {
        Vec3 up{0, std::cos(h.lean), std::sin(h.lean)}, fwd{0, -std::sin(h.lean), std::cos(h.lean)};
        Vec3 a = h.hip_c + up * (T * 0.92f + 0.06f) + fwd * (bz - 0.085f) + Vec3{0.04f, 0, 0};
        Vec3 c = h.head_c + Vec3{0.075f, -0.11f, 0.08f};
        Vec3 b = h.shoulder[1] + Vec3{-0.02f, 0.08f, -0.06f};
        const int N = close ? 6 : 3;
        Vec3 prev = a;
        for (int k = 1; k <= N; k++) {
            float t = (float)k / N;
            Vec3 p = a * ((1 - t) * (1 - t)) + b * (2 * (1 - t) * t) + c * (t * t);
            m.tube(prev, p, 0.014f, rubber2, false, 0.5f);
            prev = p;
        }
    }
    // ----- arms and legs: knee pads, heavy gloves with tape at the cuff, boots with tape at the top
    for (int sd = 0; sd < 2; sd++) {
        Vec3 d = h.hand_dir[sd];
        m.capsule(h.wrist[sd] - d * 0.075f, h.wrist[sd] + d * 0.02f, h.arm_r * 1.1f * B, h.arm_r * 0.95f * B, rubber, false);  // glove gauntlet
        m.torus(h.wrist[sd] - d * 0.07f, d, h.arm_r * 1.12f * B, 0.012f, tape);
        Vec3 kd = h.ankle[sd] - h.knee[sd];
        float kl = kd.len();
        kd = kl > 1e-4f ? kd * (1.0f / kl) : Vec3{0, -1, 0};
        m.capsule(h.ankle[sd] + Vec3{0, -0.02f, 0}, h.ankle[sd] - kd * 0.2f, h.limb_r * 0.8f * B, h.limb_r * 0.82f * B, rubber, false);  // boot shaft
        m.torus(h.ankle[sd] - kd * 0.2f, kd, h.limb_r * 0.84f * B, 0.012f, tape);
        if (close) {
            Vec3 kf = h.knee[sd] + Vec3{0, 0.0f, h.limb_r * 0.95f * B};
            m.ellipsoid(kf, {h.limb_r * 0.85f, h.limb_r * 0.95f, 0.02f}, rubber2, 0.6f);                                           // knee pad
            Vec3 mid = h.knee[sd] + (h.hip_c + Vec3{(sd ? 1.0f : -1.0f) * h.hip_w, 0, 0} - h.knee[sd]) * 0.45f;
            m.box(mid + Vec3{(sd ? 1.0f : -1.0f) * h.limb_r * 1.18f * B, 0, 0}, {0.012f, 0.055f, 0.045f}, suit2);                   // cargo pocket
        }
    }
    m.box(h.shoulder[1] + Vec3{0.014f, -0.13f, 0}, {0.056f, 0.032f, 0.056f}, accent);                                               // arm band (who's who)
    // ----- the head: hood, neck seal, mask
    m.push_pose(h.head_c, h.head_tilt);
    const Vec3 hc = h.head_c;
    m.ellipsoid(hc + Vec3{0, 0.02f, -0.025f}, {0.148f, 0.168f, 0.158f}, suit);                                                         // the hood
    m.torus(hc + Vec3{0, -0.15f, -0.01f}, {0, 1, 0.15f}, 0.1f, 0.018f, seam);                                                          // where it meets the suit
    // the mask: a rubber face seal, a big lens in a frame, the respirator, two filters
    m.ellipsoid(hc + Vec3{0, -0.01f, 0.085f}, {0.118f, 0.13f, 0.07f}, rubber);
    m.ellipsoid(hc + Vec3{0, 0.035f, 0.13f}, {0.09f, 0.062f, 0.03f}, glass, 0.8f);
    if (close) m.ellipsoid(hc + Vec3{-0.035f, 0.055f, 0.152f}, {0.025f, 0.012f, 0.008f}, {0.32f, 0.38f, 0.42f}, 0.5f);               // a glint on the lens
    m.torus(hc + Vec3{0, 0.035f, 0.13f}, {0, 0, 1}, 0.088f, 0.013f, rubber2);                                                          // the lens frame
    m.ellipsoid(hc + Vec3{0, -0.07f, 0.15f}, {0.05f, 0.046f, 0.045f}, rubber, 0.7f);                                                   // respirator
    m.box(hc + Vec3{0, -0.085f, 0.192f}, {0.022f, 0.018f, 0.006f}, rubber2);                                                           // exhale valve
    for (int sd = -1; sd <= 1; sd += 2) {
        Vec3 f0 = hc + Vec3{sd * 0.055f, -0.085f, 0.15f}, f1 = hc + Vec3{sd * 0.105f, -0.115f, 0.185f};
        m.tube(f0, f1, 0.034f, filter);
        if (close) {
            m.torus(f0 + (f1 - f0) * 0.35f, f1 - f0, 0.035f, 0.005f, rubber2);
            m.torus(f0 + (f1 - f0) * 0.7f, f1 - f0, 0.035f, 0.005f, rubber2);
            // head straps: from the mask's edge back round the hood
            m.capsule(hc + Vec3{sd * 0.11f, 0.06f, 0.07f}, hc + Vec3{sd * 0.12f, 0.09f, -0.09f}, 0.008f, 0.008f, webbing, false);
            m.capsule(hc + Vec3{sd * 0.115f, -0.04f, 0.07f}, hc + Vec3{sd * 0.12f, -0.03f, -0.1f}, 0.008f, 0.008f, webbing, false);
        }
    }
    if (close) m.ellipsoid(hc + Vec3{0, 0.03f, -0.165f}, {0.06f, 0.05f, 0.012f}, webbing, 0.6f);                                     // the straps' back pad
    m.pop_pose();
}

void Renderer::draw_player(const World& w, const DrawPlayer& p, float time) {
    static const float COLORS[4][3] = {{0.95f, 0.45f, 0.1f}, {0.15f, 0.7f, 0.75f}, {0.6f, 0.3f, 0.85f}, {0.35f, 0.8f, 0.25f}};
    const float* c = COLORS[p.id & 3];
    float light = clampf(w.light_level(p.pos + Vec3{0, 1.2f, 0}) * 0.75f + 0.15f, 0.12f, 0.95f);
    if (!p.alive) light *= 0.5f;
    const int seg = std::max(4, (int)std::lround((s_.mesh_detail >= 2 ? 10 : 6) * s_.entity_detail));
    ModelBuilder m(dyn_, seg);
    m.place({p.pos.x, p.pos.z}, p.yaw, w.multi_floor() ? p.pos.y : w.floor_y(p.pos.x, p.pos.z));
    m.set_light(light, {0.35f, 0.85f, 0.45f});
    if (!p.alive) m.push_pose({0, 0.15f, 0}, -1.5f); // lying on the floor
    Humanoid h;
    h.phase = p.anim;
    h.stride = p.alive ? std::min(1.0f, p.speed / 2.2f) : 0.0f;
    h.stride_len = p.speed > WALK_SPEED * 1.15f ? 1.0f / 2.6f : 1.0f / 3.2f; // (1.5: matches how fast bob advances per metre)
    h.crouch = p.crouch;
    const ItemType held = (ItemType)p.held;
    const bool holding = held != ItemType::None;
    if (holding) { h.arm_a[1] = 0.7f; h.arm_eb[1] = 0.8f; h.grip[1] = 0.9f; } // the right hand held out in front, closed round it
    if (p.light_on) { h.arm_a[1] = 1.2f; h.arm_eb[1] = 0.25f; }
    // 1.6: what they just did, from the synced shot timer: guns kick up, the crowbar comes down in an arc
    const float kick = is_gun(held) && !p.shot_dry ? clampf(1.0f - p.swing / 0.15f, 0.0f, 1.0f) : 0.0f;
    if (is_gun(held)) aim_gun(h, 0.85f + kick * 0.25f, held == ItemType::Pistol ? 0.55f : 1.0f);
    if (held == ItemType::Crowbar && p.swing < 0.4f) {
        float t = p.swing / 0.4f;                                   // raised, then brought down and across
        h.arm_a[1] = t < 0.3f ? 0.7f + t / 0.3f * 1.9f : 2.6f - (t - 0.3f) / 0.7f * 2.3f;
        h.arm_eb[1] = 0.4f + std::sin(t * PI) * 0.8f;
    }
    // in the air (a jump): knees come up a little
    if (!w.multi_floor() && !w.terrain() && p.pos.y > 0.08f) h.crouch = std::max(h.crouch, std::min(0.45f, p.pos.y));
    if (p.light_on) h.grip[1] = 0.9f;
    if (p.use_t < 0.9f) { float u = std::sin(p.use_t / 0.9f * PI); h.arm_a[1] = 0.7f + u * 1.6f; h.arm_eb[1] = 0.8f + u * 1.2f; } // drinking / throwing
    // emotes: a wave, a point, sitting down, a dance
    float et = p.emote_t;
    switch (p.emote) {
        case 1: h.arm_a[0] = 2.7f; h.arm_eb[0] = 0.5f + std::sin(et * 9.0f) * 0.45f; break;
        case 2: h.arm_a[0] = 1.5f; h.arm_eb[0] = 0.0f; break;
        case 3: h.crouch = 1.0f; h.arm_a[0] = h.arm_a[1] = 0.5f; break;
        case 4: h.arm_a[0] = 1.6f + std::sin(et * 7.0f) * 1.0f; h.arm_a[1] = 1.6f - std::sin(et * 7.0f) * 1.0f; h.phase = et * 7.0f; h.stride = 0.35f;
                m.push_pose({0, 0, 0}, 0, std::sin(et * 3.5f) * 0.6f); break;
        default: break;
    }
    const float pd = (Vec2{p.pos.x, p.pos.z} - Vec2{cam_.eye.x, cam_.eye.z}).len();
    hazmat_suit(m, h, {c[0], c[1], c[2]}, (float)(p.id & 1) * 0.4f, pd < (s_.entity_detail < 0.8f ? 4.5f : 9.0f)); // (the small parts only up close)
    if (p.emote == 4) m.pop_pose();
    // what's in the right hand (1.4: it sits in the closed fist and follows the hand: torches and guns point
    // along the forearm, bottles and tools stand across the grip, nothing floats or pokes into the body)
    Vec3 hd = h.hand[1], d = h.hand_dir[1];
    Vec3 grip_ax = Vec3{0, 1, 0} - d * d.y;                 // across the fist (thumb up)
    float gl = grip_ax.len();
    grip_ax = gl > 0.2f ? grip_ax * (1.0f / gl) : Vec3{0, 0, 1};
    const Rgb dark{0.12f, 0.12f, 0.13f}, steel{0.45f, 0.46f, 0.5f};
    if (p.light_on || held == ItemType::Flashlight) {
        m.tube(hd - d * 0.05f, hd + d * 0.12f, 0.022f, dark);                       // body
        m.tube(hd + d * 0.12f, hd + d * 0.17f, 0.032f, dark);                       // head
        if (p.light_on) m.ellipsoid(hd + d * 0.172f, {0.026f, 0.026f, 0.026f}, {1.0f, 0.96f, 0.8f}, 0.5f);
    } else if (held == ItemType::Crowbar) {
        Vec3 a = hd - grip_ax * 0.18f, b = hd + grip_ax * 0.45f;
        m.tube(a, b, 0.013f, {0.6f, 0.08f, 0.06f});
        m.tube(b, b + d * 0.06f + grip_ax * 0.02f, 0.011f, {0.6f, 0.08f, 0.06f}); // the hook
    } else if (is_gun(held)) {
        draw_gun(m, h, 0.85f + kick * 0.25f, held == ItemType::Pistol ? 0.55f : 1.0f, held == ItemType::Shotgun ? Rgb{0.32f, 0.2f, 0.1f} : dark, dark);
        if (kick > 0.6f) { // 1.6: the muzzle flash everyone else sees
            Vec3 tip = h.hand[0] + h.hand_dir[0] * (held == ItemType::Pistol ? 0.12f : 0.42f);
            m.ellipsoid(tip, {0.05f, 0.05f, 0.05f}, {1.0f, 0.85f, 0.45f}, 0.0f);
        }
        (void)steel;
    } else if (holding) { // a bottle, a can, a box: something small, standing in the hand
        bool drink = held == ItemType::AlmondWater || held == ItemType::EnergyDrink || held == ItemType::MemoryJuice || held == ItemType::SuperAlmond ||
                     held == ItemType::LiquidPain || held == ItemType::CashewWater || held == ItemType::LuckyMilk || held == ItemType::LiquidSilence;
        if (drink) {
            m.tube(hd - grip_ax * 0.06f, hd + grip_ax * 0.1f, 0.03f, {0.7f, 0.82f, 0.92f});
            m.tube(hd + grip_ax * 0.1f, hd + grip_ax * 0.13f, 0.012f, {0.9f, 0.9f, 0.9f}); // the cap
        } else m.box(hd + grip_ax * 0.02f, {0.04f, 0.035f, 0.05f}, {0.8f, 0.78f, 0.7f});
    }
    if (!p.alive) m.pop_pose();
    flush_dyn(spr_[SPR_GRIT]);
    (void)time;
}

// =================================================================== first-person view models
// Drawn in camera space after the world (own depth, own projection), lit by the light where you stand.
void Renderer::draw_viewmodel(const ViewModel& vm_in) {
    ViewModel vm = vm_in;
    const bool reaching = vm.reach > 0 && vm.reach < 1 && !(vm.use > 0 && vm.use < 1);
    if (vm.use > 0 && vm.use < 1) { // drinking, eating, throwing: the item comes up into view (other hands put away)
        vm.item = vm.use_item;
        vm.light_on = false;
    } else if (vm.item == ItemType::None && !reaching) return;
    bool gun = is_gun(vm.item);
    const bool using_item = vm.use > 0 && vm.use < 1;
    const bool holding = using_item || gun || vm.item == ItemType::Crowbar || vm.item == ItemType::Flashlight || vm.light_on;
    if (!holding && !reaching) return;
    glClear(GL_DEPTH_BUFFER_BIT);
    Mat4 proj = Mat4::perspective(54.0f * PI / 180.0f, (float)width / (float)height, 0.01f, 6.0f);
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(proj.m);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_FOG);
    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_TEXTURE_2D);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    const int seg = std::max(5, (int)std::lround((s_.mesh_detail >= 2 ? 12 : 7) * s_.entity_detail));
    ModelBuilder m(dyn_, seg);
    m.place_camera();
    m.set_light(clampf(vm.light, 0.25f, 1.1f), {-0.35f, 0.8f, 0.5f});
    const Rgb gunmetal{0.16f, 0.16f, 0.18f}, steel{0.42f, 0.43f, 0.46f}, wood{0.42f, 0.26f, 0.14f}, polymer{0.11f, 0.11f, 0.11f};
    // your hands: black hazmat gloves, yellow suit sleeves
    const Rgb skin{0.08f, 0.08f, 0.085f}, sleeve{0.8f, 0.66f, 0.12f}, red{0.6f, 0.08f, 0.07f}, olive{0.28f, 0.3f, 0.22f};
    if (reaching) { // the left hand reaches out to grab, open, pull: a door handle, a drawer, something on a table
        float u = std::sin(vm.reach * PI);
        Vec3 hand{-0.16f + u * 0.08f, -0.3f + u * 0.2f, -0.32f - u * 0.3f};
        m.capsule(hand + Vec3{-0.05f, -0.14f, 0.28f}, hand + Vec3{0, -0.02f, 0.06f}, 0.045f, 0.04f, sleeve);
        m.ellipsoid(hand, {0.045f, 0.04f, 0.055f}, skin);
        for (int k = 0; k < 4; k++) m.capsule(hand + Vec3{-0.03f + k * 0.02f, 0.0f, -0.04f}, hand + Vec3{-0.03f + k * 0.02f, -0.02f + u * 0.02f, -0.09f}, 0.011f, 0.009f, skin);
    }
    // 1.4: a gloved fist round whatever you're holding: curled fingers and a thumb, a rubber gauntlet taped at
    // the cuff, then the suit's sleeve back toward the elbow
    const Rgb tape{0.5f, 0.5f, 0.48f}, crease{0.66f, 0.54f, 0.1f};
    auto glove = [&](Vec3 c, Vec3 elbow) {
        Vec3 back = elbow - c;
        float bl = back.len();
        back = bl > 1e-4f ? back * (1.0f / bl) : Vec3{0, 0, 1};
        m.ellipsoid(c, {0.032f, 0.036f, 0.046f}, skin, 0.8f);
        for (int k = 0; k < 4; k++) {
            float x = -0.019f + k * 0.0125f;
            m.capsule(c + Vec3{x, 0.016f, -0.03f}, c + Vec3{x, -0.006f, -0.042f}, 0.0095f, 0.009f, skin, false);
            m.capsule(c + Vec3{x, -0.006f, -0.042f}, c + Vec3{x * 0.9f, -0.026f, -0.026f}, 0.009f, 0.008f, skin);
        }
        m.capsule(c + Vec3{-0.03f, 0.008f, 0.004f}, c + Vec3{-0.03f, 0.022f, -0.032f}, 0.0105f, 0.009f, skin);   // thumb
        m.capsule(c + back * 0.03f, c + back * 0.095f, 0.035f, 0.04f, skin, false);                               // gauntlet
        m.torus(c + back * 0.09f, back, 0.041f, 0.0065f, tape);
        m.capsule(c + back * 0.095f, elbow, 0.036f, 0.045f, sleeve, false);
        m.torus(c + back * (0.095f + (bl - 0.095f) * 0.55f), back, 0.042f, 0.006f, crease);                      // a fold in the sleeve
    };
    // hand position: lower right, bobbing with your steps, kicking back when you fire
    float bx = 0.17f + vm.sway_x, by = -0.17f + std::sin(vm.bob) * 0.008f + vm.sway_y, bz = -0.42f + vm.kick * 0.06f;
    Vec3 grip{bx, by, bz};
    float pitch_kick = vm.kick * 0.18f;
    if (holding) {
    if (using_item) {
        // up toward your mouth and back down (drinks tip back), or a throw that leaves the hand
        ItemType it = vm.use_item;
        bool thrown = it == ItemType::Firesalt || it == ItemType::FlashBulb || it == ItemType::GlowStick || it == ItemType::MusicBox || it == ItemType::Chalk;
        bool drink = it == ItemType::AlmondWater || it == ItemType::EnergyDrink || it == ItemType::MemoryJuice || it == ItemType::LiquidPain ||
                     it == ItemType::CashewWater || it == ItemType::LuckyMilk || it == ItemType::SuperAlmond || it == ItemType::LiquidSilence;
        float u = vm.use, arc = std::sin(u * PI);
        Vec3 hand = thrown ? Vec3{0.18f - u * 0.1f, -0.2f + arc * 0.25f, -0.42f - u * 0.4f}
                           : Vec3{0.16f - arc * 0.13f, -0.22f + arc * 0.16f, -0.4f + arc * 0.17f};
        glove(hand, hand + Vec3{0.06f, -0.14f, 0.27f});
        if (!(thrown && u > 0.55f)) { // (the thrown thing has left your hand)
            m.push_pose(hand, drink ? -arc * 0.9f : 0.0f);
            if (drink) {
                Rgb liq = it == ItemType::EnergyDrink ? Rgb{0.2f, 0.8f, 0.3f} : it == ItemType::MemoryJuice ? Rgb{0.55f, 0.2f, 0.7f} :
                          it == ItemType::LiquidPain ? Rgb{0.7f, 0.1f, 0.1f} : it == ItemType::LuckyMilk ? Rgb{0.95f, 0.95f, 0.9f} : Rgb{0.75f, 0.85f, 0.95f};
                m.tube(hand + Vec3{0, -0.05f, 0}, hand + Vec3{0, 0.12f, 0}, 0.032f, liq);           // the bottle
                m.tube(hand + Vec3{0, 0.12f, 0}, hand + Vec3{0, 0.17f, 0}, 0.012f, {0.85f, 0.85f, 0.85f}); // its neck
            } else {
                m.box(hand + Vec3{0, 0.03f, 0}, {0.04f, 0.03f, 0.05f}, thrown ? Rgb{0.85f, 0.4f, 0.15f} : Rgb{0.85f, 0.85f, 0.8f});
            }
            m.pop_pose();
        }
    } else if (gun) {
        m.push_pose(grip, pitch_kick);
        if (vm.item == ItemType::Pistol) {
            m.box(grip + Vec3{0, 0.06f, -0.08f}, {0.017f, 0.025f, 0.11f}, gunmetal);              // slide
            m.box(grip + Vec3{0, 0.085f, -0.17f}, {0.004f, 0.006f, 0.004f}, steel);              // front sight
            m.box(grip + Vec3{0, 0.085f, 0.015f}, {0.012f, 0.006f, 0.004f}, steel);              // rear sight
            m.box(grip + Vec3{0, 0.03f, -0.07f}, {0.015f, 0.012f, 0.09f}, polymer);              // frame
            m.tube(grip + Vec3{0, 0.06f, -0.19f}, grip + Vec3{0, 0.06f, -0.2f}, 0.008f, steel);  // muzzle
            m.push_pose(grip, -0.25f);
            m.box(grip + Vec3{0, -0.02f, 0.005f}, {0.015f, 0.055f, 0.025f}, polymer);           // grip
            m.pop_pose();
            m.capsule(grip + Vec3{0, 0.01f, -0.035f}, grip + Vec3{0, -0.005f, -0.01f}, 0.006f, 0.006f, gunmetal); // trigger guard
        } else if (vm.item == ItemType::Shotgun) {
            m.tube(grip + Vec3{0, 0.065f, 0.0f}, grip + Vec3{0, 0.065f, -0.62f}, 0.017f, gunmetal);
            m.tube(grip + Vec3{0, 0.035f, -0.05f}, grip + Vec3{0, 0.035f, -0.52f}, 0.014f, gunmetal); // magazine tube
            m.box(grip + Vec3{0, 0.045f, 0.03f}, {0.022f, 0.035f, 0.08f}, gunmetal);                  // receiver
            float pump = vm.kick > 0.3f ? 0.05f : 0.0f;
            m.box(grip + Vec3{0, 0.03f, -0.28f + pump}, {0.024f, 0.022f, 0.08f}, wood);              // pump
            m.push_pose(grip + Vec3{0, 0.03f, 0.1f}, 0.25f);
            m.box(grip + Vec3{0, 0.0f, 0.2f}, {0.02f, 0.04f, 0.12f}, wood);                           // stock
            m.pop_pose();
            glove(grip + Vec3{-0.012f, 0.012f, -0.28f}, grip + Vec3{-0.12f, -0.2f, -0.1f}); // other hand on the pump
        } else { // rifle
            m.box(grip + Vec3{0, 0.05f, -0.05f}, {0.02f, 0.035f, 0.12f}, olive);                     // receiver
            m.box(grip + Vec3{0, 0.05f, -0.26f}, {0.022f, 0.028f, 0.1f}, polymer);                   // handguard
            m.tube(grip + Vec3{0, 0.055f, -0.36f}, grip + Vec3{0, 0.055f, -0.55f}, 0.008f, gunmetal); // barrel
            m.tube(grip + Vec3{0, 0.11f, 0.0f}, grip + Vec3{0, 0.11f, -0.16f}, 0.018f, polymer);     // scope
            m.box(grip + Vec3{0, 0.09f, -0.08f}, {0.008f, 0.012f, 0.03f}, polymer);
            m.push_pose(grip + Vec3{0, 0.02f, -0.07f}, 0.25f);
            m.box(grip + Vec3{0, -0.04f, -0.07f}, {0.012f, 0.05f, 0.022f}, polymer);                 // magazine
            m.pop_pose();
            m.box(grip + Vec3{0, 0.04f, 0.15f}, {0.02f, 0.035f, 0.08f}, olive);                      // stock
            glove(grip + Vec3{-0.012f, 0.025f, -0.25f}, grip + Vec3{-0.12f, -0.2f, -0.1f});
        }
        // your hand on the grip and the arm running out of frame
        glove(grip + Vec3{0, -0.005f, 0.01f}, grip + Vec3{0.06f, -0.2f, 0.25f});
        m.pop_pose();
    } else if (vm.item == ItemType::Crowbar) {
        float sw = vm.swing; // 0..1 through the swing arc
        Vec3 cg = grip + Vec3{0.02f, -0.04f, 0.02f};
        m.push_pose(cg, -0.9f + std::sin(sw * PI) * 1.7f, std::sin(sw * PI) * 0.7f, -0.25f);
        Vec3 g2 = cg;
        Vec3 a = g2 + Vec3{0, -0.04f, 0.03f}, b = g2 + Vec3{0, 0.24f, -0.06f};
        (void)grip;
        m.tube(a, b, 0.012f, red);
        m.tube(b, b + Vec3{0.0f, 0.04f, -0.06f}, 0.011f, red);                 // the hook
        m.tube(b + Vec3{0.0f, 0.04f, -0.06f}, b + Vec3{0.0f, 0.0f, -0.09f}, 0.01f, steel);
        m.tube(a, a + Vec3{0, -0.03f, 0.03f}, 0.011f, steel);                   // the flat end
        glove(g2, g2 + Vec3{0.06f, -0.2f, 0.25f});
        m.pop_pose();
    } else { // flashlight
        Vec3 g = grip + Vec3{0.02f, 0.03f, 0};
        m.tube(g + Vec3{0, 0, 0.08f}, g + Vec3{0, 0, -0.1f}, 0.019f, {0.13f, 0.13f, 0.14f});
        m.capsule(g + Vec3{0, 0, -0.1f}, g + Vec3{0, 0, -0.15f}, 0.022f, 0.03f, {0.2f, 0.2f, 0.22f}, false);
        m.tube(g + Vec3{0, 0, -0.15f}, g + Vec3{0, 0, -0.152f}, 0.029f, vm.light_on ? Rgb{2.0f, 2.0f, 1.8f} : Rgb{0.4f, 0.4f, 0.4f});
        glove(g + Vec3{0, -0.01f, 0}, g + Vec3{0.06f, -0.2f, 0.25f});
    }
    } // (holding)
    flush_dyn(spr_[SPR_GRIT]);
    if (gun && vm.kick > 0.6f) { // muzzle flash
        float z = vm.item == ItemType::Pistol ? -0.63f : (vm.item == ItemType::Shotgun ? -1.05f : -0.98f);
        Vec3 c{bx, by + 0.06f, z + 0.42f + bz};
        glEnable(GL_BLEND);
        glDepthMask(GL_FALSE);
        float sz = vm.item == ItemType::Shotgun ? 0.16f : 0.1f;
        push_quad(c + Vec3{-sz, -sz, 0}, c + Vec3{sz, -sz, 0}, c + Vec3{sz, sz, 0}, c + Vec3{-sz, sz, 0}, rgba(1, 0.75f, 0.35f, 1));
        flush_dyn(spr_[SPR_GLOW], true, false);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glEnable(GL_CULL_FACE);
}

// =================================================================== frame
void Renderer::begin_frame(int w, int h) {
    last_draws_ = draws_;
    draws_ = 0;
    width = std::max(1, w);
    height = std::max(1, h);
    scene_w_ = width; scene_h_ = height;
    glViewport(0, 0, width, height);
}

bool Renderer::project(Vec3 p, float& sx, float& sy) const {
    float v[4] = {p.x, p.y, p.z, 1}, e[4], c[4];
    for (int r = 0; r < 4; r++) e[r] = view_[r] * v[0] + view_[4 + r] * v[1] + view_[8 + r] * v[2] + view_[12 + r] * v[3];
    for (int r = 0; r < 4; r++) c[r] = proj_[r] * e[0] + proj_[4 + r] * e[1] + proj_[8 + r] * e[2] + proj_[12 + r] * e[3];
    if (c[3] <= 0.05f) return false;
    sx = (c[0] / c[3] * 0.5f + 0.5f) * width;
    sy = (1 - (c[1] / c[3] * 0.5f + 0.5f)) * height;
    return true;
}

void Renderer::draw_world(const World& w, const Camera& cam, float time, float fog_mult,
                          const std::unordered_set<uint32_t>& picked, const std::vector<DrawEntity>& ents,
                          const std::vector<DrawPlayer>& players, const std::vector<DrawProp>& props,
                          const std::vector<Phantom>& phantoms) {
#if !defined(IRIS_GL_VITA)
    // 1.6: resolution scale. The scene draws into a corner of the framebuffer and the film pass stretches it
    // back over the screen (only once the film shader is known to work, or it'd stay in the corner)
    if (s_.res_scale < 0.99f && film_prog_ && s_.film && !film_failed_) {
        scene_w_ = std::max(1, (int)(width * s_.res_scale));
        scene_h_ = std::max(1, (int)(height * s_.res_scale));
        glViewport(0, 0, scene_w_, scene_h_);
    }
#endif
    cam_ = cam;
    pose_dt_ = clampf(time - last_world_time_, 0.0f, 0.1f);
    last_world_time_ = time;
    if (pose_.size() > 64) // forget entities that haven't been drawn for a while
        for (auto it = pose_.begin(); it != pose_.end();) it = time - it->second.seen > 5.0f ? pose_.erase(it) : std::next(it);
    const LevelInfo& li = w.info();
    // day and night: the sky and the haze go dark (0Zero: pitch black, the others a deep blue)
    const float dk = darkness_;
    float fogc[4] = {li.fog[0], li.fog[1], li.fog[2], 1.0f};
    if (dk > 0) {
        const float night[3] = {w.id() == LevelId::TSG0 ? 0.0f : 0.02f, w.id() == LevelId::TSG0 ? 0.0f : 0.025f, w.id() == LevelId::TSG0 ? 0.0f : 0.05f};
        for (int k = 0; k < 3; k++) fogc[k] = lerpf(li.fog[k], night[k], dk);
    }
    static const bool void_debug = std::getenv("IRIS_VOID_DEBUG") != nullptr; // dev: holes in the world show up magenta
    if (void_debug) glClearColor(1, 0, 1, 1);
    else glClearColor(fogc[0], fogc[1], fogc[2], 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    float far_z = li.outdoor ? s_.view_dist + 60.0f : s_.view_dist + 20.0f;
    Mat4 proj = Mat4::perspective(cam.fov_deg * PI / 180.0f, (float)width / (float)height, 0.08f, far_z);
    Mat4 view = Mat4::fps_view(cam.eye, cam.yaw, cam.pitch);
    if (cam.roll != 0) { // tilt the horizon (sanity effects): rotate around the view axis
        float c = std::cos(cam.roll), s = std::sin(cam.roll);
        Mat4 r = Mat4::identity();
        r.m[0] = c; r.m[1] = s; r.m[4] = -s; r.m[5] = c;
        Mat4 out{};
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 4; j++) {
                float sum = 0;
                for (int k = 0; k < 4; k++) sum += r.m[k * 4 + j] * view.m[i * 4 + k];
                out.m[i * 4 + j] = sum;
            }
        view = out;
    }
    std::copy(proj.m, proj.m + 16, proj_);
    std::copy(view.m, view.m + 16, view_);
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(proj.m);
    glMatrixMode(GL_MODELVIEW);
    glLoadMatrixf(view.m);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glEnable(GL_FOG);
    glFogfv(GL_FOG_COLOR, fogc);
#if defined(IRIS_GL_VITA)
    fog_density_ = li.fog_density_vita * fog_mult;
#else
    fog_density_ = li.fog_density * fog_mult;
#endif
    fog_density_ *= 1.0f + dk * (w.id() == LevelId::TSG0 ? 3.5f : 1.6f); // night closes in
    fog_density_ *= s_.fog_mult; // 1.6: the fog setting
    if (void_debug) fog_density_ = 0.001f;
    glFogf(GL_FOG_DENSITY, fog_density_);
    glEnable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);

    // ----- night sky (outdoor levels): stars, and on the moon, the planets
    if (w.id() == LevelId::L7 || w.id() == LevelId::L9 || w.id() == LevelId::L24 ||
        ((w.id() == LevelId::L70 || w.id() == LevelId::L94) && dk > 0.5f)) { // night skies
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        const float R = far_z * 0.85f;
        bool moon = w.id() == LevelId::L24;
        for (int i = 0; i < (moon ? 420 : 160); i++) {
            float a = hash01(4242, i, 0, 1) * 2 * PI, e = 0.06f + hash01(4242, i, 1, 1) * 1.45f;
            Vec3 d{std::cos(a) * std::cos(e), std::sin(e), std::sin(a) * std::cos(e)};
            float tw = 0.6f + 0.4f * std::sin(time * (1.0f + hash01(4242, i, 2, 1) * 3) + i);
            float sz = R * (0.004f + hash01(4242, i, 3, 1) * 0.005f);
            billboard(cam.eye + d * R, sz, sz, rgba(1, 1, 1, (moon ? 0.9f : 0.45f) * tw));
        }
        flush_dyn(spr_[SPR_STAR], true, false);
        if (moon) {
            struct Pl { float az, el, size, r, g, b; };
            const Pl P[] = {{0.6f, 0.35f, 0.14f, 0.35f, 0.55f, 1.0f},   // the Earth, huge in the sky
                            {2.2f, 0.55f, 0.05f, 0.95f, 0.45f, 0.3f},   // Mars
                            {3.5f, 0.25f, 0.09f, 0.9f, 0.75f, 0.55f},   // Jupiter
                            {4.6f, 0.7f, 0.07f, 0.95f, 0.85f, 0.55f},   // Saturn
                            {5.5f, 0.15f, 0.04f, 0.6f, 0.85f, 0.95f}};  // Neptune
            for (const Pl& p : P) {
                Vec3 d{std::cos(p.az) * std::cos(p.el), std::sin(p.el), std::sin(p.az) * std::cos(p.el)};
                billboard(cam.eye + d * R, R * p.size, R * p.size, rgba(p.r, p.g, p.b, 1));
            }
            flush_dyn(spr_[SPR_PLANET], false, false);
            Vec3 sun{std::cos(1.8f) * 0.8f, 0.6f, std::sin(1.8f) * 0.8f};
            billboard(cam.eye + sun * R, R * 0.12f, R * 0.12f, rgba(1, 0.97f, 0.9f, 1));
            flush_dyn(spr_[SPR_GLOW], true, false);
        }
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
    }

    // ----- static chunks
    Vec2 fwd = yaw_forward(cam.yaw);
    const float half_diag = CHUNK_SIZE * 0.7072f;
    // view cone: half the horizontal field of view (wider when looking up or down, where the
    // view reaches round to the sides), plus a margin for each chunk's bounding circle
    const float aspect = height > 0 ? (float)width / (float)height : 1.7f;
    const float hhalf = std::min(1.5f, std::atan(std::tan(cam.fov_deg * PI / 360.0f) * aspect) + std::fabs(cam.pitch) * 0.9f + 0.08f);
    const float ch = std::cos(hhalf), sh = std::sin(hhalf);
    std::vector<const GpuChunk*>& visible = visible_;
    visible.clear();
    for (auto& kv : chunks_) {
        const GpuChunk& g = kv.second;
        float cx = (g.kx + 0.5f) * CHUNK_SIZE - cam.eye.x, cz = (g.kz + 0.5f) * CHUNK_SIZE - cam.eye.z;
        float d = std::sqrt(cx * cx + cz * cz);
        if (d - half_diag > s_.view_dist) continue;
        float f = cx * fwd.x + cz * fwd.z, r = std::fabs(cx * -fwd.z + cz * fwd.x); // forward / sideways
        if (f < -half_diag) continue;                        // behind the camera
        if (!getenv("IRIS_NOCULL") && d > half_diag * 1.5f && r * ch - f * sh > half_diag) continue; // outside the view cone
        visible.push_back(&g);
    }
    bool retro_shader = use_retro_shader();
    (void)retro_shader; // (Vita: always false)
    // 1.5: every surface of the level is drawn from both sides. Plenty of pieces (furniture, props, the odd
    // house wall) are single faces, and with back faces culled you could see straight through them from
    // behind. Depth testing hides the extra faces almost everywhere, so it costs little.
    glDisable(GL_CULL_FACE);
    for (int mat = 0; mat < MAT_COUNT; mat++) {
        glBindTexture(GL_TEXTURE_2D, tex_[mat]);
        bool emissive = mat == MAT_LIGHT;
        if (emissive) glFogf(GL_FOG_DENSITY, fog_density_ * 0.45f); // lights cut through the haze a bit
        if (mat == MAT_CROP) { glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0.5f); } // hard-edged details
        if (mat == MAT_DECAL) { // 1.6.1+: decals blend (stains, cracks and mould are translucent), only fully clear texels are dropped
            glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0.04f);
            glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
        }
        // decals and light panels lie a hair off a wall / ceiling: always win the depth test (no z-fighting)
        const bool overlay = mat == MAT_DECAL || mat == MAT_LIGHT;
        if (overlay) { glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-1.0f, -4.0f); }
        for (const GpuChunk* g : visible) {
            if (!g->count[mat]) continue;
            glBindBuffer(GL_ARRAY_BUFFER, g->vbo);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g->ibo);
            set_pointers(nullptr);
            draws_++; glDrawElements(GL_TRIANGLES, (GLsizei)g->count[mat], GL_UNSIGNED_INT,
                           (const void*)(uintptr_t)(g->first[mat] * sizeof(uint32_t)));
        }
        if (emissive) glFogf(GL_FOG_DENSITY, fog_density_);
        if (mat == MAT_DECAL) { glDisable(GL_BLEND); glDepthMask(GL_TRUE); }
        if (mat == MAT_DECAL || mat == MAT_CROP) { glDisable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0.02f); }
        if (overlay) glDisable(GL_POLYGON_OFFSET_FILL);
    }
    glEnable(GL_CULL_FACE);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
#if !defined(IRIS_GL_VITA)
    if (retro_shader) iris_glUseProgram(0);
#endif

    // ----- entities and other players (opaque; box models are drawn without culling)
    glDisable(GL_CULL_FACE);
    for (const DrawEntity& e : ents) {
        if (e.type == EntityType::Smiler) continue;
        if (w.id() == LevelId::L94 || e.type == EntityType::Animation) { // Motion: everything moves at 12 frames a second
            DrawEntity q = e;
            q.anim = std::floor(e.anim * 2.0f) / 2.0f;
            draw_entity(w, q, std::floor(time * 12.0f) / 12.0f);
        } else draw_entity(w, e, time);
    }
    for (const DrawPlayer& p : players) draw_player(w, p, time);
    { // 1.3: doors swing on their hinges (eased toward open or shut); drawers people went through hang open
        door_events_.clear();
        ModelBuilder m(dyn_, 6);
        m.set_light(1.0f, {0.35f, 0.85f, 0.45f});
        int nd = 0;
        for (const GpuChunk* g : visible)
            for (const Furn& d : g->doors) {
                uint32_t id = World::door_id(d);
                bool open = w.door_open(id);
                auto it = door_anim_.find(id);
                if (it == door_anim_.end()) it = door_anim_.emplace(id, DoorAnim{open ? 1.0f : 0.0f, open}).first;
                DoorAnim& da = it->second;
                if (da.target != open) { da.target = open; door_events_.push_back({d.hinge + d.shut_dir * 0.55f, open}); }
                da.t = open ? std::min(1.0f, da.t + pose_dt_ * 2.2f) : std::max(0.0f, da.t - pose_dt_ * 3.0f);
                da.seen = time;
                float ang = da.t * da.t * (3 - 2 * da.t) * PI * 0.5f;
                Vec2 dir = d.shut_dir * std::cos(ang) + d.open_dir * std::sin(ang);
                float l = clampf(w.light_level({d.hinge.x, 1.2f, d.hinge.z}) * 0.75f + 0.15f, 0.1f, 1.0f);
                m.set_light(l, {0.35f, 0.85f, 0.45f});
                m.place(d.hinge, std::atan2(-dir.z, dir.x)); // local +x runs along the door
                const Rgb wood{0.42f, 0.29f, 0.17f}, frame{0.36f, 0.25f, 0.15f}, brass{0.75f, 0.6f, 0.3f};
                const float W = d.width;
                // (local frame: x along the leaf, z across it)
                m.box({W * 0.5f, 1.075f, 0}, {W * 0.5f - 0.005f, 1.075f, 0.022f}, wood);
                m.box({W * 0.5f, 1.6f, 0}, {W * 0.36f, 0.36f, 0.026f}, frame);   // panels
                m.box({W * 0.5f, 0.55f, 0}, {W * 0.36f, 0.36f, 0.026f}, frame);
                for (int s2 = -1; s2 <= 1; s2 += 2) { // a handle on both sides
                    m.tube({W - 0.1f, 1.0f, s2 * 0.03f}, {W - 0.1f, 1.0f, s2 * 0.07f}, 0.012f, brass);
                    m.tube({W - 0.1f, 1.0f, s2 * 0.07f}, {W - 0.2f, 1.0f, s2 * 0.07f}, 0.01f, brass);
                }
                if (++nd % 24 == 0) flush_dyn(spr_[SPR_GRIT]);
            }
        if (!dyn_.empty()) flush_dyn(spr_[SPR_GRIT]);
        if (door_anim_.size() > 400)
            for (auto it = door_anim_.begin(); it != door_anim_.end();) it = time - it->second.seen > 10.0f ? door_anim_.erase(it) : std::next(it);
        static const bool all_open = std::getenv("IRIS_SEARCHED_ALL") != nullptr; // (dev: draw every container opened)
        if (searched_ || all_open) { // 1.9: what somebody searched hangs open the way that piece opens
            int no = 0;
            for (const GpuChunk* g : visible)
                for (const Furn& f : g->containers) {
                    if (!all_open && !searched_->count(World::furn_id(f))) continue;
                    Vec2 fd = f.face;
                    if (std::fabs(fd.x) < 0.5f && std::fabs(fd.z) < 0.5f) fd = {0, 1};
                    const bool ax = std::fabs(fd.x) > 0.5f;
                    const float mx = (f.x0 + f.x1) * 0.5f, mz = (f.z0 + f.z1) * 0.5f;
                    const float fw = ax ? (f.z1 - f.z0) * 0.5f : (f.x1 - f.x0) * 0.5f;  // half the front's width
                    const float fdp = ax ? (f.x1 - f.x0) * 0.5f : (f.z1 - f.z0) * 0.5f; // half the depth
                    const float H = f.y1 - f.y0;
                    float l = clampf(w.light_level({mx, 1.0f, mz}) * 0.75f + 0.15f, 0.1f, 1.0f);
                    m.set_light(l, {0.35f, 0.85f, 0.45f});
                    // local frame: origin on the middle of the front face at the floor, +z out of the front, +x along it
                    m.place({mx + fd.x * fdp, mz + fd.z * fdp}, std::atan2(-fd.x, -fd.z), f.y0);
                    const Rgb dark{0.05f, 0.045f, 0.04f};
                    Rgb body{0.40f, 0.28f, 0.17f};
                    switch (f.kind) {
                        case FurnKind::Locker: body = {0.13f, 0.26f, 0.19f}; break;
                        case FurnKind::Fridge: body = {0.86f, 0.86f, 0.84f}; break;
                        case FurnKind::Cabinet: body = H > 1.2f ? Rgb{0.40f, 0.28f, 0.17f} : Rgb{0.52f, 0.53f, 0.54f}; break;
                        case FurnKind::Crate: body = {0.55f, 0.42f, 0.25f}; break;
                        case FurnKind::Boxes: body = {0.62f, 0.48f, 0.3f}; break;
                        case FurnKind::Reception: body = {0.35f, 0.24f, 0.15f}; break;
                        default: break;
                    }
                    const bool door = f.kind == FurnKind::Locker || f.kind == FurnKind::Wardrobe || f.kind == FurnKind::Fridge ||
                                      (f.kind == FurnKind::Cabinet && H > 1.2f);
                    const bool lid = f.kind == FurnKind::Crate || f.kind == FurnKind::Boxes;
                    if (door) { // the door swung open on its hinge, and the dark inside showing where it was
                        const float y0 = 0.04f, y1 = H - 0.04f, hh = (y1 - y0) * 0.5f;
                        m.box({0, y0 + hh, 0.004f}, {fw - 0.025f, hh - 0.01f, 0.004f}, f.kind == FurnKind::Fridge ? Rgb{0.85f, 0.88f, 0.9f} : dark);
                        if (f.kind != FurnKind::Fridge) m.box({0, y0 + hh * 0.9f, 0.006f}, {fw - 0.04f, 0.008f, 0.004f}, {0.2f, 0.2f, 0.2f}); // a shelf edge
                        const float th = f.kind == FurnKind::Fridge ? 0.06f : 0.018f, ang = 1.95f; // ~110 degrees
                        m.push_pose({-fw, 0, 0}, 0, -ang);
                        m.box({-fw + fw, y0 + hh, th * 0.5f}, {fw, hh, th * 0.5f}, body);
                        if (f.kind == FurnKind::Locker) for (int k = 0; k < 3; k++) // the vent slots
                            m.box({0, y1 - 0.12f - k * 0.04f, th + 0.001f}, {fw * 0.6f, 0.006f, 0.002f}, dark);
                        m.pop_pose();
                    } else if (lid) { // the lid off, leaning against the side
                        const float sh = f.kind == FurnKind::Boxes ? 0.48f : 1.0f; // (a stack of boxes narrows towards the top)
                        m.box({0, H + 0.004f, -fdp}, {fw * sh - 0.04f, 0.003f, fdp * sh - 0.04f}, dark); // (just above the top: the model's top is at H)
                        m.push_pose({fw + 0.03f, 0, -fdp}, 0, 0, 1.25f);
                        m.box({fw + 0.03f + fdp * 0.95f, 0.012f, -fdp}, {fdp * 0.95f, 0.012f, fw * 0.95f}, body);
                        m.pop_pose();
                    } else { // a drawer pulled out of the front, flush with it, the right size for the piece
                        const float dh = std::min(0.11f, H * 0.12f), dy = H > 0.9f ? H * 0.62f : H * 0.68f;
                        const float out = std::min(0.32f, fdp * 1.2f), dw = fw * 0.82f;
                        m.box({0, dy, out * 0.5f}, {dw, dh, out * 0.5f}, body);                 // the drawer
                        m.box({0, dy + dh + 0.001f, out * 0.5f - 0.01f}, {dw - 0.02f, 0.002f, out * 0.5f - 0.02f}, dark); // inside
                        m.box({0, dy, out + 0.01f}, {dw + 0.015f, dh + 0.012f, 0.01f}, body); // its front
                        m.box({0, dy + dh * 0.2f, out + 0.025f}, {0.06f, 0.008f, 0.008f}, {0.7f, 0.7f, 0.68f}); // handle
                    }
                    if (++no % 24 == 0) flush_dyn(spr_[SPR_GRIT]);
                }
            if (!dyn_.empty()) flush_dyn(spr_[SPR_GRIT]);
        }
    }
    glEnable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    for (const DrawPlayer& p : players) {
        if (!p.light_on || !p.alive) continue;
        Vec2 f = yaw_forward(p.yaw), r = yaw_right(p.yaw);
        Vec3 hand{p.pos.x + f.x * 0.35f + r.x * 0.25f, 1.25f, p.pos.z + f.z * 0.35f + r.z * 0.25f};
        billboard(hand, 0.25f, 0.25f, rgba(1, 0.97f, 0.85f, 0.9f));
        flush_dyn(spr_[SPR_GLOW], true, false);
        Vec3 tip{hand.x + f.x * 7, 1.0f, hand.z + f.z * 7}; // (not "far": that is a macro on Windows)
        Vec3 sx{r.x * 0.15f, 0, r.z * 0.15f}, sx2{r.x * 1.6f, 0, r.z * 1.6f};
        push_quad(hand - sx, hand + sx, tip + sx2, tip - sx2, rgba(1, 0.95f, 0.8f, 0.10f));
        flush_dyn(spr_[SPR_GLOW], true, true);
    }
    glDisable(GL_BLEND);

    // ----- transparent stuff
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);

    // soft contact shadows under everything that walks (and, with enhanced graphics, under the furniture)
    glDepthMask(GL_FALSE);
    for (const DrawEntity& e : ents)
        if (e.type != EntityType::Smiler) blob_shadow(e.pos, e.type == EntityType::Hound ? 0.75f : 0.55f, e.state == EntState::Stunned ? 0.35f : 0.5f, (w.multi_floor() ? e.y : w.floor_y(e.pos.x, e.pos.z)) + 0.015f);
    for (const DrawPlayer& p : players) blob_shadow({p.pos.x, p.pos.z}, 0.5f, 0.45f, (w.multi_floor() ? p.pos.y : w.floor_y(p.pos.x, p.pos.z)) + 0.015f);
    if (s_.shadows) {
        for (const GpuChunk* g : visible)
            for (const ChunkMesh::Shadow& sh : g->shadows) {
                float d = (Vec2{cam.eye.x, cam.eye.z} - Vec2{sh.x, sh.z}).len();
                if (d > 22.0f) continue;
                float a = 0.55f * clampf((22.0f - d) / 6.0f, 0, 1);
                push_quad({sh.x - sh.hx, sh.y, sh.z + sh.hz}, {sh.x + sh.hx, sh.y, sh.z + sh.hz}, {sh.x + sh.hx, sh.y, sh.z - sh.hz}, {sh.x - sh.hx, sh.y, sh.z - sh.hz}, rgba(0, 0, 0, a));
            }
    }
    if (!dyn_.empty()) flush_dyn(spr_[SPR_GLOW], false, true);
    glDepthMask(GL_TRUE);

    // items: little bobbing billboards with a faint glow so you can spot them nearby
    // 1.2: items sit on what they were left on (no bobbing), with only a faint glint up close
    const float model_d = s_.entity_detail < 0.8f ? 6.0f : 14.0f;
    auto item_billboard = [&](ItemType t, Vec2 p, uint32_t id, float y) {
        float l = clampf(w.light_level({p.x, y + 0.4f, p.z}) * 0.8f + 0.3f, 0.25f, 1.2f);
        float dd = (Vec2{cam.eye.x, cam.eye.z} - p).len();
        if (dd < model_d) { // 1.5: a real object
            ModelBuilder m(dyn_, s_.entity_detail < 0.8f ? 5 : 8);
            m.place(p, hash01(id, 3, 7, 11) * 2 * PI, y);
            m.set_light(l, {0.35f, 0.85f, 0.45f});
            item_model(m, t);
            flush_dyn(spr_[SPR_GRIT]);
            return;
        }
        billboard({p.x, y + 0.15f, p.z}, 0.3f, 0.3f, rgba(l, l, l));
        flush_dyn(spr_[item_sprite(t)]);
        float d = (Vec2{cam.eye.x, cam.eye.z} - p).len();
        if (d > 7.0f) return;
        float pulse = (0.10f + 0.05f * std::sin(time * 3 + (float)(id & 63))) * (1.0f - d / 7.0f);
        billboard({p.x, y + 0.15f, p.z}, 0.6f, 0.6f, t == ItemType::MemoryJuice ? rgba(0.8f, 0.3f, 1, pulse) : rgba(1, 0.95f, 0.7f, pulse));
        flush_dyn(spr_[SPR_GLOW], true, false);
    };
    for (const GpuChunk* g : visible) {
        for (uint32_t id : g->items) {
            if (picked.count(id)) continue;
            int cx, cz;
            World::item_cell(id, cx, cz);
            Vec2 ip;
            float iy;
            w.item_spot(cx, cz, ip, iy);
            item_billboard(w.item(cx, cz), ip, id, iy);
        }
        for (uint32_t id : g->notes) { // 1.3: a note lying on the floor, a little crooked
            int cx, cz;
            World::item_cell(id, cx, cz);
            Vec2 np = w.note_pos(cx, cz);
            float a = (float)(id % 628) * 0.01f, y = w.floor_y(np.x, np.z) + 0.008f;
            float l = clampf(w.light_level({np.x, 0.5f, np.z}) * 0.85f + 0.25f, 0.2f, 1.2f);
            Vec3 u{std::cos(a) * 0.11f, 0, std::sin(a) * 0.11f}, v{-std::sin(a) * 0.15f, 0, std::cos(a) * 0.15f}, c{np.x, y, np.z};
            push_quad(c - u + v, c + u + v, c + u - v, c - u - v, rgba(l, l, l * 0.95f));
            flush_dyn(spr_[SPR_NOTE]);
        }
        for (const Vec3& b : g->balloons) { // Level Fun: balloons drifting under the ceiling
            static const float BC[5][3] = {{0.95f, 0.2f, 0.3f}, {0.2f, 0.55f, 0.95f}, {0.98f, 0.8f, 0.1f}, {0.3f, 0.85f, 0.4f}, {0.8f, 0.3f, 0.9f}};
            int k = (int)(std::fabs(b.x * 7 + b.z * 13)) % 5;
            float sway = std::sin(time * 0.8f + b.x) * 0.05f;
            billboard({b.x + sway, b.y + std::sin(time * 1.1f + b.z) * 0.06f, b.z}, 0.38f, 0.46f, rgba(BC[k][0], BC[k][1], BC[k][2]));
            flush_dyn(spr_[SPR_BALLOON]);
        }
    }
    { // 1.3: objective things show a faint column of light, so they can be found from across a room
        bool any = false;
        for (const DrawProp& p : props) {
            if (p.kind != PropKind::Tape && p.kind != PropKind::Key && !(p.kind == PropKind::Breaker && p.life < 0.5f)) continue;
            float d = (Vec2{cam.eye.x, cam.eye.z} - p.pos).len();
            if (d > 45.0f || d < 1.2f) continue;
            float a = 0.16f * clampf((45.0f - d) / 15.0f, 0, 1) * (0.8f + 0.2f * std::sin(time * 2.0f + p.id));
            bool br = p.kind == PropKind::Breaker;
            Vec3 c{p.pos.x, br ? 2.0f : 1.4f, p.pos.z};
            billboard(c, 0.5f, br ? 1.4f : 2.8f, br ? rgba(1, 0.25f, 0.15f, a) : rgba(0.55f, 0.8f, 1.0f, a));
            any = true;
        }
        if (any) {
            glDepthMask(GL_FALSE);
            flush_dyn(spr_[SPR_GLOW], true, false);
            glDepthMask(GL_TRUE);
        }
    }
    // props: dropped items and burning firesalt
    for (const DrawProp& p : props) {
        float d = (Vec2{cam.eye.x, cam.eye.z} - p.pos).len();
        if (d > s_.view_dist) continue;
        if (p.kind == PropKind::Item) { item_billboard(p.item, p.pos, p.id, std::max(p.y, w.floor_y(p.pos.x, p.pos.z))); continue; }
        if (p.kind == PropKind::Key) { // a keycard, blue with a white stripe, glinting
            float light = clampf(w.light_level({p.pos.x, 0.5f, p.pos.z}) + 0.25f, 0.2f, 1.3f);
            float yaw = (uint8_t)p.item / 255.0f * 2 * PI;
            Part card{0, 0, 0, 0.09f, 0.006f, 0.055f, 0.15f, 0.35f, 0.8f, 0};
            Part stripe{0, 0.006f, -0.02f, 0.09f, 0.002f, 0.012f, 0.95f, 0.95f, 0.95f, 0};
            Part chip{0.03f, 0.006f, 0.015f, 0.018f, 0.002f, 0.015f, 0.85f, 0.7f, 0.2f, 0};
            Vec2 kp = p.pos;
            for (const Part& pt : {card, stripe, chip}) add_part(dyn_, pt, kp, yaw, light);
            flush_dyn(spr_[SPR_WHITE]);
            float pulse = 0.5f + 0.5f * std::sin(time * 2.5f + p.id);
            billboard({p.pos.x, 0.1f, p.pos.z}, 0.45f, 0.45f, rgba(0.5f, 0.75f, 1.0f, 0.10f + 0.12f * pulse));
            flush_dyn(spr_[SPR_GLOW], true, false);
            continue;
        }
        if (p.kind == PropKind::Tape) { // a VHS tape on the floor, with a faint glint so it can be found
            float light = clampf(w.light_level({p.pos.x, 0.5f, p.pos.z}) + 0.25f, 0.2f, 1.3f);
            float yaw = (uint8_t)p.item / 255.0f * 2 * PI;
            const std::string& L = obj_label_;
            if (L == "TAPE" || L.empty()) {
                Part case_{0, 0, 0, 0.19f, 0.026f, 0.105f, 0.06f, 0.06f, 0.07f, 0};
                Part label{0, 0.026f, -0.01f, 0.13f, 0.004f, 0.06f, 0.85f, 0.82f, 0.7f, 0};
                Part reel1{-0.045f, 0.026f, 0.03f, 0.04f, 0.003f, 0.03f, 0.25f, 0.25f, 0.27f, 0};
                Part reel2{0.045f, 0.026f, 0.03f, 0.04f, 0.003f, 0.03f, 0.25f, 0.25f, 0.27f, 0};
                for (const Part& pt : {case_, label, reel1, reel2}) add_part(dyn_, pt, p.pos, yaw, light);
                flush_dyn(spr_[SPR_WHITE]);
            } else { // 1.6: the thing the objective actually asks for (tokens, tools, bottles, letters...)
                ModelBuilder m(dyn_, 7);
                m.place(p.pos, yaw, w.floor_y(p.pos.x, p.pos.z));
                m.set_light(light, {0.35f, 0.85f, 0.45f});
                const Rgb paper{0.88f, 0.86f, 0.78f}, dark{0.12f, 0.12f, 0.13f}, gold{0.85f, 0.7f, 0.25f}, glass{0.45f, 0.7f, 0.6f};
                if (L == "POLAROID") { m.box({0, 0.004f, 0}, {0.05f, 0.003f, 0.06f}, {0.95f, 0.95f, 0.93f}); m.box({0, 0.008f, -0.006f}, {0.042f, 0.002f, 0.042f}, {0.25f, 0.22f, 0.2f}); }
                else if (L == "RECORDER") { m.box({0, 0.04f, 0}, {0.08f, 0.04f, 0.05f}, dark); m.tube({-0.03f, 0.08f, 0}, {-0.03f, 0.09f, 0}, 0.025f, {0.5f, 0.5f, 0.5f}); m.tube({0.03f, 0.08f, 0}, {0.03f, 0.09f, 0}, 0.025f, {0.5f, 0.5f, 0.5f}); }
                else if (L == "TOKEN" || L == "WATCH") { m.tube({0, 0, 0}, {0, 0.012f, 0}, 0.04f, gold); if (L == "WATCH") m.tube({0, 0.012f, 0}, {0, 0.015f, 0}, 0.032f, {0.95f, 0.95f, 0.92f}); }
                else if (L == "GOGGLES") { m.ellipsoid({-0.04f, 0.03f, 0}, {0.035f, 0.025f, 0.03f}, glass); m.ellipsoid({0.04f, 0.03f, 0}, {0.035f, 0.025f, 0.03f}, glass); m.tube({-0.08f, 0.03f, 0}, {0.08f, 0.03f, 0}, 0.006f, dark); }
                else if (L == "WHISTLE") { m.tube({-0.04f, 0.015f, 0}, {0.04f, 0.015f, 0}, 0.015f, {0.9f, 0.85f, 0.2f}); m.tube({0.04f, 0.015f, 0}, {0.07f, 0.015f, 0}, 0.004f, {0.8f, 0.1f, 0.1f}); }
                else if (L == "TOOL") { m.tube({-0.12f, 0.012f, 0}, {0.08f, 0.012f, 0}, 0.012f, {0.55f, 0.56f, 0.6f}); m.box({0.11f, 0.012f, 0}, {0.03f, 0.01f, 0.03f}, {0.55f, 0.56f, 0.6f}); }
                else if (L == "SEED BAG") { m.ellipsoid({0, 0.07f, 0}, {0.1f, 0.07f, 0.08f}, {0.7f, 0.6f, 0.4f}); m.tube({0, 0.13f, 0}, {0, 0.16f, 0}, 0.025f, {0.6f, 0.5f, 0.3f}); }
                else if (L == "CANISTER") { m.tube({0, 0, 0}, {0, 0.14f, 0}, 0.035f, {0.8f, 0.82f, 0.85f}); m.tube({0, 0.14f, 0}, {0, 0.16f, 0}, 0.037f, {0.9f, 0.4f, 0.1f}); }
                else if (L == "LOG" || L == "DIARY") { m.box({0, 0.02f, 0}, {0.07f, 0.02f, 0.09f}, L == "DIARY" ? Rgb{0.35f, 0.18f, 0.12f} : Rgb{0.2f, 0.25f, 0.45f}); m.box({0.003f, 0.02f, 0}, {0.068f, 0.016f, 0.087f}, paper); }
                else if (L == "BOTTLE") { m.tube({0, 0.02f, 0}, {0.16f, 0.02f, 0}, 0.025f, glass); m.tube({0.16f, 0.02f, 0}, {0.21f, 0.02f, 0}, 0.01f, glass); m.box({0.06f, 0.02f, 0}, {0.03f, 0.012f, 0.012f}, paper); }
                else if (L == "MITTEN") { m.ellipsoid({0, 0.02f, 0}, {0.06f, 0.02f, 0.08f}, {0.75f, 0.2f, 0.2f}); m.ellipsoid({0.05f, 0.02f, 0.03f}, {0.02f, 0.018f, 0.03f}, {0.75f, 0.2f, 0.2f}); }
                else if (L == "DISK") { m.box({0, 0.003f, 0}, {0.045f, 0.003f, 0.045f}, dark); m.box({0, 0.007f, -0.02f}, {0.025f, 0.001f, 0.012f}, {0.7f, 0.7f, 0.72f}); }
                else if (L == "FLASHLIGHT") { m.tube({-0.08f, 0.02f, 0}, {0.06f, 0.02f, 0}, 0.02f, dark); m.tube({0.06f, 0.02f, 0}, {0.09f, 0.02f, 0}, 0.028f, dark); }
                else if (L == "CAR KEY") { m.box({0, 0.005f, 0}, {0.02f, 0.005f, 0.015f}, dark); m.box({0.04f, 0.003f, 0}, {0.025f, 0.002f, 0.005f}, {0.75f, 0.75f, 0.78f}); }
                else { m.box({0, 0.002f, 0}, {0.07f, 0.002f, 0.09f}, paper); m.box({0, 0.005f, 0}, {0.05f, 0.001f, 0.002f}, {0.3f, 0.3f, 0.35f}); } // a sheet: receipt, file, letter, map, newspaper
                flush_dyn(spr_[SPR_GRIT]);
            }
            float pulse = 0.5f + 0.5f * std::sin(time * 2.5f + p.id);
            billboard({p.pos.x, 0.12f, p.pos.z}, 0.55f, 0.55f, rgba(0.6f, 0.85f, 1.0f, 0.10f + 0.12f * pulse));
            flush_dyn(spr_[SPR_GLOW], true, false);
            continue;
        }
        if (p.kind == PropKind::Mark) { // a chalk X on the floor, faintly luminous so you can find it again
            float myaw = (uint8_t)p.item / 255.0f * 2 * PI;
            for (int k = 0; k < 2; k++) {
                float a = myaw + PI / 4 + k * PI / 2;
                Vec3 d{std::cos(a) * 0.35f, 0, std::sin(a) * 0.35f}, s2{-std::sin(a) * 0.035f, 0, std::cos(a) * 0.035f};
                Vec3 c{p.pos.x, 0.012f, p.pos.z};
                push_quad(c - d - s2, c + d - s2, c + d + s2, c - d + s2, rgba(0.95f, 0.95f, 0.9f, 0.85f));
            }
            flush_dyn(spr_[SPR_WHITE], false, true);
            billboard({p.pos.x, 0.1f, p.pos.z}, 0.6f, 0.3f, rgba(0.8f, 0.9f, 1.0f, 0.08f));
            flush_dyn(spr_[SPR_GLOW], true, false);
            continue;
        }
        if (p.kind == PropKind::Glow) { // a glow stick on the floor and a pool of green light
            float yaw = (float)(p.id % 17) * 0.37f;
            Part stick{0, 0, 0, 0.03f, 0.03f, 0.2f, 0.4f, 1.0f, 0.45f, 0};
            add_part(dyn_, stick, p.pos, yaw, 1.6f);
            flush_dyn(spr_[SPR_WHITE]);
            float fade = clampf(p.life / 10.0f, 0, 1);
            float r = GLOW_RADIUS * 0.7f;
            push_quad({p.pos.x - r, 0.025f, p.pos.z + r}, {p.pos.x + r, 0.025f, p.pos.z + r}, {p.pos.x + r, 0.025f, p.pos.z - r},
                      {p.pos.x - r, 0.025f, p.pos.z - r}, rgba(0.3f, 1, 0.4f, 0.35f * fade));
            flush_dyn(spr_[SPR_GLOW], true, false);
            billboard({p.pos.x, 0.25f, p.pos.z}, 1.2f, 0.8f, rgba(0.4f, 1, 0.5f, 0.35f * fade));
            flush_dyn(spr_[SPR_GLOW], true, false);
            continue;
        }
        if (p.kind == PropKind::Lure) { // a little music box, notes drifting up from it
            float light = clampf(w.light_level({p.pos.x, 0.5f, p.pos.z}) + 0.3f, 0.3f, 1.2f);
            Part box{0, 0, 0, 0.18f, 0.11f, 0.13f, 0.5f, 0.28f, 0.15f, 0};
            Part lid{0, 0.11f, -0.06f, 0.18f, 0.015f, 0.13f, 0.65f, 0.4f, 0.22f, -0.9f};
            for (const Part& pt : {box, lid}) add_part(dyn_, pt, p.pos, time * 0.3f, light);
            flush_dyn(spr_[SPR_WHITE]);
            for (int k = 0; k < 4; k++) {
                float ph = std::fmod(time * 0.6f + k * 0.25f, 1.0f);
                billboard({p.pos.x + std::sin(ph * 6 + k) * 0.2f, 0.2f + ph * 1.4f, p.pos.z}, 0.08f, 0.08f, rgba(1, 0.95f, 0.7f, (1 - ph) * 0.9f));
            }
            flush_dyn(spr_[SPR_GLOW], true, false);
            continue;
        }
        if (p.kind == PropKind::Breaker) { // a grey fuse box on the wall, red light until it's switched on
            static const float NX[4] = {1, -1, 0, 0}, NZ[4] = {0, 0, 1, -1};
            int side = (int)(uint8_t)p.item & 3;
            Vec2 n{NX[side], NZ[side]};
            float yaw = std::atan2(-n.x, -n.z); // its front faces out of the wall
            float light = clampf(w.light_level({p.pos.x + n.x * 0.5f, 1.4f, p.pos.z + n.z * 0.5f}) + 0.12f, 0.12f, 1.3f);
            bool on = p.life > 0.5f;
            Vec2 at = p.pos + n * 0.07f;
            Part box{0, 1.12f, 0, 0.38f, 0.52f, 0.13f, 0.48f, 0.5f, 0.5f, 0};
            Part door{0, 1.15f, 0.067f, 0.34f, 0.46f, 0.01f, 0.40f, 0.42f, 0.42f, 0};
            Part handle{0.1f, on ? 1.42f : 1.30f, 0.09f, 0.04f, 0.12f, 0.04f, 0.08f, 0.08f, 0.08f, 0};
            Part conduit{-0.12f, 1.64f, -0.02f, 0.05f, 1.2f, 0.05f, 0.35f, 0.36f, 0.36f, 0};
            for (const Part& pt : {box, door, handle, conduit}) add_part(dyn_, pt, at, yaw, light);
            flush_dyn(spr_[SPR_WHITE]);
            float blink = on ? 1.0f : (std::sin(time * 6 + p.id) > 0 ? 1.0f : 0.3f);
            Vec3 led{at.x + n.x * 0.08f, 1.55f, at.z + n.z * 0.08f};
            Vec2 rt = yaw_right(yaw);
            led.x -= rt.x * 0.1f;
            led.z -= rt.z * 0.1f;
            billboard(led, 0.09f, 0.09f, on ? rgba(0.3f, 1, 0.4f, blink) : rgba(1, 0.15f, 0.1f, blink));
            billboard(led, 0.5f, 0.5f, on ? rgba(0.3f, 1, 0.4f, 0.25f) : rgba(1, 0.15f, 0.1f, 0.22f * blink));
            flush_dyn(spr_[SPR_GLOW], true, false);
            continue;
        }
        float fl = 0.85f + 0.15f * std::sin(time * 17 + p.id) * std::sin(time * 7.3f);
        float fade = clampf(p.life / 3.0f, 0, 1); // dies down at the end
        billboard({p.pos.x, 0.22f, p.pos.z}, 0.35f * fl, 0.5f * fl, rgba(1, 1, 1, fade));
        flush_dyn(spr_[SPR_FLAME], true, false);
        // a pool of orange light on the floor around it
        float r = FLARE_RADIUS * 0.8f * fl;
        push_quad({p.pos.x - r, 0.03f, p.pos.z + r}, {p.pos.x + r, 0.03f, p.pos.z + r}, {p.pos.x + r, 0.03f, p.pos.z - r}, {p.pos.x - r, 0.03f, p.pos.z - r},
                  rgba(1, 0.45f, 0.12f, 0.45f * fade));
        flush_dyn(spr_[SPR_GLOW], true, false);
        billboard({p.pos.x, 1.0f, p.pos.z}, 3.0f * fl, 3.0f * fl, rgba(1, 0.5f, 0.15f, 0.25f * fade));
        flush_dyn(spr_[SPR_GLOW], true, false);
    }
    // exit signs: a small green sign over the door. On hard and nightmare it barely glows.
    glDepthMask(GL_FALSE);
    const bool dim_signs = w.difficulty() >= Difficulty::Hard;
    for (const GpuChunk* g : visible)
        for (const ExitDoor& ex : g->exits) {
            if (ex.side < 0 && w.exit_style() != ExitStyle::LoneDoor) continue; // (holes, clocks, angels have no sign)
            Vec3 n{ex.normal.x, 0, ex.normal.z}, t{n.z, 0, -n.x};
            Vec3 c = Vec3{ex.pos.x, 0, ex.pos.z} + n * 0.08f;
            float y0 = 2.26f, y1 = 2.46f;
            float lum = dim_signs ? 0.45f : 1.0f;
            push_quad(c - t * 0.3f + Vec3{0, y0, 0}, c + t * 0.3f + Vec3{0, y0, 0}, c + t * 0.3f + Vec3{0, y1, 0}, c - t * 0.3f + Vec3{0, y1, 0},
                      rgba(lum, lum, lum));
            flush_dyn(spr_[SPR_EXIT_SIGN], false, false);
            if (!dim_signs) {
                float ed = (Vec2{cam.eye.x, cam.eye.z} - ex.pos).len();
                billboard(c + n * 0.15f + Vec3{0, 2.36f, 0}, 1.2f, 0.7f, rgba(0.3f, 1, 0.4f, 0.16f * std::max(0.3f, fog_factor(ed))));
                flush_dyn(spr_[SPR_GLOW], true, false);
            }
        }
    // ----- Level 94: the castle on its transparent mountain, floating far over the hills
    if (w.id() == LevelId::L94) {
        glDisable(GL_FOG);
        ModelBuilder m(dyn_, 8);
        Vec2 dir{0.8f, -0.6f};
        float R = far_z * 0.8f;
        m.place({cam.eye.x + dir.x * R, cam.eye.z + dir.z * R}, -0.6f);
        m.set_light(1.0f - dk * 0.7f, {0.3f, 0.9f, 0.3f});
        const float y = 26.0f;
        Rgb wall{0.86f, 0.8f, 0.9f}, roof{0.55f, 0.3f, 0.6f}, glassm{0.75f, 0.88f, 0.95f};
        m.cone({0, y - 1, 0}, {0, y - 24, 0}, 16, glassm);              // the transparent mountain, upside down beneath it
        m.box({0, y + 4, 0}, {9, 4, 6}, wall);
        for (int k = -1; k <= 1; k += 2) {
            m.box({k * 10.0f, y + 7, 0}, {2.2f, 7, 2.2f}, wall);
            m.cone({k * 10.0f, y + 14, 0}, {k * 10.0f, y + 20, 0}, 3.0f, roof);
        }
        m.box({0, y + 11, 0}, {3, 4, 3}, wall);
        m.cone({0, y + 15, 0}, {0, y + 23, 0}, 4.0f, roof);
        flush_dyn(spr_[SPR_WHITE], false, false);
        glEnable(GL_FOG);
    }
    // ----- snow falling (Froidetown, 2Two: never stops, never melts)
    if ((w.id() == LevelId::L70 || w.id() == LevelId::TSG2) && s_.particles > 0) {
        glEnable(GL_BLEND);
        glDepthMask(GL_FALSE);
        const int flakes = std::max(40, (int)(160 * s_.particles));
        const float Rr = 9.0f, top = 7.0f;
        for (int i = 0; i < flakes; i++) {
            float hx = hash01(707, i, 0, 1), hz = hash01(707, i, 1, 1), hy = hash01(707, i, 2, 1);
            float fall = std::fmod(hy * top + time * (0.8f + hx * 0.6f), top);
            float x = cam.eye.x + std::fmod(hx * 2 * Rr + std::sin(time * 0.7f + i) * 0.4f + 1000.0f * Rr, 2 * Rr) - Rr;
            float z = cam.eye.z + std::fmod(hz * 2 * Rr + time * 0.3f + 1000.0f * Rr, 2 * Rr) - Rr;
            billboard({x, top - fall, z}, 0.05f, 0.05f, rgba(1, 1, 1, 0.75f * (1.0f - dk * 0.6f)));
        }
        flush_dyn(spr_[SPR_GLOW], false, true);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }
    // ----- exits that stand free: the angel who'll push you through, the clock's glow
    if (w.exit_style() == ExitStyle::Angel || w.exit_style() == ExitStyle::Clock) {
        for (const GpuChunk* g : visible)
            for (const ExitDoor& ex : g->exits) {
                if (w.exit_style() == ExitStyle::Angel) {
                    DrawEntity a{0, EntityType::FallenAngel, EntState::Wander, ex.pos, std::atan2(cam.eye.x - ex.pos.x, cam.eye.z - ex.pos.z), 0, 0};
                    draw_entity(w, a, time);
                }
                glEnable(GL_BLEND);
                glDepthMask(GL_FALSE);
                float y = w.exit_style() == ExitStyle::Clock ? 1.98f : 1.4f;
                billboard({ex.pos.x, y, ex.pos.z}, 1.6f, 1.6f, rgba(0.9f, 0.95f, 1.0f, 0.18f + 0.06f * std::sin(time * 2.0f)));
                flush_dyn(spr_[SPR_GLOW], true, false);
                glDepthMask(GL_TRUE);
                glDisable(GL_BLEND);
            }
    }
    { // pool water: see-through, rippling
        bool any = false;
        for (const GpuChunk* g : visible) any |= !g->water.empty();
        if (any) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDisable(GL_CULL_FACE);
            glDepthMask(GL_FALSE);
            float t = time * 0.04f;
            for (const GpuChunk* g : visible)
                for (const ChunkMesh::Water& wt : g->water)
                    push_quad({wt.x0, wt.y, wt.z1}, {wt.x1, wt.y, wt.z1}, {wt.x1, wt.y, wt.z0}, {wt.x0, wt.y, wt.z0}, rgba(0.45f, 0.78f, 0.9f, 0.42f),
                              wt.x0 / 4 + t, wt.z1 / 4, wt.x1 / 4 + t, wt.z0 / 4);
            flush_dyn(spr_[SPR_WHITE], false, true);
            for (const GpuChunk* g : visible) // a second, moving layer of caustic glints
                for (const ChunkMesh::Water& wt : g->water)
                    push_quad({wt.x0, wt.y + 0.003f, wt.z1}, {wt.x1, wt.y + 0.003f, wt.z1}, {wt.x1, wt.y + 0.003f, wt.z0}, {wt.x0, wt.y + 0.003f, wt.z0},
                              rgba(0.7f, 0.95f, 1.0f, 0.10f), wt.x0 / 3 - t * 1.3f, wt.z1 / 3 + t, wt.x1 / 3 - t * 1.3f, wt.z0 / 3 + t);
            flush_dyn(spr_[SPR_NOISE], true, true);
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
        }
    }
    { // 1.3: lamps mirrored in the pools and in shiny floors, where a mirror would put them
        const bool glossy = w.id() == LevelId::L33 || w.id() == LevelId::L36 || w.id() == LevelId::L5 || w.id() == LevelId::TSG1 ||
                            w.id() == LevelId::L13 || w.id() == LevelId::L1 || w.id() == LevelId::Hub || w.id() == LevelId::L22 || w.id() == LevelId::L188;
        const bool wet = w.id() == LevelId::L37 || w.id() == LevelId::L7;
        // 1.5: no more mirror floors (on high settings the shiny-floor glints read as a mirror): only water
        // shows a soft glint of the lamps now
        (void)glossy;
        if (wet) {
            const float* lc = w.info().light_color;
            Vec3 E = cam.eye;
            for (const GpuChunk* g : visible)
                for (const ChunkMesh::LightMark& l : g->lights) {
                    if (l.sx < 0 || l.state == LightState::Dead) continue;
                    float py = w.water_y(l.pos.x, l.pos.z);
                    bool water = py > -1e8f;
                    if (!water) { if (!glossy) continue; py = w.floor_y(l.pos.x, l.pos.z); }
                    if (l.pos.y < py + 0.8f || E.y <= py + 0.05f) continue;
                    Vec3 M{l.pos.x, 2 * py - l.pos.y, l.pos.z};
                    float t = (E.y - py) / (E.y - M.y);
                    Vec3 P = E + (M - E) * t;
                    float d = (Vec2{P.x, P.z} - Vec2{E.x, E.z}).len();
                    if (d > 26.0f) continue;
                    if (water ? w.water_y(P.x, P.z) < -1e8f : std::fabs(w.floor_y(P.x, P.z) - py) > 0.05f) continue; // the mirror point must be on the same surface
                    float sc = t; // the reflection shrinks with the extra distance under the surface
                    float rip = water ? std::sin(time * 2.3f + P.x * 1.7f) * 0.04f : 0.0f;
                    // (big skylights and window panels would make huge quads: a reflection is a lamp-sized glint)
                    float hx = std::min(l.sx + 0.25f, 1.1f) * sc * 1.3f + rip, hz = std::min(l.sz + 0.25f, 1.1f) * sc * 1.3f - rip;
                    float a = (water ? 0.22f : 0.0f) * fog_factor(d) * (l.state == LightState::Flicker ? 0.6f : 1.0f);
                    float y = py + 0.012f;
                    push_quad({P.x - hx, y, P.z + hz}, {P.x + hx, y, P.z + hz}, {P.x + hx, y, P.z - hz}, {P.x - hx, y, P.z - hz}, rgba(lc[0], lc[1], lc[2], a));
                }
            if (!dyn_.empty()) {
                glEnable(GL_BLEND);
                glDepthMask(GL_FALSE);
                flush_dyn(spr_[SPR_GLOW], true, false);
                glDepthMask(GL_TRUE);
                glDisable(GL_BLEND);
            }
        }
    }
    if (s_.atmosphere) draw_atmosphere(w, visible, time);
    // smilers last: their faces float in the dark
    for (const DrawEntity& e : ents)
        if (e.type == EntityType::Smiler) draw_entity(w, e, time);
    // hallucinations
    for (const Phantom& ph : phantoms) {
        if (ph.alpha <= 0.01f) continue;
        switch (ph.kind) {
            case PhantomKind::Shadow:
                billboard(ph.pos + Vec3{0, 1.0f, 0}, 0.9f, 2.0f, rgba(1, 1, 1, ph.alpha));
                flush_dyn(spr_[SPR_SHADOW]);
                break;
            case PhantomKind::FakeItem: {
                Sprite s = ph.variant == 0 ? SPR_ALMOND : (ph.variant == 1 ? SPR_ENERGY : SPR_JUICE);
                billboard(ph.pos + Vec3{0, 0.26f, 0}, 0.36f, 0.36f, rgba(1, 1, 1, ph.alpha));
                flush_dyn(spr_[s]);
                break;
            }
            case PhantomKind::Figure: {
                DrawPlayer fake{ph.variant, ph.pos, std::atan2(-(cam.eye.x - ph.pos.x), -(cam.eye.z - ph.pos.z)), 0, 0, true, ""};
                glDisable(GL_BLEND);
                draw_player(w, fake, time);
                glEnable(GL_BLEND);
                break;
            }
        }
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}

void Renderer::post_warp(float wobble, float ghost, float time) {
#if defined(IRIS_GL_VITA)
    (void)wobble; (void)ghost; (void)time; // overlays only on Vita (keeps the GPU budget sane)
#else
    if (!s_.post_effects || (wobble <= 0.001f && ghost <= 0.001f)) return;
    grab_screen();
    float umax = (float)scene_w_ / grab_w_, vmax = (float)scene_h_ / grab_h_;

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, 1, 0, 1, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_FOG);
    glDisable(GL_CULL_FACE);
    glEnable(GL_TEXTURE_2D);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    // a warped grid: wavy, breathing, slightly swimming
    const int N = 24;
    auto pass = [&](float ox, float oy, float alpha) {
        dyn_.clear();
        uint8_t a = (uint8_t)(clampf(alpha, 0, 1) * 255);
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                Vertex q[4];
                for (int k = 0; k < 4; k++) {
                    int gx = x + (k == 1 || k == 2), gy = y + (k >= 2);
                    float u = (float)gx / N, v = (float)gy / N;
                    float edge = std::sin(u * PI) * std::sin(v * PI); // keep the screen border fixed
                    float du = std::sin(v * 9 + time * 1.7f) * 0.012f * wobble * edge + std::sin(v * 23 + time * 3.1f) * 0.004f * wobble * edge;
                    float dv = std::cos(u * 7 + time * 1.3f) * 0.012f * wobble * edge;
                    float breathe = 1.0f + std::sin(time * 1.1f) * 0.015f * wobble;
                    float su = (u - 0.5f) * breathe + 0.5f + du + ox, sv = (v - 0.5f) * breathe + 0.5f + dv + oy;
                    q[k] = {u, v, 0, clampf(su, 0, 1) * umax, clampf(sv, 0, 1) * vmax, 255, 255, 255, a};
                }
                dyn_.insert(dyn_.end(), {q[0], q[1], q[2], q[0], q[2], q[3]});
            }
        set_pointers(dyn_.data());
        draws_++; glDrawArrays(GL_TRIANGLES, 0, (GLsizei)dyn_.size());
        dyn_.clear();
    };
    pass(0, 0, 1.0f);
    if (ghost > 0.001f) { // double vision
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        pass(std::sin(time * 0.7f) * 0.02f * ghost, std::cos(time * 0.5f) * 0.006f * ghost, 0.45f * ghost);
        glDisable(GL_BLEND);
    }
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glEnable(GL_DEPTH_TEST);
#endif
}

void Renderer::grab_screen() {
#if !defined(IRIS_GL_VITA)
    int tw = 1, th = 1;
    while (tw < width) tw <<= 1;
    while (th < height) th <<= 1;
    if (!grab_tex_ || tw != grab_w_ || th != grab_h_) {
        if (grab_tex_) glDeleteTextures(1, &grab_tex_);
        glGenTextures(1, &grab_tex_);
        glBindTexture(GL_TEXTURE_2D, grab_tex_);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE); // blurry levels for bloom, rebuilt on every copy
        std::vector<uint8_t> zero((size_t)tw * th * 4, 0);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tw, th, 0, GL_RGBA, GL_UNSIGNED_BYTE, zero.data());
        grab_w_ = tw;
        grab_h_ = th;
    }
    glBindTexture(GL_TEXTURE_2D, grab_tex_);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, scene_w_, scene_h_);
#endif
}

void Renderer::blob_shadow(Vec2 p, float r, float a, float y) { // (batched: the caller flushes)
    push_quad({p.x - r, y, p.z + r}, {p.x + r, y, p.z + r}, {p.x + r, y, p.z - r}, {p.x - r, y, p.z - r}, rgba(0, 0, 0, a));
}

// Light halos, soft shafts under the lamps, flickering tubes and dust in the air.
void Renderer::draw_atmosphere(const World& w, const std::vector<const GpuChunk*>& visible, float time) {
    const LevelInfo& li = w.info();
    const float* lc = li.light_color;
    const float bright_level = li.ambient[0] > 0.4f ? 0.25f : (w.id() == LevelId::L37 ? 0.4f : (w.id() == LevelId::TheEnd ? 0.15f : 1.0f)); // daylight-ish levels (and the bright poolrooms, the open shop floor of THE END): halos would wash out
    Vec2 eye{cam_.eye.x, cam_.eye.z};
    Vec2 fwd = yaw_forward(cam_.yaw);
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND); // (the passes before may have left blending off: halos and shafts must blend)
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    flicker_dim_ = 0;
    // flicker: mostly on, now and then a stutter of dark frames
    const bool alarm = w.id() == LevelId::LRun; // Level !: everything strobes red
    const float strobe = s_.calm ? 0.75f + 0.25f * std::sin(time * 2.0f) : (std::sin(time * 6.0f) > 0 ? 1.0f : 0.2f);
    if (alarm) flicker_dim_ = (1.0f - strobe) * 0.35f;
    auto flicker = [&](const ChunkMesh::LightMark& l) {
        if (alarm) return strobe;
        if (l.state != LightState::Flicker) return 1.0f;
        int seed = (int)(l.pos.x * 7.0f) * 131 + (int)(l.pos.z * 7.0f);
        float slow = std::sin(time * 0.9f + seed) * 0.5f + 0.5f;           // when it's having a bad moment
        if (slow < 0.65f) return 1.0f;
        if (s_.calm) return 0.7f; // (reduce flashing: just dim)
        return hash01((uint32_t)seed, (int)(time * 18), 0, 7) < 0.45f ? 0.08f : 1.0f;
    };
    // batched: one draw for every halo, one for every shaft, one for tubes that are out
    std::vector<Vertex> halos, shafts, outs;
    for (const GpuChunk* g : visible)
        for (const auto& l : g->lights) {
            if (l.state == LightState::Dead || l.state == LightState::None) continue;
            Vec2 lp{l.pos.x, l.pos.z};
            Vec2 d = lp - eye;
            float dist = d.len();
            if (dist > s_.view_dist) continue;
            if (dist > 3.0f && (d.x * fwd.x + d.z * fwd.z) < -2.0f) continue; // behind us
            float k = flicker(l);
            float fade = std::max(0.0f, fog_factor(dist));
            if (l.state == LightState::Flicker && dist < 7.0f) flicker_dim_ = std::max(flicker_dim_, (1.0f - k) * 0.35f * (1.0f - dist / 7.0f));
            if (k < 0.5f) { // the tube cuts out: cover the baked bright panel
                if (l.sx > 0) {
                    float y = l.pos.y - 0.004f;
                    push_quad({l.pos.x - l.sx, y, l.pos.z + l.sz}, {l.pos.x + l.sx, y, l.pos.z + l.sz}, {l.pos.x + l.sx, y, l.pos.z - l.sz},
                              {l.pos.x - l.sx, y, l.pos.z - l.sz}, rgba(0.05f, 0.05f, 0.05f, 0.9f));
                    outs.insert(outs.end(), dyn_.end() - 6, dyn_.end());
                    dyn_.clear();
                }
                continue;
            }
            float big = l.sx < 0 ? 1.6f : 1.0f + (l.sx + l.sz) * 0.9f;
            // halo around the fixture
            billboard({l.pos.x, l.pos.y - (l.sx < 0 ? -0.15f : 0.06f), l.pos.z}, big, big * (l.sx < 0 ? 0.6f : 0.75f),
                      rgba(lc[0], lc[1], lc[2], 0.20f * k * fade * bright_level));
            halos.insert(halos.end(), dyn_.end() - 6, dyn_.end());
            dyn_.clear();
            // a shaft of light down to the floor, always turned toward the camera
            if (l.sx > 0 && !li.outdoor) {
                Vec2 r = d.len() > 0.01f ? Vec2{-d.z / dist, d.x / dist} : Vec2{1, 0};
                float top = std::max(l.sx, l.sz) * 1.2f, bot = 1.3f + top;
                Vec3 t0{l.pos.x - r.x * top, l.pos.y, l.pos.z - r.z * top}, t1{l.pos.x + r.x * top, l.pos.y, l.pos.z + r.z * top};
                Vec3 b0{l.pos.x - r.x * bot, 0.0f, l.pos.z - r.z * bot}, b1{l.pos.x + r.x * bot, 0.0f, l.pos.z + r.z * bot};
                float a = 0.075f * k * fade * bright_level * clampf(dist / 2.5f, 0, 1); // fades out when you stand in it
                push_quad(b0, b1, t1, t0, rgba(lc[0], lc[1], lc[2], a));
                shafts.insert(shafts.end(), dyn_.end() - 6, dyn_.end());
                dyn_.clear();
            }
        }
    dyn_ = outs;
    flush_dyn(spr_[SPR_WHITE], false, true);
    dyn_ = halos;
    flush_dyn(spr_[SPR_GLOW], true, false);
    dyn_ = shafts;
    flush_dyn(spr_[SPR_CONE], true, false);
    // dust drifting in the air around you (catches the light)
    // sparks from failing tubes, and water dripping from the ceiling on the wet levels
    if (s_.particles > 0) {
        for (const GpuChunk* g : visible)
            for (const auto& L : g->lights) {
                if (L.state != LightState::Flicker || L.sx < 0) continue;
                Vec3 lp = L.pos;
                if ((Vec2{lp.x - cam_.eye.x, lp.z - cam_.eye.z}).len() > 12.0f) continue;
                int slot = (int)std::floor(time * 1.6f);
                if (hash01(lp.x * 7, lp.z * 7 + slot, 0, 4401) > 0.07f) continue;
                float t = time * 1.6f - slot; // 0..1 through this slot: a burst in the first part
                if (t > 0.6f) continue;
                for (int k = 0; k < 7; k++) {
                    float a = hash01(slot, k, (int)lp.x, 4402) * 2 * PI, sp = 0.5f + hash01(slot, k, (int)lp.z, 4403);
                    Vec3 p{lp.x + std::cos(a) * sp * t, lp.y - 4.9f * t * t - 0.05f, lp.z + std::sin(a) * sp * t};
                    billboard(p, 0.035f, 0.035f, rgba(1, 0.75f, 0.35f, 1.0f - t / 0.6f));
                }
            }
        flush_dyn(spr_[SPR_GLOW], true, true);
        const LevelId wid = w.id();
        if (wid == LevelId::L1 || wid == LevelId::L2 || wid == LevelId::L3 || wid == LevelId::L22 || wid == LevelId::L13 || wid == LevelId::L7) {
            int pcx = floor_to_int(cam_.eye.x / CELL), pcz = floor_to_int(cam_.eye.z / CELL);
            for (int dz = -4; dz <= 4; dz++)
                for (int dx = -4; dx <= 4; dx++) {
                    int cx = pcx + dx, cz = pcz + dz;
                    if (hash01(w.seed(), cx, cz, 4411) > 0.07f || w.solid(cx, cz)) continue;
                    float period = 1.6f + hash01(w.seed(), cx, cz, 4412) * 1.6f;
                    float t = std::fmod(time + hash01(w.seed(), cx, cz, 4413) * 5.0f, period);
                    float px = (cx + 0.3f + 0.4f * hash01(w.seed(), cx, cz, 4414)) * CELL, pz = (cz + 0.3f + 0.4f * hash01(w.seed(), cx, cz, 4415)) * CELL;
                    float top = li.ceil_h - 0.02f;
                    float fall_t = std::sqrt(2.0f * top / 9.8f);
                    if (t < fall_t) { // a drop falling
                        float y = top - 4.9f * t * t;
                        push_quad({px - 0.006f, y - 0.05f, pz}, {px + 0.006f, y - 0.05f, pz}, {px + 0.006f, y + 0.02f, pz}, {px - 0.006f, y + 0.02f, pz}, rgba(0.8f, 0.85f, 0.9f, 0.55f));
                    } else if (t < fall_t + 0.25f) { // and the splash
                        float k = (t - fall_t) / 0.25f, r = 0.04f + k * 0.12f;
                        push_quad({px - r, 0.01f, pz + r}, {px + r, 0.01f, pz + r}, {px + r, 0.01f, pz - r}, {px - r, 0.01f, pz - r}, rgba(0.75f, 0.8f, 0.85f, 0.35f * (1 - k)));
                    }
                }
            flush_dyn(spr_[SPR_GLOW], false, true);
        }
    }
    const int motes = (int)(70 * s_.particles);
    if (!li.outdoor && motes > 0) {
        float amb = clampf(w.light_level(cam_.eye) * 0.6f, 0.05f, 0.7f);
        const float R = 5.0f;
        for (int i = 0; i < motes; i++) {
            float hx = hash01(911, i, 0, 1), hz = hash01(911, i, 1, 1), hy = hash01(911, i, 2, 1);
            float x = cam_.eye.x + std::fmod(hx * 2 * R + time * (0.05f + hx * 0.08f) + 1000.0f * R, 2 * R) - R;
            float z = cam_.eye.z + std::fmod(hz * 2 * R + std::sin(time * 0.3f + i) * 0.4f + 1000.0f * R, 2 * R) - R;
            float y = std::fmod(hy * li.ceil_h + time * 0.04f * (hy - 0.5f) + 100.0f * li.ceil_h, li.ceil_h);
            float tw = 0.5f + 0.5f * std::sin(time * 1.7f + i * 2.3f);
            billboard({x, y, z}, 0.022f, 0.022f, rgba(1, 0.96f, 0.85f, amb * (0.35f + 0.65f * tw)));
        }
        flush_dyn(spr_[SPR_GLOW], true, true);
    }
    glEnable(GL_ALPHA_TEST);
}

// ------------------------------------------------------------------ film post-process (PC)
#if !defined(IRIS_GL_VITA)
namespace {
const char* FILM_VS = R"(#version 120
varying vec2 uv;
void main() { uv = gl_MultiTexCoord0.xy; gl_Position = ftransform(); }
)";
const char* FILM_FS = R"(#version 120
uniform sampler2D scene;
uniform vec2 uvmax;
uniform vec2 res;
uniform float time, grain, aberr, vignette, bloom, sat, contrast, distort, cam, dim, pix, dither, gamma;
uniform vec3 lift;
uniform vec2 blur;
varying vec2 uv;
float hash(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }
float bayer2(vec2 a) { a = floor(a); return fract(dot(a, vec2(0.5, a.y * 0.75))); }
float bayer4(vec2 a) { return bayer2(0.5 * a) * 0.25 + bayer2(a); }
vec3 tap(vec2 p, float bias) { return texture2D(scene, clamp(p, vec2(0.002), vec2(0.998)) * uvmax, bias).rgb; }
void main() {
    vec2 c = uv - 0.5;
    float r2 = dot(c, c);
    vec2 p = 0.5 + c * (1.0 - distort * r2);
    vec2 vres = pix > 0.0 ? vec2(floor(pix * res.x / res.y), pix) : res;
    vec2 p0 = p; // (the bloom reads from here: unsnapped, so its blur levels are picked smoothly)
    if (pix > 0.0) p = (floor(p * vres) + 0.5) / vres; // chunky pixels
    float vhs_lines = 240.0;                       // 1.7: VHS has about 240 lines, whatever the screen has
    float vl = floor(uv.y * vhs_lines);
    float vhs_gate = 0.0, vhs_band = 0.0;          // tracking trouble: it comes and goes, it isn't always on
    if (cam > 0.0) {
        float ph = time / 11.0, ev = floor(ph), fr = fract(ph);
        float on = step(0.55, hash(vec2(ev, 3.1))) * smoothstep(0.0, 0.05, fr) * smoothstep(0.62, 0.5, fr); // ~6 s event every 11 s, about half the time
        vhs_band = on * smoothstep(0.07, 0.0, abs(uv.y - (1.0 - fract(time * 0.13))));
        vhs_gate = on;
        float frame = floor(time * 30.0);
        float lj = (hash(vec2(vl, frame)) - 0.5);
        p.x += lj * 0.0014;                                                  // a hair of per-line jitter, always
        p.x += sin(uv.y * 5.0 + time * 0.8) * 0.0007;                         // slow tape wobble
        p.x += lj * 0.03 * vhs_band;                                         // the tracking band tears sideways
        float hs = smoothstep(0.935, 1.0, uv.y);                             // head-switching at the very bottom
        p.x += hs * hs * (0.012 + 0.03 * hash(vec2(vl, frame + 7.0))) * (hash(vec2(frame, 1.7)) > 0.3 ? 1.0 : -1.0);
    }
    vec2 off = c * 2.0 * aberr / (pix > 0.0 ? vres * 2.0 : res);
    // 1.6.1: the picture itself always from the sharpest level. With chunky pixels the sample position jumps at
    // every block edge, the GPU took that as a huge zoom-out and grabbed blurry mip levels in patches
    vec3 col = vec3(tap(p + off, -16.0).r, tap(p, -16.0).g, tap(p - off, -16.0).b);
    if (dot(blur, blur) > 1e-7) { // camera motion blur: smear along how the view just turned
        vec3 acc = col;
        for (int i = 1; i <= 6; i++) acc += tap(p - blur * (float(i) / 6.0), -16.0);
        col = acc / 7.0;
    }
    vec3 b1 = tap(p0, 2.5), b2 = tap(p0, 4.0), b3 = tap(p0, 5.5);
    vec3 glow = max(b1 - 0.55, 0.0) * 0.5 + max(b2 - 0.42, 0.0) * 0.7 + max(b3 - 0.3, 0.0) * 0.9;
    col += glow * bloom;
    col = lift + col * (1.0 - lift);
    col = clamp(col, 0.0, 1.0);
    col = pow(col, vec3(1.0 / gamma)); // brightness
    col = mix(col, col * col * (3.0 - 2.0 * col), contrast);
    float l = dot(col, vec3(0.299, 0.587, 0.114));
    col = mix(vec3(l), col, sat);
    col *= 1.0 - dim;
    if (cam > 0.0) {
        // luma and chroma take different paths, as on tape: luma about 3 MHz (a soft horizontal blur with a bit of
        // ringing), chroma much narrower and a few pixels late. Every tap reads the sharp level.
        float px = 1.0 / min(res.x, 480.0); // one "VHS pixel" across
        float Y0 = dot(tap(p, -16.0), vec3(0.299, 0.587, 0.114));
        float Yb = 0.0;
        for (int k = -2; k <= 2; k++) Yb += dot(tap(p + vec2(float(k) * px, 0.0), -16.0), vec3(0.299, 0.587, 0.114)) * (k == 0 ? 0.34 : ((k == 1 || k == -1) ? 0.24 : 0.09));
        float Y = Yb + (Y0 - Yb) * 0.55;                                   // sharpening: a thin bright/dark halo on edges
        vec3 cs = vec3(0.0);
        for (int k = 0; k < 6; k++) cs += tap(p - vec2((2.0 + float(k) * 1.6) * px, 0.0), -16.0);
        cs /= 6.0;                                                         // chroma: smeared and lagging to the right
        float Yc = dot(cs, vec3(0.299, 0.587, 0.114));
        vec3 chroma = cs - vec3(Yc);
        float lnoise = (hash(vec2(vl, floor(time * 30.0) + 11.0)) - 0.5);  // chroma wanders a little line by line
        chroma = mix(chroma, chroma.gbr, 0.04 * lnoise);
        col = vec3(Y) + chroma * 0.82 + glow * bloom * 0.5;
        // dropouts: rare short white flecks
        float dfr = floor(time * 30.0);
        if (hash(vec2(vl, dfr + 3.0)) > 0.9985) { float dx = hash(vec2(vl, dfr)); col = mix(col, vec3(0.95), step(abs(uv.x - dx), 0.04 + 0.05 * hash(vec2(dfr, vl)))); }
        // noise: mostly in the shadows, streaked along the lines, and wild inside the tracking band
        float nl = hash(vec2(floor(uv.x * res.x / 3.0), vl + floor(time * 30.0) * 17.0)) - 0.5;
        col += nl * (0.035 + 0.04 * (1.0 - Y)) * cam + (hash(vec2(uv.x * res.x, vl + time)) - 0.5) * 0.5 * vhs_band;
        col = mix(col, vec3(1.0), 0.35 * vhs_band * hash(vec2(vl, floor(time * 30.0))));
        // auto exposure that never quite settles, a lifted black level, a warm cast and tired colour
        col *= 1.0 + 0.05 * sin(time * 0.37) * sin(time * 0.11 + 1.0);
        col = col * 0.93 + 0.035;
        float l2 = dot(col, vec3(0.299, 0.587, 0.114));
        col = mix(vec3(l2), col, 0.85) * vec3(1.03, 1.0, 0.94);
    }
    col *= 1.0 - vignette * smoothstep(0.06, 0.5, r2);
    float n = hash(floor(uv * vres) + fract(time * 13.7) * 91.0) - 0.5;
    col += n * grain * (1.3 - l);
    if (dither > 0.0) col = floor(col * dither + bayer4(uv * vres)) / dither; // PS1-style banding
    gl_FragColor = vec4(col, 1.0);
}
)";
// PS1 world: vertices snap to a coarse screen grid (the wobble), textures are mapped affinely
// (the swim), fog is the same exp2 fog as the fixed-function pipeline.
const char* RETRO_VS = R"(#version 120
uniform vec2 snap;
varying vec4 col;
varying vec2 uvp;
varying vec3 uvw;
varying vec3 eyep;
void main() {
    vec4 p = ftransform();
    if (snap.y > 0.0) {
        vec2 ndc = p.xy / p.w;
        ndc = floor(ndc * snap * 0.5 + 0.5) / (snap * 0.5);
        p.xy = ndc * p.w;
    }
    gl_Position = p;
    col = gl_Color;
    uvp = gl_MultiTexCoord0.xy;
    uvw = vec3(gl_MultiTexCoord0.xy * p.w, p.w);
    eyep = (gl_ModelViewMatrix * gl_Vertex).xyz; // (1.6.1: the distance is taken per pixel, see below)
}
)";
const char* RETRO_FS = R"(#version 120
uniform sampler2D tex;
uniform float affine;
varying vec4 col;
varying vec2 uvp;
varying vec3 uvw;
varying vec3 eyep;
void main() {
    vec2 uv = mix(uvp, uvw.xy / uvw.z, affine);
    vec4 c = texture2D(tex, uv) * col;
    // 1.6.1: fog from the distance at this pixel. Interpolating each vertex's distance across a big triangle
    // came out too short in the middle, so every triangle got its own amount of haze (sharp light wedges)
    float f = clamp(exp(-pow(gl_Fog.density * length(eyep), 2.0)), 0.0, 1.0);
    gl_FragColor = vec4(mix(gl_Fog.color.rgb, c.rgb, f), c.a);
}
)";
uint32_t compile(uint32_t type, const char* src) {
    GLuint s = iris_glCreateShader(type);
    iris_glShaderSource(s, 1, &src, nullptr);
    iris_glCompileShader(s);
    GLint ok = 0;
    iris_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        iris_glGetShaderInfoLog(s, sizeof log, nullptr, log);
        std::printf("[iris] film shader: %s\n", log);
        return 0;
    }
    return s;
}
} // namespace
#endif

bool Renderer::use_retro_shader() {
#if defined(IRIS_GL_VITA)
    return false;
#else
    if (!s_.retro || retro_failed_ || !g_glcaps.shaders) return false;
    if (!retro_prog_) {
        GLuint vs = compile(GL_VERTEX_SHADER, RETRO_VS), fs = compile(GL_FRAGMENT_SHADER, RETRO_FS);
        if (!vs || !fs) { retro_failed_ = true; return false; }
        GLuint p = iris_glCreateProgram();
        iris_glAttachShader(p, vs);
        iris_glAttachShader(p, fs);
        iris_glLinkProgram(p);
        GLint ok = 0;
        iris_glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (!ok) { retro_failed_ = true; return false; }
        retro_prog_ = p;
        retro_loc_[0] = iris_glGetUniformLocation(p, "tex");
        retro_loc_[1] = iris_glGetUniformLocation(p, "snap");
        retro_loc_[2] = iris_glGetUniformLocation(p, "affine");
    }
    iris_glUseProgram(retro_prog_);
    iris_glUniform1i(retro_loc_[0], 0);
    const float lines = 300.0f; // vertices land on a 300-line grid
    iris_glUniform2f(retro_loc_[1], lines * (float)width / (float)height, lines);
    iris_glUniform1f(retro_loc_[2], 0.0f); // 1.6.1: no affine swim. Even a little made every triangle pick its own mipmap level (sharp light and dark triangles all over walls and ceilings)
    return true;
#endif
}

void Renderer::set_quality(float view_dist, int texture_size, int mesh_detail, float particles, float entity_detail) {
    s_.view_dist = view_dist;
    s_.particles = particles;
    s_.entity_detail = entity_detail;
    bool retex = texture_size != s_.texture_size, remesh = mesh_detail != s_.mesh_detail;
    s_.texture_size = texture_size;
    s_.mesh_detail = mesh_detail;
    if (retex || remesh) { // forget the level: set_world() rebuilds textures and chunks next frame
        level_ = LevelId::COUNT;
        seed_ = 0;
    }
}

void Renderer::set_extra(float res_scale, float fog_mult, int aniso) {
    s_.res_scale = clampf(res_scale, 0.5f, 1.0f);
    s_.fog_mult = clampf(fog_mult, 0.3f, 2.0f);
    if (aniso != s_.aniso) { // new filtering: rebuild the textures with it
        s_.aniso = aniso;
        g_aniso = (float)std::max(1, aniso);
        level_ = LevelId::COUNT;
        seed_ = 0;
    }
}

void Renderer::set_style(bool film, bool camcorder, bool atmosphere, bool retro) {
    s_.film = film;
    s_.camcorder = camcorder;
    s_.atmosphere = atmosphere;
    if (s_.retro != retro) { s_.retro = retro; apply_texture_filtering(); }
}

// Retro: texels stay crisp squares up close (nearest), with mip levels picked without blending.
void Renderer::apply_texture_filtering() {
    for (int i = 0; i < MAT_COUNT; i++) {
        if (!tex_[i]) continue;
        glBindTexture(GL_TEXTURE_2D, tex_[i]);
        // Retro keeps texels crisp up close (nearest magnification) but always filters in the
        // distance: point-sampled minification made carpets and ceilings sparkle ("flicker") as you moved.
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, s_.retro ? GL_NEAREST : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, s_.mipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    }
}

bool Renderer::post_film(const FilmParams& f) {
#if defined(IRIS_GL_VITA)
    (void)f;
    return false;
#else
    if (!s_.film || film_failed_ || !g_glcaps.shaders) return false;
    if (!film_prog_) {
        GLuint vs = compile(GL_VERTEX_SHADER, FILM_VS), fs = compile(GL_FRAGMENT_SHADER, FILM_FS);
        if (!vs || !fs) { film_failed_ = true; return false; }
        GLuint p = iris_glCreateProgram();
        iris_glAttachShader(p, vs);
        iris_glAttachShader(p, fs);
        iris_glLinkProgram(p);
        GLint ok = 0;
        iris_glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (!ok) { std::printf("[iris] film shader didn't link: film look off\n"); film_failed_ = true; return false; }
        film_prog_ = p;
        const char* names[] = {"scene", "uvmax", "res", "time", "grain", "aberr", "vignette", "bloom", "sat", "contrast", "distort", "cam", "dim", "lift", "pix", "dither", "gamma", "blur"};
        for (int i = 0; i < 18; i++) film_loc_[i] = iris_glGetUniformLocation(p, names[i]);
        std::printf("[iris] film look on (GLSL)\n");
    }
    grab_screen();
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, 1, 0, 1, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_FOG);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, grab_tex_);
    iris_glUseProgram(film_prog_);
    iris_glUniform1i(film_loc_[0], 0);
    glViewport(0, 0, width, height); // (back to the whole window after a scaled scene)
    iris_glUniform2f(film_loc_[1], (float)scene_w_ / grab_w_, (float)scene_h_ / grab_h_);
    iris_glUniform2f(film_loc_[2], (float)width, (float)height);
    iris_glUniform1f(film_loc_[3], std::fmod(f.time, 1000.0f));
    iris_glUniform1f(film_loc_[4], f.grain);
    iris_glUniform1f(film_loc_[5], f.aberration * (float)height / 540.0f);
    iris_glUniform1f(film_loc_[6], f.vignette);
    iris_glUniform1f(film_loc_[7], f.bloom);
    iris_glUniform1f(film_loc_[8], f.saturation);
    iris_glUniform1f(film_loc_[9], f.contrast);
    iris_glUniform1f(film_loc_[10], f.distort);
    iris_glUniform1f(film_loc_[11], f.camcorder ? 1.0f : 0.0f);
    iris_glUniform1f(film_loc_[12], f.dim);
    iris_glUniform3f(film_loc_[13], f.lift[0], f.lift[1], f.lift[2]);
    iris_glUniform1f(film_loc_[14], f.pixel_h);
    iris_glUniform1f(film_loc_[15], f.dither);
    iris_glUniform1f(film_loc_[16], std::max(0.3f, f.gamma));
    iris_glUniform2f(film_loc_[17], f.blur[0], f.blur[1]);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    dyn_.clear();
    Vertex q[4] = {{0, 0, 0, 0, 0, 255, 255, 255, 255}, {1, 0, 0, 1, 0, 255, 255, 255, 255},
                   {1, 1, 0, 1, 1, 255, 255, 255, 255}, {0, 1, 0, 0, 1, 255, 255, 255, 255}};
    dyn_.insert(dyn_.end(), {q[0], q[1], q[2], q[0], q[2], q[3]});
    set_pointers(dyn_.data());
    draws_++; glDrawArrays(GL_TRIANGLES, 0, 6);
    dyn_.clear();
    iris_glUseProgram(0);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glEnable(GL_DEPTH_TEST);
    return true;
#endif
}

void Renderer::night_dim(float amount) {
    if (amount <= 0.01f) return;
    begin_2d();
    glBlendFunc(GL_DST_COLOR, GL_ZERO); // multiply: everything darker, nothing lifted
    float k = 1.0f - amount;
    push_quad({0, (float)height, 0}, {(float)width, (float)height, 0}, {(float)width, 0, 0}, {0, 0, 0}, rgba(k * 0.85f, k * 0.9f, k, 1));
    set_pointers(dyn_.data());
    glBindTexture(GL_TEXTURE_2D, spr_[SPR_WHITE]);
    draws_++; glDrawArrays(GL_TRIANGLES, 0, (GLsizei)dyn_.size());
    dyn_.clear();
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    end_2d();
}

void Renderer::night_vision(float time) {
    begin_2d();
    // dst * (1 + src), twice: four times brighter; then multiply by green
    glBlendFunc(GL_DST_COLOR, GL_ONE);
    for (int i = 0; i < 2; i++) {
        push_quad({0, (float)height, 0}, {(float)width, (float)height, 0}, {(float)width, 0, 0}, {0, 0, 0}, rgba(1, 1, 1, 1));
        set_pointers(dyn_.data());
        glBindTexture(GL_TEXTURE_2D, spr_[SPR_WHITE]);
        draws_++; glDrawArrays(GL_TRIANGLES, 0, (GLsizei)dyn_.size());
        dyn_.clear();
    }
    glBlendFunc(GL_DST_COLOR, GL_ZERO);
    push_quad({0, (float)height, 0}, {(float)width, (float)height, 0}, {(float)width, 0, 0}, {0, 0, 0}, rgba(0.42f, 1.0f, 0.48f, 1));
    set_pointers(dyn_.data());
    draws_++; glDrawArrays(GL_TRIANGLES, 0, (GLsizei)dyn_.size());
    dyn_.clear();
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    float ox = hash01(91, (int)(time * 24), 0, 1), oy = hash01(91, (int)(time * 24), 1, 1); // sensor noise
    tiled(SPR_NOISE, 0, 0, (float)width, (float)height, rgba(0.6f, 1, 0.6f, 0.12f), 96, ox, oy);
    end_2d();
}

void Renderer::flashlight_overlay(float strength, float flicker) {
    if (strength <= 0.01f) return;
    begin_2d();
    // dst * (1 + src) per pass: brightens what's in the beam without lifting pure black.
    // Stacking passes lets the beam pull real detail out of a nearly black level.
    glBlendFunc(GL_DST_COLOR, GL_ONE);
    glBindTexture(GL_TEXTURE_2D, spr_[SPR_BEAM]);
    float sz = (float)std::max(width, height) * 0.95f;
    int passes = strength > 1.2f ? 3 : (strength > 1.0f ? 2 : 1);
    float k = clampf((strength > 1.0f ? 1.0f : strength) * flicker, 0, 1);
    for (int i = 0; i < passes; i++) {
        float grow = 1.0f - i * 0.18f; // each pass a bit tighter: a hot centre, soft edges
        float w2 = sz * grow / 2;
        push_quad({width * 0.5f - w2, height * 0.52f + w2, 0}, {width * 0.5f + w2, height * 0.52f + w2, 0},
                  {width * 0.5f + w2, height * 0.52f - w2, 0}, {width * 0.5f - w2, height * 0.52f - w2, 0}, rgba(k, k, k, 1));
        set_pointers(dyn_.data());
        draws_++; glDrawArrays(GL_TRIANGLES, 0, (GLsizei)dyn_.size());
        dyn_.clear();
    }
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    end_2d();
}

// =================================================================== 2D
// 2D batching: between begin_2d and end_2d, consecutive sprites / text with the same texture and
// blend mode go out as one draw call (the HUD was ~45 draws a frame, one per string and icon).
// A change of texture flushes first, so the drawing order never changes.
void Renderer::pre2d(uint32_t tex, bool additive) {
    if (!in_2d_) return;
    if (!dyn_.empty() && (tex != batch_tex_ || additive != batch_add_)) flush_dyn(batch_tex_, batch_add_, true);
    batch_tex_ = tex;
    batch_add_ = additive;
}

void Renderer::post2d(uint32_t tex, bool additive) {
    if (!in_2d_ || dyn_.size() > 6000) flush_dyn(tex, additive, true);
}

void Renderer::begin_2d() {
    if (in_2d_ && !dyn_.empty()) flush_dyn(batch_tex_, batch_add_, true);
    in_2d_ = true;
    glViewport(0, 0, width, height);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, width, height, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_FOG);
    glDisable(GL_CULL_FACE);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
}

void Renderer::end_2d() {
    if (in_2d_ && !dyn_.empty()) flush_dyn(batch_tex_, batch_add_, true);
    in_2d_ = false;
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

void Renderer::rect(float x, float y, float w, float h, uint32_t c) { sprite(SPR_WHITE, x, y, w, h, c); }

void Renderer::tiled(Sprite s, float x, float y, float w, float h, uint32_t c, float tile_px, float ox, float oy) {
    pre2d(spr_[s], false);
    push_quad({x, y + h, 0}, {x + w, y + h, 0}, {x + w, y, 0}, {x, y, 0}, c, ox, oy, ox + w / tile_px, oy + h / tile_px);
    post2d(spr_[s], false);
}

void Renderer::sprite(Sprite s, float x, float y, float w, float h, uint32_t c, float rot, bool additive) {
    float cx = x + w * 0.5f, cy = y + h * 0.5f, co = std::cos(rot), si = std::sin(rot);
    auto P = [&](float lx, float ly) { return Vec3{cx + lx * co - ly * si, cy + lx * si + ly * co, 0}; };
    Vec3 a = P(-w / 2, h / 2), b = P(w / 2, h / 2), cc = P(w / 2, -h / 2), d = P(-w / 2, -h / 2);
    pre2d(spr_[s], additive);
    // push_quad maps a/b to v1 (bottom); in screen space y grows down, so flip v
    push_quad(a, b, cc, d, c, 0, 0, 1, 1);
    for (size_t i = dyn_.size() - 6; i < dyn_.size(); i++) dyn_[i].v = 1 - dyn_[i].v;
    post2d(spr_[s], additive);
}

float Renderer::text(float x, float y, float px, const std::string& s, uint32_t c, int align) {
    // a soft drop shadow keeps text readable on bright levels (pool tiles, the city)
    uint8_t ca = (uint8_t)c;
    if (ca > 40 && (c >> 8) != 0) text_raw(x + std::max(1.0f, px * 0.5f), y + std::max(1.0f, px * 0.5f), px, s, (uint32_t)(ca * 0.55f), align);
    return text_raw(x, y, px, s, c, align);
}

float Renderer::text_raw(float x, float y, float px, const std::string& s, uint32_t c, int align) {
    float w = text_width_px_f(s) * px;
    if (align == 1) x -= w * 0.5f;
    else if (align == 2) x -= w;
    x = std::floor(x);
    y = std::floor(y);
    pre2d(spr_[SPR_FONT], false);
    for (size_t i = 0; i < s.size(); i++) {
        int ch = (unsigned char)s[i];
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        ch -= 32;
        if (ch <= 0 || ch >= FONT_COLS * FONT_ROWS) continue;
        float u0 = (float)(ch % FONT_COLS) * FONT_CELL / FONT_ATLAS_W, v0 = (float)(ch / FONT_COLS) * FONT_CELL / FONT_ATLAS_H;
        float u1 = u0 + 5.0f / FONT_ATLAS_W, v1 = v0 + 7.0f / FONT_ATLAS_H;
        float gx = x + i * 6 * px;
        Vec3 a{gx, y + 7 * px, 0}, b{gx + 5 * px, y + 7 * px, 0}, cc{gx + 5 * px, y, 0}, d{gx, y, 0};
        uint8_t r, g, bl, al;
        unpack(c, r, g, bl, al);
        Vertex va{a.x, a.y, 0, u0, v1, r, g, bl, al}, vb{b.x, b.y, 0, u1, v1, r, g, bl, al};
        Vertex vc{cc.x, cc.y, 0, u1, v0, r, g, bl, al}, vd{d.x, d.y, 0, u0, v0, r, g, bl, al};
        dyn_.insert(dyn_.end(), {va, vb, vc, va, vc, vd});
    }
    post2d(spr_[SPR_FONT], false);
    return w;
}

} // namespace iris
