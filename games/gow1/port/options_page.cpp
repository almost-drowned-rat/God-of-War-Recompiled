// God of War (SCES-53133): the game's OPTIONS, the title's main rows and the pause's main rows as ours, RECOMP OPTIONS
// inside (options_page.h; docs/menu_rework_plan.md). His order 2026-12-19: God of War II's design - ported from its
// port (gow2 port/options_page.cpp + options_game.inc, 2026-11/12) with God of War's addresses and screens.
//
// The screens are movies of the game's own player (FLP, God of War's 0x21 form - the toolkit's ps2host::flp reads
// both): the title's shell movie (R_SHELL?.WAD) with /:ShellMenu_State (its carousel: 1 New Game, 2 Load, 3 Options,
// 4 Treasures) and /:ShellOptions_State (1 Wide Screen, 3 Soften, 4 Music Volume, 5 SFX Volume, 6 Sound Mode,
// 7 Controller Display, 8 Vibration, 9 Return to Main Menu - runs bs_menu_title2 / bs_menu_opts 12-19), and the
// pause movie (R_PERM?.WAD) with PauseMenu_State / PauseOptions_State.
// Ours (God of War II's layout, his spec 12-19):
//  - TITLE: New Game, Load, Options, Treasures, EXIT GAME (last, "Exit Game?" Yes / No, No first, English in every
//    language - his rule 12-08); the game's carousel rows hidden, a game row's Cross sets ShellMenu_State to it and
//    goes through to the game's own handler.
//  - OPTIONS (title and pause): Sound Options > (Music Volume, SFX Volume, Sound Mode), Controls > (Controller
//    Display, Vibration, Button Mapping), Recomp Options >, Language. Wide Screen, Soften and Return are gone (the
//    engine's ASPECT RATIO and softening; Triangle goes back, Square sets a line to its default).
//  - PAUSE: Continue, Options, Restart from last checkpoint, EXIT GAME, Quit Game.
// All through the player's set-variable 0x144C30 (instance, name, type, value) and label lookup 0x144D68, as the
// game's own scripts. The game's options are words in its game object (*0x29D974): +0x290 music volume, +0x294 SFX
// volume, +0x298 vibration, +0x29C widescreen, +0x2A4 deflicker, +0x2A8 sound mode - set through the movies' PS2_
// variables as the game's rows do, so whatever the game does on a change still happens.
#include "options_page.h"

#include "menu_font.h"
#include "pause_menu.h"

#include <ps2host/flp_menu.h>
#include <ps2host/host.h>
#include <ps2host/menu_exit.h>
#include <ps2host/prompts.h>
#include <ps2host/recomp_options.h>
#include <ps2host/run.h>
#include <ps2host/settings.h>
#include <ps2host/wide_picture.h>
#include <ps2rt/generated.h>
#include <ps2rt/lifted.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

void F_00144C30(lifted::Context& c);   // the menu movie player's set-variable (lifted)
void F_00144D68(lifted::Context& c);   // the menu movie player's label -> frame (lifted)
void F_001B6208(lifted::Context& c);   // the game's SetWideScreen(object, on) (lifted)
void F_001B62B0(lifted::Context& c);   // the game's SetSoundMode(object, mode) (lifted)
void F_001B6168(lifted::Context& c);   // the game's music volume setter (object, 0-10) (lifted)
void F_001B61A8(lifted::Context& c);   // the game's SFX volume setter (object, 0-10) (lifted)
void F_001B61E8(lifted::Context& c);   // the game's vibration setter (object, 0/1) (lifted)
void F_001BF250(lifted::Context& c);   // the game's SetLanguage(id) (lifted)
void F_001BF2B0(lifted::Context& c);   // the game's boot language: the console's mapped to its id (lifted)

