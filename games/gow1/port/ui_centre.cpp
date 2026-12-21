// The 4:3 UI in a wide picture (the maintainer's look 12-19: the logo stretched at every aspect but 4:3, at 32:9
// the most). GoW II's way (gow2 port/overrides.cpp UiPath1Filter, commits bf5df81 / 35bb1ce): no list of
// parts - every 2D primitive of the VU1 PATH1 stream is pressed toward the frame's middle by k = (4/3) / aspect, so
// the game's FLP movies (title logo, menus, pause, legends, prompts, HUD) keep their 4:3 shape in the middle; our own
// texts are squeezed by the same k (menu_font.cpp SetMenuSqueeze) and stay lined up with them.
// Which vertices are the UI's: GoW 1 draws its 2D with the depth test ALWAYS or off, like GoW II (title 12-19: the
// logo and the font TEST 0x3360B; Kratos' 3D GEQUAL/GREATER - 0x50000 / 0x70000). Full-screen layers (the title's fire
// 0x30000, a dimming over the whole frame) touch both side edges and are tall: left wide (the overlay rule).
// Frame: x offset 1792 (middle 0x8000 in 12.4), y offset 1824, 512 x 512 (PAL).
// PS2HOST_UI_CENTRE=0: off (A/B). PS2HOST_UI_LOG=f1-f2: the big primitives of those frames, kept / moved.
// HUD EDGES (the maintainer's word 12-19: the mash button, the sword UI element and the combo counter belong at the
// screen's edge; GoW II's rules and pitfalls): in play only (gate from options_page.cpp each picture), these go to the frame's
// edge instead of the middle - the same distance from the edge on screen as at 4:3, unstretched. From the UI log of
// gameplay frames 2500 / 3500 (runs hudlog / hudlog2 12-19, PS2HOST_UI_LOG_ALL=1):
//   LEFT:  the sword block (blade 0x2928 x 14..218 y 17..107, health/magic/orbs 0x258E.. x 22..142 y 16..95): wholly
//          in x <= 232, y <= 120; the mash prompt's ring (0x3A50, x 15..113, y 339..421).
//   RIGHT: the combo counter (letters 0x2184 + its orb 0x2908, x 408..485, y 250..339): wholly right of 395 in y
//          240..350.
//   The papyrus plate (0x25E8, >= 200 x 50 below y 300; this picture's or the last one's box) keeps everything in it
//   centred (GoW II's lesson: a plain box tore the papyrus' letters there). The papyrus itself stays 4:3 (his word 12-19).
// TITLE LOGO (the maintainer's word 12-19: the logo a little higher): on the title the logo (0x2DC0 tbw 8, above y 240) is moved up
// by the lift options_page.cpp hands over each picture.
#include "options_page.h"
#include "ps2host/run.h"
#include "ps2host/wide_picture.h"

#include "ps2host/prompts.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <vector>

