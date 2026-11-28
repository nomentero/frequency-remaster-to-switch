// The disc guide. While the disc image is missing, still copying, unreadable, or another game's,
// a screen drawn through the GS says so and where the image goes, and the folder is checked again
// each second. The game starts once the image passes (host/io/disc.cpp). Without a renderer, the
// game's first disc access reports the problem and stops the program, as before.
//
// The text is sprites from a font texture (host/core/guidefont.bin). The renderer draws them at its
// own scale, and the guide is sharp on a 4K set.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <unistd.h>

#include <libgraph.h>

#include "../gfx-null/gfxnull.h"
#include "../io/disc.h"

struct GuideGlyph {
    unsigned short nX;
    unsigned short nY;
    unsigned char nWidth;
    unsigned char nHeight;
    signed char nLeft;
    signed char nTop;
    unsigned short nAdvance4;
};

#include "guidefont.h"

extern "C" const unsigned char g_guideFont[]; // host/core/guidefont.S
void HostBreadcrumb(const char *pszName);     // host/io/pad.cpp

namespace {

constexpr int kScreenWidth = 640;
constexpr int kScreenHeight = 448;
constexpr int kPsmct32 = 0x00;
constexpr int kPsmt4 = 0x14;
// GS memory in 256-byte blocks: two framebuffers, the font (its 1024-texel-high texture), and its
// palette.
constexpr int kFramePages = kScreenWidth * kScreenHeight * 4 / 8192;
constexpr int kFontBlock = 2 * kFramePages * 32;
constexpr int kPaletteBlock = kFontBlock + 2048;

constexpr uint64_t kPrim = 0x00;
constexpr uint64_t kRgbaq = 0x01;
constexpr uint64_t kUv = 0x03;
constexpr uint64_t kXyz2 = 0x05;
constexpr uint64_t kTex0 = 0x06;
constexpr uint64_t kClamp = 0x08;
constexpr uint64_t kTex1 = 0x14;
constexpr uint64_t kTexFlush = 0x3F;
constexpr uint64_t kAlpha = 0x42;

constexpr uint64_t kTriangleStrip = 4;
constexpr uint64_t kSprite = 6;
constexpr uint64_t kGouraud = 1 << 3;
constexpr uint64_t kTextured = 1 << 4;
constexpr uint64_t kBlended = 1 << 6;
constexpr uint64_t kTexelCoordinates = 1 << 8;

constexpr uint32_t kWhite = 0xFFFFFF;
constexpr uint32_t kSoft = 0xC9C2DE;
constexpr uint32_t kDim = 0x8E86A8;
constexpr uint32_t kGreen = 0x9DFF3A;
constexpr uint32_t kViolet = 0x9B4DFF;

struct Face {
    const GuideGlyph *pGlyphs;
    int nSize;
};
constexpr Face kBody{kGuideBodyGlyphs, kGuideBodySize};
constexpr Face kHeading{kGuideHeadingGlyphs, kGuideHeadingSize};

// The GIF packet of one screen, a PACKED tag of A+D register writes, in static data below 4 GiB
// for DMA.
alignas(16) uint64_t g_aPacket[2 * 8192];
unsigned g_nWords = 0;
// The screen is 4:3 or 16:9 wide in its own units; GS x is scaled to 640 from it.
float g_flWidth = kScreenWidth;

void Put(uint64_t nRegister, uint64_t nValue) {
    if (g_nWords + 2 <= sizeof(g_aPacket) / sizeof(g_aPacket[0])) {
        g_aPacket[g_nWords++] = nValue;
        g_aPacket[g_nWords++] = nRegister;
    }
}

uint64_t Colour(uint32_t nRgb, unsigned nAlpha) {
    return (nRgb >> 16 & 0xFF) | (nRgb & 0xFF00) | (static_cast<uint64_t>(nRgb & 0xFF) << 16) |
           (static_cast<uint64_t>(nAlpha) << 24) | (0x3F800000ULL << 32);
}

void Vertex(float flX, float flY) {
    const float flGsX = flX * kScreenWidth / g_flWidth;
    const uint64_t nX = static_cast<uint64_t>((2048 - kScreenWidth / 2 + flGsX) * 16.0f);
    const uint64_t nY = static_cast<uint64_t>((2048 - kScreenHeight / 2 + flY) * 16.0f);
    Put(kXyz2, (nX & 0xFFFF) | ((nY & 0xFFFF) << 16));
}

void Rectangle(
    float flX, float flY, float flWidth, float flHeight, uint32_t nRgb, unsigned nAlpha) {
    Put(kPrim, kSprite | (nAlpha < 0x80 ? kBlended : 0));
    Put(kRgbaq, Colour(nRgb, nAlpha));
    Vertex(flX, flY);
    Vertex(flX + flWidth, flY + flHeight);
}

const GuideGlyph &GlyphOf(const Face &face, char c) {
    return face.pGlyphs[c >= 32 && c < 127 ? c - 32 : '?' - 32];
}

float TextWidth(const Face &face, float flSize, const std::string &text, float flTracking = 0) {
    float flWidth = 0;
    for (char c : text) {
        flWidth += GlyphOf(face, c).nAdvance4 / 4.0f * flSize / face.nSize + flTracking;
    }
    return flWidth;
}

// Draws text on the baseline at flY, and returns where it ends.
float Text(const Face &face,
           float flX,
           float flY,
           float flSize,
           uint32_t nRgb,
           const std::string &text,
           float flTracking = 0) {
    const float flScale = flSize / face.nSize;
    Put(kPrim, kSprite | kTextured | kBlended | kTexelCoordinates);
    Put(kRgbaq, Colour(nRgb, 0x80));
    for (char c : text) {
        const GuideGlyph &glyph = GlyphOf(face, c);
        if (glyph.nWidth != 0 && glyph.nHeight != 0) {
            const float flLeft = flX + glyph.nLeft * flScale;
            const float flTop = flY + glyph.nTop * flScale;
            Put(kUv,
                (static_cast<uint64_t>(glyph.nX) << 4) | (static_cast<uint64_t>(glyph.nY) << 20));
            Vertex(flLeft, flTop);
            Put(kUv,
                (static_cast<uint64_t>(glyph.nX + glyph.nWidth) << 4) |
                    (static_cast<uint64_t>(glyph.nY + glyph.nHeight) << 20));
            Vertex(flLeft + glyph.nWidth * flScale, flTop + glyph.nHeight * flScale);
        }
        flX += glyph.nAdvance4 / 4.0f * flScale + flTracking;
    }
    return flX;
}

// Draws text broken into lines at spaces, flWidth wide, and returns the baseline after the last.
float Paragraph(const Face &face,
                float flX,
                float flY,
                float flSize,
                float flLeading,
                float flWidth,
                uint32_t nRgb,
                const std::string &text) {
    std::string line;
    size_t nAt = 0;
    while (nAt <= text.size()) {
        size_t nEnd = text.find(' ', nAt);
        if (nEnd == std::string::npos) {
            nEnd = text.size();
        }
        const std::string word = text.substr(nAt, nEnd - nAt);
        const std::string longer = line.empty() ? word : line + " " + word;
        if (!line.empty() && TextWidth(face, flSize, longer) > flWidth) {
            Text(face, flX, flY, flSize, nRgb, line);
            flY += flLeading;
            line = word;
        } else {
            line = longer;
        }
        nAt = nEnd + 1;
    }
    if (!line.empty()) {
        Text(face, flX, flY, flSize, nRgb, line);
        flY += flLeading;
    }
    return flY;
}

std::string Megabytes(unsigned long long llBytes) {
    char szText[32];
    snprintf(szText, sizeof(szText), "%llu MB", llBytes / (1024 * 1024));
    return szText;
}

// The folder the image goes in, as the player would type it.
std::string Folder() {
    if (HostDiscFolder != nullptr) {
        return HostDiscFolder();
    }
    const char *pszDisc = getenv("FREQ_DISC");
    if (pszDisc != nullptr && *pszDisc != '\0') {
        return pszDisc;
    }
    char szDirectory[1024];
    return getcwd(szDirectory, sizeof(szDirectory)) != nullptr ? szDirectory : ".";
}

void DrawScreen(HostDiscState state, const HostDiscReport &report, unsigned nSecond) {
    const std::string name = std::string("\"") + report.szName + "\"";
    std::string heading;
    std::string detail;
    switch (state) {
    case kDiscIncomplete:
        heading = "Your disc image is still copying";
        detail = report.llWant != 0 ? name + " has " + Megabytes(report.llHave) + " of " +
                                          Megabytes(report.llWant) + " so far." :
                                      name + " is still being copied.";
        detail += " The game starts by itself when the copy finishes.";
        break;
    case kDiscUnreadable:
        heading = "This file can't be read as a disc";
        detail = name + " isn't a PlayStation 2 disc image. Use an .iso file, or the .bin file of "
                        "a .bin and .cue dump.";
        break;
    case kDiscWrongGame:
        heading = "This disc image is a different game";
        detail = name + " is " + report.szGame +
                 ". This port needs Frequency for North America, SCUS-97125.";
        break;
    default:
        heading = "Add your Frequency disc image";
        detail = "The game runs from your own copy of Frequency (USA), SCUS-97125, as an .iso or "
                 ".bin file. There isn't one in its folder yet.";
        break;
    }

    const float flWidth = g_flWidth;
    const float flMargin = flWidth * 0.1f;
    const float flColumn = flWidth - 2 * flMargin;

    // A background from deep violet at the top to near black.
    Put(kPrim, kTriangleStrip | kGouraud);
    Put(kRgbaq, Colour(0x1E0B44, 0x80));
    Vertex(0, 0);
    Put(kRgbaq, Colour(0x140830, 0x80));
    Vertex(flWidth, 0);
    Put(kRgbaq, Colour(0x07030F, 0x80));
    Vertex(0, kScreenHeight);
    Put(kRgbaq, Colour(0x05020B, 0x80));
    Vertex(flWidth, kScreenHeight);

    // Each text call sets its primitive; the texture state is the same for all of them.
    Put(kTex0,
        static_cast<uint64_t>(kFontBlock) | (16ULL << 14) | (static_cast<uint64_t>(kPsmt4) << 20) |
            (10ULL << 26) | (10ULL << 30) | (1ULL << 34) |
            (static_cast<uint64_t>(kPaletteBlock) << 37) | (1ULL << 61));
    Put(kTex1, (1 << 5) | (1 << 6));
    Put(kClamp, 1 | (1 << 2));
    Put(kAlpha, 0x44);

    float flY = 62;
    Rectangle(flMargin, flY - 9, 18, 3, kGreen, 0x80);
    Text(kBody, flMargin + 26, flY, 10.5f, kGreen, "FREQUENCY", 2.2f);
    flY += 40;
    flY = Paragraph(kHeading, flMargin, flY, 27, 33, flColumn, kWhite, heading);
    flY += 6;
    flY = Paragraph(kBody, flMargin, flY, 14, 20, flColumn, kSoft, detail);

    // The steps, on a panel with a violet edge.
    flY += 14;
    const float flPanelTop = flY;
    const std::string folder = Folder();
    const float flStepX = flMargin + 46;
    const float flStepWidth = flColumn - 62;
    float flFolderSize = 13;
    while (flFolderSize > 8 && TextWidth(kBody, flFolderSize, folder) > flStepWidth) {
        flFolderSize -= 0.5f;
    }
    const float flPanelHeight = 132;
    Rectangle(flMargin, flPanelTop, flColumn, flPanelHeight, 0xFFFFFF, 0x0A);
    Rectangle(flMargin, flPanelTop, 3, flPanelHeight, kViolet, 0x80);
    flY = flPanelTop + 30;
    Text(kHeading, flMargin + 20, flY, 15, kViolet, "1");
    Text(kBody,
         flStepX,
         flY,
         13,
         kWhite,
         "Dump your Frequency (USA) disc as an .iso, or a .bin and .cue.");
    flY += 34;
    Text(kHeading, flMargin + 20, flY, 15, kViolet, "2");
    Text(kBody,
         flStepX,
         flY,
         13,
         kWhite,
         HostDiscFolder != nullptr ? "Copy the .iso or the .bin into the game's folder:" :
                                     "Put it at this path, or set FREQ_DISC in frequency.ini:");
    Text(kBody, flStepX, flY + 19, flFolderSize, kGreen, folder);
    flY += 53;
    Text(kHeading, flMargin + 20, flY, 15, kViolet, "3");
    Text(kBody,
         flStepX,
         flY,
         13,
         kWhite,
         "Any file name works. The game starts on its own once it's there.");

    // The status line, its dots counting the checks.
    flY = kScreenHeight - 50;
    Rectangle(flMargin, flY - 5, 6, 6, kGreen, 0x80);
    const std::string dots(1 + nSecond % 3, '.');
    Text(kBody, flMargin + 14, flY, 12, kSoft, "Looking for your disc image" + dots);
#ifdef __PROSPERO__
    const char *pszClose = "Press the PS button to close.";
#else
    const char *pszClose = "Close the window to quit.";
#endif
    const std::string help = "Help: github.com/thesmokesession-bit/frequency-remaster";
    Text(kBody, flMargin + 14, flY + 18, 11, kDim, pszClose);
    Text(kBody, flMargin + flColumn - TextWidth(kBody, 11, help), flY + 18, 11, kDim, help);

    const unsigned nQuadwords = (g_nWords - 2) / 2;
    g_aPacket[0] = nQuadwords | (1ULL << 15) | (1ULL << 60);
    g_aPacket[1] = 0xE;
    sceGsPutDrawEnv(reinterpret_cast<sceGifTag *>(g_aPacket));
}

struct alignas(16) DrawEnvPacket {
    sceGifTag tag;
    sceGsDrawEnv1 env;
};
DrawEnvPacket g_drawEnv;
sceGsLoadImage g_fontImage;
sceGsLoadImage g_paletteImage;
// A white palette of 16 coverage levels, alpha 0 to 0x80.
alignas(16) uint32_t g_anPalette[16];

void StartScreen() {
    g_flWidth = HostWidescreen() != 0 ? kScreenWidth * 4.0f / 3.0f : kScreenWidth;
    sceGsResetGraph(0, 1, 2, 0); // interlaced NTSC in field mode, as the game's own display
    sceGsSetDefDrawEnv(&g_drawEnv.env, kPsmct32, kScreenWidth, kScreenHeight, 0, 0);
    g_drawEnv.tag.mWords[0] = 8 | (1ULL << 15) | (1ULL << 60);
    g_drawEnv.tag.mWords[1] = 0xE;
    sceGsSetDefLoadImage(
        &g_fontImage, kFontBlock, 16, kPsmt4, 0, 0, kGuideFontWidth, kGuideFontRows);
    sceGsExecLoadImage(&g_fontImage, g_guideFont);
    for (int i = 0; i < 16; ++i) {
        g_anPalette[i] = 0x808080 | static_cast<uint32_t>((i * 0x80 + 7) / 15) << 24;
    }
    sceGsSetDefLoadImage(&g_paletteImage, kPaletteBlock, 1, kPsmct32, 0, 0, 8, 2);
    sceGsExecLoadImage(&g_paletteImage, g_anPalette);
}

// Draws the screen into the framebuffer not shown, then shows it.
void ShowScreen(HostDiscState state, const HostDiscReport &report, unsigned nSecond) {
    const uint64_t nPage = (nSecond & 1) * kFramePages;
    g_drawEnv.env.frame1 = (g_drawEnv.env.frame1 & ~0x1FFULL) | nPage;
    sceGsPutDrawEnv(&g_drawEnv.tag);
    g_nWords = 2;
    Put(kTexFlush, 0);
    DrawScreen(state, report, nSecond);

    sceGsDispEnv disp;
    sceGsSetDefDispEnv(&disp, kPsmct32, kScreenWidth, kScreenHeight, 0, 0);
    *reinterpret_cast<volatile uint64_t *>(uintptr_t{0x12000000}) = disp.pmode;
    *reinterpret_cast<volatile uint64_t *>(uintptr_t{0x12000020}) = disp.smode2;
    *reinterpret_cast<volatile uint64_t *>(uintptr_t{0x12000090}) = disp.dispfb | nPage;
    *reinterpret_cast<volatile uint64_t *>(uintptr_t{0x120000A0}) = disp.display;
    *reinterpret_cast<volatile uint64_t *>(uintptr_t{0x120000E0}) = disp.bgcolor;
}

const char *StateName(HostDiscState state) {
    switch (state) {
    case kDiscMissing:
        return "missing";
    case kDiscUnreadable:
        return "unreadable";
    case kDiscIncomplete:
        return "incomplete";
    case kDiscWrongGame:
        return "wrong-game";
    default:
        return "ok";
    }
}

} // namespace

extern "C" void HostDiscGuide(void) {
    HostDiscReport report;
    HostDiscState state = HostDiscCheck(&report);
    if (state == kDiscOk || HostGfxDrawing() == 0) {
        return; // without a screen, the game's first disc access reports it
    }
    StartScreen();
    HostBreadcrumb("DISC_GUIDE");
    HostDiscState logged = kDiscOk;
    for (unsigned nSecond = 0; state != kDiscOk; ++nSecond) {
        if (state != logged) {
            fprintf(stderr,
                    "DISC_GUIDE %s \"%s\" %s in %s\n",
                    StateName(state),
                    report.szName,
                    report.szGame,
                    Folder().c_str());
            logged = state;
        }
        ShowScreen(state, report, nSecond);
        for (int i = 0; i < 60; ++i) {
            HostWaitVblank();
        }
        state = HostDiscCheck(&report);
    }
    fprintf(stderr, "DISC_GUIDE done %s\n", report.szName);
}
