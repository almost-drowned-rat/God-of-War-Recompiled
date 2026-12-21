// ---- the game's OPTIONS, ours (his spec 2026-12-19, God of War II's design): the same pages on the title and in the
// pause ----
// (Included by options_page.cpp inside its unnamed namespace: it uses that file's movie helpers.)
// OPTIONS: Sound Options >, Controls >, Recomp Options >, Language. SOUND OPTIONS: Music Volume, SFX Volume, Sound
// Mode. CONTROLS: Controller Display > (the game's page), Vibration, Button Mapping > (the engine's page). Gone (his
// word): Wide Screen (the engine's ASPECT RATIO), Soften (the engine's picture), Return to Main Menu (Triangle goes
// back; Square sets a line to its default).
// The game's options are ints in its game object (*0x29D974): +0x290 music volume 0-10, +0x294 SFX volume 0-10,
// +0x298 vibration 0/1, +0x2A8 sound mode 0-2 - set through the game's own setters (the movies' handlers MusicVolume
// / SoundVolume 0x1B5F08 clamp to 0..10 and call them: 0x1B6168 music, 0x1B61A8 SFX, 0x1B61E8 vibration, 0x1B62B0
// sound mode), so whatever the game does on a change still happens.
// kGRestart: RESTART NEEDED (as God of War II: leaving OPTIONS while a start-only setting - LANGUAGE, FRAME RATE,
// VU FLOAT - differs from how this run began asks RESTART NOW / LATER).
// (The setters are declared at the top of options_page.cpp, outside the namespace.)

enum GPage { kGTop, kGSound, kGControls, kGRestart };
constexpr int kTopRecompRow = 2;    // RECOMP OPTIONS' row on the top page (GLines' kTop)
enum class GKind { kValue, kBar, kPage, kLanguage, kGamePage, kRecomp, kMapping, kRestartNow, kRestartLater };
struct GLine {
    GKind kind;
    const char* english;
    void (*setter)(lifted::Context&);   // kValue / kBar: the game's setter (object, value)
    u32 field;              // its place in the game object
    int count;              // kValue: values 0 .. count-1; kBar: 0 .. count
    int dflt;               // the game's default: volumes 10, vibration on, Surround (its sound start-up 0x174AD4 sets
                            // mode 2; 0x1B7F40 only mirrors the live state into the object)
    const char* const* values;
    int page;               // kPage: which
};
constexpr const char* kModes[] = {"Mono", "Stereo", "Surround"};
constexpr const char* kOnOff[] = {"Off", "On"};
const std::vector<GLine>& GLines(int page) {
    static const std::vector<GLine> kTop = {
        {GKind::kPage, "Sound Options", nullptr, 0, 0, 0, nullptr, kGSound},
        {GKind::kPage, "Controls", nullptr, 0, 0, 0, nullptr, kGControls},
        {GKind::kRecomp, "Recomp Options", nullptr, 0, 0, 0, nullptr, 0},
        {GKind::kLanguage, "Language:", nullptr, 0, 0, 0, nullptr, 0}};
    static const std::vector<GLine> kSound = {
        {GKind::kBar, "Music Volume", F_001B6168, 0x290, 10, 10, nullptr, 0},
        {GKind::kBar, "SFX Volume", F_001B61A8, 0x294, 10, 10, nullptr, 0},
        {GKind::kValue, "Sound Mode:", F_001B62B0, 0x2A8, 3, 2, kModes, 0}};
    static const std::vector<GLine> kControls = {
        {GKind::kGamePage, "Controller Display", nullptr, 0, 0, 0, nullptr, 0},
        {GKind::kValue, "Vibration:", F_001B61E8, 0x298, 2, 1, kOnOff, 0},
        {GKind::kMapping, "Button Mapping", nullptr, 0, 0, 0, nullptr, 0}};
    static const std::vector<GLine> kRestart = {
        {GKind::kRestartNow, "Restart Now", nullptr, 0, 0, 0, nullptr, 0},
        {GKind::kRestartLater, "Later", nullptr, 0, 0, 0, nullptr, 0}};
    return page == kGSound ? kSound : page == kGControls ? kControls : page == kGRestart ? kRestart : kTop;
}
const char* GPageName(int page) {
    return page == kGSound ? "Sound Options" : page == kGControls ? "Controls" : page == kGRestart ? "Restart Needed" : "";
}