namespace gow1 {
namespace {

using u32 = std::uint32_t;
using u64 = std::uint64_t;

constexpr u32 kCx = 0x8000u;                       // the frame's middle, x (1792 + 256) x 16
constexpr u32 kLeft = kCx - 0x1000u, kRight = kCx + 0x1000u;
constexpr u32 kTop = 1824u * 16u, kBottom = kTop + 512u * 16u;

u32 SqueezeX(u32 x, float k, u32 anchor = kCx) {
    const float v = float(anchor) + (float(x & 0xFFFF) - float(anchor)) * k;
    return v <= 0.0f ? 0u : v >= 65535.0f ? 0xFFFFu : u32(v + 0.5f);
}
bool IsXyz(u32 reg) { return reg == 0x4 || reg == 0x5 || reg == 0xC || reg == 0xD; }

struct PrimState {
    u32 prim = 0;           // the last PRIM (bit 4: textured) - the mash prompt's rule (MashRule)
    u64 test[2] = {0, 0};
    u32 tex0[2] = {0, 0};   // TEX0's low word: tbp (bits 0..13), tbw (14..19)
    u32 tex0h[2] = {0, 0};  // its high word (TH, TCC, TFX, CBP ...: TexLog)
    u32 rgba = 0;           // the last RGBAQ's colour (R the low byte, A the high): the covering black (below)
    u64 alpha[2] = {0, 0};
    u32 ctxt = 0;
};
thread_local PrimState g_state;
thread_local u32 g_program = 0;

// The opening's backdrop (the maintainer's session 12-19: the fire background should appear in the chosen aspect
// ratio; then a shadow edge seen once the fire is gone): one plane in the scene, sized to fill 4:3 from
// the title's camera - the fire fading out on it after NEW GAME, then a dark layer (the shadow's edge). With HOR+ it
// no longer reaches the sides. Found by hiding textures (runs th*_, 12-19): PSMT4 64 x 128, TBW 2 (two layers, the
// address changes when the title's textures go); the format alone is not its own (other objects - tex5), so: while
// that format's primitives of one texture fill the picture's 4:3-equal middle (their box in the picture before at
// least 85 % of it each way), they are widened about the centre by the HOR+ factor - the plane as wide as the
// picture. Once the camera leaves it (smaller), as drawn.
bool BackdropFormat(u32 tex0, u32 tex0h) { return (tex0 & 0xFFFFC000u) == 0xD9408000u && (tex0h & 1u) == 1u; }
// One decision for all of the format's primitives (the maintainer's session 12-19: the fire kept changing its aspect
// ratio - one entry per texture began narrow at each new address, and in real time the VU1 thread's pictures can
// skip one): stretched while the format filled the middle within the last 4 pictures, or this primitive does.
struct Backdrop {
    u64 frame = 0, filled_at = 0;
    u32 x0 = 0xFFFF, x1 = 0, y0 = 0xFFFF, y1 = 0;
};
Backdrop g_backdrop;
// The opening's haze card (the maintainer's word 12-19: the shadow edge at the left removed for this one
// cutscene): a bright card behind the cliffs, seen past their model's end at wide aspects (the cliffs are built
// to ~1.3 x the 4:3 half-width) - a straight bright band at the left. Not drawn in in-engine scenes at wide aspects
// (runs th7 / th8: texture 0x3440 with CLUT 0x2006C885; the 4:3 middle changes by 0.1 - 3 of 255 on average).
bool HazeCard(u32 tex0, u32 tex0h) { return tex0 == 0xDD30B440u && tex0h == 0x2006C885u && EngineScene(); }
// The opening's cloud veil (the maintainer's F12 19740..20371 12-19: the shadow he meant - a jagged edge in the sky
// at the left and right, 32:9): a see-through cloud layer (texture 0x2DC0, CLUT 0x2006C486, ALPHA 0x44) built only
// as wide as the 4:3 view. Hidden (run skyB) the edge goes; widened about the centre like the fire in in-engine
// scenes at wide aspects (runs sky329 / sky219: the edge gone, the 4:3 middle unchanged; 16:9 unchanged).
bool CloudCard(u32 tex0, u32 tex0h) { return tex0 == 0x21312DC0u && tex0h == 0x2006C486u && EngineScene(); }
bool Widened(u32 tex0, u32 tex0h) {
    return (BackdropFormat(tex0, tex0h) || HazeCard(tex0, tex0h) || CloudCard(tex0, tex0h)) && HorPlusActive();
}
// Light cards (his session 12-19, the edge at 641 left: an additive veil - ALPHA 0x48, Cs x As + Cd - over the
// cliffs, built to ~1.3 x the 4:3 half-width; hidden, the edge goes but the middle darkens 147 -> 106 - run th10):
// in in-engine scenes and the title, an additive texture whose primitives fill the 4:3-equal middle (85 % each way,
// within the last 4 pictures) is widened about the centre like the fire - a soft glow, nothing to see stretched.
// Per texture and CLUT.
bool CardsActive() { return HorPlusActive() && (EngineScene() || MenuInShell()); }
// ...only the opening's and the title's own cards (the maintainer's session 12-19: the water flowing over the rail
// sometimes shifted - standing still, the HUD fades, the play counts as an in-engine scene, and the water's additive
// sheet was widened like a card). Texture and CLUT: 0x35A0 / 0x2006DA85 (the opening, the edge at 641), 0x3670 /
// 0x2006DF85 (the title).
bool KnownCard(u32 tex0, u32 tex0h) {
    const u32 tbp = tex0 & 0x3FFFu;
    return (tbp == 0x35A0u && tex0h == 0x2006DA85u) || (tbp == 0x3670u && tex0h == 0x2006DF85u);
}
struct Card {
    u32 t0 = 0, t1 = 0;
    u64 frame = 0, filled_at = 0;
    u32 x0 = 0xFFFF, x1 = 0, y0 = 0xFFFF, y1 = 0;
};
Card g_cards[16];
thread_local bool g_backdrop_tex = false;   // the current TEX0 is the backdrop's format (its vertices are looked at)   // the VU1 program that kicked the packet (TexLog)

// A Start screen (Power Up ...; PSMPause_Check 1..4 - his F12 8932 12-19: torn at 21:9): its whole composition is 4:3,
// parts of it drawn depth-tested - every PATH1 vertex counts as the UI's, points past the 4:3 frame's sides are
// pressed onto them first (GoW II's rule: the frame's edge cut them at 4:3).
std::atomic<bool> g_start_screen{false};
std::atomic<u64> g_hud_drawn{0};   // the picture the sword block's blade (0x2928) was last drawn in (EngineScene)

bool UiState() {
    if (g_start_screen.load(std::memory_order_relaxed)) return true;
    const u64 t = g_state.test[g_state.ctxt];
    return ((t >> 16) & 1) == 0 || ((t >> 17) & 3) == 1;     // no depth test, or ALWAYS
}

std::atomic<bool> g_hud_edges{false};
// A button prompt up (the game's HUD object +0x156C >= 0; options_page.cpp): its place at the left edge also where
// HUD EDGES is off - the save point's "R1" stayed in the 4:3 middle while the door's went to the edge (his F12s
// 12-20 14:46 / 14:49: "alles am richtigen ort passend versetzt").
std::atomic<bool> g_prompt{false};
std::atomic<float> g_logo_lift{0.0f};

struct UiPrim {
    std::vector<u32*> xs;
    std::vector<std::pair<u32*, bool>> ys;  // the y's word, and whether y is its high half (A+D / REGLIST)
    u32 ui = 0, other = 0, xmin = 0xFFFF, xmax = 0, ymin = 0xFFFF, ymax = 0;
    void Clear() {
        xs.clear();
        ys.clear();
        ui = other = 0;
        xmin = ymin = 0xFFFF;
        xmax = ymax = 0;
    }
};

// PS2HOST_TEX_LOG=a-b (diagnosis): per picture, each texture's primitives (count, box, UI or 3D).
void TexLog(const UiPrim& p) {
    static const std::pair<u64, u64> fr = [] {
        unsigned long long a = 0, b = 0;
        if (const char* e = std::getenv("PS2HOST_TEX_LOG")) std::sscanf(e, "%llu-%llu", &a, &b);
        return std::pair<u64, u64>(a, b ? b : a);
    }();
    if (!fr.first || (!p.ui && !p.other)) return;
    struct E { u32 tbp, ui, n, x0, x1, y0, y1, prog, t0, t1, al, ts; };
    static std::vector<E> es;
    static u64 at = 0;
    const u64 f = ps2host::GuestFrame();
    if (f != at) {
        for (const E& e : es)
            std::fprintf(stderr, "[tex] f %llu tbp %04X %s n %u x %.0f..%.0f y %.0f..%.0f prog %04X tex0 %08X %08X alpha %08X test %08X\n", (unsigned long long)at, e.tbp,
                         e.ui ? "ui" : "3d", e.n, (float(e.x0) - float(kLeft)) / 16, (float(e.x1) - float(kLeft)) / 16,
                         (float(e.y0) - float(kTop)) / 16, (float(e.y1) - float(kTop)) / 16, e.prog, e.t0, e.t1, e.al, e.ts);
        es.clear();
        at = f;
    }
    if (f < fr.first || f > fr.second) return;
    const u32 tbp = g_state.tex0[g_state.ctxt] & 0x3FFF, ui = p.ui ? 1u : 0u;
    for (E& e : es)
        if (e.tbp == tbp && e.ui == ui && e.prog == g_program && e.t0 == g_state.tex0[g_state.ctxt] && e.t1 == g_state.tex0h[g_state.ctxt]) {
            ++e.n;
            e.x0 = std::min(e.x0, p.xmin); e.x1 = std::max(e.x1, p.xmax);
            e.y0 = std::min(e.y0, p.ymin); e.y1 = std::max(e.y1, p.ymax);
            return;
        }
    if (es.size() < 200) es.push_back({tbp, ui, 1, p.xmin, p.xmax, p.ymin, p.ymax, g_program, g_state.tex0[g_state.ctxt], g_state.tex0h[g_state.ctxt], u32(g_state.alpha[g_state.ctxt]), u32(g_state.test[g_state.ctxt])});
}

thread_local bool g_tex_only = false;   // the PATH2 look (PS2HOST_TEX_LOG): logged, not changed

// THE MASH PROMPT, OUR OWN (the maintainer 12-20 ~20:50: "ja bau a" - GoW II's way, the game's mash symbol hidden and
// our icon drawn in its place; "eine kleine schwarze umrandung wie bei den anderen symbolen"; "es bewegt sich nur auf
// und ab und soll mashen nachahmen"; the red rings "müssen auf das runde symbol angepasst werden"). The game's stone
// disc (T8 64x64, vertex 404040, its shadow 202020 - the QTE discs' texture too, those 262626: left alone), the
// Circle glyph on it (CC4B00 / AE4200) and the red press rings (untextured 822D2B) at the bottom left are drawn
// nowhere while a non-PlayStation template is on; MashIconFrame draws the icon over a dark disc, round rings, at
// the disc's place (it bobs). From his F12 12-20 20:41, frame 14598: disc x 10..62 y 349..421, glyph 25..47 x
// 367..403, rings 13..59 x 360..422 (alpha 4D / 26).
std::atomic<bool> g_mash_on{false};
struct MashBox {
    u64 frame = 0;
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, alpha = 0;   // GS px of the shown picture (after the squeeze)
    // Always at the screen's left edge (his session 12-20 22:28: "das b icon springt immer noch ab und zu aus der mitte
    // an den bildschirmrand, der einfachste fix ist es immer an den bildschirm rand zu setzen" - its place came from the
    // disc as squeezed, at the edge under HUD EDGES and in the 4:3 middle whenever the gate was off for a picture): the
    // game's 4:3 place pressed toward the left edge by k, whatever rule drew the disc.
    void Add(const UiPrim& p, float a, float k) {
        x0 = std::min(x0, (float(p.xmin) - float(kLeft)) / 16.0f * k);
        x1 = std::max(x1, (float(p.xmax) - float(kLeft)) / 16.0f * k);
        y0 = std::min(y0, (float(p.ymin) - float(kTop)) / 16.0f);
        y1 = std::max(y1, (float(p.ymax) - float(kTop)) / 16.0f);
        alpha = std::max(alpha, a);
    }
    bool Seen() const { return x1 >= x0; }
};
std::mutex g_mash_lock;
MashBox g_face_now, g_face_done, g_ring_now, g_ring_done;   // this picture's, and the last whole one's

void MashRule(UiPrim& p, float k) {
    if (!g_mash_on.load(std::memory_order_relaxed) || g_start_screen.load(std::memory_order_relaxed)) return;
    auto px = [](u32 v, u32 base) { return (float(v) - float(base)) / 16.0f; };
    if (px(p.xmax, kLeft) > 150.0f || px(p.ymin, kTop) < 300.0f) return;    // (the 4:3 frame's place, before the squeeze)
    const u32 rgb = g_state.rgba & 0xFFFFFFu;                              // (R the low byte)
    const bool textured = (g_state.prim >> 4) & 1u;
    const u32 tex = g_state.tex0[g_state.ctxt];
    const bool disc = textured && ((tex >> 20) & 0x3Fu) == 0x13u && ((tex >> 26) & 0xFu) == 6u &&
                      (rgb == 0x404040u || rgb == 0x202020u);
    const bool glyph = !textured && (rgb == 0x004BCCu || rgb == 0x0042AEu);
    const bool ring = !textured && rgb == 0x2B2D82u;
    if (!disc && !glyph && !ring) return;
    if (disc || ring) {
        const u64 f = ps2host::GuestFrame();
        std::lock_guard<std::mutex> hold(g_mash_lock);
        if (g_face_now.frame != f) {
            if (g_face_now.Seen()) g_face_done = g_face_now;
            if (g_ring_now.Seen()) g_ring_done = g_ring_now;
            g_face_now = MashBox{};
            g_ring_now = MashBox{};
            g_face_now.frame = g_ring_now.frame = f;
        }
        if (disc && rgb == 0x404040u) g_face_now.Add(p, 1.0f, k);
        if (ring) g_ring_now.Add(p, float(g_state.rgba >> 24) / 128.0f, k);
    }
    for (u32* x : p.xs) *x = (*x & 0xFFFF0000u) | kLeft;   // drawn nowhere
}

void PrimEnd(UiPrim& p, float k) {
    TexLog(p);
    if (g_tex_only) return;
    // PS2HOST_TEX_HIDE=tbp[,tbp..] (diagnosis, with PS2HOST_TEX_LOG): that texture's 3D primitives drawn nowhere.
    static const std::vector<std::pair<u32, u32>> hide = [] {   // tbp or tbp:TEX0's high word
        std::vector<std::pair<u32, u32>> v;
        if (const char* e = std::getenv("PS2HOST_TEX_HIDE"))
            for (const char* q = e; *q;) {
                char* end = nullptr;
                const u32 t = u32(std::strtoul(q, &end, 16));
                u32 h = 0;
                if (*end == ':') h = u32(std::strtoul(end + 1, &end, 16));
                v.emplace_back(t, h);
                q = *end ? end + 1 : end;
            }
        return v;
    }();
    if (!p.ui && p.other && !p.xs.empty() && k < 1.0f && (g_state.alpha[g_state.ctxt] & 0xFFu) == 0x48u &&
        !BackdropFormat(g_state.tex0[g_state.ctxt], g_state.tex0h[g_state.ctxt]) && CardsActive() &&
        KnownCard(g_state.tex0[g_state.ctxt], g_state.tex0h[g_state.ctxt])) {
        const u32 t0 = g_state.tex0[g_state.ctxt], t1 = g_state.tex0h[g_state.ctxt];
        const u64 f = ps2host::GuestFrame();
        const float need_w = 0.85f * 512.0f * 16.0f * k, need_h = 0.85f * 512.0f * 16.0f;
        auto fills = [&](u32 x0, u32 x1, u32 y0, u32 y1) {
            return x1 > x0 && float(x1 - x0) >= need_w && y1 > y0 && float(y1 - y0) >= need_h;
        };
        Card* cd = nullptr;
        for (Card& e : g_cards)
            if (e.t0 == t0 && e.t1 == t1) cd = &e;
        if (!cd) {
            cd = &g_cards[0];
            for (Card& e : g_cards)
                if (e.frame < cd->frame) cd = &e;
            *cd = Card{};
            cd->t0 = t0;
            cd->t1 = t1;
            cd->frame = f;
        }
        if (cd->frame != f) {
            if (fills(cd->x0, cd->x1, cd->y0, cd->y1)) cd->filled_at = cd->frame;
            cd->frame = f;
            cd->x0 = cd->y0 = 0xFFFF;
            cd->x1 = cd->y1 = 0;
        }
        cd->x0 = std::min(cd->x0, p.xmin); cd->x1 = std::max(cd->x1, p.xmax);
        cd->y0 = std::min(cd->y0, p.ymin); cd->y1 = std::max(cd->y1, p.ymax);
        if (fills(cd->x0, cd->x1, cd->y0, cd->y1) || (cd->filled_at && f - cd->filled_at <= 4))
            for (u32* x : p.xs) *x = (*x & 0xFFFF0000u) | SqueezeX(*x, 1.0f / k);
        p.Clear();
        return;
    }
    if (!p.ui && p.other && !p.xs.empty() && k < 1.0f && Widened(g_state.tex0[g_state.ctxt], g_state.tex0h[g_state.ctxt])) {
        const u32 t0 = g_state.tex0[g_state.ctxt], t1 = g_state.tex0h[g_state.ctxt];
        if (HazeCard(t0, t1)) {   // drawn nowhere
            for (u32* x : p.xs) *x = (*x & 0xFFFF0000u) | kLeft;
            p.Clear();
            return;
        }
        if (CloudCard(t0, t1)) {  // as wide as the picture
            for (u32* x : p.xs) *x = (*x & 0xFFFF0000u) | SqueezeX(*x, 1.0f / k);
            p.Clear();
            return;
        }
        const u64 f = ps2host::GuestFrame();
        const float need_w = 0.85f * 512.0f * 16.0f * k, need_h = 0.85f * 512.0f * 16.0f;
        auto fills = [&](u32 x0, u32 x1, u32 y0, u32 y1) {
            return x1 > x0 && float(x1 - x0) >= need_w && y1 > y0 && float(y1 - y0) >= need_h;
        };
        Backdrop& b = g_backdrop;
        if (b.frame != f) {   // a new picture: did the format fill the middle in the last one?
            if (fills(b.x0, b.x1, b.y0, b.y1)) b.filled_at = b.frame;
            b.frame = f;
            b.x0 = b.y0 = 0xFFFF;
            b.x1 = b.y1 = 0;
        }
        b.x0 = std::min(b.x0, p.xmin); b.x1 = std::max(b.x1, p.xmax);
        b.y0 = std::min(b.y0, p.ymin); b.y1 = std::max(b.y1, p.ymax);
        const bool wide = fills(b.x0, b.x1, b.y0, b.y1) || (b.filled_at && f - b.filled_at <= 4);
        if (std::getenv("PS2HOST_BACKDROP_LOG") && (f % 50) == 0)
            std::fprintf(stderr, "[backdrop] f %llu tbp %04X h %08X wide %d n %zu box x %.0f..%.0f y %.0f..%.0f\n",
                         (unsigned long long)f, t0 & 0x3FFF, t1, int(wide), p.xs.size(),
                         (float(p.xmin) - float(kLeft)) / 16, (float(p.xmax) - float(kLeft)) / 16,
                         (float(p.ymin) - float(kTop)) / 16, (float(p.ymax) - float(kTop)) / 16);
        if (wide)
            for (u32* x : p.xs) *x = (*x & 0xFFFF0000u) | SqueezeX(*x, 1.0f / k);
        p.Clear();
        return;
    }
    if (!hide.empty() && !p.ui && p.other) {
        const u32 tbp = g_state.tex0[g_state.ctxt] & 0x3FFF;
        for (const auto& [h, hh] : hide)
            if (h == tbp && (!hh || hh == g_state.tex0h[g_state.ctxt]))
                for (u32* x : p.xs) *x = (*x & 0xFFFF0000u) | kLeft;
    }
    static std::atomic<u64> mixed{0};
    if (p.ui && p.other) {
        const u64 n = ++mixed;
        if ((n & (n - 1)) == 0)
            std::fprintf(stderr, "[ui] %llu primitives mixed UI depth and other (left as drawn)\n", (unsigned long long)n);
    } else if (p.ui) {
        const bool left_edge = p.xmin <= kLeft + 16, right_edge = p.xmax >= kRight - 16;
        const bool past = p.ymin + 16 < kTop || p.ymax > kBottom + 16;
        const bool half = p.xmax - p.xmin >= 240 * 16;
        const bool edge = (left_edge && right_edge) || ((left_edge || right_edge) && past && half);
        const bool tall = p.ymax - p.ymin >= 240 * 16;
        // A screen of its own over play (the save prompt - his F12 12-20 16:10, "zerrissen": the game sets no menu
        // variable for it, its lines went to the edges as the combo counter's and the sword's): it lays an opaque black
        // over the whole frame first (font 0x2184's quad, 00000080). HUD EDGES off for this picture and the next.
        static thread_local u64 covered_at = 0;
        const u64 now_f = ps2host::GuestFrame();
        // (his F12 12-20 16:56, the Gorgon eye's message: a dimming black of alpha 0x66 over play, sheet 0x3C64 - a
        // black from 0x60 counts; the save prompt's 0x80)
        if (edge && tall && (g_state.rgba & 0xFFFFFFu) == 0 && (g_state.rgba >> 24) >= 0x60u) covered_at = now_f;
        // ...and from its first picture (his F12 12-20 22:42, frame 11701, the Gorgon eye's message, and Poseidon's
        // Rage's: "kurz zerrissen, dann repariert es sich"): while the black fades in (alpha 0x19, 0x33 ...) the
        // message's own full-screen sheet (tbp 0x26A0 there - the address moves, 0x3C64 at 16:56 - textured, vertex
        // colour 606060: its frame's corners) is drawn too - at any alpha.
        if (edge && tall && ((g_state.prim >> 4) & 1u) && (g_state.rgba & 0xFFFFFFu) == 0x606060u) covered_at = now_f;
        const bool covered = covered_at && now_f - covered_at <= 1;
        static const std::pair<u64, u64> log_frames = [] {
            unsigned long long a = 0, b = 0;
            if (const char* e = std::getenv("PS2HOST_UI_LOG")) std::sscanf(e, "%llu-%llu", &a, &b);
            return std::pair<u64, u64>(a, b ? b : a);
        }();
        static const bool log_all = [] {
            const char* e = std::getenv("PS2HOST_UI_LOG_ALL");
            return e && e[0] == '1';
        }();
        if (log_frames.first && (log_all || p.xmax - p.xmin >= 150 * 16 || p.ymax - p.ymin >= 150 * 16)) {
            const u64 f = ps2host::GuestFrame();
            if (f >= log_frames.first && f <= log_frames.second)
                std::fprintf(stderr, "[ui] f %llu tbp %04X tbw %u prim x %.1f..%.1f y %.1f..%.1f n %u: edge %d past %d tall %d -> %s\n",
                             (unsigned long long)f, g_state.tex0[g_state.ctxt] & 0x3FFF,
                             (g_state.tex0[g_state.ctxt] >> 14) & 0x3F, (float(p.xmin) - float(kLeft)) / 16,
                             (float(p.xmax) - float(kLeft)) / 16, (float(p.ymin) - float(kTop)) / 16,
                             (float(p.ymax) - float(kTop)) / 16, p.ui, int(edge), int(past), int(tall),
                             edge && tall ? "kept" : "moved");
        }
        const u32 tex = g_state.tex0[g_state.ctxt], tbp = tex & 0x3FFF, tbw = (tex >> 14) & 0x3F;
        if (tbp == 0x2928u) g_hud_drawn.store(ps2host::GuestFrame(), std::memory_order_relaxed);
        // The title logo up (its x as the rest's).
        const float lift = g_logo_lift.load(std::memory_order_relaxed);
        if (lift > 0.0f && tbp == 0x2DC0u && tbw == 8 && p.ymax <= kTop + 240 * 16) {
            const u32 d = u32(lift * 16.0f + 0.5f);
            for (auto& [w, high] : p.ys) {
                const u32 y = high ? *w >> 16 : *w & 0xFFFF;
                const u32 ny = y > d ? y - d : 0;
                *w = high ? (*w & 0xFFFFu) | (ny << 16) : (*w & 0xFFFF0000u) | ny;
            }
        }
        u32 anchor = kCx;
        const bool start = g_start_screen.load(std::memory_order_relaxed);
        if (start && k < 1.0f) {
            // The sword block in a Start screen's first pictures (the maintainer's look 12-19: the sword HUD moving to
            // the middle on Power Up; run open329: the game draws it on, fading, over the screen's black): its own
            // textures in the top-left corner stay at the left edge; the orb count's letters (font 0x2184, also the
            // screen's) only in their small box.
            auto pxs = [](u32 v, u32 base) { return (float(v) - float(base)) / 16.0f; };
            const bool hud_tex = tbp == 0x2928u || tbp == 0x258Eu || tbp == 0x258Fu || tbp == 0x2630u ||
                                 tbp == 0x2632u || tbp == 0x28A0u || tbp == 0x28B0u || tbp == 0x28F0u || tbp == 0x2908u;
            const bool orb_count = tbp == 0x2184u && pxs(p.xmax, kLeft) <= 100.0f && pxs(p.ymin, kTop) >= 50.0f &&
                                   pxs(p.ymax, kTop) <= 80.0f;
            if ((hud_tex || orb_count) && pxs(p.xmax, kLeft) <= 232.0f && pxs(p.ymax, kTop) <= 120.0f) anchor = kLeft;
        } else if (covered) {
            // (the screen's own composition: 4:3 in the middle)
        } else if (!g_hud_edges.load(std::memory_order_relaxed) && g_prompt.load(std::memory_order_relaxed) &&
                   k < 1.0f) {
            // Only the prompt: the bottom-left rule of HUD EDGES below (his save point's "R1": x 43..87, y 357..387
            // of the 4:3 frame, the door's 22..50).
            auto px = [](u32 v, u32 base) { return (float(v) - float(base)) / 16.0f; };
            if (px(p.xmax, kLeft) <= 150.0f && px(p.ymin, kTop) >= 330.0f) anchor = kLeft;
        } else if (g_hud_edges.load(std::memory_order_relaxed) && k < 1.0f) {
            struct Box {
                u64 frame = 0;
                u32 x0 = 0xFFFF, x1 = 0, y0 = 0xFFFF, y1 = 0;
                bool Holds(const UiPrim& q) const {
                    return x1 >= x0 && q.xmin >= x0 && q.xmax <= x1 && q.ymin >= y0 && q.ymax <= y1;
                }
                bool Near(const UiPrim& q) const {
                    constexpr u32 m = 48 * 16;
                    return x1 >= x0 && q.xmin + m >= x0 && q.xmax <= x1 + m && q.ymin + m >= y0 && q.ymax <= y1 + m;
                }
            };
            static thread_local Box plate_now, plate_last, combo_now, combo_last, title_now, title_last, glass_now,
                glass_last, bar_now, bar_last;
            struct TextLine {
                float cy;
                u32 x0, x1;
            };
            static thread_local std::vector<TextLine> lines_now, lines_last;
            const u64 f = ps2host::GuestFrame();
            if (plate_now.frame != f) {
                // The last PICTURE's boxes, not the last blank's (his F12 12-20 22:35, frames 2405 / 2425: "schrift
                // zerrissen" - "Die Tore von Athens" in three pieces again: where the game draws a picture every second
                // blank, frame + 1 never matched, so the title's, the bar's and the papyrus' boxes were always empty).
                // ("sie flackert zwischen heil und zerrissen hin und her": up to 8 blanks back - the boxes are per
                // thread, and a thread may not see every picture.)
                const bool recent = plate_now.frame + 8 >= f;
                plate_last = recent ? plate_now : Box{};
                combo_last = recent ? combo_now : Box{};
                title_last = recent ? title_now : Box{};
                glass_last = recent ? glass_now : Box{};
                bar_last = recent ? bar_now : Box{};
                plate_now = Box{};
                combo_now = Box{};
                title_now = Box{};
                glass_now = Box{};
                bar_now = Box{};
                plate_now.frame = combo_now.frame = title_now.frame = glass_now.frame = bar_now.frame = f;
                lines_last = recent ? lines_now : std::vector<TextLine>{};
                lines_now.clear();
            }
            auto px = [](u32 v, u32 base) { return (float(v) - float(base)) / 16.0f; };
            // A line of text across the middle (his F12 12-20 22:42, frame 11701, the Gorgon eye's message: "kiste
            // öffnen kurz zerrissen, dann repariert es sich" - while the screen's black was still fading in, below the
            // covered rule's 0x60, its right letters went right with the combo counter's): the font's letters (0x2184)
            // make lines by their middle (within 8 px); a letter whose line, this picture's (left to right: its left
            // part already in) or the last one's, reaches across the middle (x < 200 and > 312 of the 4:3 frame)
            // stays centred. The combo counter's words sit right of 395, the orb count's left of 100: never across.
            bool text_line = false;
            if (tbp == 0x2184u) {
                const float cy = (px(p.ymin, kTop) + px(p.ymax, kTop)) / 2;
                TextLine* line = nullptr;
                for (TextLine& l : lines_now)
                    if (std::fabs(l.cy - cy) <= 8.0f) line = &l;
                if (!line && lines_now.size() < 32) {
                    lines_now.push_back({cy, p.xmin, p.xmax});
                    line = &lines_now.back();
                }
                if (line) {
                    line->x0 = std::min(line->x0, p.xmin);
                    line->x1 = std::max(line->x1, p.xmax);
                }
                auto across = [&](const TextLine& l) {
                    return std::fabs(l.cy - cy) <= 8.0f && px(l.x0, kLeft) < 200.0f && px(l.x1, kLeft) > 312.0f;
                };
                for (const TextLine& l : lines_now) text_line = text_line || across(l);
                for (const TextLine& l : lines_last) text_line = text_line || across(l);
            }
            // A boss's health bar (his F12 12-20 21:44, the Hydra, frame 5379: "die boss leiste wird zerrissen" - its
            // right end, the green and the arrow, taken for the bottom right's and sent to the edge): its thin strips
            // (<= 16 lines) low in the frame make a box; when last picture's box reached across the middle, whatever
            // lies in it (+24 px each way: its ornaments) stays centred.
            const bool bar_strip = p.ymax - p.ymin <= 16 * 16 && px(p.ymin, kTop) >= 380.0f &&
                                   px(p.ymax, kTop) <= 450.0f && p.xmax > p.xmin;
            if (bar_strip) {
                bar_now.x0 = std::min(bar_now.x0, p.xmin);
                bar_now.x1 = std::max(bar_now.x1, p.xmax);
                bar_now.y0 = std::min(bar_now.y0, p.ymin);
                bar_now.y1 = std::max(bar_now.y1, p.ymax);
            }
            auto in_bar = [&](const Box& b) {
                constexpr u32 m = 24 * 16;
                return b.x1 >= b.x0 && px(b.x0, kLeft) < 200.0f && px(b.x1, kLeft) > 312.0f && p.xmin + m >= b.x0 &&
                       p.xmax <= b.x1 + m && p.ymin + m >= b.y0 && p.ymax <= b.y1 + m;
            };
            const bool boss_bar = in_bar(bar_now) || in_bar(bar_last);
            // A place's title (his F12 12-20 17:47, "Die Tore von Athens" at y 93..118: its left letters taken for the
            // top-left HUD's, its right ones for the combo counter's): the font's letters in the band y 85..125 make a
            // line; when last picture's line reached across the middle (x < 200 and > 312 of the 4:3 frame), this
            // picture's letters in it stay centred. (The orb count's letters sit above, y 50..80.)
            const bool title_band = tbp == 0x2184u && px(p.ymin, kTop) >= 85.0f && px(p.ymax, kTop) <= 125.0f;
            if (title_band) {
                title_now.x0 = std::min(title_now.x0, p.xmin);
                title_now.x1 = std::max(title_now.x1, p.xmax);
                title_now.y0 = std::min(title_now.y0, p.ymin);
                title_now.y1 = std::max(title_now.y1, p.ymax);
            }
            const bool title = title_band && title_last.x1 >= title_last.x0 &&
                               px(title_last.x0, kLeft) < 200.0f && px(title_last.x1, kLeft) > 312.0f;
            // The papyrus: one wide piece low in the frame, or (his F12 12-20 16:54, the captain's door's message -
            // "zerrissen", its right half's letters taken for the combo counter's) the message box of 0x25E8 in 153 x
            // 119 pieces from y 290: big pieces in the lower half count too.
            const bool papyrus_piece = (p.xmax - p.xmin >= 200 * 16 && p.ymax - p.ymin >= 50 * 16 && p.ymin >= kTop + 300 * 16) ||
                                       (p.xmax - p.xmin >= 120 * 16 && p.ymax - p.ymin >= 100 * 16 && p.ymin >= kTop + 270 * 16);
            // The boss bar's own strips, by their band alone (his session 12-20 22:28, F12 4362 / 5951: its green
            // fill, 0x3ECC 006600 y 400..406, still went right - by the combo counter's box +48, the blood splat's
            // zoom reaching down): thin (<= 24 lines) in y 380..450 and not the mash prompt's, the button prompts'
            // sheet / rim / letters or the helmet's.
            const u32 rgb_now = g_state.rgba & 0xFFFFFFu;   // (R the low byte)
            const bool mash_colour = rgb_now == 0x404040u || rgb_now == 0x202020u || rgb_now == 0x004BCCu ||
                                     rgb_now == 0x0042AEu || rgb_now == 0x2B2D82u;
            const bool bar_band = !mash_colour && tbp != 0x2AB8u && tbp != 0x2BD8u && tbp != 0x2184u &&
                                  tbp != 0x3A50u && tbp != 0x25D2u && tbp != 0x2584u && tbp != 0x25DAu &&
                                  !glass_now.Holds(p) && !glass_last.Holds(p) &&   // (the hourglass' sand: left)
                                  px(p.ymin, kTop) >= 380.0f && px(p.ymax, kTop) <= 450.0f &&
                                  p.ymax - p.ymin <= 24 * 16 && px(p.xmin, kLeft) >= 60.0f &&
                                  px(p.xmax, kLeft) <= 470.0f;
            if (title || boss_bar || bar_band || text_line) {
                // (a place's title, a boss's bar: centred)
            } else if (papyrus_piece) {
                plate_now.x0 = std::min(plate_now.x0, p.xmin);
                plate_now.x1 = std::max(plate_now.x1, p.xmax);
                plate_now.y0 = std::min(plate_now.y0, p.ymin);
                plate_now.y1 = std::max(plate_now.y1, p.ymax);
            } else if (plate_now.Near(p) || plate_last.Near(p)) {
                // the papyrus' own: centred (+48 px: his F12 12-20 16:57, Poseidon's Rage's message - its lines'
                // ends past the papyrus' pieces)
            } else if (px(p.xmax, kLeft) <= 232.0f && px(p.ymax, kTop) <= 120.0f) {
                anchor = kLeft;
            } else if ((px(p.xmax, kLeft) <= 150.0f && px(p.ymin, kTop) >= 330.0f &&
                        // (not a thin strip in the boss bar's band - the bar's left fill nearly empty, as its green on
                        // the right: his F12 12-20 22:23; the prompts' sheet, rim, letters and the mash ring still go)
                        !(tbp != 0x2AB8u && tbp != 0x2BD8u && tbp != 0x2184u && tbp != 0x3A50u &&
                          px(p.ymin, kTop) >= 380.0f && px(p.ymax, kTop) <= 450.0f && p.ymax - p.ymin <= 16 * 16)) ||
                       ((tbp == 0x25D2u || tbp == 0x2584u || tbp == 0x25DAu) && px(p.xmax, kLeft) <= 165.0f &&
                        px(p.ymin, kTop) >= 250.0f) ||
                       glass_now.Holds(p) || glass_last.Holds(p)) {
                // (the hourglass' sand: untextured triangles inside the glass - his F12 12-20 18:58, frame 2580: a
                // white piece left in the middle. Whatever lies inside this or the last picture's hourglass sheets.)
                if (tbp == 0x25D2u || tbp == 0x2584u || tbp == 0x25DAu) {
                    glass_now.x0 = std::min(glass_now.x0, p.xmin);
                    glass_now.x1 = std::max(glass_now.x1, p.xmax);
                    glass_now.y0 = std::min(glass_now.y0, p.ymin);
                    glass_now.y1 = std::max(glass_now.y1, p.ymax);
                }
                // bottom left: the mash ring (0x3A50 x 15..113 y 339..421) and the button prompts there (his F12 15499,
                // 12-19: "R2" - sheet 0x2AB8 + letters); and the Challenge of the Gods' hourglass - its top 0x25D2, glass
                // 0x2584 and stand 0x25DA, x 129..161 y 295..411 (his F12 12-20 18:38, frame 2147: torn, its stand and
                // count at the edge, its glass from y 295 in 4:3's place). By its sheets: by place alone the Hydra's
                // health bar's left end went to the edge too (his F12 18:45, frame 15672).
                anchor = kLeft;
            } else if (px(p.xmin, kLeft) >= 380.0f && px(p.ymin, kTop) >= 330.0f &&
                       !(tbp != 0x2AB8u && px(p.ymin, kTop) >= 380.0f && px(p.ymax, kTop) <= 450.0f &&
                         p.ymax - p.ymin <= 16 * 16)) {
                // (Not a thin strip in the boss bar's band: the Hydra bar's green fill, nearly empty, is one 0x3ECC
                // strip at x 421..428, y 400..406 of the 4:3 frame - his F12 12-20 22:23, frames 34221 / 34255,
                // "minimal zerrissen": it went to the right edge as the helmet's.)
                // bottom right: the helmet (sheet 0x2AB8, his F12 15499: x ~403..477 of the 4:3 frame)
                anchor = kRight;
            } else if ((tbp == 0x2184u || tbp == 0x2908u || tbp == 0x2918u || tbp == 0x2AA8u) &&
                       px((p.xmin + p.xmax) / 2, kLeft) >= 300.0f && px(p.ymin, kTop) >= 60.0f &&
                       (tbp != 0x2908u || px(p.ymin, kTop) < 380.0f) && px(p.ymax, kTop) <= 440.0f) {
                // (Only the orb texture's: the loading screen's "Lädt..." - font 0x2184, y 381..405 - goes right whole
                // as before; his F12 12-20 22:52, frames 5454 / 5463: "der lädt screen ist zerrissen", its "LÄ" left
                // in the middle by the y 380 cut for all four textures.)
                // (Not from y 380 down: the Hydra's bar draws its green right half with 0x2908 too - strips 00CC00 /
                // 191919, y 394..414, x 256..450 of the 4:3 frame, BEFORE the bar's plate - and they went right with
                // the counter: his F12s 12-20 21:44 / 21:55, frames 5379 / 4610, "die boss leiste wird zerrissen". The
                // bar's box rule above needs the last picture's box, which this session's pictures did not keep.)
                // (+ the blood splat 0x2AA8 - four quads, drawn big and zooming in before the letters: the maintainer's look 12-19:
                // red textures at the combo counter, run cblog frame 4200 - and the orb's glow 0x2918; by the middle,
                // the zooming pieces reach left of 280)
                // The combo counter (his look 12-19: torn - the number zooms in big from above the counter, y ~140,
                // "Merciless!"'s M left of 395, red pieces): its letters (font 0x2184) and orb (0x2908) right of 280
                // go right and make the box; whatever else lies in that box (+48 px each way), this picture's or the
                // last one's (the draw order varies - seen in GoW II), goes with them.
                anchor = kRight;
                combo_now.x0 = std::min(combo_now.x0, p.xmin);
                combo_now.x1 = std::max(combo_now.x1, p.xmax);
                combo_now.y0 = std::min(combo_now.y0, p.ymin);
                combo_now.y1 = std::max(combo_now.y1, p.ymax);
            } else if (combo_now.Near(p) || combo_last.Near(p)) {
                anchor = kRight;
            }
        }
        const bool clamp = start && anchor == kCx;
        if (!(edge && tall))
            for (u32* x : p.xs) {
                u32 v = *x;
                if (clamp) v = (v & 0xFFFF0000u) | std::clamp(v & 0xFFFFu, kLeft, kRight);
                *x = (v & 0xFFFF0000u) | SqueezeX(v, k, anchor);
            }
        MashRule(p, std::min(k, 1.0f));   // (its place from the 4:3 one, pressed to the left edge)
    }
    p.Clear();
}

void SqueezeGif(u32* w, u32 count, float k) {
    thread_local UiPrim p;
    p.Clear();
    auto vertex = [&](u32* x, u32 y, u32* yw, bool high) {
        p.xmin = std::min(p.xmin, *x & 0xFFFF);   // (the box of 3D primitives too: TexLog, the title's fire)
        p.xmax = std::max(p.xmax, *x & 0xFFFF);
        p.ymin = std::min(p.ymin, y);
        p.ymax = std::max(p.ymax, y);
        if (!UiState()) {
            ++p.other;
            static const bool tex_log = std::getenv("PS2HOST_TEX_LOG") != nullptr;
            if (tex_log || g_backdrop_tex) p.xs.push_back(x);   // (PS2HOST_TEX_HIDE; the backdrop)
            return;
        }
        ++p.ui;
        p.xs.push_back(x);
        p.ys.emplace_back(yw, high);
        p.xmin = std::min(p.xmin, *x & 0xFFFF);
        p.xmax = std::max(p.xmax, *x & 0xFFFF);
        p.ymin = std::min(p.ymin, y);
        p.ymax = std::max(p.ymax, y);
    };
    u32 i = 0;
    while (i + 4 <= count) {
        const u32 nloop = w[i] & 0x7FFF, pre = (w[i + 1] >> 14) & 1, flg = (w[i + 1] >> 26) & 3;
        const u32 nreg = (w[i + 1] >> 28) ? (w[i + 1] >> 28) : 16;
        const u64 regs = u64(w[i + 2]) | u64(w[i + 3]) << 32;
        i += 4;
        if (pre) {
            PrimEnd(p, k);
            g_state.ctxt = (w[i - 3] >> (47 - 32 + 9)) & 1;
            g_state.prim = (w[i - 3] >> (47 - 32)) & 0x7FFu;
        }
        if (flg >= 2) {
            i += nloop * 4;
            continue;
        }
        // The 3D at a glance (GoW II's V6 profile: walking every 3D vertex was ~15 % of the VIF1 worker): under a
        // depth-tested state a tag that changes no state (no PRIM, no A+D) is skipped whole.
        static const bool tex_log = std::getenv("PS2HOST_TEX_LOG") != nullptr;   // (diagnosis: the 3D's too)
        g_backdrop_tex = Widened(g_state.tex0[g_state.ctxt], g_state.tex0h[g_state.ctxt]) || CardsActive();
        if (!UiState() && !tex_log && !g_backdrop_tex) {
            bool control = false;
            for (u32 r = 0; r < nreg && !control; ++r) {
                const u32 reg = u32(regs >> (4 * r)) & 0xF;
                control = reg == 0x0 || (flg == 0 && (reg == 0xE || reg == 0x6 || reg == 0x7));
            }
            if (!control) {
                i += flg == 0 ? nloop * nreg * 4 : (nloop * nreg * 2 + 3) & ~3u;
                continue;
            }
        }
        const u32 step = flg == 0 ? 4 : 2;
        for (u32 l = 0; l < nloop; ++l)
            for (u32 r = 0; r < nreg; ++r, i += step) {
                if (i + step > count) {
                    PrimEnd(p, k);
                    return;
                }
                const u32 reg = u32(regs >> (4 * r)) & 0xF;
                const u32 ad = flg == 0 && reg == 0xE ? w[i + 2] & 0xFF : 0xFFu;
                if ((flg != 0 || reg != 0xE) && reg == 0x0) {                 // PRIM
                    PrimEnd(p, k);
                    g_state.ctxt = (w[i] >> 9) & 1;
                    g_state.prim = w[i] & 0x7FFu;
                } else if (ad == 0x00) {
                    PrimEnd(p, k);
                    g_state.ctxt = (w[i] >> 9) & 1;
                    g_state.prim = w[i] & 0x7FFu;
                } else if (ad == 0x06 || ad == 0x07) {                          // TEX0_1 / TEX0_2
                    PrimEnd(p, k);
                    g_state.tex0[ad - 0x06] = w[i];
                    g_state.tex0h[ad - 0x06] = w[i + 1];
                    g_backdrop_tex = Widened(w[i], w[i + 1]) || CardsActive();   // (set inside a tag too)
                } else if (flg == 0 && (reg == 0x6 || reg == 0x7)) {
                    PrimEnd(p, k);
                    g_state.tex0[reg - 0x6] = w[i];
                    g_state.tex0h[reg - 0x6] = w[i + 1];
                    g_backdrop_tex = Widened(w[i], w[i + 1]) || CardsActive();
                } else if (ad == 0x42 || ad == 0x43) {                          // ALPHA_1 / ALPHA_2 (TexLog)
                    PrimEnd(p, k);
                    g_state.alpha[ad - 0x42] = u64(w[i]) | u64(w[i + 1]) << 32;
                } else if (ad == 0x47 || ad == 0x48) {                          // TEST_1 / TEST_2
                    PrimEnd(p, k);
                    g_state.test[ad - 0x47] = u64(w[i]) | u64(w[i + 1]) << 32;
                } else if (flg == 0 && reg == 0x1) {                            // RGBAQ, packed
                    g_state.rgba = (w[i] & 0xFF) | (w[i + 1] & 0xFF) << 8 | (w[i + 2] & 0xFF) << 16 |
                                   (w[i + 3] & 0xFF) << 24;
                } else if (ad == 0x01 || (flg == 1 && reg == 0x1)) {            // RGBAQ as it is
                    g_state.rgba = w[i];
                } else if (flg == 0 && IsXyz(reg)) vertex(&w[i], w[i + 1] & 0xFFFF, &w[i + 1], false);
                else if (IsXyz(ad)) vertex(&w[i], w[i] >> 16, &w[i], true);
                else if (flg == 1 && IsXyz(reg)) vertex(&w[i], w[i] >> 16, &w[i], true);
            }
        if (flg == 1) i = (i + 3) & ~3u;
    }
    PrimEnd(p, k);
}

void UiPath1Filter(u32 program, u32* words, u32 count) {
    g_program = program;
    // ASPECT RATIO (the setting), not the game's own wide flag (GoW II: the game clears its flag at times).
    const float aspect = ps2host::WideAspect();
    // At 4:3 only the title logo's lift has work (k 1: no squeeze).
    // (and the mash prompt's rule, at every aspect)
    if (aspect < 1.34f && g_logo_lift.load(std::memory_order_relaxed) <= 0.0f &&
        !g_mash_on.load(std::memory_order_relaxed))
        return;
    SqueezeGif(words, count, aspect < 1.34f ? 1.0f : ps2host::wide::HorizontalScale(aspect));
}

}  // namespace

// The HUD on screen: the sword block's blade drawn in the last 4 pictures (in play; cutscenes hide it). Seen by the
// UI filter, which works at wide aspects only - where CUTSCENE ASPECT RATIO has work.
bool HudDrawnRecently() {
    const u64 at = g_hud_drawn.load(std::memory_order_relaxed);
    return at != 0 && ps2host::GuestFrame() - at <= 4;
}

namespace {
std::atomic<bool> g_mash_shown{false};
}
void MashIconOff() {
    if (g_mash_shown.exchange(false)) ps2host::SetGameSubtitleTexts({});
}

// The mash prompt our own (MashRule above): each picture on the EE, after the game's frame.
void MashIconFrame() {
    const ps2host::prompts::Icon* icon = ps2host::prompts::IconFor(13);   // Circle; null: the game's own symbol
    g_mash_on.store(icon != nullptr, std::memory_order_relaxed);
    std::atomic<bool>& shown = g_mash_shown;
    MashBox face, ring;
    {
        std::lock_guard<std::mutex> hold(g_mash_lock);
        face = g_face_done;
        ring = g_ring_done;
    }
    const u64 now = ps2host::GuestFrame();
    // Gone as soon as the game stops drawing the disc - also where the guest's frame count stands still (his F12
    // 12-20 21:11, frame 7202: Poseidon's Rage on, a movie began and our icon stayed over it): its last picture
    // more than 150 ms ago, or a movie playing.
    using clock = std::chrono::steady_clock;
    static u64 face_frame = 0;
    static clock::time_point face_at{};
    if (face.frame != face_frame) face_frame = face.frame, face_at = clock::now();
    const bool stale = clock::now() - face_at > std::chrono::milliseconds(150);
    if (!icon || !face.Seen() || face.frame + 4 < now || stale || MoviePlaying()) {
        if (shown) ps2host::SetGameSubtitleTexts({});
        shown = false;
        return;
    }
    // 30 steps a second (GoW II's lesson: each change redraws the layer on the EE).
    static const clock::time_point from = clock::now();
    const int step = int(std::chrono::duration<float>(clock::now() - from).count() * 30.0f);
    static int drawn_step = -1;
    static const ps2host::prompts::Icon* drawn_icon = nullptr;
    if (shown && step == drawn_step && icon == drawn_icon) return;
    drawn_step = step, drawn_icon = icon;
    const float aspect = ps2host::GamePictureAspect();
    const float lines = 448.0f;   // the shown picture's lines (overrides.cpp SetShownHeight)
    const float cx = (face.x0 + face.x1) / 2 / 512.0f, cy = (face.y0 + face.y1) / 2 / lines;
    // The press: a pulse of 7 % at ~1.4 a second (GoW II's 8 % at its own pace - not the same).
    const float pulse = 1.0f + 0.07f * std::sin(float(step) / 30.0f * 2.0f * 3.14159265f * 1.4f);
    // All of it at 60 % (his look 12-20 ~21:05: "das ist okay so reduziere noch die größe auf 60% prozent der
    // derzeitigen größe").
    constexpr float kSize = 0.6f;
    const float d = 46.0f * kSize / lines * pulse;   // the dark disc (the game's face ~ 52 x 65 GS px, tilted)
    auto round_mask = [](float inner) {      // a disc (inner 0) or a ring of that inner radius (0..1 of the outer)
        constexpr u32 n = 96;
        std::vector<std::uint8_t> m(n * n);
        const float c = (n - 1) / 2.0f, r = n / 2.0f - 1.0f;
        for (u32 y = 0; y < n; ++y)
            for (u32 x = 0; x < n; ++x) {
                const float q = std::hypot(float(x) - c, float(y) - c);
                float a = std::clamp(r + 0.5f - q, 0.0f, 1.0f);
                if (inner > 0) a = std::min(a, std::clamp(q - inner * r + 0.5f, 0.0f, 1.0f));
                m[y * n + x] = std::uint8_t(a * 255.0f);
            }
        return m;
    };
    static const std::vector<std::uint8_t> disc_mask = round_mask(0.0f), ring_mask = round_mask(0.86f);
    std::vector<ps2host::GameText> layer;
    auto masked = [&](const std::vector<std::uint8_t>& m, u32 colour, float side, float alpha) {
        ps2host::GameText g;
        g.mask = m;
        if (alpha < 1.0f)
            for (auto& v : g.mask) v = std::uint8_t(float(v) * std::max(0.0f, alpha));
        g.mask_w = g.mask_h = 96;
        g.colour = colour;
        g.height = side, g.width = side / aspect;
        g.x = cx - g.width / 2, g.y = cy - g.height / 2;
        layer.push_back(std::move(g));
    };
    // The red press rings, round about the icon (the game's: an ellipse from its tilt), as large and bright as the
    // game draws them now.
    if (ring.Seen() && ring.frame + 4 >= now) {
        const float side = std::max(d * 1.2f, (ring.y1 - ring.y0) * kSize / lines);
        masked(ring_mask, 0x822D2B, side, std::min(1.0f, ring.alpha * 1.5f));
    }
    masked(disc_mask, 0x101010, d, 1.0f);   // the thin dark rim (his QTE look: the icon ~0.9 of the disc)
    ps2host::GameText g;
    g.image_w = icon->width, g.image_h = icon->height;
    g.image = icon->rgba;
    g.height = d * 0.9f / 0.75f;   // (the template icons are drawn in 75 % of their picture)
    g.width = g.height / aspect;
    g.x = cx - g.width / 2, g.y = cy - g.height / 2;
    layer.push_back(std::move(g));
    ps2host::SetGameSubtitleTexts(layer);
    shown = true;
}

void SetUiFrameState(bool hud_edges, float logo_lift, bool start_screen, bool prompt) {
    g_prompt.store(prompt, std::memory_order_relaxed);
    g_start_screen.store(start_screen, std::memory_order_relaxed);
    g_hud_edges.store(hud_edges, std::memory_order_relaxed);
    g_logo_lift.store(logo_lift, std::memory_order_relaxed);
}

void RegisterUiCentre() {
    if (std::getenv("PS2HOST_TEX_LOG"))   // diagnosis: PATH2's textures in the log too
        ps2host::SetPath2Filter([](u32* w, u32 count, u32) {
            g_tex_only = true;
            SqueezeGif(w, count, 1.0f);
            g_tex_only = false;
        });
    if (const char* e = std::getenv("PS2HOST_UI_CENTRE"); e && e[0] == '0') return;
    ps2host::SetPath1Filter(UiPath1Filter);
}

}  // namespace gow1
