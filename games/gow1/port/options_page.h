// God of War (SCES-53133) - the game's OPTIONS, the title's main rows and the pause's main rows as ours, with RECOMP
// OPTIONS inside (M4, his order 2026-12-19: GoW II's design; docs/menu_rework_plan.md). Ported from God of War II's
// port (gow2 port/options_page.cpp, options_game.inc) with God of War's addresses and screens.
#pragma once

namespace lifted {
struct Context;
}

namespace gow1 {

// The hooks (the menu movies' set-variable call 0x144C30, the language at boot) - from RegisterGameOverrides.
void RegisterOptionsPage();
void RegisterUiCentre();      // ui_centre.cpp
void RegisterCameraWide();    // camera_wide.cpp: HOR+
bool HorPlusActive();         // camera_wide.cpp: HOR+ widens the 3D now
void UpdateTitleVeto();       // camera_wide.cpp: the title's black cards dropped (each picture)
bool HudDrawnRecently();     // ui_centre.cpp: the sword HUD drawn in the last 4 pictures
void MashIconFrame();        // ui_centre.cpp: the mash prompt our own (each picture, EE)
void MashIconOff();          // ui_centre.cpp: our mash icon gone now (a movie's blank)
bool EngineScene();          // an in-engine cutscene now (CUTSCENE ASPECT RATIO)
bool MenuInShell();          // the last menu variable the game set was the shell's (title, OPTIONS) - not play
bool MenuMovieSeen();         // the game has set a menu variable (past its start-up screen)
void SetUiFrameState(bool hud_edges, float logo_lift, bool start_screen, bool prompt);   // ui_centre.cpp: each picture, from OptionsPageFrame
// Once a picture (the timing core, its context): our pages' input and drawing, the game's widescreen and sound mode.
void OptionsPageFrame(lifted::Context& c);
// The LANGUAGE line's choice as the game's language id (1 French, 2 German, 3 Italian, 6 Spanish, 7 English), 0 when
// none is set (the console's language then, the game's own boot mapping 0x1BF2B0).
int GameLanguageId();
// The settings as this run starts (LANGUAGE noted for RESTART NEEDED) - from the game's main routine.
void TakeSettingsAtStart();
// The menu movies' set-variable (0x144C30): our menus' tracking, then the game's own call.
void OnMenuSetVar(lifted::Context& c);
// A movie plays (overrides.cpp: its vertical-blank handler ran within the last 0.2 s of guest time).
bool MoviePlaying();
// A menu laid over play now (the pause, ours, a Start / Select screen) - from OptionsPageFrame each picture; the
// symbols play drew before it opened (a papyrus' X / O under it) keep the game's look meanwhile (overrides.cpp).
void SetMenuOverPlay(bool on);

}  // namespace gow1