Screen* g_go = nullptr;     // the screen our OPTIONS stand on (nullptr: none)
int g_go_page = kGTop, g_go_row = 0;
bool g_go_away = false;     // on a page of the game's (Controller Display) or leaving: back when it sets its row 1
bool g_go_return_controls = false;   // back from Controller Display: on CONTROLS
std::string g_language_at_start;     // LANGUAGE as this run began

int GameOption(const GLine& l) {
    const u32 object = GameObject();
    return object ? int(G32(object + l.field)) : l.dflt;
}

void SetGameOption(lifted::Context& c, const GLine& l, int v) {
    const u32 object = GameObject();
    if (!object || !l.setter) return;
    ps2host::CallGuest(
        c,
        [&](lifted::Context& k) {
            k.r[4] = object;
            k.r[5] = u64(u32(v));
        },
        l.setter);
    // SOUND MODE kept between runs (SoundModeFrame gives it back after the game's start defaults).
    if (l.setter == F_001B62B0) {
        static const char* const kKeys[] = {"mono", "stereo", "surround"};
        ps2host::SetSetting("sound_mode", kKeys[std::clamp(v, 0, 2)]);
        std::fprintf(stderr, "[menu] SOUND MODE %d chosen (sound_mode %s)\n", v, kKeys[std::clamp(v, 0, 2)]);
    }
}

std::string LanguageValue() {
    const std::string v = ps2host::Setting("game_language", "");
    for (const auto& l : kLanguages)
        if (v == l.code) return MenuTextCovers(l.name) ? std::string(l.name) : std::string(l.code);
    return Tr("System");
}

void StepLanguage(int step) {
    const std::string v = ps2host::Setting("game_language", "");
    const int n = int(sizeof kLanguages / sizeof kLanguages[0]);
    int i = -1;     // -1: System
    for (int k = 0; k < n; ++k)
        if (v == kLanguages[k].code) i = k;
    i = (i + 1 + step + (n + 1)) % (n + 1) - 1;
    ps2host::SetSetting("game_language", i < 0 ? std::string() : std::string(kLanguages[i].code));
}

std::string GValueWords(const GLine& l) {
    if (l.kind == GKind::kLanguage) return LanguageValue();
    if (l.kind != GKind::kValue) return "";
    return Tr(l.values[std::clamp(GameOption(l), 0, l.count - 1)]);
}

void DrawBar(std::vector<ps2host::GameText>& out, float right, float y, int v, int max, u32 colour) {
    // God of War II's volume bar: a thin line from the left to the value, its end a short upright.
    constexpr float kLength = 88.0f;
    const float left = right - kLength;
    const float to = left + kLength * float(v) / float(max);
    const u32 w = 96, h = 12;
    std::vector<u8> mask(std::size_t(w) * h, 0);
    for (u32 x = 0; x < w; ++x) {
        const float fx = left + (kLength + 2.0f) * float(x) / float(w);
        for (u32 yy = 5; yy < 7; ++yy) mask[yy * w + x] = fx <= to ? 255 : 70;
        if (std::fabs(fx - to) < 1.2f)
            for (u32 yy = 1; yy < 11; ++yy) mask[yy * w + x] = 255;
    }
    ps2host::GameText g;
    g.mask = std::move(mask);
    g.mask_w = w;
    g.mask_h = h;
    g.x = left / 512.0f;
    g.y = (y + 2.0f) / 512.0f;
    g.width = (kLength + 2.0f) / 512.0f;
    g.height = float(h) / 512.0f;
    g.colour = colour;
    out.push_back(std::move(g));
}

bool GameOptionsUp() { return g_go != nullptr; }

bool LanguageChanged() { return ps2host::Setting("game_language", "") != g_language_at_start; }
bool RestartChanged() { return opt::RestartNeeded(); }

