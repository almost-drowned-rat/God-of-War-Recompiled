// God of War's menu lettering for the port's pages (menu_font.h; docs/menu_rework_plan.md "The game's font").
// The maintainer's word 2026-12-19: the game's own lettering everywhere - our rows in the game's own letters.
//
// Where it is (R_SHELL?.WAD, 2026-12-19, from a run's EE RAM and GS memory against the WAD):
//  - the atlas: node GFX_GOW? (GOWE in R_SHELLU), its texels from +0x30 - uploaded as a 128 x 128 PSMCT32 image
//    (buffer width 2) and drawn as a 256 x 256 PSMT8 one (TEX0 tbp 0x2DC0 tbw 4): unswizzled here through the GS's
//    own addressing (gs::Memory::Address) - every texel checked against the GS dump of the OPTIONS screen; its CLUT
//    (256 CT32, CSM1 order, alpha 0..0x80) from +0x10070.
//  - the glyphs: the shell movie FLP_Shell? (0x21 form, its header at node +0x18): its one font record follows the
//    header, the graphics handles (4 bytes each), the meshes ({u16, u16 parts, ptr} 8 bytes) and their parts (8 each):
//    {u32 count, ...} 0x24 bytes, per glyph {u16 mesh part, u16 n, ptr} 8 bytes, their parts (8 each), the advances
//    (u16 a glyph, to 4 bytes), then 256 u16: a Latin-1 code's glyph (0xFFFF none). R_SHELLU: 77 glyphs (ASCII).
//  - each glyph a quad of the shell's mesh MDL_Shell? (its block at node +0xA8: u32 parts at +8, the part offsets
//    from +0x30 indexed by the glyph's part number - two entries before them are the mesh's own): the UVs (VIF V2-16
//    0x6504.., atlas pixels x 16) and the positions (V4-16 0x6D04.., ~32 units an atlas pixel, y down, the baseline 0).
// The drawing is the toolkit's MenuFont's (flp_font.cpp Text / Width / Legend), taken over for God of War's loader -
// a candidate for the toolkit (flp_font's loader reads God of War II's 0x1B FLP and linear atlases only).
#include "menu_font.h"

