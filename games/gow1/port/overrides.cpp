/*
 * God of War's host implementations of guest functions.
 *
 * An override replaces the translated function at its address: the way a port
 * redirects code that drives hardware the host provides differently, and the
 * way the PC features hook in (a settings menu in the game's own menus,
 * widescreen, the mouse's targets). Register them here with
 * ps2host::Override(address, function, "why"); the original stays callable as
 * F_<ADDRESS>(c). See the engine's docs/PORTING.md and the ps2-port skill.
 *
 * Override as little as possible: the game's own code is the point. The parts
 * both God of War ports share are the toolkit's (logic_rate.h, frame_pacing.h,
 * game_time.h, libkernel_bindings.h, mc2.h BindHandlers); what stays here is
 * God of War's addresses and the calls its own frame end makes.
 */

#include "menu_font.h"
#include "options_page.h"
#include "ps2host/frame_pacing.h"
#include "ps2host/game_time.h"
#include "ps2host/host.h"
#include "ps2host/iop_vm.h"
#include "ps2host/libkernel_bindings.h"
#include "ps2host/logic_rate.h"
#include "ps2host/mc2.h"
#include "ps2host/run.h"
#include "ps2host/settings.h"
#include "ps2rt/generated.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_set>
#include <vector>

#include "logic_rate_sites.inc"     // kLogicRateSpec, from game.json "logic_rate" (engine/tools/logic_rate_sites.py)

void F_0026DB20(lifted::Context& c);   // the movie player's vertical-blank handlers (lifted)
void F_0026DC48(lifted::Context& c);
void F_00183968(lifted::Context& c);   // the wait for the picture's end (lifted)
void F_0017A378(lifted::Context& c);   // the frame end (lifted)
void F_0017D868(lifted::Context& c);   // the timing core, once a picture (lifted)
void F_001BA278(lifted::Context& c);   // the HUD's button prompt: show the named one, -1 none (lifted)
void F_00192958(lifted::Context& c);   // a QTE's hit sound (object, name) (lifted)
void F_00192A50(lifted::Context& c);   // a stick QTE's stick direction: 0 centre, 1 / 3 y, 2 / 4 x (lifted)
void F_001C4180(lifted::Context& c);   // Kratos at a crate: push, pull, the kick's charge and kick (lifted)
void F_0021D978(lifted::Context& c);   // the HUD's prompt stack: (slot, prompt), -1 off (lifted)
void F_001C3E40(lifted::Context& c);   // the thing in Kratos' reach to grab, 0 none (lifted)
void F_001838C8(lifted::Context& c);   // the frame end's three calls before its wait (lifted)
void F_0013FE58(lifted::Context& c);
void F_00220890(lifted::Context& c);
void F_0017A2A8(lifted::Context& c);   // the frame end's calls after its wait (lifted)
void F_0017A1B8(lifted::Context& c);
void F_00189560(lifted::Context& c);   // the movie player's "skippable" flag setter (lifted)
void F_0018A228(lifted::Context& c);   // the movie player's "finished?" query (lifted)