void DrawGameOptions() {
    const Screen& s = *g_go;
    SetMenuSqueeze(ps2host::wide::HorizontalScale(ps2host::WideAspect()));
    std::vector<ps2host::GameText> texts;
    const bool pause = s.pause;
    const u32 row_colour = pause ? kPauseRow : kMenuBlue, chosen = pause ? kPauseChosen : kMenuChosen;
    float y = kFirstRow;
    if (g_go_page != kGTop) {   // a sub page's name in the first row's place (the top page: the game's own OPTIONS title)
        MenuText(texts, Tr(GPageName(g_go_page)), kLeft, y, kMenuGold);
        y += kRowStep;
    }
    const std::vector<GLine>& lines = GLines(g_go_page);
    for (int i = 0; i < int(lines.size()); ++i, y += kRowStep) {
        const GLine& l = lines[std::size_t(i)];
        const u32 colour = i == g_go_row ? chosen : row_colour;
        MenuText(texts, Tr(l.english), kLeft, y, colour);
        if (l.kind == GKind::kBar)
            DrawBar(texts, kRight, y, std::clamp(GameOption(l), 0, l.count), l.count, colour);
        else if (l.kind == GKind::kValue || l.kind == GKind::kLanguage)
            MenuText(texts, GValueWords(l), kRight, y, colour, true);
    }
    if ((g_go_page == kGTop || g_go_page == kGRestart) && RestartChanged())
        MenuText(texts, Tr(LanguageChanged() ? "Language: at the next start" : "Changes take effect at the next start"),
                 kLeft, y + 0.5f * kRowStep, kMenuGold);
    MenuLegend(texts, {{0x4000u, Tr("Select")}, {0x1000u, Tr("Back")}, {0x8000u, Tr("Default")}}, kLegendY, chosen);
    ShowMenuTexts(texts);
}

// CONTROLS > BUTTON MAPPING in the game's look (God of War II's): the engine keeps the page's logic and hands us its
// lines, drawn as our OPTIONS rows.
void ControlsLook(bool open, const std::vector<ps2host::ControlsLine>& lines, int row) {
    if (!open) {
        if (g_go) DrawGameOptions();
        else ps2host::SetGameTexts({});
        return;
    }
    const bool pause = g_go && g_go->pause;
    SetMenuSqueeze(ps2host::wide::HorizontalScale(ps2host::WideAspect()));
    std::vector<ps2host::GameText> texts;
    MenuText(texts, Tr("Button Mapping"), kLeft, kFirstRow, kMenuGold);   // (its own row's name; the rows below stay English)
    const u32 row_colour = pause ? kPauseRow : kMenuBlue, chosen = pause ? kPauseChosen : kMenuChosen;
    constexpr u32 kDoubled = 0xC85048;
    constexpr int kShown = kRowsShown - 1;
    const int n = int(lines.size());
    const int first = std::clamp(row - kShown / 2, 0, std::max(0, n - kShown));
    for (int i = first; i < n && i < first + kShown; ++i) {
        const ps2host::ControlsLine& l = lines[std::size_t(i)];
        const float y = kFirstRow + kRowStep * float(1 + i - first);
        const u32 colour = i == row ? chosen : row_colour;
        MenuText(texts, TitleWords(l.label) + (l.value.empty() ? "" : ":"), kLeft, y, colour);
        int bound = 0, drawable = 0;
        for (int k = 0; k < 2; ++k)
            if (l.icons[k] || l.pad_inputs[k] >= 0) {
                ++bound;
                if (l.icons[k] || (l.pad_inputs[k] >= 12 && l.pad_inputs[k] <= 15)) ++drawable;
            }
        if (bound && drawable == bound && !l.capture && !l.doubled) {
            constexpr float kSize = 17.0f, kStep = 30.0f;
            float x = kRight - kSize * 0.8f * MenuSqueeze();
            for (int k = 1; k >= 0; --k) {
                if (!l.icons[k] && l.pad_inputs[k] < 0) continue;
                if (l.icons[k]) MenuIcon(texts, *l.icons[k], x, y + 5.0f, kSize);
                else MenuButton(texts, 1u << l.pad_inputs[k], x, y + 5.0f, kSize);
                x -= kStep * MenuSqueeze();
            }
        } else if (!l.value.empty())
            MenuText(texts, TitleWords(l.value), kRight, y, l.capture ? kMenuGold : l.doubled ? kDoubled : colour,
                     true);
    }
    MenuLegend(texts, {{0x4000u, "Select"}, {0x1000u, "Back"}}, kLegendY, chosen);
    ShowMenuTexts(texts);
}