#include <ps2host/flp_font.h>
#include <ps2host/gs.h>
#include <ps2host/wide_picture.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace gow1 {
namespace {

ps2host::flp::MenuFont g_engine;      // without the game's font: the engine's lettering; and the button discs

struct Glyph {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;     // the atlas box
    int top = 0, dx = 0;                    // its top from the small letters' top, its left from the pen (atlas px)
    float advance = 0;
    bool ink = false;
};

struct Font {
    bool loaded = false;
    std::vector<u8> alpha;                  // 256 x 256
    Glyph glyphs[256];
    bool has[256] = {};
} g_font;

// The measures (God of War II's FontStyle defaults until measured on God of War's screens).
constexpr float kAtlasToFrameX = 0.75f, kFrameW = 512.0f, kFrameH = 512.0f;
constexpr int kAbove = 10, kRows = 44;
constexpr float kShadowX = 1.8f, kShadowY = 2.5f;
float g_squeeze = 1.0f, g_centre = 1.0f;

u32 U32(const u8* p) {
    u32 v;
    std::memcpy(&v, p, 4);
    return v;
}
u16 U16(const u8* p) {
    u16 v;
    std::memcpy(&v, p, 2);
    return v;
}

// A WAD node by its name's prefix and its header's kind (the 8 bytes before the name: 1E 00 <kind> 00 ..): its offset.
u32 FindNode(const u8* w, u32 size, const char* prefix, u8 kind) {
    const std::size_t n = std::strlen(prefix);
    for (u32 i = 8; i + n + 1 < size; i += 4)
        if (std::memcmp(w + i, prefix, n) == 0 && w[i - 8] == 0x1E && w[i - 7] == 0 && w[i - 6] == kind &&
            w[i - 5] == 0)
            return i;
    return 0;
}

bool Load(const char* wad) {
    std::vector<u8> part;
    const u8* at = nullptr;
    constexpr u32 kRead = 0x000C0000u;      // the shell's first nodes (R_SHELLU: atlas 0x1C128, mesh 0x858C8, FLP 0x97FF8)
    if (!ps2host::flp::ReadContainerFile(wad, 0, kRead, &part, &at, ps2host::flp::ContainerLayout::GodOfWar()))
        return false;
    const u32 gfx = FindNode(at, kRead, "GFX_GOW", 3), mdl = FindNode(at, kRead, "MDL_Shell", 0x16),
              flp = FindNode(at, kRead, "FLP_Shell", 8);
    if (!gfx || !mdl || !flp || gfx + 0x10070 + 0x400 > kRead) {
        std::fprintf(stderr, "[menu] font: %s - nodes not found (GFX %X MDL %X FLP %X)\n", wad, gfx, mdl, flp);
        return false;
    }
    // The atlas: CT32 128 x 128 (bw 2) -> PSMT8 256 x 256 (bw 4), both at block 0.
    const u8* tex = at + gfx + 0x30;
    const u8* clut_at = at + gfx + 0x10070;
    std::vector<u8> mem(0x10000, 0);
    using Gs = ps2host::gs::Memory;
    for (u32 y = 0; y < 128; ++y)
        for (u32 x = 0; x < 128; ++x) {
            u32 nib = 0;
            const u32 a = Gs::Address(0, 2, x, y, ps2host::gs::PSMCT32, &nib);
            if (a + 4 <= mem.size()) std::memcpy(&mem[a], tex + (y * 128 + x) * 4, 4);
        }
    u8 clut[256];
    for (int i = 0; i < 256; ++i) {
        const int stored = ((i & 0x18) != 0 && (i & 0x18) != 0x18) ? (i ^ 0x18) : i;
        clut[i] = u8(std::min(255, clut_at[stored * 4 + 3] * 2));
    }
    g_font.alpha.assign(256 * 256, 0);
    for (u32 y = 0; y < 256; ++y)
        for (u32 x = 0; x < 256; ++x) {
            u32 nib = 0;
            const u32 a = Gs::Address(0, 4, x, y, ps2host::gs::PSMT8, &nib);
            g_font.alpha[y * 256 + x] = a < mem.size() ? clut[mem[a]] : 0;
        }
    // The FLP's font record.
    const u8* f = at + flp + 0x18;
    if (U32(f) != 0x21u) return false;
    const u32 n_gh = U32(f + 0x0C), n_mesh = U32(f + 0x14), n_font = U32(f + 0x1C);
    if (n_font < 1 || n_gh > 8192 || n_mesh > 8192) return false;
    u32 o = 0x60 + 4 * n_gh;
    u32 parts = 0;
    for (u32 i = 0; i < n_mesh; ++i, o += 8) parts += U16(f + o + 2);
    o += 8 * parts;
    const u32 count = U32(f + o);
    if (count == 0 || count > 256 || flp + 0x18 + o + 0x24 + 16 * count + 0x400 > kRead) {
        std::fprintf(stderr, "[menu] font: %s's font record not as measured (count %u)\n", wad, count);
        return false;
    }
    o += 0x24;
    std::vector<u16> part_of(count);
    parts = 0;
    for (u32 g = 0; g < count; ++g, o += 8) {
        part_of[g] = U16(f + o);
        parts += U16(f + o + 2);
    }
    o += 8 * parts;
    const u32 advances = o;
    const u32 codes = (o + 2 * count + 3) & ~3u;
    // The mesh.
    const u8* m = at + mdl + 0xA8;
    const u32 nparts = U32(m + 8);
    struct Quad {
        float u0 = 1e9f, v0 = 1e9f, u1 = -1e9f, v1 = -1e9f;
        int px0 = 1 << 30, py0 = 1 << 30, py1 = -(1 << 30);
    };
    auto quad = [&](u32 p, Quad* q) {
        if (p == 0xFFFF || p + 2 >= nparts) return false;
        const u32 from = U32(m + 0x30 + 4 * p);
        if (mdl + 0xA8 + from + 0x100 > kRead) return false;
        const u8* uv = nullptr;
        const u8* pos = nullptr;
        for (u32 i = from; i < from + 0x100; ++i) {
            if (!uv && m[i] == 0x04 && m[i + 1] == 0x65) {
                uv = m + i + 2;
            } else if (uv && m[i] == 0x04 && m[i + 1] == 0x6D) {
                pos = m + i + 2;
                break;
            }
        }
        if (!uv || !pos) return false;
        for (int k = 0; k < 4; ++k) {
            const float u = U16(uv + 4 * k) / 16.0f, v = U16(uv + 4 * k + 2) / 16.0f;
            q->u0 = std::min(q->u0, u), q->u1 = std::max(q->u1, u);
            q->v0 = std::min(q->v0, v), q->v1 = std::max(q->v1, v);
            const int px = std::int16_t(U16(pos + 8 * k)), py = std::int16_t(U16(pos + 8 * k + 2));
            q->px0 = std::min(q->px0, px);
            q->py0 = std::min(q->py0, py), q->py1 = std::max(q->py1, py);
        }
        return true;
    };
    std::vector<float> ratios;
    for (u32 g = 0; g < count; ++g) {
        Quad q;
        if (quad(part_of[g], &q) && q.v1 - q.v0 > 5.0f) ratios.push_back(float(q.py1 - q.py0) / (q.v1 - q.v0 + 1.0f));
    }
    if (ratios.empty()) return false;
    std::nth_element(ratios.begin(), ratios.begin() + ratios.size() / 2, ratios.end());
    const float upp = ratios[ratios.size() / 2];
    // The small letters' top above the baseline: the 'x' glyph's (else 'a').
    int small_top = 15;
    for (char probe : {'x', 'a'}) {
        const u16 g = U16(f + codes + 2 * u32(u8(probe)));
        Quad q;
        if (g < count && quad(part_of[g], &q)) {
            small_top = -int(std::lround(q.py0 / upp));
            break;
        }
    }
    int glyphs = 0;
    for (u32 c = 0; c < 256; ++c) {
        const u16 g = U16(f + codes + 2 * c);
        if (g >= count) continue;
        Glyph out;
        out.advance = U16(f + advances + 2 * g) / upp;
        Quad q;
        if (c != ' ' && quad(part_of[g], &q) && q.u1 > q.u0) {
            out.x0 = int(std::floor(q.u0)), out.x1 = int(std::ceil(q.u1));
            out.y0 = int(std::floor(q.v0)), out.y1 = int(std::ceil(q.v1));
            out.top = int(std::lround(q.py0 / upp)) + small_top;
            out.dx = int(std::lround(q.px0 / upp));
            out.ink = true;
        }
        g_font.glyphs[c] = out;
        g_font.has[c] = true;
        ++glyphs;
    }
    if (!g_font.has[u8(' ')]) {      // the space: an 'i''s advance
        g_font.glyphs[u8(' ')].advance = g_font.has[u8('i')] ? g_font.glyphs[u8('i')].advance : 8.0f;
        g_font.has[u8(' ')] = true;
    }
    std::fprintf(stderr, "[menu] font: the game's menu lettering from %s (%d glyphs, %.1f units a pixel, small top %d)\n",
                 wad, glyphs, double(upp), small_top);
    g_font.loaded = true;
    return true;
}

const Glyph* Find(u32 cp) { return cp < 256 && g_font.has[cp] ? &g_font.glyphs[cp] : nullptr; }

// The engine's lettering: ~15 frame pixels a letter (measured on our OPTIONS rows, menu run 12-19).
float FallbackWidth(const std::string& text, float scale) {
    std::size_t letters = 0;
    for (unsigned char ch : text)
        if ((ch & 0xC0) != 0x80) ++letters;
    return 15.0f * scale * float(letters);
}

// The 4:3 UI centred in a wide picture (God of War II's rule, his wish 2026-12-13). PS2HOST_UI_CENTRE=0: squeezed in
// place.
bool UiCentring() {
    static const bool on = [] {
        const char* e = std::getenv("PS2HOST_UI_CENTRE");
        return !(e && e[0] == '0');
    }();
    return on;
}

}  // namespace

