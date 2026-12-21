// HOR+ for God of War (his session 12-19: the in-engine cutscenes cut at top and bottom at wide aspects). The way
// of God of War II's port (gow2 port/overrides.cpp CameraProjection over 0x177008, commit bf5df81): the camera's
// projection is widened for the call when the game leaves the camera at zoom 1 (menu, cutscenes), so the vertical
// extent stays 4:3's and the sides show more.
// GoW 1's projection is 0x169250(cam), the one reader of the aspect word 0x331330 that writes the camera's extents
// (found by its readers, as in GoW II, 12-19): +0x37C = the lens' (+0x360 -> +0xF8, halved, through 0x183C78) - else
// 0.567; +0x380 = +0x37C x the zoom +0x378 x the viewport's width (+0x36C - +0x368) / (aspect x its height
// (+0x374 - +0x370)); +0x384 / +0x388 from there.
// PS2HOST_HOR_PLUS=0: the game's own (A/B). PS2HOST_HOR_PLUS_LOG=1: the cameras' zooms and extents, once a second.
// PS2HOST_HOR_PLUS_DIR=-1: the zoom divided instead of multiplied (diagnosis: which way widens).
#include "options_page.h"
#include "ps2host/gs.h"
#include "ps2host/run.h"
#include "ps2host/wide_picture.h"
#include "ps2rt/generated.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

void F_00169250(lifted::Context& c);   // the camera's projection (lifted)
void F_001208C8(lifted::Context& c);   // the view's bounding planes (lifted)