void GoSound(lifted::Context& c, const char* sound) { PlaySoundOn(c, *g_go, sound); }

void GoOpen(Screen& s, int page, int row) {
    g_main_on = false;
    opt::NoteRestartBaseline();
    g_go = &s;
    g_go_page = page;
    g_go_row = row;
    g_go_away = false;
    ShowKeys(s.movie, s.movie.rows, false);
    ShowKeys(s.movie, s.movie.hide, false);
    ShowKeys(s.movie, s.movie.legend, false);      // the game's legend: ours instead
    ps2host::HoldGameInput(true);
    g_held_before = ps2host::PadMenuHeld();
    DrawGameOptions();
}

void GoClose() {
    if (!g_go) return;
    std::fprintf(stderr, "[menu] OPTIONS (%s): ours off\n", g_go->state);
    if (MovieValid(g_go->movie)) ShowKeys(g_go->movie, g_go->movie.legend, true);
    ps2host::SetGameTexts({});
    g_go = nullptr;
}

// Leaves the OPTIONS screen the game's way: the pause - its options row back to 1 and Triangle passed on; the title -
// row 9 (its Return to Main Menu) and the Cross passed on (the game's own handler then goes to its main rows).
void GoLeave(lifted::Context& c) {
    Screen& s = *g_go;
    GoSound(c, "SND_MM_BACK");
    GoClose();
    g_go_away = true;
    if (s.pause) {
        SetVarText(c, s, "PauseOptions_State", "1");
    } else {
        SetVarText(c, s, "ShellOptions_State", "9");
        if (!GotoLabel(c, s.movie, s.inst, "OptionOff"))
            std::fprintf(stderr, "[menu] OPTIONS: no OptionOff label - the press goes to the game on row 9\n");
    }
    g_pass = kPassPictures;
    ps2host::HoldGameInput(false);
}

// Controller Display: the game's own page (row 7 and the Cross passed on); its way back sets the row 1 again - our
// CONTROLS come back then.
void GoControllerPage(lifted::Context& c) {
    Screen& s = *g_go;
    GoSound(c, "SND_MM_SELECT");
    GoClose();
    g_go_away = true;
    g_go_return_controls = true;
    SetVarText(c, s, s.pause ? "PauseOptions_State" : "ShellOptions_State", "7");
    g_pass = kPassPictures;
    ps2host::HoldGameInput(false);
}

int g_page_pictures = 0;

