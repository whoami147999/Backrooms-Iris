#include "models.h"

#include <algorithm>
#include <cmath>

namespace iris {

void ModelBuilder::push_pose(Vec3 pivot, float pitch, float yaw, float roll) {
    poses_.push_back({pivot, std::cos(pitch), std::sin(pitch), std::cos(yaw), std::sin(yaw), std::cos(roll), std::sin(roll)});
}
void ModelBuilder::pop_pose() { if (!poses_.empty()) poses_.pop_back(); }

Vec3 ModelBuilder::xf_dir(Vec3 n) const {
    for (int i = (int)poses_.size() - 1; i >= 0; i--) {
        const Pose& p = poses_[(size_t)i];
        // pitch about x (positive tips +z up... forward toward -y), roll about z, yaw about y
        float y = n.y * p.cp - n.z * p.sp, z = n.y * p.sp + n.z * p.cp;
        n.y = y; n.z = z;
        float x = n.x * p.cr - n.y * p.sr; y = n.x * p.sr + n.y * p.cr;
        n.x = x; n.y = y;
        x = n.x * p.cy + n.z * p.sy; z = -n.x * p.sy + n.z * p.cy;
        n.x = x; n.z = z;
    }
    if (camera_) return n;
    // local x = right, local z = forward; world: right = (cos, -sin), forward = (-sin, -cos)
    float cy = std::cos(yaw_), sy = std::sin(yaw_);
    return {n.x * cy - n.z * sy, n.y, -n.x * sy - n.z * cy};
}

Vec3 ModelBuilder::xf_point(Vec3 p) const {
    for (int i = (int)poses_.size() - 1; i >= 0; i--) {
        const Pose& q = poses_[(size_t)i];
        Vec3 d = p - q.pivot;
        float y = d.y * q.cp - d.z * q.sp, z = d.y * q.sp + d.z * q.cp;
        d.y = y; d.z = z;
        float x = d.x * q.cr - d.y * q.sr; y = d.x * q.sr + d.y * q.cr;
        d.x = x; d.y = y;
        x = d.x * q.cy + d.z * q.sy; z = -d.x * q.sy + d.z * q.cy;
        d.x = x; d.z = z;
        p = q.pivot + d;
    }
    if (camera_) return p;
    float cy = std::cos(yaw_), sy = std::sin(yaw_);
    return {pos_.x + p.x * cy - p.z * sy, p.y + ground_, pos_.z - p.x * sy - p.z * cy};
}

uint8_t ModelBuilder::shade(Vec3 n, float base) const {
    float d = std::max(0.0f, n.dot(key_));
    float sky = 0.5f + 0.5f * n.y;               // a bit of light from above everywhere
    float k = (0.30f + 0.55f * d + 0.20f * sky) * light_;
    return (uint8_t)std::min(255.0f, std::max(0.0f, base * k * 255.0f));
}

void ModelBuilder::tri(Vec3 a, Vec3 na, Vec3 b, Vec3 nb, Vec3 c, Vec3 nc, Rgb col) {
    Vec3 P[3] = {xf_point(a), xf_point(b), xf_point(c)};
    Vec3 N[3] = {xf_dir(na), xf_dir(nb), xf_dir(nc)};
    for (int i = 0; i < 3; i++) {
        float u = (P[i].x + P[i].z) * 2.0f, v = P[i].y * 2.0f; // grit texture, world-aligned
        out_.push_back({P[i].x, P[i].y, P[i].z, u, v, shade(N[i], col.r), shade(N[i], col.g), shade(N[i], col.b), 255});
    }
}

void ModelBuilder::quad(Vec3 a, Vec3 na, Vec3 b, Vec3 nb, Vec3 c, Vec3 nc, Vec3 d, Vec3 nd, Rgb col) {
    tri(a, na, b, nb, c, nc, col);
    tri(a, na, c, nc, d, nd, col);
}

void ModelBuilder::ellipsoid(Vec3 c, Vec3 r, Rgb col, float detail) {
    int seg = std::max(5, (int)(seg_ * detail)), rings = std::max(3, seg / 2);
    for (int j = 0; j < rings; j++) {
        float p0 = -PI / 2 + PI * j / rings, p1 = -PI / 2 + PI * (j + 1) / rings;
        for (int k = 0; k < seg; k++) {
            float a0 = 2 * PI * k / seg, a1 = 2 * PI * (k + 1) / seg;
            auto U = [&](float ph, float a) { return Vec3{std::cos(ph) * std::cos(a), std::sin(ph), std::cos(ph) * std::sin(a)}; };
            auto at = [&](Vec3 u) { return Vec3{c.x + u.x * r.x, c.y + u.y * r.y, c.z + u.z * r.z}; };
            auto nrm = [&](Vec3 u) { Vec3 n{u.x / r.x, u.y / r.y, u.z / r.z}; return n * (1.0f / std::max(1e-5f, n.len())); };
            Vec3 u00 = U(p0, a0), u01 = U(p0, a1), u10 = U(p1, a0), u11 = U(p1, a1);
            quad(at(u01), nrm(u01), at(u00), nrm(u00), at(u10), nrm(u10), at(u11), nrm(u11), col);
        }
    }
}

void ModelBuilder::tube(Vec3 a, Vec3 b, float r, Rgb col, bool caps, float detail) {
    capsule(a, b, r, r, col, false);
    if (caps) { // flat ends
        Vec3 d = b - a;
        float len = d.len();
        if (len < 1e-5f) return;
        d = d * (1.0f / len);
        Vec3 up = std::fabs(d.y) > 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
        Vec3 e1{d.y * up.z - d.z * up.y, d.z * up.x - d.x * up.z, d.x * up.y - d.y * up.x};
        e1 = e1 * (1.0f / e1.len());
        Vec3 e2{d.y * e1.z - d.z * e1.y, d.z * e1.x - d.x * e1.z, d.x * e1.y - d.y * e1.x};
        int seg = std::max(5, (int)(seg_ * detail));
        for (int k = 0; k < seg; k++) {
            float a0 = 2 * PI * k / seg, a1 = 2 * PI * (k + 1) / seg;
            Vec3 o0 = e1 * std::cos(a0) + e2 * std::sin(a0), o1 = e1 * std::cos(a1) + e2 * std::sin(a1);
            tri(b, d, b + o0 * r, d, b + o1 * r, d, col);
            tri(a, d * -1, a + o1 * r, d * -1, a + o0 * r, d * -1, col);
        }
    }
}

void ModelBuilder::capsule(Vec3 a, Vec3 b, float ra, float rb, Rgb col, bool caps) {
    Vec3 ax = b - a;
    float len = ax.len();
    if (len < 1e-5f) { if (caps) ellipsoid(a, {ra, ra, ra}, col, 0.6f); return; }
    Vec3 d = ax * (1.0f / len);
    Vec3 up = std::fabs(d.y) > 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
    Vec3 e1{d.y * up.z - d.z * up.y, d.z * up.x - d.x * up.z, d.x * up.y - d.y * up.x};
    e1 = e1 * (1.0f / e1.len());
    Vec3 e2{d.y * e1.z - d.z * e1.y, d.z * e1.x - d.x * e1.z, d.x * e1.y - d.y * e1.x};
    float slope = (ra - rb) / len;
    for (int k = 0; k < seg_; k++) {
        float a0 = 2 * PI * k / seg_, a1 = 2 * PI * (k + 1) / seg_;
        Vec3 o0 = e1 * std::cos(a0) + e2 * std::sin(a0), o1 = e1 * std::cos(a1) + e2 * std::sin(a1);
        Vec3 n0 = o0 + d * slope, n1 = o1 + d * slope;
        n0 = n0 * (1.0f / n0.len()); n1 = n1 * (1.0f / n1.len());
        quad(a + o0 * ra, n0, a + o1 * ra, n1, b + o1 * rb, n1, b + o0 * rb, n0, col);
    }
    if (caps) { // round joints: a small sphere at each end
        ellipsoid(a, {ra, ra, ra}, col, 0.6f);
        ellipsoid(b, {rb, rb, rb}, col, 0.6f);
    }
}

void ModelBuilder::cone(Vec3 base, Vec3 tip, float r, Rgb col) { capsule(base, tip, r, 0.003f, col, false); }

void ModelBuilder::box(Vec3 c, Vec3 h, Rgb col) {
    const Vec3 N[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (const Vec3& n : N) {
        // two axes spanning the face
        Vec3 u = std::fabs(n.y) > 0.5f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
        Vec3 v{n.y * u.z - n.z * u.y, n.z * u.x - n.x * u.z, n.x * u.y - n.y * u.x};
        Vec3 fc{c.x + n.x * h.x, c.y + n.y * h.y, c.z + n.z * h.z};
        Vec3 us{u.x * h.x, u.y * h.y, u.z * h.z}, vs{v.x * h.x, v.y * h.y, v.z * h.z};
        quad(fc - us - vs, n, fc + us - vs, n, fc + us + vs, n, fc - us + vs, n, col);
    }
}

void ModelBuilder::loft(const Ring* R, int n, Rgb col, bool cap_bottom, bool cap_top) {
    if (n < 2) return;
    const int seg = std::max(6, seg_);
    for (int i = 0; i + 1 < n; i++) {
        const Ring& a = R[i];
        const Ring& b = R[i + 1];
        float dy = std::max(1e-4f, b.c.y - a.c.y);
        for (int k = 0; k < seg; k++) {
            float t0 = 2 * PI * k / seg, t1 = 2 * PI * (k + 1) / seg;
            auto P = [&](const Ring& r, float t) { return Vec3{r.c.x + std::cos(t) * r.rx, r.c.y, r.c.z + std::sin(t) * r.rz}; };
            auto N = [&](float t) { // outward, tilted by how the radius changes between the two rings
                float ex = std::cos(t) / std::max(1e-4f, (a.rx + b.rx) * 0.5f), ez = std::sin(t) / std::max(1e-4f, (a.rz + b.rz) * 0.5f);
                float l = std::sqrt(ex * ex + ez * ez);
                ex /= l; ez /= l;
                float dr = ((b.rx - a.rx) * std::fabs(std::cos(t)) + (b.rz - a.rz) * std::fabs(std::sin(t))) / dy;
                Vec3 nn{ex, -dr, ez};
                return nn * (1.0f / nn.len());
            };
            Vec3 n0 = N(t0), n1 = N(t1);
            quad(P(a, t1), n1, P(a, t0), n0, P(b, t0), n0, P(b, t1), n1, col);
        }
    }
    auto cap = [&](const Ring& r, bool top) {
        Vec3 nn{0, top ? 1.0f : -1.0f, 0};
        for (int k = 0; k < seg; k++) {
            float t0 = 2 * PI * k / seg, t1 = 2 * PI * (k + 1) / seg;
            Vec3 p0{r.c.x + std::cos(t0) * r.rx, r.c.y, r.c.z + std::sin(t0) * r.rz}, p1{r.c.x + std::cos(t1) * r.rx, r.c.y, r.c.z + std::sin(t1) * r.rz};
            if (top) tri(r.c, nn, p0, nn, p1, nn, col);
            else tri(r.c, nn, p1, nn, p0, nn, col);
        }
    };
    if (cap_bottom) cap(R[0], false);
    if (cap_top) cap(R[n - 1], true);
}

void ModelBuilder::torus(Vec3 c, Vec3 axis, float R, float r, Rgb col) {
    float al = axis.len();
    Vec3 d = al > 1e-5f ? axis * (1.0f / al) : Vec3{0, 1, 0};
    Vec3 up = std::fabs(d.y) > 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
    Vec3 e1{d.y * up.z - d.z * up.y, d.z * up.x - d.x * up.z, d.x * up.y - d.y * up.x};
    e1 = e1 * (1.0f / e1.len());
    Vec3 e2{d.y * e1.z - d.z * e1.y, d.z * e1.x - d.x * e1.z, d.x * e1.y - d.y * e1.x};
    const int seg = std::max(6, seg_), tseg = 4;
    for (int k = 0; k < seg; k++) {
        float a0 = 2 * PI * k / seg, a1 = 2 * PI * (k + 1) / seg;
        Vec3 o0 = e1 * std::cos(a0) + e2 * std::sin(a0), o1 = e1 * std::cos(a1) + e2 * std::sin(a1);
        for (int j = 0; j < tseg; j++) {
            float b0 = 2 * PI * j / tseg, b1 = 2 * PI * (j + 1) / tseg;
            auto pt = [&](Vec3 o, float b) { return c + o * (R + std::cos(b) * r) + d * (std::sin(b) * r); };
            auto nm = [&](Vec3 o, float b) { return o * std::cos(b) + d * std::sin(b); };
            quad(pt(o0, b0), nm(o0, b0), pt(o1, b0), nm(o1, b0), pt(o1, b1), nm(o1, b1), pt(o0, b1), nm(o0, b1), col);
        }
    }
}

// ------------------------------------------------------------------ humanoid
static Vec3 swing_down(float len, float angle) { return {0, -len * std::cos(angle), len * std::sin(angle)}; } // a limb hanging, swung forward by angle

// 1.5: two-bone IK. From the root, with bone lengths a then b, reach toward target; the middle joint bends
// toward `pole`. Returns the middle joint and moves `target` in if it's out of reach.
static Vec3 two_bone(Vec3 root, Vec3& target, float a, float b, Vec3 pole) {
    Vec3 d = target - root;
    float dl = d.len();
    float maxl = (a + b) * 0.999f, minl = std::fabs(a - b) + 1e-3f;
    if (dl < 1e-5f) { d = {0, -1, 0}; dl = 1e-5f; }
    Vec3 dir = d * (1.0f / dl);
    if (dl > maxl) { dl = maxl; target = root + dir * dl; }
    if (dl < minl) { dl = minl; target = root + dir * dl; }
    float ca = clampf((a * a + dl * dl - b * b) / (2 * a * dl), -1.0f, 1.0f), sa = std::sqrt(std::max(0.0f, 1 - ca * ca));
    Vec3 pp = pole - dir * pole.dot(dir);
    float pl = pp.len();
    pp = pl > 1e-5f ? pp * (1.0f / pl) : Vec3{0, 0, 1};
    return root + dir * (a * ca) + pp * (a * sa);
}

void Humanoid::build(ModelBuilder& m) {
    const float thigh = leg * 0.5f, shin = leg * 0.5f;
    const float B = bulk;
    // the hips rise over each planted foot and dip between steps; running leans in and lifts the knees
    float pelvis_y = leg * (1.0f - crouch * 0.38f) + 0.03f + (std::fabs(std::cos(phase)) - 0.64f) * 0.045f * stride * bob;
    hip_c = {0, pelvis_y, 0};
    const float run = std::max(0.0f, stride - 0.75f) * 4.0f; // 0 walking .. 1 flat out
    twist = std::sin(phase) * 0.13f * stride;                 // shoulders turn against the stride
    // ----- legs (IK): the foot follows a step path planted on the ground, the knee bends forward to reach it
    for (int s = 0; s < 2; s++) {
        float side = s == 0 ? -1.0f : 1.0f;
        float ph = phase + (s == 0 ? 0.0f : PI);
        Vec3 hip{side * hip_w, pelvis_y, 0};
        // stance (cos < 0): on the ground, sliding back under the body as fast as the body moves forward;
        // swing (cos > 0): lifted and carried forward
        float A = stride_len * std::min(1.0f, stride * 4.0f); // (a full step as soon as you're moving: the phase itself slows with speed)
        float lift = std::max(0.0f, std::cos(ph)) * (0.1f + run * 0.12f) * std::min(1.0f, stride * 1.5f);
        float ankle_y = 0.075f + lift;
        Vec3 an{side * (hip_w + crouch * 0.05f), ankle_y, std::sin(ph) * A + crouch * 0.06f};
        Vec3 kn = two_bone(hip, an, thigh, shin, {side * 0.15f, 0.0f, 1.0f});
        knee[s] = kn; ankle[s] = an;
        m.capsule(hip, kn, limb_r * 1.22f * B, limb_r * 0.88f * B, legs, false);
        m.ellipsoid(hip + (kn - hip) * 0.38f + Vec3{side * 0.006f, 0, 0.012f}, {limb_r * 1.2f * B, thigh * 0.32f, limb_r * 1.15f * B}, legs, 0.7f);   // thigh
        m.ellipsoid(kn, {limb_r * 0.92f * B, limb_r * 0.95f * B, limb_r * 0.95f * B}, legs, 0.6f);                                             // knee
        m.capsule(kn, an, limb_r * 0.86f * B, limb_r * 0.55f * B, legs, false);
        m.ellipsoid(kn + (an - kn) * 0.3f + Vec3{0, 0, -0.02f}, {limb_r * 0.9f * B, shin * 0.26f, limb_r * 0.95f * B}, legs, 0.6f);       // calf
        // the foot: flat while it's on the ground, toes up as it swings through
        float toe_up = std::max(0.0f, std::cos(ph)) * 0.3f * std::min(1.0f, stride * 1.5f);
        m.push_pose(an, -toe_up);
        Vec3 heel = an + Vec3{0, -0.035f, -0.035f}, toe = an + Vec3{0, -0.04f, 0.15f};
        m.capsule(heel, toe, limb_r * 0.82f, limb_r * 0.62f, feet);
        m.box(an + Vec3{0, -0.064f, 0.055f}, {limb_r * 0.85f, 0.011f, 0.11f}, {feet.r * 0.7f, feet.g * 0.7f, feet.b * 0.7f}); // sole (its bottom at the floor)
        m.pop_pose();
        foot[s] = toe;
    }
    // ----- the body: one surface from the hips to the neck (hips, waist, ribcage, shoulders)
    Vec3 up{0, std::cos(lean), std::sin(lean)};
    Vec3 base{0, pelvis_y, 0};
    neck_base = base + up * torso;
    chest_c = base + up * (torso * 0.72f);
    waist_c = base + up * (torso * 0.36f);
    m.push_pose(base, lean, twist * 0.6f);
    {
        const float T = torso;
        const float hipx = (hip_w + limb_r * 1.25f) * B, sh = (shoulder_w + arm_r * 0.9f) * B;
        ModelBuilder::Ring R[8] = {
            {{0, pelvis_y - 0.07f, 0.0f}, hipx * 0.8f, belly.z * 0.8f * B},
            {{0, pelvis_y + 0.02f, 0.0f}, hipx, belly.z * 0.98f * B},
            {{0, pelvis_y + T * 0.2f, 0.005f}, belly.x * 0.97f * B, belly.z * 0.95f * B},
            {{0, pelvis_y + T * 0.38f, 0.01f}, belly.x * 0.9f * B, belly.z * 0.9f * B},   // the waist
            {{0, pelvis_y + T * 0.6f, 0.012f}, chest.x * 0.98f * B, chest.z * 1.0f * B},
            {{0, pelvis_y + T * 0.78f, 0.008f}, chest.x * 1.04f * B, chest.z * 1.02f * B}, // the chest
            {{0, pelvis_y + T * 0.92f, 0.0f}, sh, chest.z * 0.8f * B},                      // across the shoulders
            {{0, pelvis_y + T + 0.01f, 0.0f}, arm_r * 1.9f * B, arm_r * 1.7f * B},           // the base of the neck
        };
        m.loft(R, 3, legs, true, false); // the hips, in the trousers' colour
        m.loft(R + 2, 6, top, false, true);
    }
    m.pop_pose();
    // ----- arms: deltoid, upper arm, elbow, forearm, a hand with fingers
    for (int s = 0; s < 2; s++) {
        float side = s == 0 ? -1.0f : 1.0f;
        float ph = phase + (s == 0 ? PI : 0.0f);
        const float Y = twist * 0.6f; // (the body's turn: the shoulders go with it)
        Vec3 sh = neck_base + Vec3{side * shoulder_w * std::cos(Y), -0.05f, -side * shoulder_w * std::sin(Y)};
        shoulder[s] = sh;
        float a = std::sin(ph) * (arm_swing + run * 0.25f) * stride + arm_forward + lean * 0.5f;
        if (arm_a[s] < 1e8f) a = arm_a[s];
        Vec3 el = sh + swing_down(upper_arm, a) + Vec3{side * 0.02f, 0, 0};
        float eb = 0.25f + std::max(0.0f, std::sin(ph)) * 0.6f * stride + arm_forward * 0.2f + run * 0.7f;
        if (arm_eb[s] < 1e8f) eb = arm_eb[s];
        Vec3 wr = el + swing_down(forearm, a + eb);
        if (hand_ik[s]) { // 1.5: reach for a point (both hands on a rifle): the elbow drops down and out
            wr = neck_base + hand_rel[s];
            el = two_bone(sh, wr, upper_arm, forearm, {side * 0.6f, -1.0f, -0.25f});
        }
        elbow[s] = el; wrist[s] = wr;
        m.ellipsoid(sh + Vec3{side * 0.012f, -0.01f, 0}, {arm_r * 1.75f * B, arm_r * 1.6f * B, arm_r * 1.65f * B}, top, 0.6f);   // deltoid
        m.capsule(sh, el, arm_r * 1.25f * B, arm_r * 0.95f * B, top, false);
        m.ellipsoid(sh + (el - sh) * 0.45f + Vec3{0, 0, 0.008f}, {arm_r * 1.25f * B, upper_arm * 0.3f, arm_r * 1.3f * B}, top, 0.6f); // biceps
        m.ellipsoid(el, {arm_r * 1.0f * B, arm_r * 1.0f * B, arm_r * 1.0f * B}, top, 0.5f);
        m.capsule(el, wr, arm_r * 1.05f * B, arm_r * 0.75f * B, top, false);
        // the hand: a palm, four fingers and a thumb, curled by grip
        Vec3 d = wr - el;
        float dl = d.len();
        d = dl > 1e-5f ? d * (1.0f / dl) : Vec3{0, -1, 0};
        hand_dir[s] = d;
        Vec3 ref{1, 0, 0};
        Vec3 across = ref - d * d.dot(ref);
        float al = across.len();
        across = al > 1e-4f ? across * (1.0f / al) : Vec3{0, 0, 1};
        Vec3 palm_n{d.y * across.z - d.z * across.y, d.z * across.x - d.x * across.z, d.x * across.y - d.y * across.x}; // toward the palm side
        if (palm_n.z < 0) palm_n = palm_n * -1.0f;
        Vec3 pc = wr + d * 0.045f;
        m.ellipsoid(pc, {arm_r * 0.95f, arm_r * 0.95f, arm_r * 0.95f}, hands, 0.6f);
        m.ellipsoid(pc + d * 0.015f, {arm_r * 0.9f, arm_r * 0.9f, arm_r * 0.9f}, hands, 0.5f);
        float g = clampf(grip[s], 0, 1);
        Vec3 knuckles = wr + d * 0.085f;
        if (fingers && m.seg() >= 5) {
            for (int f = 0; f < 4; f++) {
                Vec3 b0 = knuckles + across * ((f - 1.5f) * arm_r * 0.42f);
                Vec3 mid = b0 + d * (0.034f * (1.0f - g * 0.4f)) + palm_n * (0.02f * g);
                Vec3 tip = mid + d * (0.026f * (1.0f - g)) + palm_n * (0.028f * g);
                float fr = arm_r * 0.2f;
                m.tube(b0, mid, fr, hands, false, 0.5f);
                m.capsule(mid, tip, fr, fr * 0.85f, hands, false);
            }
            Vec3 tb = wr + d * 0.04f + across * (-side * arm_r * 0.7f) + palm_n * 0.01f;
            m.capsule(tb, tb + d * 0.03f + palm_n * (0.025f + g * 0.01f) + across * (side * 0.01f * g), arm_r * 0.24f, arm_r * 0.18f, hands, false);
        } else {
            m.ellipsoid(knuckles + d * 0.02f + palm_n * (0.01f * g), {arm_r * 0.85f, arm_r * 0.9f, arm_r * 0.75f}, hands, 0.5f);
        }
        hand[s] = wr + d * 0.07f + palm_n * 0.02f;
    }
    // ----- neck and head: a skull, a jaw, cheekbones, a nose, eye sockets
    Vec3 neck_top = neck_base + up * neck;
    m.capsule(neck_base, neck_top, arm_r * 1.3f, arm_r * 1.15f, skin, false);
    head_c = neck_top + Vec3{0, head.y * 0.85f, head.z * 0.15f};
    m.push_pose(head_c, head_tilt);
    m.ellipsoid(head_c + Vec3{0, head.y * 0.08f, -head.z * 0.05f}, {head.x, head.y * 0.92f, head.z}, skin);
    if (bare_head) {
        Rgb shadow{skin.r * 0.55f, skin.g * 0.5f, skin.b * 0.5f};
        m.ellipsoid(head_c + Vec3{0, -head.y * 0.45f, head.z * 0.22f}, {head.x * 0.78f, head.y * 0.42f, head.z * 0.7f}, skin, 0.7f);  // jaw
        m.ellipsoid(head_c + Vec3{0, -head.y * 0.05f, head.z * 0.95f}, {head.x * 0.13f, head.y * 0.2f, head.z * 0.16f}, skin, 0.5f);  // nose
        for (int s = -1; s <= 1; s += 2)
            m.ellipsoid(head_c + Vec3{s * head.x * 0.38f, head.y * 0.15f, head.z * 0.8f}, {head.x * 0.2f, head.y * 0.12f, head.z * 0.12f}, shadow, 0.5f); // eye sockets
    }
    if (has_hair) m.ellipsoid(head_c + Vec3{0, head.y * 0.38f, -head.z * 0.15f}, {head.x * 1.06f, head.y * 0.72f, head.z * 1.02f}, hair);
    m.pop_pose();
}

} // namespace iris