bool MenuFontLoaded() { return g_font.loaded; }

bool LoadMenuFont(bool) {
    if (g_font.loaded) return true;
    // The French shell's lettering (2026-12-20): R_SHELLU's has 77 glyphs, ASCII only, so LANGUAGE showed "fr" / "es"
    // for Français / Español; R_SHELLF / G / I / S have 126 - every one of R_SHELLU's (same nodes: GFX_GOWE, MDL_Shell,
    // FLP_Shell) plus the accented letters (Latin-1 0xC0..0xFC, ß, ¿, ¡). English's as the fallback.
    return Load("R_SHELLF.WAD") || Load("R_SHELLU.WAD");
}

float MenuTextWidth(const std::string& text, float scale) {
    if (!g_font.loaded) return FallbackWidth(text, scale);
    float pen = 0;
    for (u32 cp : ps2host::flp::Utf8Codes(text))
        if (const Glyph* g = Find(cp)) pen += g->advance;
    return pen * kAtlasToFrameX * g_squeeze * scale;
}

void SetMenuSqueeze(float squeeze) {
    const bool centred = UiCentring();
    g_centre = centred ? squeeze : 1.0f;
    g_squeeze = centred ? 1.0f : squeeze;
    g_engine.SetSqueeze(squeeze, centred);
}
float MenuSqueeze() { return g_squeeze; }