void GoFrame(lifted::Context& c) {
    if (!g_go) return;
    if (!MovieValid(g_go->movie)) {
        g_go = nullptr;
        ps2host::SetGameTexts({});
        ps2host::HoldGameInput(false);
        return;
    }
    if (ps2host::PcPanelOpen()) {       // BUTTON MAPPING up: the engine's page
        g_held_before = ps2host::PadMenuHeld();
        return;
    }
    const u16 held = ps2host::PadMenuHeld();
    const u16 pressed = u16(held & ~g_held_before);
    g_held_before = held;
    const std::vector<GLine>& lines = GLines(g_go_page);
    const int n = int(lines.size());
    const GLine& l = lines[std::size_t(std::clamp(g_go_row, 0, n - 1))];
    const int lr = (pressed & 0x20u) ? 1 : (pressed & 0x80u) ? -1 : 0;   // right / left
    if (pressed & 0x50u) {
        g_go_row = (g_go_row + ((pressed & 0x40u) ? 1 : n - 1)) % n;
        GoSound(c, "SND_MM_NAV_UPDN");
    } else if (lr && l.kind == GKind::kBar) {
        SetGameOption(c, l, std::clamp(GameOption(l) + lr, 0, l.count));
        GoSound(c, "SND_MM_NAV_UPDN");
    } else if ((lr || (pressed & 0x4000u)) && l.kind == GKind::kValue) {
        SetGameOption(c, l, (GameOption(l) + (lr ? lr : 1) + l.count) % l.count);
        GoSound(c, "SND_MM_NAV_UPDN");
    } else if ((lr || (pressed & 0x4000u)) && l.kind == GKind::kLanguage) {
        StepLanguage(lr ? lr : 1);
        GoSound(c, "SND_MM_NAV_UPDN");
    } else if (pressed & 0x8000u) {     // Square: the line to its default
        if (l.kind == GKind::kValue || l.kind == GKind::kBar) SetGameOption(c, l, l.dflt);
        if (l.kind == GKind::kLanguage) ps2host::SetSetting("game_language", "");
        GoSound(c, "SND_MM_NAV_UPDN");
    } else if (pressed & 0x4000u) {
        if (l.kind == GKind::kPage) {
            GoSound(c, "SND_MM_SELECT");
            g_go_page = l.page;
            g_go_row = 0;
        } else if (l.kind == GKind::kGamePage) {
            GoControllerPage(c);
            return;
        } else if (l.kind == GKind::kRecomp) {
            GoSound(c, "SND_MM_SELECT");
            g_open = g_go;
            g_page_pictures = 0;
            ps2host::SetGameTexts({});
            opt::Open(opt::kTop, 0);
            return;
        } else if (l.kind == GKind::kMapping) {
            GoSound(c, "SND_MM_SELECT");
            ps2host::OpenPcMenuControls();
            return;
        } else if (l.kind == GKind::kRestartNow) {
            GoSound(c, "SND_MM_SELECT");
            std::fprintf(stderr, "[menu] RESTART NOW (language %s)\n", ps2host::Setting("game_language", "").c_str());
            ps2host::RequestRestart();
            return;
        } else if (l.kind == GKind::kRestartLater) {
            GoLeave(c);
            return;
        }
    } else if (pressed & 0x1000u) {
        if (g_go_page == kGTop && RestartChanged()) {      // RESTART NEEDED first, on LATER
            GoSound(c, "SND_MM_SELECT");
            g_go_page = kGRestart;
            g_go_row = 1;
            DrawGameOptions();
            return;
        }
        if (g_go_page == kGTop || g_go_page == kGRestart) {
            GoLeave(c);
            return;
        }
        GoSound(c, "SND_MM_BACK");
        g_go_row = g_go_page == kGSound ? 0 : 1;     // back on the page's own row
        g_go_page = kGTop;
    }
    DrawGameOptions();
}

// The shadows' GAME ENHANCEMENTS (the maintainer 2026-12-20: "zunächst die beiden Schatten-Optionen", as in God of
// War II; off = the original). God of War draws Kratos' and the enemies' shadows as God of War II does (his F12
// 1860 12-20, the first level): stencil volumes counted into G only (FBMSK FFFF00FF, ALPHA 0x68, ~2,000 triangles),
// G moved to alpha through the 16-bit view, then 48 sprites darken the picture where the destination alpha test
// passes (TEST 0x3C000, DATE, ALPHA 0x42) - into the picture at FBP 0 (God of War II's 0x108). So the toolkit's SOFT
// DATE serves both (gow2 port/options_page.cpp ApplyShadows): BETTER SHADOWS = that darkening's edges softened over
// 2 GS pixels, NATURAL SHADOWS = the darkening as a share of the floor's brightness, 80/128 (God of War II's values;
// replays runs\sh_replay of his F12 1860 12-20: the floor 74 -> original 31, natural 26 with its hue, both 31 soft).
// At once, no restart.
void ApplyShadows() {
    ps2host::GpuSetSoftDate(0x0u, ps2host::SettingOn("better_shadows", false) ? 2u : 0u,
                            ps2host::SettingOn("natural_shadows", false) ? 80u : 0u);
}