namespace gow1 {
namespace {

namespace opt = ps2host::options;
namespace flp = ps2host::flp;
using flp::GuestString;
using flp::PoolString;
using flp::ShowKeys;
using Key = flp::Key;

u32 G32(u32 a) { return u32(generated::ReadU32(a)); }

// ---- our menu words in the game's language (the maintainer's word 2026-12-20, option-p R70) ----
// Every row of ours - the title's and the pause's main rows, our OPTIONS pages, the exit question, their legend - in
// the language the game runs in; only BUTTON MAPPING's and RECOMP OPTIONS' sub-entries stay English (R19). The
// game's own wording where its menus have it (decoded from the disc's FLP_Shell? / FLP_HUD? texts: New Game, Load,
// Options, Treasures, Continue, Restart from last checkpoint, Quit Game, Yes / No, Music / SFX Volume, Sound Mode,
// Mono / Stereo / Surround, Controller Display, Vibration, Off / On, Select, Back), else ours (Sound Options,
// Controls, Recomp Options, Button Mapping, Language, Exit Game - distinct from the game's Quit Game -, the restart
// page, Default; German SFX volume without the disc's typo "Laustärke"). The game's language: SetLanguage
// 0x1BF250 stores its id at 0x29DADC (1 French, 2 German, 3 Italian, 6 Spanish, 7 English).
struct Words {
    const char* english;
    const char* other[4];   // French, German, Italian, Spanish
};
constexpr Words kWords[] = {
    {"New Game", {"Nouvelle partie", "Neues Spiel", "Nuova partita", "Nueva partida"}},
    {"Load Game", {"Charger", "Laden", "Carica", "Cargar"}},
    {"Options", {"Options", "Optionen", "Opzioni", "Opciones"}},
    {"Treasures", {"Tr\xC3\xA9sors", "Sch\xC3\xA4tze", "Tesori", "Tesoros"}},
    {"Exit Game", {"Fermer le jeu", "Spiel schlie\xC3\x9F" "en", "Esci dal gioco", "Cerrar el juego"}},
    {"Exit Game?", {"Fermer le jeu ?", "Spiel schlie\xC3\x9F" "en?", "Uscire dal gioco?", "\xC2\xBF" "Cerrar el juego?"}},
    {"Yes", {"Oui", "Ja", "S\xC3\xAC", "S\xC3\xAD"}},
    {"No", {"Non", "Nein", "No", "No"}},
    {"Continue", {"Continuer", "Weiter", "Continua", "Continuar"}},
    {"Restart from last checkpoint", {"Recommencer dernier checkpoint", "Neustart v. letzt. Kontrollpkt", "Riparti dall'ultimo checkpoint", "Empezar en \xC3\xBAltimo pto. control"}},
    {"Quit Game", {"Quitter", "Spiel beenden", "Abbandona partita", "Salir de la partida"}},
    // (the Challenge of the Gods' pause row - German the game's own, his F12 12-20 2834; the others ours)
    {"Back to the Treasures", {"Retour aux tr\xC3\xA9sors", "Zur\xC3\xBC" "ck zu den Sch\xC3\xA4tzen", "Torna ai tesori",
                               "Volver a los tesoros"}},
    {"Sound Options", {"Options sonores", "Audio-Optionen", "Opzioni audio", "Opciones de sonido"}},
    {"Controls", {"Commandes", "Steuerung", "Comandi", "Controles"}},
    {"Recomp Options", {"Options Recomp", "Recomp-Optionen", "Opzioni Recomp", "Opciones Recomp"}},
    {"Language:", {"Langue :", "Sprache:", "Lingua:", "Idioma:"}},
    {"System", {"Syst\xC3\xA8me", "System", "Sistema", "Sistema"}},
    {"Music Volume", {"Volume musique", "Musik-Lautst\xC3\xA4rke", "Volume musica", "Volumen de la m\xC3\xBAsica"}},
    {"SFX Volume", {"Volume effets", "SFX-Lautst\xC3\xA4rke", "Volume effetti", "Volumen SFX"}},
    {"Sound Mode:", {"Mode son :", "Audio-Modus:", "Modalit\xC3\xA0 audio:", "Modo de sonido:"}},
    {"Mono", {"Mono", "Mono", "Mono", "Mono"}},
    {"Stereo", {"St\xC3\xA9r\xC3\xA9o", "Stereo", "Stereo", "Est\xC3\xA9reo"}},
    {"Surround", {"Surround", "Surround", "Surround", "Envolvente"}},
    {"Controller Display", {"Configuration manette", "Controller-Anzeige", "Configurazione controller", "Pantalla del mando"}},
    {"Vibration:", {"Vibration :", "Vibration:", "Vibrazione:", "Vibraci\xC3\xB3n:"}},
    {"Off", {"Non", "Aus", "No", "Off"}},
    {"On", {"Oui", "Ein", "S\xC3\xAC", "On"}},
    {"Button Mapping", {"Configuration des touches", "Tastenbelegung", "Mappatura tasti", "Asignaci\xC3\xB3n de botones"}},
    {"Restart Needed", {"Red\xC3\xA9marrage n\xC3\xA9" "cessaire", "Neustart erforderlich", "Riavvio necessario", "Reinicio necesario"}},
    {"Restart Now", {"Red\xC3\xA9marrer maintenant", "Jetzt neu starten", "Riavvia ora", "Reiniciar ahora"}},
    {"Later", {"Plus tard", "Sp\xC3\xA4ter", "Pi\xC3\xB9 tardi", "M\xC3\xA1s tarde"}},
    {"Language: at the next start", {"Langue : au prochain d\xC3\xA9marrage", "Sprache: beim n\xC3\xA4" "chsten Start", "Lingua: al prossimo avvio", "Idioma: en el pr\xC3\xB3ximo inicio"}},
    {"Changes take effect at the next start", {"Actif au prochain d\xC3\xA9marrage", "Gilt ab dem n\xC3\xA4" "chsten Start", "Attivo dal prossimo avvio", "Se aplica en el pr\xC3\xB3ximo inicio"}},
    {"Select", {"S\xC3\xA9lect", "Ausw\xC3\xA4hlen", "Seleziona", "Seleccionar"}},
    {"Back", {"Retour", "Zur\xC3\xBC" "ck", "Indietro", "Atr\xC3\xA1s"}},
    {"Default", {"D\xC3\xA9" "faut", "Standard", "Predefinito", "Por defecto"}},
};
// The game's language as a column of kWords: -1 English (or not set yet).
int WordsColumn() {
    switch (G32(0x0029DADCu)) {
        case 1: return 0;
        case 2: return 1;
        case 3: return 2;
        case 6: return 3;
        default: return -1;
    }
}
// `english` in the game's language (unknown words and English: as given).
const char* Tr(const char* english) {
    const int col = WordsColumn();
    if (col < 0) return english;
    for (const auto& w : kWords)
        if (std::strcmp(w.english, english) == 0) return w.other[col];
    return english;
}

// ---- the movies in memory ----
struct Movie : flp::Movie {
    std::vector<Key> hide;              // keyframes of the cursor row's value and arrows
    std::vector<Key> rows;              // the OPTIONS rows' keyframes
    std::vector<Key> main_rows;         // the pause's main rows' keyframes
    std::vector<Key> olympus_rows;      // the challenge pause's "back to the treasures" row (touched only there)
    std::vector<Key> title_rows;       // the title's carousel rows and arrows
    std::vector<Key> legend;            // the game's button legend ("= Select", "= Back") - ours stands in for it
    std::vector<Key> title_legend;      // the title's "X = Select": the root's unnamed element before ControllerText
};
struct Screen {
    const char* state;                  // its cursor variable
    bool pause;
    Movie movie;
    int row = 0;
    u32 inst = 0;
};
Screen g_shell{"ShellOptions_State", false, {}, 0, 0}, g_pause{"PauseOptions_State", true, {}, 0, 0};
Screen* g_open = nullptr;               // the screen the engine's RECOMP OPTIONS pages are open on

// A loaded movie still where it was: God of War II's header (0x1B, +4 = base + 0x5C) or God of War's (0x21, +0x10 =
// base + 0x60).
bool MovieValid(const Movie& m) {
    if (!m.base) return false;
    const u32 magic = G32(m.base);
    return (magic == 0x21u && G32(m.base + 0x10u) == m.base + 0x60u) ||
           (magic == 0x1Bu && G32(m.base + 4u) == m.base + 0x5Cu);
}

// God of War's OPTIONS rows (the pause movie's names, docs/m4_address_table.md; the title's alike - logged at the
// first find) and the pause's main rows.
constexpr const char* kRowNames[] = {"WideScreen", "Deflicker", "MusicVolume", "SFXVolume", "SoundMode",
                                     "Controller", "Vibration", "Return"};
constexpr const char* kMainRowNames[] = {"Continue", "Options", "Restart", "Exit"};
// ExitOlympus apart: the story's pause keeps it hidden itself, and shown again there by ours its Options press closed
// the pause instead of opening OPTIONS (his session 12-20 19:0x, run_20261220_185717).
constexpr const char* kTitleRowNames[] = {"NewGame", "Load", "Options", "Treasures", "UpArrowMain", "DownArrowMain"};

void RowKeys(Movie& m, bool title) {
    std::vector<std::size_t> holders;
    const std::vector<Key> wide = flp::KeysNamed(m, "WideScreen", &holders);
    const std::size_t holder = holders.empty() ? m.timelines.size() - 1 : holders.front();
    const int sprite = flp::SpriteNamed(m, "WideScreen");
    if (sprite >= 0 && std::size_t(sprite) < m.timelines.size())
        for (const auto& el : m.timelines[std::size_t(sprite)])
            for (const Key& k : el)
                if (k.name == "Opt" || k.name == "ArrowLeft" || k.name == "ArrowRight") m.hide.push_back(k);
    for (const auto& t : m.timelines)
        for (const auto& el : t)
            for (const Key& k : el) {
                for (const char* r : kRowNames)
                    if (k.name == r) m.rows.push_back(k);
                if (!title)
                    for (const char* r : kMainRowNames)
                        if (k.name == r) m.main_rows.push_back(k);
                if (!title && k.name == "ExitOlympus") m.olympus_rows.push_back(k);
                if (title)
                    for (const char* r : kTitleRowNames)
                        if (k.name == r) m.title_rows.push_back(k);
                if (k.name == "ButtonBack" || k.name == "ButtonSelectBack") m.legend.push_back(k);
            }
    // The title's "X = Select" (his word 12-19: off on the main menu): no name of its own - found by elimination (runs
    // he* 12-19, PS2HOST_TITLE_HIDE_EL) as the root's element 7, the one right before ControllerText's.
    if (title && !m.timelines.empty()) {
        const auto& root_tl = m.timelines.back();
        for (std::size_t i = 1; i < root_tl.size(); ++i)
            if (!root_tl[i].empty() && root_tl[i].front().name == "ControllerText") {
                m.title_legend = root_tl[i - 1];
                break;
            }
    }
    // The names of the rows' timeline and of the root, once a movie: to map a screen's parts (God of War II found its
    // pages' parts so).
    std::string names;
    for (const std::string& n : flp::KeyNames(m, holder))
        if (!n.empty()) names += "|" + n;
    std::string root;
    for (const std::string& n : flp::KeyNames(m, m.timelines.size() - 1))
        if (!n.empty()) root += "|" + n;
    std::fprintf(stderr, "[menu] movie %08X: rows timeline %zu (%zu WideScreen keys, sprite %d) names %s\n", m.base,
                 holder, wide.size(), sprite, names.c_str());
    std::fprintf(stderr, "[menu] movie %08X: root names %s\n", m.base, root.c_str());
    for (std::size_t t = 0; t + 1 < m.timelines.size(); ++t) {
        std::string sn;
        for (const std::string& n : flp::KeyNames(m, t))
            if (!n.empty()) sn += "|" + n;
        if (!sn.empty() && ps2host::Setting("log_setvar", "0") != "0")
            std::fprintf(stderr, "[menu] movie %08X: sprite %zu names %s\n", m.base, t, sn.c_str());
    }
}

bool FindMovie(Screen& s) {
    Movie found;
    return flp::Find(
        [&](const flp::Movie& walked) {
            // God of War's pools hold the keyframe and label names only (its variables' names are in the action
            // code): the title's shell by its carousel rows and OPTIONS labels, the pause (the HUD movie) by its own
            // labels (menu run 12-19, R_SHELLU / R_PERMU pools).
            if (s.pause ? !(PoolString(walked, "OpenPause") && PoolString(walked, "ClosePause") &&
                            PoolString(walked, "TextOptions"))
                        : !(PoolString(walked, "NewGame") && PoolString(walked, "UpArrowMain") &&
                            PoolString(walked, "OptionOff")))
                return false;
            Movie c;
            static_cast<flp::Movie&>(c) = walked;
            RowKeys(c, !s.pause);
            s.movie = std::move(c);
            return true;
        },
        found, s.movie.base);
}

// ---- state ----
flp::GameCalls g_calls = [] {
    flp::GameCalls calls;
    calls.set_variable = F_00144C30;
    calls.label_to_frame = F_00144D68;
    calls.string_type = 0;          // God of War's text values come with type 0 ([setvar] log)
    calls.goto_state_bytes = 4;     // the state 0x82 at +0x18 is a word in God of War (0x145D64 sw)
    return calls;
}();
u16 g_held_before = 0;

flp::VarTracker g_vars("pause");
enum PauseVar { kVarMenu, kVarRestart, kVarExit, kVarOptions, kVarPsm, kVarDeadState, kVarDeadEvent };
const bool g_vars_followed = [] {
    // PSMPause_Check: the Start screens (Power Up ...: 1 on Start, run st219b 12-19 frame 4807), as GoW II's.
    for (const char* name : {"PauseMenu_State", "PauseRestart_State", "PauseExit_State", "PauseOptions_State",
                             "PSMPause_Check", "DeadMenu_State", "DeadMenu_Event"})
        g_vars.Follow(name);
    return true;
}();
struct PauseVars {
    int menu() const { return g_vars.Value(kVarMenu); }         // PauseMenu_State: 0 closed, 1 Continue, 2 Options,
                                                                // 3 Restart, 4 Quit Game (to be confirmed in a run)
    int restart() const { return g_vars.Value(kVarRestart); }
    int exit() const { return g_vars.Value(kVarExit); }
    u32 root = 0;
    // The instance the game itself last opened its pause on (a rooted PauseMenu_State >= 1 - each open): our press
    // goes there. (His session 12-20 ~21:10: "ich kann wenn ich das spiel pausiere nicht mit x etwas auswählen" -
    // the pause movie is made anew later in play, 00720580 -> 007226B0 in run_20261220_205832, and our press to the
    // old `root` did nothing: the game closed the pause.)
    u32 menu_inst = 0;
} g_pv;
std::atomic<bool> g_engine_scene{false};   // EngineScene (OptionsPageFrame, once a picture)
bool g_in_shell = true;         // the last menu variable the game set was the shell's (title, OPTIONS) - not play
Screen* g_go_want = nullptr;    // a screen's OPTIONS came up (its row set to 1 by the game): ours over them

// The title's rows (the game's carousel, ShellMenu_State 1-4) and EXIT GAME, as a list in God of War II's look.
struct TitleMenu {
    bool seen_row = false;
    bool up = false;            // the main rows take presses (EnableButton 1 after a ShellMenu_State)
    int game_row = 1;
    u32 inst = 0;
    bool on = false;
    ps2host::menu::ExitRow exit{4, true};
    int row() const { return exit.picked() + 1; }
    bool confirm() const { return exit.asking(); }
    int confirm_row() const { return exit.yes() ? 0 : 1; }
    int pass = 0;
} g_title;

void SetVar(lifted::Context& c, u32 inst, u32 name, u32 value) { flp::SetVar(c, g_calls, inst, name, value); }

// ---- the texts our set-variable calls pass (God of War: not in the pools) ----
// The game's own calls pass pointers into the movie's action code (push "...": 96 <len16> 00 <text> 00): each name
// and string value it passes is noted with its address (NoteText from OnMenuSetVar); one it has not passed yet is
// looked up in the loaded movie by that push pattern (TextAt). Every use checks the bytes are still the text.
std::vector<std::pair<std::string, u32>> g_texts;

bool TextIs(u32 at, const std::string& t) {
    if (!at || at >= 0x02000000u) return false;
    const u8* p = generated::RamPointer(at, u32(t.size() + 1));
    return p && std::memcmp(p, t.c_str(), t.size() + 1) == 0;
}

void NoteText(const std::string& t, u32 at) {
    if (t.empty() || !TextIs(at, t)) return;
    for (auto& [text, a] : g_texts)
        if (text == t) {
            a = at;
            return;
        }
    g_texts.push_back({t, at});
}

// `t`'s address in guest memory: noted, else a push of it in the movie at `base` (its action code follows the
// header within ~0.5 MB: R_SHELLU +0x6000.., R_PERMU +0xC000..), else 0.
u32 TextAt(const std::string& t, u32 base) {
    for (const auto& [text, a] : g_texts)
        if (text == t && TextIs(a, t)) return a;
    if (!base) return 0;
    constexpr u32 kSpan = 0x00100000u;
    const u32 from = base, size = std::min(kSpan, 0x02000000u - base);
    const u8* ram = generated::RamPointer(from, size);
    if (!ram) return 0;
    const std::size_t n = t.size();
    const u16 len = u16(n + 2);
    for (u32 i = 0; i + 4 + n + 1 <= size; ++i) {
        if (ram[i] != 0x96 || ram[i + 1] != u8(len & 0xFF) || ram[i + 2] != u8(len >> 8) || ram[i + 3] != 0) continue;
        if (std::memcmp(ram + i + 4, t.c_str(), n + 1) != 0) continue;
        const u32 at = from + i + 4;
        g_texts.push_back({t, at});
        return at;
    }
    // Inside a longer push (a list of pushed strings: 96 <len> 00 "a" 00 00 "b" 00): any NUL-led copy.
    for (u32 i = 0; i + 1 + n + 1 <= size; ++i)
        if (ram[i] == 0 && std::memcmp(ram + i + 1, t.c_str(), n + 1) == 0) {
            const u32 at = from + i + 1;
            g_texts.push_back({t, at});
            return at;
        }
    return 0;
}
bool GotoLabel(lifted::Context& c, const Movie& m, u32 inst, const char* label) {
    return flp::GotoLabel(c, g_calls, m, inst, label);
}

void PlaySoundOn(lifted::Context& c, const Screen& s, const char* sound) {
    if (!s.inst || !MovieValid(s.movie)) return;
    const u32 name = TextAt("PS2_Sound1", s.movie.base), value = TextAt(sound, s.movie.base);
    if (name && value) SetVar(c, s.inst, name, value);
}

bool SetVarText(lifted::Context& c, const Screen& s, const char* name, const char* value) {
    u32 on = s.pause && g_pv.root ? g_pv.root : s.inst;
    if (s.pause && g_pv.menu_inst && std::strcmp(name, "PauseMenu_State") == 0) on = g_pv.menu_inst;
    u32 n = 0;
    for (const char* root : {"_level0/:", "_Level0/:", "/:", ""})
        if (!n) n = TextAt(std::string(root) + name, s.movie.base);
    const u32 v = TextAt(value, s.movie.base);
    if (!(on && n && v)) {
        std::fprintf(stderr, "[menu] set %s = %s: not set (instance %08X, name %08X, value %08X)\n", name, value, on, n, v);
        return false;
    }
    SetVar(c, on, n, v);
    return true;
}

std::atomic<bool> g_movie_seen{false};

// ---- our pages' places (God of War II's, the 512-line frame; to be measured on God of War's screens) ----
constexpr float kLeft = 47.0f, kRight = 465.0f, kFirstRow = 109.2f, kRowStep = 35.8f;
constexpr u32 kPauseRow = kMenuBlue, kPauseChosen = kMenuChosen;   // (the pause's own: to measure)
constexpr int kRowsShown = 9;
constexpr float kLegendY = 462.0f;

std::string TitleWords(const std::string& s) {
    static const char* const kKeep[] = {"FPS", "FSR", "FOV", "HUD", "AA", "MSAA", "FXAA", "SMAA", "TV", "CRT",
                                        "HDR", "VSYNC", "UI", "GPU", "CPU", "OK", "ID", "LB", "RB", "LT", "RT",
                                        "LS", "RS", "DS4", "DS5", "VU",
                                        // Roman numerals in full size (his word 12-20: USE GOW II CONTROLS showed
                                        // "Ii" - "diese sollen logischerweise gleichgroß sein")
                                        "II", "III", "IV"};
    std::string t, word;
    auto flush = [&]() {
        bool keep = false;
        for (const char* k : kKeep) keep = keep || word == k;
        for (char ch : word) keep = keep || (ch >= '0' && ch <= '9');
        for (std::size_t i = 0; i < word.size(); ++i)
            t += (keep || i == 0) ? word[i] : char((word[i] >= 'A' && word[i] <= 'Z') ? word[i] - 'A' + 'a' : word[i]);
        word.clear();
    };
    for (char ch : s) {
        if (ch == ' ' || ch == '/' || ch == '(' || ch == ')' || ch == '-' || ch == ':') {
            flush();
            t += ch;
        } else {
            word += ch;
        }
    }
    flush();
    return t;
}

// The engine's RECOMP OPTIONS pages in the game's look.
void Draw() {
    const bool pause = g_open && g_open->pause;
    SetMenuSqueeze(ps2host::wide::HorizontalScale(ps2host::WideAspect()));
    std::vector<ps2host::GameText> texts;
    const int page = opt::CurrentPage();
    // (The top page's head is RECOMP OPTIONS' own row - in the game's language; its sub-pages stay English.)
    const std::string head = page == opt::kTop ? std::string(Tr("Recomp Options")) : TitleWords(opt::PageName(page));
    MenuText(texts, head, kLeft, kFirstRow, kMenuGold);
    const std::vector<opt::Line> lines = opt::Lines(page);
    const int row = opt::CurrentRow();
    const int first = std::max(0, std::min(row - kRowsShown / 2, int(lines.size()) - kRowsShown));
    for (int i = first; i < int(lines.size()) && i < first + kRowsShown; ++i) {
        const opt::Line& l = lines[std::size_t(i)];
        const float y = kFirstRow + kRowStep * float(1 + i - first);
        const u32 colour = pause ? (i == row ? kPauseChosen : kPauseRow) : (i == row ? kMenuChosen : kMenuBlue);
        const bool has_value = l.kind == opt::Kind::kSetting || l.kind == opt::Kind::kPort;
        MenuText(texts, TitleWords(l.label) + (has_value ? ":" : ""), kLeft, y, colour);
        if (has_value) MenuText(texts, TitleWords(l.value), kRight, y, colour, true);
    }
    MenuLegend(texts, {{0x4000u, "Select"}, {0x1000u, "Back"}, {0x8000u, "Default"}}, kLegendY,
               pause ? kPauseChosen : kMenuChosen);
    ShowMenuTexts(texts);
}

// ---- the pause's main rows ----
constexpr float kMainFirst = 143.0f, kMainStep = 48.5f, kMainStepChallenge = 41.0f;
struct MainWords {
    const char* english;
    int state;              // PauseMenu_State for the game's rows (0: ours, EXIT GAME)
};
constexpr MainWords kMainStory[] = {{"Continue", 1}, {"Options", 2}, {"Restart from last checkpoint", 3},
                                    {"Exit Game", 0}, {"Quit Game", 4}};
// The Challenge of the Gods' pause (his icon session 12-20, run_20261220_183808 with the game's own rows: its cursor
// went through PauseMenu_State 1, 2, 3, 5, 4 top to bottom - 5 its "Zurueck zu den Schaetzen" (the movie's
// ExitOlympus, between Restart and Quit, his F12 2834), which showed through our five rows).
constexpr MainWords kMainChallenge[] = {{"Continue", 1}, {"Options", 2}, {"Restart from last checkpoint", 3},
                                        {"Back to the Treasures", 5}, {"Exit Game", 0}, {"Quit Game", 4}};
bool g_from_treasures = false;      // the game was started from the title's Treasures (TitleFrame)
const MainWords* MainRows(int* count) {
    if (g_from_treasures) {
        *count = int(std::size(kMainChallenge));
        return kMainChallenge;
    }
    *count = int(std::size(kMainStory));
    return kMainStory;
}
int MainRowOfState(int state) {
    int n = 0;
    const MainWords* rows = MainRows(&n);
    for (int i = 0; i < n; ++i)
        if (rows[i].state == state && state != 0) return i;
    return 0;
}
bool g_main_on = false;
int g_main_row = 0;
int g_pass = 0;
constexpr int kPassPictures = 30;
// The game's main rows back on 60 pictures after the pause closed (the maintainer's look 12-19: the choices gone
// from the game over screen - YOU ARE DEAD's choices are the same movie's rows; hidden at the pause's first open they stayed
// hidden for good). The wait covers the pause's fade-out; the next open hides them again before a picture.
int g_rows_back = 0;
bool g_confirm = false;
int g_confirm_row = 1;

bool MainWanted() {
    // P2_PAUSE_GAME=1 (a dev switch, P2 12-20): the game's own main rows - to log the Challenge of the Gods' pause
    // (its "ExitOlympus" row, "Zurueck zu den Schaetzen", showed through ours in his icon session, F12 19925).
    static const bool game_rows = std::getenv("P2_PAUSE_GAME") != nullptr;
    if (game_rows) return false;
    // (PauseRestart_State: 2 as the game opens its "really restart?" question, then 1 while it waits, 0 closed - his
    // F12 12-20 21:26, frame 9204: our rows over the question at 1. Every session's log the same: 2 -> 1 -> 0.)
    return MovieValid(g_pause.movie) && !g_open && g_pv.menu() >= 1 && g_pv.menu() <= 4 && g_pause.row == 0 &&
           g_pv.restart() == 0 && g_pv.exit() == 0;
}

void DrawMain() {
    SetMenuSqueeze(ps2host::wide::HorizontalScale(ps2host::WideAspect()));
    std::vector<ps2host::GameText> texts;
    auto centred = [&](const std::string& s, float y, u32 colour) {
        MenuText(texts, s, 256.0f - MenuTextWidth(s) / 2, y, colour);
    };
    if (g_confirm) {
        centred(Tr("Exit Game?"), kMainFirst, kPauseChosen);
        centred(Tr("Yes"), kMainFirst + 3 * kMainStep, g_confirm_row == 0 ? kPauseChosen : kPauseRow);
        centred(Tr("No"), kMainFirst + 4 * kMainStep, g_confirm_row == 1 ? kPauseChosen : kPauseRow);
    } else {
        int n = 0;
        const MainWords* rows = MainRows(&n);
        const float step = n > 5 ? kMainStepChallenge : kMainStep;
        for (int i = 0; i < n; ++i)
            centred(Tr(rows[i].english), kMainFirst + step * float(i), i == g_main_row ? kPauseChosen : kPauseRow);
    }
    ShowMenuTexts(texts);
}

// The game's main rows shown / hidden - with the challenge's ExitOlympus only in the Challenge of the Gods.
void ShowMainRows(bool show) {
    ShowKeys(g_pause.movie, g_pause.movie.main_rows, show);
    if (g_from_treasures) ShowKeys(g_pause.movie, g_pause.movie.olympus_rows, show);
}

void PassToGame(lifted::Context& c, int state) {
    static const char* const kDigits[] = {"0", "1", "2", "3", "4", "5"};
    std::fprintf(stderr, "[menu] PAUSE: the press to the game (PauseMenu_State %d)\n", state);
    SetVarText(c, g_pause, "PauseMenu_State", kDigits[state]);
    {
        flp::SetVarCall ours;
        ours.instance = g_pv.menu_inst ? g_pv.menu_inst : g_pv.root;
        ours.name = "PauseMenu_State";
        ours.value = kDigits[state];
        g_vars.Note(ours);
    }
    g_pass = kPassPictures;
    g_main_on = false;
    ShowMainRows(false);
    ps2host::SetGameTexts({});
    ps2host::HoldGameInput(false);
}

void MainFrame(lifted::Context& c) {
    if (g_rows_back > 0 && --g_rows_back == 0 && g_pv.menu() == 0 && !g_main_on && MovieValid(g_pause.movie)) {
        ShowMainRows(true);
        std::fprintf(stderr, "[menu] PAUSE: the game's main rows shown again (%zu keyframes)\n",
                     g_pause.movie.main_rows.size());
    }
    if (g_pass > 0) {
        --g_pass;
        return;
    }
    const bool wanted = MainWanted();
    if (wanted && !g_main_on) {
        std::fprintf(stderr, "[menu] PAUSE rows ours (PauseMenu_State %d)\n", g_pv.menu());
        g_main_on = true;
        g_confirm = false;
        g_main_row = MainRowOfState(g_pv.menu());
        ShowMainRows(false);
        ps2host::HoldGameInput(true);
        g_held_before = ps2host::PadMenuHeld();
    } else if (!wanted && g_main_on) {
        std::fprintf(stderr, "[menu] PAUSE rows the game's (menu %d options %d restart %d exit %d)\n", g_pv.menu(),
                     g_pause.row, g_pv.restart(), g_pv.exit());
        g_main_on = false;
        ps2host::SetGameTexts({});
        ps2host::HoldGameInput(false);
        return;
    }
    if (!g_main_on) return;
    const u16 held = ps2host::PadMenuHeld();
    const u16 pressed = u16(held & ~g_held_before);
    g_held_before = held;
    if (g_confirm) {
        if (pressed & 0x0050u) {
            g_confirm_row ^= 1;
            PlaySoundOn(c, g_pause, "SND_MM_NAV_UPDN");
        } else if (pressed & 0x4000u) {
            if (g_confirm_row == 0) {
                PlaySoundOn(c, g_pause, "SND_MM_QUIT_YES");
                std::fprintf(stderr, "[menu] PAUSE: EXIT GAME\n");
                ps2host::QuitGame();
            } else {
                g_confirm = false;
                PlaySoundOn(c, g_pause, "SND_MM_BACK");
            }
        } else if (pressed & 0x1000u) {
            g_confirm = false;
            PlaySoundOn(c, g_pause, "SND_MM_BACK");
        }
    } else if (pressed & 0x0050u) {
        int n = 0;
        MainRows(&n);
        g_main_row = (g_main_row + ((pressed & 0x40u) ? 1 : n - 1)) % n;
        PlaySoundOn(c, g_pause, "SND_MM_NAV_UPDN");
    } else if (pressed & 0x4000u) {
        int n = 0;
        const MainWords* rows = MainRows(&n);
        if (rows[g_main_row].state == 0) {
            PlaySoundOn(c, g_pause, "SND_MM_SELECT");
            g_confirm = true;
            g_confirm_row = 1;
        } else {
            PassToGame(c, rows[g_main_row].state);
            return;
        }
    } else if (pressed & 0x1009u) {
        PassToGame(c, 1);       // Triangle (and Start / Select): the game closes its pause as from Continue
        return;
    }
    DrawMain();
}

// ---- the title's rows ----
// The game's carousel stood at x 185, its row on line ~334 (menu_title2 12-19): our list centred there (his word 12-19:
// the list, but where the carousel was).
// His look 12-19 (4:3): all a little higher, right under the logo's Omega, EXIT GAME above Kratos' shoulder (not into it).
constexpr float kTitleX = 185.0f, kTitleFirst = 246.0f, kTitleStep = 22.5f, kTitleScale = 0.72f,
                kTitleChosenScale = 0.95f;

bool GameOptionsUp();

void DrawTitle() {
    SetMenuSqueeze(ps2host::wide::HorizontalScale(ps2host::WideAspect()));
    std::vector<ps2host::GameText> texts;
    auto centred = [&](const std::string& s, float y, u32 colour, float scale) {
        MenuText(texts, s, kTitleX - MenuTextWidth(s, scale) / 2, y, colour, false, scale);
    };
    if (g_title.confirm()) {
        centred(Tr("Exit Game?"), kTitleFirst, kMenuChosen, kTitleScale);
        centred(Tr("Yes"), kTitleFirst + 3 * kTitleStep, g_title.confirm_row() == 0 ? kMenuChosen : kMenuBlue,
                g_title.confirm_row() == 0 ? kTitleChosenScale : kTitleScale);
        centred(Tr("No"), kTitleFirst + 4 * kTitleStep, g_title.confirm_row() == 1 ? kMenuChosen : kMenuBlue,
                g_title.confirm_row() == 1 ? kTitleChosenScale : kTitleScale);
    } else {
        static const char* const kEnglish[] = {"New Game", "Load Game", "Options", "Treasures", "Exit Game"};   // (his word: Load Game)
        for (int i = 1; i <= 5; ++i) {
            const bool chosen = i == g_title.row();
            centred(Tr(kEnglish[i - 1]), kTitleFirst + kTitleStep * float(i - 1) - (chosen ? 2.0f : 0.0f),
                    chosen ? kMenuChosen : kMenuBlue, chosen ? kTitleChosenScale : kTitleScale);
        }
    }
    ShowMenuTexts(texts);
}

void TitleFrame(lifted::Context& c) {
    if (g_title.pass > 0) {
        --g_title.pass;
        return;
    }
    static const bool enabled = ps2host::Setting("title_rows", "1") != "0";   // probes: the game's own rows
    const bool want = enabled && g_title.up && MovieValid(g_shell.movie) && !GameOptionsUp() && !g_open &&
                      !g_main_on && g_pv.menu() == 0 && g_title.inst;
    if (want && !g_title.on) {
        std::fprintf(stderr, "[menu] TITLE rows ours (ShellMenu_State %d, %zu carousel keys hidden)\n",
                     g_title.game_row, g_shell.movie.title_rows.size());
        g_title.on = true;
        g_title.exit.Start(g_title.game_row - 1);
        ShowKeys(g_shell.movie, g_shell.movie.title_rows, false);
        ShowKeys(g_shell.movie, g_shell.movie.legend, false);     // his word 12-19: no "X = Select" on the main menu
        ps2host::HoldGameInput(true);
        g_held_before = ps2host::PadMenuHeld();
    } else if (!want && g_title.on) {
        std::fprintf(stderr, "[menu] TITLE rows the game's\n");
        g_title.on = false;
        if (g_title.up && MovieValid(g_shell.movie)) ShowKeys(g_shell.movie, g_shell.movie.title_rows, true);
        if (MovieValid(g_shell.movie)) {
            ShowKeys(g_shell.movie, g_shell.movie.legend, true);
            ShowKeys(g_shell.movie, g_shell.movie.title_legend, true);
        }
        ps2host::SetGameTexts({});
        ps2host::HoldGameInput(false);
        return;
    }
    if (!g_title.on) return;
    // (every picture: the game's timeline sets the keys' colours again)
    ShowKeys(g_shell.movie, g_shell.movie.legend, false);
    ShowKeys(g_shell.movie, g_shell.movie.title_legend, false);
    {   // PS2HOST_TITLE_HIDE=name,name (diagnosis): hide those keyframes too while our title rows are up
        static const std::vector<std::string> extra = [] {
            std::vector<std::string> v;
            if (const char* e = std::getenv("PS2HOST_TITLE_HIDE")) {
                std::string t;
                for (const char* q = e;; ++q) {
                    if (*q == ',' || !*q) {
                        if (!t.empty()) v.push_back(t);
                        t.clear();
                        if (!*q) break;
                    } else t += *q;
                }
            }
            return v;
        }();
        for (const std::string& n : extra) ShowKeys(g_shell.movie, flp::KeysNamed(g_shell.movie, n), false);
        // PS2HOST_TITLE_HIDE_EL=timeline:a-b (diagnosis): every keyframe of those elements of that timeline
        static const std::vector<u32> el = [] {
            unsigned t = 0, a = 0, b = 0;
            std::vector<u32> v;
            if (const char* e = std::getenv("PS2HOST_TITLE_HIDE_EL"); e && std::sscanf(e, "%u:%u-%u", &t, &a, &b) == 3)
                v = {t, a, b};
            return v;
        }();
        const u32 tli = el.size() == 3 && el[0] == 999 ? u32(g_shell.movie.timelines.size() - 1) : el.empty() ? 0 : el[0];
        if (el.size() == 3 && tli < g_shell.movie.timelines.size()) {
            const auto& tl = g_shell.movie.timelines[tli];
            static bool told = false;
            if (!told) {
                told = true;
                std::fprintf(stderr, "[menu] timeline %u: %zu elements\n", tli, tl.size());
                for (u32 i = el[1]; i <= el[2] && i < tl.size(); ++i) {
                    std::string kn;
                    for (const Key& k : tl[i]) kn += "|" + k.name + "@" + std::to_string(k.at);
                    std::fprintf(stderr, "[menu] element %u: %zu keys %s\n", i, tl[i].size(), kn.substr(0, 400).c_str());
                }
            }
            for (u32 i = el[1]; i <= el[2] && i < tl.size(); ++i) ShowKeys(g_shell.movie, tl[i], false);
        }
    }
    const u16 held = ps2host::PadMenuHeld();
    const u16 pressed = u16(held & ~g_held_before);
    g_held_before = held;
    using Input = ps2host::menu::ExitRow::Input;
    using Step = ps2host::menu::ExitRow::Step;
    Step step = Step::kNone;
    if (pressed & 0x0050u) step = g_title.exit.Press((pressed & 0x40u) ? Input::kDown : Input::kUp);
    else if (pressed & 0x4000u) step = g_title.exit.Press(Input::kConfirm);
    else if (pressed & 0x1000u) step = g_title.exit.Press(Input::kBack);
    Screen s = g_shell;
    s.inst = g_title.inst;
    if (step == Step::kMoved || step == Step::kAnswer) {
        PlaySoundOn(c, s, "SND_MM_NAV_UPDN");
    } else if (step == Step::kQuit) {
        PlaySoundOn(c, s, "SND_MM_SELECT");
        std::fprintf(stderr, "[menu] TITLE: EXIT GAME\n");
        ps2host::QuitGame();
    } else if (step == Step::kClosed) {
        PlaySoundOn(c, s, "SND_MM_BACK");
    } else if (step == Step::kAsk) {
        PlaySoundOn(c, s, "SND_MM_SELECT");
    } else if (step == Step::kToGame) {
        // The game's Cross acts on its carousel's /:ShellMenu_State: set it to our row, then the press (still held)
        // goes through to the game for a few pictures.
        static const char* const kDigits[] = {"0", "1", "2", "3", "4"};
        const bool set = SetVarText(c, s, "ShellMenu_State", kDigits[g_title.row()]);
        // Into the Treasures (row 3): a game played from there is the Challenge of the Gods (its pause has a fifth row,
        // "back to the treasures"); New Game / Load (rows 0, 1) the story.
        if (g_title.row() == 3) g_from_treasures = true;
        if (g_title.row() <= 1) g_from_treasures = false;
        std::fprintf(stderr, "[menu] TITLE: the press to the game (row %d%s)\n", g_title.row(), set ? "" : ", NOT SET");
        g_title.on = false;
        g_title.pass = kPassPictures;
        ps2host::SetGameTexts({});
        ps2host::HoldGameInput(false);
        return;
    }
    DrawTitle();
}

// ---- ASPECT RATIO = the game's own widescreen (God of War II's way, 12-19) ----
// SetWideScreen 0x1B6208(object, on): the projection's aspect (4/3, 16/9) into 0x331330, 0x2FF9E8 and 0x2FF9B0, the
// option at object +0x29C, the flag 0x29DAC8. The engine's ASPECT RATIO is the one switch (4:3 off, wider on); the
// three aspect words then get the display's shape (16:10, 21:9, 32:9). Every picture: the game sets its options from
// its defaults at a start (0x1B7F40) and clears them at times.
constexpr u32 kGameObject = 0x0029D974u, kWideFlag = 0x0029DAC8u;
constexpr u32 kAspect[] = {0x00331330u, 0x002FF9E8u, 0x002FF9B0u};

u32 GameObject() {
    const u32 object = G32(kGameObject);
    return object && object < 0x02000000u && (object & 3u) == 0 ? object : 0;
}

void WidescreenFrame(lifted::Context& c) {
    const float want_aspect = ps2host::WideAspect();
    const bool want = want_aspect > 1.34f;
    const u32 object = GameObject();
    if (!object) return;
    const bool on = G32(kWideFlag) != 0;
    if (on != want || (want && G32(object + 0x29Cu) == 0)) {
        ps2host::CallGuest(
            c,
            [&](lifted::Context& k) {
                k.r[4] = object;
                k.r[5] = want ? 1u : 0u;
            },
            [](lifted::Context& k) { F_001B6208(k); });
    }
    if (want) {
        u32 bits;
        std::memcpy(&bits, &want_aspect, 4);
        for (u32 a : kAspect)
            if (G32(a) != bits) generated::Write32(a, bits);
    }
}

// SOUND MODE kept between runs (God of War II's issue #11, 12-19): the game takes it from a default at a start
// (0x1B7F40: +0x2A8 from 0x29D08C) - ours is the ini key sound_mode (mono / stereo / surround), written when the
// player changes it on our page, given back through the game's own setter 0x1B62B0 whenever the object holds another.
int SoundModeWanted() {
    const std::string mode = ps2host::Setting("sound_mode");
    return mode == "mono" ? 0 : mode == "stereo" ? 1 : mode == "surround" ? 2 : -1;
}
void SoundModeFrame(lifted::Context& c) {
    const int want = SoundModeWanted();
    if (want < 0) return;
    const u32 object = GameObject();
    if (!object) return;
    const u32 had = G32(object + 0x2A8u);
    if (had == u32(want)) return;
    std::fprintf(stderr, "[menu] SOUND MODE %d (sound_mode) given back - the game had %u\n", want, unsigned(had));
    ps2host::CallGuest(
        c,
        [&](lifted::Context& k) {
            k.r[4] = object;
            k.r[5] = u32(want);
        },
        [](lifted::Context& k) { F_001B62B0(k); });
}

// ---- LANGUAGE: the game's five (the EU disc: R_PERMF/G/I/S/U, voices VA1-VA4) ----
struct GameLanguage {
    const char* code;
    const char* name;
    int id;
};
constexpr GameLanguage kLanguages[] = {{"en", "English", 7},
                                       {"fr", "Fran\xC3\xA7" "ais", 1},
                                       {"de", "Deutsch", 2},
                                       {"it", "Italiano", 3},
                                       {"es", "Espa\xC3\xB1ol", 6}};

#include "options_game.inc"

}  // namespace

int GameLanguageId() {
    const std::string v = ps2host::Setting("game_language", "");
    for (const auto& l : kLanguages)
        if (v == l.code) return l.id;
    return 0;
}

void TakeSettingsAtStart() {
    g_language_at_start = ps2host::Setting("game_language", "");
    opt::AddRestartKey("game_language", [] { return ps2host::Setting("game_language", ""); });
    ApplyShadows();
    // (USE GOW II CONTROLS: nothing at start - overrides.cpp Gow2Controls and SwapShoulderLabels read the line each
    // picture.)
}

// The boot's language (0x1BF2B0, called once from 0x21D288): the console's mapped to the game's id, then
// SetLanguage 0x1BF250 - with a LANGUAGE chosen, that one instead (texts, voices, the shell: all loaded after).
void BootLanguage(lifted::Context& c) {
    const int id = GameLanguageId();
    if (id <= 0) {
        F_001BF2B0(c);
        return;
    }
    std::fprintf(stderr, "[menu] LANGUAGE %s (game id %d) at boot\n", ps2host::Setting("game_language", "").c_str(), id);
    c.r[4] = u64(id);
    F_001BF250(c);
}

void OnMenuSetVar(lifted::Context& c) {
    g_movie_seen.store(true, std::memory_order_relaxed);
    const flp::SetVarCall call = flp::DecodeSetVar(c);
    flp::LogSetVar(call);                   // log_setvar=1: every variable the game sets
    if (static const bool ra_log = std::getenv("PS2HOST_SETVAR_RA") != nullptr; ra_log) {
        // (diagnosis: who sets it - ra and the code-like words on the stack, the caller chain's return addresses)
        std::string chain;
        const u32 sp = u32(c.r[29]);
        int n = 0;
        for (u32 o = 0; o < 0x400u && n < 10; o += 4) {
            const u32 v = G32(sp + o);
            if (v >= 0x00100000u && v < 0x00300000u && !(v & 3u)) {
                char b[16];
                std::snprintf(b, sizeof b, " %06X", v);
                chain += b;
                ++n;
            }
        }
        std::fprintf(stderr, "[setvar-ra] frame %llu \"%s\" ra %06X stack%s\n",
                     (unsigned long long)ps2host::GuestFrame(), call.name.c_str(), u32(c.r[31]), chain.c_str());
    }
    NoteText(call.root + call.name, u32(c.r[5]));
    if (call.type == g_calls.string_type) NoteText(call.value, u32(c.r[7]));
    const u32 inst = call.instance;
    const std::string& bare = call.name;
    const std::string& value = call.value;
    {
        const flp::VarTracker::Change t = g_vars.Note(call);
        if (t.index >= 0 && !call.rooted && bare == "PauseMenu_State") g_pv.root = inst;
        if (call.rooted && bare == "PauseMenu_State" && std::atoi(value.c_str()) >= 1 && inst) g_pv.menu_inst = inst;
    }
    for (Screen* s : {&g_shell, &g_pause}) {
        if (bare != s->state) continue;
        s->row = std::atoi(value.c_str());
        s->inst = inst;
        if (s->row == 1) g_go_want = s;
        g_calls.string_type = call.type;
        if (!MovieValid(s->movie)) {
            s->movie = Movie{};
            FindMovie(*s);
            std::fprintf(stderr, "[menu] %s movie at %08X, %zu keyframes to hide, %zu row keyframes, colour %u\n",
                         s->state, s->movie.base, s->movie.hide.size(), s->movie.rows.size(),
                         unsigned(s->movie.transparent));
        }
        if (s->movie.base) ShowKeys(s->movie, s->movie.hide, false);
    }
    // Which side the game is on (HUD EDGES' gate): the shell's variables vs the in-game movie's (PauseOptions_State
    // is set as play starts).
    if (bare.rfind("Shell", 0) == 0) g_in_shell = true;
    else if (bare.rfind("Pause", 0) == 0) g_in_shell = false;
    if (bare == "ShellMenu_State") {
        g_title.game_row = std::atoi(value.c_str());
        g_title.seen_row = true;
        g_title.inst = inst;
        if (!MovieValid(g_shell.movie)) {
            g_shell.movie = Movie{};
            FindMovie(g_shell);
            std::fprintf(stderr, "[menu] title: shell movie at %08X, %zu carousel keyframes\n", g_shell.movie.base,
                         g_shell.movie.title_rows.size());
        }
    } else if (bare == "EnableButton") {
        if (std::atoi(value.c_str()) == 0) {
            g_title.up = false;
            g_title.seen_row = false;
        } else {
            g_title.up = g_title.seen_row;
        }
    }
    if (bare == "PauseMenu_State" && !MovieValid(g_pause.movie)) {
        g_pause.movie = Movie{};
        if (FindMovie(g_pause)) g_pause.inst = inst;
        std::fprintf(stderr, "[menu] pause movie at %08X, %zu main row keyframes, %zu row keyframes\n",
                     g_pause.movie.base, g_pause.movie.main_rows.size(), g_pause.movie.rows.size());
    }
    if (bare == "PauseMenu_State" && MovieValid(g_pause.movie) && std::atoi(value.c_str()) != 3)
        ShowMainRows(false);
    if (bare == "PauseMenu_State") g_rows_back = std::atoi(value.c_str()) == 0 ? 60 : 0;
    F_00144C30(c);
    PauseMovieLog(call);
}

void RegisterOptionsPage() {
    // The game's own wide picture: wide whenever its widescreen is on, but for the 4:3 movies (between bars, or
    // stretched with STRETCH CUTSCENES).
    // The start-up screen ("Sony Computer Entertainment Europe presents" - his look 12-19: stretched) is a picture
    // the game loads into the frame buffer whole (PATH3, no primitives to place: runs sony4/sony5): 4:3 between bars
    // until the game's first menu variable, as a movie.
    ps2host::SetWidescreen([] {
        return g_movie_seen.load(std::memory_order_relaxed) &&
               ps2host::wide::WideRule(G32(kWideFlag) != 0, MoviePlaying(), ps2host::SettingOn("stretch_cutscenes", false));
    });
    // CUTSCENE ASPECT RATIO on DISPLAY (GoW II's line): the in-engine scenes in a shape of their own.
    ps2host::SetEngineCutscene([] { return EngineScene(); });
    // God of War's buttons on its menus: Cross chooses, Triangle goes back; Square resets a line to its default.
    opt::SetButtons(0x4000u, 0x1000u, 0x8000u);
    ps2host::SetControlsLook(ControlsLook);
    ps2host::Override(0x001BF2B0u, BootLanguage, "boot language: the LANGUAGE row's choice (game_language) or the console's");
    // FRAME RATE on PERFORMANCE (God of War II's line): the game's logic rate, logic_hz - at the next start.
    opt::PortLine rate;
    rate.page = opt::kRate;
    rate.label = "FRAME RATE";
    rate.values = {"60", "120"};
    rate.get = [] { return ps2host::Setting("logic_hz", "60") == "120" ? std::string("120") : std::string("60"); };
    rate.step = [](int) { ps2host::SetSetting("logic_hz", ps2host::Setting("logic_hz", "60") == "120" ? "60" : "120"); };
    rate.reset = [] { ps2host::SetSetting("logic_hz", "60"); };
    rate.restart = true;
    opt::AddPortLine(rate);
    // VU FLOAT on OPTION-P (God of War II's line; game.json vu_float_option: both VU1 code variants in the exe).
    opt::PortLine vu_float;
    vu_float.page = opt::kOptionP;
    vu_float.label = "VU FLOAT";
    vu_float.values = {"FAST", "EXACT"};
    vu_float.get = [] {
        return ps2host::Setting("vu_float", "fast") == "exact" ? std::string("EXACT") : std::string("FAST");
    };
    vu_float.step = [](int) {
        ps2host::SetSetting("vu_float", ps2host::Setting("vu_float", "fast") == "exact" ? "fast" : "exact");
    };
    vu_float.reset = [] { ps2host::SetSetting("vu_float", "fast"); };
    vu_float.restart = true;
    opt::AddPortLine(vu_float);
    // GAME ENHANCEMENTS: SKIP CUTSCENES (overrides.cpp SetMovieSkippable), BETTER / NATURAL SHADOWS (options_game.inc
    // ApplyShadows, 12-20) and BLOOD STAYS (overrides.cpp KeepBlood, 12-20) work; the rest are God of War II's lines as
    // PLACEHOLDERS (the maintainer's word 12-19: the enhancements as placeholders first - built one by one later): their
    // ini keys are kept, nothing reads them yet.
    // USE GOW II CONTROLS first (his word 12-20: "die erste option, direkt vor skip cutscenes"; overrides.cpp
    // Gow2Controls).
    opt::AddPortLine(EnhancementLine("GOW II CONTROLS", "gow2_controls"));   // (his word 14:20: not "USE ...")
    opt::AddPortLine(EnhancementLine("SKIP CUTSCENES", "skip_cutscenes"));
    for (const auto& [label, key] : {std::pair<const char*, const char*>{"BETTER SHADOWS", "better_shadows"},
                                     {"NATURAL SHADOWS", "natural_shadows"},
                                     {"BLOOD STAYS", "blood_stays"}})
        opt::AddPortLine(EnhancementLine(label, key));
    // AUTO QTE (his word 12-20 15:55; overrides.cpp AutoQte): the button prompts - OFF the original, ON any button counts
    // as the asked one, AUTO it comes by itself and the prompts are out. At once.
    opt::PortLine qte;
    qte.page = opt::kEnhance;
    qte.label = "AUTO QTE";
    qte.values = {"OFF", "ON", "AUTO"};
    qte.get = [] {
        const std::string v = ps2host::Setting("auto_qte", "off");
        return v == "auto" ? std::string("AUTO") : v == "on" ? std::string("ON") : std::string("OFF");
    };
    qte.step = [](int dir) {
        static const char* const kKeys[] = {"off", "on", "auto"};
        const std::string v = ps2host::Setting("auto_qte", "off");
        const int at = v == "auto" ? 2 : v == "on" ? 1 : 0;
        ps2host::SetSetting("auto_qte", kKeys[(at + (dir < 0 ? 2 : 1)) % 3]);
    };
    qte.reset = [] { ps2host::SetSetting("auto_qte", "off"); };
    opt::AddPortLine(qte);
    // CIRCLE MASH (God of War II's line, his word 12-20 15:40 "integrieren"; overrides.cpp CircleMash): the mash
    // prompts (11 the R2 mash - Circle with GOW II CONTROLS -, 10 the Circle mash) - OFF the original, ON one press
    // does it (the game's plain Circle over Kratos - his word 15:43), AUTO no press and no prompt (overrides.cpp
    // PromptFor). At once.
    opt::PortLine mash;
    mash.page = opt::kEnhance;
    mash.label = "CIRCLE MASH";
    mash.values = {"OFF", "ON", "AUTO"};
    mash.get = [] {
        const std::string v = ps2host::Setting("one_press_mash", "off");
        return v == "auto" ? std::string("AUTO") : v == "on" ? std::string("ON") : std::string("OFF");
    };
    mash.step = [](int dir) {
        static const char* const kKeys[] = {"off", "on", "auto"};
        const std::string v = ps2host::Setting("one_press_mash", "off");
        const int at = v == "auto" ? 2 : v == "on" ? 1 : 0;
        ps2host::SetSetting("one_press_mash", kKeys[(at + (dir < 0 ? 2 : 1)) % 3]);
    };
    mash.reset = [] { ps2host::SetSetting("one_press_mash", "off"); };
    opt::AddPortLine(mash);
    for (const auto& [label, key] : {std::pair<const char*, const char*>{"ONE PRESS CHESTS", "one_press_hold"},
                                     {"NO KICK CHARGE", "instant_kick"}})
        opt::AddPortLine(EnhancementLine(label, key));
    // LANGUAGE and BUTTON MAPPING are rows of our OPTIONS (Language, Controls), not Recomp Options' top page.
    opt::SetTopLines(false, false);
    // The game's "Sound Mode: Surround" out as 5.1 on a 5.1 device (God of War II's bridge): object +0x2A8 == 2.
    ps2host::SetSurroundSource([]() -> bool {
        const u32 object = GameObject();
        return object && G32(object + 0x2A8u) == 2;
    });
}

void OptionsPageFrame(lifted::Context& c) {
    SwapShoulderLabels();      // USE GOW II CONTROLS: the prompts' "R2" as "R1" (a loaded movie's, at the line's change)
    // The UI filter's state for this picture (ui_centre.cpp): HUD EDGES in play only (no shell movie, no pause or
    // OPTIONS, no movie); the title logo's lift while our title rows are up (the maintainer's word 12-19: the logo a little higher;
    // title_logo_lift=lines, default 36 = what the rows went up by 12-19 (282 -> 246): everything a little higher, with the
    // first list's gap to the logo back).
    {
        static const float lift = float(std::atof(ps2host::Setting("title_logo_lift", "36").c_str()));
        // (The shell movie stays in RAM in play - MovieValid is no mark, run he329b: the last set-variable's side is.)
        const bool shell = g_in_shell && MovieValid(g_shell.movie);
        const int psm = g_vars.Value(kVarPsm);
        // ...and 6 pictures past its close: the game says 0 while it still fades the screen out (the maintainer's look 12-19:
        // on closing the elements were seen shifted for a moment; run close169b: closed at 4936, the
        // screen drawn to ~4942, black at 4943, play from 4947).
        static unsigned long long start_last = 0;
        const unsigned long long now_frame = ps2host::GuestFrame();
        // Past Select's pause (PSMPause_Check 4; Start's screens are 1..3) 2 pictures only: the world is drawn again 3
        // pictures after its close (the maintainer's F12 4546 12-19: the pause menu breaking apart as it closed; run
        // selc2: closed at 4886, the world from 4889 - inside the hold every PATH1 vertex counted as the UI's and the
        // world went into the 4:3 middle).
        static int start_psm = 0;
        if (!shell && psm >= 1 && psm <= 4) {
            start_last = now_frame;
            start_psm = psm;
        }
        const bool start_screen = !shell && start_last &&
                                  ((psm >= 1 && psm <= 4) || now_frame - start_last <= (start_psm == 4 ? 2u : 6u));
        // (!g_in_shell: before the title too - the start-up had HUD EDGES on, his session 12-19)
        // ...and only while the sword HUD is drawn (the maintainer's F12 9460 / 10722 12-19: the game over screen torn apart -
        // YOU ARE DEAD has no menu variable of its own; DEAD and the corners went to the edges). Without the HUD the
        // 2D stays a 4:3 composition in the middle.
        // In play (0x29DBB4 = 3, EngineScene's note below) the HUD's fade no mark: standing still it fades and the
        // R2 prompt / helmet jumped between the edge and 4:3's place (his F12 2953 / 3222 / 3406 12-19, "r2 springt
        // hin und her"); YOU ARE DEAD by its menu's variables (DeadMenu_State / _Event - to be seen at a death).
        const bool in_play = G32(0x0029DBB4u) == 3u;
        const bool dead = g_vars.Value(kVarDeadState) != 0 || g_vars.Value(kVarDeadEvent) != 0;
        // HUD EDGES the other way round (his word 12-20, "an der basis für alles"): ON in the game, OFF only on the
        // screens known not to be play - the shell, a Start screen, the pause, ours, a movie, YOU ARE DEAD (and a
        // screen laid over play with an opaque black: ui_centre.cpp's cover rule). Before, ON needed proof of play
        // (0x29DBB4 = 3, else the sword HUD drawn in the last 4 pictures): the Challenge of the Gods keeps 0x29DBB4 at
        // 0 (his icon session 12-20, run_20261220_175919: 0 from 15794 to 28991 through two challenges), so there
        // HUD EDGES followed the HUD's fade and the hourglass jumped between the edge and 4:3's place.
        // "In the game": the sword HUD drawn (or 0x29DBB4 = 3) once since the shell - not the boot's screens before
        // the title (his session 12-19: the start-up had HUD EDGES on).
        // A movie draws no GS frames, so the bridge never publishes the empty list: the last picture's icons stayed on
        // it (his session 12-20 19:08, F12 frame 4608: the mash disc's B over the next FMV). Cleared while one plays.
        if (MoviePlaying()) ps2host::prompts::PublishSymbols({});
        SetMenuOverPlay(!shell && (start_screen || g_pv.menu() != 0 || g_open != nullptr));
        static bool in_game = false;
        if (g_in_shell) in_game = false;
        if (!g_in_shell && (in_play || HudDrawnRecently())) in_game = true;
        const bool hud = in_game && !g_in_shell && !start_screen && g_pv.menu() == 0 && !g_open && !MoviePlaying() &&
                         !dead;
        static int told = -1;
        if (int(hud) != told) {
            told = int(hud);
            std::fprintf(stderr, "[ui] HUD EDGES %s (shell movie %d, PauseMenu_State %d, ours open %d, movie %d)\n",
                         hud ? "on" : "off", int(shell), g_pv.menu(), int(g_open != nullptr), int(MoviePlaying()));
        }
        // A button prompt up (the HUD object *0x29D974 +0x156C, the prompt shown; overrides.cpp ShownPrompt): at the
        // edge also with HUD EDGES off (ui_centre.cpp g_prompt).
        const u32 hud_object = G32(0x0029D974u);
        const bool prompt = !shell && !g_open && hud_object >= 0x00100000u && hud_object < 0x02000000u &&
                            s32(G32(hud_object + 0x156Cu)) >= 0;
        SetUiFrameState(hud, shell ? lift : 0.0f, start_screen, prompt);
        // An in-engine scene (CUTSCENE ASPECT RATIO, GoW II's way, 12-19): the game started (past the shell),
        // its HUD not drawn, no menu or Start screen - nor in the 150 pictures after one (the HUD fades back in) - no
        // movie (those are 4:3 PSS of their own).
        static unsigned long long menu_seen = 0;
        const bool menu_up = g_open || g_pv.menu() != 0 || (psm >= 1 && psm <= 8) || start_screen;
        if (menu_up) menu_seen = now_frame;
        // ...and the game not in play: 0x29DBB4 is 3 in play - standing still too, the HUD faded (the maintainer's session 12-19:
        // the water shifted - idle play counted as a scene; RAM dumps rd1 / recb1: 3 from play's first picture
        // on through his whole idle session, 0 in the opening's scenes and while loading). Mid-level scenes: not seen
        // yet (GoW II's lesson: key on the game's state, not on drawing).
        const u32 play_state = G32(0x0029DBB4u);
        const bool scene = g_movie_seen.load(std::memory_order_relaxed) && !g_in_shell && !HudDrawnRecently() &&
                           !menu_up && now_frame - menu_seen > 150 && !MoviePlaying() && play_state != 3u;
        if (scene != g_engine_scene.load(std::memory_order_relaxed))
            std::fprintf(stderr, "[menu] in-engine scene %d at picture %llu (hud %d psm %d pause %d play state %u)\n",
                         int(scene), now_frame, int(HudDrawnRecently()), psm, g_pv.menu(), play_state);
        {   // (every change of the play state logged: mid-level scenes in his sessions)
            static u32 told_state = 0xFFFFFFFFu;
            if (play_state != told_state) {
                std::fprintf(stderr, "[menu] play state %u at picture %llu\n", play_state, now_frame);
                told_state = play_state;
            }
        }
        g_engine_scene.store(scene, std::memory_order_relaxed);   // (the whole shell: tied to our rows it jumped at their fades - his look 12-19)
    }
    WidescreenFrame(c);
    SoundModeFrame(c);
    if (g_go_want) {
        Screen* want = g_go_want;
        g_go_want = nullptr;
        if (!g_go && !g_open && MovieValid(want->movie)) {
            std::fprintf(stderr, "[menu] OPTIONS (%s): ours\n", want->state);
            GoOpen(*want, g_go_return_controls ? kGControls : kGTop, 0);
            g_go_return_controls = false;
            g_pass = 0;
        }
    }
    static std::uint64_t prompts_seen = 0;
    if (const std::uint64_t now = ps2host::prompts::Generation(); now != prompts_seen) {
        prompts_seen = now;
        if (g_open && opt::IsOpen()) Draw();
        else if (g_go && !ps2host::PcPanelOpen()) DrawGameOptions();
    }
    if (!g_open) {
        if (g_go) {
            GoFrame(c);
        } else {
            MainFrame(c);
            TitleFrame(c);
        }
        return;
    }
    Screen& s = *g_open;
    if (!MovieValid(s.movie)) {
        opt::Close();
        g_open = nullptr;
        g_go = nullptr;
        g_main_on = false;
        ps2host::SetGameTexts({});
        ps2host::HoldGameInput(false);
        return;
    }
    const u16 held = ps2host::PadMenuHeld();
    const u16 pressed = u16(held & ~g_held_before);
    g_held_before = held;
    opt::Input(held, pressed, [&](opt::Sound snd) {
        PlaySoundOn(c, s, snd == opt::Sound::kMove ? "SND_MM_NAV_UPDN" : "SND_MM_SELECT");
    });
    if (!opt::IsOpen()) {
        // Back from Recomp Options' top page: on our OPTIONS, its row, the game still held.
        PlaySoundOn(c, s, "SND_MM_BACK");
        g_open = nullptr;
        g_held_before = held;
        if (g_go) {
            g_go_page = kGTop;
            g_go_row = kTopRecompRow;
            DrawGameOptions();
        } else {
            ps2host::SetGameTexts({});
        }
        return;
    }
    Draw();
}

bool MenuMovieSeen() { return g_movie_seen.load(std::memory_order_relaxed); }
bool MenuInShell() { return g_in_shell; }
bool EngineScene() { return g_engine_scene.load(std::memory_order_relaxed); }

}  // namespace gow1