namespace {

namespace pacing = ps2host::frame_pacing;

// 60 Hz (M3, as GoW II: the PAL version at 60 Hz everywhere). The EU game's logic counts in 50ths of a second;
// Option P's blanks are always 59.94 Hz, so unchanged it runs 20 % fast. The US values instead (docs/m3_patch_list.md,
// a static compare of SCES_531.33 with SCUS_973.99): 30 code immediates and 4 data words (the timing block
// 0x29D270: fps int at 0x29D280, the step in seconds at 0x29D28C / 0x29D290 / 0x29D298), now game.json "logic_rate"
// and the toolkit's logic_rate::Apply (settings logic_hz, logic_keep_pal, logic_keep_pal_data). Run at the game's
// main routine 0x138D48 (called once from the entry after the SDK's start-up, as GoW II's 0x146388), before it runs.
void GameStart() {
    ps2host::logic_rate::Apply(kLogicRateSpec);
    // M4 (12-19): the menu lettering and the settings as this run starts (the --setting values are in now).
    gow1::LoadMenuFont(false);
    gow1::TakeSettingsAtStart();
    // GoW steps its logic by the time gone (dt from the blanks): its game time is the blanks' time.
    ps2host::SetGameSpeedFromBlanks(true);
}

// Movies at their own 25 fps on the 59.94-Hz vertical blanks (M3, GoW II's MovieBlank, the maintainer's Variant A
// there): the player's handlers 0x26DB20 / 0x26DC48, its queue's count at 0x30C5C0 and its blank counter 0x30C5E4
// (frame_pacing::MovieCadence; log_movie_cadence=1). The EU movies are 25 fps (FINDINGS "M1 bring-up").
pacing::MovieCadence g_movie(0x0030C5C0u, 0x0030C5E4u, 25.0);
// (+ our mash icon off at once: the game's frame - where MashIconFrame runs - stands still while a movie plays; his
// F12 12-20 21:20, frame 20801: our B over the movie's first pictures.)
void MovieBlankA(lifted::Context& c) {
    gow1::MashIconOff();
    g_movie.Blank(c, F_0026DB20);
}
void MovieBlankB(lifted::Context& c) {
    gow1::MashIconOff();
    g_movie.Blank(c, F_0026DC48);
}

// Skipping movies (the maintainer 2026-12-18: in-game cutscenes and FMVs skipped by a button when wanted, or
// automatically in measurement runs). GoW II's mechanism, matched in GoW 1 (FINDINGS "M1 bring-up"):
//   0x189560(a0) stores a0 to the flag 0x29D47C (GoW II 0x190CF8 / 0x2D7B24) that the playback loop's button test
//   (reads at 0x189C8C / 0x189C9C / 0x189D54) needs; the original sets it only for a movie seen before.
//   skip_cutscenes=1 (player setting; OFF = the original) or movie_skip_anytime=1: always 1 - the game's own button
//   skip then works on a first viewing too.
void SetMovieSkippable(lifted::Context& c) {
    if (ps2host::SettingOn("skip_cutscenes") || ps2host::SettingOn("movie_skip_anytime")) c.r[4] = 1;
    F_00189560(c);
}
//   0x18A228 = "finished?" (GoW II 0x191978). skip_movies=1 (measurement runs): "finished" when the playback loop asks
//   (its call at 0x189E60 returns to 0x189E68), so the loop's own teardown ends the movie at once.
void MovieFinished(lifted::Context& c) {
    if (u32(c.r[31]) == 0x00189E68u && ps2host::SettingOn("skip_movies")) {
        c.r[2] = 1;
        return;
    }
    F_0018A228(c);
}

// BLOOD STAYS (GAME ENHANCEMENTS; God of War II's line, its way - gow2 overrides.cpp BloodDraw): the blood on the
// floor stays longer (the maintainer 12-20: "das blut verschwindet innerhalb weniger sekunden"; then: the game's own
// look on a slower clock, gone after ~10 s instead of ~3 - KeepBloodBlock, below).
// God of War's particles (P2 12-20: his F12 16198 with the RAM dump of picture 16200, his session's dumps 15900-21900;
// route runs bl4 / bl5 with --watch-write): an emitter's draw (0x160C38, its batches by 0x15DDC8) goes into the
// picture's DMA buffer (cursor *0x3312E8) - its texture (an A+D write of TEX0_1), then REF tags straight into the
// particle pool (the drops themselves, 3 qwords a drop {x, y, z, birth} {axis} {axis}; a 23-qword header block
// between), and CNTs of 2:
// {colour} {.., .., step, now}; VU1 draws them (PATH1), fading by age = now - birth. A section's first CNT gives the
// clock of all its blocks (a CNT at a section's end, after the last blocks, is the next emitter's: dump 19800, now
// 31.27 after births of 54.9). The floor's blood is TBP 18F0 PSMT8H 64x64 (the flying drops, TBP 1500, are not
// touched); its drops live ~3 s (oldest seen 2.99 s in every dump). A drop's birth is moved in the pool - the game's
// own record, so it is drawn and kept as the shifted age says (KeepBloodBlock). Read each time: the line acts at once.
// log_blood=1: a count line every 600 pictures.
constexpr u64 kBloodTex0 = 0x18F0ull | (1ull << 14) | (0x1Bull << 20) | (6ull << 26) | (6ull << 30);
constexpr u64 kTex0Bits = (1ull << 34) - 1;     // TBP TBW PSM TW TH
constexpr u32 kBloodMaxQwords = 0x60u;
constexpr float kBloodGameFade = 2.5f;      // the game's drop: fresh to 0.5 s, then 2.5 s to its end (~3 s)
float AsFloat(u32 v) {
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}
u32 AsBits(float f) {
    u32 v;
    std::memcpy(&v, &f, 4);
    return v;
}
struct BloodCount {
    u32 sections = 0, kept = 0, size = 0, time = 0, moved = 0, full = 0, ended = 0;
} g_blood;
// How many drops a picture keeps (blood_max, default 5000: the game's own most - up to ~1200 floor drops alive at once
// in his fights' dumps 12-20 - times 10/3 for the slower clock, and room; below the 7800 that overflowed). A
// safeguard: his session 12-20 13:16 (every drop kept for good, and the mist with them) went black but for the HUD;
// 1000 was reached all the time with a 3 s hold (13:28) and the drops past it went early - "die texturen verschwinden
// unterschiedlich schnell". Past the limit a block is left alone: its drops age as the game's do and go.
u32 g_blood_room = 0;
// A drop's clock - the game's own look, slower (his word 12-20 ~13:35, after "alles so wie vorher, nur der timer wird
// verschoben"): the game's drop is fresh to age 0.5 s (blood_age), then spreads a little (~10 -> ~12.5 GS pixels, his
// F12 16198) and fades out to its end at ~3 s; ours (his word 13:35 "von 0.5 auf 1 und von 2.5 auf 3", 13:38 "also
// zwei mal 3", 13:50 "frisch 6, kleiner und ausblenden auf 4"): the fresh part over blood_fresh seconds (default 6),
// the rest over blood_fade (default 4) - gone after ~10 s. Without memory: each picture a drop's age (now - birth)
// went up by the step; that step is taken back but for its share at the slower rate (fresh: blood_age / blood_fresh,
// after: 2.5 / blood_fade) - so a drop the game moves to another pool slot keeps its age. (By its slot first, 13:39:
// a moved drop looked new and began again - his F12s 13:41:48 .. 13:42:11, small marks still on the floor after more
// than 20 s; gone by 13:42:27.) Each slot once a picture (g_blood_seen).
std::unordered_set<u32> g_blood_seen;
void KeepBloodBlock(u32 at, u32 qwords, float now, float step, float age) {
    if (qwords == 0 || qwords % 3 != 0 || qwords > kBloodMaxQwords || at < 0x00100000u ||
        at + qwords * 16 > 0x02000000u) {
        ++g_blood.size;
        return;
    }
    for (u32 d = 0; d < qwords; d += 3) {             // all of it first: drops of this clock?
        const float birth = AsFloat(u32(generated::ReadU32(at + d * 16 + 12)));
        // (a blood drop is at most ~10 s old: 30 s; an hour let the mist's clock pass - 31 vs 55, 12-20)
        if (!(birth > now - 30.0f && birth <= now + 1.0f)) {
            ++g_blood.time;
            return;
        }
    }
    if (g_blood_room < qwords / 3) {
        ++g_blood.full;
        return;
    }
    g_blood_room -= qwords / 3;
    ++g_blood.kept;
    static const float fresh = std::max(float(std::atof(ps2host::Setting("blood_fresh", "6").c_str())), age);
    static const float fade = std::max(float(std::atof(ps2host::Setting("blood_fade", "4").c_str())), 0.5f);
    for (u32 d = 0; d < qwords; d += 3) {
        const u32 birth_at = at + d * 16 + 12;
        if (!g_blood_seen.insert(birth_at).second) continue;
        const u32 bits = u32(generated::ReadU32(birth_at));
        const float was = std::max(now - AsFloat(bits) - step, 0.0f);     // its age a picture ago
        const float rate = was < age ? age / fresh : kBloodGameFade / fade;
        const u32 want = AsBits(now - (was + step * rate));
        if (want != bits) {
            generated::Write32(birth_at, want);
            ++g_blood.moved;
        }
    }
}
// Once a picture, at its end: the picture's packet buffer (the one the cursor is in: 0x398000.. or 0x3F5000.., two
// buffers taking turns - his dumps, cursors 0x398A88 / 0x3F5288 at a picture's start) from its start to the cursor.
void KeepBlood() {
    if (!ps2host::SettingOn("blood_stays")) return;
    const u32 to = u32(generated::ReadU32(0x003312E8u)) & ~15u;
    const u32 from = to >= 0x003F5000u ? 0x003F5000u : 0x00398000u;
    if (to < 0x00398000u || to > 0x00500000u) return;      // (his dump 17400: the cursor at 0x454690)
    static const float age = float(std::atof(ps2host::Setting("blood_age", "0.5").c_str()));
    static const u32 most = u32(std::strtoul(ps2host::Setting("blood_max", "5000").c_str(), nullptr, 10));
    g_blood_room = most;
    // A section ends at the next TEX0 - and where another emitter's batches go on under the same texture register
    // unseen (his session 12-20 13:23, F12 5173: the green mist, TBP 2FC0, 28572 triangles, its texture set where no A+D
    // TEX0 shows, its drops kept as blood's): at a CNT of another colour (the blood's {0.835 0.237 0.392 0.436} in every
    // dump; the mist's after it {0.78 0.83 0.22 ..}, its clock 31.27 against the blood's 54.94 - dump 19800) or a
    // header block (a REF of 23 qwords out of the packet) at another address.
    g_blood_seen.clear();
    static std::vector<float> last, seen;               // the blood clocks of the last picture, of this one
    seen.clear();
    float step = 0.0f;
    bool blood = false;
    float now = -1.0f;                                  // the section's clock (its first CNT 2)
    u64 colour[2] = {0, 0};                             // its colour qword
    u32 header = 0;                                     // its header block
    u32 pending[64][2];                                 // blocks before its first CNT
    u32 n = 0;
    for (u32 q = from; q + 16 <= to; q += 16) {
        const u64 hi = generated::ReadU64(q + 8);
        if (hi == 6u || hi == 7u) {                     // TEX0_1 / TEX0_2 (A+D): a new section
            // (blood_tbp=hex: another texture's particles, a check on routes without blood on the floor)
            static const u64 want = (kBloodTex0 & ~0x3FFFull) |
                                    std::strtoull(ps2host::Setting("blood_tbp", "18F0").c_str(), nullptr, 16);
            blood = (generated::ReadU64(q) & kTex0Bits) == want;
            if (blood) ++g_blood.sections;
            now = -1.0f;
            colour[0] = colour[1] = 0;
            header = 0;
            n = 0;
            continue;
        }
        if (!blood) continue;
        const u32 w0 = u32(generated::ReadU32(q)), w1 = u32(generated::ReadU32(q + 4));
        if ((w0 & 0xFFFF0000u) == 0x30000000u) {        // REF: qwords, then the address
            const u32 qwords = w0 & 0xFFFFu;
            if (qwords % 3 != 0) {                      // a header block, or a jump back into the packet
                if (w1 >= from && w1 < to) continue;
                if (header != 0 && w1 != header) {
                    blood = false;                      // another emitter's
                    ++g_blood.ended;
                    continue;
                }
                header = w1;
                continue;
            }
            if (now > 0.0f) KeepBloodBlock(w1, qwords, now, step, age);
            else if (n < 64) pending[n][0] = w1, pending[n][1] = qwords, ++n;
        } else if (w0 == 0x10000002u && q + 48 <= to) { // CNT 2: {colour} {.., .., step, now}
            const u64 c0 = generated::ReadU64(q + 16), c1 = generated::ReadU64(q + 24);
            const float game_step = AsFloat(u32(generated::ReadU32(q + 40)));
            const float t = AsFloat(u32(generated::ReadU32(q + 44)));
            if (now > 0.0f && (c0 != colour[0] || c1 != colour[1])) {
                blood = false;                          // another emitter's batch
                ++g_blood.ended;
                continue;
            }
            if (now <= 0.0f && game_step > 0.005f && game_step < 0.05f && t > 0.0f) {
                now = t;
                colour[0] = c0;
                colour[1] = c1;
                // The clock's step since the last picture: each emitter has its own clock (the game's emitter
                // +0x168, F_0015C068), so the nearest of the last picture's clocks below this one (none when it
                // stood still - a paused game, a picture drawn twice - or jumped: a new emitter, a load). One clock
                // for all, 13:49: a new emitter's (a new hit's) fresh blood was not held and went first.
                step = 0.0f;
                for (const float p : last)
                    if (now > p && now - p < 0.25f && (step == 0.0f || now - p < step)) step = now - p;
                if (seen.size() < 64) seen.push_back(now);
                for (u32 b = 0; b < n; ++b) KeepBloodBlock(pending[b][0], pending[b][1], now, step, age);
                n = 0;
            }
            q += 32;
        }
    }
    last.swap(seen);
    static const bool log = ps2host::SettingOn("log_blood");
    static u32 calls = 0;
    if (log && ++calls % 600 == 0) {
        std::fprintf(stderr, "[blood] 600 pictures: blood sections %u, blocks kept %u (drops moved %u), not kept: size %u, "
                     "clock %u, past blood_max %u; sections ended by another emitter %u\n", g_blood.sections,
                     g_blood.kept, g_blood.moved, g_blood.size, g_blood.time, g_blood.full, g_blood.ended);
        g_blood = BloodCount{};
    }
}

// The wait for the picture's end (GoW II's PictureEndWait, there 0x18ABC8; GoW 1 0x183968, the same 15 instructions):
// `while (*(u32*)0x29D410 == 1) for (n = 20000; n; --n);` asleep until the next interrupt (frame_end_sleep=0: spin).
void PictureEndWait(lifted::Context& c) { pacing::PictureEndWait(c, 0x0029D410u, 0x4E20u, F_00183968); }

// The frame end 0x17A378 (GoW II's FrameEnd, there 0x186C00 - the same body): three calls, the Timer0 frame clock
// (last 0x2C9988, high 0x3056A8, stamp 0x29D2A8, base 0x3370CC), the wait for the picture's end, then
// 0x17A2A8([0x29D294]) and 0x17A1B8. GoW 1 passes a stored word where GoW II computed 50 / fps (no rate site here).
// The wait asleep (GoW II: real-time EE 100 % -> ~60 %); frame_end_sleep=0: the game's own spin.
void FrameEnd(lifted::Context& c) {
    KeepBlood();                // BLOOD STAYS: the picture's packet is built
    static const bool sleep = pacing::SleepOn();
    if (!sleep) {
        F_0017A378(c);
        return;
    }
    F_001838C8(c);
    F_0013FE58(c);
    F_00220890(c);
    pacing::AdvanceFrameClock({0x002C9988u, 0x003056A8u, 0x0029D2A8u, 0x003370CCu});
    pacing::WaitWhileOne(0x0029D410u);
    // 120 FPS without the cutscenes (the maintainer's word 12-19: cutscenes kept apart from 120 Hz): in an in-engine
    // cutscene a picture every 2 blanks, 60 a second as at FRAME RATE 60 - asleep here until 2 guest blanks have gone
    // since the last frame end (the game's own wait ends on the next blank, so one sleep alone is no extra blank).
    // The game steps its logic by the blanks gone (the timing core's measured step), so the scene's speed stays right;
    // movies keep their own 25 fps (MovieCadence: 4 or 5 blanks at 119.88). cutscenes_120=1: the scenes at 120 too.
    static const bool scenes_120 = ps2host::SettingOn("cutscenes_120");
    static unsigned long long last_end_blank = 0;
    if (ps2host::logic_rate::Hz() == 120 && !scenes_120 && gow1::EngineScene()) {
        for (int i = 0; i < 4 && ps2host::GuestFrame() < last_end_blank + 2; ++i) ps2host::SleepUntilNextFrame();
    }
    last_end_blank = ps2host::GuestFrame();
    static const bool scene_log = std::getenv("PS2HOST_SCENE60_LOG") != nullptr;   // the frame ends against the blanks
    if (scene_log) {
        static unsigned n = 0;
        if (++n % 120 == 0) std::fprintf(stderr, "[scene60] frame ends %u, blank %llu\n", n, last_end_blank);
    }
    c.r[4] = static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(generated::ReadU32(0x0029D294u))));
    F_0017A2A8(c);
    F_0017A1B8(c);
}