// USE GOW II CONTROLS (the maintainer's order 12-20, GAME ENHANCEMENTS' first line; the controls themselves:
// overrides.cpp Gow2Controls): while the game shows an R2 prompt, R1 is its R2 - and the prompt shows "R1" (his word:
// "wenn ein kontext fenster vorhanden wird r1 angezeigt und genutzt"). At once, both ways (the line's state each
// picture). The game's "R1" / "R2" are FLP text records in the HUD movie (R_PERM?.WAD's FLP_HUD: the Blade of
// Artemis "L1 R1", the power-up menu's "Moves R1 L1 Items" tabs, the prompts' "R2") and the shell's (R_SHELL?.WAD's
// FLP_Shell: "L1 R1"), each glyph
// {u16 glyph, u16 advance}: "R" then "1" or "2". Found in all five languages on the EU disc (P2 12-20, scratchpad
// rlabels.py): offsets from the movie's start (MovieValid's base = the FLP's data), the glyphs R 2B / 1 D / 2 E in the
// HUD's font and 2A / C / D in the shell's, the advances in one size R 21E / 1 14D / 2 1AA (the small "R1" of the
// power-up menu R 13F / 1 C4: the same font scaled). Patched in RAM while the movie is loaded (a site still holding
// its own digit), the advance of the other digit scaled as the R's; a site whose bytes are not that text is left.
// Only the prompts' "R2" change for now (kHud's R2 sites); the Blade of Artemis "L1 R1", the tabs and the shell's
// stay as the game has them (the Blade's label to R2: with his look).
void SwapShoulderLabels() {
    const bool on = ps2host::SettingOn("gow2_controls", false);
    struct Site {
        u32 off;
        bool one;           // the game's text is "R1" here (else "R2")
    };
    static constexpr Site kHud[] = {
        {0x76D2u, true}, {0x7BF6u, true}, {0xA32Eu, false},     // English
        {0x806Au, true}, {0x856Au, true}, {0xAF86u, false},     // French
        {0x7FCEu, true}, {0x8506u, true}, {0xAF26u, false},     // German
        {0x82C2u, true}, {0x87D2u, true}, {0xB23Eu, false},     // Italian
        {0x8262u, true}, {0x87CEu, true}, {0xB37Au, false}};    // Spanish
    static constexpr Site kShell[] = {{0x2EA6u, true}, {0x3232u, true}, {0x335Au, true}, {0x32CAu, true},
                                      {0x3346u, true}};
    constexpr u32 kRefR = 0x21Eu, kRefOne = 0x14Du, kRefTwo = 0x1AAu;
    auto g16 = [](u32 a) { return u32(generated::ReadU16(a)); };
    auto fix = [&](u32 base, const Site* sites, std::size_t n, u32 r, u32 one, u32 two) {
        for (std::size_t i = 0; i < n; ++i) {
            if (sites[i].one) continue;                 // (the R1 sites: left as the game has them, above)
            const u32 a = base + sites[i].off;
            const u32 radv = g16(a + 2u);
            if (g16(a) != r || radv == 0 || radv >= 0x400u) continue;
            // the game's "R2" -> "R1" with the line on, back with it off
            const u32 from = on ? two : one, to = on ? one : two;
            const u32 from_ref = on ? kRefTwo : kRefOne, to_ref = on ? kRefOne : kRefTwo;
            if (g16(a + 4u) != from) continue;          // done already, or not this language's
            const int want = int((from_ref * radv + kRefR / 2u) / kRefR);
            if (std::abs(int(g16(a + 6u)) - want) > 1) continue;
            generated::Write16(a + 4u, to);
            generated::Write16(a + 6u, (to_ref * radv + kRefR / 2u) / kRefR);
            std::fprintf(stderr, "[controls] the game's prompt \"R2\" at %08X shows \"R%c\" (gow2_controls)\n", a,
                         on ? '1' : '2');
        }
    };
    if (MovieValid(g_pause.movie)) fix(g_pause.movie.base, kHud, std::size(kHud), 0x2Bu, 0xDu, 0xEu);
    (void)kShell;                                       // (the shell's "L1 R1": left, above)
}

// A GAME ENHANCEMENTS line (opt::kEnhance): ON / OFF on an ini key, at its default OFF (ON for "1" and the launcher's
// "on" alike, SettingOn), applied at once (the shadows' through ApplyShadows). Placeholders: the lines whose key no
// code reads yet (his word 12-19: built one by one).
opt::PortLine EnhancementLine(const char* label, const char* key) {
    opt::PortLine l;
    l.page = opt::kEnhance;
    l.label = label;
    l.values = {"OFF", "ON"};
    const std::string k = key;
    l.get = [k] { return ps2host::SettingOn(k.c_str(), false) ? std::string("ON") : std::string("OFF"); };
    l.step = [k](int) {
        ps2host::SetSetting(k, ps2host::SettingOn(k.c_str(), false) ? "0" : "1");
        ApplyShadows();
    };
    l.reset = [k] {
        ps2host::SetSetting(k, "0");
        ApplyShadows();
    };
    return l;
}