void ShowMenuTexts(std::vector<ps2host::GameText> texts) {
    if (g_centre < 1.0f)
        for (ps2host::GameText& t : texts) {
            t.x = ps2host::wide::Place(t.x, ps2host::wide::Anchor::kCentre, g_centre, 1.0f);
            t.width *= g_centre;
        }
    ps2host::SetGameTexts(texts);
}

bool MenuTextCovers(const std::string& text) {
    if (!g_font.loaded) return true;
    for (u32 cp : ps2host::flp::Utf8Codes(text)) {
        if (cp == ' ') continue;
        const Glyph* g = Find(cp);
        if (!g || !g->ink) return false;
    }
    return true;
}

void MenuText(std::vector<ps2host::GameText>& out, const std::string& text, float x, float y, u32 colour, bool right,
              float scale) {
    if (!g_font.loaded) {
        g_engine.Text(out, text, x, y, colour, right, scale);
        return;
    }
    float pen = 0;
    std::vector<std::pair<int, const Glyph*>> placed;
    for (u32 cp : ps2host::flp::Utf8Codes(text)) {
        const Glyph* g = Find(cp);
        if (!g) continue;
        if (g->ink) placed.push_back({int(std::lround(pen)) + g->dx, g});
        pen += g->advance;
    }
    int width = int(std::ceil(pen)) + 8;
    for (const auto& [px, g] : placed) width = std::max(width, px + (g->x1 - g->x0) + 1);
    std::vector<u8> mask(std::size_t(width) * kRows, 0);
    for (const auto& [px, g] : placed) {
        const int top = kAbove + g->top;
        for (int yy = g->y0; yy < g->y1; ++yy) {
            const int my = top + yy - g->y0;
            if (my < 0 || my >= kRows || yy < 0 || yy >= 256) continue;
            for (int xx = g->x0; xx < g->x1; ++xx) {
                const int mx = px + xx - g->x0;
                if (mx < 0 || mx >= width || xx < 0 || xx >= 256) continue;
                u8& v = mask[std::size_t(my) * width + mx];
                v = std::max(v, g_font.alpha[std::size_t(yy) * 256 + xx]);
            }
        }
    }
    const float w = width * kAtlasToFrameX * g_squeeze * scale, h = kRows * scale;
    const float left = right ? x - pen * kAtlasToFrameX * g_squeeze * scale : x;
    const float top = y - kAbove * scale;
    ps2host::GameText g;
    g.mask = std::move(mask);
    g.mask_w = u32(width);
    g.mask_h = u32(kRows);
    g.width = w / kFrameW;
    g.height = h / kFrameH;
    ps2host::GameText shadow = g;
    shadow.x = (left + kShadowX * g_squeeze * scale) / kFrameW;
    shadow.y = (top + kShadowY * scale) / kFrameH;
    shadow.colour = kMenuShadow;
    out.push_back(std::move(shadow));
    g.x = left / kFrameW;
    g.y = top / kFrameH;
    g.colour = colour;
    out.push_back(std::move(g));
}

void MenuIcon(std::vector<ps2host::GameText>& out, const ps2host::prompts::Icon& icon, float x, float y, float size) {
    g_engine.Icon(out, icon, x, y, size);
}

void MenuButton(std::vector<ps2host::GameText>& out, unsigned button, float x, float y, float size) {
    g_engine.Button(out, button, x, y, size);
}

// "<button> = <word>" pairs centred on the line (the toolkit's Legend, with our lettering's widths).
void MenuLegend(std::vector<ps2host::GameText>& out, const std::vector<std::pair<unsigned, std::string>>& items,
                float y, u32 colour) {
    constexpr float kScale = 0.75f, kIcon = 14.0f, kGap = 28.0f;
    std::vector<float> widths;
    float total = 0;
    for (const auto& [button, word] : items) {
        widths.push_back(kIcon * g_squeeze + 3.0f + MenuTextWidth("= " + word, kScale));
        total += widths.back();
    }
    total += kGap * float(items.empty() ? 0 : items.size() - 1);
    float x = kFrameW / 2 - total / 2;
    for (std::size_t i = 0; i < items.size(); ++i) {
        MenuButton(out, items[i].first, x + kIcon * g_squeeze / 2, y + 3.0f, kIcon);
        MenuText(out, "= " + items[i].second, x + kIcon * g_squeeze + 3.0f, y, colour, false, kScale);
        x += widths[i] + kGap;
    }
}

}  // namespace gow1