float WordFloat(u32 v) {
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}
u32 FloatWord(float f) {
    u32 v;
    std::memcpy(&v, &f, 4);
    return v;
}

// 120 FPS (his order 12-20: "integriert danach 120 fps"; GoW II's LiftStepCapAt120). The timing core's measured mode
// (0x29D29C set, 0x29D2A0 clear) takes Timer0's ticks since the last picture (stored at 0x29D2B0), divides them by
// the ticks per hundredth of a blank (96.1, or in PAL mode 0x3331F8 == 3 the logic-rate site 28/29), clamps that to
// 100..400 (1 to 4 blanks) and divides by the frames per second (site 3): one step = 1/fps .. 4/fps seconds. At 60
// the cap is 1/15 s; at 120 it would be 1/30 s, and a picture slower than 30 a second would run the game slower than
// real time. At 120 the cap is 8 blanks instead, the same 1/15 s as at 60: the step is recomputed here when the
// original hit its cap (below it the original's step, bit for bit). Then 0x29D28C = step, 0x29D298 = step x 0x29D284
// x 0x29D288 (the original's last lines).
void LiftStepCapAt120(bool measured) {
    if (!measured || ps2host::logic_rate::Hz() != 120) return;
    const std::int32_t delta = std::int32_t(generated::ReadU32(0x0029D2B0u));
    if (delta < 0) return;
    const bool pal = std::int32_t(generated::ReadU32(0x003331F8u)) == 3;
    const float per_hundredth =
        pal ? WordFloat(u32(lifted::Immediate(28, 0x42E60000ull) | lifted::Immediate(29, 0x6666ull))) : WordFloat(0x42C03333u);
    const float hundredths = float(delta) / per_hundredth;
    if (!(hundredths > 400.0f)) return;
    const float min_blanks = float(std::int32_t(generated::ReadU32(0x0029D294u)));
    const float blanks = std::max(std::min(hundredths, 800.0f) / 100.0f, min_blanks);
    const float step = blanks / WordFloat(u32(lifted::Immediate(3, 0x42480000ull)));
    generated::Write32(0x0029D28Cu, FloatWord(step));
    generated::Write32(0x0029D298u, FloatWord(step * WordFloat(u32(generated::ReadU32(0x0029D284u))) *
                                                WordFloat(u32(generated::ReadU32(0x0029D288u)))));
    ps2host::Note("step cap 120", "timing: a picture over 4 blanks at 120 FPS - step up to 8 blanks (1/15 s)");
}

// The timing core 0x17D868 (once a picture; GoW II's 0x189ED8): it stores the picture's step in seconds at 0x29D28C.
// The original, then the game-time check (game_time.h; log_game_time=1: [gametime] lines, 1.000 = the right speed).
void TimingCore(lifted::Context& c) {
    const bool measured = generated::ReadU32(0x0029D29Cu) != 0 && generated::ReadU32(0x0029D2A0u) == 0;
    F_0017D868(c);
    LiftStepCapAt120(measured);
    ps2host::game_time::Picture({0x0029D28Cu, 0});
    gow1::OptionsPageFrame(c);     // M4: our menus, the widescreen and sound mode given back (options_page.cpp)
    gow1::UpdateTitleVeto();       // the title's black cards beside the 4:3 view, dropped under HOR+ (camera_wide.cpp)
    gow1::MashIconFrame();         // the mash prompt our own icon (ui_centre.cpp)
}

}  // namespace

namespace gow1 {
// A movie plays: its vertical-blank handler ran within the last 0.2 s of guest time (the movies are 4:3 PSS).
bool MoviePlaying() {
    const unsigned long long last = g_movie.LastBlankNs();
    return last != 0 && ps2host::LastVblankNs() - last < 200000000ull;
}
}  // namespace gow1

namespace {
// The symbols under a menu (his session 12-20 ~19:20: a papyrus' X / O shown with our icons in the pause and the
// Start / Select screens over it - the game keeps drawing the papyrus beneath, our icons are drawn over everything).
// The veto sees every colour match's rectangle: in play they are noted (the last ~half second's); when a menu opens
// those are frozen, and a match on one of them stays the game's look while the menu is up. The menu's own legend
// glyphs sit elsewhere and keep their icons.
struct SymbolRect {
    float x0, y0, x1, y1;
    unsigned long long frame;
};
std::mutex g_under_lock;
std::vector<SymbolRect> g_play_rects;       // in play: the recent matches (under g_under_lock)
std::vector<SymbolRect> g_under_rects;      // a menu up: play's matches when it opened
bool g_menu_over = false;                   // (under g_under_lock)

bool SymbolUnderMenu(float lx, float ly, float hx, float hy) {
    // A Circle the game hides by squeezing it flat (his session 12-20 ~21:56, the Hydra fight, F12 5435 / 5724 / 5938 /
    // 6993: "das b icon erscheint beim bosskampf an zeit stellen"): its AA1 strips (CC4B00, 192 of them) all at x 0,
    // no width - nothing on screen at the PS2, but taken as a symbol our B came above the boss bar's left end. Also a
    // glyph shrunk to a point (run 12-20 21:49: "gs 280.9,307.9-280.9,307.9 ... w 0 h 0"). Not a symbol.
    if (hx - lx < 0.5f && (lx <= 0.5f || hy - ly < 0.5f)) return true;
    std::lock_guard<std::mutex> hold(g_under_lock);
    const unsigned long long now = ps2host::GuestFrame();
    if (!g_menu_over) {
        g_play_rects.erase(std::remove_if(g_play_rects.begin(), g_play_rects.end(),
                                          [&](const SymbolRect& r) { return r.frame + 30 < now; }),
                           g_play_rects.end());
        if (g_play_rects.size() < 512) g_play_rects.push_back({lx, ly, hx, hy, now});
        return false;
    }
    for (const SymbolRect& r : g_under_rects)
        if (lx <= r.x1 + 2 && hx >= r.x0 - 2 && ly <= r.y1 + 2 && hy >= r.y0 - 2) return true;
    return false;
}
}  // namespace

namespace gow1 {
void SetMenuOverPlay(bool on) {
    std::lock_guard<std::mutex> hold(g_under_lock);
    if (on && !g_menu_over) g_under_rects = g_play_rects;
    if (!on && g_menu_over) {
        g_under_rects.clear();
        g_play_rects.clear();
    }
    g_menu_over = on;
}
}  // namespace gow1