namespace gow1 {
namespace {

using u32 = std::uint32_t;

float AsFloat(u32 v) {
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}
u32 AsWord(float f) {
    u32 v;
    std::memcpy(&v, &f, 4);
    return v;
}

// THE TITLE HEAD'S NEAR PLANE (the maintainer's session 12-20: Kratos' skull falling apart - the
// right half of the face gone, the skull's inside and the fire seen through it, as the head slides right on Load /
// Treasures). Not culling (PS2HOST_HOR_PLUS_CULL=0 the same): the head passes the camera closer than its near plane
// (+0x384 = -10 units), which cuts it; on a 4:3 picture that part is past the right edge, at wide aspects it shows.
// In the shell with HOR+ on, the projection is made with a near plane of -3 (runs bs_hd329 / bs_hdn3 / bs_hdn1,
// 12-20: -3 and -1 whole, the rest of the title unchanged). PS2HOST_TITLE_NEAR=0: the game's (A/B); =<units> another.
// ...and through the title's fade after NEW GAME (the maintainer's F12 708 / 719 12-20: a small hole in the forehead
// on the first NEW GAME, not on the second). 2 pictures after PS2_Done the in-game movie sets its Pause* variables
// (MenuInShell false: run fh_setvar, frame 831) while the head is still drawn and fades out for ~130 pictures; the
// title's camera went back to -10 from then (run fh_cams). The dark layer in front of the face (tbp 3BA0, the
// nearest at z 0x83A9xx) sits right at -10 there: in his capture its triangles at the hole come as GIF fans (prim 5D,
// the game's VU1 clipper - 88 / 158 / 46 in F12 708 / 719 / 737, none in the pictures after nor in a run of the same
// pose), the face's other layers and textures the same as in that run (gsmem / trace compared); at -12 the run of the
// same pose loses a large piece of that layer (1221 fans, run fh_n12). Whether -10 cuts depends on the head's exact
// distance then, hence only sometimes. So the cameras projected in the shell keep the near plane for 150 pictures
// past the shell's last one (the fade ends ~130 after it; the game keeps the same camera objects for the opening
// and play, run fh_fix: to frame 1200) - then, for good until the shell again, the game's (sooner in play: 0x29DBB4
// = 3). PS2HOST_TITLE_FADE=<pictures> another window, =0 none (A/B).
const unsigned long long kTitleFadePictures = [] {
    const char* e = std::getenv("PS2HOST_TITLE_FADE");
    return e ? std::strtoull(e, nullptr, 10) : 150ull;
}();
unsigned long long g_shell_left_at = 0;
u32 g_title_cams[8] = {};
int g_n_title_cams = 0;
bool g_title_after_shell = false;
bool TitleCamera(u32 cam) {
    bool known = false;
    for (int i = 0; i < g_n_title_cams; ++i) known |= g_title_cams[i] == cam;
    if (MenuInShell()) {
        if (!known && g_n_title_cams < 8) g_title_cams[g_n_title_cams++] = cam;
        g_title_after_shell = true;
        g_shell_left_at = ps2host::GuestFrame();
        return true;
    }
    if (!g_title_after_shell) return false;
    if (ps2host::GuestFrame() - g_shell_left_at > kTitleFadePictures || u32(generated::ReadU32(0x0029DBB4u)) == 3u) {
        std::fprintf(stderr, "[camera] title scene over at f %llu: the game's near plane again\n",
                     (unsigned long long)ps2host::GuestFrame());
        g_title_after_shell = false;
        g_n_title_cams = 0;
        return false;
    }
    return known;
}
void CameraProjectionInner(lifted::Context& c);
void CameraProjection(lifted::Context& c) {
    static const float near_want = [] {
        const char* e = std::getenv("PS2HOST_TITLE_NEAR");
        return e ? float(std::atof(e)) : -3.0f;
    }();
    const u32 cam = u32(c.r[4]);
    if (near_want != 0.0f && cam >= 0x100000u && cam < 0x2000000u && !(cam & 3u) && TitleCamera(cam) &&
        HorPlusActive()) {
        const u32 old = u32(generated::ReadU32(cam + 0x384u));
        generated::Write32(cam + 0x384u, AsWord(near_want));
        CameraProjectionInner(c);
        generated::Write32(cam + 0x384u, old);
        return;
    }
    CameraProjectionInner(c);
}
void CameraProjectionInner(lifted::Context& c) {
    static const bool on = [] {
        const char* e = std::getenv("PS2HOST_HOR_PLUS");
        return !(e && e[0] == '0');
    }();
    static const bool log = [] {
        const char* e = std::getenv("PS2HOST_HOR_PLUS_LOG");
        return e && e[0] == '1';
    }();
    static const int dir = [] {
        const char* e = std::getenv("PS2HOST_HOR_PLUS_DIR");
        return e && e[0] == '-' ? -1 : 1;
    }();
    const u32 cam = u32(c.r[4]);
    const float aspect = ps2host::WideAspect();
    const bool cam_ok = cam >= 0x100000u && cam < 0x2000000u && !(cam & 3u);
    const u32 zoom_word = cam_ok ? u32(generated::ReadU32(cam + 0x378u)) : 0u;
    const float zoom = AsFloat(zoom_word);
    static const std::pair<unsigned long long, unsigned long long> cam_frames = [] {   // PS2HOST_HOR_PLUS_CAMS=a-b
        unsigned long long x = 0, y = 0;
        if (const char* e = std::getenv("PS2HOST_HOR_PLUS_CAMS")) std::sscanf(e, "%llu-%llu", &x, &y);
        return std::pair<unsigned long long, unsigned long long>(x, y ? y : x);
    }();
    if (cam_frames.first && cam_ok) {
        const unsigned long long f = ps2host::GuestFrame();
        if (f >= cam_frames.first && f <= cam_frames.second) {
            const u32 lp = u32(generated::ReadU32(cam + 0x360u));
            const u32 lo = lp >= 0x100000u && lp < 0x2000000u ? u32(generated::ReadU32(lp + 0x8u)) : 0u;
            const u32 sp = u32(c.r[29]);
            std::fprintf(stderr, "[cams] f %llu cam %08X r5 %08X r6 %08X ra %08X vp %.3f %.3f %.3f %.3f near %.3f far %.1f "
                         "stack %08X %08X %08X %08X %08X %08X %08X %08X\n", f, cam, u32(c.r[5]), u32(c.r[6]), u32(c.r[31]),
                         AsFloat(u32(generated::ReadU32(cam + 0x368u))), AsFloat(u32(generated::ReadU32(cam + 0x36Cu))),
                         AsFloat(u32(generated::ReadU32(cam + 0x370u))), AsFloat(u32(generated::ReadU32(cam + 0x374u))),
                         AsFloat(u32(generated::ReadU32(cam + 0x384u))), AsFloat(u32(generated::ReadU32(cam + 0x388u))),
                         u32(generated::ReadU32(sp + 0x2C0u)), u32(generated::ReadU32(sp + 0x10u)),
                         u32(generated::ReadU32(sp + 0x20u)), u32(generated::ReadU32(sp + 0x30u)),
                         u32(generated::ReadU32(sp + 0x40u)), u32(generated::ReadU32(sp + 0x50u)),
                         u32(generated::ReadU32(sp + 0x60u)), u32(generated::ReadU32(sp + 0x70u)));
            (void)lo;
        }
    }
    if (log && cam_ok) {   // every camera once (its first call), then once a second
        static u32 seen[32] = {};
        static int n_seen = 0;
        bool known = false;
        for (int i = 0; i < n_seen; ++i) known |= seen[i] == cam;
        if (!known && n_seen < 32) {
            seen[n_seen++] = cam;
            const u32 lensp = u32(generated::ReadU32(cam + 0x360u));
            std::fprintf(stderr, "[camera] new cam %08X at f %llu: zoom %.4f +360 %08X (self %d) viewport %.1f %.1f %.1f %.1f "
                         "+3B0 %.4f caller %08X\n", cam, (unsigned long long)ps2host::GuestFrame(), zoom, lensp,
                         int(lensp == cam + 0x360u), AsFloat(u32(generated::ReadU32(cam + 0x368u))),
                         AsFloat(u32(generated::ReadU32(cam + 0x36Cu))), AsFloat(u32(generated::ReadU32(cam + 0x370u))),
                         AsFloat(u32(generated::ReadU32(cam + 0x374u))), AsFloat(u32(generated::ReadU32(cam + 0x3B0u))),
                         u32(c.r[31]));
        }
        static std::atomic<long long> last{0};
        const long long now = std::chrono::duration_cast<std::chrono::milliseconds>(
                                  std::chrono::steady_clock::now().time_since_epoch()).count();
        if (now - last.load(std::memory_order_relaxed) >= 1000) {
            last.store(now, std::memory_order_relaxed);
            std::fprintf(stderr, "[camera] f %llu cam %08X zoom %.4f lens %.4f extents %.4f %.4f aspect word %.4f\n",
                         (unsigned long long)ps2host::GuestFrame(), cam, zoom,
                         AsFloat(u32(generated::ReadU32(cam + 0x37Cu))), AsFloat(u32(generated::ReadU32(cam + 0x380u))),
                         AsFloat(u32(generated::ReadU32(cam + 0x384u))), AsFloat(u32(generated::ReadU32(0x331330u))));
        }
    }
    // Only a camera at zoom 1 (GoW II's lesson: the game's gameplay camera may widen itself - twice widened looked like extra
    // field of view, his look in GoW II).
    // ...and only a camera with a lens: the 2D's cameras (the title logo's, the HUD's - runs hpo_* 12-19, one camera
    // widened at a time: the logo went flat, the HUD moved) have none and take the game's 0.567; the 3D's camera
    // (title Kratos, cutscenes, play) has one.
    bool lens = false;
    if (cam_ok) {
        const u32 lp = u32(generated::ReadU32(cam + 0x360u));
        lens = lp != cam + 0x360u && lp >= 0x100000u && lp < 0x2000000u && u32(generated::ReadU32(lp + 0x8u)) != 0u;
    }
    // (The title too since the maintainer's session 12-19 - Kratos' head jumping to the middle: the title's own picture
    // and HOR+ from NEW GAME on made a jump. Its fire plane is widened as wide as the picture: ui_centre.cpp.)
    if (!on || aspect < 1.34f || !cam_ok || !lens || std::fabs(zoom - 1.0f) > 1e-4f) {
        F_00169250(c);
        if (log && cam_ok) {   // after: its lens' values (which cameras are the 2D's)
            static u32 told[32] = {};
            static int n_told = 0;
            bool known = false;
            for (int i = 0; i < n_told; ++i) known |= told[i] == cam;
            if (!known && n_told < 32) {
                told[n_told++] = cam;
                const u32 lp = u32(generated::ReadU32(cam + 0x360u));
                const u32 lens = lp != cam + 0x360u ? u32(generated::ReadU32(lp + 0x8u)) : 0u;
                std::fprintf(stderr, "[camera] cam %08X after: +37C %.4f +380 %.4f +384 %.4f +388 %.4f lens obj %08X +F8 %.4f "
                             "near/far? +3A0 %.3f +3A4 %.3f +3A8 %.3f +3AC %.3f\n", cam,
                             AsFloat(u32(generated::ReadU32(cam + 0x37Cu))), AsFloat(u32(generated::ReadU32(cam + 0x380u))),
                             AsFloat(u32(generated::ReadU32(cam + 0x384u))), AsFloat(u32(generated::ReadU32(cam + 0x388u))),
                             lens, lens ? AsFloat(u32(generated::ReadU32(lens + 0xF8u))) : 0.0f,
                             AsFloat(u32(generated::ReadU32(cam + 0x3A0u))), AsFloat(u32(generated::ReadU32(cam + 0x3A4u))),
                             AsFloat(u32(generated::ReadU32(cam + 0x3A8u))), AsFloat(u32(generated::ReadU32(cam + 0x3ACu))));
            }
        }
        return;
    }
    static const u32 only = [] {   // PS2HOST_HOR_PLUS_ONLY=hex (diagnosis): that camera alone
        const char* e = std::getenv("PS2HOST_HOR_PLUS_ONLY");
        return e ? u32(std::strtoul(e, nullptr, 16)) : 0u;
    }();
    if (only && cam != only) {
        F_00169250(c);
        return;
    }
    // The zoom alone (x k) gave 4:3's height but 4:3's width too - the 4:3 picture stretched (his question 12-19,
    // runs hpl_*: the 21:9 picture matched the stretched 4:3 one at 0.99, its middle at 0.29). The width comes from
    // the lens (+0x37C = cot(lens / 2), its +0xF8 in radians), and the lens sets the height as well: measured (runs
    // hpl_off / hpl_219 / hpw_219, 12-19) the zoom scales only the height, the lens both. So the lens alone, widened
    // so that tan(lens / 2) grows by k: the width x k, the height back at 4:3's (the game's own wide picture had it
    // short by k). The zoom stays.
    const float k = aspect / (4.0f / 3.0f);
    const u32 lp = u32(generated::ReadU32(cam + 0x360u));
    const u32 lens_obj = u32(generated::ReadU32(lp + 0x8u));
    const u32 lens_word = u32(generated::ReadU32(lens_obj + 0xF8u));
    const float lens_angle = AsFloat(lens_word);
    const bool lens_ok = lens_angle > 0.01f && lens_angle < 3.0f;
    const float wide_angle = lens_ok ? 2.0f * std::atan(k * std::tan(lens_angle * 0.5f)) : lens_angle;
    if (lens_ok) generated::Write32(lens_obj + 0xF8u, AsWord(wide_angle));
    const float kz = lens_ok ? 1.0f : k;
    generated::Write32(cam + 0x378u, AsWord(dir > 0 ? zoom * kz : zoom / kz));
    F_00169250(c);
    generated::Write32(cam + 0x378u, zoom_word);
    if (lens_ok) generated::Write32(lens_obj + 0xF8u, lens_word);
}

}  // namespace

// The view's bounding planes (0x1208C8(cam, ...): the lens' angle x 1 / the aspect word - four planes the game
// leaves out what lies outside of). Left at 4:3's, the sides of a HOR+ picture lost the scenery's pieces past the
// 4:3 view (his session 12-19, "schattenrand": the opening's mist and cliffs ending in a straight edge, runs
// bd_219 / bd_329 at the same place in the world). For the call: the lens' wide angle (as the projection's) and
// the aspect word so that angle / aspect stays 4:3's height.
void ViewPlanes(lifted::Context& c) {
    static const bool on = [] {
        const char* e = std::getenv("PS2HOST_HOR_PLUS_CULL");
        return !(e && e[0] == '0');
    }();
    const u32 cam = u32(c.r[4]);
    const bool cam_ok = cam >= 0x100000u && cam < 0x2000000u && !(cam & 3u);
    if (std::getenv("PS2HOST_HOR_PLUS_LOG")) {
        static unsigned long long last = 0;
        const unsigned long long f = ps2host::GuestFrame();
        if (f / 100 != last / 100) {
            last = f;
            std::fprintf(stderr, "[planes] f %llu cam %08X zoom %.4f +360 %08X active %d ra %08X\n", f, cam,
                         cam_ok ? AsFloat(u32(generated::ReadU32(cam + 0x378u))) : 0.0f,
                         cam_ok ? u32(generated::ReadU32(cam + 0x360u)) : 0u, int(HorPlusActive()), u32(c.r[31]));
        }
    }
    if (!on || !cam_ok || !HorPlusActive()) {
        F_001208C8(c);
        return;
    }
    const float zoom = AsFloat(u32(generated::ReadU32(cam + 0x378u)));
    const u32 lp = u32(generated::ReadU32(cam + 0x360u));
    if (std::fabs(zoom - 1.0f) > 1e-4f || lp == cam + 0x360u || lp < 0x100000u || lp >= 0x2000000u) {
        F_001208C8(c);
        return;
    }
    const u32 lens_obj = u32(generated::ReadU32(lp + 0x8u));
    if (lens_obj < 0x100000u || lens_obj >= 0x2000000u) {
        F_001208C8(c);
        return;
    }
    const u32 lens_word = u32(generated::ReadU32(lens_obj + 0xF8u)), aspect_word = u32(generated::ReadU32(0x331330u));
    const float lens = AsFloat(lens_word);
    if (!(lens > 0.01f && lens < 3.0f)) {
        F_001208C8(c);
        return;
    }
    const float k = ps2host::WideAspect() / (4.0f / 3.0f);
    const float wide = 2.0f * std::atan(k * std::tan(lens * 0.5f));
    generated::Write32(lens_obj + 0xF8u, AsWord(wide));
    generated::Write32(0x331330u, AsWord(wide * (4.0f / 3.0f) / lens));
    F_001208C8(c);
    generated::Write32(lens_obj + 0xF8u, lens_word);
    generated::Write32(0x331330u, aspect_word);
}

// HOR+ widens the 3D now (not off, a wide ASPECT RATIO, not the shell): the opening's backdrop plane is widened
// with it (ui_centre.cpp).
bool HorPlusActive() {
    static const bool on = [] {
        const char* e = std::getenv("PS2HOST_HOR_PLUS");
        return !(e && e[0] == '0');
    }();
    return on && ps2host::WideAspect() >= 1.34f;   // (the title too: the head's jump to the middle at NEW GAME, 12-19)
}

// THE TITLE'S BLACK CARDS (the maintainer's session 12-20: on Load or Treasures in the main menu Kratos' head
// slides right and part of its geometry falls apart). Not culling - every face triangle is drawn at 32:9 where
// 16:9 draws it (trace keys and positions, 12-20). The title scene has two opaque black quads near the camera beside
// the 4:3 view (4:3 GS x 640-784 at picture 496: never seen on a console), untextured PATH1 strips of RGBA 00000080,
// z 0x828xxx..0x835xxx against the face's 0x801xxx: HOR+ brings them in, and as Kratos slides right they cut his face
// and the red mark (his F12 1582 / 1650 / 1695). While the shell shows with HOR+ on, the GS drops untextured opaque
// black triangles from PATH1 nearer than z 0x820000 (the toolkit's Gs::draw_veto, 5080ce6f); off the shell the veto is
// cleared, so play keeps every fast path. PS2HOST_TITLE_VETO=0: off (A/B).
namespace {
bool TitleBlackCard(const ps2host::gs::Gs::DrawCall& call, int path) {
    if (path != 1 || (call.prim & 0x10u) != 0 || call.count < 3) return false;   // PATH1, untextured
    const unsigned type = unsigned(call.prim & 7u);
    if (type < 3 || type > 5) return false;                                      // triangles, strips, fans
    for (std::uint32_t i = 0; i < call.count; ++i) {
        const auto& v = call.vertices[i];
        if (v.r | v.g | v.b) return false;
        if (v.a < 0x80u || v.z < 0x820000u) return false;
    }
    return true;
}
}  // namespace

void UpdateTitleVeto() {
    static const bool allowed = [] {
        const char* e = std::getenv("PS2HOST_TITLE_VETO");
        return !(e && e[0] == '0');
    }();
    const bool want = allowed && MenuInShell() && !EngineScene() && HorPlusActive();
    auto& gs = ps2host::gs::TheGs();
    auto* const veto = want ? &TitleBlackCard : nullptr;
    if (gs.draw_veto != veto) gs.draw_veto = veto;
}

void RegisterCameraWide() {
    ps2host::Override(0x00169250u, CameraProjection,
                      "camera projection: HOR+ for zoom-1 cameras (cutscenes, menu) at wide aspects (camera_wide.cpp)");
    ps2host::Override(0x001208C8u, ViewPlanes, "view's bounding planes: HOR+'s width (camera_wide.cpp)");
}

}  // namespace gow1
