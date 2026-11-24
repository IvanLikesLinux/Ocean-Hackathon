#include <iostream>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <functional>
#include <algorithm>
#include <unordered_set>
#include <deque>
#include <chrono>
#include <thread>
#include <atomic>
#include <future>
#include <mutex>
#include <unordered_map>
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"

// ---- Build ----
// Linux:
//   g++ -std=c++17 -O2 -pthread OceanHackathon.cpp -o Trajectory $(pkg-config --cflags --libs raylib)
// macOS: built as a double-clickable app on GitHub by .github/workflows/build-macos.yml

enum Screen { SCREEN_START, SCREEN_LOCATIONS, SCREEN_LOADING, SCREEN_OCEAN };

// =====================================================================
//  2D UI HELPERS (unchanged)
// =====================================================================
void DrawPixelGrid(int width, int height, int spacing, int labelEvery) {
    const Color minor = {40, 40, 40, 255};
    const Color major = {80, 80, 80, 255};

    // Vertical lines, labeled with their x pixel along the top edge
    for (int x = 0; x <= width; x += spacing) {
        bool isMajor = (x % (spacing * labelEvery) == 0);
        DrawLine(x, 0, x, height, isMajor ? major : minor);
        if (isMajor) DrawText(TextFormat("%d", x), x + 3, 3, 10, GRAY);
    }

    // Horizontal lines, labeled with their y pixel along the left edge
    for (int y = 0; y <= height; y += spacing) {
        bool isMajor = (y % (spacing * labelEvery) == 0);
        DrawLine(0, y, width, y, isMajor ? major : minor);
        if (isMajor) DrawText(TextFormat("%d", y), 3, y + 3, 10, GRAY);
    }
}

// Draws text centered horizontally and vertically inside a rectangle
void DrawCenteredLabel(Rectangle r, const char* text, int size, Color color) {
    int w = MeasureText(text, size);
    DrawText(text,
             (int)(r.x + (r.width  - w)    / 2),
             (int)(r.y + (r.height - size) / 2),
             size, color);
}

// Draws a texture centered inside a rectangle, scaled to fit (keeps aspect ratio) with padding
void DrawTextureFit(Texture2D tex, Rectangle area, float padding) {
    float availW = area.width  - padding * 2;
    float availH = area.height - padding * 2;
    float s = availW / tex.width;
    if (availH / tex.height < s) s = availH / tex.height;

    float w = tex.width  * s;
    float h = tex.height * s;
    Rectangle srcRec = { 0, 0, (float)tex.width, (float)tex.height };
    Rectangle dstRec = { area.x + (area.width - w) / 2, area.y + (area.height - h) / 2, w, h };
    DrawTexturePro(tex, srcRec, dstRec, (Vector2){ 0, 0 }, 0.0f, WHITE);
}

// Source rectangle that makes a texture cover the whole screen (extra gets cropped).
// focusY: 0 = keep the top, 0.5 = center, 1 = keep the bottom
Rectangle CoverSource(Texture2D tex, int sw, int sh, float focusY) {
    float scale = (float)sw / tex.width;
    if ((float)sh / tex.height > scale) scale = (float)sh / tex.height;
    float srcW = sw / scale;
    float srcH = sh / scale;
    return { (tex.width - srcW) / 2.0f, (tex.height - srcH) * focusY, srcW, srcH };
}

// =====================================================================
//  OCEAN LOCATIONS
//  World units are metres. You spawn at (0, 0) above the water, looking along +Z.
//  Every value below is safe to tweak.
//
//  Real places and the real sun at 12:00 local time on 22 November 2026 (calculated with a solar-position
//  formula). "Facing" is the compass direction you look at when you arrive; the sun's azimuth below is
//  measured from there (+ = to your left), so the sun is in its true compass direction.
//    Great Barrier Reef  Davies Reef, off Townsville (18.8 S)  UTC+10  sun 88.3 deg up, compass 220 deg (SW)  facing N
//    Monterey Canyon     middle of Monterey Bay (36.8 N)       UTC-8   sun 33.0 deg up, compass 182 deg (S)   facing W, out to sea
//    Arctic              Disko Bay, Greenland (69.2 N)         UTC-2   sun  0.2 deg up, compass 164 deg (SSE) facing S
//                        (the sun only just clears the horizon at noon this late in the year)
// =====================================================================
struct OceanEnv {
    const char* name;
    float   sunAzimuth, sunElevation;   // degrees. azimuth 0 = straight ahead at spawn, + = to your left
    Vector3 sunColor, skyZenith, skyHorizon;
    float   cloudCover;                 // 0..1
    float   fogDensity;                 // distance haze per metre (bigger = hazier horizon)
    Vector3 waterDeep;                  // colour of the water column (what the seabed fades into)
    Vector3 waterSurface;               // colour of light scattered at the surface
    float   clarity;                    // metres. bigger = clearer water = seabed visible from deeper.
                                        // Deep sites are exaggerated on purpose so the bottom stays visible.
    Vector3 absorbRatio;                // how fast red/green/blue fade underwater (real water loses red first)
    float   waveScale;                  // wave steepness multiplier (0 = flat calm)
    float   waveLength;                 // wavelength multiplier (bigger = longer, slower swell)
    float   waveDir;                    // degrees, main swell direction
    float   foam;                       // whitecaps 0..1
    float   sprayRate;                  // spray bursts per second off the wave crests
    int     ambientKind;                // 0 = drifting sea mist, 1 = falling snow
    int     ambientCount;
    Color   planktonTint;               // particles suspended in the water
};

static const OceanEnv ENVS[3] = {
    {   // ---- Great Barrier Reef: shallow, clear, tropical. Lagoon floor ~13-23 m ----
        "Great Barrier Reef",
        -219.9f, 88.3f,                     // 12:00: almost straight overhead, slightly to the south-west
        { 1.00f, 0.96f, 0.88f }, { 0.14f, 0.40f, 0.84f }, { 0.62f, 0.80f, 0.95f },
        0.35f, 0.00007f,
        { 0.02f, 0.40f, 0.55f }, { 0.04f, 0.50f, 0.58f },
        40.0f, { 1.5f, 1.0f, 0.85f },      // gentle red loss keeps the coral colourful
        0.45f, 0.85f, 20.0f, 0.15f, 5.0f,
        0, 25, { 170, 255, 235, 255 }
    },
    {   // ---- Monterey Canyon: cold Pacific swell above a ~1,000 m deep submarine canyon ----
        "Monterey Canyon",
        88.3f, 33.0f,                       // 12:00: due south, which is on your left when facing out to sea
        { 1.00f, 0.90f, 0.75f }, { 0.33f, 0.50f, 0.74f }, { 0.78f, 0.82f, 0.86f },
        0.55f, 0.00022f,
        { 0.02f, 0.17f, 0.21f }, { 0.05f, 0.25f, 0.29f },
        1800.0f, { 3.2f, 1.0f, 0.75f },
        0.70f, 1.40f, -15.0f, 0.50f, 22.0f,
        0, 70, { 170, 235, 165, 255 }
    },
    {   // ---- Arctic: ~1,250 m deep basin, low polar sun, sea ice and icebergs ----
        "Arctic Bottom",
        16.5f, 0.2f,                        // 12:00: sitting on the horizon, south-south-east
        { 1.00f, 0.78f, 0.55f }, { 0.30f, 0.45f, 0.68f }, { 0.86f, 0.80f, 0.78f },
        0.25f, 0.00011f,
        { 0.01f, 0.11f, 0.17f }, { 0.03f, 0.16f, 0.23f },
        2200.0f, { 3.2f, 1.0f, 0.75f },
        0.25f, 0.75f, 40.0f, 0.05f, 0.0f,
        1, 1400, { 220, 240, 255, 255 }
    },
};

static Vector3 SunDirection(const OceanEnv& e) {
    float az = e.sunAzimuth * DEG2RAD, el = e.sunElevation * DEG2RAD;
    return { cosf(el) * sinf(az), sinf(el), cosf(el) * cosf(az) };
}

// =====================================================================
//  NOISE + RANDOM (CPU side)
// =====================================================================
// Runs f(0..n-1) spread over all CPU cores (the world is built a lot faster this way)
template <class F> static void ParallelFor(int n, F f) {
    int T = (int)std::thread::hardware_concurrency();
    T = std::max(1, std::min(T, 16));
    if (n < 2 || T == 1) { for (int i = 0; i < n; i++) f(i); return; }
    std::atomic<int> next(0);
    auto work = [&]() { for (;;) { int i = next.fetch_add(1); if (i >= n) break; f(i); } };
    std::vector<std::thread> th;
    for (int t = 1; t < std::min(T, n); t++) th.emplace_back(work);
    work();
    for (std::thread& t : th) t.join();
}

static float Hash2i(int x, int y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (h & 0xFFFFFF) / 16777215.0f;
}
static float Noise2(float x, float y) {
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - xi, fy = y - yi;
    float ux = fx * fx * (3 - 2 * fx), uy = fy * fy * (3 - 2 * fy);
    float a = Hash2i(xi, yi), b = Hash2i(xi + 1, yi), c = Hash2i(xi, yi + 1), d = Hash2i(xi + 1, yi + 1);
    return a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy;
}
static float Fbm2(float x, float y, int oct) {           // 0..1
    float s = 0, a = 0.5f, norm = 0;
    for (int i = 0; i < oct; i++) { s += a * Noise2(x, y); norm += a; x = x * 2.03f + 17.1f; y = y * 2.03f + 9.7f; a *= 0.5f; }
    return s / norm;
}
static float Ridged2(float x, float y, int oct) {        // 0..1, sharp ridges (mountains)
    float s = 0, a = 0.5f, norm = 0;
    for (int i = 0; i < oct; i++) { float n = 1 - fabsf(Noise2(x, y) * 2 - 1); s += a * n * n; norm += a; x = x * 2.03f + 17.1f; y = y * 2.03f + 9.7f; a *= 0.5f; }
    return s / norm;
}
static float SmoothStepF(float e0, float e1, float x) {
    float t = Clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// Small deterministic random generator (same chunk -> same coral every time)
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed * 2654435761u + 0x9E3779B9u) { if (s == 0) s = 1; for (int i = 0; i < 4; i++) next(); }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float f() { return (next() & 0xFFFFFF) / 16777216.0f; }
    float r(float a, float b) { return a + (b - a) * f(); }
    int   i(int a, int b) { return a + (int)(f() * (b - a + 1)); }     // inclusive
};
static uint32_t HashCell(int x, int z) { return (uint32_t)x * 73856093u ^ (uint32_t)z * 19349663u ^ 0x5bd1e995u; }

// =====================================================================
//  TERRAIN HEIGHT PER LOCATION  (y < 0 = seabed, y > 0 = land)
// =====================================================================
static const float TERRAIN_R = 8000.0f;   // terrain covers -R..R on both axes

// ---- Great Barrier Reef islands ----
struct ReefIsland { float x, z, r, peak; bool cay; };
static const ReefIsland REEF_ISLANDS[] = {
    {  -250.0f,   400.0f, 120.0f,   7.0f, true  },   // small palm cay close to where you start
    { -1900.0f,   900.0f, 650.0f, 210.0f, false },   // hilly, forested continental islands
    {  2300.0f,  1500.0f, 900.0f, 330.0f, false },
    {   700.0f,  4300.0f, 320.0f,  70.0f, false },
    {  -800.0f, -2500.0f, 220.0f,   6.0f, true  },
    {  2700.0f, -2000.0f, 520.0f, 150.0f, false },
};
static const int REEF_ISLAND_COUNT = sizeof(REEF_ISLANDS) / sizeof(REEF_ISLANDS[0]);
static const float ISLAND_PATCH = 2.3f;   // fine terrain patch half-size, in island radii

// Height of one island (sandy beach, then hills), continuing as a gentle underwater slope
static float ReefIslandHeight(const ReefIsland& I, float x, float z, float* dOut) {
    float dx = x - I.x, dz = z - I.z;
    float fr = 1.6f / I.r;
    float warp = (Fbm2(x * fr + I.x * 0.013f, z * fr + I.z * 0.017f, 3) - 0.5f) * 0.5f;   // wiggly coastline
    float d = sqrtf(dx * dx + dz * dz) / I.r * (1.0f + warp);
    *dOut = d;
    if (d < 1.0f) {
        float s     = 1.0f - d;
        float b     = fminf(32.0f / I.r, 0.35f);                  // ~32 m wide beach
        float beach = 2.2f * SmoothStepF(0.0f, b, s);
        float rough = I.cay ? 1.0f : 0.6f + 0.8f * Ridged2(x * 0.004f, z * 0.004f, 5);
        float hill  = (I.peak - 2.2f) * powf(SmoothStepF(b * 0.7f, b + 0.6f, s), 1.3f) * rough;
        return beach + fmaxf(hill, 0.0f);
    }
    return -(d - 1.0f) * I.r * 0.07f - 40.0f * SmoothStepF(1.15f, 1.6f, d);
}

// Rocky mounds ("bommies") that coral grows on
static float ReefBommieMask(float x, float z) {
    float patch = Fbm2(x * 0.008f + 31.0f, z * 0.008f + 77.0f, 4);
    return SmoothStepF(0.56f, 0.66f, patch) * SmoothStepF(15.0f, 45.0f, sqrtf(x * x + z * z));
}
static float ReefCoralDensity(float x, float z) {
    float reef = SmoothStepF(0.42f, 0.60f, Fbm2(x * 0.012f + 5.0f, z * 0.012f + 3.0f, 3));
    return 0.12f + 0.88f * fmaxf(reef, ReefBommieMask(x, z));
}
static float ReefSeagrassMask(float x, float z) {
    return SmoothStepF(0.50f, 0.62f, Fbm2(x * 0.02f + 40.0f, z * 0.02f - 20.0f, 3));
}

static float ReefHeight(float x, float z) {
    float h = -18.0f + (Fbm2(x * 0.004f, z * 0.004f, 4) - 0.5f) * 10.0f;       // lagoon floor, ~13-23 m deep
    float top = -2.0f - Fbm2(x * 0.06f, z * 0.06f, 3) * 4.0f;                    // bommie tops 2-6 m deep
    h = Lerp(h, top, ReefBommieMask(x, z));
    for (int k = 0; k < REEF_ISLAND_COUNT; k++) {
        const ReefIsland& I = REEF_ISLANDS[k];
        float dx = x - I.x, dz = z - I.z;
        if (dx * dx + dz * dz > (I.r * 2.3f) * (I.r * 2.3f)) continue;           // too far to matter
        float d;
        h = fmaxf(h, ReefIslandHeight(I, x, z, &d));
        float flat = -1.6f - 1.2f * Fbm2(x * 0.02f, z * 0.02f, 2);              // shallow fringing reef flat
        h = fmaxf(h, Lerp(flat, -40.0f, SmoothStepF(1.1f, 1.45f, d)));
    }
    return h;
}

static float MontereyHeight(float x, float z) {
    // A bay: coast on both sides and behind you, open ocean ahead (+Z)
    float wig        = (Fbm2(x * 0.0012f, z * 0.0012f, 4) - 0.5f) * 700.0f;
    float coastX     = 3000.0f + fmaxf(z - 1500.0f, 0.0f) * 0.7f;
    float inlandSide = fabsf(x) - coastX + wig;
    float inlandBack = (-z) - (2600.0f + 300.0f * sinf(x * 0.0011f)) + wig;
    float inland     = fmaxf(inlandSide, inlandBack);

    if (inland > 0.0f) {   // land: bluffs, golden hills, coastal mountains up to ~1,000 m
        float rise    = powf(SmoothStepF(0.0f, 3500.0f, inland), 0.8f);
        float ridges  = 0.45f + 0.75f * Ridged2(x * 0.0011f + 5.0f, z * 0.0011f + 9.0f, 5);
        float cliff   = 35.0f * SmoothStepF(0.0f, 120.0f, inland);
        float lowBack = Lerp(1.0f, 0.55f, SmoothStepF(-300.0f, 300.0f, inlandBack - inlandSide));
        return cliff + 1000.0f * rise * ridges * lowBack;
    }

    float off   = -inland;    // metres offshore
    float shelf = -(15.0f * SmoothStepF(0.0f, 150.0f, off) + fminf(off, 2600.0f) * 0.04f);

    // The canyon: a winding trench that starts near the head of the bay and deepens seaward
    float xc     = 280.0f * sinf(z / 1100.0f) + 120.0f * sinf(z / 430.0f + 1.0f);
    float w      = 330.0f + 0.06f * (z + 2600.0f);
    float t      = (x - xc) / w;
    float deep   = 1000.0f * (1.0f + 0.12f * (z / 3000.0f));
    float canyon = deep * SmoothStepF(-2500.0f, -900.0f, z) * expf(-t * t)
                 * (0.85f + 0.3f * Fbm2(x * 0.004f, z * 0.004f, 3));
    canyon *= SmoothStepF(0.0f, 600.0f, off);

    float bumps = (Fbm2(x * 0.01f, z * 0.01f, 3) - 0.5f) * 12.0f * SmoothStepF(0.0f, 200.0f, off);
    return shelf - canyon + bumps;
}

static float ArcticHeight(float x, float z) {
    float seabed = -1150.0f + (Fbm2(x * 0.0007f, z * 0.0007f, 5) - 0.5f) * 300.0f;
    float wig    = (Fbm2(z * 0.0009f + 3.0f, x * 0.0009f, 4) - 0.5f) * 900.0f;
    float inland = x - 2900.0f + wig;   // a mountainous, glaciated coast on your left
    float h;

    if (inland > 0.0f) {
        float rise   = powf(SmoothStepF(0.0f, 2600.0f, inland), 0.7f);
        float ridges = 0.45f + 0.8f * Ridged2(x * 0.0014f, z * 0.0014f, 5);
        h = 25.0f * SmoothStepF(0.0f, 80.0f, inland) + 1050.0f * rise * ridges;
        // fjords cut into the mountains
        float v = fabsf(sinf(z * 0.0018f + Fbm2(x * 0.0012f, 7.0f, 3) * 4.0f));
        h -= (1.0f - SmoothStepF(0.0f, 0.25f, v)) * 700.0f * SmoothStepF(0.0f, 400.0f, inland);
    } else {
        float off = -inland;
        h = Lerp(0.0f, seabed, powf(SmoothStepF(0.0f, 2400.0f, off), 0.8f));
    }

    // A distant snowy island on your right
    float dx = x + 4200.0f, dz = z - 2600.0f;
    float d  = sqrtf(dx * dx + dz * dz) / 1300.0f * (1.0f + (Fbm2(x * 0.002f, z * 0.002f, 3) - 0.5f) * 0.5f);
    float isl = 650.0f * (1.0f - d * d) * (d < 1.0f ? 0.5f + 0.8f * Ridged2(x * 0.002f + 40.0f, z * 0.002f, 5) : 1.0f);
    return fmaxf(h, isl);
}

// Small-scale shape for dry land: rocky knolls, gullies and bumps the big shapes don't have.
// Only on land above the beach, and it only ever raises the ground, so the coastline stays put.
static float LandRelief(int loc, float x, float z, float h) {
    float k = SmoothStepF(2.5f, 14.0f, h);
    if (k <= 0.0f) return 0.0f;
    float knolls = Ridged2(x * 0.017f + 3.1f, z * 0.017f - 7.3f, 3);          // ~60 m rocky ridges and knolls
    float bumps  = Fbm2(x * 0.085f + 11.0f, z * 0.085f + 2.0f, 3);            // ~12 m bumps
    float rocks  = Ridged2(x * 0.31f - 5.0f, z * 0.31f + 9.0f, 2);            // ~3 m lumps (only seen up close)
    float scale  = loc == 0 ? 1.0f : 1.5f;
    return k * scale * (7.0f * knolls * knolls + 1.8f * bumps + 0.5f * rocks * rocks);
}

static float LocationHeight(int loc, float x, float z) {
    float h = (loc == 0) ? ReefHeight(x, z) : (loc == 1) ? MontereyHeight(x, z) : ArcticHeight(x, z);
    h += LandRelief(loc, x, z, h);
    // sink everything into the sea near the edge of the terrain so there is no hard cut-off
    float edge = SmoothStepF(0.78f * TERRAIN_R, 0.97f * TERRAIN_R, fmaxf(fabsf(x), fabsf(z)));
    return Lerp(h, fminf(h, -150.0f), edge);
}

// ---- Land regions: where the land gets its own fine terrain mesh ----
// The big terrain mesh is coarse far from the start (its triangles are ~60 m across 3 km out), so every
// stretch of land you can see up close gets a detailed patch laid on top, and the big mesh is pushed down
// underneath it (deep, so it can't poke through in valleys).
struct LandRegion {
    float cx, cz, hx, hz;     // centre and half-size
    float cell;               // grid spacing in the core (metres)
    float coreHx, coreHz;     // half-size of the evenly spaced core; outside it the cells grow toward the edge
    float sink, edge;         // how far the big terrain is pushed down underneath, and where that starts (0..1)
    int skirt = 15;           // which edges hang down to hide cracks: 1 = -x, 2 = +x, 4 = -z, 8 = +z (not where two patches meet)
};
static std::vector<LandRegion> MakeLandRegions(int loc) {
    std::vector<LandRegion> R[3];
    {
        for (int k = 0; k < REEF_ISLAND_COUNT; k++) {          // every reef island
            const ReefIsland& I = REEF_ISLANDS[k];
            float half = I.r * ISLAND_PATCH, core = fminf(I.r * 1.3f, half);
            float cell = I.cay ? (I.r < 150.0f ? 1.8f : 2.4f) : I.r < 400.0f ? 3.5f : 5.0f;
            R[0].push_back({ I.x, I.z, half, half, cell, core, core, 6.0f, 0.9f });
        }
        // Monterey: the bay's three shores (behind you and on both sides)
        // (the side patches meet the back one along z = -1700, so those edges get no skirt)
        R[1].push_back({     0.0f, -2700.0f, 4200.0f, 1000.0f, 8.0f, 4200.0f, 1000.0f, 80.0f, 0.95f, 1 | 2 | 4 });
        R[1].push_back({  3250.0f,  1075.0f,  950.0f, 2775.0f, 8.0f,  950.0f, 2775.0f, 80.0f, 0.95f, 1 | 2 | 8 });
        R[1].push_back({ -3250.0f,  1075.0f,  950.0f, 2775.0f, 8.0f,  950.0f, 2775.0f, 80.0f, 0.95f, 1 | 2 | 8 });
        // Arctic: the mountain coast on your left, and the snowy island on your right
        R[2].push_back({  3300.0f,     0.0f, 1300.0f, 3600.0f, 8.0f, 1300.0f, 3600.0f, 80.0f, 0.95f });
        R[2].push_back({ -4200.0f,  2600.0f, 1500.0f, 1500.0f, 12.0f, 1500.0f, 1500.0f, 80.0f, 0.95f });
    }
    return R[loc];
}
static const std::vector<LandRegion>& LandRegions(int loc) {   // made once (safe to call from worker threads)
    static const std::vector<LandRegion> R[3] = { MakeLandRegions(0), MakeLandRegions(1), MakeLandRegions(2) };
    return R[loc];
}
// Grid coordinates: evenly spaced 'cell' within +-core of the centre, then growing (x1.12 per cell) out to +-half
static std::vector<float> CoreAxis(float c, float half, float core, float cell) {
    std::vector<float> pos;
    float x = 0.0f, step = cell;
    while (x < half - 1e-3f) {
        pos.push_back(x);
        if (x >= core) step = fminf(step * 1.12f, 60.0f);
        x = fminf(x + step, half);
    }
    pos.push_back(half);
    std::vector<float> a;
    for (int i = (int)pos.size() - 1; i > 0; i--) a.push_back(c - pos[i]);
    for (float p : pos) a.push_back(c + p);
    return a;
}
static float TerrainMeshHeight(int loc, float x, float z) {
    float h = LocationHeight(loc, x, z);
    for (const LandRegion& R : LandRegions(loc)) {
        float q = fmaxf(fabsf(x - R.cx) / R.hx, fabsf(z - R.cz) / R.hz);
        if (q < 1.0f) h -= R.sink * SmoothStepF(1.0f, R.edge, q);
    }
    return h;
}

static Vector3 Mix3(Vector3 a, Vector3 b, float t) { return Vector3Lerp(a, b, Clamp(t, 0.0f, 1.0f)); }
static Color ToColor(Vector3 c) {
    return { (unsigned char)(Clamp(c.x, 0.0f, 1.0f) * 255), (unsigned char)(Clamp(c.y, 0.0f, 1.0f) * 255),
             (unsigned char)(Clamp(c.z, 0.0f, 1.0f) * 255), 255 };
}
static Color Shade(Color c, float k) {
    return { (unsigned char)Clamp(c.r * k, 0.0f, 255.0f), (unsigned char)Clamp(c.g * k, 0.0f, 255.0f),
             (unsigned char)Clamp(c.b * k, 0.0f, 255.0f), c.a };
}
// Vertex alpha is used as "how much this vertex sways" (0 = rigid). See WORLD_VS.
static Color WithSway(Color c, float sway) { c.a = (unsigned char)(255.0f * (1.0f - Clamp(sway, 0.0f, 1.0f))); return c; }
// Sway for tall seaweed: t = 0 at the bottom .. 1 at the top. Uses the "big sway" band so the top swings metres.
static Color WithTallSway(Color c, float t) {
    t = Clamp(t, 0.0f, 1.0f);
    return WithSway(c, t < 0.1f ? t * 9.5f : 0.9605f + 0.0395f * (t - 0.1f) / 0.9f);   // 0.9605 = first step of the big-sway band, so there is no kink
}

// =====================================================================
//  SETTLEMENTS - villages, buildings, piers and moored boats. Worked out once from the terrain, so they
//  are the same every visit (and safe to read from the worker threads that build the land).
// =====================================================================
enum VillageStyle { VS_THATCH, VS_RESORT, VS_STATION, VS_HARBOR, VS_TOWN, VS_PIERTOWN, VS_ARCTIC };
enum BuildingKind { BK_HUT, BK_RESORT, BK_STATION, BK_HOUSE, BK_ARCTIC, BK_CHURCH, BK_LIGHTHOUSE, BK_STACK, BK_SHED };
enum BoatKind     { BOAT_CANOE, BOAT_DINGHY, BOAT_SAIL, BOAT_FISHING, BOAT_KAYAK, BOAT_COUNT };
struct Village  { float x, z, r; int style; Vector3 seaward, shore; };
struct Building {
    int kind, village;
    float x, z, yaw;          // centre and facing (the front door faces local +z)
    float w, d, h;            // width, depth, wall height per floor
    int floors;
    float floor, ground;      // floor level, and the lowest ground under it (foundation goes down to here)
    uint32_t seed;
    Color wall, roof;
};
struct Pier    { Vector3 a, b; float width; };          // straight jetty from a (on the shore) to b (out at sea)
struct Mooring { int boat; float x, z, yaw; };
struct Settlements {
    std::vector<Village> villages;
    std::vector<Building> buildings;
    std::vector<Pier> piers;
    std::vector<Mooring> boats;
};

// Walk from 'start' (in the sea) along 'dir' until the ground rises out of the water
static bool FindShore(int loc, Vector3 start, Vector3 dir, Vector3* shore) {
    for (float d = 0.0f; d < 7000.0f; d += 3.0f) {
        float x = start.x + dir.x * d, z = start.z + dir.z * d;
        if (LocationHeight(loc, x, z) > 0.6f) { *shore = { x, 0.0f, z }; return true; }
    }
    return false;
}
static Vector3 LocalToWorld(float cx, float cz, float yaw, float lx, float lz) {   // yaw 0: local +z = world +z
    float c = cosf(yaw), s = sinf(yaw);
    return { cx + lx * c + lz * s, 0.0f, cz - lx * s + lz * c };
}
// Can a building of this size stand here? Fills in its floor level and the lowest ground under it.
static bool FitBuilding(int loc, Building& b, float minH, float maxSlope, const std::vector<Building>& others) {
    for (const Building& o : others) {
        float need = 0.5f * (sqrtf(b.w * b.w + b.d * b.d) + sqrtf(o.w * o.w + o.d * o.d)) * 0.8f + 2.5f;
        if (hypotf(o.x - b.x, o.z - b.z) < need) return false;
    }
    float lo = 1e9f, hi = -1e9f;
    for (int k = 0; k < 9; k++) {
        float lx = (k % 3 - 1) * b.w * 0.6f, lz = (k / 3 - 1) * b.d * 0.6f;   // footprint plus a little margin
        Vector3 p = LocalToWorld(b.x, b.z, b.yaw, lx, lz);
        float h = LocationHeight(loc, p.x, p.z);
        lo = fminf(lo, h); hi = fmaxf(hi, h);
    }
    if (lo < minH || hi - lo > maxSlope * 0.6f * (b.w + b.d)) return false;
    b.ground = lo - 0.4f;
    b.floor  = hi + (b.kind == BK_HUT ? 0.9f : b.kind == BK_ARCTIC ? 0.5f : 0.25f);   // huts on stilts, Arctic houses on footings
    return true;
}
static Color PickColor(Rng& rng, const Vector3* pal, int n) { return ToColor(Vector3Scale(pal[rng.i(0, n - 1)], rng.r(0.9f, 1.05f))); }

static Settlements MakeSettlements(int loc) {
    Settlements S;
    struct Spec { Vector3 start, dir; float r; int style; float pier; };
    std::vector<Spec> specs;
    if (loc == 0) {               // reef islands: start in the water on the side facing you, walk in to the beach
        struct { int island; float turn, r; int style; float pier; } R[] = {
            { 1,  0.30f, 170.0f, VS_THATCH,   45.0f },    // village of thatched huts
            { 2, -0.20f, 230.0f, VS_RESORT,  140.0f },    // island resort with a marina
            { 0,  0.00f,  45.0f, VS_STATION,  70.0f },    // little research station on the cay next to you
            { 5,  0.25f, 140.0f, VS_THATCH,   35.0f },
            { 3,  0.00f,  70.0f, VS_THATCH,   25.0f },    // fishing hamlet
        };
        for (auto& v : R) {
            const ReefIsland& I = REEF_ISLANDS[v.island];
            float a = atan2f(-I.z, -I.x) + v.turn;                                 // toward where you start
            Vector3 start = { I.x + cosf(a) * I.r * 1.6f, 0, I.z + sinf(a) * I.r * 1.6f };
            specs.push_back({ start, Vector3Normalize({ I.x - start.x, 0, I.z - start.z }), v.r, v.style, v.pier });
        }
    } else if (loc == 1) {        // Monterey Bay: harbour behind you, a town on each side
        specs.push_back({ { 0, 0, -1800 }, { 0, 0, -1 }, 280.0f, VS_HARBOR,   90.0f });
        specs.push_back({ { 1800, 0, -500 }, { 1, 0, 0 }, 340.0f, VS_TOWN,   160.0f });
        specs.push_back({ { -1800, 0, 500 }, { -1, 0, 0 }, 320.0f, VS_PIERTOWN, 450.0f });
    } else {                      // Greenland: a village on the mainland coast, and one on the island
        specs.push_back({ { 2200, 0, 300 }, { 1, 0, 0 }, 300.0f, VS_ARCTIC, 60.0f });
        specs.push_back({ { -2600, 0, 2300 }, Vector3Normalize({ -1, 0, 0.15f }), 210.0f, VS_ARCTIC, 40.0f });
    }

    for (size_t vi = 0; vi < specs.size(); vi++) {
        const Spec& sp = specs[vi];
        Vector3 shore;
        if (!FindShore(loc, sp.start, sp.dir, &shore)) continue;
        Village V;
        V.style = sp.style; V.r = sp.r; V.shore = shore; V.seaward = Vector3Negate(sp.dir);
        V.x = shore.x + sp.dir.x * sp.r * 0.6f; V.z = shore.z + sp.dir.z * sp.r * 0.6f;
        int vid = (int)S.villages.size();
        S.villages.push_back(V);
        Rng rng(7000 + loc * 100 + (int)vi);
        float faceSea = atan2f(V.seaward.x, V.seaward.z);
        Vector3 along = { -V.seaward.z, 0, V.seaward.x };

        // ---- special buildings first ----
        auto place = [&](Building b, float minH, float slope) -> bool {
            for (int t = 0; t < 40; t++) {
                Building c = b;
                if (t > 0) { c.x += rng.r(-1, 1) * (8.0f + t * 3.0f); c.z += rng.r(-1, 1) * (8.0f + t * 3.0f); }
                if (FitBuilding(loc, c, minH, slope, S.buildings)) { S.buildings.push_back(c); return true; }
            }
            return false;
        };
        if (sp.style == VS_HARBOR) {             // two tall power-station chimneys behind the harbour
            for (int k = 0; k < 2; k++) {
                Building b = {};
                b.kind = BK_STACK; b.village = vid; b.w = b.d = 12.0f; b.h = 150.0f; b.floors = 1; b.seed = rng.next();
                Vector3 p = LocalToWorld(V.x, V.z, faceSea, (k - 0.5f) * 40.0f, -0.6f * V.r);
                b.x = p.x; b.z = p.z; b.yaw = faceSea;
                b.wall = ToColor({ 0.85f, 0.85f, 0.83f }); b.roof = ToColor({ 0.75f, 0.15f, 0.12f });
                place(b, 2.0f, 2.0f);
            }
        }
        if (sp.style == VS_TOWN) {               // lighthouse out on the point, with the keeper's house
            Vector3 p = { shore.x + along.x * V.r * 0.9f, 0, shore.z + along.z * V.r * 0.9f }, pt;
            if (FindShore(loc, Vector3Add(p, Vector3Scale(V.seaward, 300.0f)), Vector3Negate(V.seaward), &pt)) {
                Building b = {};
                b.kind = BK_LIGHTHOUSE; b.village = vid; b.w = b.d = 6.0f; b.h = 17.0f; b.floors = 1; b.seed = rng.next();
                b.x = pt.x - V.seaward.x * 16.0f; b.z = pt.z - V.seaward.z * 16.0f; b.yaw = faceSea;
                b.wall = ToColor({ 0.95f, 0.95f, 0.92f }); b.roof = ToColor({ 0.70f, 0.12f, 0.10f });
                if (place(b, 2.0f, 1.0f)) {
                    Building k = S.buildings.back();
                    k.kind = BK_HOUSE; k.w = 8.0f; k.d = 10.0f; k.h = 3.0f; k.floors = 1; k.seed = rng.next();
                    k.x -= V.seaward.x * 14.0f + along.x * 6.0f; k.z -= V.seaward.z * 14.0f + along.z * 6.0f;
                    k.wall = ToColor({ 0.95f, 0.95f, 0.90f }); k.roof = ToColor({ 0.55f, 0.20f, 0.15f });
                    place(k, 2.0f, 0.6f);
                }
            }
        }
        if (sp.style == VS_ARCTIC) {             // wooden church near the middle
            Building b = {};
            b.kind = BK_CHURCH; b.village = vid; b.w = 9.0f; b.d = 18.0f; b.h = 5.5f; b.floors = 1; b.seed = rng.next();
            b.x = V.x; b.z = V.z; b.yaw = faceSea;
            b.wall = ToColor({ 0.62f, 0.12f, 0.10f }); b.roof = ToColor({ 0.15f, 0.15f, 0.17f });
            place(b, 2.0f, 0.9f);
        }

        // ---- ordinary buildings on a jittered grid ----
        float cell = sp.style == VS_RESORT ? 22.0f : sp.style == VS_STATION ? 15.0f : sp.style == VS_THATCH ? 15.0f
                   : sp.style == VS_ARCTIC ? 16.0f : 18.0f;
        bool grid = sp.style == VS_TOWN || sp.style == VS_PIERTOWN || sp.style == VS_HARBOR;   // towns have straight streets
        int maxCount = sp.style == VS_STATION ? 6 : 1000;
        int n = (int)(V.r / cell) + 1;
        std::vector<Vector3> cells;
        for (int j = -n; j <= n; j++)
            for (int i = -n; i <= n; i++) cells.push_back({ (float)i, 0, (float)j });
        std::sort(cells.begin(), cells.end(), [](const Vector3& a, const Vector3& b) { return a.x * a.x + a.z * a.z < b.x * b.x + b.z * b.z; });
        int count = 0;
        for (const Vector3& c : cells) {
            if (count >= maxCount) break;
            float lu = (c.x + 0.5f) * cell, lv = (c.z + 0.5f) * cell;   // lu along the coast, lv out to sea
            if (!grid) { lu += rng.r(-0.3f, 0.3f) * cell; lv += rng.r(-0.3f, 0.3f) * cell; }
            if (lu * lu + lv * lv > V.r * V.r) continue;
            Vector3 p = LocalToWorld(V.x, V.z, faceSea, lu, lv);
            Building b = {};
            b.village = vid; b.x = p.x; b.z = p.z; b.seed = rng.next(); b.floors = 1;
            b.yaw = grid ? faceSea + (rng.f() < 0.5f ? 0.0f : PI) : faceSea + rng.r(-0.45f, 0.45f);
            float minH = 1.4f, slope = 0.4f;
            switch (sp.style) {
                case VS_THATCH:
                case VS_RESORT:
                    if (sp.style == VS_RESORT && hypotf(p.x - shore.x, p.z - shore.z) > 70.0f) {
                        static const Vector3 wall[] = { { 0.96f, 0.95f, 0.90f }, { 0.95f, 0.90f, 0.80f } };
                        static const Vector3 roof[] = { { 0.72f, 0.35f, 0.22f }, { 0.35f, 0.45f, 0.42f } };
                        b.kind = BK_RESORT; b.w = rng.r(14.0f, 20.0f); b.d = rng.r(8.0f, 10.0f); b.h = 3.2f; b.floors = rng.i(2, 3);
                        b.wall = PickColor(rng, wall, 2); b.roof = PickColor(rng, roof, 2);
                    } else {
                        b.kind = BK_HUT; b.w = rng.r(4.5f, 7.0f); b.d = rng.r(4.0f, 6.0f); b.h = 2.2f;
                        b.wall = ToColor(Mix3({ 0.74f, 0.60f, 0.40f }, { 0.62f, 0.48f, 0.30f }, rng.f()));
                        b.roof = ToColor(Mix3({ 0.72f, 0.60f, 0.36f }, { 0.58f, 0.46f, 0.28f }, rng.f()));
                    }
                    minH = 1.2f; slope = 0.35f;
                    break;
                case VS_STATION:
                    b.kind = BK_STATION; b.w = rng.r(8.0f, 12.0f); b.d = rng.r(5.0f, 7.0f); b.h = 3.0f;
                    b.wall = ToColor({ 0.93f, 0.93f, 0.90f }); b.roof = ToColor({ 0.70f, 0.72f, 0.72f });
                    minH = 1.0f; slope = 0.3f;
                    break;
                case VS_HARBOR:
                    if (hypotf(p.x - shore.x, p.z - shore.z) < 120.0f) {        // canneries and boat sheds by the water
                        b.kind = BK_SHED; b.w = rng.r(16.0f, 26.0f); b.d = rng.r(12.0f, 16.0f); b.h = 6.0f;
                        static const Vector3 wall[] = { { 0.55f, 0.50f, 0.45f }, { 0.62f, 0.30f, 0.22f }, { 0.75f, 0.72f, 0.65f } };
                        b.wall = PickColor(rng, wall, 3); b.roof = ToColor({ 0.45f, 0.47f, 0.48f });
                        break;
                    }
                    // fall through: houses further back
                case VS_TOWN:
                case VS_PIERTOWN: {
                    static const Vector3 wall[] = { { 0.96f, 0.92f, 0.70f }, { 0.70f, 0.80f, 0.68f }, { 0.68f, 0.80f, 0.90f },
                                                    { 0.97f, 0.96f, 0.92f }, { 0.97f, 0.80f, 0.68f }, { 0.80f, 0.74f, 0.88f } };
                    static const Vector3 roof[] = { { 0.35f, 0.35f, 0.38f }, { 0.45f, 0.32f, 0.25f }, { 0.65f, 0.30f, 0.20f } };
                    b.kind = BK_HOUSE; b.w = rng.r(8.0f, 11.0f); b.d = rng.r(9.0f, 12.0f); b.h = 3.0f; b.floors = rng.f() < 0.35f ? 2 : 1;
                    b.wall = PickColor(rng, wall, 6); b.roof = PickColor(rng, roof, 3);
                    minH = 2.0f; slope = 0.45f;
                    break;
                }
                case VS_ARCTIC: {
                    static const Vector3 wall[] = { { 0.78f, 0.12f, 0.10f }, { 0.95f, 0.78f, 0.18f }, { 0.15f, 0.33f, 0.68f },
                                                    { 0.20f, 0.55f, 0.35f }, { 0.20f, 0.62f, 0.68f }, { 0.92f, 0.45f, 0.15f } };
                    b.kind = BK_ARCTIC; b.w = rng.r(6.0f, 9.0f); b.d = rng.r(7.0f, 10.0f); b.h = 2.8f; b.floors = rng.f() < 0.3f ? 2 : 1;
                    b.wall = PickColor(rng, wall, 6); b.roof = ToColor(Mix3({ 0.12f, 0.12f, 0.14f }, { 0.25f, 0.24f, 0.24f }, rng.f()));
                    minH = 2.0f; slope = 0.38f;               // they stand on stone footings on the rocks
                    break;
                }
            }
            if (FitBuilding(loc, b, minH, slope, S.buildings)) { S.buildings.push_back(b); count++; }
        }

        // ---- a pier straight out to sea, with boats tied up along it ----
        if (sp.pier > 0.0f) {
            Vector3 a = { shore.x - V.seaward.x * 6.0f, 0, shore.z - V.seaward.z * 6.0f };
            float L = sp.pier;
            while (L < sp.pier * 3.0f && LocationHeight(loc, shore.x + V.seaward.x * L, shore.z + V.seaward.z * L) > -3.0f) L += 10.0f;
            Vector3 b = { shore.x + V.seaward.x * L, 0, shore.z + V.seaward.z * L };
            float width = sp.style == VS_PIERTOWN ? 12.0f : sp.style == VS_RESORT || sp.style == VS_TOWN ? 4.5f : 2.6f;
            S.piers.push_back({ a, b, width });
            int boatA = loc == 0 ? (sp.style == VS_RESORT ? BOAT_SAIL : BOAT_CANOE) : loc == 1 ? BOAT_FISHING : BOAT_FISHING;
            int boatB = loc == 0 ? BOAT_DINGHY : loc == 1 ? BOAT_SAIL : BOAT_KAYAK;
            float yawP = atan2f(V.seaward.x, V.seaward.z);
            for (float t = 30.0f; t < L - 6.0f; t += 16.0f) {
                for (int side = -1; side <= 1; side += 2) {
                    if (rng.f() < 0.35f) continue;
                    float off = 0.5f * width + 2.6f;
                    float x = shore.x + V.seaward.x * t + along.x * off * side, z = shore.z + V.seaward.z * t + along.z * off * side;
                    if (LocationHeight(loc, x, z) > -1.5f) continue;
                    S.boats.push_back({ rng.f() < 0.6f ? boatA : boatB, x, z, yawP + (rng.f() < 0.5f ? 0.0f : PI) });
                }
            }
        }
        // a few boats at anchor off the village
        for (int k = 0; k < 6; k++) {
            float t = rng.r(40.0f, 220.0f), u = rng.r(-1.0f, 1.0f) * V.r;
            float x = shore.x + V.seaward.x * t + along.x * u, z = shore.z + V.seaward.z * t + along.z * u;
            if (LocationHeight(loc, x, z) > -2.5f) continue;
            int kind = loc == 0 ? (rng.f() < 0.5f ? BOAT_SAIL : BOAT_DINGHY) : loc == 1 ? (rng.f() < 0.5f ? BOAT_SAIL : BOAT_FISHING) : BOAT_FISHING;
            S.boats.push_back({ kind, x, z, rng.r(0, 2.0f * PI) });
        }
    }
    return S;
}
static const Settlements& GetSettlements(int loc) {   // made once, the first time it's needed
    static const Settlements S[3] = { MakeSettlements(0), MakeSettlements(1), MakeSettlements(2) };
    return S[loc];
}

// Ground colour inside villages: streets and lawns in the towns, sandy earth or gravel around huts and houses.
// Returns how strongly it replaces the natural ground colour (0 = not in a village).
static float VillageGround(int loc, float x, float z, float h, Vector3* c) {
    if (h < 0.3f) return 0.0f;
    const Settlements& S = GetSettlements(loc);
    for (size_t vi = 0; vi < S.villages.size(); vi++) {
        const Village& V = S.villages[vi];
        float dx = x - V.x, dz = z - V.z, d2 = dx * dx + dz * dz;
        if (d2 > (V.r * 1.2f) * (V.r * 1.2f)) continue;
        float d = sqrtf(d2) / V.r;
        float n = Fbm2(x * 0.07f, z * 0.07f, 2);
        float yard = 0.0f;                                       // packed ground around each building
        for (const Building& b : S.buildings) {
            if (b.village != (int)vi) continue;
            float rr = 0.6f * fmaxf(b.w, b.d) + 2.5f, e = hypotf(x - b.x, z - b.z);
            if (e < rr + 3.0f) yard = fmaxf(yard, SmoothStepF(rr + 3.0f, rr, e));
        }
        if (V.style == VS_TOWN || V.style == VS_PIERTOWN || V.style == VS_HARBOR) {
            float yaw = atan2f(V.seaward.x, V.seaward.z), cs = cosf(yaw), sn = sinf(yaw);
            float lu = dx * cs - dz * sn, lv = dx * sn + dz * cs;    // the frame the houses were laid out in
            float su = fabsf(fmodf(fabsf(lu), 54.0f) - 27.0f), sv = fabsf(fmodf(fabsf(lv), 54.0f) - 27.0f);
            bool street = (su > 23.5f || sv > 23.5f) && d < 1.0f;
            Vector3 lawn = Mix3({ 0.34f, 0.50f, 0.22f }, { 0.50f, 0.54f, 0.30f }, n);
            *c = street ? Vector3{ 0.31f, 0.31f, 0.32f } : Mix3(lawn, { 0.48f, 0.44f, 0.38f }, yard * 0.4f);
            return street ? 1.0f : SmoothStepF(1.2f, 0.95f, d);
        }
        *c = V.style == VS_ARCTIC ? Mix3({ 0.46f, 0.44f, 0.41f }, { 0.56f, 0.53f, 0.49f }, n)    // gravel
                                  : Mix3({ 0.80f, 0.70f, 0.52f }, { 0.68f, 0.58f, 0.42f }, n);   // sandy earth
        return fmaxf(yard, SmoothStepF(0.45f, 0.2f, d));
    }
    return 0.0f;
}

static Color TerrainColor(int loc, float x, float z, float h, float ny) {
    float n  = Fbm2(x * 0.02f + 11.0f, z * 0.02f + 5.0f, 3);   // small patches
    float n2 = Fbm2(x * 0.0025f, z * 0.0025f, 3);              // large patches
    Vector3 c;

    if (loc == 0) {   // reef: peach sand, rocky bommies, jungle-green islands
        Vector3 sandWet = { 0.84f, 0.70f, 0.58f }, sandDry = { 0.97f, 0.85f, 0.74f }, seaSand = { 0.94f, 0.87f, 0.77f };
        if (h < -0.3f) {
            float rock = ReefBommieMask(x, z);
            c = Mix3(Vector3Scale(seaSand, 0.92f + 0.16f * n), Mix3({ 0.60f, 0.56f, 0.62f }, { 0.50f, 0.48f, 0.56f }, n), rock);
            c = Mix3(c, { 0.55f, 0.66f, 0.42f }, ReefSeagrassMask(x, z) * (1.0f - rock) * 0.5f);
        } else if (h < 0.5f) {
            c = sandWet;
        } else if (h < 2.6f) {
            c = Mix3(sandWet, sandDry, SmoothStepF(0.5f, 1.2f, h));
        } else {
            Vector3 grass  = Mix3({ 0.22f, 0.45f, 0.16f }, { 0.30f, 0.52f, 0.20f }, n);
            Vector3 forest = Mix3({ 0.10f, 0.30f, 0.10f }, { 0.16f, 0.36f, 0.12f }, n);
            c = Mix3(grass, forest, SmoothStepF(6.0f, 14.0f, h));
            c = Mix3({ 0.50f, 0.45f, 0.38f }, c, SmoothStepF(0.55f, 0.8f, ny));
            c = Mix3(sandDry, c, SmoothStepF(2.6f, 4.0f, h));
        }
    } else if (loc == 1) {   // Monterey
        if (h < -0.4f) {
            c = Mix3({ 0.42f, 0.40f, 0.34f }, { 0.30f, 0.29f, 0.27f }, SmoothStepF(0.9f, 0.6f, ny));
            c = Vector3Scale(c, 0.85f + 0.3f * n);
        } else if (h < 6.0f && ny > 0.85f) {
            c = { 0.82f, 0.76f, 0.60f };
        } else {
            Vector3 grass  = Mix3({ 0.66f, 0.58f, 0.33f }, { 0.55f, 0.50f, 0.30f }, n);
            Vector3 forest = { 0.17f, 0.27f, 0.13f };
            Vector3 land   = Mix3(grass, forest, SmoothStepF(0.5f, 0.65f, n2 + h * 0.0002f));
            c = Mix3({ 0.47f, 0.42f, 0.36f }, land, SmoothStepF(0.55f, 0.8f, ny));
        }
    } else {   // Arctic
        if (h < -0.4f) {
            c = Mix3({ 0.33f, 0.34f, 0.36f }, { 0.24f, 0.25f, 0.27f }, n);
        } else {
            Vector3 rock = Mix3({ 0.28f, 0.27f, 0.28f }, { 0.38f, 0.36f, 0.35f }, n);
            float snow = SmoothStepF(0.6f, 0.78f, ny) * SmoothStepF(10.0f, 60.0f, h);
            c = Mix3(rock, { 0.93f, 0.95f, 0.99f }, snow);
            // tundra: low green-brown plants on the gentler, lower slopes
            float tundra = SmoothStepF(0.75f, 0.9f, ny) * SmoothStepF(250.0f, 60.0f, h) * SmoothStepF(1.5f, 6.0f, h) * (1.0f - snow);
            c = Mix3(c, Mix3({ 0.36f, 0.38f, 0.22f }, { 0.48f, 0.40f, 0.26f }, n), tundra * 0.85f);
        }
    }
    if (h > 0.5f) {                     // bare rock where the ground is steep or knobbly
        float knob = Ridged2(x * 0.017f + 3.1f, z * 0.017f - 7.3f, 3);
        float rock = fmaxf(SmoothStepF(0.80f, 0.62f, ny), SmoothStepF(0.72f, 0.9f, knob) * SmoothStepF(0.9f, 0.75f, ny)) * SmoothStepF(3.0f, 8.0f, h);
        Vector3 rc = loc == 0 ? Vector3{ 0.52f, 0.47f, 0.40f } : loc == 1 ? Vector3{ 0.50f, 0.45f, 0.38f } : Vector3{ 0.33f, 0.32f, 0.33f };
        if (loc != 2) c = Mix3(c, Vector3Scale(rc, 0.85f + 0.3f * n), rock * 0.8f);
        Vector3 vg;
        float vb = VillageGround(loc, x, z, h, &vg);
        if (vb > 0.0f) c = Mix3(c, vg, vb);
    }
    return ToColor(c);
}

// =====================================================================
//  WAVES (same Gerstner formula on the CPU and in the shader)
// =====================================================================
struct OceanWave { float dx, dz, steep, length; };
static const int WAVE_COUNT = 12;

// A small wave "spectrum": long swell running with the wind, plus shorter chop that is
// smaller and scattered over more directions - the mix you see on real open water.
static void MakeWaves(const OceanEnv& e, OceanWave* out, float* ampSum) {
    Rng rng(4242);
    const float Lmax = 70.0f, Lmin = 3.2f;   // longest / shortest wavelength (m), before waveLength scaling
    *ampSum = 0;
    for (int i = 0; i < WAVE_COUNT; i++) {
        float t = (float)i / (WAVE_COUNT - 1);
        float L = Lmax * powf(Lmin / Lmax, t) * e.waveLength;
        float spread = (15.0f + 55.0f * t) * (rng.f() * 2.0f - 1.0f);   // short waves wander further from the wind
        float a = (e.waveDir + spread) * DEG2RAD;
        out[i] = { cosf(a), sinf(a), 0.075f * (1.0f - 0.35f * t) * e.waveScale, L };
        *ampSum += out[i].steep * out[i].length / (2.0f * PI);
    }
}

// Returns the displacement of the water surface at (x, z); writes the surface normal
static Vector3 Gerstner(const OceanWave* w, float x, float z, float t, Vector3* normal) {
    Vector3 d = { 0, 0, 0 }, tan = { 1, 0, 0 }, bin = { 0, 0, 1 };
    for (int i = 0; i < WAVE_COUNT; i++) {
        float k = 2.0f * PI / w[i].length;
        float c = sqrtf(9.81f / k);
        float f = k * (w[i].dx * x + w[i].dz * z - c * t);
        float a = w[i].steep / k, s = sinf(f), co = cosf(f), q = w[i].steep;
        d.x += w[i].dx * a * co;  d.y += a * s;  d.z += w[i].dz * a * co;
        tan.x -= w[i].dx * w[i].dx * q * s;  tan.y += w[i].dx * q * co;  tan.z -= w[i].dx * w[i].dz * q * s;
        bin.x -= w[i].dx * w[i].dz * q * s;  bin.y += w[i].dz * q * co;  bin.z -= w[i].dz * w[i].dz * q * s;
    }
    if (normal) *normal = Vector3Normalize(Vector3CrossProduct(bin, tan));
    return d;
}

// =====================================================================
//  SHADERS (embedded, GLSL 330)
// =====================================================================
static const char* GLSL_COMMON = R"(
uniform vec3  sunDir;
uniform vec3  sunColor;
uniform vec3  skyZenith;
uniform vec3  skyHorizon;
uniform float cloudCover;
uniform float time;
uniform vec3  camPos;
uniform float fogDensity;
uniform vec3  waterDeep;
uniform vec3  absorb;      // per-channel light loss per metre of water
uniform float camUnder;    // 1 when the camera is below the water surface

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
float vnoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f*f*(3.0 - 2.0*f);
    return mix(mix(hash12(i), hash12(i + vec2(1.0, 0.0)), u.x),
               mix(hash12(i + vec2(0.0, 1.0)), hash12(i + vec2(1.0, 1.0)), u.x), u.y);
}
float fbm(vec2 p) {
    float s = 0.0, a = 0.5;
    for (int i = 0; i < 5; i++) { s += a*vnoise(p); p = p*2.03 + vec2(17.1, 9.2); a *= 0.5; }
    return s / 0.96875;
}
// Sky gradient + glow around the sun (no clouds, no sun disk). Also used as the haze colour.
vec3 skyBase(vec3 dir) {
    float h = max(dir.y, 0.0);
    vec3 col = mix(skyHorizon, skyZenith, pow(h, 0.5));
    float sd = max(dot(dir, sunDir), 0.0);
    // The glow is blended in (not added) so it can never burn out into a big white blob on a bright sky.
    // That keeps the sun the same size at every location.
    col = mix(col, sunColor, clamp(0.10*pow(sd, 2.0)*(1.0 - h), 0.0, 1.0));               // warm haze on the sun's side
    col = mix(col, sunColor, clamp(0.22*pow(sd, 6.0) + 0.45*pow(sd, 48.0), 0.0, 0.85));   // glow right around the sun
    if (dir.y < 0.0) col = mix(col, skyHorizon*0.75, clamp(-dir.y*3.0, 0.0, 1.0));
    return col;
}
vec3 skyColor(vec3 dir, bool sunDisk) {
    vec3 col = skyBase(dir);
    if (dir.y > 0.0 && cloudCover > 0.0) {
        vec2 uv = dir.xz / (dir.y + 0.1) * 1.4 + vec2(time*0.006, time*0.003);
        float n = fbm(uv);
        float th = 0.72 - cloudCover*0.35;
        float c = smoothstep(th, th + 0.18, n) * smoothstep(0.0, 0.12, dir.y);
        float sd = max(dot(dir, sunDir), 0.0);
        vec3 cloudCol = mix(vec3(1.0), sunColor, 0.3) * (0.82 + 0.25*pow(sd, 4.0)) - 0.12*vec3(n);
        col = mix(col, cloudCol, c*0.9);
    }
    if (sunDisk) col += sunColor * smoothstep(0.99955, 0.99975, dot(dir, sunDir)) * 6.0;
    return col;
}
vec3 applyFog(vec3 col, vec3 worldPos, out float fogAmt) {
    vec3 d = worldPos - camPos;
    float dist = length(d);
    vec3 dir = d / max(dist, 0.0001);
    fogAmt = 1.0 - exp(-dist * fogDensity);
    vec3 fogCol = skyBase(normalize(vec3(dir.x, max(dir.y, 0.0) + 0.001, dir.z)));
    return mix(col, fogCol, fogAmt);
}
// Colour of the water itself along a line of sight (lighter looking up, darker looking down when diving)
vec3 waterScatter(vec3 viewDir) {
    if (camUnder < 0.5) return waterDeep;
    float up = clamp(viewDir.y*0.5 + 0.5, 0.0, 1.0);
    return waterDeep * (0.45 + 1.1*up*up) * exp(-absorb * max(-camPos.y, 0.0) * 0.6);
}
// Fraction of the line from the camera to a point (at height yf) that is under water
float underFrac(float yf) {
    float yc = camUnder > 0.5 ? min(camPos.y, -0.01) : max(camPos.y, 0.01);
    if (yc < 0.0 && yf < 0.0) return 1.0;
    if (yc >= 0.0 && yf >= 0.0) return 0.0;
    if (yc >= 0.0) return (-yf) / (yc - yf);
    return (-yc) / (yf - yc);
}
)";

static const char* GLSL_GERSTNER = R"(
uniform vec4 waves[12];   // xy = direction, z = steepness, w = wavelength
// 'lod' = size (m) of one triangle (vertex shader) or one pixel (fragment shader) at this spot.
// Waves too short to be drawn properly at that size fade out - this is what stops the shimmering.
// 'jac' < 1 where the surface is being squeezed together (steep crests) - that's where foam forms.
vec3 gerstner(vec2 p, float lod, out vec3 n, out float jac) {
    vec3 d = vec3(0.0), tg = vec3(1.0, 0.0, 0.0), bn = vec3(0.0, 0.0, 1.0);
    for (int i = 0; i < 12; i++) {
        vec4 w = waves[i];
        float q = w.z * (1.0 - smoothstep(0.12, 0.3, lod / w.w));
        float k = 6.2831853 / w.w;
        float c = sqrt(9.81 / k);
        float f = k * (dot(w.xy, p) - c * time);
        float a = q / k, s = sin(f), co = cos(f);
        d  += vec3(w.x*a*co, a*s, w.y*a*co);
        tg += vec3(-w.x*w.x*q*s, w.x*q*co, -w.x*w.y*q*s);
        bn += vec3(-w.x*w.y*q*s, w.y*q*co, -w.y*w.y*q*s);
    }
    n = normalize(cross(bn, tg));
    jac = tg.x * bn.z - tg.z * bn.x;
    return d;
}
)";

// Water depth near the reef islands, baked into a texture (used for shoreline foam and turquoise shallows)
static const char* GLSL_SHORE = R"(
uniform sampler2D texture0;
uniform float hasShoreMap;
uniform float shoreExtent;
float shoreDepth(vec2 xz) {
    if (hasShoreMap < 0.5) return 100.0;
    vec2 uv = xz / (2.0*shoreExtent) + 0.5;
    if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) return 100.0;
    return -(textureLod(texture0, uv, 0.0).r * 12.0 - 6.0);
}
)";

// The patch of water around you that reacts to you (see RippleSim), as a height texture
static const char* GLSL_RIPPLE = R"(
uniform sampler2D texture1;
uniform vec2  rippleOrigin;   // world xz of the patch corner
uniform float rippleSpan;     // patch size in metres
float rippleH(vec2 xz) {
    vec2 uv = (xz - rippleOrigin) / rippleSpan;
    if (uv.x <= 0.0 || uv.y <= 0.0 || uv.x >= 1.0 || uv.y >= 1.0) return 0.0;
    return textureLod(texture1, uv, 0.0).r;
}
)";

// ---- Sky dome ----
static const char* SKY_VS = R"(
in vec3 vertexPosition;
uniform mat4 mvp;
out vec3 vDir;
void main() { vDir = vertexPosition; gl_Position = mvp * vec4(vertexPosition, 1.0); }
)";
static const char* SKY_FS = R"(
in vec3 vDir;
out vec4 finalColor;
void main() {
    vec3 d = normalize(vDir);
    // Under water you never see the sky directly - only water. Without this, a thin bright line of sky
    // showed at the far horizon, in the gap between the edge of the water surface and the fogged seabed.
    if (camUnder > 0.5) { finalColor = vec4(waterScatter(d), 1.0); return; }
    finalColor = vec4(skyColor(d, true), 1.0);
}
)";

// ---- Terrain, coral, plants, animals, ice (lit, with underwater absorption + caustics) ----
static const char* WORLD_VS = R"(
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec4 vertexColor;
uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;
uniform float time;
uniform vec3 fishWag;   // while drawing a fish: x = tail-beat phase, y = how far the tail swings, z = 1
out vec3 vPos;
out vec3 vNormal;
out vec4 vColor;
void main() {
    vec3 p = vertexPosition;
    if (fishWag.z > 0.5) {   // fish bodies bend side to side, more toward the tail (snout is +z)
        float back = clamp((0.25 - p.z) / 0.8, 0.0, 1.0);
        p.x += sin(fishWag.x - p.z * 6.0) * fishWag.y * back * back;
    }
    // vertex alpha < 1 means "this part sways" (palm fronds in the wind, seagrass in the current)
    float sway = 1.0 - vertexColor.a;
    if (sway > 0.001) {
        vec3 w0 = (matModel * vec4(p, 1.0)).xyz;
        float ph = w0.x*0.31 + w0.z*0.23;
        // 0 .. 0.95 = normal sway (up to 0.3 m); 0.96 .. 1 = tall seaweed, swinging up to ~3.5 m at the top
        float amp = 0.3 * sway + 80.0 * max(sway - 0.96, 0.0);
        p += vec3(sin(time*1.4 + ph) + 0.5*sin(time*2.3 + ph*1.7), 0.0, cos(time*1.1 + ph*1.3)) * amp;
    }
    vPos    = (matModel * vec4(p, 1.0)).xyz;
    vNormal = normalize((matNormal * vec4(vertexNormal, 0.0)).xyz);
    vColor  = vertexColor;
    gl_Position = mvp * vec4(p, 1.0);
}
)";
// Same as WORLD_VS, but for drawing every fish of one species in a single call (GPU instancing).
// Each fish's matrix also carries its tail-beat phase and swing in two otherwise unused slots.
static const char* WORLD_VS_INSTANCED = R"(
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec4 vertexColor;
in mat4 instanceTransform;
uniform mat4 mvp;
out vec3 vPos;
out vec3 vNormal;
out vec4 vColor;
void main() {
    mat4 M = instanceTransform;
    float phase = M[0][3], swing = M[1][3];
    M[0][3] = 0.0; M[1][3] = 0.0;
    vec3 p = vertexPosition;
    float back = clamp((0.25 - p.z) / 0.8, 0.0, 1.0);    // body bends more toward the tail (snout is +z)
    p.x += sin(phase - p.z * 6.0) * swing * back * back;
    vec4 wp = M * vec4(p, 1.0);
    vPos = wp.xyz;
    vNormal = normalize(mat3(M) * vertexNormal);
    vColor = vertexColor;
    gl_Position = mvp * wp;
}
)";
// People and land animals (instanced). Vertex alpha says which body part a vertex belongs to;
// legs, arms, head and tail are swung around their joints. The matrix carries the step phase and swing.
static const char* CREATURE_VS = R"(
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec4 vertexColor;
in mat4 instanceTransform;
uniform mat4 mvp;
uniform vec4 pivots;   // x: hip height, y: shoulder height, z: front legs z, w: back legs z
uniform vec4 gait;     // step phase offset of legs 1-4
uniform vec4 extra;    // x: arm swing, y: head bob, z: tail wag, w: where the tail starts (z)
out vec3 vPos;
out vec3 vNormal;
out vec4 vColor;
vec3 rotX(vec3 v, float a) { float c = cos(a), s = sin(a); return vec3(v.x, c*v.y - s*v.z, s*v.y + c*v.z); }
vec3 rotY(vec3 v, float a) { float c = cos(a), s = sin(a); return vec3(c*v.x + s*v.z, v.y, -s*v.x + c*v.z); }
void main() {
    mat4 M = instanceTransform;
    float phase = M[0][3], swing = M[1][3];
    M[0][3] = 0.0; M[1][3] = 0.0;
    vec3 p = vertexPosition, n = vertexNormal;
    int part = int(floor((1.0 - vertexColor.a) * 51.0 + 0.5));
    if (part >= 1 && part <= 4) {                      // legs swing from the hip / shoulder
        vec3 pv = vec3(0.0, pivots.x, part <= 2 ? pivots.z : pivots.w);
        float a = swing * sin(phase + gait[part - 1]);
        p = pv + rotX(p - pv, a); n = rotX(n, a);
    } else if (part == 5 || part == 6) {               // arms swing opposite to the legs
        vec3 pv = vec3(0.0, pivots.y, 0.0);
        float a = -swing * extra.x * sin(phase + gait[part - 5]);
        p = pv + rotX(p - pv, a); n = rotX(n, a);
    } else if (part == 7) {                            // head bobs with each step
        p.y += extra.y * (swing > 0.0 ? 1.0 : 0.0) * sin(phase * 2.0) + extra.y * 0.0;
        if (swing > 0.0 && pivots.x == 0.0) p.y += swing * 0.6 * max(sin(phase), 0.0);   // lying animals lift their head
    } else if (part == 8) {                            // tail wags
        vec3 pv = vec3(0.0, p.y, extra.w);
        float a = extra.z * sin(phase * 1.5);
        p = pv + rotY(p - pv, a); n = rotY(n, a);
    }
    vec4 wp = M * vec4(p, 1.0);
    vPos = wp.xyz;
    vNormal = normalize(mat3(M) * n);
    vColor = vec4(vertexColor.rgb, 1.0);
    gl_Position = mvp * wp;
}
)";
// Sand grains (instanced 2 x 2 m patches of tiny triangles, only near you). Each grain sits on the ground
// height baked into texture0, takes its colour from texture1 (alpha = how sandy the ground is), and is
// thrown up / pressed down by what you do (texture2: r = stirred up, g = footprints).
static const char* SAND_VS = R"(
in vec3 vertexPosition;   // the grain's centre inside its patch (x, z)
in vec3 vertexNormal;     // this corner's offset from the centre
in vec4 vertexColor;      // r = brightness, g = warmth, b = random seed, a = size
in mat4 instanceTransform;
uniform mat4 mvp;
uniform float time;
uniform vec3 camPos;
uniform vec2 sandOrigin;
uniform float sandSpan;
uniform float fadeEnd;
uniform sampler2D texture0;
uniform sampler2D texture1;
uniform sampler2D texture2;
out vec3 vPos;
out vec3 vNormal;
out vec4 vColor;
void main() {
    vec3 c = vec3(instanceTransform[3].x + vertexPosition.x, 0.0, instanceTransform[3].z + vertexPosition.z);
    vec2 uv = (c.xz - sandOrigin) / sandSpan;
    float h = texture(texture0, uv).r;
    vec4 gc = texture(texture1, uv);
    vec4 d  = texture(texture2, uv);
    float seed = vertexColor.b;
    float dist = length(vec3(c.x, h, c.z) - camPos);
    float size = vertexColor.a * gc.a * (1.0 - smoothstep(fadeEnd * 0.6, fadeEnd, dist));   // only on sand; shrink away at the edge
    float stir = d.r;
    // stirred grains swirl up into the water and drift back down as the stirring dies away
    float ang = seed * 80.0 + time * (0.5 + seed);
    c.xz += stir * (0.15 + 0.35 * seed) * vec2(cos(ang), sin(ang));
    c.y = h + 0.012 + stir * stir * (0.05 + 0.9 * seed) * (0.85 + 0.15 * sin(time * 1.7 + seed * 40.0)) - d.g * 0.045;
    vec3 o = vertexNormal * size;
    if (stir > 0.01) {                       // tumbling
        float a = time * 4.0 * seed * stir + seed * 20.0;
        o = vec3(o.x * cos(a) - o.y * sin(a), o.x * sin(a) + o.y * cos(a), o.z);
    }
    vec3 p = c + o;
    vPos = p;
    vNormal = normalize(vec3(fract(seed * 13.7) - 0.5, 1.1, fract(seed * 7.3) - 0.5));
    vColor = vec4(gc.rgb * vertexColor.r * 1.6 * mix(vec3(1.0), vec3(1.08, 1.0, 0.88), vertexColor.g), 1.0);
    gl_Position = mvp * vec4(p, 1.0);
}
)";
static const char* WORLD_FS = R"(
in vec3 vPos;
in vec3 vNormal;
in vec4 vColor;
out vec4 finalColor;

// Web of bright lines that sunlight makes on the seabed after passing through waves
float caustics(vec2 p) {
    float c = 0.0;
    vec2 warp = vec2(vnoise(p*0.5 + time*0.1), vnoise(p*0.5 - time*0.1 + 7.0)) * 2.0;
    for (int k = 0; k < 3; k++) {
        float s = 1.0 + float(k)*0.63;
        vec2 q = p*s + vec2(time*0.35, -time*0.25)*(1.0 + float(k)*0.4) + warp;
        c += pow(1.0 - abs(vnoise(q)*2.0 - 1.0), 8.0);
    }
    return c / 3.0;
}

void main() {
    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing) N = -N;           // leaves, vase coral etc. are seen from both sides
    vec3 base = vColor.rgb;
    vec3 toFrag = vPos - camPos;
    float dist = length(toFrag);
    float closeUp = 1.0 - smoothstep(30.0, 350.0, dist);
    base *= mix(1.0, 0.85 + 0.3*(0.6*vnoise(vPos.xz*0.7) + 0.4*vnoise(vPos.xz*2.9)), closeUp);

    float depth = -vPos.y;
    vec3 ambient = mix(skyHorizon, skyZenith, 0.5 + 0.5*N.y) * 0.45;
    float ndl = max(dot(N, sunDir), 0.0);
    vec3 col;

    if (depth > 0.0) {
        float ripple = 0.5 + 0.5*sin(dot(vPos.xz, vec2(1.7, 0.8)) + vnoise(vPos.xz*0.35)*6.0);
        base *= mix(1.0, 0.9 + 0.2*ripple, closeUp * smoothstep(0.85, 0.98, N.y));

        vec3  down = exp(-absorb * depth);                       // sunlight left at this depth
        float c = caustics(vPos.xz * 0.35) * exp(-depth * 0.05) * (1.0 - smoothstep(60.0, 300.0, dist))
                * (0.35 + 0.65*max(N.y, 0.0));
        vec3 light = (sunColor * ndl * (0.75 + 0.5*c) + ambient) * down
                   + vec3(0.5, 1.0, 1.0) * c * 1.4 * exp(-depth * 0.04)
                   + waterDeep * 0.3;
        col = base * light;
    } else {
        col = base * (sunColor * ndl + ambient);
    }

    float frac = underFrac(vPos.y);
    if (frac > 0.0) {
        vec3 T = exp(-absorb * dist * frac);
        col = col * T + waterScatter(toFrag / max(dist, 0.001)) * (1.0 - T);
    }
    if (camUnder < 0.5) { float f; col = applyFog(col, vPos, f); }
    finalColor = vec4(col, 1.0);
}
)";

// ---- Water surface ----
static const char* WATER_VS = R"(
in vec3 vertexPosition;
uniform mat4 mvp;
uniform mat4 matModel;
uniform float time;
uniform vec3 camPos;
out vec3 vPos;
out vec2 vXZ;
out float vHeight;
)";   // + GLSL_GERSTNER + GLSL_SHORE + GLSL_RIPPLE + WATER_VS_MAIN
static const char* WATER_VS_MAIN = R"(
void main() {
    vec3 wp = (matModel * vec4(vertexPosition, 1.0)).xyz;
    vec3 n; float jac;
    float dist = length(wp.xz - camPos.xz);
    float spacing = 0.36 + 0.33 * pow(dist, 0.67);                     // size of the water mesh's triangles here
    vec3 d = gerstner(wp.xz, spacing * 0.6, n, jac);
    float fade = 1.0 - smoothstep(400.0, 3000.0, dist);                // no tiny waves far away
    fade *= mix(0.25, 1.0, smoothstep(0.0, 4.0, shoreDepth(wp.xz)));   // small waves lapping the beach
    d *= fade;
    d.y += rippleH(wp.xz);                                             // your splashes and wake
    vXZ = wp.xz;
    vPos = wp + d;
    vHeight = d.y;
    gl_Position = mvp * vec4(vertexPosition + d, 1.0);   // model matrix is a pure translation
}
)";
static const char* WATER_FS = R"(
in vec3 vPos;
in vec2 vXZ;
in float vHeight;
uniform vec3  waterSurface;
uniform float waveAmp;
uniform float foamAmount;
uniform sampler2D texture2;   // everything behind the water surface (for refraction)
uniform vec2  screenSize;
out vec4 finalColor;

vec2 hash22(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.xx + p3.yz) * p3.zy);
}
// Thin bright lines between slowly moving cells: the lacy network of sea foam
float foamLace(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    float f1 = 8.0, f2 = 8.0;
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++) {
            vec2 g = vec2(float(x), float(y));
            vec2 o = 0.5 + 0.45*sin(time*0.5 + 6.2831*hash22(i + g));
            float d = length(g + o - f);
            if (d < f1) { f2 = f1; f1 = d; } else if (d < f2) { f2 = d; }
        }
    return 1.0 - smoothstep(0.02, 0.14, f2 - f1);
}
// Small wind ripples: three layers moving in different directions. Each layer fades out once it's
// smaller than a few pixels (fp = metres per pixel), otherwise it flickers.
float ripH(vec2 p, float fp) {
    float a1 = 1.0 - smoothstep(0.12, 0.3, fp * 1.5 / 1.1);
    float a2 = 1.0 - smoothstep(0.12, 0.3, fp * 1.5 / 0.43);
    float a3 = 1.0 - smoothstep(0.12, 0.3, fp * 1.5 / 0.175);
    return vnoise(p*0.9 + vec2(time*0.7, time*0.45))*0.5*a1
         + vnoise(p*2.3 + vec2(-time*1.1, time*0.5))*0.3*a2
         + vnoise(p*5.7 + vec2(time*1.6, -time*1.3))*0.2*a3;
}

void main() {
    vec3 toCam = camPos - vPos;
    float dist = length(toCam);
    vec3 V = toCam / dist;

    float fp = length(fwidth(vXZ));   // metres of water covered by one pixel here
    vec3 N; float jac;
    gerstner(vXZ, fp * 1.5, N, jac);

    // ripples you made
    float e = 0.25;
    float rc = rippleH(vXZ);
    vec2 rg = vec2(rippleH(vXZ + vec2(e, 0.0)) - rippleH(vXZ - vec2(e, 0.0)),
                   rippleH(vXZ + vec2(0.0, e)) - rippleH(vXZ - vec2(0.0, e))) / (2.0*e);
    rg *= 1.0 - smoothstep(0.1, 0.4, fp);
    // wind ripples
    float de = 0.05;
    float h0 = ripH(vXZ, fp);
    vec2 g = vec2(ripH(vXZ + vec2(de, 0.0), fp) - h0, ripH(vXZ + vec2(0.0, de), fp) - h0) / de;
    N = normalize(N + vec3(-g.x, 0.0, -g.y) * 0.3 + vec3(-rg.x, 0.0, -rg.y) * 1.5);
    N = normalize(mix(N, vec3(0.0, 1.0, 0.0), smoothstep(300.0, 4000.0, dist) * 0.8));

    float crest = clamp(vHeight / max(waveAmp, 0.01), -1.0, 1.0);

    // ---- Foam: where waves bunch up, along the beach, and where you churn the water ----
    float depthS = shoreDepth(vXZ);
    float swash = 0.45 + 0.35*sin(time*0.9 + vnoise(vXZ*0.03)*6.2831);
    float coverage = smoothstep(0.85, 0.5, jac) * foamAmount * 2.0
                   + smoothstep(0.55, 0.95, crest) * foamAmount * 0.5
                   + (1.0 - smoothstep(0.0, swash, depthS)) * hasShoreMap
                   + (1.0 - smoothstep(0.4, 2.5, depthS)) * 0.5 * hasShoreMap
                   + smoothstep(0.03, 0.2, abs(rc)) * 0.8;
    coverage = clamp(coverage * (0.6 + 0.8*vnoise(vXZ*0.15 + time*0.05)), 0.0, 1.0);
    // foam lines blur into a soft sheet once they're thinner than a pixel
    float lace1 = mix(foamLace(vXZ*0.9 + vec2(time*0.05, 0.0)), 0.55, smoothstep(0.04, 0.15, fp));
    float lace2 = mix(0.6*foamLace(vXZ*2.3 - vec2(0.0, time*0.08)), 0.33, smoothstep(0.015, 0.06, fp));
    float lace = max(lace1, lace2);
    float foam = clamp(coverage*1.2 - (1.0 - lace)*0.9, 0.0, 1.0);   // thin lines first, filling in as it thickens

    // ---- Seen from below: bright window of sky straight up, mirror of the deep water further out ----
    if (camUnder > 0.5) {
        vec3 I = -V;
        vec3 inSc = waterScatter(I);
        vec3 col = inSc * 0.8;
        vec3 t = refract(I, -N, 1.333);
        if (dot(t, t) > 0.0001) col = mix(col, skyColor(normalize(t), true) * 1.1, smoothstep(0.0, 0.3, t.y));
        col = mix(col, vec3(0.85, 0.95, 1.0), foam * 0.6);
        vec3 T = exp(-absorb * dist);
        finalColor = vec4(col * T + inSc * (1.0 - T), 1.0);
        return;
    }

    // ---- Seen from above ----
    vec3 R = reflect(-V, N);
    R.y = abs(R.y);
    float fres = 0.02 + 0.98 * pow(1.0 - clamp(dot(N, V), 0.0, 1.0), 5.0);
    vec3 refl = skyColor(R, false);

    // Refraction: whatever is under the surface, bent by the waves
    vec2 uv = gl_FragCoord.xy / screenSize;
    float bend = 0.06 / (1.0 + dist * 0.08) * smoothstep(0.0, 1.5, depthS);
    vec3 refr = texture(texture2, clamp(uv + N.xz * bend, vec2(0.001), vec2(0.999))).rgb;

    // Colour of the water itself, plus sunlight glowing through thin wave tops
    float shallow = 1.0 - smoothstep(0.3, 6.0, depthS);
    vec3 surfCol = mix(waterSurface, vec3(0.20, 0.80, 0.76), shallow);
    vec3 sunFlat = normalize(vec3(sunDir.x, 0.25, sunDir.z));
    float sss = pow(max(dot(-V, sunFlat), 0.0), 4.0) * smoothstep(0.0, 1.0, crest);
    vec3 body = surfCol * (0.5 + 0.5*max(dot(N, sunDir), 0.0)) + vec3(0.10, 0.70, 0.60) * sss * 0.8;
    refr = mix(refr, body, 0.15 + 0.25*(1.0 - shallow));

    float sr = max(dot(R, sunDir), 0.0);
    float P = mix(1200.0, 150.0, smoothstep(0.01, 0.2, fp));       // glints widen (and dim) far away instead of flickering
    float spec = pow(sr, P) * 40.0 * pow(P / 1200.0, 0.8) + pow(sr, 80.0) * 0.5;   // sun glitter
    vec3 col = mix(refr, refl, fres) + sunColor * spec;
    col = mix(col, vec3(0.94, 0.97, 0.98) * (0.75 + 0.25*max(dot(N, sunDir), 0.0)), foam);

    float fogA;
    col = applyFog(col, vPos, fogA);
    finalColor = vec4(col, 1.0);
}
)";

static Shader LoadShaderParts(std::initializer_list<const char*> vs, std::initializer_list<const char*> fs, const char* name) {
    std::string v = "#version 330\n", f = "#version 330\n";
    for (const char* s : vs) v += s;
    for (const char* s : fs) f += s;
    Shader sh = LoadShaderFromMemory(v.c_str(), f.c_str());
    if (sh.id == rlGetShaderIdDefault()) TraceLog(LOG_ERROR, "%s shader failed to compile (see log above)", name);
    return sh;
}

static void SetU1(Shader s, const char* n, float v)   { SetShaderValue(s, GetShaderLocation(s, n), &v, SHADER_UNIFORM_FLOAT); }
static void SetU3(Shader s, const char* n, Vector3 v) { SetShaderValue(s, GetShaderLocation(s, n), &v, SHADER_UNIFORM_VEC3); }
static void SetU2(Shader s, const char* n, Vector2 v) { SetShaderValue(s, GetShaderLocation(s, n), &v, SHADER_UNIFORM_VEC2); }

// =====================================================================
//  MESH BUILDING
// =====================================================================
// Uploads a non-indexed, flat-shaded mesh and frees the CPU copy
static Mesh MakeMesh(const std::vector<Vector3>& pos, const std::vector<Vector3>& nrm, const std::vector<Color>* col) {
    Mesh m = {};
    m.vertexCount   = (int)pos.size();
    m.triangleCount = (int)pos.size() / 3;
    m.vertices = (float*)MemAlloc(m.vertexCount * 3 * sizeof(float));
    m.normals  = (float*)MemAlloc(m.vertexCount * 3 * sizeof(float));
    memcpy(m.vertices, pos.data(), m.vertexCount * 3 * sizeof(float));
    memcpy(m.normals,  nrm.data(), m.vertexCount * 3 * sizeof(float));
    if (col) {
        m.colors = (unsigned char*)MemAlloc(m.vertexCount * 4);
        memcpy(m.colors, col->data(), m.vertexCount * 4);
    }
    UploadMesh(&m, false);
    MemFree(m.vertices); MemFree(m.normals); MemFree(m.colors);
    m.vertices = nullptr; m.normals = nullptr; m.colors = nullptr;
    return m;
}

// Collects flat-shaded triangles. Each triangle is turned so its normal faces 'outward'.
struct MeshBuilder {
    std::vector<Vector3> P, N;
    std::vector<Color> C;
    void tri(Vector3 a, Vector3 b, Vector3 c, Color ca, Color cb, Color cc, Vector3 outward) {
        Vector3 n = Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a));
        float len = Vector3Length(n);
        if (len < 1e-8f) return;                         // skip degenerate triangles (sphere poles)
        n = Vector3Scale(n, 1.0f / len);
        if (Vector3DotProduct(n, outward) < 0) { std::swap(b, c); std::swap(cb, cc); n = Vector3Negate(n); }
        P.push_back(a); P.push_back(b); P.push_back(c);
        N.push_back(n); N.push_back(n); N.push_back(n);
        C.push_back(ca); C.push_back(cb); C.push_back(cc);
    }
    void tri(Vector3 a, Vector3 b, Vector3 c, Color col, Vector3 outward) { tri(a, b, c, col, col, col, outward); }
    // face points away from the point 'inside'
    void triIn(Vector3 a, Vector3 b, Vector3 c, Color col, Vector3 inside) {
        Vector3 centre = Vector3Scale(Vector3Add(Vector3Add(a, b), c), 1.0f / 3.0f);
        tri(a, b, c, col, col, col, Vector3Subtract(centre, inside));
    }
    bool empty() const { return P.empty(); }
    size_t triangles() const { return P.size() / 3; }
    Mesh build() const { return MakeMesh(P, N, &C); }
};

// Smooth-shaded height grid split into tiles (so each tile fits 16-bit indices)
static void BuildTiledGrid(std::vector<Mesh>& out, const std::vector<float>& ax, const std::vector<float>& az,
                           const std::function<float(float, float)>& heightFn,
                           const std::function<Color(float, float, float, float)>& colorFn, int skirt,
                           std::vector<float>* heightsOut = nullptr) {
    int NX = (int)ax.size(), NZ = (int)az.size();
    std::vector<float> H(NX * NZ);
    std::vector<Vector3> Nn(NX * NZ);
    std::vector<Color> Cc(NX * NZ, WHITE);
    ParallelFor(NZ, [&](int j) {
        for (int i = 0; i < NX; i++) H[j * NX + i] = heightFn(ax[i], az[j]);
    });
    ParallelFor(NZ, [&](int j) {
        for (int i = 0; i < NX; i++) {
            int i0 = i > 0 ? i - 1 : i, i1 = i < NX - 1 ? i + 1 : i;
            int j0 = j > 0 ? j - 1 : j, j1 = j < NZ - 1 ? j + 1 : j;
            float dhdx = (H[j * NX + i1] - H[j * NX + i0]) / (ax[i1] - ax[i0]);
            float dhdz = (H[j1 * NX + i] - H[j0 * NX + i]) / (az[j1] - az[j0]);
            Nn[j * NX + i] = Vector3Normalize({ -dhdx, 1.0f, -dhdz });
            if (colorFn) Cc[j * NX + i] = colorFn(ax[i], az[j], H[j * NX + i], Nn[j * NX + i].y);
        }
    });
    if (heightsOut) *heightsOut = H;
    // pull the outer edges down so no cracks show where this patch meets the big terrain
    // (skirt bits: 1 = -x edge, 2 = +x, 4 = -z, 8 = +z)
    std::vector<bool> dropped(NX * NZ, false);
    auto drop = [&](int g) { if (!dropped[g]) { H[g] -= 6.0f; dropped[g] = true; } };
    for (int j = 0; j < NZ; j++) { if (skirt & 1) drop(j * NX); if (skirt & 2) drop(j * NX + NX - 1); }
    for (int i = 0; i < NX; i++) { if (skirt & 4) drop(i); if (skirt & 8) drop((NZ - 1) * NX + i); }
    const int T = 127;
    for (int tz = 0; tz < NZ - 1; tz += T)
        for (int tx = 0; tx < NX - 1; tx += T) {
            int cx = std::min(T, NX - 1 - tx), cz = std::min(T, NZ - 1 - tz);
            int vx = cx + 1, vz = cz + 1;
            Mesh m = {};
            m.vertexCount   = vx * vz;
            m.triangleCount = cx * cz * 2;
            m.vertices = (float*)MemAlloc(m.vertexCount * 3 * sizeof(float));
            m.normals  = (float*)MemAlloc(m.vertexCount * 3 * sizeof(float));
            m.indices  = (unsigned short*)MemAlloc(m.triangleCount * 3 * sizeof(unsigned short));
            if (colorFn) m.colors = (unsigned char*)MemAlloc(m.vertexCount * 4);
            for (int j = 0; j < vz; j++)
                for (int i = 0; i < vx; i++) {
                    int g = (tz + j) * NX + (tx + i), v = j * vx + i;
                    m.vertices[v * 3 + 0] = ax[tx + i]; m.vertices[v * 3 + 1] = H[g]; m.vertices[v * 3 + 2] = az[tz + j];
                    m.normals[v * 3 + 0] = Nn[g].x;     m.normals[v * 3 + 1] = Nn[g].y; m.normals[v * 3 + 2] = Nn[g].z;
                    if (colorFn) memcpy(&m.colors[v * 4], &Cc[g], 4);
                }
            int k = 0;
            for (int j = 0; j < cz; j++)
                for (int i = 0; i < cx; i++) {
                    unsigned short A = j * vx + i, B = A + 1, Cv = A + vx, D = Cv + 1;
                    m.indices[k++] = A; m.indices[k++] = Cv; m.indices[k++] = B;
                    m.indices[k++] = B; m.indices[k++] = Cv; m.indices[k++] = D;
                }
            UploadMesh(&m, false);
            MemFree(m.vertices); MemFree(m.normals); MemFree(m.colors);   // indices stay: DrawMesh checks them
            m.vertices = nullptr; m.normals = nullptr; m.colors = nullptr;
            out.push_back(m);
        }
}

// Heights of a terrain grid, read back exactly as the triangles are drawn (same diagonal split),
// so trees, coral and animals sit on the ground you see instead of floating above it.
struct TerrainGrid {
    std::vector<float> ax, az, H;
    bool containsInner(float x, float z) const {   // skips the outer cell (its edge is pulled down as a skirt)
        return ax.size() > 3 && x > ax[1] && x < ax[ax.size() - 2] && z > az[1] && z < az[az.size() - 2];
    }
    float at(float x, float z) const {
        int NX = (int)ax.size(), NZ = (int)az.size();
        int i = (int)(std::upper_bound(ax.begin(), ax.end(), x) - ax.begin()) - 1;
        int j = (int)(std::upper_bound(az.begin(), az.end(), z) - az.begin()) - 1;
        i = std::max(0, std::min(i, NX - 2)); j = std::max(0, std::min(j, NZ - 2));
        float fx = Clamp((x - ax[i]) / (ax[i + 1] - ax[i]), 0.0f, 1.0f), fz = Clamp((z - az[j]) / (az[j + 1] - az[j]), 0.0f, 1.0f);
        float A = H[j * NX + i], B = H[j * NX + i + 1], C = H[(j + 1) * NX + i], D = H[(j + 1) * NX + i + 1];
        return (fx + fz <= 1.0f) ? A + (B - A) * fx + (C - A) * fz : D + (C - D) * (1.0f - fx) + (B - D) * (1.0f - fz);
    }
};
struct GroundSampler {
    TerrainGrid global;
    std::vector<TerrainGrid> patches;   // detailed island patches drawn on top of the big terrain
    float at(float x, float z) const {
        for (const TerrainGrid& p : patches) if (p.containsInner(x, z)) return p.at(x, z);
        return global.H.empty() ? 0.0f : global.at(x, z);
    }
};

// Grid coordinates that are dense near the middle (where you are) and sparse far away
static std::vector<float> WarpedAxis(int n, float R, float k) {
    std::vector<float> a(n + 1);
    for (int i = 0; i <= n; i++) {
        float u = -1.0f + 2.0f * i / n;
        a[i] = R * (k * u + (1.0f - k) * u * u * u);
    }
    return a;
}

// =====================================================================
//  SHAPES  (all flat-shaded low-poly, built into a MeshBuilder)
// =====================================================================
static const Vector3 UP = { 0, 1, 0 };

static void Basis(Vector3 a, Vector3* u, Vector3* v) {
    Vector3 ref = fabsf(a.y) < 0.9f ? Vector3{ 0, 1, 0 } : Vector3{ 1, 0, 0 };
    *u = Vector3Normalize(Vector3CrossProduct(a, ref));
    *v = Vector3CrossProduct(a, *u);
}
static Vector3 RotateAxis(Vector3 v, Vector3 k, float a) {   // Rodrigues, k must be normalized
    float c = cosf(a), s = sinf(a);
    return Vector3Add(Vector3Add(Vector3Scale(v, c), Vector3Scale(Vector3CrossProduct(k, v), s)),
                      Vector3Scale(k, Vector3DotProduct(k, v) * (1.0f - c)));
}

// Lumpy ellipsoid (or dome when hemi = true). stripes > 0 adds brain-coral grooves.
static void AddBlob(MeshBuilder& mb, Rng& rng, Vector3 c, Vector3 rad, int rings, int slices, Color col,
                    float lump, float shadeVar, bool hemi = false, bool stripes = false, float sway = 0.0f) {
    float seed = rng.r(0.0f, 100.0f), rot = rng.r(0.0f, 2.0f * PI);
    std::vector<Vector3> g((rings + 1) * slices);
    for (int r = 0; r <= rings; r++) {
        float th = (hemi ? 0.5f * PI : PI) * r / rings;
        for (int s = 0; s < slices; s++) {
            float ph = 2.0f * PI * s / slices + rot;
            Vector3 d = { sinf(th) * cosf(ph), cosf(th), sinf(th) * sinf(ph) };
            float k = 1.0f + lump * (Noise2(d.x * 1.9f + seed, d.z * 1.9f + d.y * 1.3f + seed * 0.31f) - 0.5f) * 2.0f;
            g[r * slices + s] = { c.x + d.x * rad.x * k, c.y + d.y * rad.y * k, c.z + d.z * rad.z * k };
        }
    }
    for (int r = 0; r < rings; r++)
        for (int s = 0; s < slices; s++) {
            int s1 = (s + 1) % slices;
            Vector3 a = g[r * slices + s], b = g[r * slices + s1], cc = g[(r + 1) * slices + s], d = g[(r + 1) * slices + s1];
            Color tc = Shade(col, 1.0f - shadeVar * rng.f());
            if (stripes && ((r + s) % 2 == 0)) tc = Shade(tc, 0.78f);
            tc = WithSway(tc, sway);
            mb.triIn(a, cc, b, tc, c);
            mb.triIn(b, cc, d, tc, c);
        }
}

enum TubeCap { CAP_NONE, CAP_SOLID, CAP_HOLLOW };
// Cylinder/cone from p0 to p1. CAP_HOLLOW makes an open pipe end (tube coral).
static void AddTube(MeshBuilder& mb, Vector3 p0, Vector3 p1, float r0, float r1, int sides,
                    Color c0, Color c1, Color capCol, TubeCap cap) {
    Vector3 ax = Vector3Subtract(p1, p0);
    float len = Vector3Length(ax);
    if (len < 1e-4f) return;
    Vector3 a = Vector3Scale(ax, 1.0f / len), u, v;
    Basis(a, &u, &v);
    float ri = r1 * 0.62f, depthIn = fminf(len * 0.7f, r1 * 2.5f);
    Vector3 pin = Vector3Subtract(p1, Vector3Scale(a, depthIn));
    for (int k = 0; k < sides; k++) {
        float a0 = 2.0f * PI * k / sides, a1 = 2.0f * PI * (k + 1) / sides;
        Vector3 d0 = Vector3Add(Vector3Scale(u, cosf(a0)), Vector3Scale(v, sinf(a0)));
        Vector3 d1 = Vector3Add(Vector3Scale(u, cosf(a1)), Vector3Scale(v, sinf(a1)));
        Vector3 out = Vector3Add(d0, d1);
        Vector3 b0 = Vector3Add(p0, Vector3Scale(d0, r0)), b1 = Vector3Add(p0, Vector3Scale(d1, r0));
        Vector3 t0 = Vector3Add(p1, Vector3Scale(d0, r1)), t1 = Vector3Add(p1, Vector3Scale(d1, r1));
        mb.tri(b0, b1, t1, c0, c0, c1, out);
        mb.tri(b0, t1, t0, c0, c1, c1, out);
        if (cap == CAP_SOLID) mb.tri(p1, t0, t1, capCol, a);
        if (cap == CAP_HOLLOW) {
            Vector3 i0 = Vector3Add(p1, Vector3Scale(d0, ri)), i1 = Vector3Add(p1, Vector3Scale(d1, ri));
            Vector3 j0 = Vector3Add(pin, Vector3Scale(d0, ri)), j1 = Vector3Add(pin, Vector3Scale(d1, ri));
            mb.tri(t0, t1, i1, capCol, a);                       // rim
            mb.tri(t0, i1, i0, capCol, a);
            Color dark = Shade(c1, 0.45f);
            mb.tri(i0, i1, j1, dark, Vector3Negate(out));        // inside wall faces the axis
            mb.tri(i0, j1, j0, dark, Vector3Negate(out));
            mb.tri(pin, j0, j1, Shade(c1, 0.3f), a);             // bottom of the pipe
        }
    }
}

// Leaf strip with a centre fold (palm fronds, ferns). Tips sway more than the base.
static void AddFrond(MeshBuilder& mb, Vector3 base, Vector3 dirH, float L, float rise, float droop, float width,
                     int segs, Color col, float sway0, float sway1) {
    Vector3 side = Vector3Normalize(Vector3CrossProduct(UP, dirH));
    auto P = [&](float s) {
        return Vector3Add(Vector3Add(base, Vector3Scale(dirH, L * s)), Vector3Scale(UP, L * (rise * s - droop * s * s)));
    };
    for (int i = 0; i < segs; i++) {
        float s0 = (float)i / segs, s1 = (float)(i + 1) / segs;
        float w0 = width * (0.15f + 0.85f * sinf(PI * fminf(s0 * 1.1f, 1.0f)));
        float w1 = width * (0.15f + 0.85f * sinf(PI * fminf(s1 * 1.1f, 1.0f)));
        if (i == segs - 1) w1 = 0.0f;
        Vector3 c0 = P(s0), c1 = P(s1);
        Vector3 l0 = Vector3Add(c0, Vector3Add(Vector3Scale(side,  w0), Vector3Scale(UP, -w0 * 0.35f)));
        Vector3 r0 = Vector3Add(c0, Vector3Add(Vector3Scale(side, -w0), Vector3Scale(UP, -w0 * 0.35f)));
        Vector3 l1 = Vector3Add(c1, Vector3Add(Vector3Scale(side,  w1), Vector3Scale(UP, -w1 * 0.35f)));
        Vector3 r1 = Vector3Add(c1, Vector3Add(Vector3Scale(side, -w1), Vector3Scale(UP, -w1 * 0.35f)));
        Color k0 = WithSway(col, Lerp(sway0, sway1, s0)), k1 = WithSway(col, Lerp(sway0, sway1, s1));
        Color kd0 = Shade(k0, 0.85f), kd1 = Shade(k1, 0.85f);
        mb.tri(c0, l0, l1, k0, k0, k1, UP);
        mb.tri(c0, l1, c1, k0, k1, k1, UP);
        mb.tri(c0, c1, r1, kd0, kd1, kd1, UP);
        mb.tri(c0, r1, r0, kd0, kd1, kd0, UP);
    }
}

// Seagrass blade: tapers to a point, tip sways in the current
static void AddBlade(MeshBuilder& mb, Vector3 base, float h, float w, Vector3 bend, Color col) {
    const int SEG = 3;
    Vector3 side = Vector3Normalize(Vector3CrossProduct(UP, bend));
    for (int i = 0; i < SEG; i++) {
        float t0 = (float)i / SEG, t1 = (float)(i + 1) / SEG;
        Vector3 c0 = Vector3Add(base, Vector3Add(Vector3Scale(UP, h * t0), Vector3Scale(bend, h * 0.3f * t0 * t0)));
        Vector3 c1 = Vector3Add(base, Vector3Add(Vector3Scale(UP, h * t1), Vector3Scale(bend, h * 0.3f * t1 * t1)));
        float w0 = w * (1.0f - t0), w1 = w * (1.0f - t1);
        Color k0 = WithSway(Shade(col, 0.8f + 0.3f * t0), 0.95f * t0), k1 = WithSway(Shade(col, 0.8f + 0.3f * t1), 0.95f * t1);
        Vector3 a = Vector3Add(c0, Vector3Scale(side, w0)), b = Vector3Subtract(c0, Vector3Scale(side, w0));
        Vector3 c = Vector3Add(c1, Vector3Scale(side, w1)), d = Vector3Subtract(c1, Vector3Scale(side, w1));
        mb.tri(a, b, d, k0, k0, k1, bend);
        if (i < SEG - 1) mb.tri(a, d, c, k0, k1, k1, bend);
    }
}

// ---------------- CORAL (from the L1 sketch) ----------------
static Color CoralColor(Rng& rng) {
    static const Vector3 pal[] = {
        { 0.96f, 0.45f, 0.68f }, { 0.84f, 0.30f, 0.74f }, { 0.60f, 0.42f, 0.88f }, { 0.98f, 0.84f, 0.32f },
        { 0.99f, 0.56f, 0.25f }, { 0.92f, 0.30f, 0.32f }, { 0.30f, 0.56f, 0.96f }, { 0.28f, 0.80f, 0.74f },
        { 0.66f, 0.86f, 0.34f }, { 1.00f, 0.62f, 0.52f },
    };
    return ToColor(Vector3Scale(pal[rng.i(0, 9)], rng.r(0.85f, 1.1f)));
}
static Color PastelColor(Rng& rng) {   // the soft, rounded shapes at the back of the sketch
    Color c = CoralColor(rng);
    Vector3 v = { c.r / 255.0f, c.g / 255.0f, c.b / 255.0f };
    return ToColor(Mix3(v, { 0.78f, 0.76f, 0.84f }, rng.r(0.45f, 0.7f)));
}

// 1) Vase / cup coral: a cone that opens upward with a wavy rim (pink shape in the sketch)
static void AddVaseCoral(MeshBuilder& mb, Rng& rng, Vector3 base, float R, float H, Color col) {
    const int SIDES = 14, RINGS = 4;
    float ph1 = rng.r(0, 6.28f), ph2 = rng.r(0, 6.28f);
    AddTube(mb, Vector3Subtract(base, Vector3Scale(UP, 0.1f)), Vector3Add(base, Vector3Scale(UP, H * 0.18f)),
            R * 0.14f, R * 0.12f, 6, Shade(col, 0.7f), Shade(col, 0.8f), col, CAP_NONE);
    auto ringPt = [&](int k, int s) {
        float t = (float)k / RINGS, th = 2.0f * PI * s / SIDES;
        float r = Lerp(R * 0.12f, R, powf(t, 0.7f)) * (1.0f + 0.13f * sinf(6.0f * th + ph1) * t * t * t);
        float y = H * 0.18f + t * H * 0.82f + 0.09f * H * sinf(5.0f * th + ph2) * t * t * t;
        return Vector3{ base.x + cosf(th) * r, base.y + y, base.z + sinf(th) * r };
    };
    for (int k = 0; k < RINGS; k++)
        for (int s = 0; s < SIDES; s++) {
            Vector3 a = ringPt(k, s), b = ringPt(k, s + 1), c = ringPt(k + 1, s), d = ringPt(k + 1, s + 1);
            Vector3 axisPt = { base.x, (a.y + d.y) * 0.5f, base.z };
            Color tc = Shade(col, 0.75f + 0.3f * k / RINGS);
            mb.triIn(a, c, b, tc, axisPt);
            mb.triIn(b, c, d, tc, axisPt);
        }
}

// 2) Branching (staghorn) coral: cylinders that split, with lighter open tips (yellow shape)
static void AddBranch(MeshBuilder& mb, Rng& rng, Vector3 p, Vector3 dir, float len, float r, int depth,
                      Color col, Color tip, float maxY) {
    Vector3 e = Vector3Add(p, Vector3Scale(dir, len));
    if (e.y > maxY) { len = fmaxf(0.05f, (maxY - p.y) / fmaxf(dir.y, 0.2f)); e = Vector3Add(p, Vector3Scale(dir, len)); }
    bool leaf = depth == 0;
    AddTube(mb, p, e, r, r * 0.85f, 6, col, col, tip, leaf ? CAP_SOLID : CAP_NONE);
    if (leaf) return;
    int n = rng.i(2, 3);
    for (int i = 0; i < n; i++) {
        Vector3 u, v;
        Basis(dir, &u, &v);
        float around = rng.r(0, 2.0f * PI);
        Vector3 axis = Vector3Add(Vector3Scale(u, cosf(around)), Vector3Scale(v, sinf(around)));
        Vector3 nd = RotateAxis(dir, axis, rng.r(0.35f, 0.8f));
        nd = Vector3Normalize(Vector3Add(nd, Vector3Scale(UP, 0.3f)));
        Vector3 start = Vector3Subtract(e, Vector3Scale(nd, r * 0.5f));
        AddBranch(mb, rng, start, nd, len * rng.r(0.65f, 0.85f), r * 0.78f, depth - 1, col, tip, maxY);
    }
}

// 3) Tube / pipe coral: angled open-topped cylinders rising from a mound (orange shape)
static void AddTubeCoral(MeshBuilder& mb, Rng& rng, Vector3 base, float S, Color col, float maxY) {
    AddBlob(mb, rng, base, { 0.45f * S, 0.3f * S, 0.45f * S }, 2, 6, Shade(col, 0.75f), 0.2f, 0.1f, true);
    int n = rng.i(4, 6);
    for (int i = 0; i < n; i++) {
        float ang = 2.0f * PI * i / n + rng.r(-0.3f, 0.3f), off = rng.r(0.05f, 0.28f) * S, tilt = rng.r(0.12f, 0.55f);
        Vector3 start = { base.x + cosf(ang) * off, base.y + 0.1f * S, base.z + sinf(ang) * off };
        Vector3 dir = { cosf(ang) * sinf(tilt), cosf(tilt), sinf(ang) * sinf(tilt) };
        float len = fminf(rng.r(0.45f, 1.0f) * S, (maxY - start.y) / dir.y);
        if (len < 0.1f) continue;
        float r = rng.r(0.10f, 0.17f) * S;
        AddTube(mb, start, Vector3Add(start, Vector3Scale(dir, len)), r, r * 1.12f, 5, Shade(col, 0.85f), col,
                Shade(col, 1.15f), CAP_HOLLOW);
    }
}

// Filler: small brain-coral dome (the "∩" shape)
static void AddDomeCoral(MeshBuilder& mb, Rng& rng, Vector3 base, float r, Color col) {
    AddBlob(mb, rng, Vector3Subtract(base, Vector3Scale(UP, 0.05f * r)), { r, r * rng.r(0.6f, 0.9f), r }, 3, 8, col, 0.12f, 0.08f, true, true);
}

// Giant kelp (Monterey). Each plant is a holdfast gripping the bottom with root-like haptera, and several
// stalks (stipes) rising from it. Every stalk carries a blade at each node - a long, ruffled leaf on a
// little gas bladder (pneumatocyst) that keeps it afloat. Stalks that reach the surface keep growing
// along it and form the floating canopy. maxHeight lets deep-canyon kelp stop short: it is 100-500 m tall
// (fantasy-sized: real giant kelp tops out around 45-60 m).
// lod: 0 = full detail (near you), 1 = medium (200-600 m away), 2 = low (out to 2 km). All three use the same
// layout - same stalks, same curves - so the plant doesn't change shape when it switches.
static const Color KELP_STALK = { 107, 87, 31, 255 };
static Color KelpBladeColor(Rng& rng) { return ToColor(Mix3({ 0.64f, 0.52f, 0.17f }, { 0.48f, 0.42f, 0.12f }, rng.f())); }

// One blade: a tapering, ruffled strip that starts out from the stalk and bends to stream with the current
static void AddKelpBlade(MeshBuilder& mb, Rng& rng, Vector3 root, Vector3 out, Vector3 stream, float L, float W,
                         float sway, Color col, bool flat, int sections, bool ruffled, bool bladder) {
    if (bladder) {                                        // gas bladder: a small spindle at the base
        Vector3 u, v; Basis(out, &u, &v);
        float bl = 0.16f * L, br = 0.06f * L;
        Vector3 a = root, b = Vector3Add(root, Vector3Scale(out, bl)), m = Vector3Lerp(a, b, 0.45f);
        Color bc = WithTallSway(Shade(col, 1.12f), sway);
        Vector3 ring[3];
        for (int k = 0; k < 3; k++) {
            float ang = 2.0944f * k;
            ring[k] = Vector3Add(m, Vector3Add(Vector3Scale(u, cosf(ang) * br), Vector3Scale(v, sinf(ang) * br)));
        }
        for (int k = 0; k < 3; k++) { mb.triIn(a, ring[k], ring[(k + 1) % 3], bc, m); mb.triIn(b, ring[k], ring[(k + 1) % 3], bc, m); }
        root = b;
    }
    float ruff = rng.r(0, 6.28f);
    if (sections <= 1) {                                  // far away: just a diamond
        Vector3 dir = Vector3Normalize(Vector3Lerp(out, stream, 0.6f));
        if (flat) { dir.y = 0; dir = Vector3Normalize(dir); }
        Vector3 nrm = flat ? UP : Vector3Normalize(Vector3CrossProduct(dir, fabsf(dir.y) > 0.9f ? stream : UP));
        Vector3 sideV = Vector3Normalize(Vector3CrossProduct(nrm, dir));
        Vector3 tip = Vector3Add(root, Vector3Scale(dir, L)), m = Vector3Add(root, Vector3Scale(dir, 0.4f * L));
        Color cm = WithTallSway(Shade(col, 0.9f), sway), ce = WithTallSway(col, sway);
        mb.tri(root, Vector3Add(m, Vector3Scale(sideV, W)), tip, cm, ce, ce, nrm);
        mb.tri(root, tip, Vector3Subtract(m, Vector3Scale(sideV, W)), cm, ce, ce, nrm);
        return;
    }
    Vector3 C0 = root, L0 = root, R0 = root;
    Vector3 c = root;
    for (int j = 1; j <= sections; j++) {
        float t = (float)j / sections;
        Vector3 dir = Vector3Normalize(Vector3Lerp(out, stream, fminf(1.0f, t * 1.3f)));
        if (flat) dir.y = 0;
        dir = Vector3Normalize(dir);
        c = Vector3Add(c, Vector3Scale(dir, L / sections));
        if (flat) c.y = root.y;
        Vector3 nrm = flat ? UP : Vector3Normalize(Vector3CrossProduct(dir, fabsf(dir.y) > 0.9f ? stream : UP));
        Vector3 side = Vector3Normalize(Vector3CrossProduct(nrm, dir));
        if (flat) nrm = UP;
        float wdt = W * sinf(PI * powf(fminf(t, 0.999f), 0.65f)) + (j == sections ? 0.0f : 0.05f * W);
        float r1 = ruffled ? 0.35f * wdt * sinf(j * 2.6f + ruff) : 0.0f, r2 = ruffled ? 0.35f * wdt * sinf(j * 2.6f + ruff + 1.7f) : 0.0f;
        Vector3 Lp = Vector3Add(Vector3Add(c, Vector3Scale(side, wdt)), Vector3Scale(nrm, r1));
        Vector3 Rp = Vector3Add(Vector3Subtract(c, Vector3Scale(side, wdt)), Vector3Scale(nrm, r2));
        Color mid = WithTallSway(Shade(col, 0.82f + 0.1f * t), sway), edge = WithTallSway(Shade(col, 1.0f + 0.12f * t), sway);
        mb.tri(C0, L0, Lp, mid, edge, edge, nrm);
        mb.tri(C0, Lp, c, mid, edge, mid, nrm);
        mb.tri(C0, R0, Rp, mid, edge, edge, nrm);
        mb.tri(C0, Rp, c, mid, edge, mid, nrm);
        C0 = c; L0 = Lp; R0 = Rp;
    }
}

static void AddKelp(MeshBuilder& mb, Rng& rng, Vector3 base, float maxHeight = 1e9f, int lod = 0) {
    float water = -0.4f - base.y;                 // distance up to just under the surface
    float height = fminf(water, maxHeight);
    if (height < 3.0f) return;
    bool canopy = height >= water - 0.01f;
    float segLen = fmaxf(2.0f, height / 45.0f);   // very tall kelp is built from longer pieces...
    float k = segLen / 2.0f;                      // ...with bigger blades and thicker stalks
    float sk = sqrtf(k);

    // ---- layout (identical for every level of detail) ----
    int n = rng.i(3, 6);
    uint32_t holdSeed = rng.next();
    struct Stipe { float ang, h, wob, jx, jz; uint32_t seed; };
    Stipe st[6];
    for (int s = 0; s < n; s++) {
        st[s].ang = rng.r(-0.6f, 0.6f);           // spread around the main current direction
        float roll = rng.f();
        st[s].h = (s == 0 || roll < 0.65f) ? height : height * rng.r(0.45f, 0.9f);   // some are still growing
        st[s].wob = rng.r(0, 6.28f);
        st[s].jx = rng.r(-0.25f, 0.25f) * sk; st[s].jz = rng.r(-0.25f, 0.25f) * sk;
        st[s].seed = rng.next();
    }
    float current = rng.r(0, 2.0f * PI);          // which way the water pushes this plant

    // ---- holdfast ----
    Rng hr(holdSeed);
    Color hc = ToColor({ 0.34f, 0.27f, 0.12f });
    if (lod == 0) {
        AddBlob(mb, hr, base, Vector3Scale({ 0.38f, 0.26f, 0.38f }, sk), 3, 7, hc, 0.35f, 0.2f, true);
        int nh = 8;
        for (int i = 0; i < nh; i++) {                 // haptera: little roots spreading over the rocks
            float a = 2.0f * PI * i / nh + hr.r(-0.3f, 0.3f), r = hr.r(0.6f, 1.0f) * sk;
            Vector3 d = { cosf(a), 0, sinf(a) };
            Vector3 p0 = Vector3Add(base, Vector3Scale(UP, 0.15f * sk));
            Vector3 p1 = Vector3Add(Vector3Add(base, Vector3Scale(d, 0.45f * r)), Vector3Scale(UP, 0.12f * sk));
            Vector3 p2 = Vector3Add(Vector3Add(base, Vector3Scale(d, r)), Vector3Scale(UP, -0.08f));
            AddTube(mb, p0, p1, 0.06f * sk, 0.045f * sk, 3, hc, hc, hc, CAP_NONE);
            AddTube(mb, p1, p2, 0.045f * sk, 0.02f * sk, 3, Shade(hc, 0.9f), Shade(hc, 0.9f), hc, CAP_NONE);
        }
    } else if (lod == 1) {
        AddBlob(mb, hr, base, Vector3Scale({ 0.45f, 0.25f, 0.45f }, sk), 1, 4, hc, 0.2f, 0.1f, true);
    }

    // ---- stalks ----
    int stalkSides = lod == 0 ? 4 : 3;
    float bladeEvery = lod == 0 ? 1.0f : lod == 1 ? 2.0f : 3.0f;   // fewer, bigger blades further away
    int drawn = lod == 0 ? n : lod == 1 ? std::min(n, 3) : std::min(n, 2);   // far away, fewer (thicker) stalks
    for (int s = 0; s < drawn; s++) {
        const Stipe& S = st[s];
        Rng sr(S.seed);
        float ang = current + S.ang;
        Vector3 drift = { cosf(ang), 0, sinf(ang) };              // the current bends it a little
        Vector3 side = Vector3Normalize(Vector3CrossProduct(UP, drift));
        float hs = S.h, lean = fminf(hs * 0.12f, 25.0f), wob = fminf(0.03f * hs, 3.0f);
        bool reaches = canopy && hs >= height - 0.01f;
        float sl = segLen * bladeEvery;
        int segs = std::max(3, (int)(hs / sl));
        if (lod == 2) segs = std::min(segs, hs > 60.0f ? 8 : 4);
        if (lod == 1) segs = std::min(segs, hs > 60.0f ? 16 : 6);
        float sw = 0.045f * powf(k, 0.7f) * (lod == 0 ? 1.0f : lod == 1 ? 2.5f : 4.0f);   // thicker far away, so it doesn't vanish
        Vector3 b0 = { base.x + S.jx, base.y + 0.1f, base.z + S.jz };
        auto P = [&](float t) {
            Vector3 p = Vector3Add(b0, Vector3Add(Vector3Scale(UP, hs * t), Vector3Scale(drift, lean * t * t)));
            return Vector3Add(p, Vector3Scale(side, wob * sinf(t * 5.0f + S.wob) * t));
        };
        float bladeL = lod == 0 ? 1.9f * sk : 1.6f * sk * bladeEvery + 0.3f;
        float bladeW = (lod == 0 ? 0.2f : 0.24f) * sk * (lod == 2 ? 1.5f : 1.0f);
        int sections = lod == 0 ? 3 : 1;
        int perNode = lod == 2 ? 1 : 2;                   // a blade on each side of every node (one, far away)
        Vector3 prev = b0;
        float wPrev = 0.0f;
        int extra = reaches ? (lod == 0 ? 5 : lod == 1 ? 2 : 1) : 0;   // pieces lying along the surface
        Vector3 surfDir = drift;
        for (int i = 1; i <= segs + extra; i++) {
            Vector3 p;
            bool onTop = i > segs;
            if (!onTop) p = P((float)i / segs);
            else {
                surfDir = Vector3Normalize(Vector3Add(surfDir, Vector3Scale(side, sr.r(-0.35f, 0.35f))));
                p = Vector3Add(prev, Vector3Scale(surfDir, 1.6f * k * bladeEvery));
                p.y = -0.4f;
            }
            float wCur = onTop ? 1.0f : (float)i / segs;
            if (lod < 2) AddTube(mb, prev, p, sw, sw, stalkSides, WithTallSway(Shade(KELP_STALK, 0.85f), wPrev), WithTallSway(KELP_STALK, wCur),
                                 KELP_STALK, CAP_NONE);
            else {                                        // far: a flat strip facing across the current
                Color ca = WithTallSway(Shade(KELP_STALK, 0.85f), wPrev), cb = WithTallSway(KELP_STALK, wCur);
                mb.tri(Vector3Add(prev, Vector3Scale(side, sw)), Vector3Subtract(prev, Vector3Scale(side, sw)), Vector3Subtract(p, Vector3Scale(side, sw)), ca, ca, cb, drift);
                mb.tri(Vector3Add(prev, Vector3Scale(side, sw)), Vector3Subtract(p, Vector3Scale(side, sw)), Vector3Add(p, Vector3Scale(side, sw)), ca, cb, cb, drift);
            }
            // blades spiral around the stalk (each turned ~137 degrees from the last) and stream with the current
            Color bc = KelpBladeColor(sr);
            if (!onTop) {
                for (int b = 0; b < perNode; b++) {
                    float spin = i * 2.4f + S.wob + b * 2.6f;
                    Vector3 radial = Vector3Add(Vector3Scale(side, cosf(spin)), Vector3Scale(drift, sinf(spin)));
                    Vector3 out = Vector3Normalize(Vector3Add(radial, Vector3Scale(UP, 0.6f)));
                    Vector3 stream = Vector3Normalize(Vector3Add(Vector3Scale(drift, 0.8f), Vector3Scale(UP, 0.45f)));
                    Vector3 at = b == 0 ? p : Vector3Lerp(prev, p, 0.5f);   // the second one halfway along the piece
                    AddKelpBlade(mb, sr, at, out, stream, bladeL * sr.r(0.8f, 1.2f), bladeW, b == 0 ? wCur : 0.5f * (wPrev + wCur),
                                 b == 0 ? bc : Shade(bc, 0.92f), false, sections, lod == 0, lod == 0);
                }
            } else {                                      // canopy: blades lie flat on the surface, fanned out on both sides
                for (int sgn = -1; sgn <= 1; sgn += 2) {
                    Vector3 out = Vector3Normalize(Vector3Add(Vector3Scale(side, (float)sgn), Vector3Scale(surfDir, 0.6f)));
                    AddKelpBlade(mb, sr, p, out, surfDir, bladeL * sr.r(0.8f, 1.2f), bladeW * 1.2f, 1.0f, bc, true, sections, lod == 0, lod == 0);
                    if (lod > 0) break;
                }
            }
            prev = p; wPrev = wCur;
        }
        if (!reaches && lod == 0) {                       // a growing tip: the curved "scimitar" blade at the top
            Vector3 out = Vector3Normalize(Vector3Add(drift, Vector3Scale(UP, 1.2f)));
            AddKelpBlade(mb, sr, prev, out, Vector3Normalize(Vector3Add(drift, UP)), bladeL * 0.8f, bladeW * 0.8f, 1.0f, KelpBladeColor(sr), false, 3, true, false);
        }
    }
}
// Tall bushy seaweed (Sargassum) that grows in patches on Great Barrier Reef lagoon floors
static void AddSargassum(MeshBuilder& mb, Rng& rng, Vector3 base, float h) {
    int n = rng.i(4, 7);
    for (int fr = 0; fr < n; fr++) {
        float ang = rng.r(0, 2.0f * PI);
        Vector3 lean = { cosf(ang) * rng.r(0.1f, 0.3f), 0, sinf(ang) * rng.r(0.1f, 0.3f) };
        Vector3 side = Vector3Normalize(Vector3CrossProduct(UP, { cosf(ang), 0, sinf(ang) }));
        float fh = h * rng.r(0.6f, 1.0f);
        float segLen = fmaxf(0.5f, fh / 30.0f), leaf = sqrtf(segLen / 0.5f);   // tall fronds use longer pieces and bigger leaves
        int segs = std::max(3, (int)(fh / segLen));
        Vector3 prev = base;
        for (int i = 1; i <= segs; i++) {
            float t = (float)i / segs, t0 = (float)(i - 1) / segs;
            Vector3 p = Vector3Add(base, Vector3Add(Vector3Scale(UP, fh * t), Vector3Scale(lean, fh * t * t)));
            Color c0 = WithTallSway(ToColor({ 0.40f, 0.36f, 0.14f }), t0), c1 = WithTallSway(ToColor({ 0.40f, 0.36f, 0.14f }), t);
            float stem = 0.025f * leaf;
            mb.tri(Vector3Add(prev, Vector3Scale(side, stem)), Vector3Subtract(prev, Vector3Scale(side, stem)), p, c0, c0, c1, lean);
            float sg = (i % 2) ? 1.0f : -1.0f;               // leaves along the stem
            Vector3 leafTip = Vector3Add(p, Vector3Add(Vector3Scale(side, sg * 0.22f * leaf), Vector3Scale(UP, 0.12f * leaf)));
            Color lc = WithTallSway(ToColor(Mix3({ 0.58f, 0.52f, 0.18f }, { 0.45f, 0.42f, 0.14f }, rng.f())), t);
            mb.tri(p, Vector3Add(Vector3Lerp(p, leafTip, 0.5f), { 0, 0.06f * leaf, 0 }), leafTip, lc, UP);
            mb.tri(p, leafTip, Vector3Add(Vector3Lerp(p, leafTip, 0.5f), { 0, -0.06f * leaf, 0 }), Shade(lc, 0.85f), UP);
            prev = p;
        }
    }
}

struct Obstacle { float x, z, r, top; };
static const float CORAL_SCALE = 5.0f;   // overall coral size (1 = the original size)

// One cluster arranged like the sketch: rounded shapes at the back, the three main shapes in front, fillers around
// S (its size) is picked by the caller, so the far, low-detail version can be the same size in the same place.
static void AddCoralCluster(MeshBuilder& mb, Rng& rng, const GroundSampler& gs, float cx, float cz, float h0, float S,
                            std::vector<Obstacle>* obs) {
    const float maxY = -0.8f;                        // keep every piece under the surface
    auto groundAt = [&gs](float x, float z) { return gs.at(x, z) - 0.15f; };
    float back = rng.r(0, 2.0f * PI);                // which side is the "back" of the cluster
    Vector3 bdir = { cosf(back), 0, sinf(back) };

    int nb = rng.i(1, 3);                            // big rounded boulders
    float topY = h0;
    for (int i = 0; i < nb; i++) {
        float a = back + rng.r(-1.0f, 1.0f), off = rng.r(0.2f, 0.7f) * S, rad = rng.r(0.45f, 0.85f) * S;
        float bx = cx + cosf(a) * off, bz = cz + sinf(a) * off, gy = groundAt(bx, bz);
        float ry = rad * rng.r(0.55f, 0.85f);
        AddBlob(mb, rng, { bx, gy + ry * 0.3f, bz }, { rad, ry, rad * rng.r(0.8f, 1.1f) }, 3, 6, PastelColor(rng), 0.22f, 0.12f);
        topY = fmaxf(topY, gy + ry * 1.3f);
    }
    if (rng.f() < 0.8f) {                            // vase coral sitting toward the middle
        float bx = cx + bdir.x * 0.15f * S, bz = cz + bdir.z * 0.15f * S, gy = groundAt(bx, bz);
        float H = fminf(rng.r(0.7f, 1.1f) * S, maxY - gy);
        if (H > 0.3f) { AddVaseCoral(mb, rng, { bx, gy, bz }, rng.r(0.45f, 0.75f) * S, H, CoralColor(rng)); topY = fmaxf(topY, gy + H); }
    }
    int nbr = rng.i(1, 2);                           // branching coral, toward the back
    for (int i = 0; i < nbr; i++) {
        float a = back + rng.r(-1.2f, 1.2f), off = rng.r(0.3f, 0.8f) * S;
        float bx = cx + cosf(a) * off, bz = cz + sinf(a) * off, gy = groundAt(bx, bz);
        Color c = CoralColor(rng);
        Vector3 d0 = Vector3Normalize({ rng.r(-0.2f, 0.2f), 1.0f, rng.r(-0.2f, 0.2f) });
        AddBranch(mb, rng, { bx, gy, bz }, d0, 0.5f * S, 0.09f * S, 2, c, Shade(c, 1.25f), maxY);
        topY = fmaxf(topY, fminf(gy + 1.6f * S, maxY));
    }
    if (rng.f() < 0.75f) {                           // tube coral in front
        float bx = cx - bdir.x * 0.6f * S, bz = cz - bdir.z * 0.6f * S, gy = groundAt(bx, bz);
        AddTubeCoral(mb, rng, { bx, gy, bz }, 0.9f * S, CoralColor(rng), maxY);
        topY = fmaxf(topY, gy + 0.9f * S);
    }
    int nd = rng.i(2, 5);                            // fillers
    for (int i = 0; i < nd; i++) {
        float a = rng.r(0, 2.0f * PI), off = rng.r(0.7f, 1.3f) * S;
        float bx = cx + cosf(a) * off, bz = cz + sinf(a) * off;
        AddDomeCoral(mb, rng, { bx, groundAt(bx, bz), bz }, rng.r(0.15f, 0.35f) * S, CoralColor(rng));
    }
    if (obs) obs->push_back({ cx, cz, 1.25f * S, topY });
}

// =====================================================================
//  LAND: detailed plants and buildings. Every builder takes a level of detail:
//  lod 0 = full detail (close up), 1 = medium (up to ~800 m), 2 = far away (a few triangles).
// =====================================================================
static void AddQuad(MeshBuilder& mb, Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color col, Vector3 out) {
    mb.tri(a, b, c, col, out); mb.tri(a, c, d, col, out);
}
// Box standing on 'base' (centre of its bottom), turned by yaw. bottom = also close the underside.
static void AddBox(MeshBuilder& mb, Vector3 base, float hw, float hd, float h, float yaw, Color col, bool top = true, bool bottom = false) {
    float c = cosf(yaw), s = sinf(yaw);
    auto P = [&](float lx, float ly, float lz) { return Vector3{ base.x + lx * c + lz * s, base.y + ly, base.z - lx * s + lz * c }; };
    Vector3 ctr = P(0, h * 0.5f, 0);
    Vector3 v[8] = { P(-hw, 0, -hd), P(hw, 0, -hd), P(hw, 0, hd), P(-hw, 0, hd), P(-hw, h, -hd), P(hw, h, -hd), P(hw, h, hd), P(-hw, h, hd) };
    Color side = Shade(col, 0.92f);
    for (int k = 0; k < 4; k++) {
        int a = k, b = (k + 1) % 4;
        Color cc = (k % 2) ? col : side;
        mb.triIn(v[a], v[b], v[b + 4], cc, ctr); mb.triIn(v[a], v[b + 4], v[a + 4], cc, ctr);
    }
    if (top)    { mb.triIn(v[4], v[5], v[6], Shade(col, 1.05f), ctr); mb.triIn(v[4], v[6], v[7], Shade(col, 1.05f), ctr); }
    if (bottom) { mb.triIn(v[0], v[1], v[2], Shade(col, 0.7f), ctr); mb.triIn(v[0], v[2], v[3], Shade(col, 0.7f), ctr); }
}
// A leaf: a flat diamond from p along 'dir', facing roughly 'face'
static void AddLeafCard(MeshBuilder& mb, Vector3 p, Vector3 dir, Vector3 face, float L, float W, Color col, float sway) {
    Vector3 side = Vector3CrossProduct(dir, face);
    float sl = Vector3Length(side);
    side = sl > 1e-4f ? Vector3Scale(side, 1.0f / sl) : Vector3{ 1, 0, 0 };
    Vector3 m = Vector3Add(p, Vector3Scale(dir, 0.4f * L)), tip = Vector3Add(p, Vector3Scale(dir, L));
    Color c0 = WithSway(Shade(col, 0.85f), sway * 0.6f), c1 = WithSway(col, sway);
    mb.tri(p, Vector3Add(m, Vector3Scale(side, W)), tip, c0, c1, c1, face);
    mb.tri(p, tip, Vector3Subtract(m, Vector3Scale(side, W)), c0, c1, c1, face);
}
static Vector3 RandDir(Rng& rng, float upBias) {      // random direction, tilted upward by upBias
    float a = rng.r(0, 2.0f * PI), y = rng.r(-1.0f + upBias, 1.0f), r = sqrtf(fmaxf(0.0f, 1.0f - y * y));
    return { cosf(a) * r, y, sinf(a) * r };
}
// A bunch of leaves round a darker core (the core fills the gaps between leaves)
static void AddLeafCluster(MeshBuilder& mb, Rng& rng, Vector3 c, float r, Color col, int leaves, float leafL, float sway, float flat = 1.0f) {
    AddBlob(mb, rng, c, { r * 0.82f, r * 0.72f * flat, r * 0.82f }, 3, 7, Shade(col, 0.8f), 0.35f, 0.15f, false, false, sway * 0.5f);
    for (int i = 0; i < leaves; i++) {
        Vector3 d = RandDir(rng, 0.35f);
        d.y *= flat;
        Vector3 p = Vector3Add(c, { d.x * r * rng.r(0.6f, 0.9f), d.y * r * 0.75f, d.z * r * rng.r(0.6f, 0.9f) });
        Vector3 dir = Vector3Normalize(Vector3Add(d, { rng.r(-0.4f, 0.4f), rng.r(-0.1f, 0.4f), rng.r(-0.4f, 0.4f) }));
        float L = leafL * rng.r(0.8f, 1.25f);
        Color lc = ToColor(Vector3Scale({ col.r / 255.0f, col.g / 255.0f * rng.r(0.95f, 1.08f), col.b / 255.0f }, rng.r(0.85f, 1.15f)));
        AddLeafCard(mb, p, dir, d, L, L * 0.38f, lc, sway);
    }
}

// ---------------- Palms ----------------
static void AddPalmTree(MeshBuilder& mb, Rng& rng, Vector3 base, Vector3 leanDir, float H, int lod) {
    float lean = rng.r(0.12f, 0.45f), bend = rng.r(1.4f, 2.0f);
    auto P = [&](float t) { return Vector3Add(Vector3Add(base, Vector3Scale(UP, H * t)), Vector3Scale(leanDir, H * lean * powf(t, bend))); };
    Color barkA = ToColor({ 0.52f, 0.43f, 0.31f }), barkB = ToColor({ 0.40f, 0.32f, 0.23f });
    int seg = lod == 0 ? 12 : lod == 1 ? 5 : 2, sides = lod == 0 ? 8 : lod == 1 ? 5 : 3;
    for (int i = 0; i < seg; i++) {                      // ringed trunk, thicker at the foot
        float t0 = (float)i / seg, t1 = (float)(i + 1) / seg;
        float r0 = 0.17f + 0.13f * powf(1.0f - t0, 4.0f), r1 = 0.17f + 0.13f * powf(1.0f - t1, 4.0f);
        Color c = (lod == 0 && i % 2) ? barkA : barkB;
        AddTube(mb, P(t0 - (i == 0 ? 0.06f : 0.0f)), P(t1), r0, r1, sides, WithSway(c, 0.1f * t0), WithSway(c, 0.1f * t1), c, CAP_NONE);
    }
    Vector3 top = P(1.0f);
    int n = lod == 0 ? rng.i(12, 16) : lod == 1 ? 8 : 5;
    float L = H * rng.r(0.36f, 0.46f);
    for (int f = 0; f < n; f++) {
        float a = 2.0f * PI * f / n + rng.r(-0.15f, 0.15f);
        Vector3 dirH = { cosf(a), 0, sinf(a) };
        float rise = rng.r(0.15f, 0.55f), droop = rng.r(0.75f, 1.15f), fl = L * rng.r(0.85f, 1.1f);
        bool dead = lod == 0 && f % 7 == 3;              // an old brown frond hanging down
        if (dead) { rise = -0.6f; droop = 0.4f; }
        Color leaf = dead ? ToColor({ 0.55f, 0.45f, 0.26f }) : ToColor(Mix3({ 0.20f, 0.46f, 0.13f }, { 0.40f, 0.60f, 0.20f }, rng.f()));
        if (lod == 2) {                                  // two triangles per frond
            Vector3 mid = Vector3Add(top, Vector3Add(Vector3Scale(dirH, fl * 0.55f), Vector3Scale(UP, fl * (rise * 0.55f - droop * 0.3f))));
            Vector3 tip = Vector3Add(top, Vector3Add(Vector3Scale(dirH, fl), Vector3Scale(UP, fl * (rise - droop))));
            Vector3 side = Vector3Scale(Vector3CrossProduct(UP, dirH), fl * 0.17f);
            mb.tri(top, Vector3Add(mid, side), tip, WithSway(leaf, 0.1f), WithSway(leaf, 0.3f), WithSway(leaf, 0.5f), UP);
            mb.tri(top, tip, Vector3Subtract(mid, side), WithSway(leaf, 0.1f), WithSway(leaf, 0.5f), WithSway(leaf, 0.3f), UP);
            continue;
        }
        if (lod == 1) { AddFrond(mb, top, dirH, fl, rise, droop, fl * 0.17f, 3, leaf, 0.1f, 0.5f); continue; }
        // full detail: a stem (rachis) with ~20 pairs of narrow leaflets hanging off it
        const int K = 9, PAIRS = 20;
        Vector3 pts[K + 1];
        for (int k = 0; k <= K; k++) {
            float s = (float)k / K;
            pts[k] = Vector3Add(top, Vector3Add(Vector3Scale(dirH, fl * s), Vector3Scale(UP, fl * (rise * s - droop * s * s))));
        }
        Color stem = Shade(leaf, 0.75f);
        Vector3 side = Vector3CrossProduct(UP, dirH);
        for (int k = 0; k < K; k++) {
            float w = 0.05f * (1.0f - (float)k / K) + 0.01f;
            mb.tri(Vector3Add(pts[k], Vector3Scale(side, w)), Vector3Subtract(pts[k], Vector3Scale(side, w)), pts[k + 1],
                   WithSway(stem, 0.1f + 0.4f * k / K), WithSway(stem, 0.1f + 0.4f * k / K), WithSway(stem, 0.1f + 0.4f * (k + 1) / K), UP);
        }
        for (int q = 1; q <= PAIRS; q++) {
            float s = (float)q / (PAIRS + 1);
            int k = std::min((int)(s * K), K - 1);
            float fr = s * K - k;
            Vector3 p = Vector3Lerp(pts[k], pts[k + 1], fr), along = Vector3Normalize(Vector3Subtract(pts[k + 1], pts[k]));
            float ll = fl * 0.32f * sinf(PI * fminf(s * 1.05f + 0.08f, 1.0f)) + 0.15f;
            float sw = 0.1f + 0.4f * s;
            for (int sd = -1; sd <= 1; sd += 2) {
                Vector3 out = Vector3Normalize(Vector3Add(Vector3Scale(side, (float)sd), Vector3Add(Vector3Scale(along, 0.55f), Vector3Scale(UP, -0.55f - 0.3f * s))));
                Vector3 tip = Vector3Add(p, Vector3Scale(out, ll));
                Vector3 wv = Vector3Scale(along, 0.06f);
                Color lc = WithSway(Shade(leaf, rng.r(0.9f, 1.1f)), sw), tc = WithSway(leaf, sw + 0.1f);
                mb.tri(Vector3Subtract(p, wv), Vector3Add(p, wv), tip, lc, lc, tc, UP);
            }
        }
    }
    if (lod < 2) {                                       // coconuts
        int nc = lod == 0 ? rng.i(3, 7) : 3;
        for (int i = 0; i < nc; i++) {
            float a = rng.r(0, 2.0f * PI);
            Vector3 c = Vector3Add(top, { cosf(a) * 0.28f, -0.3f - rng.r(0, 0.2f), sinf(a) * 0.28f });
            AddBlob(mb, rng, c, { 0.17f, 0.2f, 0.17f }, 2, lod == 0 ? 6 : 4, rng.f() < 0.5f ? ToColor({ 0.42f, 0.34f, 0.12f }) : ToColor({ 0.40f, 0.52f, 0.15f }), 0.1f, 0.1f, false, false, 0.1f);
        }
    }
}
// Pandanus (screw pine): a forked trunk standing on stilt roots, with spiky tufts of long leaves
static void AddPandanus(MeshBuilder& mb, Rng& rng, Vector3 base, float H, int lod) {
    Color bark = ToColor({ 0.48f, 0.42f, 0.34f });
    Vector3 fork = Vector3Add(base, { rng.r(-0.4f, 0.4f), H * 0.5f, rng.r(-0.4f, 0.4f) });
    AddTube(mb, Vector3Add(base, Vector3Scale(UP, 0.8f)), fork, 0.16f, 0.13f, lod == 0 ? 6 : 3, bark, bark, bark, CAP_NONE);
    if (lod == 0)
        for (int k = 0; k < 6; k++) {                    // stilt roots
            float a = 2.0f * PI * k / 6 + rng.r(-0.3f, 0.3f), d = rng.r(0.7f, 1.2f);
            Vector3 g = { base.x + cosf(a) * d, base.y - 0.1f, base.z + sinf(a) * d };
            AddTube(mb, Vector3Add(base, Vector3Scale(UP, rng.r(0.9f, 1.5f))), g, 0.05f, 0.04f, 3, Shade(bark, 0.9f), Shade(bark, 0.8f), bark, CAP_NONE);
        }
    int nb = lod == 2 ? 2 : rng.i(2, 4);
    for (int b = 0; b < nb; b++) {
        float a = rng.r(0, 2.0f * PI);
        Vector3 tip = Vector3Add(fork, { cosf(a) * H * 0.3f, H * rng.r(0.3f, 0.5f), sinf(a) * H * 0.3f });
        AddTube(mb, fork, tip, 0.1f, 0.07f, lod == 0 ? 5 : 3, bark, bark, bark, CAP_NONE);
        int nl = lod == 0 ? 16 : lod == 1 ? 7 : 4;
        Color leaf = ToColor(Mix3({ 0.30f, 0.48f, 0.20f }, { 0.45f, 0.55f, 0.25f }, rng.f()));
        for (int l = 0; l < nl; l++) {                   // long strap leaves arching out in a spiral
            float la = l * 2.4f + a, up = rng.r(-0.2f, 0.9f);
            Vector3 d = Vector3Normalize({ cosf(la), up, sinf(la) });
            float L = rng.r(1.2f, 1.8f);
            Vector3 m = Vector3Add(tip, Vector3Scale(d, L * 0.5f));
            Vector3 e = Vector3Add(Vector3Add(tip, Vector3Scale(d, L)), { 0, -0.35f * L, 0 });
            Vector3 side = Vector3Scale(Vector3Normalize(Vector3CrossProduct(d, UP)), 0.07f);
            Color c0 = WithSway(Shade(leaf, 0.85f), 0.1f), c1 = WithSway(leaf, 0.3f);
            mb.tri(Vector3Add(tip, side), Vector3Subtract(tip, side), m, c0, c0, c1, UP);
            mb.tri(Vector3Add(m, side), Vector3Subtract(m, side), e, c1, c1, WithSway(leaf, 0.45f), UP);
        }
        if (lod == 0 && rng.f() < 0.4f)                 // the pineapple-like fruit
            AddBlob(mb, rng, Vector3Add(tip, { 0, -0.35f, 0 }), { 0.18f, 0.24f, 0.18f }, 3, 6, ToColor({ 0.92f, 0.52f, 0.15f }), 0.15f, 0.2f);
    }
}

// ---------------- Broadleaf trees (rainforest, Pisonia, coast live oak) ----------------
struct TreeStyle {
    float trunkFrac;      // trunk height before the crown, fraction of the tree's height
    float spread;         // crown width / height
    float flat;           // crown squash (1 = round)
    float leafL;          // leaf length (m)
    int branches, clusters, leaves;
    Vector3 bark, leafA, leafB;
    bool buttress;
};
static void AddHangingVine(MeshBuilder& mb, Rng& rng, Vector3 from, Vector3 to, float sag) {   // a liana with leaves
    Color vc = ToColor({ 0.30f, 0.33f, 0.16f }), lc = ToColor(Mix3({ 0.18f, 0.42f, 0.12f }, { 0.30f, 0.52f, 0.16f }, rng.f()));
    const int N = 7;
    Vector3 prev = from;
    for (int i = 1; i <= N; i++) {
        float t = (float)i / N;
        Vector3 p = Vector3Lerp(from, to, t);
        p.y -= sag * 4.0f * t * (1.0f - t);
        AddTube(mb, prev, p, 0.04f, 0.035f, 3, WithSway(vc, 0.2f), WithSway(vc, 0.3f), vc, CAP_NONE);
        Vector3 d = RandDir(rng, 0.0f);
        AddLeafCard(mb, p, Vector3Normalize(Vector3Add(d, { 0, -0.5f, 0 })), d, 0.3f, 0.12f, lc, 0.35f);
        AddLeafCard(mb, Vector3Lerp(prev, p, 0.5f), Vector3Normalize(Vector3Add(Vector3Negate(d), { 0, -0.5f, 0 })), d, 0.28f, 0.11f, lc, 0.35f);
        prev = p;
    }
}
static void AddBroadleaf(MeshBuilder& mb, Rng& rng, Vector3 base, float H, const TreeStyle& st, int lod, bool vines) {
    Color bark = ToColor(Vector3Scale(st.bark, rng.r(0.9f, 1.1f)));
    Color leaf = ToColor(Mix3(st.leafA, st.leafB, rng.f()));
    if (rng.f() < 0.04f) leaf = ToColor({ 0.85f, 0.28f, 0.20f });   // now and then one in flower (flame tree)
    float yc = H * st.trunkFrac, r0 = fmaxf(0.12f, H * 0.03f);
    Vector3 lean = { rng.r(-0.08f, 0.08f) * H, 0, rng.r(-0.08f, 0.08f) * H };
    Vector3 crownBase = Vector3Add(Vector3Add(base, Vector3Scale(UP, yc)), Vector3Scale(lean, 0.5f));
    float crownH = H - yc, crownR = H * st.spread * 0.5f;
    Vector3 crownC = Vector3Add(crownBase, Vector3Add(Vector3Scale(UP, crownH * 0.5f), Vector3Scale(lean, 0.5f)));
    if (lod == 2) {                                      // trunk + one leafy lump
        AddTube(mb, Vector3Subtract(base, Vector3Scale(UP, 0.5f)), crownBase, r0, r0 * 0.7f, 3, bark, bark, bark, CAP_NONE);
        AddBlob(mb, rng, crownC, { crownR, crownH * 0.5f * st.flat + 0.5f, crownR }, 3, 5, leaf, 0.3f, 0.15f, false, false, 0.04f);
        return;
    }
    // trunk (a slight curve)
    int ts = lod == 0 ? 3 : 1, sides = lod == 0 ? 7 : 4;
    Vector3 prev = Vector3Subtract(base, Vector3Scale(UP, 0.8f));
    for (int i = 1; i <= ts; i++) {
        float t = (float)i / ts;
        Vector3 p = Vector3Add(Vector3Add(base, Vector3Scale(UP, yc * t)), Vector3Scale(lean, 0.5f * t * t));
        AddTube(mb, prev, p, r0 * (1.0f - 0.25f * (t - 1.0f / ts)), r0 * (1.0f - 0.25f * t), sides, Shade(bark, 0.9f), bark, bark, CAP_NONE);
        prev = p;
    }
    if (lod == 0 && st.buttress)                         // buttress roots: thin fins flaring out at the foot
        for (int k = 0; k < 5; k++) {
            float a = 2.0f * PI * k / 5 + rng.r(-0.3f, 0.3f), reach = r0 * rng.r(3.0f, 4.5f), hgt = r0 * rng.r(3.0f, 5.0f);
            Vector3 d = { cosf(a), 0, sinf(a) };
            Vector3 top = Vector3Add(base, Vector3Scale(UP, hgt)), foot = Vector3Add(Vector3Add(base, Vector3Scale(d, reach)), { 0, -0.15f, 0 });
            Vector3 in = Vector3Add(base, Vector3Scale(UP, -0.2f));
            Vector3 side = Vector3Scale(Vector3CrossProduct(UP, d), 0.06f);
            mb.tri(Vector3Add(top, side), Vector3Add(foot, side), Vector3Add(in, side), Shade(bark, 0.95f), side);
            mb.tri(Vector3Subtract(top, side), Vector3Subtract(foot, side), Vector3Subtract(in, side), Shade(bark, 0.85f), Vector3Negate(side));
        }
    // main branches, each ending in leaf clusters
    std::vector<Vector3> ends;
    int nb = lod == 0 ? st.branches : std::max(2, st.branches / 2);
    for (int b = 0; b < nb; b++) {
        float a = 2.0f * PI * b / nb + rng.r(-0.4f, 0.4f);
        Vector3 from = Vector3Add(crownBase, Vector3Scale(UP, -rng.r(0.0f, 0.12f) * H));
        Vector3 dir = Vector3Normalize({ cosf(a) * st.spread, rng.r(0.5f, 1.0f), sinf(a) * st.spread });
        float len = H * rng.r(0.28f, 0.42f);
        Vector3 to = Vector3Add(from, Vector3Scale(dir, len));
        to.y = fminf(to.y, base.y + H - 1.0f);
        AddTube(mb, from, to, r0 * 0.6f, r0 * 0.3f, lod == 0 ? 5 : 3, bark, bark, bark, CAP_NONE);
        if (lod == 0)
            for (int s = 0; s < 2; s++) {                // forks
                Vector3 d2 = Vector3Normalize(Vector3Add(dir, { rng.r(-0.7f, 0.7f), rng.r(-0.2f, 0.4f), rng.r(-0.7f, 0.7f) }));
                Vector3 t2 = Vector3Add(Vector3Lerp(from, to, 0.6f), Vector3Scale(d2, len * 0.45f));
                AddTube(mb, Vector3Lerp(from, to, 0.6f), t2, r0 * 0.3f, r0 * 0.15f, 3, bark, bark, bark, CAP_NONE);
                ends.push_back(t2);
            }
        ends.push_back(to);
    }
    int nc = lod == 0 ? st.clusters : std::max(4, st.clusters / 3);
    for (int i = (int)ends.size(); i < nc; i++) {        // more clusters filling out the crown
        Vector3 d = RandDir(rng, 0.2f);
        ends.push_back(Vector3Add(crownC, { d.x * crownR * 0.8f, d.y * crownH * 0.45f * st.flat, d.z * crownR * 0.8f }));
    }
    float cr = fmaxf(crownR * (lod == 0 ? 0.40f : 0.55f), 0.8f);
    for (int i = 0; i < (int)ends.size() && i < nc; i++) {
        Color lc = Shade(leaf, rng.r(0.88f, 1.12f));
        if (lod == 0) AddLeafCluster(mb, rng, ends[i], cr * rng.r(0.8f, 1.15f), lc, st.leaves, st.leafL, 0.06f, st.flat);
        else          AddBlob(mb, rng, ends[i], { cr, cr * 0.8f * st.flat, cr }, 3, 5, lc, 0.35f, 0.15f, false, false, 0.04f);
    }
    if (lod == 0 && vines) {
        for (int v = 0; v < 3; v++) {                    // lianas hanging from the branches
            Vector3 from = ends[rng.i(0, (int)ends.size() - 1)];
            Vector3 to = { from.x + rng.r(-2.0f, 2.0f), base.y + rng.r(0.5f, yc * 0.6f), from.z + rng.r(-2.0f, 2.0f) };
            AddHangingVine(mb, rng, from, to, rng.r(0.5f, 2.0f));
        }
        Color vc = ToColor({ 0.22f, 0.45f, 0.15f });     // a climber spiralling up the trunk
        Vector3 pv = Vector3Add(base, { r0 * 1.1f, 0.1f, 0 });
        for (int i = 1; i <= 10; i++) {
            float t = i / 10.0f, a = t * 6.0f * PI;
            Vector3 p = Vector3Add(Vector3Add(base, Vector3Scale(UP, yc * t)), { cosf(a) * r0 * 1.15f, 0, sinf(a) * r0 * 1.15f });
            Vector3 out = Vector3Normalize({ cosf(a), 0.3f, sinf(a) });
            AddLeafCard(mb, p, Vector3Normalize(Vector3Add(out, { 0, -0.3f, 0 })), out, 0.35f, 0.15f, vc, 0.05f);
            AddTube(mb, pv, p, 0.03f, 0.03f, 3, vc, vc, vc, CAP_NONE);
            pv = p;
        }
    }
}
static const TreeStyle RAINFOREST = { 0.50f, 0.72f, 0.85f, 0.95f, 5, 20, 14, { 0.47f, 0.42f, 0.35f }, { 0.14f, 0.36f, 0.12f }, { 0.32f, 0.54f, 0.18f }, true };
static const TreeStyle PISONIA    = { 0.32f, 0.95f, 0.80f, 0.80f, 4, 12, 14, { 0.62f, 0.58f, 0.50f }, { 0.30f, 0.55f, 0.20f }, { 0.44f, 0.64f, 0.26f }, false };
static const TreeStyle LIVE_OAK   = { 0.26f, 1.20f, 0.72f, 0.60f, 6, 22, 14, { 0.36f, 0.32f, 0.28f }, { 0.20f, 0.32f, 0.14f }, { 0.30f, 0.40f, 0.18f }, false };

// ---------------- Conifers ----------------
// Hoop pine (reef islands) and Monterey pine: whorls of branches with tufts of needles at the ends
static void AddConifer(MeshBuilder& mb, Rng& rng, Vector3 base, float H, bool hoop, int lod) {
    Color bark = ToColor(hoop ? Vector3{ 0.38f, 0.30f, 0.24f } : Vector3{ 0.33f, 0.26f, 0.21f });
    Color dark = ToColor(hoop ? Mix3({ 0.12f, 0.30f, 0.15f }, { 0.18f, 0.38f, 0.18f }, rng.f()) : Mix3({ 0.13f, 0.29f, 0.14f }, { 0.20f, 0.36f, 0.17f }, rng.f()));
    float r0 = fmaxf(0.15f, H * 0.018f);
    AddTube(mb, Vector3Subtract(base, Vector3Scale(UP, 0.8f)), Vector3Add(base, Vector3Scale(UP, H)), r0, 0.05f, lod == 0 ? 6 : 3, bark, bark, bark, CAP_NONE);
    if (lod == 2) {
        float y0 = hoop ? 0.45f : 0.35f;
        AddTube(mb, Vector3Add(base, Vector3Scale(UP, H * y0)), Vector3Add(base, Vector3Scale(UP, H * 1.02f)), H * (hoop ? 0.15f : 0.22f), 0.2f, 4, dark, Shade(dark, 1.15f), dark, CAP_SOLID);
        return;
    }
    if (lod == 1) {
        for (int t = 0; t < 3; t++) {
            float y0 = H * ((hoop ? 0.42f : 0.32f) + 0.19f * t), r = H * ((hoop ? 0.17f : 0.24f) - 0.045f * t);
            AddTube(mb, Vector3Add(base, Vector3Scale(UP, y0)), Vector3Add(base, Vector3Scale(UP, y0 + H * 0.28f)), r, 0.05f, 6, dark, Shade(dark, 1.2f), dark, CAP_NONE);
        }
        return;
    }
    float start = hoop ? 0.4f : 0.3f;
    int whorls = std::max(4, (int)(H * (1.0f - start) / (hoop ? 1.5f : 1.8f)));
    for (int w = 0; w < whorls; w++) {
        float t = (float)w / whorls, y = H * (start + (1.0f - start) * t);
        float len = H * (hoop ? 0.2f : 0.28f) * (1.0f - t * 0.75f) * rng.r(0.8f, 1.15f);
        int nb = hoop ? 5 : rng.i(3, 5);
        float a0 = rng.r(0, 2.0f * PI);
        for (int b = 0; b < nb; b++) {
            float a = a0 + 2.0f * PI * b / nb + rng.r(-0.3f, 0.3f);
            Vector3 d = Vector3Normalize({ cosf(a), hoop ? 0.15f : rng.r(-0.1f, 0.35f), sinf(a) });
            Vector3 from = Vector3Add(base, Vector3Scale(UP, y));
            Vector3 to = Vector3Add(Vector3Add(from, Vector3Scale(d, len)), { 0, hoop ? len * 0.25f : 0.0f, 0 });   // hoop pine branch tips turn up
            AddTube(mb, from, to, 0.06f, 0.03f, 3, bark, bark, bark, CAP_NONE);
            float tr = fmaxf(0.5f, len * (hoop ? 0.32f : 0.45f));
            AddBlob(mb, rng, Vector3Lerp(from, to, hoop ? 0.85f : 0.65f), { tr, tr * 0.65f, tr }, 3, 6, Shade(dark, rng.r(0.9f, 1.15f)), 0.35f, 0.15f, false, false, 0.05f);
            for (int k = 0; k < (hoop ? 4 : 6); k++) {    // needle sprays sticking out of the tuft
                Vector3 nd = Vector3Normalize(Vector3Add(d, RandDir(rng, 0.2f)));
                AddLeafCard(mb, Vector3Lerp(from, to, rng.r(0.5f, 1.0f)), nd, UP, tr * 1.1f, tr * 0.22f, Shade(dark, 1.15f), 0.06f);
            }
        }
    }
    AddBlob(mb, rng, Vector3Add(base, Vector3Scale(UP, H)), { 0.5f, 1.0f, 0.5f }, 2, 5, dark, 0.2f, 0.1f, false, false, 0.05f);
}
// Monterey cypress: a twisted trunk, limbs swept away from the sea wind, flat-topped pads of foliage
static void AddCypress(MeshBuilder& mb, Rng& rng, Vector3 base, float H, Vector3 lee, int lod) {
    Color bark = ToColor({ 0.40f, 0.33f, 0.28f }), foliage = ToColor(Mix3({ 0.13f, 0.28f, 0.14f }, { 0.20f, 0.34f, 0.16f }, rng.f()));
    Vector3 top = Vector3Add(Vector3Add(base, Vector3Scale(UP, H * 0.55f)), Vector3Scale(lee, H * 0.3f));
    AddTube(mb, Vector3Subtract(base, Vector3Scale(UP, 0.5f)), top, fmaxf(0.2f, H * 0.04f), H * 0.02f, lod == 0 ? 6 : 3, bark, bark, bark, CAP_NONE);
    int np = lod == 0 ? rng.i(8, 12) : lod == 1 ? 4 : 2;
    for (int i = 0; i < np; i++) {
        float t = (float)i / np;
        Vector3 c = Vector3Add(top, { lee.x * H * rng.r(-0.2f, 0.6f) + rng.r(-0.3f, 0.3f) * H, H * rng.r(-0.1f, 0.4f) * (1.0f - t * 0.3f), lee.z * H * rng.r(-0.2f, 0.6f) + rng.r(-0.3f, 0.3f) * H });
        float r = H * rng.r(0.18f, 0.28f);
        if (lod == 0) {
            AddTube(mb, Vector3Lerp(base, top, 0.7f), c, H * 0.015f + 0.05f, 0.04f, 3, bark, bark, bark, CAP_NONE);
            AddLeafCluster(mb, rng, c, r, foliage, 14, r * 0.55f, 0.05f, 0.5f);
        } else AddBlob(mb, rng, c, { r, r * 0.45f, r }, 3, 5, foliage, 0.3f, 0.15f, false, false, 0.04f);
    }
}

// ---------------- Smaller plants (only drawn close up) ----------------
static void AddBamboo(MeshBuilder& mb, Rng& rng, Vector3 base, float H, int lod) {
    int n = lod == 0 ? rng.i(10, 16) : 6;
    Color cane = ToColor(Mix3({ 0.55f, 0.62f, 0.25f }, { 0.45f, 0.55f, 0.20f }, rng.f())), node = Shade(cane, 0.7f);
    Color leaf = ToColor({ 0.30f, 0.55f, 0.18f });
    for (int i = 0; i < n; i++) {
        Vector3 b = Vector3Add(base, { rng.r(-0.8f, 0.8f), -0.2f, rng.r(-0.8f, 0.8f) });
        Vector3 d = Vector3Normalize({ rng.r(-0.18f, 0.18f), 1.0f, rng.r(-0.18f, 0.18f) });
        float h = H * rng.r(0.7f, 1.05f);
        int segs = lod == 0 ? 6 : 1;
        for (int s = 0; s < segs; s++) {
            float t0 = (float)s / segs, t1 = (float)(s + 1) / segs;
            Vector3 p0 = Vector3Add(b, Vector3Scale(d, h * t0)), p1 = Vector3Add(b, Vector3Scale(d, h * t1));
            p1 = Vector3Add(p1, { d.x * h * 0.08f * t1 * t1, 0, d.z * h * 0.08f * t1 * t1 });   // tops arch over
            AddTube(mb, p0, p1, 0.06f, 0.05f, lod == 0 ? 4 : 3, WithSway(node, 0.15f * t0), WithSway(cane, 0.15f * t1), cane, CAP_NONE);
            if (lod == 0 && t0 > 0.4f)
                for (int k = 0; k < 3; k++) {
                    Vector3 ld = Vector3Normalize(Vector3Add(RandDir(rng, -0.2f), { 0, -0.3f, 0 }));
                    AddLeafCard(mb, p1, ld, UP, 0.45f, 0.06f, leaf, 0.3f);
                }
        }
    }
}
// Elephant-ear / taro plant: big heart-shaped leaves on long stalks
static void AddBigLeafPlant(MeshBuilder& mb, Rng& rng, Vector3 base, float S) {
    int n = rng.i(4, 7);
    Color stalk = ToColor({ 0.40f, 0.55f, 0.25f }), leaf = ToColor(Mix3({ 0.20f, 0.50f, 0.15f }, { 0.35f, 0.62f, 0.22f }, rng.f()));
    for (int i = 0; i < n; i++) {
        float a = 2.0f * PI * i / n + rng.r(-0.3f, 0.3f);
        Vector3 d = { cosf(a), 0, sinf(a) };
        Vector3 top = Vector3Add(base, Vector3Add(Vector3Scale(d, S * rng.r(0.3f, 0.6f)), Vector3Scale(UP, S * rng.r(0.6f, 1.0f))));
        AddTube(mb, base, top, 0.035f * S, 0.025f * S, 3, stalk, WithSway(stalk, 0.2f), stalk, CAP_NONE);
        // the leaf hangs down from the top of the stalk: heart shape, folded along the midrib
        float L = S * rng.r(0.55f, 0.8f), W = L * 0.42f;
        Vector3 dir = Vector3Normalize(Vector3Add(d, { 0, -0.55f, 0 }));
        Vector3 side = Vector3Normalize(Vector3CrossProduct(dir, UP));
        Vector3 nrm = Vector3Normalize(Vector3CrossProduct(side, dir));
        Vector3 tip = Vector3Add(top, Vector3Scale(dir, L));
        Vector3 lobeL = Vector3Add(Vector3Add(top, Vector3Scale(side, W)), Vector3Scale(dir, -0.15f * L));
        Vector3 lobeR = Vector3Add(Vector3Subtract(top, Vector3Scale(side, W)), Vector3Scale(dir, -0.15f * L));
        Vector3 wideL = Vector3Add(Vector3Add(top, Vector3Scale(dir, 0.35f * L)), Vector3Add(Vector3Scale(side, W * 1.05f), Vector3Scale(nrm, -0.08f * L)));
        Vector3 wideR = Vector3Add(Vector3Add(top, Vector3Scale(dir, 0.35f * L)), Vector3Add(Vector3Scale(side, -W * 1.05f), Vector3Scale(nrm, -0.08f * L)));
        Vector3 mid = Vector3Add(top, Vector3Scale(dir, 0.4f * L));
        Color c0 = WithSway(Shade(leaf, 0.9f), 0.25f), c1 = WithSway(leaf, 0.35f), c2 = WithSway(Shade(leaf, 1.15f), 0.4f);
        mb.tri(top, lobeL, wideL, c0, c1, c1, nrm); mb.tri(top, wideL, mid, c0, c1, c0, nrm); mb.tri(mid, wideL, tip, c0, c1, c2, nrm);
        mb.tri(top, lobeR, wideR, c0, c1, c1, nrm); mb.tri(top, wideR, mid, c0, c1, c0, nrm); mb.tri(mid, wideR, tip, c0, c1, c2, nrm);
    }
}
static void AddFernPlant(MeshBuilder& mb, Rng& rng, Vector3 base, float L, Color col) {
    int n = rng.i(6, 9);
    for (int i = 0; i < n; i++) {
        float a = 2.0f * PI * i / n + rng.r(-0.3f, 0.3f);
        Vector3 d = { cosf(a), 0, sinf(a) }, side = { -d.z, 0, d.x };
        float fl = L * rng.r(0.7f, 1.1f), rise = rng.r(0.8f, 1.2f);
        Vector3 prev = base;
        for (int k = 1; k <= 6; k++) {
            float s = k / 6.0f;
            Vector3 p = Vector3Add(base, Vector3Add(Vector3Scale(d, fl * s), Vector3Scale(UP, fl * (rise * s - 1.2f * s * s))));
            float pl = fl * 0.22f * (1.0f - s * 0.7f), sw = 0.4f * s;
            for (int sd = -1; sd <= 1; sd += 2) {
                Vector3 tip = Vector3Add(p, Vector3Add(Vector3Scale(side, pl * sd), Vector3Scale(d, pl * 0.3f)));
                mb.tri(prev, p, tip, WithSway(Shade(col, 0.9f), sw), WithSway(col, sw), WithSway(Shade(col, 1.1f), sw + 0.1f), UP);
            }
            prev = p;
        }
    }
}
static void AddGrassTuft(MeshBuilder& mb, Rng& rng, Vector3 base, float h, Color col) {
    int n = rng.i(6, 10);
    for (int i = 0; i < n; i++) {
        float a = rng.r(0, 2.0f * PI), lean = rng.r(0.1f, 0.5f), bh = h * rng.r(0.6f, 1.1f);
        Vector3 d = { cosf(a), 0, sinf(a) };
        Vector3 b0 = Vector3Add(base, Vector3Scale(d, 0.05f)), side = Vector3Scale(Vector3CrossProduct(UP, d), 0.025f);
        Vector3 tip = Vector3Add(base, Vector3Add(Vector3Scale(UP, bh), Vector3Scale(d, bh * lean)));
        mb.tri(Vector3Add(b0, side), Vector3Subtract(b0, side), tip, WithSway(Shade(col, 0.8f), 0.0f), WithSway(Shade(col, 0.8f), 0.0f), WithSway(Shade(col, 1.15f), 0.5f), d);
    }
}
static void AddFlowers(MeshBuilder& mb, Rng& rng, Vector3 base, Color petal, int n, float h) {
    Color stem = ToColor({ 0.30f, 0.45f, 0.18f });
    for (int i = 0; i < n; i++) {
        Vector3 b = Vector3Add(base, { rng.r(-0.3f, 0.3f), 0, rng.r(-0.3f, 0.3f) });
        Vector3 t = Vector3Add(b, { rng.r(-0.05f, 0.05f), h * rng.r(0.7f, 1.2f), rng.r(-0.05f, 0.05f) });
        mb.tri(Vector3Add(b, { 0.01f, 0, 0 }), Vector3Add(b, { -0.01f, 0, 0 }), t, stem, stem, WithSway(stem, 0.3f), { 0, 0, 1 });
        float r = 0.05f + h * 0.08f;
        for (int p = 0; p < 4; p++) {                     // four petals
            float a = p * PI * 0.5f + rng.r(0, 0.5f);
            Vector3 e = Vector3Add(t, { cosf(a) * r, 0.02f, sinf(a) * r });
            Vector3 f = Vector3Add(t, { cosf(a + 0.8f) * r * 0.6f, 0.03f, sinf(a + 0.8f) * r * 0.6f });
            mb.tri(t, e, f, WithSway(petal, 0.3f), UP);
        }
    }
}
// Beach morning glory: runners creeping over the sand with two-lobed leaves and purple flowers
static void AddBeachVine(MeshBuilder& mb, Rng& rng, const GroundSampler& gs, Vector3 base) {
    Color run = ToColor({ 0.45f, 0.35f, 0.30f }), leaf = ToColor({ 0.25f, 0.50f, 0.20f }), fl = ToColor({ 0.78f, 0.35f, 0.75f });
    for (int r = 0; r < 3; r++) {
        float a = rng.r(0, 2.0f * PI);
        Vector3 p = base;
        for (int k = 0; k < 7; k++) {
            a += rng.r(-0.5f, 0.5f);
            Vector3 q = { p.x + cosf(a) * 0.5f, 0, p.z + sinf(a) * 0.5f };
            q.y = gs.at(q.x, q.z) + 0.03f;
            Vector3 side = Vector3Scale(Vector3Normalize({ -sinf(a), 0, cosf(a) }), 0.015f);
            mb.tri(Vector3Add(p, side), Vector3Subtract(p, side), q, run, UP);
            Vector3 lp = Vector3Add(q, { 0, 0.04f, 0 });
            AddLeafCard(mb, lp, Vector3Normalize({ -sinf(a), 0.4f, cosf(a) }), UP, 0.14f, 0.09f, leaf, 0.0f);
            AddLeafCard(mb, lp, Vector3Normalize({ sinf(a), 0.4f, -cosf(a) }), UP, 0.14f, 0.09f, leaf, 0.0f);
            if (k % 3 == 2) AddFlowers(mb, rng, q, fl, 1, 0.08f);
            p = q;
        }
    }
}
static void AddIcePlant(MeshBuilder& mb, Rng& rng, Vector3 base) {     // the fat-leaved succulent carpeting California beaches
    Color g = ToColor(Mix3({ 0.35f, 0.55f, 0.25f }, { 0.55f, 0.45f, 0.30f }, rng.f()));
    for (int i = 0; i < 14; i++) {
        float a = rng.r(0, 2.0f * PI), d = rng.r(0, 0.6f);
        Vector3 b = Vector3Add(base, { cosf(a) * d, 0.0f, sinf(a) * d });
        Vector3 t = Vector3Add(b, { cosf(a) * 0.2f, rng.r(0.08f, 0.2f), sinf(a) * 0.2f });
        AddTube(mb, b, t, 0.03f, 0.015f, 3, g, Shade(g, 1.2f), g, CAP_NONE);
    }
    AddFlowers(mb, rng, Vector3Add(base, { 0, 0.05f, 0 }), rng.f() < 0.6f ? ToColor({ 0.95f, 0.35f, 0.65f }) : ToColor({ 0.98f, 0.85f, 0.30f }), 3, 0.1f);
}
static void AddBoulder(MeshBuilder& mb, Rng& rng, Vector3 base, float s, Vector3 tint, int lod, bool lichen) {
    Color c = ToColor(Vector3Scale(tint, rng.r(0.85f, 1.1f)));
    if (lod == 2) { AddBlob(mb, rng, Vector3Add(base, { 0, s * 0.25f, 0 }), { s * 0.6f, s * 0.45f, s * 0.55f }, 2, 4, c, 0.3f, 0.2f); return; }
    AddBlob(mb, rng, Vector3Add(base, { 0, s * 0.25f, 0 }), { s * 0.6f, s * 0.45f, s * 0.55f }, lod == 0 ? 3 : 2, lod == 0 ? 7 : 5, c, 0.35f, 0.2f);
    if (lod == 0 && lichen)                               // orange and pale-green lichen spots
        for (int k = 0; k < 4; k++) {
            Vector3 d = RandDir(rng, 0.4f);
            Vector3 p = Vector3Add(base, { d.x * s * 0.55f, s * 0.25f + d.y * s * 0.45f + 0.02f, d.z * s * 0.5f });
            Color lc = rng.f() < 0.5f ? ToColor({ 0.90f, 0.55f, 0.15f }) : ToColor({ 0.70f, 0.75f, 0.55f });
            AddBlob(mb, rng, p, { s * 0.12f, s * 0.04f, s * 0.12f }, 1, 5, lc, 0.2f, 0.1f, true);
        }
}

// ---------------- Buildings ----------------
// Frame helper: local coordinates of a building -> world
struct BFrame {
    float x, z, y, c, s;
    BFrame(const Building& b) : x(b.x), z(b.z), y(b.floor), c(cosf(b.yaw)), s(sinf(b.yaw)) {}
    Vector3 P(float lx, float ly, float lz) const { return { x + lx * c + lz * s, y + ly, z - lx * s + lz * c }; }
    Vector3 D(float lx, float ly, float lz) const { return { lx * c + lz * s, ly, -lx * s + lz * c }; }
};
// A rectangle on a wall: wall plane given by its outward normal (local), centre (lu along the wall, ly up)
static void WallRect(MeshBuilder& mb, const BFrame& F, int face, float hw, float hd, float u, float y, float w, float h, float out, Color col) {
    // face: 0 = front (+z), 1 = back (-z), 2 = right (+x), 3 = left (-x)
    Vector3 n, a, b, c, d;
    float e = out;
    auto Q = [&](float uu, float yy) -> Vector3 {
        switch (face) {
            case 0:  return F.P(uu, yy, hd + e);
            case 1:  return F.P(-uu, yy, -hd - e);
            case 2:  return F.P(hw + e, yy, -uu);
            default: return F.P(-hw - e, yy, uu);
        }
    };
    n = face == 0 ? F.D(0, 0, 1) : face == 1 ? F.D(0, 0, -1) : face == 2 ? F.D(1, 0, 0) : F.D(-1, 0, 0);
    a = Q(u - w * 0.5f, y - h * 0.5f); b = Q(u + w * 0.5f, y - h * 0.5f); c = Q(u + w * 0.5f, y + h * 0.5f); d = Q(u - w * 0.5f, y + h * 0.5f);
    AddQuad(mb, a, b, c, d, col, n);
}
static void AddWindow(MeshBuilder& mb, const BFrame& F, int face, float hw, float hd, float u, float y, float w, float h, Color frame) {
    WallRect(mb, F, face, hw, hd, u, y, w + 0.18f, h + 0.18f, 0.02f, frame);
    WallRect(mb, F, face, hw, hd, u, y, w, h, 0.04f, ToColor({ 0.22f, 0.28f, 0.34f }));
    WallRect(mb, F, face, hw, hd, u, y, 0.06f, h, 0.05f, frame);                  // glazing bar
}
// Gable roof over a w x d box (ridge along local x), eaves at height eave, ridge rh higher
static void AddGableRoof(MeshBuilder& mb, const BFrame& F, float hw, float hd, float eave, float rh, float over, Color roof, Color gable) {
    Vector3 r0 = F.P(-hw - over, eave + rh, 0), r1 = F.P(hw + over, eave + rh, 0);
    float sl = over * rh / hd;
    Vector3 f0 = F.P(-hw - over, eave - sl, hd + over), f1 = F.P(hw + over, eave - sl, hd + over);
    Vector3 b0 = F.P(-hw - over, eave - sl, -hd - over), b1 = F.P(hw + over, eave - sl, -hd - over);
    AddQuad(mb, f0, f1, r1, r0, roof, F.D(0, hd, rh));
    AddQuad(mb, b1, b0, r0, r1, Shade(roof, 0.9f), F.D(0, hd, -rh));
    for (int sd = -1; sd <= 1; sd += 2) {                 // gable ends
        Vector3 g0 = F.P(sd * hw, eave, hd), g1 = F.P(sd * hw, eave, -hd), g2 = F.P(sd * hw, eave + rh, 0);
        mb.tri(g0, g1, g2, gable, F.D((float)sd, 0, 0));
    }
}
static void AddHipRoof(MeshBuilder& mb, const BFrame& F, float hw, float hd, float eave, float rh, float over, Color roof) {
    float ridge = fmaxf(hw - hd, 0.0f);
    Vector3 e[4] = { F.P(-hw - over, eave, -hd - over), F.P(hw + over, eave, -hd - over), F.P(hw + over, eave, hd + over), F.P(-hw - over, eave, hd + over) };
    Vector3 r0 = F.P(-ridge, eave + rh, 0), r1 = F.P(ridge, eave + rh, 0), ctr = F.P(0, eave - 1.0f, 0);
    mb.triIn(e[3], e[2], r1, roof, ctr); mb.triIn(e[3], r1, r0, roof, ctr);
    mb.triIn(e[0], e[1], r1, Shade(roof, 0.9f), ctr); mb.triIn(e[0], r1, r0, Shade(roof, 0.9f), ctr);
    mb.triIn(e[1], e[2], r1, Shade(roof, 0.95f), ctr);
    mb.triIn(e[3], e[0], r0, Shade(roof, 0.85f), ctr);
}
static void AddBuilding(MeshBuilder& mb, Rng& rng, const Building& b, int lod) {
    BFrame F(b);
    float hw = b.w * 0.5f, hd = b.d * 0.5f, H = b.h * b.floors;
    Vector3 base = { b.x, b.floor, b.z };
    Color trim = ToColor({ 0.96f, 0.96f, 0.94f });
    switch (b.kind) {
    case BK_STACK: {
        int sides = lod == 0 ? 14 : lod == 1 ? 8 : 5;
        Vector3 g = { b.x, b.ground, b.z };
        AddTube(mb, g, Vector3Add(g, { 0, b.h * 0.86f, 0 }), b.w * 0.5f, b.w * 0.36f, sides, b.wall, b.wall, b.wall, CAP_NONE);
        AddTube(mb, Vector3Add(g, { 0, b.h * 0.86f, 0 }), Vector3Add(g, { 0, b.h * 0.93f, 0 }), b.w * 0.36f, b.w * 0.35f, sides, b.roof, b.roof, b.roof, CAP_NONE);
        AddTube(mb, Vector3Add(g, { 0, b.h * 0.93f, 0 }), Vector3Add(g, { 0, b.h, 0 }), b.w * 0.35f, b.w * 0.34f, sides, b.wall, b.wall, ToColor({ 0.2f, 0.2f, 0.2f }), CAP_HOLLOW);
        if (lod == 0) AddBox(mb, { b.x, b.ground, b.z }, b.w * 0.9f, b.w * 0.9f, 4.0f, b.yaw, ToColor({ 0.6f, 0.6f, 0.58f }));
        return;
    }
    case BK_LIGHTHOUSE: {
        int sides = lod == 0 ? 12 : 6;
        Vector3 g = { b.x, b.ground, b.z };
        float top = b.floor - b.ground + b.h;
        AddTube(mb, g, Vector3Add(g, { 0, top * 0.62f, 0 }), 2.9f, 2.3f, sides, b.wall, b.wall, b.wall, CAP_NONE);
        AddTube(mb, Vector3Add(g, { 0, top * 0.62f, 0 }), Vector3Add(g, { 0, top * 0.78f, 0 }), 2.3f, 2.05f, sides, b.roof, b.roof, b.roof, CAP_NONE);
        AddTube(mb, Vector3Add(g, { 0, top * 0.78f, 0 }), Vector3Add(g, { 0, top, 0 }), 2.05f, 1.9f, sides, b.wall, b.wall, b.wall, CAP_SOLID);
        if (lod == 2) return;
        Vector3 t = Vector3Add(g, { 0, top, 0 });
        AddTube(mb, t, Vector3Add(t, { 0, 0.35f, 0 }), 2.7f, 2.7f, sides, ToColor({ 0.2f, 0.2f, 0.22f }), ToColor({ 0.2f, 0.2f, 0.22f }), ToColor({ 0.25f, 0.25f, 0.27f }), CAP_SOLID);   // gallery
        AddTube(mb, Vector3Add(t, { 0, 0.35f, 0 }), Vector3Add(t, { 0, 2.6f, 0 }), 1.35f, 1.35f, sides, ToColor({ 1.0f, 0.92f, 0.62f }), ToColor({ 1.0f, 0.92f, 0.62f }), WHITE, CAP_NONE);   // lit lantern
        AddBlob(mb, rng, Vector3Add(t, { 0, 2.6f, 0 }), { 1.5f, 1.1f, 1.5f }, 2, sides, b.roof, 0.0f, 0.05f, true);
        if (lod == 0) for (int k = 0; k < 4; k++) AddWindow(mb, F, k, 2.4f, 2.4f, 0.0f, top * (0.25f + 0.2f * k) - (b.floor - b.ground), 0.6f, 0.9f, ToColor({ 0.3f, 0.3f, 0.3f }));
        return;
    }
    default: break;
    }
    // ---- foundation ----
    if (lod == 2) {
        // far away: no foundation details
    } else if (b.kind == BK_HUT) {                       // stilts
        int nx = lod == 0 ? 3 : 2;
        for (int i = 0; i < nx; i++)
            for (int j = 0; j < 2; j++) {
                Vector3 p = F.P(-hw + 0.3f + (b.w - 0.6f) * i / (nx - 1), 0, j == 0 ? -hd + 0.3f : hd - 0.3f);
                AddBox(mb, { p.x, b.ground, p.z }, 0.09f, 0.09f, b.floor - b.ground + 0.05f, b.yaw, ToColor({ 0.42f, 0.33f, 0.22f }), false);
            }
        AddBox(mb, { b.x, b.floor - 0.12f, b.z }, hw + 0.4f, hd + 0.4f, 0.14f, b.yaw, ToColor({ 0.55f, 0.45f, 0.30f }), true, true);   // deck
    } else if (b.kind == BK_ARCTIC && lod < 2) {         // stone footings
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 2; j++) {
                Vector3 p = F.P(-hw + 0.4f + (b.w - 0.8f) * i / 2.0f, 0, j == 0 ? -hd + 0.4f : hd - 0.4f);
                AddBox(mb, { p.x, b.ground, p.z }, 0.25f, 0.25f, b.floor - b.ground, b.yaw, ToColor({ 0.50f, 0.50f, 0.50f }), false);
            }
    } else {
        AddBox(mb, { b.x, b.ground, b.z }, hw + 0.05f, hd + 0.05f, b.floor - b.ground + 0.02f, b.yaw, ToColor({ 0.58f, 0.57f, 0.55f }), false);
    }
    // ---- walls ----
    AddBox(mb, base, hw, hd, H, b.yaw, b.wall, b.kind == BK_STATION || lod == 2);
    if (lod == 2) {                                      // far away: walls + a simple roof
        if (b.kind == BK_STATION) return;
        AddGableRoof(mb, F, hw, hd, H, fminf(b.w, b.d) * 0.35f, 0.3f, b.roof, b.wall);
        return;
    }
    // ---- roof ----
    float pitch = b.kind == BK_ARCTIC ? 0.55f : b.kind == BK_CHURCH ? 0.75f : b.kind == BK_HUT ? 0.9f : b.kind == BK_SHED ? 0.18f : 0.4f;
    float over = b.kind == BK_HUT ? 0.8f : 0.45f;
    if (b.kind == BK_HUT) {                              // thatched hip roof with a ragged fringe
        AddHipRoof(mb, F, hw, hd, H, fmaxf(b.w, b.d) * 0.55f, over, b.roof);
        if (lod == 0)
            for (int k = 0; k < 4; k++) {
                float len = (k % 2 == 0 ? b.w : b.d) + 2.0f * over;
                int n = (int)(len / 0.35f);
                for (int i = 0; i < n; i++) {
                    float u = -0.5f * len + (i + 0.5f) * len / n, hang = rng.r(0.15f, 0.35f);
                    Vector3 p0, p1, p2;
                    if (k == 0)      { p0 = F.P(u - 0.17f, H, hd + over); p1 = F.P(u + 0.17f, H, hd + over); p2 = F.P(u, H - hang, hd + over + 0.05f); }
                    else if (k == 1) { p0 = F.P(u - 0.17f, H, -hd - over); p1 = F.P(u + 0.17f, H, -hd - over); p2 = F.P(u, H - hang, -hd - over - 0.05f); }
                    else if (k == 2) { p0 = F.P(hw + over, H, u - 0.17f); p1 = F.P(hw + over, H, u + 0.17f); p2 = F.P(hw + over + 0.05f, H - hang, u); }
                    else             { p0 = F.P(-hw - over, H, u - 0.17f); p1 = F.P(-hw - over, H, u + 0.17f); p2 = F.P(-hw - over - 0.05f, H - hang, u); }
                    mb.tri(p0, p1, p2, Shade(b.roof, rng.r(0.75f, 0.95f)), Vector3Subtract(p2, base));
                }
            }
    } else if (b.kind == BK_RESORT) {
        AddHipRoof(mb, F, hw, hd, H, fminf(b.w, b.d) * 0.3f, over, b.roof);
    } else if (b.kind == BK_STATION) {
        if (lod == 0) {                                  // solar panels + radio mast on the flat roof
            for (int k = 0; k < 3; k++) {
                float u = -hw + 1.2f + k * (b.w - 2.4f) / 2.0f;
                Vector3 a = F.P(u - 0.8f, H + 0.2f, -1.0f), c = F.P(u + 0.8f, H + 0.2f, -1.0f), d = F.P(u + 0.8f, H + 0.9f, 0.6f), e = F.P(u - 0.8f, H + 0.9f, 0.6f);
                AddQuad(mb, a, c, d, e, ToColor({ 0.12f, 0.18f, 0.35f }), F.D(0, 1, -0.4f));
            }
            Vector3 m = F.P(hw - 0.8f, H, -hd + 0.8f);
            AddTube(mb, m, Vector3Add(m, { 0, 7.0f, 0 }), 0.06f, 0.03f, 4, trim, trim, trim, CAP_NONE);
        }
    } else {
        AddGableRoof(mb, F, hw, hd, H, fminf(b.w, b.d) * pitch * 0.5f, over, b.roof, b.wall);
    }
    if (b.kind == BK_CHURCH) {                           // bell tower with a spire and a cross
        float th = H + 6.0f;
        Vector3 tb = F.P(0, 0, hd - 1.6f);
        AddBox(mb, tb, 1.7f, 1.7f, th, b.yaw, trim);
        BFrame T = F; T.x = tb.x; T.z = tb.z;
        AddHipRoof(mb, T, 1.7f, 1.7f, th, 0.0f, 0.15f, b.roof);
        AddTube(mb, Vector3Add(tb, { 0, th, 0 }), Vector3Add(tb, { 0, th + 6.0f, 0 }), 1.6f, 0.05f, 4, b.roof, b.roof, b.roof, CAP_NONE);
        AddBox(mb, Vector3Add(tb, { 0, th + 6.0f, 0 }), 0.06f, 0.06f, 1.4f, b.yaw, trim);
        AddBox(mb, Vector3Add(tb, { 0, th + 6.8f, 0 }), 0.45f, 0.06f, 0.12f, b.yaw, trim);
    }
    if (lod == 1) {                                      // medium: dark bands where the windows are
        for (int f = 0; f < b.floors; f++)
            for (int k = 0; k < 2; k++) WallRect(mb, F, k, hw, hd, 0.0f, b.h * f + b.h * 0.55f, b.w * 0.7f, 0.9f, 0.03f, ToColor({ 0.25f, 0.28f, 0.32f }));
        return;
    }
    // ---- full detail: windows, door, steps, trim, porch, chimney ----
    Color frame = b.kind == BK_HUT ? ToColor({ 0.40f, 0.31f, 0.20f }) : b.kind == BK_SHED ? ToColor({ 0.35f, 0.35f, 0.35f }) : trim;
    float doorW = b.kind == BK_SHED ? 4.0f : 1.0f, doorH = b.kind == BK_SHED ? 4.2f : 2.05f;
    float doorU = b.kind == BK_SHED ? 0.0f : (b.w > 6.0f ? -hw * 0.45f : 0.0f);
    WallRect(mb, F, 0, hw, hd, doorU, doorH * 0.5f, doorW + 0.2f, doorH + 0.1f, 0.02f, frame);
    WallRect(mb, F, 0, hw, hd, doorU, doorH * 0.5f, doorW, doorH, 0.04f, b.kind == BK_HUT ? ToColor({ 0.15f, 0.12f, 0.10f }) : ToColor(Mix3({ 0.45f, 0.25f, 0.18f }, { 0.20f, 0.30f, 0.45f }, rng.f())));
    for (int f = 0; f < b.floors; f++) {
        float y = b.h * f + b.h * 0.58f;
        float ww = b.kind == BK_RESORT ? 1.8f : b.kind == BK_SHED ? 1.6f : 1.0f, wh = b.kind == BK_RESORT ? 1.9f : b.kind == BK_SHED ? 0.8f : 1.2f;
        if (b.kind == BK_SHED) y = H - 1.0f;
        for (int k = 0; k < 4; k++) {
            float len = (k < 2) ? b.w : b.d;
            int n = std::max(1, (int)(len / (b.kind == BK_RESORT ? 3.6f : 2.8f)));
            for (int i = 0; i < n; i++) {
                float u = -0.5f * len + (i + 0.5f) * len / n;
                if (k == 0 && f == 0 && fabsf(u - doorU) < doorW * 0.5f + ww * 0.6f) continue;   // keep clear of the door
                AddWindow(mb, F, k, hw, hd, u, y, ww, wh, frame);
            }
        }
        if (b.kind == BK_RESORT && f > 0) {              // balcony along the front of each upper floor
            AddBox(mb, F.P(0, b.h * f - 0.12f, hd + 0.75f), hw - 0.2f, 0.75f, 0.12f, b.yaw, trim, true, true);
            WallRect(mb, F, 0, hw, hd + 1.45f, 0.0f, b.h * f + 0.5f, b.w - 0.4f, 0.9f, 0.0f, ToColor({ 0.75f, 0.88f, 0.92f }));
        }
    }
    if (b.kind == BK_ARCTIC || b.kind == BK_HOUSE || b.kind == BK_CHURCH)   // white corner boards
        for (int k = 0; k < 4; k++) {
            Vector3 p = F.P(k < 2 ? -hw : hw, 0, k % 2 ? -hd : hd);
            AddBox(mb, p, 0.09f, 0.09f, H, b.yaw, trim, false);
        }
    float rise = b.floor - b.ground;                     // steps up to the door
    if (rise > 0.35f) {
        int ns = std::min(6, (int)(rise / 0.2f));
        for (int i = 0; i < ns; i++) {
            float h = rise * (ns - i) / ns;
            AddBox(mb, F.P(doorU, -rise, hd + 0.3f + i * 0.3f), doorW * 0.6f, 0.15f, h, b.yaw, b.kind == BK_HUT ? ToColor({ 0.45f, 0.35f, 0.24f }) : ToColor({ 0.55f, 0.53f, 0.50f }));
        }
    }
    if (b.kind == BK_HOUSE && (b.seed & 1)) {            // front porch
        AddBox(mb, F.P(0, -0.1f, hd + 1.1f), hw * 0.8f, 1.1f, 0.12f, b.yaw, ToColor({ 0.55f, 0.47f, 0.38f }), true, true);
        for (int sd = -1; sd <= 1; sd += 2) AddBox(mb, F.P(sd * hw * 0.75f, 0, hd + 2.0f), 0.08f, 0.08f, 2.6f, b.yaw, trim, false);
        AddBox(mb, F.P(0, 2.6f, hd + 1.1f), hw * 0.85f, 1.2f, 0.1f, b.yaw, b.roof, true, true);
    }
    if ((b.kind == BK_HOUSE || b.kind == BK_ARCTIC) && (b.seed & 2)) {   // chimney
        AddBox(mb, F.P(hw * 0.5f, H, -hd * 0.3f), 0.35f, 0.35f, fminf(b.w, b.d) * 0.3f + 0.8f, b.yaw, ToColor({ 0.55f, 0.32f, 0.26f }));
    }
    if (b.kind == BK_RESORT && (b.seed & 4)) {           // swimming pool out front
        Vector3 p = F.P(0, -(b.floor - b.ground) + 0.42f, hd + 7.0f);
        AddBox(mb, p, hw * 0.6f, 2.5f, 0.02f, b.yaw, ToColor({ 0.25f, 0.70f, 0.85f }), true);
        AddBox(mb, Vector3Add(p, { 0, -0.05f, 0 }), hw * 0.6f + 0.6f, 3.1f, 0.06f, b.yaw, trim, true);
    }
}
// Wooden pier: deck on pilings, with a railing close up
static void AddPierSegment(MeshBuilder& mb, int loc, const Pier& p, float t0, float t1, int lod) {
    Vector3 dir = Vector3Normalize(Vector3Subtract(p.b, p.a));
    float L = Vector3Distance(p.a, p.b), yaw = atan2f(dir.x, dir.z);
    Vector3 side = { dir.z, 0, -dir.x };
    const float deckY = 1.9f;
    Color wood = ToColor({ 0.50f, 0.40f, 0.30f }), pile = ToColor({ 0.33f, 0.27f, 0.21f });
    Vector3 m = Vector3Lerp(p.a, p.b, 0.5f * (t0 + t1));
    m.y = deckY - 0.25f;
    AddBox(mb, m, p.width * 0.5f, (t1 - t0) * L * 0.5f + 0.02f, 0.25f, yaw, wood, true, true);
    if (lod == 2) return;
    float step = lod == 0 ? 4.0f : 12.0f;
    int rows = p.width > 6.0f ? 3 : 2;
    for (float d = t0 * L; d < t1 * L; d += step)
        for (int r = 0; r < rows; r++) {
            float s = (rows == 2 ? (r == 0 ? -0.45f : 0.45f) : (r - 1) * 0.45f) * p.width;
            Vector3 q = Vector3Add(Vector3Add(p.a, Vector3Scale(dir, d)), Vector3Scale(side, s));
            float g = LocationHeight(loc, q.x, q.z) - 0.5f;
            if (g > deckY - 0.3f) continue;
            AddTube(mb, { q.x, g, q.z }, { q.x, deckY - 0.2f, q.z }, 0.16f, 0.15f, lod == 0 ? 6 : 3, pile, pile, pile, CAP_NONE);
        }
    if (lod == 0)
        for (int sd = -1; sd <= 1; sd += 2) {            // railing
            Vector3 a = Vector3Add(Vector3Lerp(p.a, p.b, t0), Vector3Scale(side, sd * p.width * 0.48f));
            Vector3 b = Vector3Add(Vector3Lerp(p.a, p.b, t1), Vector3Scale(side, sd * p.width * 0.48f));
            a.y = b.y = deckY + 1.0f;
            AddTube(mb, a, b, 0.04f, 0.04f, 3, wood, wood, wood, CAP_NONE);
            for (float d = 0; d <= 1.0f; d += 0.5f) {
                Vector3 q = Vector3Lerp(a, b, d);
                AddTube(mb, { q.x, deckY, q.z }, q, 0.05f, 0.05f, 3, wood, wood, wood, CAP_NONE);
            }
        }
}

// =====================================================================
//  LAND TILES - plants, buildings and piers, built in 128 m squares at three levels of detail.
//  Close tiles (< ~260 m) get full detail, tiles within ~800 m medium, and everything else is merged
//  4 x 4 into far-away meshes. The detailed versions are built on worker threads while you play.
//  Every plant's place comes from its own grid cell's random numbers, so all levels agree.
// =====================================================================
static const float LAND_TILE = 128.0f;
static const int   SUPER_N   = 4;                 // far tiles are merged 4 x 4 (512 m) into one mesh
static const float LOD0_DIST = 260.0f, LOD1_DIST = 800.0f;

struct LandResult { std::vector<MeshBuilder> parts; std::vector<Obstacle> obs; Vector3 lo = { 0, 0, 0 }, hi = { 0, 0, 0 }; bool any = false; };

static int NearestReefIsland(float x, float z) {
    int best = 0; float bd = 1e9f;
    for (int k = 0; k < REEF_ISLAND_COUNT; k++) {
        float d = hypotf(x - REEF_ISLANDS[k].x, z - REEF_ISLANDS[k].z) / REEF_ISLANDS[k].r;
        if (d < bd) { bd = d; best = k; }
    }
    return best;
}
static bool TownStreet(const Village& V, float x, float z) {
    float dx = x - V.x, dz = z - V.z;
    float yaw = atan2f(V.seaward.x, V.seaward.z), cs = cosf(yaw), sn = sinf(yaw);
    float lu = dx * cs - dz * sn, lv = dx * sn + dz * cs;
    float su = fabsf(fmodf(fabsf(lu), 54.0f) - 27.0f), sv = fabsf(fmodf(fabsf(lv), 54.0f) - 27.0f);
    return su > 22.5f || sv > 22.5f;
}

static void GenLandTile(int loc, const GroundSampler& gs, int tx, int tz, int lod, MeshBuilder& mb, std::vector<Obstacle>* obs) {
    float x0 = tx * LAND_TILE, z0 = tz * LAND_TILE, x1 = x0 + LAND_TILE, z1 = z0 + LAND_TILE;
    const Settlements& S = GetSettlements(loc);
    auto inTile = [&](float x, float z) { return x >= x0 && x < x1 && z >= z0 && z < z1; };

    // ---- buildings and piers that belong to this tile ----
    std::vector<const Building*> near;
    for (const Building& b : S.buildings) {
        if (b.x < x0 - 40.0f || b.x > x1 + 40.0f || b.z < z0 - 40.0f || b.z > z1 + 40.0f) continue;
        near.push_back(&b);
        if (!inTile(b.x, b.z)) continue;
        Rng br(b.seed);
        AddBuilding(mb, br, b, lod);
        if (obs) obs->push_back({ b.x, b.z, 0.5f * fmaxf(b.w, b.d) + 0.4f, b.floor + b.h * b.floors });
    }
    for (const Pier& p : S.piers) {
        float L = Vector3Distance(p.a, p.b);
        int n = (int)ceilf(L / 10.0f);
        for (int i = 0; i < n; i++) {
            float t0 = (float)i / n, t1 = (float)(i + 1) / n;
            Vector3 m = Vector3Lerp(p.a, p.b, 0.5f * (t0 + t1));
            if (inTile(m.x, m.z)) AddPierSegment(mb, loc, p, t0, t1, lod);
        }
    }
    auto blocked = [&](float x, float z, float pad) {
        for (const Building* b : near)
            if (hypotf(x - b->x, z - b->z) < 0.62f * fmaxf(b->w, b->d) + pad) return true;
        for (const Village& V : S.villages)
            if ((V.style == VS_TOWN || V.style == VS_PIERTOWN || V.style == VS_HARBOR) && hypotf(x - V.x, z - V.z) < V.r && TownStreet(V, x, z)) return true;
        return false;
    };
    auto town = [&](float x, float z) {
        for (const Village& V : S.villages)
            if ((V.style == VS_TOWN || V.style == VS_PIERTOWN || V.style == VS_HARBOR) && hypotf(x - V.x, z - V.z) < V.r) return true;
        return false;
    };
    auto slopeAt = [&](float x, float z, Vector3* downhill) {
        float gx = (LocationHeight(loc, x + 1.5f, z) - LocationHeight(loc, x - 1.5f, z)) / 3.0f;
        float gz = (LocationHeight(loc, x, z + 1.5f) - LocationHeight(loc, x, z - 1.5f)) / 3.0f;
        float g = sqrtf(gx * gx + gz * gz);
        *downhill = g > 1e-4f ? Vector3{ -gx / g, 0, -gz / g } : Vector3{ 1, 0, 0 };
        return g;
    };
    auto addObs = [&](float x, float z, float r, float top) { if (obs) obs->push_back({ x, z, r, top }); };

    // ---- trees and boulders: one per 8 m cell at most ----
    const float TC = 8.0f;
    int gx0 = (int)floorf(x0 / TC), gz0 = (int)floorf(z0 / TC), n = (int)(LAND_TILE / TC);
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            int gx = gx0 + i, gz = gz0 + j;
            Rng rng(HashCell(gx, gz) ^ 0x7A3D5EEDu ^ (uint32_t)(loc * 0x9E3779B1u));
            float x = (gx + rng.r(0.1f, 0.9f)) * TC, z = (gz + rng.r(0.1f, 0.9f)) * TC;
            float r = rng.f(), r2 = rng.f(), u = rng.f();
            Rng pr(rng.next());                          // the plant's own shape
            float h = LocationHeight(loc, x, z);
            if (h < 0.4f) continue;
            if (blocked(x, z, 2.0f)) continue;
            Vector3 down;
            float slope = slopeAt(x, z, &down), ny = 1.0f / sqrtf(1.0f + slope * slope);
            Vector3 p = { x, gs.at(x, z) - 0.15f, z };
            if (loc == 0) {
                int isl = NearestReefIsland(x, z);
                bool cay = REEF_ISLANDS[isl].cay;
                Vector3 granite = { 0.62f, 0.56f, 0.52f };
                if (h < 3.0f) {                          // beach
                    if (r < 0.10f)      { AddPalmTree(mb, pr, p, down, Lerp(7.0f, 12.0f, u), lod); addObs(x, z, 0.35f, h + 10.0f); }
                    else if (r < 0.15f) { AddPandanus(mb, pr, p, Lerp(4.0f, 7.0f, u), lod); addObs(x, z, 0.5f, h + 5.0f); }
                    else if (r < 0.19f) { float s = Lerp(0.6f, 2.6f, u * u); if (lod < 2 || s > 1.6f) { AddBoulder(mb, pr, p, s, granite, lod, false); addObs(x, z, s * 0.5f, h + s * 0.7f); } }
                } else if (slope < 1.1f) {
                    if (cay || h < 10.0f) {               // low coastal strip and sand cays
                        if (r < 0.25f)      AddPalmTree(mb, pr, p, down, Lerp(8.0f, 13.0f, u), lod);
                        else if (r < 0.38f) AddPandanus(mb, pr, p, Lerp(4.0f, 7.5f, u), lod);
                        else if (r < 0.62f) AddBroadleaf(mb, pr, p, Lerp(6.0f, 11.0f, u), PISONIA, lod, false);
                    } else {                              // forested hills
                        float forest = SmoothStepF(0.35f, 0.55f, Fbm2(x * 0.01f + isl * 7.0f, z * 0.01f, 3));
                        float pt = 0.35f + 0.55f * forest;
                        if (h > 60.0f && r < 0.18f)  AddConifer(mb, pr, p, Lerp(14.0f, 28.0f, u), true, lod);
                        else if (r < pt)             AddBroadleaf(mb, pr, p, Lerp(12.0f, 26.0f, u) * (0.7f + 0.3f * forest), RAINFOREST, lod, r2 < 0.45f);
                        else if (r < pt + 0.06f)     { if (lod < 2) AddBamboo(mb, pr, p, Lerp(8.0f, 13.0f, u), lod); }
                        else if (r < pt + 0.10f)     { float s = Lerp(0.8f, 3.0f, u); if (lod < 2 || s > 1.6f) AddBoulder(mb, pr, p, s, granite, lod, false); }
                    }
                } else if (r < 0.25f) { float s = Lerp(1.0f, 3.5f, u); if (lod < 2 || s > 1.6f) AddBoulder(mb, pr, p, s, granite, lod, false); }
            } else if (loc == 1) {
                bool beach = h < 6.0f && ny > 0.85f;
                float forest = SmoothStepF(0.5f, 0.65f, Fbm2(x * 0.0025f, z * 0.0025f, 3) + h * 0.0002f);
                Vector3 granite = { 0.60f, 0.55f, 0.50f };
                if (town(x, z)) {                        // gardens and street trees
                    if (r < 0.10f) { if (r2 < 0.5f) AddBroadleaf(mb, pr, p, Lerp(6.0f, 10.0f, u), LIVE_OAK, lod, false); else AddCypress(mb, pr, p, Lerp(6.0f, 10.0f, u), Vector3Negate(down), lod); }
                    continue;
                }
                if (beach) { if (r < 0.04f) { float s = Lerp(0.8f, 3.0f, u); if (lod < 2 || s > 1.6f) AddBoulder(mb, pr, p, s, granite, lod, false); } continue; }
                if (slope > 1.0f) { if (r < 0.2f) { float s = Lerp(1.0f, 4.0f, u); if (lod < 2 || s > 1.6f) AddBoulder(mb, pr, p, s, granite, lod, false); } continue; }
                if (h < 80.0f && r < 0.14f) AddCypress(mb, pr, p, Lerp(8.0f, 16.0f, u), Vector3Negate(down), lod);   // wind-shaped, along the bluffs
                else if (forest > 0.3f && r < 0.8f * forest) {
                    if (r2 < 0.6f) AddConifer(mb, pr, p, Lerp(18.0f, 30.0f, u), false, lod);
                    else           AddBroadleaf(mb, pr, p, Lerp(9.0f, 15.0f, u), LIVE_OAK, lod, false);
                } else if (r < 0.05f) AddBroadleaf(mb, pr, p, Lerp(8.0f, 14.0f, u), LIVE_OAK, lod, false);    // lone oaks on the golden hills
                else if (r < 0.08f) { float s = Lerp(0.8f, 3.0f, u); if (lod < 2 || s > 1.6f) AddBoulder(mb, pr, p, s, granite, lod, false); }
            } else {
                if (r < 0.14f) {                         // boulders dropped by the glaciers, with lichen
                    float s = u < 0.7f ? Lerp(0.5f, 1.6f, u / 0.7f) : Lerp(1.6f, 4.5f, (u - 0.7f) / 0.3f);
                    if (lod < 2 || s > 2.0f) AddBoulder(mb, pr, p, s, { 0.46f, 0.45f, 0.44f }, lod, true);
                }
            }
        }
    if (lod != 0) return;

    // ---- small plants (full detail only): one per 4 m cell at most ----
    const float SC = 4.0f;
    int sx0 = (int)floorf(x0 / SC), sz0 = (int)floorf(z0 / SC), m = (int)(LAND_TILE / SC);
    for (int j = 0; j < m; j++)
        for (int i = 0; i < m; i++) {
            int gx = sx0 + i, gz = sz0 + j;
            Rng rng(HashCell(gx, gz) ^ 0x51A11E5u ^ (uint32_t)(loc * 0x85EBCA6Bu));
            float x = (gx + rng.r(0.05f, 0.95f)) * SC, z = (gz + rng.r(0.05f, 0.95f)) * SC;
            float r = rng.f(), u = rng.f();
            Rng pr(rng.next());
            float h = LocationHeight(loc, x, z);
            if (h < 0.5f || blocked(x, z, 0.8f)) continue;
            Vector3 down;
            float slope = slopeAt(x, z, &down), ny = 1.0f / sqrtf(1.0f + slope * slope);
            Vector3 p = { x, gs.at(x, z) - 0.03f, z };
            if (loc == 0) {
                if (h < 3.0f) {
                    if (r < 0.22f)      AddBeachVine(mb, pr, gs, p);
                    else if (r < 0.30f) AddGrassTuft(mb, pr, p, Lerp(0.3f, 0.6f, u), ToColor({ 0.62f, 0.62f, 0.38f }));   // spinifex
                } else if (slope < 1.1f) {
                    if (r < 0.12f)      AddBigLeafPlant(mb, pr, p, Lerp(0.9f, 1.7f, u));
                    else if (r < 0.28f) AddFernPlant(mb, pr, p, Lerp(0.8f, 1.5f, u), ToColor(Mix3({ 0.20f, 0.48f, 0.15f }, { 0.35f, 0.60f, 0.22f }, u)));
                    else if (r < 0.50f) AddGrassTuft(mb, pr, p, Lerp(0.4f, 0.8f, u), ToColor({ 0.32f, 0.55f, 0.20f }));
                    else if (r < 0.56f) {
                        static const Vector3 fc[] = { { 0.95f, 0.20f, 0.30f }, { 1.0f, 0.45f, 0.70f }, { 1.0f, 0.85f, 0.25f }, { 0.98f, 0.98f, 0.95f } };
                        AddFlowers(mb, pr, p, ToColor(fc[pr.i(0, 3)]), pr.i(3, 6), Lerp(0.3f, 0.6f, u));
                    }
                }
            } else if (loc == 1) {
                bool beach = h < 6.0f && ny > 0.85f;
                if (beach) {
                    if (r < 0.25f)      AddIcePlant(mb, pr, p);
                    else if (r < 0.40f) AddGrassTuft(mb, pr, p, Lerp(0.4f, 0.8f, u), ToColor({ 0.62f, 0.66f, 0.42f }));      // dune grass
                } else if (town(x, z)) {
                    if (r < 0.06f) AddLeafCluster(mb, pr, Vector3Add(p, { 0, 0.5f, 0 }), Lerp(0.5f, 0.9f, u), ToColor({ 0.20f, 0.42f, 0.16f }), 8, 0.2f, 0.03f);   // hedge
                    else if (r < 0.10f) AddFlowers(mb, pr, p, rng.f() < 0.5f ? ToColor({ 0.95f, 0.3f, 0.4f }) : ToColor({ 0.98f, 0.9f, 0.4f }), 5, 0.4f);
                } else if (slope < 1.0f) {
                    if (r < 0.45f)      AddGrassTuft(mb, pr, p, Lerp(0.4f, 0.8f, u), ToColor(Mix3({ 0.72f, 0.62f, 0.36f }, { 0.60f, 0.55f, 0.32f }, u)));   // golden grass
                    else if (r < 0.55f) AddLeafCluster(mb, pr, Vector3Add(p, { 0, 0.4f, 0 }), Lerp(0.4f, 0.8f, u), ToColor({ 0.45f, 0.52f, 0.40f }), 9, 0.15f, 0.04f);   // sage scrub
                    else if (r < 0.60f) AddFlowers(mb, pr, p, ToColor({ 1.0f, 0.55f, 0.10f }), pr.i(3, 6), 0.3f);       // California poppies
                    else if (r < 0.64f) AddFlowers(mb, pr, p, ToColor({ 0.50f, 0.40f, 0.85f }), pr.i(3, 6), 0.5f);      // lupine
                }
            } else {
                float snow = SmoothStepF(0.6f, 0.78f, ny) * SmoothStepF(10.0f, 60.0f, h);
                float tundra = SmoothStepF(0.75f, 0.9f, ny) * SmoothStepF(250.0f, 60.0f, h) * SmoothStepF(1.5f, 6.0f, h) * (1.0f - snow);
                if (tundra < 0.3f) continue;
                if (r < 0.12f)      AddLeafCluster(mb, pr, Vector3Add(p, { 0, 0.15f, 0 }), Lerp(0.35f, 0.7f, u), ToColor({ 0.42f, 0.50f, 0.22f }), 10, 0.1f, 0.02f, 0.35f);   // dwarf willow
                else if (r < 0.25f) AddBlob(mb, pr, p, { Lerp(0.2f, 0.5f, u), Lerp(0.08f, 0.18f, u), Lerp(0.2f, 0.5f, u) }, 2, 6, ToColor(Mix3({ 0.35f, 0.50f, 0.20f }, { 0.60f, 0.58f, 0.25f }, u)), 0.25f, 0.15f, true);   // moss cushion
                else if (r < 0.32f) {                    // cotton grass: thin stems with white tufts
                    AddGrassTuft(mb, pr, p, 0.35f, ToColor({ 0.50f, 0.52f, 0.30f }));
                    AddFlowers(mb, pr, p, ToColor({ 0.97f, 0.97f, 0.95f }), 4, 0.4f);
                }
                else if (r < 0.37f) AddFlowers(mb, pr, p, ToColor({ 0.62f, 0.30f, 0.70f }), pr.i(4, 7), 0.08f);     // purple saxifrage
                else if (r < 0.40f) AddFlowers(mb, pr, p, ToColor({ 0.98f, 0.88f, 0.30f }), pr.i(2, 4), 0.2f);      // arctic poppies
                else if (r < 0.50f) AddBlob(mb, pr, p, { Lerp(0.3f, 0.6f, u), 0.08f, Lerp(0.3f, 0.6f, u) }, 1, 6, ToColor({ 0.25f, 0.28f, 0.16f }), 0.3f, 0.2f, true);   // crowberry heath
            }
        }
}

// Turns one big builder into several, so no single upload to the graphics card is too big
static std::vector<MeshBuilder> SplitParts(const MeshBuilder& mb, size_t maxTris) {
    std::vector<MeshBuilder> out;
    for (size_t t = 0; t < mb.triangles(); t += maxTris) {
        size_t e = std::min(mb.triangles(), t + maxTris);
        MeshBuilder p;
        p.P.assign(mb.P.begin() + t * 3, mb.P.begin() + e * 3);
        p.N.assign(mb.N.begin() + t * 3, mb.N.begin() + e * 3);
        p.C.assign(mb.C.begin() + t * 3, mb.C.begin() + e * 3);
        out.push_back(std::move(p));
    }
    return out;
}
static LandResult GenLandResult(int loc, const GroundSampler* gs, std::vector<std::pair<int, int>> tiles, int lod) {
    LandResult r;
    MeshBuilder mb;
    std::vector<Obstacle> obs;
    for (auto& t : tiles) GenLandTile(loc, *gs, t.first, t.second, lod, mb, lod == 0 ? &obs : nullptr);
    if (!mb.empty()) {
        r.any = true;
        r.lo = r.hi = mb.P[0];
        for (const Vector3& p : mb.P) { r.lo = Vector3Min(r.lo, p); r.hi = Vector3Max(r.hi, p); }
        r.parts = SplitParts(mb, 60000);
    }
    r.obs = std::move(obs);
    return r;
}

// =====================================================================
//  PEOPLE AND LAND ANIMALS
//  Drawn with GPU instancing. Each vertex's alpha says which body part it belongs to, and the
//  shader (CREATURE_VS) swings legs, arms, head and tail around their joints as the creature walks.
// =====================================================================
enum CreatureKind { CK_HUMAN, CK_DOG, CK_DEER, CK_WALLABY, CK_FOX, CK_MUSKOX, CK_SEALION, CK_SEAL, CK_COUNT };
enum BodyPart { PART_BODY, PART_LEG1, PART_LEG2, PART_LEG3, PART_LEG4, PART_ARM1, PART_ARM2, PART_HEAD, PART_TAIL };
static Color Part(Color c, int part) { c.a = (unsigned char)(255 - 5 * part); return c; }
struct CreatureType {
    float speed, swing, stride;      // walking speed (m/s), how far limbs swing (radians), metres per step cycle
    float idleMin, idleMax;          // seconds standing still between walks
    float drawDist;
    Vector4 pivots, gait, extra;     // see CREATURE_VS
};
static const CreatureType CREATURE_TYPES[CK_COUNT] = {
    // speed swing stride idle          draw    pivots (hip, shoulder, front z, back z)   gait (leg phase offsets)        extra (arms, head bob, tail wag, tail z)
    { 1.3f, 0.45f, 1.5f, 3.0f, 14.0f,  700.0f, { 0.92f, 1.42f, 0.0f, 0.0f },   { 0.0f, PI, 0.0f, 0.0f },     { 0.8f, 0.02f, 0.0f, 0.0f } },   // human
    { 2.4f, 0.55f, 1.2f, 2.0f, 12.0f,  450.0f, { 0.50f, 0.0f, 0.30f, -0.30f }, { 0.0f, PI, PI, 0.0f },       { 0.0f, 0.02f, 0.5f, -0.42f } }, // dog
    { 1.4f, 0.40f, 1.9f, 4.0f, 18.0f,  900.0f, { 0.85f, 0.0f, 0.45f, -0.45f }, { 0.0f, PI, PI, 0.0f },       { 0.0f, 0.03f, 0.15f, -0.68f } },// deer
    { 3.2f, 0.55f, 2.0f, 2.0f, 10.0f,  500.0f, { 0.45f, 0.0f, 0.18f, -0.12f }, { 0.0f, 0.0f, 0.0f, 0.0f },   { 0.0f, 0.02f, 0.0f, -0.25f } }, // wallaby (hops)
    { 2.0f, 0.55f, 0.9f, 2.0f, 9.0f,   450.0f, { 0.30f, 0.0f, 0.20f, -0.20f }, { 0.0f, PI, PI, 0.0f },       { 0.0f, 0.02f, 0.25f, -0.30f } },// arctic fox
    { 0.8f, 0.30f, 1.6f, 8.0f, 30.0f, 1300.0f, { 0.62f, 0.0f, 0.60f, -0.62f }, { 0.0f, PI, PI, 0.0f },       { 0.0f, 0.02f, 0.0f, -1.0f } },  // muskox
    { 0.0f, 0.25f, 1.0f, 3.0f, 9.0f,   800.0f, { 0.0f, 0.0f, 0.0f, 0.0f },     { 0.0f, 0.0f, 0.0f, 0.0f },   { 0.0f, 0.12f, 0.0f, 0.0f } },   // sea lion (lies on the beach)
    { 0.0f, 0.20f, 1.0f, 3.0f, 9.0f,   600.0f, { 0.0f, 0.0f, 0.0f, 0.0f },     { 0.0f, 0.0f, 0.0f, 0.0f },   { 0.0f, 0.08f, 0.0f, 0.0f } },   // seal (on the ice)
};
struct Creature {
    int kind, variant;
    Vector3 pos, target, home;
    float yaw, phase, timer, range, scale;
    bool walking;
    int village;                     // people stay in their village (-1 = none)
};

static void AddLimb(MeshBuilder& mb, Vector3 a, Vector3 b, float r0, float r1, int sides, Color c) { AddTube(mb, a, b, r0, r1, sides, c, c, c, CAP_SOLID); }

static Mesh BuildHumanMesh(int loc, Rng& rng) {
    MeshBuilder mb;
    static const Vector3 skins[] = { { 0.95f, 0.80f, 0.68f }, { 0.85f, 0.65f, 0.50f }, { 0.65f, 0.45f, 0.32f }, { 0.42f, 0.28f, 0.20f } };
    static const Vector3 shirts[] = { { 0.90f, 0.25f, 0.25f }, { 0.20f, 0.45f, 0.85f }, { 0.95f, 0.95f, 0.92f }, { 0.25f, 0.65f, 0.45f },
                                      { 0.95f, 0.75f, 0.20f }, { 0.60f, 0.35f, 0.75f }, { 0.95f, 0.55f, 0.65f }, { 0.20f, 0.22f, 0.28f } };
    static const Vector3 pants[] = { { 0.20f, 0.25f, 0.40f }, { 0.35f, 0.30f, 0.25f }, { 0.75f, 0.70f, 0.55f }, { 0.15f, 0.15f, 0.17f } };
    static const Vector3 parkas[] = { { 0.75f, 0.15f, 0.12f }, { 0.15f, 0.30f, 0.60f }, { 0.20f, 0.45f, 0.30f }, { 0.25f, 0.25f, 0.28f }, { 0.90f, 0.60f, 0.15f } };
    static const Vector3 hairs[] = { { 0.10f, 0.08f, 0.06f }, { 0.35f, 0.22f, 0.12f }, { 0.75f, 0.60f, 0.35f }, { 0.55f, 0.55f, 0.55f } };
    Vector3 skinV = loc == 2 ? Mix3(skins[1], skins[2], rng.f()) : skins[rng.i(0, 3)];
    Color skin = ToColor(skinV), hair = ToColor(hairs[loc == 2 ? 0 : rng.i(0, 3)]);
    bool cold = loc == 2;
    Color shirt = ToColor(cold ? parkas[rng.i(0, 4)] : shirts[rng.i(0, 7)]);
    Color legs = ToColor(cold ? Vector3{ 0.18f, 0.18f, 0.20f } : pants[rng.i(0, 3)]);
    Color shoe = ToColor(cold ? Vector3{ 0.30f, 0.22f, 0.15f } : Vector3{ 0.25f, 0.22f, 0.20f });
    bool shorts = loc == 0 && rng.f() < 0.7f;          // beachwear on the reef
    float bulk = cold ? 1.3f : 1.0f;                    // parkas make you round
    for (int s = -1; s <= 1; s += 2) {                  // legs (parts 1, 2)
        int part = s < 0 ? PART_LEG1 : PART_LEG2;
        Vector3 hip = { s * 0.1f, 0.92f, 0 }, knee = { s * 0.1f, 0.5f, 0.02f }, ankle = { s * 0.1f, 0.08f, 0 };
        AddLimb(mb, hip, knee, 0.08f * bulk, 0.065f * bulk, 5, Part(legs, part));
        AddLimb(mb, knee, ankle, 0.062f * bulk, 0.05f, 5, Part(shorts ? skin : legs, part));
        AddBox(mb, { s * 0.1f, 0.0f, 0.05f }, 0.055f, 0.13f, 0.08f, 0.0f, Part(shoe, part));
    }
    AddBlob(mb, rng, { 0, 0.95f, 0 }, { 0.17f * bulk, 0.12f, 0.11f * bulk }, 2, 6, Part(legs, PART_BODY), 0.0f, 0.05f);   // hips
    AddBlob(mb, rng, { 0, 1.2f, 0 }, { 0.21f * bulk, 0.3f, 0.13f * bulk }, 3, 7, Part(shirt, PART_BODY), 0.0f, 0.05f);  // torso
    for (int s = -1; s <= 1; s += 2) {                  // arms (parts 5, 6)
        int part = s < 0 ? PART_ARM1 : PART_ARM2;
        Vector3 sh = { s * 0.24f * bulk, 1.42f, 0 }, el = { s * 0.27f * bulk, 1.1f, -0.02f }, wr = { s * 0.28f * bulk, 0.82f, 0.02f };
        AddLimb(mb, sh, el, 0.055f * bulk, 0.048f * bulk, 4, Part(shirt, part));
        AddLimb(mb, el, wr, 0.046f * bulk, 0.04f, 4, Part(cold || rng.f() < 0.5f ? shirt : skin, part));
        AddBlob(mb, rng, { wr.x, 0.77f, wr.z }, { 0.045f, 0.06f, 0.035f }, 2, 4, Part(cold ? ToColor({ 0.2f, 0.2f, 0.2f }) : skin, part), 0.0f, 0.0f);
    }
    AddLimb(mb, { 0, 1.45f, 0 }, { 0, 1.56f, 0 }, 0.05f, 0.05f, 4, Part(skin, PART_HEAD));
    AddBlob(mb, rng, { 0, 1.66f, 0.01f }, { 0.1f, 0.12f, 0.11f }, 3, 6, Part(skin, PART_HEAD), 0.0f, 0.03f);
    if (cold) AddBlob(mb, rng, { 0, 1.67f, -0.02f }, { 0.14f, 0.15f, 0.14f }, 2, 6, Part(shirt, PART_HEAD), 0.0f, 0.03f, true);   // hood
    else      AddBlob(mb, rng, { 0, 1.69f, -0.015f }, { 0.108f, 0.11f, 0.115f }, 2, 6, Part(hair, PART_HEAD), 0.1f, 0.03f, true);
    if (loc == 0 && rng.f() < 0.3f) {                   // straw hat
        AddTube(mb, { 0, 1.76f, 0 }, { 0, 1.78f, 0 }, 0.24f, 0.24f, 8, Part(ToColor({ 0.85f, 0.75f, 0.45f }), PART_HEAD), Part(ToColor({ 0.85f, 0.75f, 0.45f }), PART_HEAD), Part(ToColor({ 0.85f, 0.75f, 0.45f }), PART_HEAD), CAP_SOLID);
        AddTube(mb, { 0, 1.78f, 0 }, { 0, 1.88f, 0 }, 0.12f, 0.11f, 8, Part(ToColor({ 0.85f, 0.75f, 0.45f }), PART_HEAD), Part(ToColor({ 0.80f, 0.70f, 0.40f }), PART_HEAD), Part(ToColor({ 0.80f, 0.70f, 0.40f }), PART_HEAD), CAP_SOLID);
    }
    return mb.build();
}
// Four-legged animals: body, neck, head, ears, legs (parts 1-4, front pair at +z), tail (part 8)
struct QuadSpec { float bodyLen, bodyR, legLen, legR, neckLen, neckUp, headR, snout, earL, tailLen, tailR, tailUp; Color body, belly, legs, nose; bool horns, antlers, shaggy; };
static Mesh BuildQuadMesh(const QuadSpec& q, Rng& rng) {
    MeshBuilder mb;
    float hy = q.legLen + q.bodyR * 0.75f, fz = q.bodyLen * 0.33f, bz = -q.bodyLen * 0.33f, lx = q.bodyR * 0.55f;
    AddBlob(mb, rng, { 0, hy, 0 }, { q.bodyR, q.bodyR * (q.shaggy ? 1.1f : 0.95f), q.bodyLen * 0.5f }, 3, 8, Part(q.body, PART_BODY), q.shaggy ? 0.25f : 0.08f, 0.08f);
    AddBlob(mb, rng, { 0, hy - q.bodyR * 0.35f, 0 }, { q.bodyR * 0.8f, q.bodyR * 0.6f, q.bodyLen * 0.42f }, 2, 6, Part(q.belly, PART_BODY), 0.05f, 0.05f);
    if (q.shaggy)                                      // long hair hanging down like a skirt
        AddTube(mb, { 0, hy - q.bodyR * 0.2f, 0 }, { 0, q.legLen * 0.45f, 0 }, q.bodyR * 1.0f, q.bodyR * 1.1f, 8, Part(q.body, PART_BODY), Part(Shade(q.body, 0.8f), PART_BODY), q.body, CAP_NONE);
    for (int k = 0; k < 4; k++) {                      // legs
        int part = PART_LEG1 + k;
        float z = k < 2 ? fz : bz, x = (k % 2 == 0) ? -lx : lx;
        Vector3 top = { x, q.legLen + q.bodyR * 0.3f, z }, knee = { x, q.legLen * 0.5f, z + (k < 2 ? 0.02f : -0.04f) }, foot = { x, 0.03f, z };
        AddLimb(mb, top, knee, q.legR * 1.3f, q.legR, 4, Part(q.legs, part));
        AddLimb(mb, knee, foot, q.legR, q.legR * 0.8f, 4, Part(q.legs, part));
    }
    Vector3 neckA = { 0, hy + q.bodyR * 0.3f, q.bodyLen * 0.42f };
    Vector3 neckB = { 0, hy + q.bodyR * 0.3f + q.neckLen * q.neckUp, q.bodyLen * 0.42f + q.neckLen * (1.0f - q.neckUp * 0.5f) };
    AddLimb(mb, neckA, neckB, q.bodyR * 0.5f, q.headR * 0.8f, 6, Part(q.body, PART_HEAD));
    AddBlob(mb, rng, neckB, { q.headR, q.headR, q.headR * 1.1f }, 2, 6, Part(q.body, PART_HEAD), 0.05f, 0.05f);
    Vector3 nose = Vector3Add(neckB, { 0, -q.headR * 0.3f, q.headR + q.snout });
    AddLimb(mb, Vector3Add(neckB, { 0, -q.headR * 0.15f, q.headR * 0.5f }), nose, q.headR * 0.55f, q.headR * 0.3f, 5, Part(q.belly, PART_HEAD));
    AddBlob(mb, rng, nose, { q.headR * 0.25f, q.headR * 0.2f, q.headR * 0.15f }, 2, 4, Part(q.nose, PART_HEAD), 0.0f, 0.0f);
    for (int s = -1; s <= 1; s += 2) {
        Vector3 e0 = Vector3Add(neckB, { s * q.headR * 0.5f, q.headR * 0.6f, -q.headR * 0.2f });
        Vector3 e1 = Vector3Add(e0, { s * q.earL * 0.35f, q.earL, -q.earL * 0.1f });
        AddLimb(mb, e0, e1, q.headR * 0.28f, 0.01f, 3, Part(q.body, PART_HEAD));
        if (q.horns) {                                 // muskox: horns sweeping down and out
            Vector3 h0 = Vector3Add(neckB, { s * q.headR * 0.3f, q.headR * 0.7f, 0 });
            Vector3 h1 = Vector3Add(neckB, { s * q.headR * 1.3f, q.headR * 0.1f, q.headR * 0.2f });
            Vector3 h2 = Vector3Add(neckB, { s * q.headR * 1.4f, q.headR * 0.5f, q.headR * 0.5f });
            Color hc = Part(ToColor({ 0.85f, 0.80f, 0.68f }), PART_HEAD);
            AddLimb(mb, h0, h1, q.headR * 0.25f, q.headR * 0.18f, 4, hc);
            AddLimb(mb, h1, h2, q.headR * 0.18f, 0.02f, 4, hc);
        }
        if (q.antlers) {
            Color ac = Part(ToColor({ 0.55f, 0.45f, 0.32f }), PART_HEAD);
            Vector3 a0 = Vector3Add(neckB, { s * q.headR * 0.35f, q.headR * 0.8f, 0 }), a1 = Vector3Add(a0, { s * 0.2f, 0.35f, 0.05f });
            AddLimb(mb, a0, a1, 0.025f, 0.02f, 3, ac);
            AddLimb(mb, a1, Vector3Add(a1, { s * 0.12f, 0.2f, 0.12f }), 0.02f, 0.01f, 3, ac);
            AddLimb(mb, a1, Vector3Add(a1, { s * 0.18f, 0.15f, -0.08f }), 0.02f, 0.01f, 3, ac);
        }
    }
    if (q.tailLen > 0.0f) {
        Vector3 t0 = { 0, hy + q.bodyR * 0.3f, -q.bodyLen * 0.48f };
        Vector3 t1 = Vector3Add(t0, { 0, q.tailLen * q.tailUp, -q.tailLen * (1.0f - fabsf(q.tailUp) * 0.6f) });
        AddLimb(mb, t0, t1, q.tailR, q.tailR * 0.5f, 5, Part(q.body, PART_TAIL));
    }
    return mb.build();
}
static Mesh BuildWallabyMesh(Rng& rng) {
    MeshBuilder mb;
    Color fur = ToColor({ 0.55f, 0.45f, 0.36f }), belly = ToColor({ 0.80f, 0.72f, 0.60f }), dark = ToColor({ 0.25f, 0.20f, 0.18f });
    AddBlob(mb, rng, { 0, 0.62f, 0 }, { 0.2f, 0.32f, 0.22f }, 3, 7, Part(fur, PART_BODY), 0.05f, 0.05f);               // upright body
    AddBlob(mb, rng, { 0, 0.58f, 0.08f }, { 0.15f, 0.25f, 0.15f }, 2, 6, Part(belly, PART_BODY), 0.05f, 0.05f);
    for (int s = -1; s <= 1; s += 2) {
        int hp = s < 0 ? PART_LEG3 : PART_LEG4, fp = s < 0 ? PART_LEG1 : PART_LEG2;
        AddBlob(mb, rng, { s * 0.12f, 0.38f, -0.05f }, { 0.08f, 0.18f, 0.14f }, 2, 5, Part(fur, hp), 0.05f, 0.05f);      // big thighs
        AddLimb(mb, { s * 0.12f, 0.3f, -0.05f }, { s * 0.12f, 0.06f, -0.12f }, 0.045f, 0.035f, 4, Part(fur, hp));
        AddBox(mb, { s * 0.12f, 0.0f, 0.0f }, 0.035f, 0.14f, 0.05f, 0.0f, Part(dark, hp));                             // long feet
        AddLimb(mb, { s * 0.1f, 0.8f, 0.14f }, { s * 0.1f, 0.6f, 0.22f }, 0.03f, 0.022f, 4, Part(fur, fp));           // little arms
    }
    AddBlob(mb, rng, { 0, 1.0f, 0.12f }, { 0.09f, 0.1f, 0.12f }, 2, 6, Part(fur, PART_HEAD), 0.05f, 0.05f);
    AddLimb(mb, { 0, 0.98f, 0.2f }, { 0, 0.96f, 0.3f }, 0.05f, 0.03f, 4, Part(fur, PART_HEAD));
    for (int s = -1; s <= 1; s += 2) AddLimb(mb, { s * 0.05f, 1.07f, 0.1f }, { s * 0.08f, 1.22f, 0.07f }, 0.03f, 0.005f, 3, Part(fur, PART_HEAD));
    AddLimb(mb, { 0, 0.4f, -0.15f }, { 0, 0.08f, -0.7f }, 0.07f, 0.02f, 5, Part(fur, PART_TAIL));
    return mb.build();
}
static Mesh BuildPinnipedMesh(Rng& rng, bool seal) {   // sea lion / seal lying down
    MeshBuilder mb;
    Color body = seal ? ToColor({ 0.42f, 0.42f, 0.42f }) : ToColor({ 0.45f, 0.33f, 0.22f });
    float L = seal ? 1.5f : 2.1f, R = seal ? 0.3f : 0.36f;
    AddBlob(mb, rng, { 0, R * 0.8f, 0 }, { R, R * 0.85f, L * 0.5f }, 3, 8, Part(body, PART_BODY), 0.05f, 0.08f);
    if (seal) for (int k = 0; k < 8; k++) {             // spots
        Vector3 d = RandDir(rng, 0.2f);
        AddBlob(mb, rng, { d.x * R * 0.95f, R * 0.8f + d.y * R * 0.8f, d.z * L * 0.4f }, { 0.06f, 0.03f, 0.06f }, 1, 4, Part(ToColor({ 0.25f, 0.25f, 0.27f }), PART_BODY), 0.0f, 0.0f);
    }
    for (int s = -1; s <= 1; s += 2) {                  // flippers
        Vector3 a = { s * R * 0.8f, R * 0.4f, L * 0.18f }, b = { s * R * 1.6f, 0.05f, L * 0.25f };
        mb.tri(a, b, Vector3Add(a, { 0, 0, -0.25f }), Part(Shade(body, 0.8f), PART_BODY), UP);
        Vector3 c = { s * 0.08f, R * 0.3f, -L * 0.5f }, d = { s * 0.3f, 0.05f, -L * 0.72f };
        mb.tri(c, d, Vector3Add(d, { -s * 0.15f, 0, -0.05f }), Part(Shade(body, 0.8f), PART_BODY), UP);
    }
    Vector3 neck = { 0, R * 1.2f, L * 0.42f }, head = { 0, R * (seal ? 1.3f : 1.9f), L * 0.55f };   // head held up (part 7 bobs)
    AddLimb(mb, neck, head, R * 0.7f, R * 0.5f, 6, Part(body, PART_HEAD));
    AddBlob(mb, rng, head, { R * 0.5f, R * 0.45f, R * 0.6f }, 2, 6, Part(body, PART_HEAD), 0.0f, 0.05f);
    AddBlob(mb, rng, Vector3Add(head, { 0, -0.03f, R * 0.55f }), { R * 0.25f, R * 0.2f, R * 0.25f }, 2, 5, Part(Shade(body, 0.7f), PART_HEAD), 0.0f, 0.0f);
    return mb.build();
}
// ---------------- Boats bobbing at their moorings ----------------
// Hull from bow (+z) to stern; waterline at y = 0
static void AddHull(MeshBuilder& mb, float L, float B, float D, float fb, Color hull, Color deck, Color stripe) {
    const int N = 9;
    Vector3 ring[N][5];
    for (int i = 0; i < N; i++) {
        float t = (float)i / (N - 1);
        float w = 0.5f * B * (t < 0.55f ? Lerp(0.8f, 1.0f, t / 0.55f) : cosf((t - 0.55f) / 0.45f * PI * 0.5f));
        float d = D * (t < 0.8f ? 1.0f : Lerp(1.0f, 0.15f, (t - 0.8f) / 0.2f)), top = fb * (1.0f + 0.35f * t * t);
        float z = -0.5f * L + L * t;
        ring[i][0] = { w, top, z }; ring[i][1] = { w * 0.88f, -0.45f * d, z }; ring[i][2] = { 0, -d, z };
        ring[i][3] = { -w * 0.88f, -0.45f * d, z }; ring[i][4] = { -w, top, z };
    }
    Vector3 ctr = { 0, 0, 0 };
    for (int i = 0; i < N - 1; i++) {
        for (int k = 0; k < 4; k++) {
            Color c = k == 0 || k == 3 ? hull : Shade(hull, 0.8f);
            Vector3 cz = { 0, ring[i][k].y * 0.3f, ring[i][k].z };
            mb.triIn(ring[i][k], ring[i + 1][k], ring[i + 1][k + 1], c, cz);
            mb.triIn(ring[i][k], ring[i + 1][k + 1], ring[i][k + 1], c, cz);
        }
        mb.tri(ring[i][0], ring[i + 1][0], ring[i + 1][4], deck, UP);      // deck
        mb.tri(ring[i][0], ring[i + 1][4], ring[i][4], deck, UP);
        for (int sd = 0; sd <= 4; sd += 4) {                               // a coloured stripe under the rail
            Vector3 a = ring[i][sd], b = ring[i + 1][sd];
            Vector3 a2 = Vector3Add(a, { 0, -0.15f, 0 }), b2 = Vector3Add(b, { 0, -0.15f, 0 });
            Vector3 o = { sd == 0 ? 0.02f : -0.02f, 0, 0 };
            AddQuad(mb, Vector3Add(a, o), Vector3Add(b, o), Vector3Add(b2, o), Vector3Add(a2, o), stripe, { sd == 0 ? 1.0f : -1.0f, 0, 0 });
        }
    }
    for (int k = 1; k < 4; k++) mb.triIn(ring[0][0], ring[0][k], ring[0][k + 1], hull, Vector3Add(ctr, { 0, 0, 1 }));   // transom
}
static Mesh BuildBoatMesh(int kind) {
    MeshBuilder mb;
    Rng rng(900 + kind);
    Color white = ToColor({ 0.95f, 0.95f, 0.93f }), wood = ToColor({ 0.55f, 0.40f, 0.26f }), teak = ToColor({ 0.70f, 0.58f, 0.40f });
    switch (kind) {
    case BOAT_CANOE:                                    // outrigger canoe
        AddHull(mb, 6.0f, 0.65f, 0.3f, 0.3f, wood, Shade(wood, 0.6f), ToColor({ 0.85f, 0.75f, 0.30f }));
        AddBlob(mb, rng, { 1.7f, 0.05f, 0.0f }, { 0.12f, 0.12f, 1.8f }, 2, 5, wood, 0.0f, 0.05f);
        for (int s = -1; s <= 1; s += 2) AddTube(mb, { 0, 0.32f, s * 0.9f }, { 1.7f, 0.2f, s * 0.9f }, 0.04f, 0.04f, 4, wood, wood, wood, CAP_SOLID);
        break;
    case BOAT_DINGHY:
        AddHull(mb, 3.6f, 1.5f, 0.35f, 0.45f, white, ToColor({ 0.85f, 0.85f, 0.82f }), ToColor({ 0.2f, 0.4f, 0.75f }));
        for (int k = 0; k < 2; k++) AddBox(mb, { 0, 0.3f, -0.6f + k * 1.1f }, 0.6f, 0.15f, 0.06f, 0.0f, teak, true, true);
        AddBox(mb, { 0, 0.3f, -1.95f }, 0.12f, 0.15f, 0.55f, 0.0f, ToColor({ 0.2f, 0.2f, 0.22f }));   // outboard motor
        break;
    case BOAT_SAIL: {
        AddHull(mb, 9.5f, 3.0f, 0.8f, 1.0f, white, teak, ToColor({ 0.15f, 0.25f, 0.55f }));
        AddBox(mb, { 0, 1.1f, -0.6f }, 1.0f, 1.6f, 0.7f, 0.0f, white);
        for (int s = -1; s <= 1; s += 2) AddQuad(mb, { s * 1.01f, 1.35f, -1.6f }, { s * 1.01f, 1.35f, 0.4f }, { s * 1.01f, 1.6f, 0.4f }, { s * 1.01f, 1.6f, -1.6f }, ToColor({ 0.15f, 0.18f, 0.22f }), { (float)s, 0, 0 });
        Color alu = ToColor({ 0.80f, 0.80f, 0.82f });
        AddTube(mb, { 0, 1.1f, 1.0f }, { 0, 13.0f, 1.0f }, 0.08f, 0.06f, 6, alu, alu, alu, CAP_SOLID);                 // mast
        AddTube(mb, { 0, 2.2f, 1.0f }, { 0, 2.2f, -3.2f }, 0.06f, 0.06f, 5, alu, alu, alu, CAP_SOLID);                 // boom
        AddTube(mb, { 0, 2.35f, 0.9f }, { 0, 2.35f, -3.0f }, 0.18f, 0.12f, 6, ToColor({ 0.15f, 0.30f, 0.60f }), ToColor({ 0.15f, 0.30f, 0.60f }), white, CAP_SOLID);   // furled sail cover
        Color rig = ToColor({ 0.3f, 0.3f, 0.3f });
        mb.tri({ 0.01f, 13.0f, 1.0f }, { 0.01f, 1.2f, 4.6f }, { -0.01f, 1.2f, 4.6f }, rig, { 1, 0, 0 });                // forestay
        break;
    }
    case BOAT_FISHING: {
        Color hull = rng.f() < 0.5f ? ToColor({ 0.20f, 0.35f, 0.60f }) : ToColor({ 0.70f, 0.18f, 0.15f });
        AddHull(mb, 11.0f, 3.6f, 1.2f, 1.3f, hull, ToColor({ 0.55f, 0.52f, 0.48f }), white);
        AddBox(mb, { 0, 1.4f, 1.0f }, 1.2f, 1.4f, 2.2f, 0.0f, white);                                                  // wheelhouse
        for (int s = -1; s <= 1; s += 2) AddQuad(mb, { s * 1.21f, 2.6f, 0.0f }, { s * 1.21f, 2.6f, 2.0f }, { s * 1.21f, 3.2f, 2.0f }, { s * 1.21f, 3.2f, 0.0f }, ToColor({ 0.15f, 0.18f, 0.22f }), { (float)s, 0, 0 });
        AddQuad(mb, { -1.0f, 2.6f, 2.41f }, { 1.0f, 2.6f, 2.41f }, { 1.0f, 3.3f, 2.41f }, { -1.0f, 3.3f, 2.41f }, ToColor({ 0.15f, 0.18f, 0.22f }), { 0, 0, 1 });
        Color pole = ToColor({ 0.85f, 0.85f, 0.85f });
        AddTube(mb, { 0, 3.6f, 1.0f }, { 0, 8.0f, 1.0f }, 0.08f, 0.06f, 5, pole, pole, pole, CAP_SOLID);
        AddTube(mb, { 0, 5.0f, 1.0f }, { 0, 2.5f, -4.5f }, 0.06f, 0.05f, 4, pole, pole, pole, CAP_SOLID);               // boom
        AddBox(mb, { 0, 1.35f, -3.0f }, 0.8f, 0.6f, 0.6f, 0.0f, ToColor({ 0.30f, 0.55f, 0.35f }));                     // nets
        break;
    }
    default:                                            // kayak
        AddHull(mb, 4.6f, 0.62f, 0.2f, 0.22f, ToColor({ 0.95f, 0.70f, 0.10f }), ToColor({ 0.95f, 0.70f, 0.10f }), ToColor({ 0.2f, 0.2f, 0.2f }));
        AddBlob(mb, rng, { 0, 0.25f, 0 }, { 0.22f, 0.05f, 0.4f }, 1, 6, ToColor({ 0.1f, 0.1f, 0.1f }), 0.0f, 0.0f, true);
        break;
    }
    return mb.build();
}

// ---------------- ICE (Arctic) ----------------
static Mesh BuildIceberg(float radius, float above, float seed) {
    const int RINGS = 9, SLICES = 14;
    std::vector<Vector3> g((RINGS + 1) * SLICES);
    for (int r = 0; r <= RINGS; r++)
        for (int s = 0; s < SLICES; s++) {
            float th = PI * r / RINGS, ph = 2.0f * PI * s / SLICES;
            Vector3 d = { sinf(th) * cosf(ph), cosf(th), sinf(th) * sinf(ph) };
            float bump = 0.75f + 0.5f * Fbm2(d.x * 1.7f + seed, d.z * 1.7f + d.y * 1.3f + seed * 0.37f, 3);
            Vector3 p = Vector3Scale(d, bump);
            if (p.y > 0.0f) { if (p.y > 0.55f) p.y = 0.55f + (p.y - 0.55f) * 0.2f; p.y *= above / 0.6f; }
            else            { p.y *= above * 2.5f; }
            p.x *= radius; p.z *= radius;
            g[r * SLICES + s] = p;
        }
    MeshBuilder mb;
    Vector3 inside = { 0, 0, 0 };
    for (int r = 0; r < RINGS; r++)
        for (int s = 0; s < SLICES; s++) {
            int s1 = (s + 1) % SLICES;
            Vector3 a = g[r * SLICES + s], b = g[r * SLICES + s1], c = g[(r + 1) * SLICES + s], d = g[(r + 1) * SLICES + s1];
            float shade = 0.92f + 0.08f * Noise2(r * 3.1f + seed, s * 1.7f);
            Color ice = ToColor({ 0.93f * shade, 0.97f * shade, 1.0f });
            mb.triIn(a, c, b, ice, inside);
            mb.triIn(b, c, d, ice, inside);
        }
    return mb.build();
}
static Mesh BuildFloe() {
    const int SIDES = 10;
    const float TOP = 0.22f, BOT = -0.30f;
    std::vector<Vector3> ring(SIDES);
    for (int i = 0; i < SIDES; i++) {
        float a = 2.0f * PI * i / SIDES, r = 0.8f + 0.4f * Noise2(i * 1.3f, 4.2f);
        ring[i] = { cosf(a) * r, 0, sinf(a) * r };
    }
    MeshBuilder mb;
    Color top = { 238, 244, 250, 255 }, side = { 190, 220, 235, 255 };
    Vector3 ct = { 0, TOP, 0 }, cb = { 0, BOT, 0 };
    for (int i = 0; i < SIDES; i++) {
        Vector3 r0 = ring[i], r1 = ring[(i + 1) % SIDES];
        Vector3 t0 = { r0.x, TOP, r0.z }, t1 = { r1.x, TOP, r1.z }, b0 = { r0.x, BOT, r0.z }, b1 = { r1.x, BOT, r1.z };
        Vector3 out = { r0.x + r1.x, 0, r0.z + r1.z };
        mb.tri(ct, t0, t1, top, UP);
        mb.tri(cb, b1, b0, side, Vector3Negate(UP));
        mb.tri(t0, b0, b1, side, out);
        mb.tri(t0, b1, t1, side, out);
    }
    return mb.build();
}

// ---------------- ANIMALS (local space, facing +Z) ----------------
static Mesh BuildTurtleMesh() {
    MeshBuilder mb; Rng rng(77);
    Color shell = ToColor({ 0.42f, 0.36f, 0.20f }), skin = ToColor({ 0.50f, 0.50f, 0.38f });
    AddBlob(mb, rng, { 0, 0.10f, 0 }, { 0.45f, 0.25f, 0.55f }, 4, 9, shell, 0.08f, 0.15f, true, true);
    AddBlob(mb, rng, { 0, 0.10f, 0 }, { 0.43f, 0.07f, 0.52f }, 2, 9, Shade(skin, 1.2f), 0.05f, 0.05f);
    AddBlob(mb, rng, { 0, 0.16f, 0.62f }, { 0.12f, 0.10f, 0.16f }, 3, 6, skin, 0.1f, 0.1f);
    for (int s = -1; s <= 1; s += 2) {
        AddBlob(mb, rng, { s * 0.50f, 0.08f, 0.28f }, { 0.30f, 0.04f, 0.12f }, 2, 6, skin, 0.1f, 0.1f);
        AddBlob(mb, rng, { s * 0.32f, 0.06f, -0.45f }, { 0.14f, 0.04f, 0.12f }, 2, 6, skin, 0.1f, 0.1f);
    }
    return mb.build();
}
static Mesh BuildCrabMesh() {
    MeshBuilder mb; Rng rng(91);
    Color body = ToColor({ 0.95f, 0.42f, 0.18f }), dark = ToColor({ 0.75f, 0.28f, 0.12f });
    AddBlob(mb, rng, { 0, 0.07f, 0 }, { 0.17f, 0.08f, 0.13f }, 3, 8, body, 0.05f, 0.1f, true);
    for (int s = -1; s <= 1; s += 2) {
        AddBlob(mb, rng, { s * 0.17f, 0.08f, 0.16f }, { 0.07f, 0.05f, 0.08f }, 2, 6, body, 0.05f, 0.1f);       // claws
        AddBlob(mb, rng, { s * 0.04f, 0.14f, 0.10f }, { 0.02f, 0.03f, 0.02f }, 2, 4, BLACK, 0.0f, 0.0f);       // eyes
        for (int l = 0; l < 3; l++) {
            Vector3 a = { s * 0.12f, 0.06f, 0.05f - l * 0.07f }, b = { s * 0.28f, 0.0f, 0.03f - l * 0.09f };
            AddTube(mb, a, b, 0.015f, 0.01f, 4, dark, dark, dark, CAP_NONE);
        }
    }
    return mb.build();
}
static Mesh BuildBirdBodyMesh() {
    MeshBuilder mb; Rng rng(5);
    Color white = ToColor({ 0.95f, 0.95f, 0.95f });
    AddBlob(mb, rng, { 0, 0, 0 }, { 0.09f, 0.08f, 0.32f }, 3, 6, white, 0.05f, 0.05f);
    AddBlob(mb, rng, { 0, 0.04f, 0.32f }, { 0.07f, 0.07f, 0.08f }, 2, 6, white, 0.05f, 0.05f);
    AddTube(mb, { 0, 0.03f, 0.38f }, { 0, 0.02f, 0.50f }, 0.022f, 0.004f, 4, ToColor({ 1.0f, 0.7f, 0.2f }), ToColor({ 1.0f, 0.7f, 0.2f }), WHITE, CAP_NONE);
    return mb.build();
}
static Mesh BuildBirdWingMesh() {   // right wing, root at x = 0
    MeshBuilder mb;
    Color w = ToColor({ 0.92f, 0.92f, 0.92f }), tip = ToColor({ 0.18f, 0.18f, 0.2f });
    Vector3 r0 = { 0.0f, 0, 0.14f }, r1 = { 0.0f, 0, -0.14f }, m0 = { 0.5f, 0, 0.10f }, m1 = { 0.5f, 0, -0.10f };
    Vector3 t0 = { 0.95f, 0, -0.05f }, t1 = { 0.95f, 0, -0.14f };
    mb.tri(r0, m0, m1, w, UP); mb.tri(r0, m1, r1, w, UP);
    mb.tri(m0, t0, t1, tip, UP); mb.tri(m0, t1, m1, tip, UP);
    return mb.build();
}

// =====================================================================
//  WORLD STATE (one location loaded at a time)
// =====================================================================

// =====================================================================
//  REEF FISH (Great Barrier Reef species)
//  Each species has a body shape, a colour pattern and a behaviour (school size, speed, how high
//  above the reef it swims). The smallest fish are drawn a little larger than life so you can see them.
// =====================================================================
enum FishShape   { BODY_DISC, BODY_IDOL, BODY_SMALL, BODY_TORPEDO, BODY_LONG, BODY_SHARK, BODY_SQUID, BODY_JELLY };
enum FishPattern { PAT_GRADIENT, PAT_CLOWN, PAT_EMPEROR, PAT_BLUETANG, PAT_IDOL, PAT_SAILFIN, PAT_TROUT,
                   PAT_PARROT, PAT_BUTTERFLY, PAT_BARRACUDA, PAT_SHARK, PAT_PICASSO, PAT_REGAL, PAT_WRASSE };
struct FishSpecies {
    const char* name;
    FishShape shape;
    FishPattern pattern;
    float lenMin, lenMax;      // body length, metres
    int schools, perSchool;    // how many groups, fish per group
    float speed;               // cruising speed, m/s
    float hMin, hMax;          // how high above the bottom it likes to swim, metres (or depth, see below)
    Vector3 c1, c2, c3;        // pattern colours (c3 = fins and tail)
    int loc = 0;               // 0 = Great Barrier Reef, 1 = Monterey Canyon, 2 = Arctic
    bool fromSurface = false;  // true: hMin/hMax are depths below the surface instead of heights above the bottom
};
static const FishSpecies FISH[] = {
    { "Blue-green chromis",      BODY_SMALL,   PAT_GRADIENT,  0.14f, 0.20f, 5, 30, 0.6f, 1.0f,  4.0f, { 0.35f, 0.80f, 0.80f }, { 0.75f, 0.95f, 0.90f }, { 0.55f, 0.90f, 0.88f } },
    { "Orange sea goldie",       BODY_SMALL,   PAT_GRADIENT,  0.14f, 0.20f, 4, 25, 0.6f, 1.5f,  5.0f, { 1.00f, 0.50f, 0.30f }, { 1.00f, 0.75f, 0.60f }, { 1.00f, 0.40f, 0.55f } },
    { "Clownfish",               BODY_SMALL,   PAT_CLOWN,     0.14f, 0.18f, 4,  3, 0.4f, 0.4f,  1.5f, { 1.00f, 0.45f, 0.05f }, { 1.00f, 1.00f, 1.00f }, { 0.10f, 0.08f, 0.06f } },
    { "Sailfin tang",            BODY_DISC,    PAT_SAILFIN,   0.30f, 0.40f, 3,  2, 0.5f, 0.8f,  3.0f, { 0.95f, 0.82f, 0.35f }, { 0.30f, 0.20f, 0.12f }, { 0.85f, 0.80f, 0.50f } },
    { "Blue tang",               BODY_DISC,    PAT_BLUETANG,  0.25f, 0.30f, 3,  6, 0.7f, 1.0f,  4.0f, { 0.10f, 0.35f, 0.95f }, { 0.04f, 0.04f, 0.10f }, { 1.00f, 0.85f, 0.10f } },
    { "Moorish idol",            BODY_IDOL,    PAT_IDOL,      0.22f, 0.28f, 3,  3, 0.5f, 0.8f,  3.0f, { 0.98f, 0.98f, 0.92f }, { 1.00f, 0.85f, 0.20f }, { 0.05f, 0.05f, 0.05f } },
    { "Threadfin butterflyfish", BODY_DISC,    PAT_BUTTERFLY, 0.20f, 0.25f, 5,  2, 0.5f, 0.6f,  2.5f, { 1.00f, 0.88f, 0.20f }, { 0.96f, 0.96f, 0.92f }, { 1.00f, 0.80f, 0.15f } },
    { "Emperor angelfish",       BODY_DISC,    PAT_EMPEROR,   0.32f, 0.40f, 3,  1, 0.5f, 0.6f,  2.5f, { 0.12f, 0.25f, 0.75f }, { 1.00f, 0.85f, 0.20f }, { 1.00f, 0.80f, 0.15f } },
    { "Regal angelfish",         BODY_DISC,    PAT_REGAL,     0.22f, 0.26f, 3,  1, 0.5f, 0.5f,  2.0f, { 1.00f, 0.62f, 0.15f }, { 0.98f, 0.98f, 1.00f }, { 0.20f, 0.30f, 0.80f } },
    { "Steephead parrotfish",    BODY_TORPEDO, PAT_PARROT,    0.55f, 0.80f, 3,  4, 0.8f, 0.5f,  2.5f, { 0.25f, 0.75f, 0.65f }, { 1.00f, 0.55f, 0.70f }, { 0.35f, 0.80f, 0.95f } },
    { "Coral trout",             BODY_TORPEDO, PAT_TROUT,     0.55f, 0.75f, 4,  1, 0.6f, 0.5f,  3.0f, { 0.85f, 0.18f, 0.15f }, { 0.40f, 0.75f, 1.00f }, { 0.80f, 0.20f, 0.18f } },
    { "Moon wrasse",             BODY_TORPEDO, PAT_WRASSE,    0.22f, 0.28f, 4,  2, 0.9f, 0.5f,  2.5f, { 0.30f, 0.80f, 0.45f }, { 0.95f, 0.40f, 0.75f }, { 1.00f, 0.85f, 0.20f } },
    { "Picasso triggerfish",     BODY_SMALL,   PAT_PICASSO,   0.22f, 0.28f, 3,  1, 0.5f, 0.4f,  1.5f, { 0.90f, 0.85f, 0.70f }, { 0.20f, 0.45f, 0.95f }, { 0.15f, 0.12f, 0.10f } },
    { "Chevron barracuda",       BODY_LONG,    PAT_BARRACUDA, 0.80f, 1.10f, 1, 25, 0.9f, 5.0f, 11.0f, { 0.75f, 0.78f, 0.82f }, { 0.25f, 0.28f, 0.32f }, { 0.55f, 0.58f, 0.62f } },
    { "Whitetip reef shark",     BODY_SHARK,   PAT_SHARK,     1.40f, 1.60f, 2,  1, 1.0f, 1.0f,  3.5f, { 0.45f, 0.48f, 0.52f }, { 0.92f, 0.92f, 0.90f }, { 0.95f, 0.95f, 0.95f } },
    // ---- Sea monsters (real ones) ----
    // Monterey Canyon: giant squid, 9-12 m, hunting deep in the canyon (dive down to find them)
    { "Giant squid",             BODY_SQUID,   PAT_SHARK,     9.0f, 12.0f, 3,  1, 0.5f, 150.0f, 600.0f, { 0.72f, 0.20f, 0.14f }, { 0.95f, 0.55f, 0.40f }, { 0.55f, 0.12f, 0.10f }, 1, false },
    // Arctic: Greenland sharks, 4.5-6.5 m, slow and can live for centuries; lion's mane jellyfish trailing metres of tentacles
    { "Greenland shark",         BODY_SHARK,   PAT_SHARK,     4.5f,  6.5f, 3,  1, 0.35f, 40.0f, 350.0f, { 0.30f, 0.30f, 0.29f }, { 0.40f, 0.40f, 0.38f }, { 0.32f, 0.32f, 0.30f }, 2, true },
    { "Lion's mane jellyfish",   BODY_JELLY,   PAT_SHARK,     6.0f,  9.0f, 4,  1, 0.15f, 4.0f,  30.0f, { 0.92f, 0.45f, 0.15f }, { 1.00f, 0.75f, 0.35f }, { 0.95f, 0.70f, 0.45f }, 2, true },
    // ---- Monterey Bay fish (depths are below the surface; the canyon floor is ~1,000 m down) ----
    { "Pacific sardine",         BODY_TORPEDO, PAT_GRADIENT,  0.18f, 0.24f, 4, 40, 1.0f,   3.0f,  30.0f, { 0.20f, 0.38f, 0.55f }, { 0.85f, 0.88f, 0.92f }, { 0.55f, 0.62f, 0.70f }, 1, true },
    { "Northern anchovy",        BODY_LONG,    PAT_GRADIENT,  0.12f, 0.16f, 3, 40, 0.9f,   5.0f,  40.0f, { 0.30f, 0.45f, 0.50f }, { 0.88f, 0.90f, 0.92f }, { 0.60f, 0.66f, 0.70f }, 1, true },
    { "Pacific chub mackerel",   BODY_TORPEDO, PAT_BARRACUDA, 0.30f, 0.40f, 2, 20, 1.2f,   5.0f,  50.0f, { 0.80f, 0.85f, 0.85f }, { 0.15f, 0.35f, 0.30f }, { 0.45f, 0.55f, 0.55f }, 1, true },
    { "Chinook salmon",          BODY_TORPEDO, PAT_TROUT,     0.70f, 0.95f, 2,  6, 1.0f,  10.0f,  80.0f, { 0.72f, 0.78f, 0.82f }, { 0.10f, 0.12f, 0.15f }, { 0.45f, 0.55f, 0.65f }, 1, true },
    { "Blue rockfish",           BODY_SMALL,   PAT_GRADIENT,  0.30f, 0.38f, 3, 10, 0.5f,  20.0f, 120.0f, { 0.25f, 0.32f, 0.45f }, { 0.55f, 0.62f, 0.72f }, { 0.30f, 0.38f, 0.50f }, 1, true },
    { "Vermilion rockfish",      BODY_SMALL,   PAT_TROUT,     0.45f, 0.60f, 3,  4, 0.4f,  50.0f, 200.0f, { 0.90f, 0.25f, 0.18f }, { 0.70f, 0.70f, 0.70f }, { 0.85f, 0.25f, 0.20f }, 1, true },
    { "Ocean sunfish",           BODY_DISC,    PAT_GRADIENT,  1.60f, 2.20f, 2,  1, 0.3f,   1.0f,  15.0f, { 0.55f, 0.58f, 0.62f }, { 0.85f, 0.86f, 0.86f }, { 0.50f, 0.52f, 0.55f }, 1, true },
    { "Blue shark",              BODY_SHARK,   PAT_SHARK,     2.20f, 3.00f, 2,  1, 0.8f,   5.0f, 150.0f, { 0.15f, 0.32f, 0.72f }, { 0.92f, 0.92f, 0.95f }, { 0.20f, 0.35f, 0.70f }, 1, true },
    { "Humboldt squid",          BODY_SQUID,   PAT_SHARK,     1.20f, 1.50f, 2, 12, 1.0f, 150.0f, 400.0f, { 0.85f, 0.25f, 0.20f }, { 1.00f, 0.60f, 0.50f }, { 0.65f, 0.15f, 0.12f }, 1, true },
    { "Bluntnose sixgill shark", BODY_SHARK,   PAT_SHARK,     4.00f, 5.00f, 2,  1, 0.3f,   3.0f,  40.0f, { 0.32f, 0.28f, 0.24f }, { 0.50f, 0.46f, 0.40f }, { 0.30f, 0.26f, 0.22f }, 1, false },
    // ---- Arctic (Disko Bay) fish ----
    { "Polar cod",               BODY_TORPEDO, PAT_GRADIENT,  0.18f, 0.25f, 4, 35, 0.7f,   5.0f,  60.0f, { 0.45f, 0.42f, 0.35f }, { 0.85f, 0.85f, 0.82f }, { 0.55f, 0.52f, 0.45f }, 2, true },
    { "Capelin",                 BODY_LONG,    PAT_GRADIENT,  0.14f, 0.20f, 3, 40, 0.8f,  10.0f,  80.0f, { 0.30f, 0.45f, 0.35f }, { 0.88f, 0.90f, 0.90f }, { 0.55f, 0.62f, 0.58f }, 2, true },
    { "Atlantic cod",            BODY_TORPEDO, PAT_TROUT,     0.60f, 0.90f, 2,  8, 0.6f,  30.0f, 200.0f, { 0.55f, 0.50f, 0.35f }, { 0.35f, 0.30f, 0.20f }, { 0.50f, 0.46f, 0.32f }, 2, true },
    { "Arctic char",             BODY_TORPEDO, PAT_TROUT,     0.45f, 0.60f, 2,  6, 0.8f,   3.0f,  30.0f, { 0.25f, 0.38f, 0.40f }, { 0.95f, 0.55f, 0.55f }, { 0.90f, 0.45f, 0.30f }, 2, true },
    { "Lumpsucker",              BODY_SMALL,   PAT_GRADIENT,  0.30f, 0.40f, 3,  2, 0.3f,  10.0f,  40.0f, { 0.35f, 0.50f, 0.30f }, { 0.65f, 0.75f, 0.50f }, { 0.40f, 0.55f, 0.35f }, 2, true },
    { "Snailfish",               BODY_LONG,    PAT_GRADIENT,  0.20f, 0.30f, 3,  5, 0.3f,   2.0f,  20.0f, { 0.95f, 0.70f, 0.75f }, { 1.00f, 0.85f, 0.88f }, { 0.95f, 0.75f, 0.80f }, 2, false },
    // ---- Bottom dwellers (heights are above the seafloor) ----
    { "Pacific grenadier",       BODY_LONG,    PAT_GRADIENT,  0.60f, 0.90f, 3,  4, 0.3f,   0.5f,   4.0f, { 0.45f, 0.42f, 0.40f }, { 0.62f, 0.60f, 0.56f }, { 0.40f, 0.38f, 0.36f }, 1, false },
    { "Sablefish",               BODY_TORPEDO, PAT_GRADIENT,  0.60f, 0.90f, 2,  6, 0.6f,   1.0f,   8.0f, { 0.16f, 0.16f, 0.18f }, { 0.36f, 0.36f, 0.40f }, { 0.15f, 0.15f, 0.17f }, 1, false },
    { "Pacific hagfish",         BODY_LONG,    PAT_GRADIENT,  0.40f, 0.50f, 3,  3, 0.25f,  0.2f,   1.0f, { 0.72f, 0.52f, 0.52f }, { 0.85f, 0.68f, 0.66f }, { 0.70f, 0.50f, 0.50f }, 1, false },
    { "Vampire squid",           BODY_SQUID,   PAT_SHARK,     0.25f, 0.30f, 3,  1, 0.3f,  20.0f, 150.0f, { 0.35f, 0.08f, 0.10f }, { 0.55f, 0.15f, 0.18f }, { 0.20f, 0.04f, 0.06f }, 1, false },
    { "Roughhead grenadier",     BODY_LONG,    PAT_GRADIENT,  0.60f, 0.80f, 3,  4, 0.3f,   0.5f,   5.0f, { 0.50f, 0.50f, 0.52f }, { 0.66f, 0.66f, 0.68f }, { 0.45f, 0.45f, 0.48f }, 2, false },
    { "Greenland halibut",       BODY_TORPEDO, PAT_GRADIENT,  0.70f, 1.00f, 2,  3, 0.4f,   0.3f,   3.0f, { 0.28f, 0.24f, 0.20f }, { 0.40f, 0.36f, 0.32f }, { 0.26f, 0.22f, 0.18f }, 2, false },
    { "Eelpout",                 BODY_LONG,    PAT_GRADIENT,  0.30f, 0.50f, 3,  4, 0.25f,  0.2f,   1.5f, { 0.58f, 0.44f, 0.34f }, { 0.75f, 0.62f, 0.52f }, { 0.55f, 0.42f, 0.32f }, 2, false },
};
static const int FISH_SPECIES = sizeof(FISH) / sizeof(FISH[0]);
static const float FISH_SIZE_SCALE  = 2.5f;   // fish under 1.2 m are drawn this many times bigger (big animals stay life-size)
static const int   FISH_COUNT_SCALE = 3;      // every species except the monsters gets this many times more schools

// Body colour at u (0 = tail end .. 1 = snout) and v (-1 = belly .. 1 = back); n = 0..1 noise for spots
static Vector3 FishColor(const FishSpecies& s, float u, float v, float n) {
    const Vector3 BLACKV = { 0.05f, 0.05f, 0.06f }, WHITEV = { 0.96f, 0.96f, 0.94f };
    Vector3 c1 = s.c1, c2 = s.c2, c3 = s.c3;
    switch (s.pattern) {
    case PAT_GRADIENT: return Mix3(c2, c1, v * 0.5f + 0.5f);
    case PAT_CLOWN: {
        const float band[3] = { 0.12f, 0.48f, 0.80f }, half[3] = { 0.05f, 0.07f, 0.05f };
        for (int i = 0; i < 3; i++) { float d = fabsf(u - band[i]); if (d < half[i]) return c2; if (d < half[i] + 0.03f) return c3; }
        return c1;
    }
    case PAT_EMPEROR:
        if (u > 0.76f && u < 0.86f && v > -0.3f) return BLACKV;                 // dark mask over the eye
        return (fmodf((v * 0.5f + 0.5f) * 7.0f + u * 1.5f, 1.0f) < 0.42f) ? c2 : c1;
    case PAT_BLUETANG: {
        float d = v - (0.30f + 0.25f * sinf((u - 0.1f) * 3.5f));
        if (u > 0.1f && u < 0.85f && fabsf(d) < 0.18f) return c2;              // black "palette" marking
        return Mix3(c1, Vector3Scale(c1, 1.25f), v < -0.5f ? 0.6f : 0.0f);
    }
    case PAT_IDOL:
        if ((u > 0.62f && u < 0.80f) || (u > 0.18f && u < 0.36f)) return BLACKV;
        if (u > 0.93f) return c2;
        return u < 0.18f ? c2 : c1;
    case PAT_SAILFIN:
        if (u > 0.86f) return (u < 0.92f) ? Vector3Scale(c2, 1.2f) : WHITEV;
        if (fmodf(u * 4.5f, 1.0f) < 0.42f) return Mix3(c2, c1, 0.25f);
        return n > 0.72f ? WHITEV : c1;
    case PAT_TROUT:     return n > 0.78f ? c2 : Mix3(c1, Vector3Scale(c1, 0.75f), v * 0.5f + 0.5f);
    case PAT_PARROT:    return n > 0.6f ? c2 : (u > 0.78f ? Mix3(c1, c3, 0.5f) : c1);
    case PAT_BUTTERFLY:
        if (u > 0.82f && u < 0.89f) return BLACKV;                              // eye band
        if (u > 0.12f && u < 0.22f && v > 0.25f && v < 0.6f) return BLACKV;     // false eye-spot near the tail
        return u > 0.45f ? c2 : c1;
    case PAT_BARRACUDA:
        if (v > 0.35f) return Mix3(c1, c2, 0.55f);
        return (v > -0.2f && fmodf(u * 9.0f + fabsf(v) * 0.6f, 1.0f) < 0.25f) ? Mix3(c1, c2, 0.4f) : c1;
    case PAT_SHARK:     return v > -0.25f ? c1 : c2;
    case PAT_PICASSO:
        if (v < -0.4f) return WHITEV;
        if (u > 0.33f && u < 0.45f) return BLACKV;
        if (u > 0.7f && fmodf(v * 3.0f + u * 2.0f + 10.0f, 1.0f) < 0.2f) return c2;
        return c1;
    case PAT_REGAL: {
        float f = fmodf(u * 5.0f, 1.0f);
        return f < 0.16f ? c2 : (f < 0.22f ? c3 : c1);
    }
    case PAT_WRASSE: return (fmodf(u * 6.0f + v * 0.8f + 10.0f, 1.0f) < 0.16f || u > 0.84f) ? c2 : c1;
    }
    return c1;
}

// Giant squid, length ~1: pointed mantle first (+z, squid jet backwards), arms and tentacles trailing (-z)
static Mesh BuildSquidMesh(const FishSpecies& s) {
    MeshBuilder mb; Rng rng(321);
    Color body = ToColor(s.c1), light = ToColor(s.c2), dark = ToColor(s.c3);
    AddTube(mb, { 0, 0, 0.04f }, { 0, 0, 0.50f }, 0.075f, 0.012f, 8, body, Shade(body, 1.1f), body, CAP_NONE);   // mantle
    for (int sg = -1; sg <= 1; sg += 2) mb.tri({ 0, 0, 0.50f }, { sg * 0.12f, 0, 0.40f }, { 0, 0, 0.30f }, light, UP);   // fins
    AddBlob(mb, rng, { 0, 0, 0.02f }, { 0.07f, 0.065f, 0.06f }, 3, 8, Shade(body, 0.9f), 0.05f, 0.08f);             // head
    for (int sg = -1; sg <= 1; sg += 2) {                                                                          // huge eyes
        AddBlob(mb, rng, { sg * 0.062f, 0.01f, 0.02f }, { 0.024f, 0.028f, 0.028f }, 2, 6, ToColor({ 0.04f, 0.04f, 0.07f }), 0.0f, 0.0f);
        AddBlob(mb, rng, { sg * 0.082f, 0.02f, 0.028f }, { 0.006f, 0.006f, 0.006f }, 2, 4, WHITE, 0.0f, 0.0f);
    }
    for (int i = 0; i < 8; i++) {                                                                                  // eight arms
        float a = 2.0f * PI * i / 8;
        Vector3 p0 = { cosf(a) * 0.04f, sinf(a) * 0.04f, -0.02f }, p1 = { cosf(a) * 0.07f, sinf(a) * 0.07f, -0.16f }, p2 = { cosf(a) * 0.06f, sinf(a) * 0.06f, -0.32f };
        AddTube(mb, p0, p1, 0.013f, 0.009f, 5, body, body, body, CAP_NONE);
        AddTube(mb, p1, p2, 0.009f, 0.002f, 5, body, Shade(body, 1.15f), body, CAP_NONE);
    }
    for (int sg = -1; sg <= 1; sg += 2) {                                                                          // two long tentacles with clubs
        AddTube(mb, { sg * 0.02f, -0.01f, -0.02f }, { sg * 0.03f, -0.02f, -0.45f }, 0.005f, 0.004f, 4, body, body, body, CAP_NONE);
        AddTube(mb, { sg * 0.03f, -0.02f, -0.45f }, { sg * 0.035f, -0.02f, -0.56f }, 0.013f, 0.003f, 5, dark, dark, dark, CAP_NONE);
    }
    return mb.build();
}
// Lion's mane jellyfish: bell at +z, tentacles trailing to -z; drawn pointing up so the tentacles hang down
static Mesh BuildJellyMesh(const FishSpecies& s) {
    MeshBuilder mb; Rng rng(555);
    Color bell = ToColor(s.c1), inner = ToColor(s.c2), tent = ToColor(s.c3);
    const int R = 4, S = 14;
    auto bp = [&](int r, int sd) {
        float th = 0.5f * PI * r / R, ph = 2.0f * PI * sd / S;
        float rad = 0.13f * sinf(th) * (1.0f + 0.06f * sinf(ph * 7.0f) * (float)r / R);
        return Vector3{ rad * cosf(ph), rad * sinf(ph), 0.07f * cosf(th) };
    };
    for (int r = 0; r < R; r++)                                                                                    // bell
        for (int sd = 0; sd < S; sd++) {
            Color c = Shade(bell, 0.85f + 0.2f * r / R);
            mb.triIn(bp(r, sd), bp(r + 1, sd), bp(r, sd + 1), c, { 0, 0, -0.02f });
            mb.triIn(bp(r, sd + 1), bp(r + 1, sd), bp(r + 1, sd + 1), c, { 0, 0, -0.02f });
        }
    for (int i = 0; i < 4; i++) {                                                                                  // frilly oral arms
        float a = 2.0f * PI * i / 4 + 0.4f;
        Vector3 p0 = { cosf(a) * 0.02f, sinf(a) * 0.02f, 0.0f }, p1 = { cosf(a) * 0.05f, sinf(a) * 0.05f, -0.28f };
        Vector3 w = { -sinf(a) * 0.03f, cosf(a) * 0.03f, 0 };
        mb.tri(Vector3Add(p0, w), Vector3Subtract(p0, w), p1, inner, { cosf(a), sinf(a), 0 });
    }
    for (int i = 0; i < 24; i++) {                                                                                 // long tentacles
        float a = 2.0f * PI * i / 24, len = rng.r(0.75f, 1.0f);
        Vector3 prev = { cosf(a) * 0.11f, sinf(a) * 0.11f, 0.0f };
        for (int k = 1; k <= 5; k++) {
            float t = k / 5.0f;
            Vector3 p = { cosf(a) * 0.11f * (1.0f - 0.4f * t) + rng.r(-0.01f, 0.01f), sinf(a) * 0.11f * (1.0f - 0.4f * t), -len * t };
            AddTube(mb, prev, p, 0.003f, 0.002f, 3, tent, tent, tent, CAP_NONE);
            prev = p;
        }
    }
    return mb.build();
}

// Builds one fish of length ~1 (snout at +z), scaled to the real size when drawn
static Mesh BuildFishMesh(const FishSpecies& s, uint32_t seed) {
    if (s.shape == BODY_SQUID) return BuildSquidMesh(s);
    if (s.shape == BODY_JELLY) return BuildJellyMesh(s);
    MeshBuilder mb;
    Rng rng(seed);
    float Hm = 0.26f, Wm = 0.15f, tailH = 0.16f, dorsal = 0.06f, anal = 0.04f;
    switch (s.shape) {
        case BODY_DISC:    Hm = 0.55f; Wm = 0.12f; tailH = 0.20f; dorsal = 0.22f; anal = 0.16f; break;
        case BODY_IDOL:    Hm = 0.60f; Wm = 0.10f; tailH = 0.18f; dorsal = 0.10f; anal = 0.20f; break;
        case BODY_SMALL:   Hm = 0.36f; Wm = 0.14f; tailH = 0.16f; dorsal = 0.08f; anal = 0.05f; break;
        case BODY_TORPEDO: break;
        case BODY_LONG:    Hm = 0.14f; Wm = 0.10f; tailH = 0.12f; dorsal = 0.04f; anal = 0.03f; break;
        case BODY_SHARK:   Hm = 0.18f; Wm = 0.15f; tailH = 0.20f; dorsal = 0.14f; anal = 0.03f; break;
        default: break;    // squid and jellyfish have their own builders
    }
    const int RINGS = 10, SIDES = 8;
    const float Z0 = -0.30f, Z1 = 0.50f;   // body runs from the tail root to the snout
    auto Hf = [&](float t) { return Hm * (0.14f + 0.86f * powf(sinf(PI * 0.95f * t), 0.75f)); };
    auto Wf = [&](float t) { return Wm * (0.30f + 0.70f * powf(sinf(PI * 0.95f * t), 0.8f)); };
    auto P = [&](int k, int sd) {
        float t = (float)k / RINGS, th = 2.0f * PI * sd / SIDES;
        return Vector3{ 0.5f * Wf(t) * cosf(th), 0.5f * Hf(t) * sinf(th), Lerp(Z0, Z1, t) };
    };
    float ns = rng.r(0, 50);
    for (int k = 0; k < RINGS; k++)
        for (int sd = 0; sd < SIDES; sd++) {
            Vector3 a = P(k, sd), b = P(k, sd + 1), c = P(k + 1, sd), d = P(k + 1, sd + 1);
            float u = (k + 0.5f) / RINGS, v = sinf(2.0f * PI * (sd + 0.5f) / SIDES);
            Vector3 col = FishColor(s, u, v, Noise2(k * 1.7f + ns, sd * 2.3f + ns));
            Color tc = ToColor(Vector3Scale(col, 0.92f + 0.1f * rng.f()));
            Vector3 axisPt = { 0, 0, (a.z + d.z) * 0.5f };
            mb.triIn(a, c, b, tc, axisPt);
            mb.triIn(b, c, d, tc, axisPt);
        }
    Vector3 snout = { 0, -0.01f, Z1 + 0.04f }, root = { 0, 0, Z0 - 0.01f };
    for (int sd = 0; sd < SIDES; sd++) {
        float v = sinf(2.0f * PI * (sd + 0.5f) / SIDES);
        mb.triIn(P(RINGS, sd), P(RINGS, sd + 1), snout, ToColor(FishColor(s, 1.0f, v, 0.0f)), { 0, 0, Z1 - 0.1f });
        mb.triIn(P(0, sd), P(0, sd + 1), root, ToColor(FishColor(s, 0.0f, v, 0.0f)), { 0, 0, Z0 + 0.1f });
    }
    Color fin = ToColor(s.c3);
    Vector3 SIDE = { 1, 0, 0 };
    // tail (sharks have a bigger upper lobe)
    float tTop = s.shape == BODY_SHARK ? tailH * 1.4f : tailH, tBot = s.shape == BODY_SHARK ? tailH * 0.6f : tailH;
    Vector3 rt = { 0, 0.04f, Z0 + 0.03f }, rb = { 0, -0.04f, Z0 + 0.03f }, tt = { 0, tTop, -0.53f }, tb = { 0, -tBot, -0.51f }, notch = { 0, 0, -0.43f };
    mb.tri(rt, tt, notch, fin, SIDE); mb.tri(rb, notch, tb, fin, SIDE); mb.tri(rt, notch, rb, fin, SIDE);
    // dorsal (back) and anal (belly) fins
    const int FS = 4;
    for (int i = 0; i < FS; i++) {
        float t0 = Lerp(0.15f, 0.72f, (float)i / FS), t1 = Lerp(0.15f, 0.72f, (float)(i + 1) / FS);
        float h0 = dorsal * sinf(PI * (float)i / FS * 0.9f + 0.15f), h1 = dorsal * sinf(PI * (float)(i + 1) / FS * 0.9f + 0.15f);
        Vector3 b0 = { 0, 0.5f * Hf(t0) - 0.01f, Lerp(Z0, Z1, t0) }, b1 = { 0, 0.5f * Hf(t1) - 0.01f, Lerp(Z0, Z1, t1) };
        mb.tri(b0, b1, { 0, b1.y + h1, b1.z - 0.04f }, fin, SIDE);
        mb.tri(b0, { 0, b1.y + h1, b1.z - 0.04f }, { 0, b0.y + h0, b0.z - 0.04f }, fin, SIDE);
        if (i < FS - 1) {
            float a0 = anal * sinf(PI * (float)i / FS * 0.9f + 0.15f), a1 = anal * sinf(PI * (float)(i + 1) / FS * 0.9f + 0.15f);
            Vector3 c0 = { 0, -0.5f * Hf(t0) + 0.01f, b0.z }, c1 = { 0, -0.5f * Hf(t1) + 0.01f, b1.z };
            mb.tri(c0, c1, { 0, c1.y - a1, c1.z - 0.04f }, fin, SIDE);
            mb.tri(c0, { 0, c1.y - a1, c1.z - 0.04f }, { 0, c0.y - a0, c0.z - 0.04f }, fin, SIDE);
        }
    }
    if (s.shape == BODY_IDOL)   // the long white streamer trailing from the back fin
        mb.tri({ 0, 0.5f * Hf(0.55f), Lerp(Z0, Z1, 0.55f) }, { 0, 0.5f * Hf(0.7f), Lerp(Z0, Z1, 0.7f) }, { 0, 0.5f * Hm + 0.5f, -0.45f }, ToColor({ 0.95f, 0.95f, 0.9f }), SIDE);
    // pectoral (side) fins and eyes
    float pect = s.shape == BODY_SHARK ? 0.25f : 0.10f;
    for (int sg = -1; sg <= 1; sg += 2) {
        float x0 = sg * 0.5f * Wf(0.62f);
        mb.tri({ x0, -0.03f, 0.22f }, { x0, -0.08f, 0.14f }, { x0 + sg * pect, -0.10f - pect * 0.3f, 0.06f }, fin, { 0, 1, 0 });
        AddBlob(mb, rng, { sg * 0.45f * Wf(0.85f), 0.12f * Hm, Lerp(Z0, Z1, 0.86f) }, { 0.03f, 0.03f, 0.03f }, 2, 5, ToColor({ 0.03f, 0.03f, 0.04f }), 0.0f, 0.0f);
    }
    return mb.build();
}

struct FishSchool { int sp; Vector3 pos, vel, target; float speed; std::vector<int> members; };
struct Fish { int school; Vector3 pos, vel, offset; float len, phase, yaw, pitch; };
struct SeaTurtle { Vector3 pos, vel, target; float yaw, pitch, seed; };
struct Walker { Vector3 pos; float heading, speed, seed; };   // crabs walking along the deep seafloor

struct Particle { Vector3 p, v; float life, maxLife, size, seed; };
struct Floe { float x, z, scale, rot; };
struct CoralChunk { int cx, cz; Mesh mesh; std::vector<Obstacle> obs; };
struct FarTile {                   // low-detail seabed life for a 200 x 200 m square (see UpdateFarTiles)
    int tx, tz;
    Mesh merged;                   // the whole tile in one mesh
    std::vector<Mesh> sub;         // the same split into its 25 chunks (only for tiles close to you)
    bool split;
    int level;                     // 0 = everything, 1 / 2 = only things bigger than 1 m / 2 m (for far-away tiles)
    Vector3 centre; float radius;  // bounding sphere, to skip tiles that are off screen
};
struct Bird { Vector3 c; float R, alt, speed, a0, seed; bool follow; };   // follow = gull that drifts along with you
struct Critter { Vector3 base; Vector3 seaward; float seed; };

static const float CHUNK = 40.0f;          // coral is built in 40 m squares around you
static const int   CHUNK_RANGE = 3;        // ... this many squares in every direction
static int ChunkRange(int) { return CHUNK_RANGE; }   // past this, the far tiles take over
static const int   TILE_CHUNKS = 5;        // far seabed tiles are 5 x 5 chunks = 200 x 200 m
static const float TILE = CHUNK * TILE_CHUNKS;
static const float VIEW_DIST = 2000.0f;    // everything is drawn out to 2 km
static const float FAR_MIN_SIZE[3] = { 0.0f, 1.0f, 2.0f };   // far tiles: smallest object kept at each level...
static const float FAR_LEVEL_DIST[2] = { 600.0f, 1200.0f };  // ...and where the levels start (each about 1.5 pixels)
static const float SHORE_EXTENT = 5000.0f; // shore map covers -5000..5000 m
static const float EYE = 2.2f;             // eye height above the waves when floating
static const float MAX_ALTITUDE = 200.0f;  // how high above the sea you can fly (hold Space)

// =====================================================================
//  INTERACTIVE WATER: a 64 x 64 m patch around you that follows the wave equation.
//  Splashes and your wake spread out as real rings at ~2.4 m/s, bounce off each other and fade.
// =====================================================================
struct RippleSim {
    static const int N = 256;
    float cell = 0.25f;                       // metres per cell
    int ox = 0, oz = 0;                       // world cell index of the patch corner
    std::vector<float> prev, cur, next, damp;
    float acc = 0;

    void reset(float px, float pz) {
        prev.assign(N * N, 0.0f); cur.assign(N * N, 0.0f); next.assign(N * N, 0.0f); damp.assign(N * N, 1.0f);
        for (int j = 0; j < N; j++)
            for (int i = 0; i < N; i++) {      // soft "sponge" border so ripples fade out instead of bouncing off the edge
                int edge = std::min(std::min(i, N - 1 - i), std::min(j, N - 1 - j));
                damp[j * N + i] = 0.9985f * (edge < 24 ? 0.92f + 0.08f * edge / 24.0f : 1.0f);
            }
        ox = (int)floorf(px / cell) - N / 2; oz = (int)floorf(pz / cell) - N / 2;
        acc = 0;
    }
    static void shift(std::vector<float>& a, int dx, int dz) {
        std::vector<float> b(N * N, 0.0f);
        for (int j = 0; j < N; j++) {
            int sj = j + dz; if (sj < 0 || sj >= N) continue;
            for (int i = 0; i < N; i++) { int si = i + dx; if (si >= 0 && si < N) b[j * N + i] = a[sj * N + si]; }
        }
        a.swap(b);
    }
    void follow(float px, float pz) {          // keep the patch centred on you
        int nx = (int)floorf(px / cell) - N / 2, nz = (int)floorf(pz / cell) - N / 2;
        int dx = nx - ox, dz = nz - oz;
        if (dx == 0 && dz == 0) return;
        if (abs(dx) >= N || abs(dz) >= N) { reset(px, pz); return; }
        shift(prev, dx, dz); shift(cur, dx, dz);
        ox = nx; oz = nz;
    }
    void impulse(float x, float z, float radius, float amount) {   // push the water down (-) or up (+)
        float gx = x / cell - ox, gz = z / cell - oz;
        int r = (int)ceilf(radius * 2.0f / cell);
        for (int j = (int)gz - r; j <= (int)gz + r; j++)
            for (int i = (int)gx - r; i <= (int)gx + r; i++) {
                if (i < 1 || j < 1 || i > N - 2 || j > N - 2) continue;
                float d2 = ((i - gx) * (i - gx) + (j - gz) * (j - gz)) * cell * cell;
                float v = amount * expf(-d2 / (radius * radius));
                cur[j * N + i] += v; prev[j * N + i] += v;     // move the water without flinging it
            }
    }
    void step(float dt) {
        const float c = 2.4f, DT = 1.0f / 120.0f;
        const float k = (c * DT / cell) * (c * DT / cell);
        acc += dt;
        for (int n = 0; acc >= DT && n < 8; n++) {
            acc -= DT;
            for (int j = 1; j < N - 1; j++)
                for (int i = 1; i < N - 1; i++) {
                    int id = j * N + i;
                    float lap = cur[id - 1] + cur[id + 1] + cur[id - N] + cur[id + N] - 4.0f * cur[id];
                    next[id] = (2.0f * cur[id] - prev[id] + k * lap) * damp[id];
                }
            std::swap(prev, cur); std::swap(cur, next);
        }
    }
    float heightAt(float x, float z) const {
        int i = (int)roundf(x / cell) - ox, j = (int)roundf(z / cell) - oz;
        if (i < 0 || j < 0 || i >= N || j >= N || cur.empty()) return 0.0f;
        return cur[j * N + i];
    }
};

// Plants, buildings and piers for one 128 m square (see UpdateLand)
struct LandTile {
    int tx = 0, tz = 0;
    std::vector<Mesh> lod0, lod1, pending0, pending1;   // full / medium detail (pending = being uploaded)
    bool has0 = false, has1 = false, busy0 = false, busy1 = false;
    std::vector<Obstacle> obs;                           // tree trunks and buildings you bump into (full detail only)
    Vector3 centre = { 0, 0, 0 }; float radius = 100.0f;
};
struct LandSuper {                                       // 4 x 4 squares, merged for drawing far away
    int sx = 0, sz = 0;
    std::vector<Mesh> far;
    std::vector<int> tiles;
    bool split = false;                                  // close: its squares are drawn one by one (medium / full)
    Vector3 centre = { 0, 0, 0 }; float radius = 400.0f;
};
struct LandJob    { int tile = 0, lod = 0; std::future<LandResult> fut; };
struct LandUpload { int tile = 0, lod = 0; LandResult res; size_t next = 0; };

// =====================================================================
//  SAND GRAINS near you, and how you disturb them
// =====================================================================
static const int   SAND_N    = 128;           // texels across the sand window
static const float SAND_SPAN = 64.0f;         // metres across (0.5 m per texel)
static const float SAND_FADE = 14.0f;         // grains are drawn out to here, then it's just the ground as before
static const float SAND_PATCH = 2.0f;

struct SandBake { float cx, cz; std::vector<float> height; std::vector<Color> color; };
struct SandField {
    std::vector<Color> groundColor;            // last baked ground colour (for the silt clouds)
    float cx = 1e9f, cz = 1e9f;                // centre of the window (snapped to 8 m)
    std::vector<float> stir, dent;             // what you've done to the sand
    std::vector<unsigned char> dist;           // stir + dent packed for the GPU
    Texture2D heightTex = {}, colorTex = {}, stirTex = {};
    std::future<SandBake> job;
    bool busy = false, ready = false;
    Mesh patch[3] = {};                        // dense / medium / sparse patches of grains
};

// How sandy the ground is (1 = sand or mud the grains show on, 0 = rock, grass, snow)
static float Sandiness(int loc, float x, float z, float h, float ny) {
    if (loc == 0) {
        if (h < -0.3f) return (1.0f - ReefBommieMask(x, z)) * (1.0f - 0.6f * ReefSeagrassMask(x, z));
        return h < 2.6f ? 1.0f : 0.0f;
    }
    if (loc == 1) {
        if (h < -0.4f) return SmoothStepF(0.6f, 0.9f, ny);
        return (h < 6.0f && ny > 0.85f) ? 1.0f : 0.0f;
    }
    return h < -0.4f ? 0.85f : 0.0f;               // Arctic: grey mud on the bottom; the shores are rock
}
static SandBake BakeSand(int loc, const GroundSampler* gs, float cx, float cz) {
    SandBake b;
    b.cx = cx; b.cz = cz;
    b.height.resize(SAND_N * SAND_N);
    b.color.resize(SAND_N * SAND_N);
    float cell = SAND_SPAN / SAND_N, x0 = cx - 0.5f * SAND_SPAN, z0 = cz - 0.5f * SAND_SPAN;
    for (int j = 0; j < SAND_N; j++)
        for (int i = 0; i < SAND_N; i++) {
            float x = x0 + (i + 0.5f) * cell, z = z0 + (j + 0.5f) * cell;
            b.height[j * SAND_N + i] = gs->at(x, z);
            if ((i & 1) || (j & 1)) continue;          // colour at 1 m is plenty (filled in below)
            float h = LocationHeight(loc, x, z);
            float gx = LocationHeight(loc, x + 0.7f, z) - LocationHeight(loc, x - 0.7f, z);
            float gz = LocationHeight(loc, x, z + 0.7f) - LocationHeight(loc, x, z - 0.7f);
            float ny = 1.4f / sqrtf(gx * gx + gz * gz + 1.96f);
            Color c = TerrainColor(loc, x, z, h, ny);
            c.a = (unsigned char)(255.0f * Sandiness(loc, x, z, h, ny));
            b.color[j * SAND_N + i] = c;
        }
    for (int j = 0; j < SAND_N; j++)
        for (int i = 0; i < SAND_N; i++)
            if ((i & 1) || (j & 1)) b.color[j * SAND_N + i] = b.color[(j & ~1) * SAND_N + (i & ~1)];
    return b;
}
static Mesh BuildGrainPatch(int grains, uint32_t seed) {
    Rng rng(seed);
    std::vector<Vector3> P, N;
    std::vector<Color> C;
    for (int g = 0; g < grains; g++) {
        Vector3 c = { rng.r(0, SAND_PATCH), 0, rng.r(0, SAND_PATCH) };
        float s = rng.r(0.006f, 0.014f);
        float a = rng.r(0, 2.0f * PI), tilt = rng.r(0.2f, 1.2f);
        Vector3 u = { cosf(a), sinf(tilt) * 0.6f, sinf(a) }, v = { -sinf(a), cosf(tilt) * 0.3f, cosf(a) };
        Vector3 o[3] = { Vector3Scale(u, s), Vector3Scale(Vector3Add(Vector3Scale(u, -0.5f), Vector3Scale(v, 0.87f)), s),
                         Vector3Scale(Vector3Add(Vector3Scale(u, -0.5f), Vector3Scale(v, -0.87f)), s) };
        float bright = rng.r(0.72f, 1.22f);
        if (rng.f() < 0.04f) bright = rng.r(1.3f, 1.5f);        // a few shell fragments / quartz glints
        if (rng.f() < 0.05f) bright = rng.r(0.4f, 0.6f);        // and darker mineral grains
        // r = brightness / 1.6 (so bright grains fit in a byte), g = warmth, b = random seed, a = size
        Color col = { (unsigned char)Clamp(bright / 1.6f * 255.0f, 0.0f, 255.0f), (unsigned char)(rng.f() * 255.0f), (unsigned char)(rng.f() * 255.0f), (unsigned char)(rng.r(0.6f, 1.0f) * 255.0f) };
        for (int k = 0; k < 3; k++) { P.push_back(c); N.push_back(o[k]); C.push_back(col); }
    }
    return MakeMesh(P, N, &C);
}
static void InitSand(SandField& s) {
    s.stir.assign(SAND_N * SAND_N, 0.0f);
    s.dent.assign(SAND_N * SAND_N, 0.0f);
    s.dist.assign(SAND_N * SAND_N * 4, 0);
    Image hi = { MemAlloc(SAND_N * SAND_N * sizeof(float)), SAND_N, SAND_N, 1, PIXELFORMAT_UNCOMPRESSED_R32 };
    s.heightTex = LoadTextureFromImage(hi); UnloadImage(hi);
    Image ci = { MemAlloc(SAND_N * SAND_N * 4), SAND_N, SAND_N, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
    s.colorTex = LoadTextureFromImage(ci); UnloadImage(ci);
    Image si = { MemAlloc(SAND_N * SAND_N * 4), SAND_N, SAND_N, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
    s.stirTex = LoadTextureFromImage(si); UnloadImage(si);
    for (Texture2D* t : { &s.heightTex, &s.colorTex, &s.stirTex }) { SetTextureFilter(*t, TEXTURE_FILTER_BILINEAR); SetTextureWrap(*t, TEXTURE_WRAP_CLAMP); }
    s.patch[0] = BuildGrainPatch(4000, 1);     // ~1000 grains per square metre right around you
    s.patch[1] = BuildGrainPatch(1600, 2);
    s.patch[2] = BuildGrainPatch(600, 3);
}
static void UnloadSand(SandField& s) {
    if (s.busy) s.job.wait();
    for (Texture2D t : { s.heightTex, s.colorTex, s.stirTex }) if (t.id > 0) UnloadTexture(t);
    for (Mesh& m : s.patch) if (m.vertexCount > 0) UnloadMesh(m);
    s = SandField();
}

static void ApplySandBake(SandField& s, SandBake b) {
    const float cell = SAND_SPAN / SAND_N;
    int di = (int)roundf((b.cx - s.cx) / cell), dj = (int)roundf((b.cz - s.cz) / cell);   // keep your footprints
    std::vector<float> st(SAND_N * SAND_N, 0.0f), de(SAND_N * SAND_N, 0.0f);
    if (s.ready)
        for (int j = 0; j < SAND_N; j++)
            for (int i = 0; i < SAND_N; i++) {
                int oi = i + di, oj = j + dj;
                if (oi < 0 || oj < 0 || oi >= SAND_N || oj >= SAND_N) continue;
                st[j * SAND_N + i] = s.stir[oj * SAND_N + oi]; de[j * SAND_N + i] = s.dent[oj * SAND_N + oi];
            }
    s.stir = st; s.dent = de;
    s.cx = b.cx; s.cz = b.cz;
    UpdateTexture(s.heightTex, b.height.data());
    UpdateTexture(s.colorTex, b.color.data());
    s.groundColor = std::move(b.color);
    s.ready = true;
}

struct World {
    int loc = -1;
    std::vector<Mesh> terrain, islandPatches, vegetation;
    std::vector<CoralChunk> chunks;
    std::vector<FarTile> tiles;                   // low-detail seabed life out to 2 km
    std::vector<LandTile> landTiles;              // plants, buildings and piers on land (see UpdateLand)
    std::vector<LandSuper> landSupers;
    std::vector<LandJob> landJobs;                // being built on worker threads
    std::deque<LandUpload> landUploads;           // built, waiting to go to the graphics card
    std::vector<Creature> creatures;              // people and land animals
    std::vector<Mesh> creatureMesh[CK_COUNT];     // colour variants of each kind
    Mesh boatMesh[BOAT_COUNT] = {};
    SandField sand;                               // sand grains around you
    std::vector<Particle> silt;                   // clouds of silt you kick up
    bool onLand = false;                          // standing on a beach
    std::unordered_set<long long> tileKeys;
    Texture2D shoreTex = {};
    std::vector<Mesh> bergs;
    std::vector<Vector3> bergPos;
    Mesh floeMesh = {};
    std::vector<Floe> floes;
    Mesh turtleMesh = {}, crabMesh = {}, birdBody = {}, birdWing = {};
    std::vector<Bird> birds;
    std::vector<Critter> turtles, crabs;
    OceanWave waves[WAVE_COUNT];
    float waveAmp = 0;
    float time = 0;
    std::vector<Particle> plankton, ambient, spray, rays, bubbles;
    float sprayAcc = 0;
    RippleSim ripple;
    float bobVel = 0;            // vertical speed while floating (buoyancy)
    GroundSampler ground;        // the terrain as it is drawn
    std::vector<Mesh> fishMesh;  // one per species
    std::vector<FishSchool> schools;
    std::vector<Fish> fish;
    std::vector<SeaTurtle> swimmers;
    std::vector<Walker> walkers;
    float fov = 70.0f, fovTarget = 70.0f;   // mouse-wheel zoom
    float clock = 0;             // seconds since you arrived (for the time of day)
    float year = 2026.0f;        // timeline year (N / B). Kept when you switch location.
    float yearHold = 0;          // how long N or B has been held
    float breath = 2.0f;         // seconds until you breathe out bubbles
    // player
    Vector3 pos = { 0, 3, 0 };
    Vector3 vel = { 0, 0, 0 };
    float yaw = 0, pitch = -0.08f;
    float dive = 0;              // metres below the floating eye height (0 = at the surface, never negative)
    bool under = false;
    Vector3 up = { 0, 1, 0 };
    int lookSkip = 0;
};

static float Rand01() { return GetRandomValue(0, 100000) / 100000.0f; }
static float RandRange(float a, float b) { return a + (b - a) * Rand01(); }

static void UnloadMeshes(std::vector<Mesh>& v) { for (Mesh& m : v) UnloadMesh(m); v.clear(); }
static void UnloadFarTile(FarTile& t);
static void UnloadParts(std::vector<Mesh>& v);
static void UnloadWorld(World& w) {
    for (LandJob& j : w.landJobs) j.fut.wait();       // worker threads read the world: let them finish first
    for (LandTile& t : w.landTiles) { UnloadParts(t.lod0); UnloadParts(t.lod1); UnloadParts(t.pending0); UnloadParts(t.pending1); }
    for (LandSuper& s : w.landSupers) UnloadParts(s.far);
    for (int k = 0; k < CK_COUNT; k++) UnloadParts(w.creatureMesh[k]);
    for (Mesh& m : w.boatMesh) if (m.vertexCount > 0) UnloadMesh(m);
    UnloadSand(w.sand);
    UnloadMeshes(w.terrain); UnloadMeshes(w.islandPatches); UnloadMeshes(w.vegetation); UnloadMeshes(w.bergs); UnloadMeshes(w.fishMesh);
    for (CoralChunk& c : w.chunks) if (c.mesh.vertexCount > 0) UnloadMesh(c.mesh);
    for (FarTile& t : w.tiles) UnloadFarTile(t);
    Mesh* ms[] = { &w.floeMesh, &w.turtleMesh, &w.crabMesh, &w.birdBody, &w.birdWing };
    for (Mesh* m : ms) if (m->vertexCount > 0) UnloadMesh(*m);
    if (w.shoreTex.id > 0) UnloadTexture(w.shoreTex);
    w = World();
}

// ---------------- Coral chunks ----------------

// =====================================================================
//  DEEP-SEA GARDENS (Monterey canyon floor ~1,000 m, Arctic bottom ~1,250 m)
//  No sunlight reaches these depths, so nothing here is a plant: the "forests" are animals -
//  cold-water corals, glass sponges, sea pens and anemones - with sea stars, brittle stars,
//  urchins and sea cucumbers on the mud. All of these really live in these places.
// =====================================================================
// Bubblegum coral (Paragorgia): a pink tree with knobbly tips, fanned out across the current
static void AddBubblegumCoral(MeshBuilder& mb, Rng& rng, Vector3 base, float h) {
    Color c = ToColor(Mix3({ 0.95f, 0.42f, 0.52f }, { 0.85f, 0.25f, 0.30f }, rng.f()));
    float plane = rng.r(0, 2.0f * PI);
    Vector3 d0 = Vector3Normalize({ cosf(plane) * 0.15f, 1.0f, sinf(plane) * 0.15f });
    AddBranch(mb, rng, base, d0, h * 0.4f, 0.05f * h, 2, c, Shade(c, 1.35f), -5.0f);
}
// Bamboo coral: tall, thin and white, like a branching whip
static void AddBambooCoral(MeshBuilder& mb, Rng& rng, Vector3 base, float h) {
    Color c = ToColor(Mix3({ 0.93f, 0.90f, 0.82f }, { 0.85f, 0.80f, 0.68f }, rng.f()));
    AddBranch(mb, rng, base, Vector3Normalize({ rng.r(-0.1f, 0.1f), 1.0f, rng.r(-0.1f, 0.1f) }), h * 0.5f, 0.02f * h, 2, c, ToColor({ 1.0f, 0.95f, 0.85f }), -5.0f);
}
// Glass sponge: a pale barrel or vase
static void AddSponge(MeshBuilder& mb, Rng& rng, Vector3 base, float h) {
    Color c = ToColor(Mix3({ 0.92f, 0.88f, 0.72f }, { 0.95f, 0.80f, 0.55f }, rng.f()));
    if (rng.f() < 0.5f) AddTube(mb, Vector3Subtract(base, Vector3Scale(UP, 0.1f)), Vector3Add(base, Vector3Scale(UP, h)), 0.25f * h, 0.33f * h, 9, Shade(c, 0.85f), c, Shade(c, 1.1f), CAP_HOLLOW);
    else AddVaseCoral(mb, rng, base, 0.45f * h, h, c);
}
// Plumose anemone (Metridium): a white or orange column topped with a fluffy crown of tentacles
static void AddAnemone(MeshBuilder& mb, Rng& rng, Vector3 base, float h) {
    Color c = rng.f() < 0.6f ? ToColor({ 0.95f, 0.94f, 0.90f }) : ToColor({ 1.0f, 0.60f, 0.35f });
    AddTube(mb, Vector3Subtract(base, Vector3Scale(UP, 0.05f)), Vector3Add(base, Vector3Scale(UP, h)), 0.22f * h, 0.28f * h, 7, Shade(c, 0.85f), c, c, CAP_NONE);
    AddBlob(mb, rng, Vector3Add(base, Vector3Scale(UP, h * 1.1f)), { 0.42f * h, 0.2f * h, 0.42f * h }, 2, 8, Shade(c, 1.05f), 0.45f, 0.15f, false, false, 0.15f);
}
// Soft coral ("sea strawberry", Gersemia): knobbly pink-red lumps on short stalks
static void AddSoftCoral(MeshBuilder& mb, Rng& rng, Vector3 base, float h) {
    Color c = ToColor(Mix3({ 0.92f, 0.35f, 0.38f }, { 1.0f, 0.55f, 0.55f }, rng.f()));
    int n = rng.i(3, 6);
    for (int i = 0; i < n; i++) {
        float a = rng.r(0, 2.0f * PI), off = rng.r(0.0f, 0.3f) * h, hh = h * rng.r(0.5f, 1.0f);
        Vector3 b = { base.x + cosf(a) * off, base.y, base.z + sinf(a) * off };
        AddTube(mb, Vector3Subtract(b, Vector3Scale(UP, 0.05f)), Vector3Add(b, Vector3Scale(UP, hh * 0.6f)), 0.08f * h, 0.06f * h, 5, Shade(c, 0.8f), c, c, CAP_NONE);
        AddBlob(mb, rng, Vector3Add(b, Vector3Scale(UP, hh * 0.75f)), { 0.2f * h, 0.25f * h, 0.2f * h }, 3, 6, c, 0.35f, 0.15f, false, false, 0.05f);
    }
}
// Sea pen: a feather standing on soft mud
static void AddSeaPen(MeshBuilder& mb, Rng& rng, Vector3 base, float h) {
    static const Vector3 pal[3] = { { 1.0f, 0.55f, 0.25f }, { 0.95f, 0.92f, 0.85f }, { 0.62f, 0.38f, 0.72f } };
    Color c = ToColor(pal[rng.i(0, 2)]);
    AddTube(mb, Vector3Subtract(base, Vector3Scale(UP, 0.1f)), Vector3Add(base, Vector3Scale(UP, h)), 0.03f * h, 0.015f * h, 4, Shade(c, 0.8f), c, c, CAP_NONE);
    float face = rng.r(0, 2.0f * PI);
    Vector3 side = { cosf(face), 0, sinf(face) }, front = { -sinf(face), 0, cosf(face) };
    for (int i = 0; i < 8; i++) {
        float t = i / 7.0f, y = h * (0.35f + 0.6f * t), wl = h * 0.18f * (1.0f - 0.6f * t);
        Vector3 s0 = Vector3Add(base, Vector3Scale(UP, y)), s1 = Vector3Add(s0, Vector3Scale(UP, 0.06f * h));
        Color lc = WithSway(c, 0.15f + 0.25f * t);
        for (int sg = -1; sg <= 1; sg += 2) mb.tri(s0, s1, Vector3Add(s0, Vector3Add(Vector3Scale(side, sg * wl), Vector3Scale(UP, 0.08f * h))), lc, front);
    }
}
// Sea star lying on the bottom
static void AddSeaStar(MeshBuilder& mb, Rng& rng, Vector3 c, float r, Color col, int arms = 5, float armWidth = 0.32f) {
    float rot = rng.r(0, 2.0f * PI);
    Vector3 top = Vector3Add(c, Vector3Scale(UP, 0.25f * r * armWidth / 0.32f));
    for (int a = 0; a < arms; a++) {
        float ang = rot + 2.0f * PI * a / arms;
        Vector3 tip = { c.x + cosf(ang) * r * rng.r(0.85f, 1.1f), c.y + 0.02f, c.z + sinf(ang) * r * rng.r(0.85f, 1.1f) };
        Vector3 l = { c.x + cosf(ang - 0.6f) * r * armWidth, c.y + 0.02f, c.z + sinf(ang - 0.6f) * r * armWidth };
        Vector3 rr = { c.x + cosf(ang + 0.6f) * r * armWidth, c.y + 0.02f, c.z + sinf(ang + 0.6f) * r * armWidth };
        mb.tri(top, l, tip, col, UP);
        mb.tri(top, tip, rr, Shade(col, 0.88f), UP);
    }
}
// Sea urchin: a dark spiny ball
static void AddUrchin(MeshBuilder& mb, Rng& rng, Vector3 c, float r) {
    Color body = ToColor(Mix3({ 0.35f, 0.12f, 0.35f }, { 0.55f, 0.20f, 0.25f }, rng.f()));
    AddBlob(mb, rng, Vector3Add(c, Vector3Scale(UP, r * 0.5f)), { r, r * 0.7f, r }, 3, 6, body, 0.1f, 0.15f);
    for (int i = 0; i < 12; i++) {
        float a = rng.r(0, 2.0f * PI), e = rng.r(0.1f, 1.4f);
        Vector3 d = { cosf(a) * cosf(e), sinf(e), sinf(a) * cosf(e) };
        Vector3 p0 = Vector3Add(Vector3Add(c, Vector3Scale(UP, r * 0.5f)), Vector3Scale(d, r * 0.7f));
        AddTube(mb, p0, Vector3Add(p0, Vector3Scale(d, r * 0.9f)), r * 0.08f, 0.002f, 3, body, Shade(body, 1.3f), body, CAP_NONE);
    }
}
// Sea cucumber - in Monterey the pink "sea pig" (Scotoplanes) that walks the mud on little legs
static void AddSeaCucumber(MeshBuilder& mb, Rng& rng, Vector3 c, float len, Color col) {
    float a = rng.r(0, 2.0f * PI);
    Vector3 dir = { cosf(a), 0, sinf(a) };
    AddBlob(mb, rng, Vector3Add(c, Vector3Scale(UP, len * 0.18f)), { len * 0.5f * fabsf(dir.x) + len * 0.18f, len * 0.18f, len * 0.5f * fabsf(dir.z) + len * 0.18f }, 3, 7, col, 0.15f, 0.1f);
    for (int i = 0; i < 6; i++) {
        float t = (i / 2) / 2.0f - 0.5f, sg = (i % 2) ? 1.0f : -1.0f;
        Vector3 side = { -dir.z, 0, dir.x };
        Vector3 p = Vector3Add(c, Vector3Add(Vector3Scale(dir, t * len * 0.7f), Vector3Scale(side, sg * len * 0.2f)));
        AddBlob(mb, rng, Vector3Add(p, Vector3Scale(UP, len * 0.05f)), { len * 0.05f, len * 0.07f, len * 0.05f }, 2, 4, Shade(col, 1.1f), 0.0f, 0.1f);
    }
}

// ---------------- Far, low-detail versions (seen from about 200 m out to 2 km) ----------------
// Each is a handful of big triangles with the same place, size and colours as the full-detail object.
static void FarSpire(MeshBuilder& mb, Vector3 base, float h, float r, Color col, float maxY = -0.8f) {   // 3-sided cone
    float top = fminf(base.y + h, maxY);
    if (top - base.y < 0.2f) return;
    Vector3 tip = { base.x, top, base.z };
    Color c0 = Shade(col, 0.75f);
    for (int k = 0; k < 3; k++) {
        float a0 = 2.0944f * k, a1 = 2.0944f * (k + 1);
        Vector3 p0 = { base.x + cosf(a0) * r, base.y - 0.1f, base.z + sinf(a0) * r };
        Vector3 p1 = { base.x + cosf(a1) * r, base.y - 0.1f, base.z + sinf(a1) * r };
        mb.tri(p0, p1, tip, c0, c0, col, Vector3Subtract(Vector3Lerp(p0, p1, 0.5f), base));
    }
}
static void FarLump(MeshBuilder& mb, Vector3 c, float r, float h, Color col, float maxY = -0.8f) {    // rounded mound
    h = fminf(h, maxY - c.y);
    if (h < 0.1f) return;
    const int SIDES = 5;
    Vector3 top = { c.x, c.y + h, c.z }, ring[SIDES];
    for (int k = 0; k < SIDES; k++) {
        float a = 2.0f * PI * k / SIDES;
        ring[k] = { c.x + cosf(a) * r, c.y + h * 0.45f, c.z + sinf(a) * r };
    }
    for (int k = 0; k < SIDES; k++) {
        Vector3 a = ring[k], b = ring[(k + 1) % SIDES];
        Vector3 a0 = { c.x + (a.x - c.x) * 0.85f, c.y - 0.15f, c.z + (a.z - c.z) * 0.85f };
        Vector3 b0 = { c.x + (b.x - c.x) * 0.85f, c.y - 0.15f, c.z + (b.z - c.z) * 0.85f };
        mb.triIn(a, b, top, col, c);                      // cap
        mb.triIn(a0, b0, b, Shade(col, 0.85f), { c.x, c.y + h * 0.3f, c.z });   // skirt down to the ground
        mb.triIn(a0, b, a, Shade(col, 0.85f), { c.x, c.y + h * 0.3f, c.z });
    }
}
// Sargassum: three fronds, each a bent strip
static void FarSargassum(MeshBuilder& mb, Rng& rng, Vector3 base, float h) {
    Color col = ToColor({ 0.50f, 0.45f, 0.16f });
    for (int fr = 0; fr < 3; fr++) {
        float ang = rng.r(0, 2.0f * PI), fh = h * rng.r(0.7f, 1.0f);
        Vector3 lean = { cosf(ang) * 0.2f, 0, sinf(ang) * 0.2f }, side = { -sinf(ang) * 0.45f, 0, cosf(ang) * 0.45f };
        Vector3 mid = Vector3Add(base, Vector3Add(Vector3Scale(UP, fh * 0.5f), Vector3Scale(lean, fh * 0.25f)));
        Vector3 tip = Vector3Add(base, Vector3Add(Vector3Scale(UP, fh), Vector3Scale(lean, fh)));
        Color c0 = WithTallSway(Shade(col, 0.8f), 0.0f), c1 = WithTallSway(col, 0.5f), c2 = WithTallSway(Shade(col, 1.1f), 1.0f);
        Vector3 n = { cosf(ang), 0, sinf(ang) };
        mb.tri(Vector3Add(base, side), Vector3Subtract(base, side), Vector3Subtract(mid, side), c0, c0, c1, n);
        mb.tri(Vector3Add(base, side), Vector3Subtract(mid, side), Vector3Add(mid, side), c0, c1, c1, n);
        mb.tri(Vector3Add(mid, side), Vector3Subtract(mid, side), tip, c1, c1, c2, n);
    }
}
static void FarCoralCluster(MeshBuilder& mb, Rng& rng, const GroundSampler& gs, float cx, float cz, float S) {
    float back = rng.r(0, 2.0f * PI);
    Vector3 bdir = { cosf(back), 0, sinf(back) };
    FarLump(mb, { cx + bdir.x * 0.4f * S, gs.at(cx + bdir.x * 0.4f * S, cz + bdir.z * 0.4f * S), cz + bdir.z * 0.4f * S },
            0.9f * S, 0.9f * S, PastelColor(rng));
    for (int i = 0; i < 2; i++) {                        // the vase / branching corals standing up out of it
        float a = back + (i == 0 ? 0.7f : -0.7f), off = 0.5f * S;
        float bx = cx + cosf(a) * off, bz = cz + sinf(a) * off;
        FarSpire(mb, { bx, gs.at(bx, bz), bz }, 1.4f * S, 0.35f * S, CoralColor(rng));
    }
    float bx = cx - bdir.x * 0.6f * S, bz = cz - bdir.z * 0.6f * S;   // tube coral in front
    FarLump(mb, { bx, gs.at(bx, bz), bz }, 0.4f * S, 0.9f * S, CoralColor(rng));
}

// ---------------- One 40 x 40 m chunk of seabed life ----------------
// Every object's place and size come from a random stream of its own kind, and its shape from its own seed.
// So the full-detail chunk (near you) and the low-detail far version put the same things in the same places.
// far = build the low-detail version (small things like seagrass and sea stars are left out).
// minSize (far only) = also leave out anything smaller than this many metres: from far enough away it would be
// smaller than a pixel and just flicker.
enum DeepKind { DK_BUBBLEGUM, DK_BAMBOO, DK_SPONGE, DK_ANEMONE, DK_SOFT };
static void AddDeepGarden(MeshBuilder& mb, int loc, const GroundSampler& gs, int cx, int cz, bool far, float minSize, std::vector<Obstacle>* obs) {
    const float MIN_DEPTH = 40.0f;                        // anything deeper than 40 m
    const int CELLS = 6;
    const float CELL = CHUNK / CELLS;
    float x0 = cx * CHUNK, z0 = cz * CHUNK;
    Rng rng(HashCell(cx, cz) ^ 0x2A11u);
    for (int j = 0; j < CELLS; j++)                       // corals, sponges and anemones grow in patchy "gardens"
        for (int i = 0; i < CELLS; i++) {
            float x = x0 + (i + rng.r(0.15f, 0.85f)) * CELL, z = z0 + (j + rng.r(0.15f, 0.85f)) * CELL;
            float t = rng.f(), roll = rng.f(), u = rng.f();
            uint32_t seed = rng.next();
            float h = gs.at(x, z) - 0.05f;
            float garden = SmoothStepF(0.45f, 0.62f, Fbm2(x * 0.02f + 13.0f, z * 0.02f + 71.0f, 3));
            if (-h < MIN_DEPTH || roll > 0.15f + 0.75f * garden) continue;
            DeepKind kind;
            float size;
            if (loc == 1) {      // Monterey canyon
                if (t < 0.25f)      { kind = DK_BUBBLEGUM; size = Lerp(1.5f, 3.5f, u); }
                else if (t < 0.45f) { kind = DK_BAMBOO;    size = Lerp(1.5f, 3.0f, u); }
                else if (t < 0.65f) { kind = DK_SPONGE;    size = Lerp(0.6f, 1.6f, u); }
                else if (t < 0.85f) { kind = DK_ANEMONE;   size = Lerp(0.3f, 0.8f, u); }
                else                { kind = DK_SOFT;      size = Lerp(0.4f, 0.9f, u); }
            } else {             // Arctic
                if (t < 0.30f)      { kind = DK_SOFT;      size = Lerp(0.4f, 0.9f, u); }
                else if (t < 0.55f) { kind = DK_SPONGE;    size = Lerp(0.6f, 1.6f, u); }
                else if (t < 0.75f) { kind = DK_ANEMONE;   size = Lerp(0.3f, 0.8f, u); }
                else if (t < 0.92f) { kind = DK_BUBBLEGUM; size = Lerp(1.5f, 3.0f, u); }
                else                { kind = DK_BAMBOO;    size = Lerp(1.2f, 2.5f, u); }
            }
            if (far && size * (kind == DK_ANEMONE ? 1.3f : 1.0f) < minSize) continue;
            Vector3 b = { x, h, z };
            Rng ir(seed);
            if (!far) {
                switch (kind) {
                    case DK_BUBBLEGUM: AddBubblegumCoral(mb, ir, b, size); break;
                    case DK_BAMBOO:    AddBambooCoral(mb, ir, b, size); break;
                    case DK_SPONGE:    AddSponge(mb, ir, b, size); break;
                    case DK_ANEMONE:   AddAnemone(mb, ir, b, size); break;
                    case DK_SOFT:      AddSoftCoral(mb, ir, b, size); break;
                }
            } else {             // the first random number of each builder is its colour, so the colours match
                switch (kind) {
                    case DK_BUBBLEGUM: FarSpire(mb, b, size * 1.1f, size * 0.45f, ToColor(Mix3({ 0.95f, 0.42f, 0.52f }, { 0.85f, 0.25f, 0.30f }, ir.f())), -5.0f); break;
                    case DK_BAMBOO:    FarSpire(mb, b, size * 1.2f, size * 0.25f, ToColor(Mix3({ 0.93f, 0.90f, 0.82f }, { 0.85f, 0.80f, 0.68f }, ir.f())), -5.0f); break;
                    case DK_SPONGE:    FarLump(mb, b, size * 0.32f, size, ToColor(Mix3({ 0.92f, 0.88f, 0.72f }, { 0.95f, 0.80f, 0.55f }, ir.f())), -5.0f); break;
                    case DK_ANEMONE:   FarLump(mb, b, size * 0.4f, size * 1.3f, ir.f() < 0.6f ? ToColor({ 0.95f, 0.94f, 0.90f }) : ToColor({ 1.0f, 0.60f, 0.35f }), -5.0f); break;
                    case DK_SOFT:      FarLump(mb, b, size * 0.4f, size, ToColor(Mix3({ 0.92f, 0.35f, 0.38f }, { 1.0f, 0.55f, 0.55f }, ir.f())), -5.0f); break;
                }
            }
            if (obs && size > 1.0f) obs->push_back({ x, z, size * 0.5f, h + size });
        }
    Rng pr(HashCell(cx, cz) ^ 0x3B22u);
    for (int k = 0; k < 25; k++) {                        // sea pens on the soft mud between the gardens
        float x = x0 + pr.f() * CHUNK, z = z0 + pr.f() * CHUNK;
        float roll = pr.f(), size = pr.r(0.6f, 2.0f);
        uint32_t seed = pr.next();
        float m = SmoothStepF(0.48f, 0.6f, Fbm2(x * 0.03f + 5.0f, z * 0.03f + 44.0f, 3));
        float h = gs.at(x, z) - 0.05f;
        if (-h < MIN_DEPTH || roll > m) continue;
        Rng ir(seed);
        if (!far) AddSeaPen(mb, ir, { x, h, z }, size);
        else if (size > fmaxf(1.0f, minSize)) {
            static const Vector3 pal[3] = { { 1.0f, 0.55f, 0.25f }, { 0.95f, 0.92f, 0.85f }, { 0.62f, 0.38f, 0.72f } };
            FarSpire(mb, { x, h, z }, size, size * 0.15f, ToColor(pal[ir.i(0, 2)]), -5.0f);
        }
    }
    Rng br(HashCell(cx, cz) ^ 0x4C33u);
    for (int k = 0; k < 45; k++) {                        // things lying on the bottom
        float x = x0 + br.f() * CHUNK, z = z0 + br.f() * CHUNK, t = br.f();
        uint32_t seed = br.next();
        float h = gs.at(x, z);
        if (-h < MIN_DEPTH) continue;
        Vector3 c = { x, h, z };
        Rng ir(seed);
        if (t < 0.25f) {                                  // sea stars
            if (far) continue;
            static const Vector3 starCol[4] = { { 1.0f, 0.45f, 0.15f }, { 0.85f, 0.20f, 0.20f }, { 0.60f, 0.30f, 0.65f }, { 0.95f, 0.70f, 0.30f } };
            float r = ir.r(0.15f, 0.35f);
            Color col = ToColor(starCol[ir.i(0, 3)]);
            AddSeaStar(mb, ir, c, r, col);
        } else if (t < (loc == 2 ? 0.60f : 0.40f)) {      // brittle stars (they carpet the Arctic bottom)
            if (far) continue;
            float r = ir.r(0.15f, 0.3f);
            Color col = ToColor(Mix3({ 0.62f, 0.58f, 0.52f }, { 0.75f, 0.60f, 0.55f }, ir.f()));
            AddSeaStar(mb, ir, c, r, col, 5, 0.08f);
        } else if (t < 0.72f) {
            if (far) continue;
            AddUrchin(mb, ir, c, ir.r(0.08f, 0.15f));
        } else if (t < 0.88f) {
            if (far) continue;
            float len = ir.r(0.3f, 0.55f);
            AddSeaCucumber(mb, ir, c, len, loc == 1 ? ToColor({ 0.95f, 0.70f, 0.75f }) : ToColor({ 0.80f, 0.50f, 0.30f }));
        } else {                                          // rocks (in the Arctic: stones dropped by melting icebergs)
            Vector3 rad = { ir.r(0.3f, 0.9f), ir.r(0.2f, 0.5f), ir.r(0.3f, 0.9f) };
            Color col = ToColor(Mix3({ 0.42f, 0.40f, 0.38f }, { 0.30f, 0.30f, 0.32f }, ir.f()));
            if (!far) AddBlob(mb, ir, c, rad, 3, 6, col, 0.3f, 0.15f);
            else if (rad.x + rad.z >= minSize) FarLump(mb, c, 0.5f * (rad.x + rad.z), rad.y, col, -5.0f);
        }
    }
}

static void FillSeabedChunk(MeshBuilder& mb, int loc, const GroundSampler& gs, int cx, int cz, bool far, float minSize, std::vector<Obstacle>* obs) {
    float x0 = cx * CHUNK, z0 = cz * CHUNK;
    if (loc == 1) {   // Monterey: kelp forests. Kelp needs sunlight, so it only grows on the shallow shelf (4-35 m)
        const int CELLS = 8;
        const float CELL = CHUNK / CELLS;
        Rng rng(HashCell(cx, cz) ^ 0x1D44u);
        for (int j = 0; j < CELLS; j++)
            for (int i = 0; i < CELLS; i++) {
                float x = x0 + (i + rng.r(0.15f, 0.85f)) * CELL, z = z0 + (j + rng.r(0.15f, 0.85f)) * CELL;
                float roll = rng.f(), tall = rng.r(100.0f, 500.0f);
                uint32_t seed = rng.next();
                float h = gs.at(x, z);
                float m = SmoothStepF(0.40f, 0.55f, Fbm2(x * 0.008f + 7.0f, z * 0.008f - 3.0f, 3));
                if (-h < 4.0f) continue;
                float maxH;
                if (-h <= 35.0f) { if (roll >= 0.75f * m) continue; maxH = 1e9f; }   // shelf: up to the surface
                else             { if (roll >= 0.12f * m) continue; maxH = tall; }   // deep: 100-500 m giants
                Rng ir(seed);
                AddKelp(mb, ir, { x, h - 0.05f, z }, maxH, !far ? 0 : minSize > 0.0f ? 2 : 1);
            }
    }
    if (loc == 1 || loc == 2) {   // deep-sea gardens on the canyon floor / Arctic bottom
        AddDeepGarden(mb, loc, gs, cx, cz, far, minSize, obs);
        return;
    }

    const int CELLS = 3;                         // big coral clusters on a jittered ~13 m grid
    const float CELL = CHUNK / CELLS;
    Rng cr(HashCell(cx, cz) ^ 0x5E55u);
    for (int j = 0; j < CELLS; j++)
        for (int i = 0; i < CELLS; i++) {
            float x = x0 + (i + cr.r(0.2f, 0.8f)) * CELL, z = z0 + (j + cr.r(0.2f, 0.8f)) * CELL;
            float roll = cr.f(), sz = cr.r(0.7f, 1.7f);
            uint32_t seed = cr.next();
            float h = gs.at(x, z);
            if (h > -2.2f || roll > 0.85f * ReefCoralDensity(x, z)) continue;
            float S = fminf(sz * CORAL_SCALE, (-0.8f - h) / 2.6f);
            if (S < 0.35f || (far && 2.5f * S < minSize)) continue;
            Rng ir(seed);
            if (far) FarCoralCluster(mb, ir, gs, x, z, S);
            else     AddCoralCluster(mb, ir, gs, x, z, h, S, obs);
        }
    Rng sr(HashCell(cx, cz) ^ 0x6F66u);
    for (int k = 0; k < 14; k++) {   // single corals scattered over the sand
        float x = x0 + sr.f() * CHUNK, z = z0 + sr.f() * CHUNK;
        float roll = sr.f(), t = sr.f(), sz = sr.f();
        uint32_t seed = sr.next();
        float h = gs.at(x, z) - 0.1f;
        if (h > -2.0f || roll > 0.15f + 0.5f * ReefCoralDensity(x, z)) continue;
        Rng ir(seed);
        Color c = CoralColor(ir);
        float room = -0.8f - h;
        if (t < 0.45f) {
            float r = fminf(Lerp(0.2f, 0.45f, sz) * CORAL_SCALE, room);
            if (far) { if (2.0f * r >= minSize) FarLump(mb, { x, h, z }, r, 0.8f * r, c); }
            else { AddDomeCoral(mb, ir, { x, h, z }, r, c); if (obs) obs->push_back({ x, z, r, h + 0.8f * r }); }
        } else if (t < 0.75f) {
            float len = fminf(Lerp(0.25f, 0.4f, sz) * CORAL_SCALE, room / 2.5f);
            if (far) { if (2.5f * len >= minSize) FarSpire(mb, { x, h, z }, 2.5f * len, 0.7f * len, c); }
            else {
                AddBranch(mb, ir, { x, h - 0.05f, z }, UP, len, 0.06f * CORAL_SCALE, 2, c, Shade(c, 1.25f), -0.8f);
                if (obs) obs->push_back({ x, z, len * 1.2f, fminf(h + 2.5f * len, -0.8f) });
            }
        } else {
            float S = fminf(Lerp(0.4f, 0.7f, sz) * CORAL_SCALE, room);
            if (far) { if (S >= minSize) FarLump(mb, { x, h, z }, 0.5f * S, S, c); }
            else { AddTubeCoral(mb, ir, { x, h, z }, S, c, -0.8f); if (obs) obs->push_back({ x, z, 0.5f * S, h + S }); }
        }
    }
    if (!far) {                      // seagrass meadows (too fine to see from far away; the sand there is tinted green)
        Rng gr(HashCell(cx, cz) ^ 0x7A77u);
        for (int k = 0; k < 700; k++) {
            float x = x0 + gr.f() * CHUNK, z = z0 + gr.f() * CHUNK;
            float g = ReefSeagrassMask(x, z) * (1.0f - 0.8f * ReefCoralDensity(x, z));
            if (gr.f() > g) continue;
            float h = gs.at(x, z);
            if (h > -1.0f) continue;
            Color col = ToColor(Mix3({ 0.25f, 0.55f, 0.22f }, { 0.45f, 0.70f, 0.30f }, gr.f()));
            int n = gr.i(3, 6);
            for (int b = 0; b < n; b++) {
                float a = gr.r(0, 2.0f * PI);
                float bx = x + gr.r(-0.3f, 0.3f), bz = z + gr.r(-0.3f, 0.3f);
                Vector3 base = { bx, gs.at(bx, bz) - 0.05f, bz };
                AddBlade(mb, base, fminf(gr.r(0.4f, 1.1f), -h - 0.5f), gr.r(0.03f, 0.06f), { cosf(a), 0, sinf(a) }, col);
            }
        }
    }
    Rng qr(HashCell(cx, cz) ^ 0x8B88u);
    for (int k = 0; k < 30; k++) {   // patches of tall seaweed on the sandy lagoon floor
        float x = x0 + qr.f() * CHUNK, z = z0 + qr.f() * CHUNK;
        float roll = qr.f(), hh = qr.r(6.0f, 25.0f);
        uint32_t seed = qr.next();
        float m = SmoothStepF(0.52f, 0.64f, Fbm2(x * 0.015f + 90.0f, z * 0.015f + 11.0f, 3)) * (1.0f - ReefCoralDensity(x, z));
        if (roll > m) continue;
        float h = gs.at(x, z);
        if (h > -2.5f) continue;
        Rng ir(seed);
        Vector3 base = { x, h - 0.05f, z };
        float height = fminf(hh, -h - 0.8f);                // up to just under the surface
        if (far) FarSargassum(mb, ir, base, height);
        else     AddSargassum(mb, ir, base, height);
    }
}
static CoralChunk BuildSeabedChunk(int loc, const GroundSampler& gs, int cx, int cz) {
    CoralChunk ch = {};
    ch.cx = cx; ch.cz = cz;
    MeshBuilder mb;
    FillSeabedChunk(mb, loc, gs, cx, cz, false, 0.0f, &ch.obs);
    if (!mb.empty()) ch.mesh = mb.build();
    return ch;
}
static bool HasChunk(const World& w, int cx, int cz) {
    for (const CoralChunk& c : w.chunks) if (c.cx == cx && c.cz == cz) return true;
    return false;
}
// Builds the nearest missing chunks (up to maxBuild per call) and drops far ones
static void UpdateCoralChunks(World& w, int maxBuild) {
    // reef: coral + seaweed; Monterey: kelp on the shelf + deep-sea gardens; Arctic: deep-sea gardens
    int ccx = (int)floorf(w.pos.x / CHUNK), ccz = (int)floorf(w.pos.z / CHUNK);
    for (size_t i = 0; i < w.chunks.size();) {
        CoralChunk& c = w.chunks[i];
        if (abs(c.cx - ccx) > ChunkRange(w.loc) + 1 || abs(c.cz - ccz) > ChunkRange(w.loc) + 1) {
            if (c.mesh.vertexCount > 0) UnloadMesh(c.mesh);
            w.chunks[i] = w.chunks.back();
            w.chunks.pop_back();
        } else i++;
    }
    int R = ChunkRange(w.loc);
    float lim = (R + 0.5f) * (R + 0.5f);
    for (int built = 0; built < maxBuild; built++) {
        int bx = 0, bz = 0; float best = 1e9f;
        for (int dz = -R; dz <= R; dz++)
            for (int dx = -R; dx <= R; dx++) {
                float d2 = (float)(dx * dx + dz * dz);
                if (d2 > lim || d2 >= best || HasChunk(w, ccx + dx, ccz + dz)) continue;
                best = d2; bx = ccx + dx; bz = ccz + dz;
            }
        if (best > 1e8f) break;
        w.chunks.push_back(BuildSeabedChunk(w.loc, w.ground, bx, bz));
    }
}

// ---------------- Far seabed: 200 m tiles, out to 2 km ----------------
// Out past the full-detail chunks, the seabed life is drawn from 200 x 200 m tiles of low-detail objects,
// one draw call per tile. A tile close to you is also kept as 25 separate chunk meshes, so each 40 m square
// can switch to full detail on its own once its full-detail chunk is built - nothing ever blinks out.
static long long CellKey(int x, int z) { return ((long long)x << 32) ^ (long long)(uint32_t)z; }
static int FloorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
static float TileDist(const World& w, int tx, int tz) {    // flat distance from you to the nearest point of a tile
    float x0 = tx * TILE, z0 = tz * TILE;
    float dx = fmaxf(fmaxf(x0 - w.pos.x, w.pos.x - (x0 + TILE)), 0.0f);
    float dz = fmaxf(fmaxf(z0 - w.pos.z, w.pos.z - (z0 + TILE)), 0.0f);
    return hypotf(dx, dz);
}
static float SplitDist(int loc) { return (ChunkRange(loc) + 0.5f) * CHUNK + 30.0f; }   // just past the full-detail chunks
static void SplitFarTile(int loc, const GroundSampler& gs, FarTile& t) {
    t.split = true;
    if (t.merged.vertexCount == 0) return;               // nothing in it
    t.sub.assign(TILE_CHUNKS * TILE_CHUNKS, Mesh{});
    for (int j = 0; j < TILE_CHUNKS; j++)
        for (int i = 0; i < TILE_CHUNKS; i++) {
            MeshBuilder mb;
            FillSeabedChunk(mb, loc, gs, t.tx * TILE_CHUNKS + i, t.tz * TILE_CHUNKS + j, true, 0.0f, nullptr);
            if (!mb.empty()) t.sub[j * TILE_CHUNKS + i] = mb.build();
        }
}
static void UnsplitFarTile(FarTile& t) {
    for (Mesh& m : t.sub) if (m.vertexCount > 0) UnloadMesh(m);
    t.sub.clear();
    t.split = false;
}
static int FarLevel(float d) { return d < FAR_LEVEL_DIST[0] ? 0 : d < FAR_LEVEL_DIST[1] ? 1 : 2; }
static FarTile BuildFarTile(int loc, const GroundSampler& gs, int tx, int tz, int level) {
    FarTile t = {};
    t.tx = tx; t.tz = tz; t.level = level;
    MeshBuilder mb;
    for (int j = 0; j < TILE_CHUNKS; j++)
        for (int i = 0; i < TILE_CHUNKS; i++) FillSeabedChunk(mb, loc, gs, tx * TILE_CHUNKS + i, tz * TILE_CHUNKS + j, true, FAR_MIN_SIZE[level], nullptr);
    if (!mb.empty()) {
        Vector3 lo = mb.P[0], hi = mb.P[0];
        for (const Vector3& p : mb.P) { lo = Vector3Min(lo, p); hi = Vector3Max(hi, p); }
        t.centre = Vector3Scale(Vector3Add(lo, hi), 0.5f);
        t.radius = 0.5f * Vector3Distance(lo, hi) + 4.0f;   // + room for the sway
        t.merged = mb.build();
    }
    return t;
}
static void UnloadFarTile(FarTile& t) {
    UnsplitFarTile(t);
    if (t.merged.vertexCount > 0) UnloadMesh(t.merged);
    t.merged = Mesh{};
}
// Builds the nearest missing tiles (up to maxBuild per call), drops ones out past 2 km
static void UpdateFarTiles(World& w, int maxBuild) {
    float splitIn = SplitDist(w.loc), splitOut = splitIn + 60.0f;
    int rebuilt = 0;
    for (size_t i = 0; i < w.tiles.size();) {
        FarTile& t = w.tiles[i];
        float d = TileDist(w, t.tx, t.tz);
        if (d > VIEW_DIST + 250.0f) {
            w.tileKeys.erase(CellKey(t.tx, t.tz));
            UnloadFarTile(t);
            w.tiles[i] = w.tiles.back();
            w.tiles.pop_back();
            continue;
        }
        int want = FarLevel(d), wantAway = FarLevel(d - 100.0f);      // 100 m of slack so tiles don't flip back and forth
        if (want < t.level || wantAway > t.level) {                   // rebuild with more (or less) detail
            if (rebuilt < maxBuild) {
                bool wasSplit = t.split;
                UnloadFarTile(t);
                t = BuildFarTile(w.loc, w.ground, t.tx, t.tz, want);
                if (wasSplit) SplitFarTile(w.loc, w.ground, t);
                rebuilt++;
            }
        }
        if (!t.split && d < splitIn) SplitFarTile(w.loc, w.ground, t);
        else if (t.split && d > splitOut) UnsplitFarTile(t);
        i++;
    }
    int ptx = (int)floorf(w.pos.x / TILE), ptz = (int)floorf(w.pos.z / TILE);
    int R = (int)ceilf(VIEW_DIST / TILE) + 1;
    for (int built = 0; built < maxBuild; built++) {
        int bx = 0, bz = 0; float best = 1e9f;
        for (int dz = -R; dz <= R; dz++)
            for (int dx = -R; dx <= R; dx++) {
                float d = TileDist(w, ptx + dx, ptz + dz);
                if (d > VIEW_DIST || d >= best || w.tileKeys.count(CellKey(ptx + dx, ptz + dz))) continue;
                best = d; bx = ptx + dx; bz = ptz + dz;
            }
        if (best > 1e8f) break;
        FarTile t = BuildFarTile(w.loc, w.ground, bx, bz, FarLevel(best));
        if (best < splitIn) SplitFarTile(w.loc, w.ground, t);
        w.tiles.push_back(t);
        w.tileKeys.insert(CellKey(bx, bz));
    }
}
// ---------------- Islands: plants + animals ----------------
// Walks out from the island centre along angle 'a' to the first point at beach height
static bool FindBeachSpot(const ReefIsland& I, float a, float lo, float hi, Vector3* out, Vector3* seaward) {
    Vector3 dir = { cosf(a), 0, sinf(a) };
    for (float d = 0.3f * I.r; d < 1.4f * I.r; d += 1.0f) {
        float x = I.x + dir.x * d, z = I.z + dir.z * d, h = ReefHeight(x, z);
        if (h < hi && h > lo) { *out = { x, h, z }; *seaward = dir; return true; }
        if (h < lo) return false;
    }
    return false;
}

static void BuildReefIslands(World& w) {
    for (int k = 0; k < REEF_ISLAND_COUNT; k++) {
        const ReefIsland& I = REEF_ISLANDS[k];
        Rng rng(1000 + k);
        bool close = (k == 0);
        // Animals: turtles + crabs on the beach, seabirds circling overhead
        int nT = I.cay ? 10 : 4, nC = close ? 16 : I.cay ? 8 : 4, nB = 8 + (int)(I.r / 50.0f);
        for (int i = 0; i < nT * 4 && (int)w.turtles.size() < 100; i++) {
            Vector3 p, s;
            if (FindBeachSpot(I, rng.r(0, 2.0f * PI), 0.4f, 1.6f, &p, &s)) { w.turtles.push_back({ p, s, rng.r(0, 100) }); if (--nT <= 0) break; }
        }
        for (int i = 0; i < nC * 4; i++) {
            Vector3 p, s;
            if (FindBeachSpot(I, rng.r(0, 2.0f * PI), 0.15f, 1.0f, &p, &s)) { w.crabs.push_back({ p, s, rng.r(0, 100) }); if (--nC <= 0) break; }
        }
        for (int i = 0; i < nB; i++) {
            float R = I.r * rng.r(0.3f, 0.9f) + 20.0f;
            float alt = (I.cay ? 12.0f : I.peak * 0.6f) + rng.r(8.0f, 40.0f);
            w.birds.push_back({ { I.x, 0, I.z }, R, alt, rng.r(8.0f, 13.0f) * (rng.f() < 0.5f ? -1.0f : 1.0f), rng.r(0, 2.0f * PI), rng.r(0, 100) });
        }
    }
    w.turtleMesh = BuildTurtleMesh();
    w.crabMesh   = BuildCrabMesh();
    w.birdBody   = BuildBirdBodyMesh();
    w.birdWing   = BuildBirdWingMesh();
}

// ---------------- Land tile manager ----------------
static void UnloadParts(std::vector<Mesh>& v) { for (Mesh& m : v) if (m.vertexCount > 0) UnloadMesh(m); v.clear(); }
static float RectDist(float px, float pz, float x0, float z0, float size) {   // flat distance from a point to a square
    float dx = fmaxf(fmaxf(x0 - px, px - (x0 + size)), 0.0f), dz = fmaxf(fmaxf(z0 - pz, pz - (z0 + size)), 0.0f);
    return hypotf(dx, dz);
}
// Which 128 m squares have something on them (land, or a pier)
static void FindLandTiles(World& w) {
    int loc = w.loc;
    std::vector<std::pair<int, int>> cand;
    std::unordered_set<long long> seen;
    for (const LandRegion& R : LandRegions(loc)) {
        int ax = (int)floorf((R.cx - R.hx) / LAND_TILE), bx = (int)floorf((R.cx + R.hx) / LAND_TILE);
        int az = (int)floorf((R.cz - R.hz) / LAND_TILE), bz = (int)floorf((R.cz + R.hz) / LAND_TILE);
        for (int tz = az; tz <= bz; tz++)
            for (int tx = ax; tx <= bx; tx++)
                if (seen.insert(((long long)tx << 32) ^ (uint32_t)tz).second) cand.push_back({ tx, tz });
    }
    for (const Pier& p : GetSettlements(loc).piers)
        for (float t = 0; t <= 1.0f; t += 0.02f) {
            Vector3 q = Vector3Lerp(p.a, p.b, t);
            int tx = (int)floorf(q.x / LAND_TILE), tz = (int)floorf(q.z / LAND_TILE);
            if (seen.insert(((long long)tx << 32) ^ (uint32_t)tz).second) cand.push_back({ tx, tz });
        }
    std::vector<char> keep(cand.size(), 0);
    const Settlements& S = GetSettlements(loc);
    ParallelFor((int)cand.size(), [&](int i) {
        float x0 = cand[i].first * LAND_TILE, z0 = cand[i].second * LAND_TILE;
        for (int j = 0; j <= 8 && !keep[i]; j++)
            for (int k = 0; k <= 8 && !keep[i]; k++)
                if (LocationHeight(loc, x0 + k * 16.0f, z0 + j * 16.0f) > 0.4f) keep[i] = 1;
        for (const Pier& p : S.piers)
            for (float t = 0; t <= 1.0f && !keep[i]; t += 0.02f) {
                Vector3 q = Vector3Lerp(p.a, p.b, t);
                if (q.x >= x0 && q.x < x0 + LAND_TILE && q.z >= z0 && q.z < z0 + LAND_TILE) keep[i] = 1;
            }
    });
    std::unordered_map<long long, int> superIdx;
    for (size_t i = 0; i < cand.size(); i++) {
        if (!keep[i]) continue;
        LandTile t;
        t.tx = cand[i].first; t.tz = cand[i].second;
        int sx = FloorDiv(t.tx, SUPER_N), sz = FloorDiv(t.tz, SUPER_N);
        long long key = ((long long)sx << 32) ^ (uint32_t)sz;
        auto it = superIdx.find(key);
        if (it == superIdx.end()) {
            LandSuper s; s.sx = sx; s.sz = sz;
            it = superIdx.emplace(key, (int)w.landSupers.size()).first;
            w.landSupers.push_back(s);
        }
        w.landSupers[it->second].tiles.push_back((int)w.landTiles.size());
        w.landTiles.push_back(t);
    }
}
static std::vector<Mesh> UploadParts(const LandResult& r) {
    std::vector<Mesh> v;
    for (const MeshBuilder& p : r.parts) v.push_back(p.build());
    return v;
}
static void SetBounds(Vector3* centre, float* radius, const LandResult& r) {
    *centre = Vector3Scale(Vector3Add(r.lo, r.hi), 0.5f);
    *radius = 0.5f * Vector3Distance(r.lo, r.hi) + 2.0f;
}
// Builds the far-away version of everything, plus detailed versions around where you start
static void BuildLand(World& w) {
    FindLandTiles(w);
    std::vector<LandResult> far(w.landSupers.size());
    ParallelFor((int)w.landSupers.size(), [&](int i) {
        std::vector<std::pair<int, int>> tl;
        for (int t : w.landSupers[i].tiles) tl.push_back({ w.landTiles[t].tx, w.landTiles[t].tz });
        far[i] = GenLandResult(w.loc, &w.ground, tl, 2);
    });
    for (size_t i = 0; i < w.landSupers.size(); i++) {
        w.landSupers[i].far = UploadParts(far[i]);
        if (far[i].any) SetBounds(&w.landSupers[i].centre, &w.landSupers[i].radius, far[i]);
        else { w.landSupers[i].centre = { (w.landSupers[i].sx + 0.5f) * LAND_TILE * SUPER_N, 0, (w.landSupers[i].sz + 0.5f) * LAND_TILE * SUPER_N }; w.landSupers[i].radius = LAND_TILE * SUPER_N; }
    }
    // medium + full detail near you, right away (so nothing pops in on the first frames)
    std::vector<std::pair<int, int>> need;            // (tile, lod)
    for (LandSuper& s : w.landSupers) {
        if (RectDist(w.pos.x, w.pos.z, s.sx * LAND_TILE * SUPER_N, s.sz * LAND_TILE * SUPER_N, LAND_TILE * SUPER_N) > LOD1_DIST) continue;
        s.split = true;
        for (int t : s.tiles) {
            need.push_back({ t, 1 });
            if (RectDist(w.pos.x, w.pos.z, w.landTiles[t].tx * LAND_TILE, w.landTiles[t].tz * LAND_TILE, LAND_TILE) < LOD0_DIST) need.push_back({ t, 0 });
        }
    }
    std::vector<LandResult> res(need.size());
    ParallelFor((int)need.size(), [&](int i) {
        const LandTile& t = w.landTiles[need[i].first];
        res[i] = GenLandResult(w.loc, &w.ground, { { t.tx, t.tz } }, need[i].second);
    });
    for (size_t i = 0; i < need.size(); i++) {
        LandTile& t = w.landTiles[need[i].first];
        if (need[i].second == 0) { t.lod0 = UploadParts(res[i]); t.has0 = true; t.obs = res[i].obs; }
        else                     { t.lod1 = UploadParts(res[i]); t.has1 = true; }
        if (res[i].any) SetBounds(&t.centre, &t.radius, res[i]);
    }
}
// Every frame: start building detail that's now needed, upload finished work, drop detail that's far away
static void UpdateLand(World& w) {
    const int MAX_JOBS = std::max(1, std::min(4, (int)std::thread::hardware_concurrency() - 1));
    // finished jobs -> upload queue
    for (size_t i = 0; i < w.landJobs.size();) {
        if (w.landJobs[i].fut.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            LandUpload up;
            up.tile = w.landJobs[i].tile; up.lod = w.landJobs[i].lod; up.res = w.landJobs[i].fut.get(); up.next = 0;
            w.landUploads.push_back(std::move(up));
            w.landJobs[i] = std::move(w.landJobs.back()); w.landJobs.pop_back();
        } else i++;
    }
    // upload a limited amount per frame (big uploads would make the frame stutter)
    size_t budget = 150000;
    while (!w.landUploads.empty() && budget > 0) {
        LandUpload& up = w.landUploads.front();
        LandTile& t = w.landTiles[up.tile];
        std::vector<Mesh>& dst = up.lod == 0 ? t.pending0 : t.pending1;
        while (up.next < up.res.parts.size() && budget > 0) {
            size_t tris = up.res.parts[up.next].triangles();
            dst.push_back(up.res.parts[up.next].build());
            up.res.parts[up.next] = MeshBuilder();
            up.next++;
            budget = tris >= budget ? 0 : budget - tris;
        }
        if (up.next < up.res.parts.size()) break;
        if (up.lod == 0) { UnloadParts(t.lod0); t.lod0 = std::move(t.pending0); t.pending0.clear(); t.has0 = true; t.busy0 = false; t.obs = up.res.obs; }
        else             { UnloadParts(t.lod1); t.lod1 = std::move(t.pending1); t.pending1.clear(); t.has1 = true; t.busy1 = false; }
        if (up.res.any) SetBounds(&t.centre, &t.radius, up.res);
        w.landUploads.pop_front();
    }
    // what each square wants now
    struct Req { float d; int tile, lod; };
    std::vector<Req> reqs;
    for (LandSuper& s : w.landSupers) {
        float ds = RectDist(w.pos.x, w.pos.z, s.sx * LAND_TILE * SUPER_N, s.sz * LAND_TILE * SUPER_N, LAND_TILE * SUPER_N);
        if (ds < LOD1_DIST) {
            bool all = true;
            for (int ti : s.tiles) {
                LandTile& t = w.landTiles[ti];
                if (!t.has1) { all = false; if (!t.busy1) reqs.push_back({ ds, ti, 1 }); }
            }
            if (all) s.split = true;                     // switch only once every square has its medium version
        } else if (ds > LOD1_DIST + 150.0f && s.split) {
            s.split = false;
            for (int ti : s.tiles) {
                LandTile& t = w.landTiles[ti];
                if (!t.busy1) { UnloadParts(t.lod1); t.has1 = false; }
                if (!t.busy0) { UnloadParts(t.lod0); t.has0 = false; t.obs.clear(); }
            }
        }
        if (!s.split) {                                  // detail that arrived after you left
            if (ds > LOD1_DIST + 150.0f)
                for (int ti : s.tiles) {
                    LandTile& t = w.landTiles[ti];
                    if (t.has1 && !t.busy1) { UnloadParts(t.lod1); t.has1 = false; }
                    if (t.has0 && !t.busy0) { UnloadParts(t.lod0); t.has0 = false; t.obs.clear(); }
                }
            continue;
        }
        for (int ti : s.tiles) {
            LandTile& t = w.landTiles[ti];
            float dt = RectDist(w.pos.x, w.pos.z, t.tx * LAND_TILE, t.tz * LAND_TILE, LAND_TILE);
            if (dt < LOD0_DIST && !t.has0 && !t.busy0) reqs.push_back({ dt, ti, 0 });
            else if (dt > LOD0_DIST + 90.0f && t.has0 && !t.busy0) { UnloadParts(t.lod0); t.has0 = false; t.obs.clear(); }
        }
    }
    std::sort(reqs.begin(), reqs.end(), [](const Req& a, const Req& b) { return a.d < b.d; });
    for (const Req& r : reqs) {
        if ((int)w.landJobs.size() >= MAX_JOBS) break;
        LandTile& t = w.landTiles[r.tile];
        (r.lod == 0 ? t.busy0 : t.busy1) = true;
        LandJob j;
        j.tile = r.tile; j.lod = r.lod;
        int loc = w.loc, tx = t.tx, tz = t.tz, lod = r.lod;
        const GroundSampler* gs = &w.ground;
        j.fut = std::async(std::launch::async, [loc, gs, tx, tz, lod]() { return GenLandResult(loc, gs, { { tx, tz } }, lod); });
        w.landJobs.push_back(std::move(j));
    }
}
static bool SphereOnScreen(Vector3 c, float r, Vector3 camPos, Vector3 fwd, float halfDiag) {
    Vector3 to = Vector3Subtract(c, camPos);
    float dist = Vector3Length(to);
    if (dist <= r) return true;
    float ang = acosf(Clamp(Vector3DotProduct(to, fwd) / dist, -1.0f, 1.0f));
    return ang <= halfDiag + asinf(r / dist);
}

// ---------------- People and animals: where they live and how they wander ----------------
static bool InsideBuilding(const Settlements& S, int village, float x, float z, float pad) {
    for (const Building& b : S.buildings) {
        if (village >= 0 && b.village != village) continue;
        float r = 0.6f * fmaxf(b.w, b.d) + pad;
        if (fabsf(x - b.x) < r && fabsf(z - b.z) < r && hypotf(x - b.x, z - b.z) < r) return true;
    }
    return false;
}
static bool GoodGround(int loc, float x, float z, float hMin, float hMax, float maxSlope) {
    float h = LocationHeight(loc, x, z);
    if (h < hMin || h > hMax) return false;
    float gx = LocationHeight(loc, x + 1.0f, z) - h, gz = LocationHeight(loc, x, z + 1.0f) - h;
    return gx * gx + gz * gz < maxSlope * maxSlope;
}
// A new place to walk to: on good ground, and no building in the way
static bool PickCreatureTarget(const World& w, Creature& c, Rng& rng) {
    const Settlements& S = GetSettlements(w.loc);
    float hMin = c.kind == CK_HUMAN ? 0.5f : 1.5f;
    for (int t = 0; t < 8; t++) {
        float a = rng.r(0, 2.0f * PI), d = c.range * sqrtf(rng.f());
        Vector3 q = { c.home.x + cosf(a) * d, 0, c.home.z + sinf(a) * d };
        float len = hypotf(q.x - c.pos.x, q.z - c.pos.z);
        if (len < 2.0f) continue;
        bool ok = true;
        for (float s = 0.0f; s <= 1.0f && ok; s += fminf(1.0f, 3.0f / len)) {
            float x = Lerp(c.pos.x, q.x, s), z = Lerp(c.pos.z, q.z, s);
            ok = GoodGround(w.loc, x, z, hMin, 600.0f, 0.65f) && !InsideBuilding(S, c.village, x, z, 0.6f);
        }
        if (!ok) continue;
        c.target = q;
        return true;
    }
    return false;
}
static void AddCreatures(World& w, Rng& rng, int kind, int count, Vector3 home, float spread, float range, float hMin, float hMax, int village, int variants) {
    const Settlements& S = GetSettlements(w.loc);
    for (int i = 0, tries = 0; i < count && tries < count * 30; tries++) {
        float a = rng.r(0, 2.0f * PI), d = spread * sqrtf(rng.f());
        float x = home.x + cosf(a) * d, z = home.z + sinf(a) * d;
        if (!GoodGround(w.loc, x, z, hMin, hMax, 0.6f) || InsideBuilding(S, village, x, z, 0.8f)) continue;
        Creature c = {};
        c.kind = kind; c.variant = rng.i(0, variants - 1); c.village = village;
        c.pos = { x, w.ground.at(x, z), z }; c.home = village >= 0 ? home : c.pos; c.target = c.pos;
        c.yaw = rng.r(0, 2.0f * PI); c.phase = rng.r(0, 10.0f); c.timer = rng.r(0.0f, 8.0f);
        c.range = range; c.scale = rng.r(0.9f, 1.1f);
        w.creatures.push_back(c);
        i++;
    }
}
static void SpawnCreatures(World& w) {
    Rng rng(4242 + w.loc);
    int loc = w.loc;
    const Settlements& S = GetSettlements(loc);
    // meshes for every kind (variants differ in colours)
    for (int k = 0; k < CK_COUNT; k++) w.creatureMesh[k].clear();
    for (int i = 0; i < 12; i++) { Rng r(300 + loc * 50 + i); w.creatureMesh[CK_HUMAN].push_back(BuildHumanMesh(loc, r)); }
    Color white = ToColor({ 0.92f, 0.92f, 0.90f }), black = ToColor({ 0.15f, 0.14f, 0.14f }), grey = ToColor({ 0.55f, 0.55f, 0.56f }), tan = ToColor({ 0.70f, 0.52f, 0.32f });
    QuadSpec husky = { 0.9f, 0.2f, 0.42f, 0.05f, 0.25f, 0.6f, 0.12f, 0.1f, 0.1f, 0.35f, 0.05f, 0.8f, grey, white, white, black, false, false, false };
    QuadSpec dogs[3] = { husky, husky, husky };
    dogs[1].body = black; dogs[2].body = tan; dogs[2].belly = ToColor({ 0.85f, 0.75f, 0.6f }); dogs[2].legs = tan;
    for (int i = 0; i < 3; i++) { Rng r(500 + i); w.creatureMesh[CK_DOG].push_back(BuildQuadMesh(dogs[i], r)); }
    QuadSpec deer = { 1.3f, 0.25f, 0.82f, 0.045f, 0.5f, 0.85f, 0.13f, 0.14f, 0.16f, 0.15f, 0.05f, 0.3f, ToColor({ 0.52f, 0.40f, 0.28f }), ToColor({ 0.80f, 0.72f, 0.60f }), ToColor({ 0.48f, 0.37f, 0.26f }), black, false, false, false };
    { Rng r(600); w.creatureMesh[CK_DEER].push_back(BuildQuadMesh(deer, r)); deer.antlers = true; Rng r2(601); w.creatureMesh[CK_DEER].push_back(BuildQuadMesh(deer, r2)); }
    { Rng r(700); w.creatureMesh[CK_WALLABY].push_back(BuildWallabyMesh(r)); }
    QuadSpec fox = { 0.55f, 0.13f, 0.26f, 0.03f, 0.15f, 0.6f, 0.09f, 0.09f, 0.08f, 0.4f, 0.08f, -0.1f, white, white, white, black, false, false, false };
    { Rng r(800); w.creatureMesh[CK_FOX].push_back(BuildQuadMesh(fox, r)); fox.body = ToColor({ 0.45f, 0.38f, 0.32f }); fox.legs = fox.body; Rng r2(801); w.creatureMesh[CK_FOX].push_back(BuildQuadMesh(fox, r2)); }
    QuadSpec ox = { 1.9f, 0.55f, 0.55f, 0.1f, 0.3f, 0.1f, 0.25f, 0.15f, 0.06f, 0.0f, 0.0f, 0.0f, ToColor({ 0.25f, 0.18f, 0.13f }), ToColor({ 0.32f, 0.24f, 0.18f }), ToColor({ 0.60f, 0.55f, 0.48f }), black, true, false, true };
    { Rng r(850); w.creatureMesh[CK_MUSKOX].push_back(BuildQuadMesh(ox, r)); }
    { Rng r(860); w.creatureMesh[CK_SEALION].push_back(BuildPinnipedMesh(r, false)); }
    { Rng r(870); w.creatureMesh[CK_SEAL].push_back(BuildPinnipedMesh(r, true)); }
    for (int k = 0; k < BOAT_COUNT; k++) w.boatMesh[k] = BuildBoatMesh(k);

    // people in every village (about one per building), and their dogs
    for (size_t v = 0; v < S.villages.size(); v++) {
        const Village& V = S.villages[v];
        int nb = 0;
        for (const Building& b : S.buildings) nb += b.village == (int)v;
        Vector3 c = { V.x, 0, V.z };
        AddCreatures(w, rng, CK_HUMAN, std::min(140, std::max(4, nb)), c, V.r * 0.95f, V.r * 1.05f, 0.5f, 300.0f, (int)v, 12);
        if (loc == 2) {                                 // sled dogs, chained up in teams at the edge of the village
            for (int t = 0; t < 4; t++) {
                float a = rng.r(0, 2.0f * PI);
                Vector3 team = { V.x + cosf(a) * V.r * 0.9f, 0, V.z + sinf(a) * V.r * 0.9f };
                AddCreatures(w, rng, CK_DOG, 8, team, 8.0f, 2.5f, 1.0f, 300.0f, -1, 3);
            }
        } else if (loc == 1) AddCreatures(w, rng, CK_DOG, 10, c, V.r * 0.8f, V.r, 0.5f, 300.0f, (int)v, 3);
        else if (V.style == VS_THATCH) AddCreatures(w, rng, CK_DOG, 4, c, V.r * 0.8f, V.r, 0.5f, 300.0f, (int)v, 3);
    }
    // wildlife
    if (loc == 0) {
        for (int k : { 1, 2, 5 }) {                     // rock wallabies on the big islands
            const ReefIsland& I = REEF_ISLANDS[k];
            for (int g = 0; g < 4; g++) {
                float a = rng.r(0, 2.0f * PI);
                Vector3 at = { I.x + cosf(a) * I.r * 0.45f, 0, I.z + sinf(a) * I.r * 0.45f };
                AddCreatures(w, rng, CK_WALLABY, 5, at, 60.0f, 80.0f, 4.0f, 120.0f, -1, 1);
            }
        }
    } else if (loc == 1) {
        for (const Village& V : S.villages) {           // deer in the hills behind each town, sea lions on the beaches
            Vector3 inland = { V.x - V.seaward.x * V.r * 2.0f, 0, V.z - V.seaward.z * V.r * 2.0f };
            AddCreatures(w, rng, CK_DEER, 12, inland, 350.0f, 120.0f, 15.0f, 400.0f, -1, 2);
            Vector3 beach = { V.shore.x + V.seaward.x * -5.0f, 0, V.shore.z + V.seaward.z * -5.0f };
            AddCreatures(w, rng, CK_SEALION, 10, beach, V.r * 1.2f, 0.0f, 0.2f, 2.2f, -1, 1);
        }
    } else {
        for (int g = 0; g < 3; g++) {                   // muskox herds and arctic foxes on the tundra
            Vector3 at = { 3600.0f + rng.r(-300.0f, 300.0f), 0, rng.r(-2500.0f, 2500.0f) };
            AddCreatures(w, rng, CK_MUSKOX, 9, at, 80.0f, 60.0f, 10.0f, 300.0f, -1, 1);
        }
        for (int g = 0; g < 12; g++) {
            Vector3 at = { 3400.0f + rng.r(-400.0f, 500.0f), 0, rng.r(-3000.0f, 3000.0f) };
            AddCreatures(w, rng, CK_FOX, 1, at, 200.0f, 150.0f, 3.0f, 300.0f, -1, 2);
        }
        for (size_t i = 0; i < w.floes.size() && i < 50; i += 3) {   // seals hauled out on the sea ice
            Creature c = {};
            c.kind = CK_SEAL; c.pos = { w.floes[i].x, 0.0f, w.floes[i].z }; c.home = c.pos;
            c.yaw = rng.r(0, 2.0f * PI); c.phase = rng.r(0, 10.0f); c.timer = rng.r(0.0f, 8.0f); c.scale = rng.r(0.9f, 1.1f); c.village = -1;
            w.creatures.push_back(c);
        }
    }
}
static void UpdateCreatures(World& w, float dt) {
    static Rng rng(99);
    for (Creature& c : w.creatures) {
        if (fabsf(c.pos.x - w.pos.x) > 1500.0f || fabsf(c.pos.z - w.pos.z) > 1500.0f) continue;   // far away: frozen
        const CreatureType& T = CREATURE_TYPES[c.kind];
        if (T.speed <= 0.0f) {                          // lying down: now and then lifts its head and looks around
            c.timer -= dt;
            if (c.timer <= 0.0f) { c.walking = !c.walking; c.timer = c.walking ? rng.r(1.5f, 3.0f) : rng.r(T.idleMin, T.idleMax); }
            c.phase += dt * (c.walking ? 3.0f : 0.3f);
            if (c.kind == CK_SEAL) c.pos.y = Gerstner(w.waves, c.pos.x, c.pos.z, w.time, nullptr).y + 0.3f;   // riding its ice floe
            else c.pos.y = w.ground.at(c.pos.x, c.pos.z);
            continue;
        }
        if (c.walking) {
            float dx = c.target.x - c.pos.x, dz = c.target.z - c.pos.z, d = hypotf(dx, dz);
            float sp = T.speed * c.scale;
            if (d < 0.4f) { c.walking = false; c.timer = rng.r(T.idleMin, T.idleMax); }
            else {
                float step = fminf(sp * dt, d);
                c.pos.x += dx / d * step; c.pos.z += dz / d * step;
                float want = atan2f(dx, dz), diff = atan2f(sinf(want - c.yaw), cosf(want - c.yaw));
                c.yaw += diff * fminf(1.0f, dt * 6.0f);
                c.phase += dt * 2.0f * PI * sp / (T.stride * c.scale);
            }
        } else {
            c.timer -= dt;
            c.phase += dt * 4.0f;                       // keeps tails wagging
            if (c.timer <= 0.0f) {
                if (c.range > 0.0f && PickCreatureTarget(w, c, rng)) c.walking = true;
                else c.timer = rng.r(T.idleMin, T.idleMax);
            }
        }
        c.pos.y = w.ground.at(c.pos.x, c.pos.z) - 0.02f;
        if (c.kind == CK_WALLABY && c.walking) c.pos.y += 0.3f * fabsf(sinf(c.phase * 0.5f));   // hop
    }
}

// Water depth around the islands, baked into a small texture the water shader reads
static Texture2D BuildShoreMap() {
    const int N = 2048;
    unsigned char* px = (unsigned char*)MemAlloc(N * N);
    for (int j = 0; j < N; j++)
        for (int i = 0; i < N; i++) {
            float x = -SHORE_EXTENT + (i + 0.5f) * 2.0f * SHORE_EXTENT / N;
            float z = -SHORE_EXTENT + (j + 0.5f) * 2.0f * SHORE_EXTENT / N;
            bool near = false;
            for (int k = 0; k < REEF_ISLAND_COUNT && !near; k++) {
                const ReefIsland& I = REEF_ISLANDS[k];
                near = fabsf(x - I.x) < I.r * 2.3f && fabsf(z - I.z) < I.r * 2.3f;
            }
            float h = near ? ReefHeight(x, z) : -20.0f;
            px[j * N + i] = (unsigned char)(Clamp((h + 6.0f) / 12.0f, 0.0f, 1.0f) * 255.0f);
        }
    Image img = { px, N, N, 1, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE };
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(t, TEXTURE_WRAP_CLAMP);
    return t;
}


// ---------------- Fish behaviour ----------------
static float ObstacleTop(const World& w, float x, float z) {   // top of any coral under (x, z), or -1000
    int cx = (int)floorf(x / CHUNK), cz = (int)floorf(z / CHUNK);
    float top = -1000.0f;
    for (const CoralChunk& c : w.chunks) {
        if (abs(c.cx - cx) > 1 || abs(c.cz - cz) > 1) continue;
        for (const Obstacle& o : c.obs) {
            float dx = x - o.x, dz = z - o.z;
            if (dx * dx + dz * dz < o.r * o.r * 0.7f) top = fmaxf(top, o.top);
        }
    }
    return top;
}
// A spot in the water around 'around', at the height this species likes
static Vector3 PickSpot(const World& w, Vector3 around, float rMin, float rMax, float hMin, float hMax, bool fromSurface = false) {
    Vector3 p = around;
    for (int tries = 0; tries < 12; tries++) {
        float a = RandRange(0, 2 * PI), d = RandRange(rMin, rMax);
        p = { around.x + cosf(a) * d, 0, around.z + sinf(a) * d };
        float g = w.ground.at(p.x, p.z);
        if (g > -2.5f) continue;                                    // too shallow / land
        float floorY = fmaxf(g, ObstacleTop(w, p.x, p.z));
        if (fromSurface) {
            p.y = fmaxf(-RandRange(hMin, hMax), floorY + 2.0f);
            if (p.y < -1.2f) return p;
            continue;
        }
        p.y = fminf(floorY + RandRange(hMin, hMax), -1.2f);
        if (p.y > floorY + 0.3f && p.y - floorY >= hMin * 0.5f) return p;   // e.g. no giant squid in the shallows
    }
    p.y = fminf(w.ground.at(p.x, p.z) + hMax, -1.2f);
    return p;
}
static float WrapPi(float a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }
// How far from you an animal of this length lives (and is drawn): about 200 m for small fish, 2 km for monsters.
// Past that it would be smaller than a pixel anyway.
static float LifeRange(float len) { return Clamp(140.0f + 150.0f * len, 140.0f, VIEW_DIST); }
static float SpeciesRange(const FishSpecies& S) { return LifeRange(S.lenMax * (S.lenMax < 1.2f ? FISH_SIZE_SCALE : 1.0f)); }
// A spot near the edge of an animal's range, roughly ahead of where you're going - so a fish that drifted
// too far away comes back from the distance and swims into view, instead of appearing next to you.
static Vector3 AheadSpot(const World& w, float R, float hMin, float hMax, bool fromSurface) {
    Vector3 dir = { w.vel.x, 0, w.vel.z };
    if (Vector3Length(dir) < 0.5f) dir = { sinf(w.yaw), 0, cosf(w.yaw) };
    float a = atan2f(dir.z, dir.x) + RandRange(-1.2f, 1.2f), d = RandRange(0.75f, 0.9f) * R;
    return PickSpot(w, { w.pos.x + cosf(a) * d, 0, w.pos.z + sinf(a) * d }, 0.0f, 0.08f * R, hMin, hMax, fromSurface);
}
static const float TURTLE_RANGE = 300.0f, WALKER_RANGE = 250.0f;

static void SpawnLife(World& w) {
    for (int sp = 0; sp < FISH_SPECIES; sp++) w.fishMesh.push_back(BuildFishMesh(FISH[sp], 900 + sp));
    for (int sp = 0; sp < FISH_SPECIES; sp++) {
        const FishSpecies& S = FISH[sp];
        if (S.loc != w.loc) continue;
        float sizeScale = S.lenMax < 1.2f ? FISH_SIZE_SCALE : 1.0f;
        int schools = S.lenMax < 3.0f ? S.schools * FISH_COUNT_SCALE : S.schools;
        float range = SpeciesRange(S);
        schools *= (int)Clamp(roundf(range / 250.0f), 1.0f, 4.0f);   // big animals roam a bigger area, so there are more of them
        for (int k = 0; k < schools; k++) {
            FishSchool sc = {};
            sc.sp = sp;
            sc.pos = PickSpot(w, w.pos, 8.0f, range < 400.0f ? 90.0f : 0.9f * range, S.hMin, S.hMax, S.fromSurface);
            sc.target = sc.pos;
            sc.speed = S.speed * RandRange(0.6f, 1.0f);
            float avgLen = 0.5f * (S.lenMin + S.lenMax) * sizeScale;
            float radius = 0.6f + 0.35f * cbrtf((float)S.perSchool) * avgLen * 3.0f;
            for (int i = 0; i < S.perSchool; i++) {
                Fish f = {};
                f.school = (int)w.schools.size();
                f.offset = { RandRange(-radius, radius), RandRange(-radius, radius) * 0.5f, RandRange(-radius, radius) };
                f.pos = Vector3Add(sc.pos, f.offset);
                f.len = RandRange(S.lenMin, S.lenMax) * sizeScale;
                f.phase = RandRange(0, 2 * PI);
                f.yaw = RandRange(-PI, PI);
                sc.members.push_back((int)w.fish.size());
                w.fish.push_back(f);
            }
            w.schools.push_back(sc);
        }
    }
    if (w.loc == 1 || w.loc == 2) {  // crabs on the deep bottom: Tanner/box crabs in Monterey, snow crabs in the Arctic
        if (w.crabMesh.vertexCount == 0) w.crabMesh = BuildCrabMesh();
        for (int i = 0; i < 80; i++) {
            float a = RandRange(0, 2 * PI), d = RandRange(5.0f, i < 40 ? 90.0f : 0.9f * WALKER_RANGE);
            Vector3 p = { w.pos.x + cosf(a) * d, 0, w.pos.z + sinf(a) * d };
            p.y = w.ground.at(p.x, p.z);
            if (p.y > -40.0f) continue;
            w.walkers.push_back({ p, RandRange(-PI, PI), RandRange(0.1f, 0.3f), RandRange(0, 100) });
        }
    }
    if (w.loc != 0) return;
    for (int i = 0; i < 16; i++) {  // green sea turtles cruising over the reef
        SeaTurtle t = {};
        t.pos = PickSpot(w, w.pos, 10.0f, i < 8 ? 90.0f : 0.9f * TURTLE_RANGE, 1.5f, 6.0f);
        t.target = t.pos; t.yaw = RandRange(-PI, PI); t.seed = RandRange(0, 100);
        w.swimmers.push_back(t);
    }
    for (int i = 0; i < 24; i++) {  // gulls wheeling over the open water around you
        Bird b = { { RandRange(-60, 60), 0, RandRange(-60, 60) }, RandRange(15.0f, 70.0f), RandRange(12.0f, 45.0f),
                   RandRange(8.0f, 13.0f) * (Rand01() < 0.5f ? -1.0f : 1.0f), RandRange(0, 2 * PI), RandRange(0, 100), true };
        w.birds.push_back(b);
    }
}

static void UpdateLife(World& w, float dt) {
    // Schools wander from spot to spot around you. One that drifts too far away is moved back, out of sight.
    for (size_t si = 0; si < w.schools.size(); si++) {
        FishSchool& sc = w.schools[si];
        const FishSpecies& S = FISH[sc.sp];
        float range = SpeciesRange(S);
        if (hypotf(sc.pos.x - w.pos.x, sc.pos.z - w.pos.z) > range) {
            Vector3 np = AheadSpot(w, range, S.hMin, S.hMax, S.fromSurface), shift = Vector3Subtract(np, sc.pos);
            sc.pos = np; sc.target = np;
            for (int m : sc.members) w.fish[m].pos = Vector3Add(w.fish[m].pos, shift);
        }
        Vector3 to = Vector3Subtract(sc.target, sc.pos);
        float d = Vector3Length(to);
        if (d < 2.0f) {
            // small fish stay gathered around you (within ~100 m); big animals roam their whole range
            float pull = range < 400.0f ? 100.0f : 0.7f * range;
            Vector3 around = hypotf(sc.pos.x - w.pos.x, sc.pos.z - w.pos.z) > pull ? w.pos : sc.pos;
            sc.target = PickSpot(w, around, 8.0f, 35.0f, S.hMin, S.hMax, S.fromSurface);
        } else {
            sc.vel = Vector3Lerp(sc.vel, Vector3Scale(to, sc.speed / d), 1.0f - expf(-dt * 0.8f));
        }
        sc.pos = Vector3Add(sc.pos, Vector3Scale(sc.vel, dt));
    }
    // Each fish keeps its place in the school, avoids its neighbours, the reef, the surface - and you
    for (FishSchool& sc : w.schools) {
        const FishSpecies& S = FISH[sc.sp];
        for (int idx : sc.members) {
            Fish& f = w.fish[idx];
            Vector3 wobble = { sinf(w.time * 0.7f + f.phase * 0.1f), 0.3f * sinf(w.time * 0.5f + f.phase), cosf(w.time * 0.6f + f.phase * 0.13f) };
            Vector3 target = Vector3Add(Vector3Add(sc.pos, f.offset), Vector3Scale(wobble, 0.5f));
            Vector3 acc = Vector3Add(Vector3Scale(Vector3Subtract(target, f.pos), 1.5f), Vector3Scale(Vector3Subtract(sc.vel, f.vel), 1.2f));
            for (int o : sc.members) {
                if (o == idx) continue;
                Vector3 away = Vector3Subtract(f.pos, w.fish[o].pos);
                float dd = Vector3Length(away), minD = (f.len + w.fish[o].len) * 0.9f;
                if (dd > 1e-4f && dd < minD) acc = Vector3Add(acc, Vector3Scale(away, 4.0f * (minD - dd) / dd));
            }
            bool fleeing = false;
            if (w.under && f.len < 3.0f) {    // small fish dart away from you; monsters don't
                Vector3 away = Vector3Subtract(f.pos, w.pos);
                float dd = Vector3Length(away);
                if (dd < 3.5f && dd > 1e-3f) { acc = Vector3Add(acc, Vector3Scale(away, 6.0f * (3.5f - dd) / dd)); fleeing = true; }
            }
            f.vel = Vector3Add(f.vel, Vector3Scale(acc, dt));
            float sp = Vector3Length(f.vel), maxSp = S.speed * (fleeing ? 4.0f : 2.2f);
            if (sp > maxSp) f.vel = Vector3Scale(f.vel, maxSp / sp);
            f.pos = Vector3Add(f.pos, Vector3Scale(f.vel, dt));
            float floorY = fmaxf(w.ground.at(f.pos.x, f.pos.z), ObstacleTop(w, f.pos.x, f.pos.z)) + 0.3f + 0.3f * f.len;
            if (f.pos.y < floorY) { f.pos.y = floorY; if (f.vel.y < 0) f.vel.y *= -0.3f; }
            if (f.pos.y > -0.7f)  { f.pos.y = -0.7f;  if (f.vel.y > 0) f.vel.y = 0; }
            sp = Vector3Length(f.vel);
            if (S.shape == BODY_JELLY) {          // jellyfish stay upright and turn slowly
                f.pitch = 0.5f * PI; f.yaw += dt * 0.05f;
            } else if (sp > 0.02f) {
                float k = 1.0f - expf(-dt * (f.len > 3.0f ? 1.5f : 6.0f));   // big animals turn slowly
                f.yaw  += WrapPi(atan2f(f.vel.x, f.vel.z) - f.yaw) * k;
                f.pitch = Lerp(f.pitch, asinf(Clamp(f.vel.y / sp, -0.6f, 0.6f)), k);
            }
            if (S.shape == BODY_SQUID || S.shape == BODY_JELLY) f.phase += dt * 1.3f;   // slow, flowing arms / tentacles
            else f.phase += dt * Clamp(4.0f + 2.5f * sp / fmaxf(f.len, 0.1f), 4.0f, 16.0f);   // faster swimming = faster tail beat
        }
    }
    // Turtles glide slowly from place to place
    for (SeaTurtle& t : w.swimmers) {
        if (hypotf(t.pos.x - w.pos.x, t.pos.z - w.pos.z) > TURTLE_RANGE) { t.pos = AheadSpot(w, TURTLE_RANGE, 1.5f, 6.0f, false); t.target = t.pos; }
        Vector3 to = Vector3Subtract(t.target, t.pos);
        float d = Vector3Length(to);
        if (d < 3.0f) t.target = PickSpot(w, hypotf(t.pos.x - w.pos.x, t.pos.z - w.pos.z) > 100.0f ? w.pos : t.pos, 15.0f, 45.0f, 1.5f, 6.0f);
        else t.vel = Vector3Lerp(t.vel, Vector3Scale(to, 0.45f / d), 1.0f - expf(-dt * 0.5f));
        t.pos = Vector3Add(t.pos, Vector3Scale(t.vel, dt));
        float floorY = fmaxf(w.ground.at(t.pos.x, t.pos.z), ObstacleTop(w, t.pos.x, t.pos.z)) + 0.8f;
        if (t.pos.y < floorY) t.pos.y = floorY;
        if (t.pos.y > -0.8f) t.pos.y = -0.8f;
        float sp = Vector3Length(t.vel);
        if (sp > 0.02f) {
            t.yaw  += WrapPi(atan2f(t.vel.x, t.vel.z) - t.yaw) * (1.0f - expf(-dt * 1.5f));
            t.pitch = Lerp(t.pitch, asinf(Clamp(t.vel.y / sp, -0.4f, 0.4f)), 1.0f - expf(-dt * 1.5f));
        }
    }
    // Crabs wander slowly over the bottom; ones that end up far away reappear somewhere around you
    for (Walker& c : w.walkers) {
        if (hypotf(c.pos.x - w.pos.x, c.pos.z - w.pos.z) > WALKER_RANGE) {
            Vector3 dir = { w.vel.x, 0, w.vel.z };
            if (Vector3Length(dir) < 0.5f) dir = { sinf(w.yaw), 0, cosf(w.yaw) };
            for (int tries = 0; tries < 8; tries++) {
                float a = atan2f(dir.z, dir.x) + RandRange(-1.2f, 1.2f), d = RandRange(0.75f, 0.9f) * WALKER_RANGE;
                Vector3 p = { w.pos.x + cosf(a) * d, 0, w.pos.z + sinf(a) * d };
                p.y = w.ground.at(p.x, p.z);
                if (p.y < -40.0f) { c.pos = p; break; }
            }
        }
        c.heading += sinf(w.time * 0.3f + c.seed) * 0.4f * dt;
        Vector3 sideways = { cosf(c.heading), 0, -sinf(c.heading) };    // crabs walk sideways
        float step = c.speed * dt * (sinf(w.time * 0.7f + c.seed) > -0.3f ? 1.0f : 0.0f);   // walk, pause, walk
        float nx = c.pos.x + sideways.x * step, nz = c.pos.z + sideways.z * step;
        float ny = w.ground.at(nx, nz);
        if (ny < -40.0f) { c.pos = { nx, ny, nz }; } else c.heading += PI * 0.5f;   // turn back from the shallows
    }
    // Open-water gulls slowly follow you around
    for (Bird& b : w.birds) {
        if (!b.follow) continue;
        float k = 1.0f - expf(-dt * 0.08f);
        b.c.x += (w.pos.x - b.c.x) * k; b.c.z += (w.pos.z - b.c.z) * k;
    }
}

static void BuildWorld(World& w, int loc) {
    float keepYear = w.year;
    UnloadWorld(w);
    w.year = keepYear;
    const OceanEnv& e = ENVS[loc];
    w.loc = loc;
    SetRandomSeed(1234 + loc);

    std::vector<float> ax = WarpedAxis(400, TERRAIN_R, 0.06f);
    BuildTiledGrid(w.terrain, ax, ax,
                   [loc](float x, float z) { return TerrainMeshHeight(loc, x, z); },
                   [loc](float x, float z, float h, float ny) { return TerrainColor(loc, x, z, h, ny); }, false, &w.ground.global.H);
    w.ground.global.ax = ax; w.ground.global.az = ax;
    MakeWaves(e, w.waves, &w.waveAmp);

    for (const LandRegion& R : LandRegions(loc)) {   // detailed land: islands and coasts
        std::vector<float> px = CoreAxis(R.cx, R.hx, R.coreHx, R.cell), pz = CoreAxis(R.cz, R.hz, R.coreHz, R.cell);
        TerrainGrid grid;
        BuildTiledGrid(w.islandPatches, px, pz,
                       [loc](float x, float z) { return LocationHeight(loc, x, z); },
                       [loc](float x, float z, float h, float ny) { return TerrainColor(loc, x, z, h, ny); }, R.skirt, &grid.H);
        grid.ax = px; grid.az = pz;
        w.ground.patches.push_back(grid);
    }
    if (loc == 0) {   // Great Barrier Reef: beach animals, birds, shore foam map
        BuildReefIslands(w);
        w.shoreTex = BuildShoreMap();
    }

    if (loc == 2) {   // Arctic: icebergs + floating sea ice
        w.floeMesh = BuildFloe();
        Vector3 first = { -160.0f, 0.0f, 420.0f };   // one big berg close by
        for (int i = 0; i < 14; i++) {
            Vector3 p = first;
            if (i > 0) {
                int tries = 0;
                do {
                    float a = RandRange(0, 2 * PI), d = RandRange(300.0f, 3800.0f);
                    p = { sinf(a) * d, 0, cosf(a) * d };
                } while (LocationHeight(loc, p.x, p.z) > -80.0f && ++tries < 30);
            }
            float radius = (i == 0) ? 60.0f : RandRange(15.0f, 90.0f);
            w.bergs.push_back(BuildIceberg(radius, radius * RandRange(0.35f, 0.7f), (float)i * 13.7f));
            w.bergPos.push_back(p);
        }
        for (int i = 0; i < 50; i++) {
            float a = RandRange(0, 2 * PI), d = RandRange(25.0f, 700.0f);
            w.floes.push_back({ sinf(a) * d, cosf(a) * d, RandRange(2.0f, 9.0f), RandRange(0, 360) });
        }
    }

    // Particles suspended in the water
    float top = -(w.waveAmp + 0.6f);
    for (int i = 0; i < 900; i++) {
        Particle p = {};
        p.p = { RandRange(-40, 40), RandRange(-38.0f, top), RandRange(-40, 40) };
        p.v = { RandRange(-0.05f, 0.05f), RandRange(-0.06f, 0.0f), RandRange(-0.05f, 0.05f) };
        p.size = RandRange(0.08f, 0.2f);
        p.seed = RandRange(0, 100);
        w.plankton.push_back(p);
    }
    // Shafts of sunlight seen while diving
    for (int i = 0; i < 36; i++) {
        Particle p = {};
        p.p = { RandRange(-30, 30), 0, RandRange(-30, 30) };
        p.size = RandRange(1.0f, 3.5f);
        p.seed = RandRange(0, 100);
        w.rays.push_back(p);
    }
    // Air particles: snow or sea mist
    for (int i = 0; i < e.ambientCount; i++) {
        Particle p = {};
        p.seed = RandRange(0, 100);
        if (e.ambientKind == 1) {
            p.p = { RandRange(-45, 45), RandRange(0, 35), RandRange(-45, 45) };
            p.v = { 0.6f, -RandRange(0.8f, 1.6f), 0.2f };
            p.size = RandRange(0.05f, 0.12f);
        } else {
            p.p = { RandRange(-150, 150), RandRange(0.5f, 10.0f), RandRange(-150, 150) };
            p.v = { RandRange(0.3f, 0.8f), 0, RandRange(-0.2f, 0.2f) };
            p.size = RandRange(12.0f, 30.0f);
        }
        w.ambient.push_back(p);
    }

    w.time = 0;
    w.pos = { 0, Gerstner(w.waves, 0, 0, 0, nullptr).y + EYE, 0 };
    w.vel = { 0, 0, 0 };
    w.yaw = 0; w.pitch = -0.08f; w.dive = 0; w.up = { 0, 1, 0 };
    w.under = false; w.bobVel = 0; w.bubbles.clear();
    w.ripple.reset(0, 0);
    w.lookSkip = 3;
    BuildLand(w);
    SpawnCreatures(w);
    InitSand(w.sand);
    ApplySandBake(w.sand, BakeSand(loc, &w.ground, roundf(w.pos.x / 8.0f) * 8.0f, roundf(w.pos.z / 8.0f) * 8.0f));
    UpdateCoralChunks(w, 1000);
    UpdateFarTiles(w, 100000);
    SpawnLife(w);
}

static float WrapAxis(float p, float c, float half) {
    float d = p - c;
    if (d > half)  return p - 2 * half;
    if (d < -half) return p + 2 * half;
    return p;
}

// Pushes (x, z) back out to sea whenever the ground there is too close to the surface (islands, beaches, coast)
// Every frame: keep the window centred on you, let the sand settle, and stir it where you touch it
static void UpdateSand(World& w, float dt, float groundY, float contact, float speed, bool underwater) {
    SandField& s = w.sand;
    const float cell = SAND_SPAN / SAND_N;
    float tcx = roundf(w.pos.x / 8.0f) * 8.0f, tcz = roundf(w.pos.z / 8.0f) * 8.0f;
    if (!s.busy && (fabsf(tcx - s.cx) > 8.5f || fabsf(tcz - s.cz) > 8.5f)) {
        int loc = w.loc;
        const GroundSampler* gs = &w.ground;
        s.job = std::async(std::launch::async, [loc, gs, tcx, tcz]() { return BakeSand(loc, gs, tcx, tcz); });
        s.busy = true;
    }
    if (s.busy && s.job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        s.busy = false;
        ApplySandBake(s, s.job.get());
    }
    float ks = expf(-dt * 0.8f), kd = expf(-dt / 40.0f);   // stirred sand settles in a few seconds; footprints last ~a minute
    bool any = false;
    for (int k = 0; k < SAND_N * SAND_N; k++) {
        s.stir[k] *= ks; s.dent[k] *= kd;
        if (s.stir[k] < 0.003f) s.stir[k] = 0.0f;
        if (s.dent[k] < 0.003f) s.dent[k] = 0.0f;
        any |= s.stir[k] > 0.0f || s.dent[k] > 0.0f;
    }
    if (contact > 0.0f) {
        float fx = (w.pos.x - (s.cx - 0.5f * SAND_SPAN)) / cell - 0.5f, fz = (w.pos.z - (s.cz - 0.5f * SAND_SPAN)) / cell - 0.5f;
        int ci = (int)roundf(fx), cj = (int)roundf(fz);
        for (int j = cj - 3; j <= cj + 3; j++)
            for (int i = ci - 3; i <= ci + 3; i++) {
                if (i < 0 || j < 0 || i >= SAND_N || j >= SAND_N) continue;
                float d = hypotf(i - fx, j - fz) * cell, fall = 1.0f - SmoothStepF(0.3f, 1.4f, d);
                if (fall <= 0.0f) continue;
                int k = j * SAND_N + i;
                s.stir[k] = fminf(1.0f, s.stir[k] + contact * fall * (0.08f + 0.35f * speed) * dt * (underwater ? 6.0f : 2.5f));
                s.dent[k] = fminf(1.0f, s.dent[k] + contact * fall * (0.4f + speed) * dt * 2.0f);
            }
        any = true;
        if (underwater && contact > 0.3f && speed > 0.3f && w.silt.size() < 300 && Rand01() < dt * 25.0f * contact) {   // little clouds of silt
            Particle p = {};
            p.p = { w.pos.x + RandRange(-0.6f, 0.6f), groundY + 0.1f, w.pos.z + RandRange(-0.6f, 0.6f) };
            p.v = { RandRange(-0.25f, 0.25f), RandRange(0.1f, 0.35f), RandRange(-0.25f, 0.25f) };
            p.maxLife = p.life = RandRange(2.5f, 5.0f);
            p.size = RandRange(0.3f, 0.6f);
            int k = Clamp(cj, 0, SAND_N - 1) * SAND_N + Clamp(ci, 0, SAND_N - 1);
            p.seed = (float)k;
            w.silt.push_back(p);
        }
    }
    for (size_t i = 0; i < w.silt.size();) {
        Particle& p = w.silt[i];
        p.p = Vector3Add(p.p, Vector3Scale(p.v, dt));
        p.v = Vector3Scale(p.v, expf(-dt * 0.8f));
        p.v.y -= 0.03f * dt;
        p.size += dt * 0.35f;
        p.life -= dt;
        if (p.life <= 0.0f) { w.silt[i] = w.silt.back(); w.silt.pop_back(); } else i++;
    }
    if (any) {
        for (int k = 0; k < SAND_N * SAND_N; k++) {
            s.dist[k * 4 + 0] = (unsigned char)(s.stir[k] * 255.0f);
            s.dist[k * 4 + 1] = (unsigned char)(s.dent[k] * 255.0f);
        }
        UpdateTexture(s.stirTex, s.dist.data());
    }
}

// You can wade out onto a beach, but not climb further inland (the forest, cliffs and towns stay scenery)
static const float WALK_LIMIT[3] = { 2.6f, 4.0f, 0.8f };
static void PushOutOfLand(int loc, Vector3& pos, Vector3& vel) {
    const float LIMIT = WALK_LIMIT[loc];
    for (int it = 0; it < 4; it++) {
        float h = LocationHeight(loc, pos.x, pos.z);
        if (h <= LIMIT) return;
        const float e = 1.5f;
        float gx = (LocationHeight(loc, pos.x + e, pos.z) - LocationHeight(loc, pos.x - e, pos.z)) / (2 * e);
        float gz = (LocationHeight(loc, pos.x, pos.z + e) - LocationHeight(loc, pos.x, pos.z - e)) / (2 * e);
        float gl = sqrtf(gx * gx + gz * gz);
        Vector3 n = gl > 1e-4f ? Vector3{ -gx / gl, 0, -gz / gl } : Vector3Normalize({ pos.x + 0.001f, 0, pos.z });
        float step = fminf((h - LIMIT) / fmaxf(gl, 0.05f) + 0.1f, 6.0f);
        pos.x += n.x * step; pos.z += n.z * step;
        float vn = vel.x * n.x + vel.z * n.z;                       // bounce off
        if (vn < 0) { vel.x -= 1.5f * vn * n.x; vel.z -= 1.5f * vn * n.z; }
        vel.x += n.x * 1.5f; vel.z += n.z * 1.5f;
    }
}

static void SpawnSplash(World& w, Vector3 at, int count, float strength) {
    for (int i = 0; i < count && w.spray.size() < 900; i++) {
        float a = RandRange(0, 2 * PI), out = RandRange(0.5f, 2.5f) * strength;
        Particle p = {};
        p.p = { at.x + cosf(a) * 0.4f, at.y, at.z + sinf(a) * 0.4f };
        p.v = { cosf(a) * out, RandRange(2.0f, 5.0f) * strength, sinf(a) * out };
        p.maxLife = p.life = RandRange(0.6f, 1.3f);
        p.size = RandRange(0.06f, 0.2f);
        w.spray.push_back(p);
    }
}
static void SpawnBubbles(World& w, Vector3 at, int count, float spread) {
    for (int i = 0; i < count && w.bubbles.size() < 500; i++) {
        Particle p = {};
        p.p = { at.x + RandRange(-spread, spread), at.y + RandRange(-spread, spread), at.z + RandRange(-spread, spread) };
        p.size = RandRange(0.015f, 0.07f);
        p.v = { 0, 0.35f + p.size * 12.0f, 0 };         // bigger bubbles rise faster
        p.maxLife = p.life = 25.0f;
        p.seed = RandRange(0, 100);
        w.bubbles.push_back(p);
    }
}

static void UpdateOcean(World& w, Camera3D& cam, float dt) {
    const OceanEnv& e = ENVS[w.loc];
    dt = fminf(dt, 0.05f);          // the first frame after loading can be long
    w.time += dt;

    // ---- Look around ----
    Vector2 md = GetMouseDelta();
    if (w.lookSkip > 0) { w.lookSkip--; md = { 0, 0 }; }
    // mouse wheel zooms in (narrower field of view); turning slows down while zoomed so you can aim
    w.fovTarget = Clamp(w.fovTarget - GetMouseWheelMove() * 6.0f, 15.0f, 75.0f);
    w.fov = Lerp(w.fov, w.fovTarget, 1.0f - expf(-dt * 10.0f));
    cam.fovy = w.fov;
    w.clock += dt;
    // timeline: tap N / B for one year, hold to travel faster (it doesn't change the world yet)
    float tdir = (IsKeyDown(KEY_N) ? 1.0f : 0.0f) - (IsKeyDown(KEY_B) ? 1.0f : 0.0f);
    if (IsKeyPressed(KEY_N)) w.year += 1.0f;
    if (IsKeyPressed(KEY_B)) w.year -= 1.0f;
    if (tdir != 0.0f) { w.yearHold += dt; if (w.yearHold > 0.4f) w.year += tdir * 15.0f * dt; }
    else { w.yearHold = 0.0f; w.year = roundf(w.year); }
    w.year = Clamp(w.year, 1950.0f, 2100.0f);
    const float sens = 0.0025f * (w.fov / 70.0f);
    w.yaw   -= md.x * sens;
    w.pitch  = Clamp(w.pitch - md.y * sens, -1.5f, 1.5f);
    Vector3 look = { sinf(w.yaw) * cosf(w.pitch), sinf(w.pitch), cosf(w.yaw) * cosf(w.pitch) };

    // ---- Swim: W/S follow the camera once you're under water (or looking steeply down at the surface) ----
    Vector3 fwdH  = { sinf(w.yaw), 0, cosf(w.yaw) };
    Vector3 right = { -cosf(w.yaw), 0, sinf(w.yaw) };
    Vector3 fwd   = (w.dive > 1.5f || w.dive < -1.5f || w.pitch < -0.45f) ? look : fwdH;   // diving or flying: go where you look
    Vector3 wish  = { 0, 0, 0 };
    if (IsKeyDown(KEY_W)) wish = Vector3Add(wish, fwd);
    if (IsKeyDown(KEY_S)) wish = Vector3Subtract(wish, fwd);
    if (IsKeyDown(KEY_D)) wish = Vector3Add(wish, right);
    if (IsKeyDown(KEY_A)) wish = Vector3Subtract(wish, right);
    if (IsKeyDown(KEY_SPACE))        wish.y += 1.0f;
    if (IsKeyDown(KEY_LEFT_CONTROL)) wish.y -= 1.0f;
    float speed = IsKeyDown(KEY_LEFT_SHIFT) ? 200.0f : 5.0f;
    if (Vector3Length(wish) > 0) wish = Vector3Scale(Vector3Normalize(wish), speed);
    w.vel = Vector3Lerp(w.vel, wish, 1.0f - expf(-dt * 3.5f));      // a little drag, like water

    w.pos.x += w.vel.x * dt;
    w.pos.z += w.vel.z * dt;
    w.dive  -= w.vel.y * dt;
    const float minDive = -(MAX_ALTITUDE - EYE);                     // dive < 0 = flying above the water
    if (w.dive < minDive) { w.dive = minDive; if (w.vel.y > 0) w.vel.y = 0; }
    float r = sqrtf(w.pos.x * w.pos.x + w.pos.z * w.pos.z);
    if (r > 5500.0f) { w.pos.x *= 5500.0f / r; w.pos.z *= 5500.0f / r; }

    // land pushes you back while you're down at ground level; flying, you can cross the islands
    if (w.pos.y < fmaxf(LocationHeight(w.loc, w.pos.x, w.pos.z), 0.0f) + 2.5f) PushOutOfLand(w.loc, w.pos, w.vel);
    // trunks, rocks and buildings on the beach are solid
    for (const LandTile& t : w.landTiles) {
        if (!t.has0 || fabsf((t.tx + 0.5f) * LAND_TILE - w.pos.x) > LAND_TILE || fabsf((t.tz + 0.5f) * LAND_TILE - w.pos.z) > LAND_TILE) continue;
        for (const Obstacle& o : t.obs) {
            float dx = w.pos.x - o.x, dz = w.pos.z - o.z, d = sqrtf(dx * dx + dz * dz), pen = o.r + 0.35f - d;
            if (pen <= 0.0f || w.pos.y > o.top + 1.0f) continue;
            Vector3 n = d > 1e-3f ? Vector3{ dx / d, 0, dz / d } : Vector3{ 1, 0, 0 };
            w.pos.x += n.x * pen; w.pos.z += n.z * pen;
            float vn = w.vel.x * n.x + w.vel.z * n.z;
            if (vn < 0) { w.vel.x -= vn * n.x; w.vel.z -= vn * n.z; }
        }
    }

    // ---- Height: ride the waves at the surface, or swim freely below ----
    w.ripple.follow(w.pos.x, w.pos.z);
    Vector3 wn;
    float surf = Gerstner(w.waves, w.pos.x, w.pos.z, w.time, &wn).y + w.ripple.heightAt(w.pos.x, w.pos.z);
    float bob  = expf(-fmaxf(w.dive, 0.0f) / 2.0f);  // only floating at the surface rides the waves
    float eye  = surf * bob + EYE - w.dive;
    float groundY = w.ground.at(w.pos.x, w.pos.z);
    bool walkable = LocationHeight(w.loc, w.pos.x, w.pos.z) <= WALK_LIMIT[w.loc] + 0.3f;
    float ground = groundY + (walkable ? 1.0f : 3.0f);   // over forest and towns you hover instead of landing
    if (eye < ground) {                              // don't sink into the seabed (or fly into a hill)
        w.dive = fmaxf(minDive, w.dive - (ground - eye));
        eye = surf * expf(-fmaxf(w.dive, 0.0f) / 2.0f) + EYE - w.dive;
        if (w.vel.y < 0) w.vel.y = 0;
    }
    float stand = groundY + 1.7f;                    // eye height standing on the sand
    float stick = w.vel.y > 0.5f ? 0.0f : 0.3f;     // stay on your feet unless you're taking off (Space)
    w.onLand = walkable && stand + stick > eye && groundY > surf - 0.5f;   // out of the water, on a beach: walk on it (never on the seabed)
    if (w.onLand) { eye = stand; w.dive = surf + EYE - stand; if (w.vel.y < 0) w.vel.y = 0; }   // Space still takes off from here
    if (w.loc == 0 && w.dive > 1.0f) {               // bump into coral
        int ccx = (int)floorf(w.pos.x / CHUNK), ccz = (int)floorf(w.pos.z / CHUNK);
        for (CoralChunk& c : w.chunks) {
            if (abs(c.cx - ccx) > 1 || abs(c.cz - ccz) > 1) continue;
            for (const Obstacle& o : c.obs) {
                float dx = w.pos.x - o.x, dz = w.pos.z - o.z, d = sqrtf(dx * dx + dz * dz);
                float penH = o.r + 0.5f - d, penV = o.top + 0.5f - eye;
                if (penH <= 0 || penV <= 0) continue;
                if (penV < penH) {                   // closer to the top: float up over it
                    w.dive = fmaxf(0.0f, w.dive - penV);
                    eye += penV;
                    if (w.vel.y < 0) w.vel.y = 0;
                } else {                             // push out sideways
                    Vector3 n = d > 1e-3f ? Vector3{ dx / d, 0, dz / d } : Vector3{ 1, 0, 0 };
                    w.pos.x += n.x * penH; w.pos.z += n.z * penH;
                    float vn = w.vel.x * n.x + w.vel.z * n.z;
                    if (vn < 0) { w.vel.x -= vn * n.x; w.vel.z -= vn * n.z; }
                }
            }
        }
    }
    if (w.onLand) {                                  // walking: follow the ground smoothly
        w.pos.y = w.lookSkip > 0 ? eye : Lerp(w.pos.y, eye, 1.0f - expf(-dt * 14.0f));
        w.bobVel = 0.0f;
    } else if (w.dive < -0.5f) {                    // flying
        w.pos.y = w.lookSkip > 0 ? eye : Lerp(w.pos.y, eye, 1.0f - expf(-dt * 12.0f));
        w.bobVel = 0.0f;
    } else if (w.dive < 0.3f && w.lookSkip == 0) {  // floating: a buoyant body lags behind the waves and settles with a bounce
        w.bobVel += ((eye - w.pos.y) * 30.0f - w.bobVel * 7.0f) * dt;
        w.pos.y  += w.bobVel * dt;
    } else {
        w.pos.y = eye; w.bobVel = 0.0f;
    }
    bool underNow = w.pos.y < surf - 0.05f;

    // ---- Disturb the water ----
    float speedH  = sqrtf(w.vel.x * w.vel.x + w.vel.z * w.vel.z);
    float contact = 1.0f - Clamp(fabsf((w.pos.y - 0.8f) - surf) / 1.6f, 0.0f, 1.0f);   // how much of you is at the waterline
    if (contact > 0.0f)                              // wake while you move through the surface
        w.ripple.impulse(w.pos.x, w.pos.z, 0.7f, -(0.08f * speedH + 0.1f * fabsf(w.vel.y)) * contact * dt);
    if (underNow != w.under && w.lookSkip == 0) {    // breaking through the surface: splash!
        float s = Clamp(0.4f + fabsf(w.vel.y) / 4.0f, 0.4f, 1.5f);
        w.ripple.impulse(w.pos.x, w.pos.z, 0.9f, -0.5f * s);
        SpawnSplash(w, { w.pos.x, surf, w.pos.z }, (int)(40 * s), s);
        if (underNow) SpawnBubbles(w, w.pos, (int)(70 * s), 1.0f);
    }
    w.under = underNow;

    // ---- Sand: your body (or feet, on a beach) stirs it up and leaves prints ----
    {
        float lowest = w.onLand ? w.pos.y - 1.7f : w.pos.y - 1.0f;
        float contact = 1.0f - Clamp((lowest - groundY) / 0.8f, 0.0f, 1.0f);
        UpdateSand(w, dt, groundY, contact, speedH, underNow);
    }

    Vector3 upTarget = Vector3Normalize(Vector3Lerp({ 0, 1, 0 }, wn, 0.3f * bob));
    w.up = Vector3Normalize(Vector3Lerp(w.up, upTarget, 1.0f - expf(-dt * 4.0f)));
    cam.position = w.pos;
    cam.target   = Vector3Add(w.pos, look);
    cam.up       = w.up;

    UpdateCoralChunks(w, 1);
    UpdateFarTiles(w, 1);
    UpdateLand(w);
    UpdateCreatures(w, dt);
    UpdateLife(w, dt);

    // ---- Particles ----
    float top = -(w.waveAmp + 0.6f);
    for (Particle& p : w.plankton) {
        p.p.x += (p.v.x + 0.12f * sinf(w.time * 0.5f + p.seed)) * dt;
        p.p.y += p.v.y * dt;
        p.p.z += (p.v.z + 0.12f * cosf(w.time * 0.4f + p.seed)) * dt;
        p.p.x = WrapAxis(p.p.x, w.pos.x, 40.0f);
        p.p.z = WrapAxis(p.p.z, w.pos.z, 40.0f);
        float lo = fminf(-38.0f, w.pos.y - 30.0f);
        if (p.p.y < lo)  p.p.y = top;
        if (p.p.y > top) p.p.y = lo;
    }
    for (Particle& p : w.rays) {
        p.p.x = WrapAxis(p.p.x, w.pos.x, 30.0f);
        p.p.z = WrapAxis(p.p.z, w.pos.z, 30.0f);
    }
    for (Particle& p : w.ambient) {
        if (e.ambientKind == 1) {   // snow
            p.p.x += (p.v.x + 0.4f * sinf(w.time * 1.3f + p.seed)) * dt;
            p.p.y += p.v.y * dt;
            p.p.z += (p.v.z + 0.4f * cosf(w.time * 1.1f + p.seed)) * dt;
            p.p.x = WrapAxis(p.p.x, w.pos.x, 45.0f);
            p.p.z = WrapAxis(p.p.z, w.pos.z, 45.0f);
            float lo = fmaxf(0.0f, w.pos.y - 10.0f);
            if (p.p.y < lo) p.p.y = lo + 40.0f;
            if (p.p.y > lo + 40.0f) p.p.y = lo;
        } else {                    // mist
            p.p = Vector3Add(p.p, Vector3Scale(p.v, dt));
            p.p.x = WrapAxis(p.p.x, w.pos.x, 150.0f);
            p.p.z = WrapAxis(p.p.z, w.pos.z, 150.0f);
        }
    }
    // bubbles: you breathe out every few seconds underwater; they wobble up and pop at the surface
    if (w.under) {
        w.breath -= dt;
        if (w.breath <= 0) {
            w.breath = RandRange(3.0f, 4.5f);
            SpawnBubbles(w, Vector3Add(w.pos, Vector3Add(Vector3Scale(look, 0.4f), { 0, -0.25f, 0 })), GetRandomValue(8, 14), 0.12f);
        }
        if (speedH > 6.0f && Rand01() < 20.0f * dt) SpawnBubbles(w, Vector3Subtract(w.pos, Vector3Scale(look, 0.6f)), 2, 0.4f);
    }
    for (size_t i = 0; i < w.bubbles.size();) {
        Particle& p = w.bubbles[i];
        p.p.y += p.v.y * dt;
        p.p.x += sinf(w.time * 7.0f + p.seed) * 0.12f * dt;
        p.p.z += cosf(w.time * 6.0f + p.seed * 1.3f) * 0.12f * dt;
        p.life -= dt;
        float sy = Gerstner(w.waves, p.p.x, p.p.z, w.time, nullptr).y;
        if (p.p.y > sy - 0.05f || p.life <= 0) {
            if (p.p.y > sy - 0.05f && p.size > 0.04f) w.ripple.impulse(p.p.x, p.p.z, 0.15f, 0.004f);   // pop
            w.bubbles[i] = w.bubbles.back(); w.bubbles.pop_back();
        } else i++;
    }
    w.ripple.step(dt);

    // spray thrown off the wave crests around you
    w.sprayAcc += e.sprayRate * dt;
    while (w.sprayAcc >= 1.0f) {
        w.sprayAcc -= 1.0f;
        float a = RandRange(0, 2 * PI), d = RandRange(8.0f, 45.0f);
        float x = w.pos.x + sinf(a) * d, z = w.pos.z + cosf(a) * d;
        float h = Gerstner(w.waves, x, z, w.time, nullptr).y;
        if (h < 0.5f * w.waveAmp || w.spray.size() > 600) continue;
        int count = GetRandomValue(6, 12);
        for (int i = 0; i < count; i++) {
            Particle p = {};
            p.p = { x + RandRange(-0.8f, 0.8f), h, z + RandRange(-0.8f, 0.8f) };
            p.v = { w.waves[0].dx * 2.0f + RandRange(-1, 1), RandRange(1.5f, 4.0f), w.waves[0].dz * 2.0f + RandRange(-1, 1) };
            p.maxLife = p.life = RandRange(0.7f, 1.4f);
            p.size = RandRange(0.08f, 0.22f);
            w.spray.push_back(p);
        }
    }
    for (size_t i = 0; i < w.spray.size();) {
        Particle& p = w.spray[i];
        p.v.y -= 9.81f * dt;
        p.p = Vector3Add(p.p, Vector3Scale(p.v, dt));
        p.life -= dt;
        if (p.life <= 0) { w.spray[i] = w.spray.back(); w.spray.pop_back(); }
        else i++;
    }
}

// Same as BeginMode3D, but with a far clip plane big enough for distant mountains
static void BeginMode3DFar(Camera3D cam, float nearP, float farP, float aspect) {
    rlDrawRenderBatchActive();
    rlMatrixMode(RL_PROJECTION);
    rlPushMatrix();
    rlLoadIdentity();
    float top = nearP * tanf(cam.fovy * 0.5f * DEG2RAD), right = top * aspect;
    rlFrustum(-right, right, -top, top, nearP, farP);
    rlMatrixMode(RL_MODELVIEW);
    rlLoadIdentity();
    rlMultMatrixf(MatrixToFloat(MatrixLookAt(cam.position, cam.target, cam.up)));
    rlEnableDepthTest();
}

struct OceanGfx {
    Shader sky, world, water, fish, creature, sand;
    Material skyMat, worldMat, waterMat, fishMat, creatureMat, sandMat;
    Mesh skyMesh;
    std::vector<Mesh> waterMesh;
    Texture2D dot, ray, whiteTex, rippleTex;
    RenderTexture2D scene, sceneCopy;   // the frame is drawn here first so the water can show what's under it
};

static void SetEnvUniforms(Shader s, const World& w, Vector3 camPos) {
    const OceanEnv& e = ENVS[w.loc];
    SetU3(s, "sunDir", SunDirection(e));
    SetU3(s, "sunColor", e.sunColor);
    SetU3(s, "skyZenith", e.skyZenith);
    SetU3(s, "skyHorizon", e.skyHorizon);
    SetU1(s, "cloudCover", e.cloudCover);
    SetU1(s, "time", w.time);
    SetU3(s, "camPos", camPos);
    SetU1(s, "fogDensity", e.fogDensity);
    SetU3(s, "waterDeep", e.waterDeep);
    SetU3(s, "waterSurface", e.waterSurface);
    SetU3(s, "absorb", Vector3Scale(e.absorbRatio, 1.0f / e.clarity));
    SetU1(s, "camUnder", w.under ? 1.0f : 0.0f);
    SetU3(s, "fishWag", { 0, 0, 0 });
    SetU1(s, "waveAmp", w.waveAmp);
    SetU1(s, "foamAmount", e.foam);
    SetU1(s, "surfaceAlpha", 0.3f);
    SetU1(s, "hasShoreMap", w.shoreTex.id > 0 ? 1.0f : 0.0f);
    SetU1(s, "shoreExtent", SHORE_EXTENT);
    float wv[WAVE_COUNT * 4];
    for (int i = 0; i < WAVE_COUNT; i++) {
        wv[i * 4 + 0] = w.waves[i].dx;    wv[i * 4 + 1] = w.waves[i].dz;
        wv[i * 4 + 2] = w.waves[i].steep; wv[i * 4 + 3] = w.waves[i].length;
    }
    int loc = GetShaderLocation(s, "waves");
    if (loc >= 0) SetShaderValueV(s, loc, wv, SHADER_UNIFORM_VEC4, WAVE_COUNT);
}

// Approximate water temperature at a depth (metres) for each location
static float WaterTemperature(int loc, float depth) {
    if (loc == 0) return 27.4f - 0.035f * depth;                                     // warm, well-mixed tropical water
    if (loc == 1) return 4.0f + 10.0f * expf(-depth / 120.0f);                       // ~14 °C at the top, ~4 °C down in the canyon
    return -0.6f - 1.0f * expf(-depth / 60.0f) + 1.4f * expf(-powf((depth - 400.0f) / 250.0f, 2.0f));   // near-freezing, warmer Atlantic layer ~400 m
}
static const float AIR_TEMP[3]   = { 29.0f, 16.0f, -9.0f };    // °C, typical late-November air
static const float FACING[3]     = { 0.0f, 270.0f, 180.0f };   // compass direction you face on arrival (0 = north)
static const float START_HOUR[3] = { 12.0f, 12.0f, 12.0f };    // clock time when you arrive: noon everywhere

// Triangle helper: raylib wants a fixed winding order, so fix it here
static void Tri2(Vector2 a, Vector2 b, Vector2 c, Color col) {
    if ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) > 0) std::swap(b, c);
    DrawTriangle(a, b, c, col);
}
// Compass rose (north always up) with an arrow showing which way you are looking. heading: 0 = N, 90 = E
static void DrawCompass(float cx, float cy, float r, float heading, int fontSize) {
    Vector2 c = { cx, cy };
    auto at = [&](float deg, float rad) {      // screen point at a compass bearing, 'rad' px from the centre
        float a = deg * DEG2RAD;
        return Vector2{ cx + sinf(a) * rad, cy - cosf(a) * rad };
    };
    DrawCircleV(c, r, Fade(BLACK, 0.35f));
    DrawRing(c, r - 2.0f, r, 0.0f, 360.0f, 64, Fade(WHITE, 0.85f));
    DrawRing(c, r * 0.62f, r * 0.62f + 1.0f, 0.0f, 360.0f, 48, Fade(WHITE, 0.35f));
    for (int d = 0; d < 360; d += 15) {         // tick marks, longer at the 8 main directions
        float len = (d % 90 == 0) ? 0.22f : (d % 45 == 0) ? 0.15f : 0.08f;
        DrawLineEx(at((float)d, r - 2.0f), at((float)d, r * (1.0f - len)), d % 45 == 0 ? 2.0f : 1.0f, Fade(WHITE, 0.7f));
    }
    for (int d = 0; d < 360; d += 45) {         // faint star: long points N/E/S/W, short diagonals
        float len = (d % 90 == 0) ? 0.78f : 0.48f;
        Color sc = Fade(WHITE, d % 90 == 0 ? 0.22f : 0.14f);
        Tri2(c, at(d - 9.0f, r * 0.16f), at((float)d, r * len), sc);
        Tri2(c, at((float)d, r * len), at(d + 9.0f, r * 0.16f), Fade(sc, 0.6f));
    }
    const char* lbl[4] = { "N", "E", "S", "W" };
    for (int i = 0; i < 4; i++) {               // letters just outside the ring
        Vector2 p = at(i * 90.0f, r + fontSize * 0.75f);
        int tw = MeasureText(lbl[i], fontSize);
        DrawText(lbl[i], (int)(p.x - tw / 2.0f), (int)(p.y - fontSize / 2.0f), fontSize,
                 i == 0 ? Color{ 255, 110, 90, 255 } : WHITE);
    }
    // the arrow: which way you're facing
    Color arrow = { 150, 255, 250, 255 };
    Vector2 tip = at(heading, r * 0.86f), tail = at(heading + 180.0f, r * 0.32f);
    Vector2 l = at(heading - 90.0f, r * 0.13f), rr = at(heading + 90.0f, r * 0.13f);
    Tri2(tip, l, c, arrow);
    Tri2(tip, c, rr, Shade(arrow, 0.75f));
    Tri2(c, l, tail, Fade(arrow, 0.45f));
    Tri2(c, tail, rr, Fade(arrow, 0.35f));
    DrawCircleV(c, r * 0.07f, WHITE);
    const char* deg = TextFormat("%d°", (int)roundf(fmodf(fmodf(heading, 360.0f) + 360.0f, 360.0f)) % 360);
    int dw = MeasureText(deg, fontSize);
    DrawText(deg, (int)(cx - dw / 2.0f), (int)(cy + r + fontSize * 1.3f), fontSize, Fade(WHITE, 0.85f));
}

// Timeline from 1950 to 2100 with a red marker at the current year (N = forward, B = back). Display only for now.
static void DrawTimeline(float cx, float y, float width, float year, int fs) {
    const float Y0 = 1950.0f, Y1 = 2100.0f;
    float x0 = cx - width / 2.0f, x1 = cx + width / 2.0f;
    int lab = std::max(10, (int)(fs * 0.8f));
    DrawRectangleRounded({ x0 - 14, y - fs - 10, width + 28, fs + lab + 30.0f }, 0.3f, 8, Fade(BLACK, 0.35f));
    DrawLineEx({ x0, y }, { x1, y }, 2.0f, Fade(WHITE, 0.85f));
    for (int yr = 1950; yr <= 2100; yr += 10) {
        float x = Lerp(x0, x1, (yr - Y0) / (Y1 - Y0));
        bool major = (yr % 50 == 0);
        DrawLineEx({ x, y - (major ? 6.0f : 3.0f) }, { x, y + (major ? 6.0f : 3.0f) }, major ? 2.0f : 1.0f, Fade(WHITE, major ? 0.9f : 0.5f));
        if (major) {
            const char* t = TextFormat("%d", yr);
            DrawText(t, (int)(x - MeasureText(t, lab) / 2.0f), (int)(y + 10), lab, Fade(WHITE, 0.8f));
        }
    }
    float xr = Lerp(x0, x1, (Clamp(year, Y0, Y1) - Y0) / (Y1 - Y0));
    DrawLineEx({ xr, y - 9 }, { xr, y + 9 }, 3.0f, RED);
    const char* yt = TextFormat("%d", (int)floorf(year + 0.001f));
    DrawText(yt, (int)(xr - MeasureText(yt, fs) / 2.0f), (int)(y - fs - 8), fs, RED);
}

static const char* FormatMetres(float m) {
    int v = (int)roundf(m);
    if (v >= 1000) return TextFormat("%d,%03d m", v / 1000, v % 1000);
    return TextFormat("%d m", v);
}

static Vector3 RefractV(Vector3 I, Vector3 N, float eta) {
    float d = Vector3DotProduct(N, I), k = 1.0f - eta * eta * (1.0f - d * d);
    if (k < 0) return { 0, 0, 0 };
    return Vector3Subtract(Vector3Scale(I, eta), Vector3Scale(N, eta * d + sqrtf(k)));
}

// Draws the seabed life: full-detail chunks near you, low-detail tiles out to 2 km
static void DrawSeabed(const World& w, Camera3D cam, float aspect, OceanGfx& g) {
    static std::unordered_set<long long> nearKeys;
    static std::unordered_map<long long, bool> tileSplit;
    nearKeys.clear(); tileSplit.clear();
    for (const CoralChunk& c : w.chunks) nearKeys.insert(CellKey(c.cx, c.cz));
    for (const FarTile& t : w.tiles) tileSplit[CellKey(t.tx, t.tz)] = t.split;

    Vector3 fwd = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    float halfDiag = atanf(tanf(cam.fovy * 0.5f * DEG2RAD) * sqrtf(1.0f + aspect * aspect));
    for (const FarTile& t : w.tiles) {
        if (t.merged.vertexCount == 0) continue;
        Vector3 to = Vector3Subtract(t.centre, cam.position);
        float dist = Vector3Length(to);
        if (dist > t.radius) {                           // skip tiles that are completely off screen
            float ang = acosf(Clamp(Vector3DotProduct(to, fwd) / dist, -1.0f, 1.0f));
            if (ang > halfDiag + asinf(t.radius / dist)) continue;
        }
        if (!t.split) { DrawMesh(t.merged, g.worldMat, MatrixIdentity()); continue; }
        for (int k = 0; k < (int)t.sub.size(); k++) {
            int cx = t.tx * TILE_CHUNKS + k % TILE_CHUNKS, cz = t.tz * TILE_CHUNKS + k / TILE_CHUNKS;
            if (t.sub[k].vertexCount > 0 && !nearKeys.count(CellKey(cx, cz))) DrawMesh(t.sub[k], g.worldMat, MatrixIdentity());
        }
    }
    for (const CoralChunk& c : w.chunks) {               // full detail, where its tile has switched over
        if (c.mesh.vertexCount == 0) continue;
        auto it = tileSplit.find(CellKey(FloorDiv(c.cx, TILE_CHUNKS), FloorDiv(c.cz, TILE_CHUNKS)));
        if (it != tileSplit.end() && !it->second) continue;
        DrawMesh(c.mesh, g.worldMat, MatrixIdentity());
    }
}

// Plants, buildings and piers: merged far-away meshes, or square by square close up
static void DrawLand(const World& w, Camera3D cam, float aspect, OceanGfx& g) {
    Vector3 fwd = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    float halfDiag = atanf(tanf(cam.fovy * 0.5f * DEG2RAD) * sqrtf(1.0f + aspect * aspect));
    for (const LandSuper& s : w.landSupers) {
        if (!SphereOnScreen(s.centre, s.radius, cam.position, fwd, halfDiag)) continue;
        if (!s.split) { for (const Mesh& m : s.far) DrawMesh(m, g.worldMat, MatrixIdentity()); continue; }
        for (int ti : s.tiles) {
            const LandTile& t = w.landTiles[ti];
            if (!SphereOnScreen(t.centre, t.radius, cam.position, fwd, halfDiag)) continue;
            for (const Mesh& m : (t.has0 ? t.lod0 : t.lod1)) DrawMesh(m, g.worldMat, MatrixIdentity());
        }
    }
}

// Sand grains: 2 x 2 m patches around you, denser close up. Beyond SAND_FADE it's just the ground as before.
static void DrawSand(const World& w, Camera3D cam, OceanGfx& g) {
    const SandField& s = w.sand;
    if (!s.ready) return;
    float groundHere = w.ground.at(cam.position.x, cam.position.z);
    if (cam.position.y - groundHere > SAND_FADE) return;          // too high above the bottom to see grains
    static std::vector<Matrix> batch[3];
    for (auto& b : batch) b.clear();
    Vector3 fwd = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    float x0 = s.cx - 0.5f * SAND_SPAN, z0 = s.cz - 0.5f * SAND_SPAN;
    int ia = (int)floorf((cam.position.x - SAND_FADE) / SAND_PATCH), ib = (int)floorf((cam.position.x + SAND_FADE) / SAND_PATCH);
    int ja = (int)floorf((cam.position.z - SAND_FADE) / SAND_PATCH), jb = (int)floorf((cam.position.z + SAND_FADE) / SAND_PATCH);
    for (int j = ja; j <= jb; j++)
        for (int i = ia; i <= ib; i++) {
            float px = i * SAND_PATCH, pz = j * SAND_PATCH;
            if (px < x0 || pz < z0 || px + SAND_PATCH > x0 + SAND_SPAN || pz + SAND_PATCH > z0 + SAND_SPAN) continue;
            Vector3 c = { px + 0.5f * SAND_PATCH, groundHere, pz + 0.5f * SAND_PATCH };
            float d = hypotf(c.x - cam.position.x, c.z - cam.position.z);
            if (d > SAND_FADE + 1.5f) continue;
            if (d > 2.0f && Vector3DotProduct(Vector3Subtract(c, cam.position), fwd) < -1.5f) continue;   // behind you
            batch[d < 5.0f ? 0 : d < 9.0f ? 1 : 2].push_back(MatrixTranslate(px, 0, pz));
        }
    g.sandMat.maps[MATERIAL_MAP_DIFFUSE].texture  = s.heightTex;
    g.sandMat.maps[MATERIAL_MAP_SPECULAR].texture = s.colorTex;
    g.sandMat.maps[MATERIAL_MAP_NORMAL].texture   = s.stirTex;
    SetU2(g.sand, "sandOrigin", { x0, z0 });
    SetU1(g.sand, "sandSpan", SAND_SPAN);
    SetU1(g.sand, "fadeEnd", SAND_FADE);
    for (int k = 0; k < 3; k++)
        if (!batch[k].empty()) DrawMeshInstanced(s.patch[k], g.sandMat, batch[k].data(), (int)batch[k].size());
}

// People and animals (one instanced call per kind and colour), and the boats at their moorings
static void DrawCreatures(const World& w, Camera3D cam, OceanGfx& g) {
    static std::vector<Matrix> batch[CK_COUNT][16];
    for (int k = 0; k < CK_COUNT; k++) for (int v = 0; v < 16; v++) batch[k][v].clear();
    Vector3 fwd = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    for (const Creature& c : w.creatures) {
        const CreatureType& T = CREATURE_TYPES[c.kind];
        Vector3 to = Vector3Subtract(c.pos, cam.position);
        float d = Vector3Length(to);
        if (d > T.drawDist || Vector3DotProduct(to, fwd) < -3.0f) continue;
        if (w.creatureMesh[c.kind].empty()) continue;
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(c.scale, c.scale, c.scale), MatrixRotateY(c.yaw)), MatrixTranslate(c.pos.x, c.pos.y, c.pos.z));
        m.m3 = c.phase;
        m.m7 = c.walking ? T.swing : 0.0f;
        batch[c.kind][c.variant % (int)w.creatureMesh[c.kind].size()].push_back(m);
    }
    for (int k = 0; k < CK_COUNT; k++) {
        const CreatureType& T = CREATURE_TYPES[k];
        SetShaderValue(g.creature, GetShaderLocation(g.creature, "pivots"), &T.pivots, SHADER_UNIFORM_VEC4);
        SetShaderValue(g.creature, GetShaderLocation(g.creature, "gait"), &T.gait, SHADER_UNIFORM_VEC4);
        SetShaderValue(g.creature, GetShaderLocation(g.creature, "extra"), &T.extra, SHADER_UNIFORM_VEC4);
        for (size_t v = 0; v < w.creatureMesh[k].size() && v < 16; v++)
            if (!batch[k][v].empty()) DrawMeshInstanced(w.creatureMesh[k][v], g.creatureMat, batch[k][v].data(), (int)batch[k][v].size());
    }
    for (const Mooring& b : GetSettlements(w.loc).boats) {          // boats rocking on the waves
        if (fabsf(b.x - cam.position.x) > 3000.0f || fabsf(b.z - cam.position.z) > 3000.0f) continue;
        Vector3 n;
        float y = Gerstner(w.waves, b.x, b.z, w.time, &n).y;
        Matrix tilt = MatrixRotateXYZ({ n.z * 0.6f, 0.0f, -n.x * 0.6f });
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixRotateY(b.yaw), tilt), MatrixTranslate(b.x, y - 0.1f, b.z));
        DrawMesh(w.boatMesh[b.boat], g.worldMat, m);
    }
}

static void DrawAnimals(const World& w, Camera3D cam, OceanGfx& g) {
    float t = w.time;
    for (const Critter& c : w.turtles) {        // crawl slowly up and down the beach
        if (Vector3Distance(c.base, cam.position) > VIEW_DIST) continue;
        float s = sinf(t * 0.12f + c.seed) * 2.5f, ds = cosf(t * 0.12f + c.seed);
        float x = c.base.x + c.seaward.x * s, z = c.base.z + c.seaward.z * s;
        float yaw = atan2f(c.seaward.x, c.seaward.z) + (ds < 0 ? PI : 0.0f);
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(1.1f, 1.1f, 1.1f), MatrixRotateY(yaw)),
                                  MatrixTranslate(x, w.ground.at(x, z) - 0.05f, z));
        DrawMesh(w.turtleMesh, g.worldMat, m);
    }
    for (const Critter& c : w.crabs) {          // scuttle sideways along the waterline
        if (Vector3Distance(c.base, cam.position) > 600.0f) continue;
        Vector3 along = { -c.seaward.z, 0, c.seaward.x };
        float s = sinf(t * 0.9f + c.seed) * 1.8f + sinf(t * 2.7f + c.seed * 3.0f) * 0.3f;
        float x = c.base.x + along.x * s, z = c.base.z + along.z * s;
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(1.6f, 1.6f, 1.6f), MatrixRotateY(atan2f(c.seaward.x, c.seaward.z))),
                                  MatrixTranslate(x, w.ground.at(x, z), z));
        DrawMesh(w.crabMesh, g.worldMat, m);
    }
    for (const SeaTurtle& t : w.swimmers) {     // turtles swimming over the reef
        if (Vector3Distance(t.pos, cam.position) > TURTLE_RANGE) continue;
        float roll = 0.08f * sinf(w.time * 0.8f + t.seed);
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(1.3f, 1.3f, 1.3f),
                                  MatrixMultiply(MatrixMultiply(MatrixRotateZ(roll), MatrixRotateX(-t.pitch)), MatrixRotateY(t.yaw))),
                                  MatrixTranslate(t.pos.x, t.pos.y, t.pos.z));
        DrawMesh(w.turtleMesh, g.worldMat, m);
    }
    // Fish: every fish of one species is drawn in a single (instanced) call
    static std::vector<Matrix> batch[64];
    Vector3 fwd = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    for (int sp = 0; sp < FISH_SPECIES; sp++) batch[sp].clear();
    for (const Fish& f : w.fish) {
        Vector3 to = Vector3Subtract(f.pos, cam.position);
        float dist = Vector3Length(to);
        if (dist > LifeRange(f.len) + 20.0f) continue;                      // big animals can be seen from further away
        if (Vector3DotProduct(to, fwd) < -f.len * 2.0f) continue;          // behind you
        int sp = w.schools[f.school].sp;
        FishShape sh = FISH[sp].shape;
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(f.len, f.len, f.len),
                                  MatrixMultiply(MatrixRotateX(-f.pitch), MatrixRotateY(f.yaw))),
                                  MatrixTranslate(f.pos.x, f.pos.y, f.pos.z));
        m.m3 = f.phase;                                                     // tail beat, read by WORLD_VS_INSTANCED
        m.m7 = sh == BODY_SHARK ? 0.07f : sh == BODY_SQUID ? 0.10f : sh == BODY_JELLY ? 0.06f : 0.11f;
        batch[sp].push_back(m);
    }
    for (int sp = 0; sp < FISH_SPECIES; sp++)
        if (!batch[sp].empty()) DrawMeshInstanced(w.fishMesh[sp], g.fishMat, batch[sp].data(), (int)batch[sp].size());
    for (const Walker& c : w.walkers) {         // crabs on the deep seafloor
        if (Vector3Distance(c.pos, cam.position) > WALKER_RANGE) continue;
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(2.2f, 2.2f, 2.2f), MatrixRotateY(c.heading)),
                                  MatrixTranslate(c.pos.x, c.pos.y, c.pos.z));
        DrawMesh(w.crabMesh, g.worldMat, m);
    }
    for (const Bird& b : w.birds) {             // seabirds circling the islands
        float a = b.a0 + t * b.speed / b.R;
        Vector3 p = { b.c.x + cosf(a) * b.R, b.alt + 3.0f * sinf(t * 0.4f + b.seed), b.c.z + sinf(a) * b.R };
        float sgn = b.speed > 0 ? 1.0f : -1.0f;
        Vector3 dir = { -sinf(a) * sgn, 0, cosf(a) * sgn };
        float flap = (sinf(t * 2.0f + b.seed) > 0.3f) ? sinf(t * 9.0f + b.seed) * 0.6f : 0.12f;   // flap, then glide
        Matrix body = MatrixMultiply(MatrixMultiply(MatrixScale(1.8f, 1.8f, 1.8f),
                                     MatrixMultiply(MatrixRotateZ(-0.3f * sgn), MatrixRotateY(atan2f(dir.x, dir.z)))),
                                     MatrixTranslate(p.x, p.y, p.z));
        DrawMesh(w.birdBody, g.worldMat, body);
        DrawMesh(w.birdWing, g.worldMat, MatrixMultiply(MatrixMultiply(MatrixTranslate(0.06f, 0, 0), MatrixRotateZ(flap)), body));
        DrawMesh(w.birdWing, g.worldMat, MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixTranslate(0.06f, 0, 0), MatrixScale(-1, 1, 1)),
                                                                       MatrixRotateZ(-flap)), body));
    }
}

static void DrawOcean(const World& w, Camera3D cam, OceanGfx& g, int sw, int sh) {
    const OceanEnv& e = ENVS[w.loc];
    ClearBackground(ToColor(e.waterDeep));

    SetEnvUniforms(g.sky, w, cam.position);
    SetEnvUniforms(g.world, w, cam.position);
    SetEnvUniforms(g.fish, w, cam.position);
    SetEnvUniforms(g.creature, w, cam.position);
    SetEnvUniforms(g.sand, w, cam.position);
    SetEnvUniforms(g.water, w, cam.position);
    g.waterMat.maps[MATERIAL_MAP_DIFFUSE].texture  = w.shoreTex.id > 0 ? w.shoreTex : g.whiteTex;
    UpdateTexture(g.rippleTex, w.ripple.cur.data());
    g.waterMat.maps[MATERIAL_MAP_SPECULAR].texture = g.rippleTex;
    g.waterMat.maps[MATERIAL_MAP_NORMAL].texture   = g.sceneCopy.texture;
    int W = g.scene.texture.width, H = g.scene.texture.height;
    float aspect = (float)W / (float)H;
    SetU2(g.water, "screenSize", { (float)W, (float)H });
    SetU2(g.water, "rippleOrigin", { (w.ripple.ox - 0.5f) * w.ripple.cell, (w.ripple.oz - 0.5f) * w.ripple.cell });
    SetU1(g.water, "rippleSpan", RippleSim::N * w.ripple.cell);

    // ================= Pass 1: everything except the water surface =================
    BeginTextureMode(g.scene);
    ClearBackground(ToColor(e.waterDeep));
    BeginMode3DFar(cam, 0.3f, 20000.0f, aspect);
        // Sky dome follows the camera and writes no depth, so everything draws in front of it
        rlDisableBackfaceCulling(); rlDisableDepthMask();
        DrawMesh(g.skyMesh, g.skyMat, MatrixMultiply(MatrixScale(1000, 1000, 1000),
                 MatrixTranslate(cam.position.x, cam.position.y, cam.position.z)));
        rlEnableDepthMask(); rlEnableBackfaceCulling();

        // Seabed + land
        for (const Mesh& m : w.terrain)       DrawMesh(m, g.worldMat, MatrixIdentity());
        for (const Mesh& m : w.islandPatches) DrawMesh(m, g.worldMat, MatrixIdentity());

        // Plants, coral, animals, ice (two-sided)
        rlDisableBackfaceCulling();
        for (const Mesh& m : w.vegetation) DrawMesh(m, g.worldMat, MatrixIdentity());
        DrawLand(w, cam, aspect, g);
        DrawSand(w, cam, g);
        DrawSeabed(w, cam, aspect, g);
        DrawAnimals(w, cam, g);
        DrawCreatures(w, cam, g);
        for (size_t i = 0; i < w.bergs.size(); i++)
            DrawMesh(w.bergs[i], g.worldMat, MatrixTranslate(w.bergPos[i].x, 0, w.bergPos[i].z));
        for (const Floe& f : w.floes) {
            float y = Gerstner(w.waves, f.x, f.z, w.time, nullptr).y;
            Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(f.scale, 1, f.scale), MatrixRotateY(f.rot * DEG2RAD)),
                                      MatrixTranslate(f.x, y, f.z));
            DrawMesh(w.floeMesh, g.worldMat, m);
        }
        rlEnableBackfaceCulling();

        auto drawPlankton = [&]() {   // particles and bubbles in the water
            rlDrawRenderBatchActive(); rlDisableDepthMask();
            BeginBlendMode(BLEND_ADDITIVE);
            for (const Particle& p : w.plankton) {
                float dist = Vector3Distance(p.p, cam.position);
                float a = (w.under ? 0.6f : expf(p.p.y / 12.0f) * 0.8f) * (1.0f - Clamp(dist / 42.0f, 0.0f, 1.0f));
                if (a > 0.01f) DrawBillboard(cam, g.dot, p.p, p.size, Fade(e.planktonTint, a));
            }
            for (const Particle& p : w.bubbles)
                DrawBillboard(cam, g.dot, p.p, p.size * 2.5f, Fade({ 220, 245, 255, 255 }, 0.55f));
            EndBlendMode();
            BeginBlendMode(BLEND_ALPHA);                 // silt you kicked up, the colour of the sand
            for (const Particle& p : w.silt) {
                int k = (int)p.seed;
                Color c = (k >= 0 && k < (int)w.sand.groundColor.size()) ? w.sand.groundColor[k] : Color{ 200, 190, 170, 255 };
                c.a = 255;
                float a = 0.35f * (p.life / p.maxLife) * fminf(1.0f, (p.maxLife - p.life) * 3.0f);
                DrawBillboard(cam, g.dot, p.p, p.size, Fade(c, a));
            }
            EndBlendMode();
            rlDrawRenderBatchActive(); rlEnableDepthMask();
        };
        if (!w.under) drawPlankton();  // from above they're seen through (and bent by) the water
    EndMode3D();
    EndTextureMode();

    // Copy the picture so far; the water shader reads this copy to show the bent seabed beneath it
    rlBindFramebuffer(RL_READ_FRAMEBUFFER, g.scene.id);
    rlBindFramebuffer(RL_DRAW_FRAMEBUFFER, g.sceneCopy.id);
    rlBlitFramebuffer(0, 0, W, H, 0, 0, W, H, 0x00004000);   // 0x4000 = GL_COLOR_BUFFER_BIT
    rlBindFramebuffer(RL_READ_FRAMEBUFFER, 0);
    rlBindFramebuffer(RL_DRAW_FRAMEBUFFER, 0);

    // ================= Pass 2: the water surface and what's in front of it (same depth buffer) =================
    BeginTextureMode(g.scene);
    BeginMode3DFar(cam, 0.3f, 20000.0f, aspect);
        rlDisableBackfaceCulling();   // the water mesh follows you; waves are in world space so they don't slide
        for (const Mesh& m : g.waterMesh) DrawMesh(m, g.waterMat, MatrixTranslate(cam.position.x, 0, cam.position.z));
        rlEnableBackfaceCulling();
        if (w.under) drawPlankton();

        if (w.under) {                // shafts of sunlight
            Vector3 down = RefractV(Vector3Negate(SunDirection(e)), UP, 1.0f / 1.333f);
            Vector3 rayUp = Vector3Normalize(Vector3Negate(down));
            float strength = expf(-fmaxf(-cam.position.y, 0.0f) / 25.0f);
            rlDrawRenderBatchActive(); rlDisableDepthMask();
            BeginBlendMode(BLEND_ADDITIVE);
            for (const Particle& p : w.rays) {
                float a = 0.09f * strength * (0.55f + 0.45f * sinf(w.time * 0.5f + p.seed));
                Vector3 c = Vector3Add({ p.p.x, 0, p.p.z }, Vector3Scale(rayUp, -14.0f));
                DrawBillboardPro(cam, g.ray, { 0, 0, (float)g.ray.width, (float)g.ray.height }, c, rayUp,
                                 { p.size, 28.0f }, { p.size * 0.5f, 14.0f }, 0.0f, Fade({ 170, 235, 255, 255 }, a));
            }
            EndBlendMode();
            rlDrawRenderBatchActive(); rlEnableDepthMask();
        }

        // Particles in the air (hidden by the surface while diving)
        rlDrawRenderBatchActive(); rlDisableDepthMask();
        BeginBlendMode(BLEND_ALPHA);
        for (const Particle& p : w.ambient) {
            if (e.ambientKind == 1) DrawBillboard(cam, g.dot, p.p, p.size, Fade(WHITE, 0.9f));
            else                    DrawBillboard(cam, g.dot, p.p, p.size, Fade(ToColor(e.skyHorizon), 0.05f));
        }
        for (const Particle& p : w.spray)
            DrawBillboard(cam, g.dot, p.p, p.size, Fade(WHITE, 0.75f * p.life / p.maxLife));
        EndBlendMode();
        rlDrawRenderBatchActive(); rlEnableDepthMask();
    EndMode3D();
    EndTextureMode();

    // Show the finished picture (no blending, so it can't go see-through)
    rlDrawRenderBatchActive(); rlDisableColorBlend();
    DrawTexturePro(g.scene.texture, { 0, 0, (float)W, (float)-H }, { 0, 0, (float)sw, (float)sh }, { 0, 0 }, 0.0f, WHITE);
    rlDrawRenderBatchActive(); rlEnableColorBlend();

    // ---- HUD ----
    if (w.under) DrawRectangle(0, 0, sw, sh, Fade(ToColor(Vector3Scale(e.waterDeep, 0.6f)), 0.12f));
    int big = sh / 26, small = sh / 48;
    float seabed = LocationHeight(w.loc, w.pos.x, w.pos.z);
    int fps = GetFPS();                                                     // frame-rate counter, top left
    Color fpsCol = fps >= 60 ? LIME : fps >= 30 ? YELLOW : RED;
    const char* fpsTxt = TextFormat("FPS: %d", fps);
    DrawText(fpsTxt, 24 + 1, 14 + 1, small, Fade(BLACK, 0.5f));
    DrawText(fpsTxt, 24, 14, small, fpsCol);
    int top = 14 + small + 10;                                              // everything else starts below it
    DrawText(e.name, 24 + 2, top + 2, big, Fade(BLACK, 0.4f));
    DrawText(e.name, 24, top, big, WHITE);
    const char* depthTxt = w.under
        ? TextFormat("Depth: %s    Seafloor: %s below you", FormatMetres(-w.pos.y), FormatMetres(fmaxf(w.pos.y - seabed, 0.0f)))
        : w.pos.y > EYE + 3.0f ? TextFormat("Altitude: %s above the sea    Seafloor: %s below the surface", FormatMetres(w.pos.y), FormatMetres(fmaxf(-seabed, 0.0f)))
        : TextFormat("Seafloor: %s below the surface", FormatMetres(fmaxf(-seabed, 0.0f)));
    DrawText(depthTxt, 24, top + big + 8, small, Fade(WHITE, 0.9f));
    // Conditions panel (all locations)
    float depthNow = w.under ? fmaxf(-w.pos.y, 0.0f) : 0.0f;
    float hours = fmodf(START_HOUR[w.loc] + w.clock / 3600.0f, 24.0f);
    int hh = (int)hours, mm = (int)((hours - hh) * 60.0f);
    const char* info[3] = {
        TextFormat("Temperature: water %.1f°C   air %.0f°C", WaterTemperature(w.loc, depthNow), AIR_TEMP[w.loc]),
        TextFormat("Time of day: %02d:%02d", hh, mm),
        TextFormat("Active fish: %d", (int)w.fish.size()),
    };
    for (int i = 0; i < 3; i++) DrawText(info[i], 24, top + big + 8 + (small + 6) * (i + 1), small, Fade(WHITE, 0.9f));
    const char* help = "Mouse: look    Wheel: zoom    WASD: swim    Shift: faster    Ctrl: dive    Space: rise / fly    N / B: time travel    Esc: back";
    DrawText(help, (sw - MeasureText(help, small)) / 2, sh - small - 20, small, Fade(WHITE, 0.8f));
    float cr = sh / 22.0f, cy = cr + small * 1.7f + 10.0f;                 // leave room above for the "N"
    DrawCompass(sw / 2.0f, cy, cr, FACING[w.loc] - w.yaw * RAD2DEG, small);
    DrawTimeline(sw / 2.0f, cy + cr + small * 2.3f + small + 18.0f, sh * 0.45f, w.year, small);
}

// Soft vertical streak used for the underwater light shafts
static Texture2D MakeRayTexture() {
    const int W = 32, H = 256;
    Color* px = (Color*)MemAlloc(W * H * sizeof(Color));
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float u = (x + 0.5f) / W, v = (y + 0.5f) / H;   // v = 0 at the surface end
            float a = powf(1.0f - fabsf(2.0f * u - 1.0f), 1.5f) * SmoothStepF(0.0f, 0.08f, v) * powf(1.0f - v, 1.3f);
            px[y * W + x] = { 255, 255, 255, (unsigned char)(a * 255) };
        }
    Image img = { px, W, H, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
    return t;
}

// =====================================================================
//  MAIN
// =====================================================================
int main() {
    InitWindow(800, 600, "Ocean Hackathon");   // temporary size, must come first
    SetExitKey(KEY_NULL);                      // Esc is handled per screen below
    // Find the PNGs: next to the program, or inside a Mac .app bundle (Contents/Resources)
    ChangeDirectory(GetApplicationDirectory());
    if (DirectoryExists("../Resources")) ChangeDirectory("../Resources");

    int monitor = GetCurrentMonitor();
    int screenWidth  = GetMonitorWidth(monitor);
    int screenHeight = GetMonitorHeight(monitor);
    SetWindowSize(screenWidth, screenHeight);
    SetWindowPosition((GetMonitorWidth(monitor) - screenWidth) / 2,
                      (GetMonitorHeight(monitor) - screenHeight) / 2);

    // ---- Backgrounds ----
    Texture2D bgStart = LoadTexture("BeginningScreen.png");
    if (bgStart.id == 0) TraceLog(LOG_ERROR, "BeginningScreen.png failed to load!");
    Texture2D bg = LoadTexture("TitleScreenBackground.png");      // location selector background
    if (bg.id == 0) TraceLog(LOG_ERROR, "Background failed to load!");

    Rectangle dst      = { 0, 0, (float)screenWidth, (float)screenHeight };
    Rectangle srcStart = CoverSource(bgStart, screenWidth, screenHeight, 0.5f);   // tweak 0.5 to shift the crop up/down
    Rectangle src      = CoverSource(bg,      screenWidth, screenHeight, 0.5f);

    // ---- Location icons (must load after InitWindow) ----
    Texture2D icons[3];
    const char* iconFiles[3] = { "L1_Icon.png", "L2_Icon.png", "L3_Icon.png" };
    for (int i = 0; i < 3; i++) {
        icons[i] = LoadTexture(iconFiles[i]);
        if (icons[i].id == 0) TraceLog(LOG_ERROR, "%s failed to load!", iconFiles[i]);
        else SetTextureFilter(icons[i], TEXTURE_FILTER_BILINEAR);   // smoother when scaled
    }

    // ---- 3D ocean resources (shared by all locations) ----
    OceanGfx gfx;
    gfx.sky   = LoadShaderParts({ SKY_VS },                                             { GLSL_COMMON, SKY_FS },                              "Sky");
    gfx.world = LoadShaderParts({ WORLD_VS },                                           { GLSL_COMMON, WORLD_FS },                            "World");
    gfx.water = LoadShaderParts({ WATER_VS, GLSL_GERSTNER, GLSL_SHORE, GLSL_RIPPLE, WATER_VS_MAIN },
                                { GLSL_COMMON, GLSL_GERSTNER, GLSL_SHORE, GLSL_RIPPLE, WATER_FS }, "Water");
    gfx.skyMat   = LoadMaterialDefault(); gfx.skyMat.shader   = gfx.sky;
    gfx.worldMat = LoadMaterialDefault(); gfx.worldMat.shader = gfx.world;
    gfx.fish     = LoadShaderParts({ WORLD_VS_INSTANCED }, { GLSL_COMMON, WORLD_FS }, "Fish");
#if RAYLIB_VERSION_MAJOR >= 6     // raylib 6 moved where the per-instance matrix is hooked up
    gfx.fish.locs[SHADER_LOC_VERTEX_INSTANCETRANSFORM] = GetShaderLocationAttrib(gfx.fish, "instanceTransform");
#else
    gfx.fish.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocationAttrib(gfx.fish, "instanceTransform");
#endif
    gfx.fishMat  = LoadMaterialDefault(); gfx.fishMat.shader  = gfx.fish;
    gfx.creature = LoadShaderParts({ CREATURE_VS }, { GLSL_COMMON, WORLD_FS }, "Creature");
#if RAYLIB_VERSION_MAJOR >= 6
    gfx.creature.locs[SHADER_LOC_VERTEX_INSTANCETRANSFORM] = GetShaderLocationAttrib(gfx.creature, "instanceTransform");
#else
    gfx.creature.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocationAttrib(gfx.creature, "instanceTransform");
#endif
    gfx.creatureMat = LoadMaterialDefault(); gfx.creatureMat.shader = gfx.creature;
    gfx.sand = LoadShaderParts({ SAND_VS }, { GLSL_COMMON, WORLD_FS }, "Sand");
#if RAYLIB_VERSION_MAJOR >= 6
    gfx.sand.locs[SHADER_LOC_VERTEX_INSTANCETRANSFORM] = GetShaderLocationAttrib(gfx.sand, "instanceTransform");
#else
    gfx.sand.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocationAttrib(gfx.sand, "instanceTransform");
#endif
    gfx.sandMat = LoadMaterialDefault(); gfx.sandMat.shader = gfx.sand;
    gfx.waterMat = LoadMaterialDefault(); gfx.waterMat.shader = gfx.water;
    gfx.whiteTex = gfx.waterMat.maps[MATERIAL_MAP_DIFFUSE].texture;
    gfx.skyMesh  = GenMeshSphere(1.0f, 24, 32);
    std::vector<float> wax = WarpedAxis(400, 12000.0f, 0.006f);   // flat grid, waves are added in the shader
    BuildTiledGrid(gfx.waterMesh, wax, wax, [](float, float) { return 0.0f; }, nullptr, false);
    Image dotImg = GenImageGradientRadial(32, 32, 0.0f, WHITE, BLANK);
    gfx.dot = LoadTextureFromImage(dotImg);
    UnloadImage(dotImg);
    gfx.ray = MakeRayTexture();
    gfx.scene     = LoadRenderTexture(screenWidth, screenHeight);
    gfx.sceneCopy = LoadRenderTexture(screenWidth, screenHeight);
    SetTextureFilter(gfx.sceneCopy.texture, TEXTURE_FILTER_BILINEAR);   // smooth refraction instead of pixel jumps
    Image rippleImg = { MemAlloc(RippleSim::N * RippleSim::N * sizeof(float)), RippleSim::N, RippleSim::N, 1, PIXELFORMAT_UNCOMPRESSED_R32 };
    gfx.rippleTex = LoadTextureFromImage(rippleImg);
    UnloadImage(rippleImg);
    SetTextureFilter(gfx.rippleTex, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(gfx.rippleTex, TEXTURE_WRAP_CLAMP);

    World world;
    Camera3D cam = {};
    cam.fovy = 70.0f;
    cam.projection = CAMERA_PERSPECTIVE;
    cam.up = { 0, 1, 0 };
    int pendingLocation = -1;

    // =====================================================
    //  START SCREEN LAYOUT
    // =====================================================
    const char* startTitle = "Marine Climate Change";
    int startTitleSize = screenHeight / 11;
    int startTitleX    = (screenWidth - MeasureText(startTitle, startTitleSize)) / 2;
    int startTitleY    = screenHeight * 18 / 100;

    int startBtnW = screenWidth  * 30 / 100;
    int startBtnH = screenHeight * 12 / 100;
    Rectangle startBtn = { (screenWidth - startBtnW) / 2.0f, screenHeight * 0.34f, (float)startBtnW, (float)startBtnH };
    float startBorder  = screenHeight * 0.004f + 2;

    const char* startLabel = "Start your dive";
    int startLabelSize = startBtnH * 40 / 100;
    while (startLabelSize > 1 && MeasureText(startLabel, startLabelSize) > startBtnW - 60) startLabelSize--;

    const Color startFill      = {  25,  85, 125, 255 };
    const Color startFillHover = {  40, 130, 170, 255 };

    // =====================================================
    //  LOCATION SCREEN LAYOUT
    // =====================================================
    // ---- Title: centered horizontally ----
    const char* title = "Choose Your Location";
    int fontSize = screenHeight / 10;
    int textY    = screenHeight / 10;
    int textX    = (screenWidth - MeasureText(title, fontSize)) / 2;

    // ---- Three location cards ----
    int cardY    = textY + fontSize + screenHeight / 20;
    int cardH    = screenHeight - cardY - screenHeight / 10;
    int cardW    = screenWidth * 27 / 100;
    int cardGap  = screenWidth * 45 / 1000;
    int shiftLeft = screenWidth * 3 / 100;
    int cardsX   = (screenWidth - (cardW * 3 + cardGap * 2)) / 2 - shiftLeft;
    int nameH    = cardH * 12 / 100;
    float iconPad = cardW * 0.06f;                              // breathing room around each icon

    const char* names[3] = { ENVS[0].name, ENVS[1].name, ENVS[2].name };   // names live in ENVS above
    Rectangle cards[3];
    for (int i = 0; i < 3; i++) {
        cards[i] = { (float)(cardsX + i * (cardW + cardGap)), (float)cardY, (float)cardW, (float)cardH };
    }

    int nameSize = nameH / 2;
    for (int i = 0; i < 3; i++) {
        while (nameSize > 1 && MeasureText(names[i], nameSize) > cardW - 40) nameSize--;
    }

    // ---- Settings/credits circle ----
    int     circleR = screenHeight * 35 / 1000;
    Vector2 circleC = { (float)(cardsX + circleR), screenHeight * 0.078f };

    // ---- Arrow + label pointing at the circle ----
    const char* circleLabel = "Credits / Settings";
    int   circleLabelSize = screenHeight / 32;
    float arrowTipX   = circleC.x + circleR + screenWidth * 0.008f;
    float arrowTailX  = arrowTipX + screenWidth * 0.05f;
    float arrowHead   = screenHeight * 0.015f;
    float labelX      = arrowTailX + screenWidth * 0.008f;
    float labelY      = circleC.y - circleLabelSize / 2.0f;

    // ---- Back button: mirror image of the credits/settings circle (top-right) ----
    Vector2 backC = { screenWidth - circleC.x, circleC.y };
    const char* backLabel = "Back";
    int   backLabelW  = MeasureText(backLabel, circleLabelSize);
    float backTipX    = backC.x - circleR - screenWidth * 0.008f;
    float backTailX   = backTipX - screenWidth * 0.05f;
    float backLabelX  = backTailX - screenWidth * 0.008f - backLabelW;

    const Color edge      = {  60, 130, 145, 255 };
    const Color edgeHover = { 130, 235, 235, 255 };
    const Color textCol   = { 150, 255, 250, 255 };

    Screen screen = SCREEN_START;
    bool quit = false;

    SetTargetFPS(0);                 // no frame-rate cap
    while (!WindowShouldClose() && !quit) {
        // ---- Input ----
        Vector2 mouse = GetMousePosition();
        bool hoverAny = false;

        if (screen == SCREEN_START) {
            bool hover = CheckCollisionPointRec(mouse, startBtn);
            hoverAny = hover;
            if ((hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || IsKeyPressed(KEY_ENTER)) {
                screen = SCREEN_LOCATIONS;
            }
            if (IsKeyPressed(KEY_ESCAPE)) quit = true;
        } else if (screen == SCREEN_LOCATIONS) {
            bool overCircle = CheckCollisionPointCircle(mouse, circleC, (float)circleR);
            if (overCircle) hoverAny = true;
            if (overCircle && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                // TODO: open settings / credits screen
            }

            bool overBack = CheckCollisionPointCircle(mouse, backC, (float)circleR);
            if (overBack) hoverAny = true;
            if (overBack && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                screen = SCREEN_START;
            }

            for (int i = 0; i < 3; i++) {
                if (CheckCollisionPointRec(mouse, cards[i])) {
                    hoverAny = true;
                    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                        pendingLocation = i;            // built after the loading frame is shown
                        screen = SCREEN_LOADING;
                    }
                }
            }
            if (IsKeyPressed(KEY_ESCAPE)) quit = true;
        } else if (screen == SCREEN_OCEAN) {
            UpdateOcean(world, cam, GetFrameTime());
            if (IsKeyPressed(KEY_ESCAPE)) {
                EnableCursor();
                screen = SCREEN_LOCATIONS;
            }
        }
        if (screen != SCREEN_OCEAN) SetMouseCursor(hoverAny ? MOUSE_CURSOR_POINTING_HAND : MOUSE_CURSOR_DEFAULT);

        // ---- Drawing ----
        BeginDrawing();
            ClearBackground(RAYWHITE);

            if (screen == SCREEN_START) {
                DrawTexturePro(bgStart, srcStart, dst, (Vector2){ 0, 0 }, 0.0f, WHITE);

                // Title with a soft drop shadow
                int shadow = screenHeight / 250 + 2;
                DrawText(startTitle, startTitleX + shadow, startTitleY + shadow, startTitleSize, Fade(BLACK, 0.35f));
                DrawText(startTitle, startTitleX, startTitleY, startTitleSize, WHITE);

                // Start button: pulsing glow, white border, filled rounded body
                bool hover = CheckCollisionPointRec(mouse, startBtn);
                float pulse = 0.5f + 0.5f * sinf((float)GetTime() * 2.0f);
                float grow  = screenHeight * 0.008f * (1.0f + pulse);
                Rectangle glow = { startBtn.x - grow, startBtn.y - grow, startBtn.width + grow * 2, startBtn.height + grow * 2 };
                DrawRectangleRounded(glow, 0.5f, 24, Fade(WHITE, 0.08f + 0.10f * pulse));

                DrawRectangleRounded(startBtn, 0.5f, 24, Fade(WHITE, hover ? 1.0f : 0.85f));
                Rectangle inner = { startBtn.x + startBorder, startBtn.y + startBorder,
                                    startBtn.width - startBorder * 2, startBtn.height - startBorder * 2 };
                DrawRectangleRounded(inner, 0.5f, 24, hover ? startFillHover : startFill);
                DrawCenteredLabel(startBtn, startLabel, startLabelSize, WHITE);

                DrawFPS(10, 10);
            } else if (screen == SCREEN_LOCATIONS) {
                DrawTexturePro(bg, src, dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
                DrawPixelGrid(screenWidth, screenHeight, 100, 2);
                DrawText(title, textX, textY, fontSize, WHITE);

                // Circle button
                bool overCircle = CheckCollisionPointCircle(mouse, circleC, (float)circleR);
                DrawCircleV(circleC, (float)circleR, Fade(BLACK, overCircle ? 0.35f : 0.15f));
                DrawRing(circleC, circleR - 5.0f, (float)circleR, 0.0f, 360.0f, 48, overCircle ? edgeHover : textCol);

                // Arrow pointing left at the circle, with its label
                Vector2 tip  = { arrowTipX,  circleC.y };
                Vector2 tail = { arrowTailX, circleC.y };
                DrawLineEx(tail, tip, 3, textCol);
                DrawLineEx(tip, (Vector2){ tip.x + arrowHead, tip.y - arrowHead / 2 }, 3, textCol);
                DrawLineEx(tip, (Vector2){ tip.x + arrowHead, tip.y + arrowHead / 2 }, 3, textCol);
                DrawText(circleLabel, (int)labelX, (int)labelY, circleLabelSize, textCol);

                // Back button (mirrors the credits/settings button)
                bool overBack = CheckCollisionPointCircle(mouse, backC, (float)circleR);
                DrawCircleV(backC, (float)circleR, Fade(BLACK, overBack ? 0.35f : 0.15f));
                DrawRing(backC, circleR - 5.0f, (float)circleR, 0.0f, 360.0f, 48, overBack ? edgeHover : textCol);

                // Arrow pointing right at the circle, with its label on the left
                Vector2 bTip  = { backTipX,  backC.y };
                Vector2 bTail = { backTailX, backC.y };
                DrawLineEx(bTail, bTip, 3, textCol);
                DrawLineEx(bTip, (Vector2){ bTip.x - arrowHead, bTip.y - arrowHead / 2 }, 3, textCol);
                DrawLineEx(bTip, (Vector2){ bTip.x - arrowHead, bTip.y + arrowHead / 2 }, 3, textCol);
                DrawText(backLabel, (int)backLabelX, (int)labelY, circleLabelSize, textCol);

                // Location cards
                for (int i = 0; i < 3; i++) {
                    bool hover = CheckCollisionPointRec(mouse, cards[i]);
                    Rectangle c = cards[i];

                    DrawRectangleRec(c, Fade(BLACK, hover ? 0.35f : 0.15f));

                    // Icon in the drawing area (everything above the name strip)
                    Rectangle art = { c.x, c.y, c.width, c.height - nameH };
                    if (icons[i].id != 0) DrawTextureFit(icons[i], art, iconPad);
                    else DrawCenteredLabel(art, "Missing image", nameSize, Fade(textCol, 0.5f));

                    DrawRectangleLinesEx(c, 5, hover ? edgeHover : edge);

                    // Name strip: divider line + centered label
                    Rectangle strip = { c.x, c.y + c.height - nameH, c.width, (float)nameH };
                    DrawLineEx((Vector2){ strip.x, strip.y }, (Vector2){ strip.x + strip.width, strip.y }, 3, textCol);
                    DrawCenteredLabel(strip, names[i], nameSize, textCol);
                }

                DrawFPS(10, 10);
            } else if (screen == SCREEN_LOADING) {
                DrawTexturePro(bg, src, dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
                DrawRectangle(0, 0, screenWidth, screenHeight, Fade(BLACK, 0.55f));
                const char* msg = TextFormat("Heading to %s...", ENVS[pendingLocation].name);
                DrawCenteredLabel(dst, msg, screenHeight / 18, textCol);
            } else {
                DrawOcean(world, cam, gfx, screenWidth, screenHeight);
            }
        EndDrawing();

        // Build the chosen location after the loading message is on screen
        if (screen == SCREEN_LOADING) {
            BuildWorld(world, pendingLocation);
            UpdateOcean(world, cam, 0.0f);
            DisableCursor();
            screen = SCREEN_OCEAN;
        }
    }

    UnloadWorld(world);
    UnloadMesh(gfx.skyMesh);
    UnloadMeshes(gfx.waterMesh);
    UnloadShader(gfx.sky);
    UnloadShader(gfx.world);
    UnloadShader(gfx.water);
    UnloadShader(gfx.fish);
    MemFree(gfx.fishMat.maps);
    MemFree(gfx.skyMat.maps);
    MemFree(gfx.worldMat.maps);
    MemFree(gfx.waterMat.maps);
    UnloadTexture(gfx.dot);
    UnloadTexture(gfx.ray);
    UnloadTexture(gfx.rippleTex);
    UnloadRenderTexture(gfx.scene);
    UnloadRenderTexture(gfx.sceneCopy);

    UnloadTexture(bgStart);
    UnloadTexture(bg);
    for (int i = 0; i < 3; i++) UnloadTexture(icons[i]);
    CloseWindow();
    return 0;
}