namespace {
// THE PROMPT ICONS (the maintainer's word 12-20: as in GoW II, every PS2 symbol replaced by the symbols of
// the controller, mouse or keyboard in use; option-p's prompts, split 12-20: the engine's code, GoW I's rules here).
// GoW I's button symbols are GoW II's kind (pause legend 32:9, run ic329 12-20, trace frame 4841): untextured AA1
// shapes (PRIM C4) in fixed colours - X 9999FF, Triangle 009955 on every legend of his F12 12-20 (load 4466,
// difficulty 4850, costume 5124, pause 14593..17008) - over a TEXTURED disc of vertex colour 535353 (tbp 2660 64x64
// T4HH) on a darker textured shadow disc 101010 (tbp 26A0), a near-black 101010 AA1 edge round the glyph. Circle and
// Square not seen on a GoW I screen yet: GoW II's colours (the same studio's shapes) until measured.
// (Swapped, the game's own glyph is not drawn: its AA1 edge points at whole GS pixels made it blocky at wide aspects
//  - the maintainer's look 12-20: triangle and X a little blocky; a renderer item in the toolkit.)
// His icon session 12-20 18:01-18:10 (BUTTON ICONS XBOX, his F12 9383..38975): the papyrus scrolls' inline symbols
// are GoW II's scroll colours - Square CC3C28 ("Leichter Angriff", F12 29217), Circle CC6400 ("Mit O Minispiel
// starten", F12 38602) - on the same 535353 disc; they were left as the PS shapes.
// The lettered plates (F12 33738 the HUD's grab sign "R1", 34413 the chest scroll's inline "R1"): GoW II's plates -
// an untextured plate 161616 (alpha 6D on the HUD, 80 inline), a rim (tbp 2BD8 64x8 T8H, vertex colour 535353) and
// letters 808080 with a shadow 080808 from the game's font atlas (tbp 2184 256x256 T8H, the same in both captures).
// The cells read from the captures' GS memory (gsmem.bin, CLUT 3D00): R 1,57 27x24 (as both plates draw it), the
// smaller R 74,176 21x19, L 212,176 20x19, 1 150,196 12x19 (as drawn), 2 114,196 16x19. With GOW II CONTROLS the
// game's R2 texts read R1 (SwapShoulderLabels) - so the icon follows the line: R1's with it, R2's without.
// The QTE glyphs over an enemy are big (F12 38975, the Hydra's Triangle: 12 untextured 009955 triangles over
// 240..271 x 119..170, single ones up to 42 tall - over the usual 40 gate, only the small ones swapped, a green
// half-chevron left): the four Greek colours get a gate of 64 (toolkit 9089cdf3 SymbolColour::max_size).
// The minigame's Circle sign over an enemy's head (F12 38602) is ONLY a ring - 48 tiny untextured flat triangles of
// C9530B (GoW II's ring colour), depth tested (TEST 50000), no disc under it: taken as a Circle symbol under its depth
// test (SymbolColour::world), the ring dropped and the icon over its box (his wish 12-20: "kreissymbol entfernen und
// an selbe stelle das symbol aus dem icon set setzen").
void InitPrompts() {
    std::vector<ps2host::prompts::SymbolColour> colours{
        {0x9999FF, 14}, {0x7A7ACC, 14}, {0x009955, 12}, {0x007A44, 12}, {0xCC4B00, 13}, {0xAE4200, 13},
        {0xFF6699, 15}, {0xD53980, 15}, {0xCC6400, 13}, {0xCC3C28, 15},
        // the treasure menu's inline Cross ("X druecken zum Abspielen", his F12 12-20 18:41, frame 1354)
        {0x6372E5, 14}};
    for (auto& c : colours)
        if (c.rgb == 0x9999FF || c.rgb == 0x009955 || c.rgb == 0xCC4B00 || c.rgb == 0xFF6699) c.max_size = 64.0f;
    ps2host::prompts::SymbolColour ring{0xC9530B, 13};
    ring.world = true;
    // Spinning Circles (the mash disc, its glyph CC4B00 / AE4200 flattened with the disc's turn; the minigame ring):
    // the icon in the glyph's own width and height, glued on instead of a flat square in front (his word 12-20:
    // "auf die 3d scheibe die rotiert drauf kleben"; toolkit 5eab86bf).
    ring.stretch = true;
    ring.on_cell_drop = true;       // on the cabin's spinning disc: its icon is in the disc's texture (MapCell below)
    // The Circle glyph on the mash disc: dropped with no icon - the icon is in the disc's texture (MapCell below);
    // the same colour elsewhere (the QTE Circle over an enemy, F12 5117) still replaced.
    for (auto& c : colours)
        if (c.rgb == 0xCC4B00 || c.rgb == 0xAE4200) {
            c.stretch = true;
            c.on_cell_drop = std::getenv("P2_CIRCLE_CELL_DROP") != nullptr;   // (dev: P's drop-log replay 12-20)
        }
    // (on_cell_drop off for them again: with the mash cell gone it dropped the mash glyph on the disc - same T8 64x64
    // kind as the cabin's cell texture - and no icon came (his F12 12-20 20:24, 9931 / 9985). Only the cabin ring has it.)
    colours.push_back(ring);
    ps2host::prompts::SetSymbolColours(colours, 1.15f);
    // (The mash disc's texture, 13dc6375f8480e12-f8429a581f9c73c0-00001993, is the QTE discs' too - one texture
    // for all four buttons - and the mash disc spins in its plane, so a painted letter came out "schief" (his F12
    // 12-20 20:13). His word 12-20 ~20:20, "ja" to P's simpler way: no paint there - the game's disc kept, our icon
    // over it, sized by the disc with a thin dark rim (SymbolBase keep, below), upright.)
    // The spinning disc in the world (the captain's cabin minigame, his F12 12-20 20:00, 6730 / 6561 - "die drehende
    // scheibe"): tbp 39D0 T8 64x64, the same stone disc kind (named by a replay with P2_TEX_NAMES), its Circle the
    // world ring C9530B (dropped on it below). Lit by the world's vertices, 434343 .. 5E5E5E: gain 1.6. The whole
    // texture as the cell: the game's ring is ~80 % of the disc, the icon's drawn part 75 % of its picture (replay
    // of 6730 with 8..56: the button a size smaller than the ring was).
    // Upright (his "ja" ~21:35; F12 21:17, frame 8643: the mast's disc spun our letter upside down): the bridge turns
    // the disc's UVs back each picture (toolkit MapCell upright). Undone ~21:55, back on his word ~22:10 ("dann hängt
    // es nicht mit dem automatischen drehen zusammen, dann kann es wieder integriert werden" - the ugly disc after an
    // icon switch was the texture pack's disc replacing the painted one, fixed in the toolkit).
    ps2host::prompts::MapCell("c49a399a1fd73508-15fd5cf098a9b596-00001993", 0, 0, 64, 64, 13, true, 1.6f, true);
    // The same disc on the Hydra's ship (his F12 12-20 21:05, frames 25230..25375: "es gibt wohl mehrere drehende
    // kreis icons"): uploaded as T8H at tbp 1410 (CLUT 3D90) - another texture class, the same palette and look; lit
    // the same (434343 .. 5E5E5E), its ring C9530B dropped on it as on the cabin's.
    ps2host::prompts::MapCell("50ca33f66296e5e4-15fd5cf098a9b596-0000199b", 0, 0, 64, 64, 13, true, 1.6f, true);
    // GoW I draws its picture in 448 lines and stretches it to DISPLAY's 512 at the end (the 32 px strips' copy,
    // v 0..448 onto y 0..512, every capture's first draws): the symbols' lines are the 448's. The toolkit's automatic
    // height sees the 512 buffer shown (his session 12-20 18:38: still "zu hoch", the log's "shown 512x512").
    ps2host::prompts::SetShownHeight(448);
    ps2host::prompts::SetSymbolVeto(&SymbolUnderMenu);
    // Dev (P2 12-20): P2_TEX_NAMES=1 - a no-op cell on the T8 64x64 class turns the texture naming on, so
    // PS2HOST_TINT_LOG names the discs' textures with their TBP (a pack name for MapCell).
    if (std::getenv("P2_TEX_NAMES")) {
        ps2host::prompts::MapCell("0000000000000000-0000000000000000-00001993", 0, 0, 1, 1, 13, true);
        ps2host::prompts::MapCell("0000000000000000-0000000000000000-0000199B", 0, 0, 1, 1, 13, true);   // (T8H 64x64)
    }
    // + the QTE disc (vertex 262626) and the mash disc's face (404040; its shadow 202020 not: it would pull the place
    // down): they size and centre the place but stay drawn (keep) - the icon at 1.15 x 75 % (the steam icons' drawn
    // part) ~ 0.86 of the disc, a thin dark rim round it (his QTE B 12-20 20:13: "die vorlage für die anderen drei").
    // (The QTE disc: tbp 3A10 / 3AE0 / 39F0 - where the game uploads it - 26262640, 234.4..277.6 x 104.5..194.1
    // under the Triangle's 240.7..271.3 x 119.5..169.8 in his originals 12-20 20:01, F12 8505 / 9642: 43 x 90 GS px,
    // so 100; the mash face ~55 x 69, so 80.)
    std::vector<ps2host::prompts::SymbolBase> bases{
        {0x535353, true}, {0x101010, true}, {0x262626, true, 100.0f}};
    bases[2].keep = true;
    // The icon's size to the QTE disc (toolkit d7e4c570): 1.15 left it covered (his F12 20:22, "beide symbole sind zu
    // groß"); 0.9 - his "qte icons sind nun alle korrekt" (12-20 ~20:35). (The mash disc 404040 no base any more: the
    // whole mash prompt is our own - ui_centre.cpp MashRule / MashIconFrame, his "ja bau a" ~20:50.)
    bases[2].scale = 0.9f;
    ps2host::prompts::SetSymbolBases(bases);
    const ps2host::prompts::PlateTexture atlas{0x2184, 0x1B, 256, 256};
    ps2host::prompts::PlateRule r;
    r.plate_rgb = 0x161616;
    r.rims = {{0x2BD8, 0x1B, 64, 8}};
    r.letter_rgb = 0x808080;
    r.shadow_rgb = 0x080808;
    r.letters = {{atlas, 1, 57, 27, 24, 'R'},   {atlas, 74, 176, 21, 19, 'R'}, {atlas, 212, 176, 20, 19, 'L'},
                 {atlas, 150, 196, 12, 19, '1'}, {atlas, 114, 196, 16, 19, '2'}};
    r.labels = {{"L1", 10}, {"R1", 11}, {"L2", 8}, {"R2", 9}};
    r.scale = 1.0f;
    ps2host::prompts::SetPlateRules({r});
}
const bool g_prompt_rules_registered = (ps2host::prompts::RegisterRules(&InitPrompts), true);

// The game's saves on a card (port rule R32, GoW II's CountGameSaves): the folder BESCES-53133GodOfWar holds five
// save files made in advance (data0..data4.bin, one more than the slots, as GoW II's eleven for ten) and an index file
// of the folder's name, 68 bytes: four entries of 16 bytes - a used one {slot 0..4, 0xCAFEBAD1, ...} (the load code
// 0x22E7F0 checks slot < 5 and that word), a free one 0xFFFFFFFF - and a word. The game's limit is these four.
int CountGameSaves(const std::string& card) {
    const std::string index = card + "/BESCES-53133GodOfWar/BESCES-53133GodOfWar";
    std::FILE* f = std::fopen(index.c_str(), "rb");
    if (!f) return 0;
    u8 bytes[64] = {};
    const std::size_t got = std::fread(bytes, 1, sizeof bytes, f);
    std::fclose(f);
    int used = 0;
    for (std::size_t at = 0; at + 8 <= got; at += 16) {
        u32 magic = 0;
        std::memcpy(&magic, bytes + at + 4, 4);
        if (magic == 0xCAFEBAD1u) ++used;
    }
    return used;
}
// USE GOW II CONTROLS (GAME ENHANCEMENTS' first line, gow2_controls; the maintainer 12-20): God of War II's context
// button. His spec: "r1 ist kontext basiert ... wenn ein kontext fenster vorhanden wird r1 angezeigt und genutzt, wenn
// dieses nicht vorhanden wird die normale funktion genutzt. blade of artemis wandert zu r2 anstatt r1+l1"; doors
// "erst r1 drücken um zu greifen und danach kreis mashen"; a door is grabbed with a short press, crates and other
// things held ("beim greifen von kisten ... muss ich es festhalten").
// The context window is the game's own: its HUD object (*0x29D974) +0x156C = the prompt it shows (the names at
// 0x29D9C0: 11 R2ButtonPress, 14 R2ButtonStatic, 10 XButtonPress ..., -1 none; F_001BA278 shows the top of the
// 8-slot stack at 0x339088, F_0021E830) - his session's dumps 12-20: 14 at the ship's door and crates, 11 in a mash.
// Once a picture through the toolkit's pad filter (ps2host::SetPadFilter, P 745a0dc0): bits are DS2 inputs held.
// - R2: Blade of Artemis - L1 + R1 (never the game's R2).
// - R1 pressed while an R2 prompt shows: the game's R2 until R1 is let go (a crate held past the prompt's end).
// - Circle while the press prompt (11) shows: the game's R2, press for press (the mash; R1's hold gives way to it).
// - Else R1 as it is.
// The prompts (the HUD object *0x29D974 +0x156C shows one; names at 0x29D9C0: 2 CircleButtonGreek, 10 "XButtonPress" =
// the Circle mash - Poseidon's Rage, mashed with Circle, log 12-20 15:45 -, 11 R2ButtonPress = the R2 mash, 14
// R2ButtonStatic = the grab). What the game asks for (F_001BA278, its one setter) is shown as:
// - the R2 mash with GOW II CONTROLS: the game's own Circle mash, 10 (his word 15:31: "dieses ist spielintern und du
//   könntest es nutzen" - at the mash's place);
// - CIRCLE MASH ON: the doors' mash as the plain QTE Circle 2 over Kratos (his word 15:43 / 15:59), Poseidon's Rage
//   its own 10; AUTO: none for both.
// The controls go by what was asked (ShownPrompt).
int MashSetting() {
    const std::string v = ps2host::Setting("one_press_mash", "off");
    return v == "auto" ? 2 : v == "on" ? 1 : 0;
}
int QteSetting() {
    const std::string v = ps2host::Setting("auto_qte", "off");
    return v == "auto" ? 2 : v == "on" ? 1 : 0;
}
// The Hydra mast's mash (his session 12-20 17:27..17:3x, log: a script asks prompt 10 at 0x19CE0C and takes it away at
// 0x19CDC8): first a flash of 25 pictures, then nothing until the player presses Circle, then 10 again for the mash
// itself. His word (17:4x): the player starts it with the big Circle over the Hydra (the game's minigame circle, not a
// HUD prompt); flash, gap and mash are one mash for CIRCLE MASH - AUTO presses through all three (hidden), ON from
// one press on. 0 none, 1 the flash, 2 after it (2 s at most), 3 the mash. Set in PromptStack.
int g_hydra = 0;
u64 g_hydra_until = 0;
bool HydraMashing() {
    return g_hydra == 1 || g_hydra == 3 || (g_hydra == 2 && ps2host::GuestFrame() <= g_hydra_until);
}
int PromptFor(int want) {
    if (want >= 0 && want <= 3 && QteSetting() == 2) return -1;   // AUTO QTE: the buttons' prompts out (his 15:55)
    // (and the stick's: 4..9 the turns, 12 / 13 the wiggles - his word 17:0x, AUTO QTE for the sticks too)
    if (((want >= 4 && want <= 9) || want == 12 || want == 13) && QteSetting() == 2) return -1;
    const bool circle = want == 10 || (want == 11 && ps2host::SettingOn("gow2_controls", false));
    if (want != 10 && want != 11) return want;
    const int mode = MashSetting();
    if (mode == 2) return -1;
    if (!circle || want == 10) return want;  // Poseidon's Rage keeps its own Circle (ON: one press - his word 15:59);
                                             // the R2 mash without GOW II CONTROLS its R2 box
    return mode == 1 ? 2 : 10;               // the doors: ON the QTE Circle over Kratos, OFF the Circle mash
}
int g_prompt_wanted = -1;
void ShowPrompt(lifted::Context& c) {
    const int want = int(s32(u32(c.r[5])));
    g_prompt_wanted = want;
    c.r[5] = u64(s64(PromptFor(want)));
    F_001BA278(c);
}
int ShownPrompt() {
    const u32 hud = u32(generated::ReadU32(0x0029D974u));
    if (hud < 0x00100000u || hud >= 0x02000000u) return -1;
    const int shown = int(s32(generated::ReadU32(hud + 0x156Cu)));
    if (g_prompt_wanted >= 0 && (shown == g_prompt_wanted || shown == PromptFor(g_prompt_wanted)))
        return g_prompt_wanted;
    return shown;
}
bool InReach();   // (below: a thing to grab in Kratos' reach, prompt or not)
u16 Gow2Controls(u16 held) {
    constexpr u16 kR2 = 1u << 9, kL1 = 1u << 10, kR1 = 1u << 11, kCircle = 1u << 13;
    static bool r1_was = false, r1_context = false, mashing = false;
    if (!ps2host::SettingOn("gow2_controls", false)) {
        r1_was = r1_context = mashing = false;
        return held;
    }
    const int shown = ShownPrompt();
    const bool r1 = (held & kR1) != 0;
    // The press prompt (11) is mashed with Circle only (his session 14:59: "ich kann aber immer noch mit kreis und r1
    // das mashing betätigen"): R1 there counts once - the first press of a prompt not come from a grab (a chest's
    // "press" as in God of War II's R1); after a grab (14 before it, the door) or a first press, R1 does nothing.
    static int shown_was = -1;
    static bool press_used = false, r1_idle = false;
    if (shown == 11 && shown_was != 11) press_used = shown_was == 14;
    shown_was = shown;
    if (r1 && !r1_was) {
        // (a thing in reach with no prompt too: Pandora's bridge, his word 12-20 16:4x)
        if (shown == 14 || (shown == 11 && !press_used) || (shown < 0 && InReach())) {
            r1_context = true;                          // pressed in a context: the game's R2 while held
            if (shown == 11) press_used = true;
        } else if (shown == 11) {
            r1_idle = true;                             // in a mash: nothing while held
        }
    }
    if (!r1) r1_context = r1_idle = false;
    r1_was = r1;
    if (shown == 11 && (held & kCircle)) press_used = true;
    if (shown != 11) mashing = false;
    if (shown == 11 && (held & kCircle)) mashing = true;
    u16 out = u16(held & ~(kR1 | kR2));
    // R1 as it is - but not with L1 held: L1 + R1 is the Blade's, now R2's alone (his session 14:30: "durch drücken
    // von l1+r1 kann ich das artemis schwert weiterhin beschwören"); R1 let go as L1 comes, whichever was first.
    // Once L1 came while R1 was held, R1 stays let go until the player lets it go (his session 14:38: R1 held and L1
    // pressed often - R1 back after each L1 read as a press with L1 still down: the Blade).
    static bool r1_muted = false;
    if (!r1) r1_muted = false;
    else if (held & kL1) r1_muted = true;
    if (r1) out |= (r1_context ? (mashing ? 0 : kR2) : ((r1_muted || r1_idle) ? 0 : kR1));
    // R2: the Blade of Artemis only (his word 14:25: drawn or put away; without it R2 does nothing, never a block) -
    // L1 + R1 for a moment from its press, and only when the Blade is the player's: the owned bits (u16 0x304DC2, the
    // game state block 0x304D40 +0x82; bit 0x40 = id 7, the Blade - 0x1D7500 hands bits 0x4..0x40 to the HUD as
    // Poseidon / Medusa / Zeus / Army / Blade). (L1 + R1 as long as R2 was held: L1 blocked, his session 14:20.)
    // L1 a picture ahead of R1, then both, then a pause before the next (his session 14:28: with the D-pad and R2
    // pressed fast "kann ich noch die ursprüngliche funktion von r1 hervorrufen" - R1 seen without L1: the magic).
    // The physical R1 / L1 meanwhile: theirs only once the Blade's are let go (never an R1 edge inside the pair).
    constexpr int kBladeLead = 1, kBladeBoth = 6, kBladeRest = 12;
    static bool r2_was = false;
    static int blade = 0;                               // pictures of the pair left, its rest counted with it
    const bool r2 = (held & kR2) != 0;
    const bool owned = (generated::ReadU16(0x00304DC2u) & 0x40u) != 0;
    if (r2 && !r2_was && owned && blade == 0) blade = kBladeLead + kBladeBoth + kBladeRest;
    r2_was = r2;
    if (blade > 0) {
        const int at = kBladeLead + kBladeBoth + kBladeRest - blade;   // 0 = the first picture
        if (at < kBladeLead + kBladeBoth) {
            out = u16(out & ~(kL1 | kR1));
            out |= at < kBladeLead ? kL1 : u16(kL1 | kR1);
        } else {
            out = u16(out & ~kR1);                      // the rest: no R1 edge of the player's right after
        }
        --blade;
    }
    if (shown == 11 && (held & kCircle)) out = u16((out & ~kCircle) | kR2);
    return out;
}

// CIRCLE MASH (God of War II's line, his word 12-20 15:40; options_page.cpp): the mash prompts - 11 R2ButtonPress (the
// doors; Circle with GOW II CONTROLS) and 10 (Circle) - OFF as the game asks, ON one real press of the asked button
// and then a new press every other picture until the prompt goes, AUTO the same without one. The game's own meter,
// animation and sound decide; only its button comes, pressed and let go as by a quick hand.
u16 CircleMash(u16 out) {
    constexpr u16 kR2 = 1u << 9, kCircle = 1u << 13;
    const int mode = MashSetting();
    static int was = -1;
    static bool armed = false;
    static int tick = 0;
    static u16 out_was = 0;
    const int shown = ShownPrompt();
    // (10's button is Circle, not Cross as its name says: Poseidon's Rage, log 15:45 - held 2000 under it)
    // (the Hydra mast: its flash, the gap after it with no prompt and its mash - one mash, Circle; HydraMashing)
    const bool hydra = HydraMashing();
    const u16 button = shown == 10 || hydra ? kCircle : shown == 11 ? kR2 : 0;
    if (shown != was && !hydra) {
        armed = false;
        was = shown;
    }
    const bool pressed = button && (out & button) && !(out_was & button);
    out_was = out;
    if (!button || mode == 0) return out;
    if (pressed) armed = true;
    if (mode == 2 || armed) {
        // Two pictures pressed, two let go (his session 12-20 17:27, the Hydra's mast: its mash, asked by a script at
        // 0x19CE0C, did not take one picture on, one off - it looks every other picture and saw the button never move;
        // his own presses ~8 pictures apart. Poseidon's Rage, 0x194BA8, took both.)
        tick = (tick + 1) & 3;
        out = tick < 2 ? u16(out | button) : u16(out & ~button);
    }
    return out;
}

// log_controls=1: the prompts as they come and go and the buttons under them (AUTO QTE's groundwork, his word 12-20
// 15:47: "starte direkt mit einem logger für auto qte") - the picture, the prompt's name, the player's buttons and what
// the game got.
void LogPrompts(u16 held, u16 out) {
    static const bool log = ps2host::SettingOn("log_controls");
    if (!log) return;
    static const char* const kNames[] = {"XButtonGreek",  "TriangleButtonGreek", "CircleButtonGreek", "SquareButtonGreek",
                                         "Up180CW",       "Up180CCW",            "Down180CW",         "Down180CCW",
                                         "360CW",         "360CCW",              "XButtonPress",      "R2ButtonPress",
                                         "WiggleStick",   "WiggleBackForth",     "R2ButtonStatic"};
    static u16 logged_held = 0, logged_out = 0;
    static int logged_shown = -2;
    const int shown = ShownPrompt();
    // (every change of the buttons too, also with no prompt up - NO KICK CHARGE's groundwork, his word 16:12)
    if (shown == logged_shown && held == logged_held && out == logged_out) return;
    std::fprintf(stderr, "[prompt] f %llu prompt %d %s: held %04X -> game %04X\n",
                 (unsigned long long)ps2host::GuestFrame(), shown,
                 shown >= 0 && shown < 15 ? kNames[shown] : "-", held, out);
    logged_shown = shown;
    logged_held = held;
    logged_out = out;
}

// AUTO QTE (his word 12-20 15:55; options_page.cpp): the button prompts 0..3 (X, Triangle, Circle, Square - the fights'
// "Greek" ones; the boss' Triangles, log 15:50: a hit takes the prompt away 2 pictures after the press, a miss leaves it
// up to ~58 pictures) - OFF as the game asks, ON any face or shoulder button counts as the asked one, AUTO the asked one
// comes by itself (8 pictures in, for 2; again every 20 while the prompt stays) and the prompt is out (PromptFor).
u16 AutoQte(u16 out) {
    static const u16 kAsked[4] = {0x4000, 0x1000, 0x2000, 0x8000};   // Cross, Triangle, Circle, Square
    constexpr u16 kAny = 0xFF00;                                     // L2 R2 L1 R1 Triangle Circle Cross Square
    const int mode = QteSetting();
    const int shown = ShownPrompt();
    static int was = -1, frames = 0;
    if (shown != was) {
        was = shown;
        frames = 0;
    } else {
        ++frames;
    }
    if (mode == 0 || shown < 0 || shown > 3) return out;
    const u16 asked = kAsked[shown];
    if (mode == 1) return (out & kAny) ? u16((out & ~kAny) | asked) : out;
    const int phase = frames < 8 ? -1 : (frames - 8) % 20;
    out = u16(out & ~asked);
    if (phase >= 0 && phase < 2) out |= asked;
    return out;
}

// The QTE's hit sound (his word 12-20 16:02: with AUTO QTE on AUTO every input is right - its sound off). The button
// QTE's check 0x192CE0 (state 0x3070C0: +4 the asked button's bit; a new press of it) calls 0x192958 with the QTE data's
// sound name (*0x3070C0 +0x33) when it was hit, then takes the prompt away; 0x192EB8 the same for the other kind.
void QteHitSound(lifted::Context& c) {
    const bool off = QteSetting() == 2;
    static int told = 0;
    if (told < 6) {
        ++told;
        const u8* name = generated::RamPointer(u32(c.r[5]), 32);
        std::fprintf(stderr, "[qte] hit sound \"%.32s\"%s\n", name ? reinterpret_cast<const char*>(name) : "?",
                     off ? ": off (AUTO QTE)" : "");
    }
    if (!off) F_00192958(c);
}

// AUTO QTE for the stick QTEs (his word 12-20 17:0x). The QTE check 0x192CE0 (state 0x3070C0): +4 the kind - from 0xF0
// a stick's, its directions at 0x2FFEE8 + (kind - 0xF0) * 5 (up to five, 0xFF the end), +8 how far, +9 the direction
// seen last, +0xA the wrong ones, +0xB failed. Each picture it asks 0x192A50 for the stick's direction (0 centre, a
// deflection past 0.6: 1 / 3 along y, 2 / 4 along x): the last one again does nothing, the next one in the list moves
// on, any other counts as wrong. Here, for a stick's QTE: ON - any new deflection of the stick is the next one in the
// list, nothing else counts (no wrong ones); AUTO - the next one every 6 pictures by itself. log_controls: each change.
void StickQte(lifted::Context& c) {
    const u32 ra = u32(c.r[31]);
    F_00192A50(c);
    if (ra != 0x00192DF8u) return;
    const u32 st = 0x003070C0u;
    const u32 kind = u32(generated::ReadU16(st + 4));
    if (kind < 0xF0u || kind > 0xFFu) return;
    const int raw = int(u32(c.r[2]));
    const int pos = int(s8(generated::ReadU8(st + 8)));
    const int last = int(generated::ReadU8(st + 9));
    const u32 list = 0x002FFEE8u + (kind - 0xF0u) * 5u;
    const int want = pos >= 0 && pos < 5 ? int(generated::ReadU8(list + u32(pos))) : 0xFF;
    const int mode = QteSetting();
    static int raw_was = 0, wait = 0;
    int give = raw;
    if (mode == 1) {
        give = (raw != 0 && raw != raw_was && want != 0xFF) ? want : last;
    } else if (mode == 2) {
        if (wait > 0) {
            --wait;
            give = last;
        } else {
            give = want != 0xFF ? want : last;
            wait = 5;
        }
    }
    raw_was = raw;
    c.r[2] = u64(s64(give));
    static const bool log = ps2host::SettingOn("log_controls");
    static int l_pos = -9, l_raw = -9, l_give = -9;
    static u32 l_kind = 0;
    auto AsFloatBits = [](u64 bits) {
        const u32 b = u32(bits);
        float f;
        std::memcpy(&f, &b, 4);
        return f;
    };
    if (log && (kind != l_kind || pos != l_pos || raw != l_raw || give != l_give)) {
        std::fprintf(stderr, "[stick] f %llu kind %02X list %d %d %d %d %d pos %d last %d wrong %d: stick %d -> game %d "
                     "(x %.2f y %.2f)\n", (unsigned long long)ps2host::GuestFrame(), kind,
                     generated::ReadU8(list), generated::ReadU8(list + 1), generated::ReadU8(list + 2),
                     generated::ReadU8(list + 3), generated::ReadU8(list + 4), pos, last,
                     int(generated::ReadU8(st + 0xA)), raw, give,
                     double(AsFloatBits(generated::ReadU32(u32(c.r[4]) + 0x38u))),
                     double(AsFloatBits(generated::ReadU32(u32(c.r[4]) + 0x3Cu))));
        l_kind = kind;
        l_pos = pos;
        l_raw = raw;
        l_give = give;
    }
}

// log_controls=1: who asks the prompt stack for a prompt (P2 12-20: a chest's and a crate's grab both show 14 - the
// caller, its slot and object tell them apart?). Each new (caller, slot, prompt) once a second at most.
// The grab prompt's kind (his session 12-20 16:32, this log): 0x1DC320 asks for 14 at 0x1DC584 with s1 = the grabbed
// thing's kind bit - 8 a crate (its flags +0xF4 & 0x31800, [+0x260]+0x108 & 8), 4 a chest (+0xF4 & 0x400000,
// [+0x1C0]+0xB8 & 4; opened 16:3x), 2 the 0x200000 kind, 1 an earlier path. ONE PRESS CHESTS holds only for 4.
int g_grab_kind = 0;

// What is in Kratos' reach (his word 12-20 16:4x: at Pandora's bridge things are pushed with no prompt, so GOW II
// CONTROLS' R1 - the game's R2 only in a prompt - could not take them): 0x1DC320 asks 0x1C3E40 (at 0x1DC468) for the
// thing to grab each picture and shows 14 only for the kinds above. Its answer kept here, with the picture.
u32 g_reach = 0;
u64 g_reach_frame = 0;
void ReachLookup(lifted::Context& c) {
    const u32 ra = u32(c.r[31]);
    F_001C3E40(c);
    if (ra == 0x001DC46Cu) {
        const u32 got = u32(c.r[2]);
        static const bool log = ps2host::SettingOn("log_controls");
        if (log && got != g_reach)
            std::fprintf(stderr, "[reach] f %llu %08X\n", (unsigned long long)ps2host::GuestFrame(), got);
        g_reach = got;
        g_reach_frame = ps2host::GuestFrame();
    }
}
bool InReach() { return g_reach != 0 && ps2host::GuestFrame() <= g_reach_frame + 2; }
// The thing in reach a chest (his session 12-20 17:5x: a chest with no prompt - R1 took it, one press did not hold):
// 0x1DC320's own test for the chest's kind, its class flags [[thing]+0]+0xF4 & 0x400000.
bool ReachIsChest() {
    if (!InReach() || g_reach < 0x00100000u || g_reach >= 0x02000000u) return false;
    const u32 cls = u32(generated::ReadU32(g_reach));
    if (cls < 0x00100000u || cls >= 0x02000000u) return false;
    return (u32(generated::ReadU32(cls + 0xF4u)) & 0x400000u) != 0;
}

void PromptStack(lifted::Context& c) {
    if (u32(c.r[31]) == 0x001DC584u && s32(c.r[5]) == 14) g_grab_kind = int(u32(c.r[17]));
    if (u32(c.r[31]) == 0x0019CE0Cu && s32(c.r[5]) == 10)
        g_hydra = g_hydra == 2 && HydraMashing() ? 3 : 1;
    if (u32(c.r[31]) == 0x0019CDC8u && s32(c.r[5]) == -1) {
        if (g_hydra == 1) {
            g_hydra = 2;
            g_hydra_until = ps2host::GuestFrame() + 120;
        } else {
            g_hydra = 0;
        }
    }
    static const bool log = ps2host::SettingOn("log_controls");
    if (log) {
        const u32 ra = u32(c.r[31]);
        const int slot = int(s32(c.r[4])), idx = int(s32(c.r[5]));
        static u32 last_ra = 0;
        static int last_slot = -9, last_idx = -9;
        static u64 last_frame = 0;
        const u64 f = ps2host::GuestFrame();
        if (ra != last_ra || slot != last_slot || idx != last_idx || f > last_frame + 60) {
            std::fprintf(stderr, "[stack] f %llu slot %d prompt %d from %08X (a0..a3 %08X %08X %08X %08X, s0 %08X s1 %08X)\n",
                         (unsigned long long)f, slot, idx, ra, u32(c.r[4]), u32(c.r[5]), u32(c.r[6]), u32(c.r[7]),
                         u32(c.r[16]), u32(c.r[17]));
            last_ra = ra;
            last_slot = slot;
            last_idx = idx;
            last_frame = f;
        }
    }
    F_0021D978(c);
}

// NO KICK CHARGE (options_page.cpp; GoW II's line, P1's KickCharge on 0x1F11E0): a crate's kick at full strength
// at once. Found from his session 12-20 16:24 (RAM every 4th picture while R1 + Cross were held, build\runs\
// kick_dumps_1220): Kratos (0x730280 there) +0x2B8 counts seconds while Cross is held at a crate, +0x2D8 bit
// 0x20000 says charging (0x1C4180's L_001C4668, the same bit starts SND_KICKCHARGEVO_LP at 0x1FE440); on letting go
// 0x1C4180 kicks with strength +0x2B8 / [[+0x320]+8]+0x1AC (2.0 s), clamped 0..1 (0x1C48C0). Here: while charging,
// the count is put at the full time before the handler runs - a short tap kicks as hard as 2 s of holding.
void CrateHandler(lifted::Context& c) {
    auto G32 = [](u32 a) { return u32(generated::ReadU32(a)); };
    const u32 kratos = u32(c.r[4]);
    if (ps2host::SettingOn("instant_kick", false) && kratos >= 0x00100000u && kratos < 0x02000000u &&
        (G32(kratos + 0x2D8u) & 0x20000u)) {
        const u32 a = G32(kratos + 0x320u);
        const u32 b = a >= 0x00100000u && a < 0x02000000u ? G32(a + 8u) : 0;
        if (b >= 0x00100000u && b < 0x02000000u) {
            const u32 full = G32(b + 0x1ACu);
            float t, f;
            const u32 now = G32(kratos + 0x2B8u);
            std::memcpy(&t, &now, 4);
            std::memcpy(&f, &full, 4);
            if (f > 0.0f && f < 60.0f && !(t >= f)) generated::Write32(kratos + 0x2B8u, full);
        }
    }
    F_001C4180(c);
}

// ONE PRESS CHESTS (his word 12-20 15:57 "und truhe?"; options_page.cpp): the grab prompt (14, R2ButtonStatic) takes
// one press - the game's R2 then stays held for it (a chest's lid, held to the end; log 15:49: the prompt goes while R2
// is held and comes back when it is let go early). Let go when the prompt comes back, the door's mash (11) begins, the
// player presses again, or after 5 s.
u16 OnePressChest(u16 out) {
    constexpr u16 kR2 = 1u << 9;
    static bool r2_was = false, latched = false;
    static int frames = 0, shown_was = -1;
    const int shown = ShownPrompt();
    const bool r2 = (out & kR2) != 0;
    const bool press = r2 && !r2_was;
    r2_was = r2;
    if (!ps2host::SettingOn("one_press_hold", false)) {
        latched = false;
    } else if (latched) {
        ++frames;
        if (press || (shown == 14 && shown_was != 14 && frames > 2) || shown == 11 || frames > 300) latched = false;
    } else if (press && ((shown == 14 && g_grab_kind == 4) || (shown < 0 && ReachIsChest()))) {
        // a chest only - a crate stays the player's (PromptStack); a chest with no prompt by its class (ReachIsChest)
        latched = true;
        frames = 0;
    }
    shown_was = shown;
    return latched ? u16(out | kR2) : out;
}

// A developer's RAM dumps while buttons are held (P2 12-20: the crate kick's charge and the chest's hold - P1's way
// of 12-13, the toolkit's PS2HOST_DUMP_RAM_HELD needs a recording this port's start does not make): P2_DUMP_HELD =
// MASK (hex, the controller's own bits) and P2_DUMP_DIR = a folder: EE RAM every 4th picture while all of MASK are
// held and 60 pictures after, as DIR/ram_<frame>_<held>.bin. No environment, nothing.
void DumpWhileHeld(u16 held) {
    static const char* mask_env = std::getenv("P2_DUMP_HELD");
    static const char* dir = std::getenv("P2_DUMP_DIR");
    if (!mask_env || !dir) return;
    static const u16 mask = u16(std::strtoul(mask_env, nullptr, 16));
    static u64 last_held = 0;
    const u64 frame = ps2host::GuestFrame();
    if ((held & mask) == mask) last_held = frame;
    if (!last_held || frame > last_held + 60 || frame % 4) return;
    const u8* ram = generated::RamPointer(0, 32u << 20);
    if (!ram) return;
    char name[512];
    std::snprintf(name, sizeof name, "%s/ram_%llu_%04X.bin", dir, (unsigned long long)frame, held);
    if (std::FILE* f = std::fopen(name, "wb")) {
        std::fwrite(ram, 1, 32u << 20, f);
        std::fclose(f);
    }
}

u16 PadFilter(u16 held) {
    const u16 out = AutoQte(CircleMash(OnePressChest(Gow2Controls(held))));
    LogPrompts(held, out);
    DumpWhileHeld(held);
    return out;
}

}  // namespace

