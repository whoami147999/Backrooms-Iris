// Backrooms Iris - curved low-poly models built every frame from primitives: capsules (limbs),
// ellipsoids (heads, torsos), boxes and tubes (guns, tools). Smooth per-vertex shading with a key
// light, so they read as solid shapes instead of stacked boxes. Used for entities, other players
// and the first-person view models. Segment counts drop on the Vita.
#pragma once
#include <cstdint>
#include <vector>

#include "../core/math.h"
#include "chunk_mesh.h" // Vertex

namespace iris {

struct Rgb { float r, g, b; };

class ModelBuilder {
public:
    ModelBuilder(std::vector<Vertex>& out, int seg) : out_(out), seg_(seg) {}
    // where the model stands (world): position on the floor and facing; or camera space for view models
    void place(Vec2 pos, float yaw, float ground = 0) { pos_ = pos; yaw_ = yaw; ground_ = ground; camera_ = false; }
    void place_camera() { camera_ = true; }
    void set_light(float level, Vec3 key_dir) { light_ = level; key_ = key_dir * (1.0f / key_dir.len()); }
    // an extra rotation applied to everything that follows (local, before placement): pitch about x, then roll about z, then yaw about y
    void push_pose(Vec3 pivot, float pitch, float yaw = 0, float roll = 0);
    void pop_pose();

    void ellipsoid(Vec3 c, Vec3 r, Rgb col, float detail = 1.0f);
    void capsule(Vec3 a, Vec3 b, float ra, float rb, Rgb col, bool caps = true);
    void tube(Vec3 a, Vec3 b, float r, Rgb col, bool caps = true, float detail = 1.0f);
    void box(Vec3 c, Vec3 half, Rgb col);
    void cone(Vec3 base, Vec3 tip, float r, Rgb col);
    // 1.4: one smooth surface through a stack of horizontal elliptical rings (bodies, boots, tanks):
    // no seams or gaps between the parts the way stacked spheres have
    struct Ring { Vec3 c; float rx, rz; };
    void loft(const Ring* rings, int n, Rgb col, bool cap_bottom = false, bool cap_top = false);
    // a ring around an axis (seals, cuffs, tape, the rim of a lens)
    void torus(Vec3 c, Vec3 axis, float R, float r, Rgb col);
    int seg() const { return seg_; }
    void tri(Vec3 a, Vec3 na, Vec3 b, Vec3 nb, Vec3 c, Vec3 nc, Rgb col); // 1.7: one flat triangle (moth wings)

private:
    struct Pose { Vec3 pivot; float cp, sp, cy, sy, cr, sr; };
    std::vector<Vertex>& out_;
    int seg_;
    Vec2 pos_;
    float yaw_ = 0, ground_ = 0;
    bool camera_ = false;
    float light_ = 1;
    Vec3 key_{0.3f, 0.85f, 0.4f};
    std::vector<Pose> poses_;
    Vec3 xf_point(Vec3 p) const;
    Vec3 xf_dir(Vec3 n) const;
    void quad(Vec3 a, Vec3 na, Vec3 b, Vec3 nb, Vec3 c, Vec3 nc, Vec3 d, Vec3 nd, Rgb col);
    uint8_t shade(Vec3 n_world, float base) const;
};

// A two-legged figure: everything that walks upright uses this, with its own proportions.
struct Humanoid {
    float leg = 0.85f;          // hip to ankle
    float torso = 0.55f;        // pelvis to the base of the neck
    float neck = 0.08f;
    float hip_w = 0.11f, shoulder_w = 0.2f;
    float upper_arm = 0.3f, forearm = 0.28f;
    float limb_r = 0.06f, arm_r = 0.045f;
    Vec3 chest{0.19f, 0.2f, 0.12f}, belly{0.16f, 0.17f, 0.11f};
    Vec3 head{0.11f, 0.13f, 0.12f};
    Rgb skin{0.85f, 0.68f, 0.56f}, top{0.3f, 0.3f, 0.35f}, legs{0.2f, 0.22f, 0.3f}, feet{0.12f, 0.1f, 0.09f}, hands{0.85f, 0.68f, 0.56f};
    Rgb hair{0.2f, 0.14f, 0.1f};
    bool has_hair = true;
    // pose / animation
    float phase = 0;            // walk cycle (radians)
    float stride = 0;           // 0 standing .. 1 full stride
    float lean = 0;             // forward lean of the torso (radians)
    float crouch = 0;           // 0..1
    float arm_forward = 0;      // both arms raised forward (radians)
    float arm_swing = 0.6f;
    float head_tilt = 0;
    float arm_a[2] = {1e9f, 1e9f};   // 1.3: override one arm's angle (forward/up from hanging down) and elbow bend
    float arm_eb[2] = {1e9f, 1e9f};
    // 1.4: anatomy and motion
    float grip[2] = {0.25f, 0.25f};  // how far the fingers curl (0 open .. 1 a fist)
    bool fingers = true;             // separate fingers (off: mitten hands, for claws and paws)
    bool bare_head = true;           // draw a face (jaw, nose, eye sockets); off when something covers it
    float bulk = 1.0f;               // >1: a baggy suit over the body
    float bob = 1.0f;                // how much the hips rise and fall with each step
    // 1.5: legs and arms are solved with two-bone IK now. Feet are planted on the ground and travel exactly
    // stride_len either side of the hip (match it to how fast `phase` advances per metre walked: 1 / rate),
    // so they don't slide or sink into the floor when crouching. Hands can be sent to a point (relative to
    // the base of the neck) to hold something with both hands.
    float stride_len = 0.31f;
    bool hand_ik[2] = {false, false};
    Vec3 hand_rel[2];
    // outputs: joint positions (local) for extras
    Vec3 head_c, chest_c, hand[2], foot[2], shoulder[2], hip_c;
    Vec3 elbow[2], wrist[2], knee[2], ankle[2], neck_base, hand_dir[2], waist_c;
    float twist = 0;                 // the shoulders' turn against the hips this frame
    void build(ModelBuilder& m);
};

} // namespace iris
