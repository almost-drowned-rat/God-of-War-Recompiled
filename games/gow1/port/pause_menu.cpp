// God of War (SCES-53133) - the pause menu, M4 step 1 (2026-12-14): the game's pause variables tracked from its
// menu movies' set-variable calls (0x144C30, through the toolkit's ps2host::flp helper: DecodeSetVar, LogSetVar,
// VarTracker; the movie walked by flp::Find / Walk in GoW 1's 0x21 form), and - log_pause_movie=1 -
// the pause movie found in memory as it opens and its rows' keyframes logged, to place RECOMP OPTIONS on (the
// WideScreen row's, docs/m4_address_table.md). Log first: no row is hidden or drawn yet.
#include "pause_menu.h"

#include <ps2host/flp_menu.h>
#include <ps2host/host.h>
#include <ps2host/log_queue.h>
#include <ps2host/run.h>
#include <ps2host/settings.h>
#include <ps2rt/lifted.h>

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

void F_00144C30(lifted::Context& c);   // the menu movie player's set-variable (lifted)
void F_00144D68(lifted::Context& c);   // the menu movie player's label -> frame (lifted)

namespace gow1 {
namespace {

namespace flp = ps2host::flp;

flp::GameCalls Calls() {
    flp::GameCalls g;
    g.set_variable = ::F_00144C30;
    g.label_to_frame = ::F_00144D68;
    g.string_type = 0;          // GoW 1's text values come with type 0 ([setvar] log, map1)
    g.goto_state_bytes = 4;     // the state 0x82 at +0x18 is a word in GoW 1 (0x145D64 sw)
    return g;
}

// The pause's variables as its scripts last set them (bare names; the roots "_level0/:", "_Level0/:" dropped):
// PauseMenu_State, PauseOptions_State, PauseConfig_State (the Controller page?), PauseRestart_State,
// PauseExit_State, PauseStatus_State - the toolkit's flp::VarTracker ("[menu] pause <name> = <v>" on a change).
flp::VarTracker& PauseVars() {
    static flp::VarTracker vars("pause");
    static const bool followed = [] {
        for (const char* name : {"PauseMenu_State", "PauseOptions_State", "PauseConfig_State", "PauseRestart_State",
                                 "PauseExit_State", "PauseStatus_State"})
            vars.Follow(name);
        return true;
    }();
    (void)followed;
    return vars;
}

flp::Movie g_pause;
bool g_pause_found = false;
bool g_pause_tried = false;     // one scan per opening (a failed Find is a full RAM scan)
std::uint32_t g_pause_hint = 0;

bool IsPauseMovie(const flp::Movie& m) {
    return flp::PoolString(m, "PauseOptions_State") && flp::PoolString(m, "PauseMenu/WideScreen");
}

// The rows' keyframes, by the names the pool holds (static list, docs/m4_address_table.md).
void LogPauseMovie() {
    static const char* const kRows[] = {"Continue", "Options", "Controller", "Restart", "Exit", "WideScreen",
                                        "SoundMode", "MusicVolume", "SFXVolume", "Vibration", "Deflicker",
                                        "TextOptions", "TextPause", "PauseMenu", "Return"};
    ps2host::LogQueued("[pause] movie at %08X: pool %08X (%u bytes), %zu timelines, transparent colour %u",
                       unsigned(g_pause.base), unsigned(g_pause.pool), unsigned(g_pause.pool_size),
                       g_pause.timelines.size(), unsigned(g_pause.transparent));
    for (const char* row : kRows) {
        std::vector<std::size_t> holders;
        const std::vector<flp::Key> keys = flp::KeysNamed(g_pause, row, &holders);
        std::string where;
        for (std::size_t i = 0; i < keys.size() && i < 12; ++i) {
            char b[48];
            std::snprintf(b, sizeof b, " %08X(t%zu,c%u)", unsigned(keys[i].at), holders[i], unsigned(keys[i].colour));
            where += b;
        }
        ps2host::LogQueued("[pause]   %-12s %zu keys, sprite %d:%s", row, keys.size(), flp::SpriteNamed(g_pause, row),
                           where.c_str());
    }
}

}  // namespace

// The pause movie's rows logged as it opens (log_pause_movie=1), from options_page.cpp's set-variable hook after the
// game's own call (12-19: the hook is options_page.cpp's now).
void PauseMovieLog(const flp::SetVarCall& call) {
    static const bool log_movie = ps2host::SettingOn("log_pause_movie");
    if (!log_movie) return;
    PauseVars().Note(call);
    const int menu = PauseVars().Value("PauseMenu_State");
    // The pause opened: its movie walked once (a RAM scan; the last base tried first).
    if (menu != 0 && !g_pause_tried) {
        g_pause_tried = true;
        g_pause_found = flp::Find(IsPauseMovie, g_pause, g_pause_hint);
        if (g_pause_found) {
            g_pause_hint = g_pause.base;
            LogPauseMovie();
        } else {
            ps2host::LogQueued("[pause] PauseMenu_State %d but no pause movie found", menu);
        }
    }
    if (menu == 0) g_pause_found = g_pause_tried = false;
    (void)Calls;
}

}  // namespace gow1