void RegisterGameOverrides() {
    ps2host::SetPadFilter(PadFilter);   // GOW II CONTROLS, CIRCLE MASH, the prompt log (above)
    ps2host::Override(0x001BA278u, ShowPrompt, "HUD button prompt: the mash prompts by GOW II CONTROLS / CIRCLE MASH");
    ps2host::Override(0x00192958u, QteHitSound, "QTE hit sound: off with AUTO QTE on AUTO");
    ps2host::Override(0x00192A50u, StickQte, "stick QTE direction: AUTO QTE ON (any deflection) / AUTO");
    ps2host::Override(0x001C4180u, CrateHandler, "crate kick: full strength at once with NO KICK CHARGE");
    ps2host::Override(0x0021D978u, PromptStack, "HUD prompt stack: who asks (log_controls)");
    ps2host::Override(0x001C3E40u, ReachLookup, "the thing in Kratos' reach: GOW II CONTROLS' R1 grabs it with no prompt");
    InitPrompts();
    // A full card moves on at the start (Option P, the maintainer 2026-12-09): the game's four slots, counted in its
    // index file (CountGameSaves); free space no test (the game makes its five files in advance).
    ps2host::mc2::SetCardLimits({4, &CountGameSaves, 0});
    // The disc's languages (port rule R26, FINDINGS "Language"): R_PERMU/F/G/I/S.WAD. The game takes its language from
    // the console's (0x1BF2B0: sceScfGetLanguage -> its id; OSD French 1, German 2, Italian 3, Spanish 6, else
    // English 7), which the engine gives as the "language" setting: the LANGUAGE line, taken at the next start.
    ps2host::SetLanguages({"en", "fr", "de", "it", "es"});
    // The game's own IOP modules (989 Studios' sound library and the streamer, from cdrom0:\) run compiled ahead of
    // time (ioprecomp, game.json iop_modules), as GoW II's 989NOMID + SMPD: their protocols are the game's.
    ps2host::iop::RunModule("989NOMID.IRX");
    ps2host::iop::RunModule("SMPD_IOP.IRX");
    // VU1 in fast flag mode (as GoW II and ZOE): fast blocks skip the flags only in programs that never read them.
    ps2host::SetVuFastDefault(true);
    // Conformance R25: no FIELD OF VIEW of the port's own (as GoW II). The other declarations of G33 (select menu,
    // languages, surround, widescreen, card limits, prompt symbols) come with M4's features (A.7, the growth rule).
    ps2host::SetFieldOfViewSupported(false);
    ps2host::SetMainRoutine(0x00138D48u);
    ps2host::OnGameStart(GameStart);
    ps2host::Override(0x00144C30u, gow1::OnMenuSetVar,
                      "menu movie set-variable: our title / OPTIONS / pause rows (options_page.cpp); log_setvar=1, log_pause_movie=1");
    gow1::RegisterCameraWide();     // HOR+ for zoom-1 cameras (camera_wide.cpp; GoW II's way)
    gow1::RegisterUiCentre();       // the 4:3 UI centred in a wide picture (ui_centre.cpp; GoW II's way)
    gow1::RegisterOptionsPage();    // M4 (12-19): GoW II's menu design with RECOMP OPTIONS (options_page.cpp)
    ps2host::Override(0x0017D868u, TimingCore, "timing core: the original, then the game-time check (log_game_time)");
    ps2host::Override(0x0017A378u, FrameEnd, "frame end: its wait for the picture's end asleep (frame_end_sleep=0: spin)");
    ps2host::Override(0x00183968u, PictureEndWait, "the wait for the picture's end: asleep (frame_end_sleep=0: spin)");
    ps2host::Override(0x0026DB20u, MovieBlankA, "movie vertical blank: 25 fps by a cadence on the guest blanks (2/3 at 59.94)");
    ps2host::Override(0x0026DC48u, MovieBlankB, "movie vertical blank: 25 fps by a cadence on the guest blanks (2/3 at 59.94)");
    ps2host::Override(0x00189560u, SetMovieSkippable, "movie skippable flag - skip_cutscenes=1 / movie_skip_anytime=1: always");
    ps2host::Override(0x0018A228u, MovieFinished, "movie finished? - skip_movies=1 ends each movie in its playback loop (runs)");
    // libkernel's COP0 Status readers and its kernel-mode store (M1 bring-up; GoW II's addresses' pattern match).
    ps2host::libkernel::Sites kernel;
    kernel.interrupts_disabled = 0x00295258u;
    kernel.disable_intr = 0x00299E70u;
    kernel.enable_intr = 0x00299EC0u;
    kernel.kernel_store = 0x0029A460u;
    kernel.timer2_count = 0x0029A4D0u;
    kernel.timer2_mode = 0x0029A4E0u;
    kernel.timer2_comp = 0x0029A4F0u;
    ps2host::libkernel::Bind(kernel);
    // The memory card (M2): libmc2's worker 0x27D7E0 dispatches each request through its table to these handlers
    // (GoW II's table, every one 0x3AE10 below GoW II's). Commands not bound to ps2host::mc2 stop at their first use.
    static const std::uint32_t kMc2[ps2host::mc2::kCommands] = {
        0,           0,           0x0027EB40u, 0x0027EED8u,   // 0x02 GetInfo, 0x03 Format
        0x0027F808u, 0x00280DE0u, 0x00280FD0u, 0x00280890u,   // 0x04 (unbound), 0x05 ReadFile, 0x06 WriteFile, 0x07 Create
        0x00281590u, 0x00281EB0u, 0x002818C0u, 0,             // 0x08, 0x09 (unbound), 0x0A GetDir, 0x0B (Create's)
        0x002817A8u, 0x00281DE0u, 0x0027FC68u, 0x00282080u,   // 0x0C, 0x0D (unbound), 0x0E Lookup, 0x0F (unbound)
        0x00283560u, 0x00283718u,                             // 0x10, 0x11 (unbound)
    };
    ps2host::mc2::BindHandlers(kMc2);
}
