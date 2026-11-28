// =====================================================================
//  OceanHeader.h - the types (structs and enums), shared constants and the
//  functions that OceanMain.cpp calls. The functions themselves live in
//  OceanHeader.cpp, and main() lives in OceanMain.cpp.
// =====================================================================
#pragma once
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
#include <unordered_map>
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"

enum Screen { SCREEN_START, SCREEN_LOCATIONS, SCREEN_MENU, SCREEN_CREDITS, SCREEN_SETTINGS, SCREEN_LOADING, SCREEN_OCEAN };

// =====================================================================
//  2D UI HELPERS (unchanged)
// =====================================================================
void DrawPixelGrid(int width, int height, int spacing, int labelEvery);

// Draws text centered horizontally and vertically inside a rectangle
void DrawCenteredLabel(Rectangle r, const char* text, int size, Color color);

// Draws a texture centered inside a rectangle, scaled to fit (keeps aspect ratio) with padding
void DrawTextureFit(Texture2D tex, Rectangle area, float padding);

// Source rectangle that makes a texture cover the whole screen (extra gets cropped).
// focusY: 0 = keep the top, 0.5 = center, 1 = keep the bottom
Rectangle CoverSource(Texture2D tex, int sw, int sh, float focusY);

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
//    Fram Strait         HAUSGARTEN station HG-IV (79.07 N, 4.10 E), the deep gateway between Greenland and Svalbard
//                        set on 8 October 2026 (in late November it would be polar night here - no sun at all)
//                        UTC+2 (Svalbard summer time)   sun 4.5 deg up at noon, compass 157 deg (SSE)   facing W
//                        (a low golden sun from about 09:45 to 17:15, then night and northern lights)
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

extern const OceanEnv ENVS[3];

// ---------------- The moon (and the sun's sky position for working out its phase and the tides) ----------------
// Low-precision formulas (the ones in the SunCalc library, after Meeus): about 1 degree accurate - plenty for a sky.
struct SkyBody { double ra, dec, dist; };                          // right ascension, declination (radians), km

struct MoonInfo { Vector3 dir; float altitude, illum, phase; };   // phase: 0 new, 0.25 first quarter, 0.5 full, 0.75 last quarter

// Small deterministic random generator (same chunk -> same coral every time)
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed * 2654435761u + 0x9E3779B9u) { if (s == 0) s = 1; for (int i = 0; i < 4; i++) next(); }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float f() { return (next() & 0xFFFFFF) / 16777216.0f; }
    float r(float a, float b) { return a + (b - a) * f(); }
    int   i(int a, int b) { return a + (int)(f() * (b - a + 1)); }     // inclusive
};

// ---- Great Barrier Reef islands ----
struct ReefIsland { float x, z, r, peak; bool cay; };

// =====================================================================
//  WAVES (same Gerstner formula on the CPU and in the shader)
// =====================================================================
struct OceanWave { float dx, dz, steep, length; };

static const int WAVE_COUNT = 12;
// Shader source code (GLSL), defined in OceanHeader.cpp
extern const char* GLSL_COMMON;
extern const char* GLSL_GERSTNER;
extern const char* GLSL_SHORE;
extern const char* GLSL_RIPPLE;
extern const char* SKY_VS;
extern const char* SKY_FS;
extern const char* WORLD_VS;
extern const char* WORLD_VS_INSTANCED;
extern const char* WORLD_FS;
extern const char* WATER_VS;
extern const char* WATER_VS_MAIN;
extern const char* WATER_FS;

// The moon's face: NASA's full-moon photo (public domain), cropped to the disc and shrunk to 128 x 128 greyscale.
// Kept inside the program so no image file has to ship with the game (pixels in OceanHeader.cpp).
static const int MOON_TEX_SIZE = 128;

extern const unsigned char MOON_PIXELS[MOON_TEX_SIZE * MOON_TEX_SIZE];

Shader LoadShaderParts(std::initializer_list<const char*> vs, std::initializer_list<const char*> fs, const char* name);

// =====================================================================
//  MESH BUILDING
// =====================================================================
// Uploads a non-indexed, flat-shaded mesh and frees the CPU copy
Mesh MakeMesh(const std::vector<Vector3>& pos, const std::vector<Vector3>& nrm, const std::vector<Color>* col);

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
void BuildTiledGrid(std::vector<Mesh>& out, const std::vector<float>& ax, const std::vector<float>& az,
                           const std::function<float(float, float)>& heightFn,
                           const std::function<Color(float, float, float, float)>& colorFn, bool skirt,
                           std::vector<float>* heightsOut = nullptr);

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
std::vector<float> WarpedAxis(int n, float R, float k);

enum TubeCap { CAP_NONE, CAP_SOLID, CAP_HOLLOW };

struct Obstacle { float x, z, r, top; };

// ---------------- ICE (Fram Strait) ----------------
// An iceberg's shape, kept for collisions: radius around it (A directions) at each height level
struct BergShape {
    Vector3 pos;
    static const int A = 48;
    std::vector<float> levelY;          // heights of the levels, top (cliff rim) to bottom
    std::vector<float> R;               // levelY.size() * A radii
    float top = 0;                      // highest point
    int type = 0;
    std::vector<Vector3> spots;         // flat places on top (local), where penguins can stand
    float radiusAt(float y, float ang) const {   // 0 when y is above / below the berg
        if (levelY.empty() || y > levelY.front() + 0.5f || y < levelY.back()) return 0.0f;
        int l = 0;
        while (l + 1 < (int)levelY.size() - 1 && y < levelY[l + 1]) l++;
        float t = Clamp((levelY[l] - y) / fmaxf(levelY[l] - levelY[l + 1], 0.001f), 0.0f, 1.0f);
        float fa = ang / (2.0f * PI) * A; fa -= floorf(fa / A) * A;
        int a0 = (int)fa % A, a1 = (a0 + 1) % A; float u = fa - floorf(fa);
        float r0 = Lerp(R[l * A + a0], R[l * A + a1], u), r1 = Lerp(R[(l + 1) * A + a0], R[(l + 1) * A + a1], u);
        return Lerp(r0, r1, t);
    }
};

enum BergType { BERG_TABULAR, BERG_DOME, BERG_PINNACLE, BERG_BLOCKY };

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
    int loc = 0;               // 0 = Great Barrier Reef, 1 = Monterey Canyon, 2 = Fram Strait
    bool fromSurface = false;  // true: hMin/hMax are depths below the surface instead of heights above the bottom
};

struct FishSchool { int sp; Vector3 pos, vel, target; float speed; std::vector<int> members; };

struct Fish { int school; Vector3 pos, vel, offset; float len, phase, yaw, pitch; };

struct SeaTurtle { Vector3 pos, vel, target; float yaw, pitch, seed; };

struct Walker { Vector3 pos; float heading, speed, seed; };   // crabs walking along the deep seafloor

struct Particle { Vector3 p, v; float life, maxLife, size, seed; };

struct Floe { float x, z, scale, rot; };

struct Orca { Vector3 pos, vel; float phase, breath, seed; int pod; Vector3 slot; };

// A penguin: standing on a floe (floe >= 0), on an iceberg (berg >= 0), or swimming (both -1)
struct Penguin { int floe, berg; Vector3 at; float yaw, seed; bool walker; };

struct CoralChunk { int cx, cz; Mesh mesh; std::vector<Obstacle> obs; int level = 0; };   // level: 0 = full detail, 1 = lighter (reef, further out)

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

// A sea monster's pose: where it is, which way it faces, how wide its jaws are open
struct MonsterPose { Vector3 pos, fwd, up; float jaw, tail, scale; };

struct Lurker { Vector3 home, pos, fwd; float angle, radius, speed, height, seed; };

// A piece of rubbish (or a dead fish): 'rank' 0..1 decides from what pollution level on it's there
struct Litter { Vector3 pos; float yaw, roll, scale, rank, seed, depthFrac; int kind; bool ok; };

struct World {
    int loc = -1;
    std::vector<Mesh> terrain, islandPatches, vegetation;
    std::vector<CoralChunk> chunks;
    std::vector<FarTile> tiles;                   // low-detail seabed life out to 2 km
    std::unordered_set<long long> tileKeys;
    Texture2D shoreTex = {};
    std::vector<Mesh> bergs;
    std::vector<BergShape> bergShape;   // where each iceberg is and its outline (for bumping into it)
    // Fram Strait extras: lighthouse, orcas, penguins (see FRAM EXTRAS)
    Mesh isletMesh = {}, towerMesh = {}, orcaBody = {}, orcaFlukes = {}, penguinMesh = {};
    BergShape isletShape;
    bool hasLighthouse = false;
    Vector3 isletPos = {}, beaconPos = {};
    std::vector<Orca> orcas;
    std::vector<Penguin> penguins;
    Mesh floeMesh = {};
    std::vector<Floe> floes;
    Mesh turtleMesh = {}, crabMesh = {}, birdBody = {}, birdWing = {};
    std::vector<Bird> birds;
    std::vector<Critter> turtles, crabs;
    OceanWave waves[WAVE_COUNT];
    float waveAmp = 0;
    OceanWave baseWaves[WAVE_COUNT];   // the waves as the location defines them; the wind of the hour scales them
    float baseWaveAmp = 0;
    float windFactor = 1.0f;           // 1 = average wind for this place; more in the afternoon breeze
    float waveHs = 0.0f;               // "significant" wave height (what a sailor would call the wave height), m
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
    float timeShift = 0;         // hours added with J / taken away with H
    float timeHold = 0;          // how long J or H has been held
    float year = 1950.0f;        // timeline year (N / B): pollution builds up as it goes on. Kept when you switch location.
    float yearHold = 0;          // how long N or B has been held
    float breath = 2.0f;         // seconds until you breathe out bubbles
    // player
    Vector3 pos = { 0, 3, 0 };
    Vector3 vel = { 0, 0, 0 };
    float yaw = 0, pitch = -0.08f;
    float dive = 0;              // metres below the floating eye height (0 = at the surface, never negative)
    bool under = false;
    bool lampOff = false;        // F switches your flashlight off / on
    Vector3 up = { 0, 1, 0 };
    int lookSkip = 0;
    // ---- pollution (gets worse with the year, see Pollution) ----
    std::vector<Mesh> trashMesh;          // one per TrashKind
    std::vector<Litter> floating, sunk, deadFish, deadMonsters;
    std::vector<Particle> micro;          // microplastics: life = when it shows up (0..1), maxLife = colour
    // ---- sea monsters at the bottom of the canyon and the Fram Strait (see MONSTERS) ----
    Mesh monBody = {}, monUpper = {}, monLower = {}, monTail = {};
    std::vector<Lurker> lurkers;
    float scareT = -1.0f;        // seconds into the jumpscare (-1 = none happening)
    float scareCooldown = 0.0f;  // seconds until one can happen again
    float bottomTime = 0.0f;     // how long you've been down at the bottom
    float scareDelay = 2.0f;     // ...how long before one comes for you
    float scareSide = 0.0f, scaleScare = 1.0f;
    Vector3 scareHold = {}, scareAway = {};
    MonsterPose scarePose = {};
    float shake = 0.0f;          // camera shake (metres)
};

void UnloadMeshes(std::vector<Mesh>& v);

void UnloadWorld(World& w);

enum DeepKind { DK_BUBBLEGUM, DK_BAMBOO, DK_SPONGE, DK_ANEMONE, DK_SOFT };

// =====================================================================
//  MONSTERS: the (made-up) beasts at the bottom of Monterey Canyon and the Fram Strait
//  Built from blocks, each face split into little squares of slightly different shades (a pixel-art look).
//  Long boxy jaws lined with teeth, a glowing lure on a stalk over the mouth, ragged fins at the tail.
// =====================================================================
struct BlockPalette { Color c[4]; };

enum TrashKind { TR_BOTTLE_CLEAR, TR_BOTTLE_GREEN, TR_BAG_WHITE, TR_BAG_BLUE, TR_CAN, TR_FOAM, TR_TYRE, TR_JERRYCAN,
                 TR_FLIPFLOP, TR_NET, TR_BUOY, TR_CRATE, TRASH_KINDS };

void BuildWorld(World& w, int loc);

extern Sound g_scareSound;   // made in main() (see MakeScareSound); silent if there is no audio device
extern bool  g_haveAudio;

void UpdateOcean(World& w, Camera3D& cam, float dt);

struct OceanGfx {
    Texture2D moonTex;   // photo of the moon (sky shader only)
    Shader sky, world, water, fish;
    Material skyMat, worldMat, waterMat, fishMat;
    Mesh skyMesh;
    std::vector<Mesh> waterMesh;
    Texture2D dot, ray, whiteTex, rippleTex;
    RenderTexture2D scene, sceneCopy;   // the frame is drawn here first so the water can show what's under it
};

struct InfoCell { int icon; std::string label, value; };

enum { IC_DEPTH, IC_FLOOR, IC_WATER, IC_AIR, IC_TIDE, IC_CURRENT, IC_WAVES, IC_FISH, IC_ICE, IC_MOON };

void DrawOcean(const World& w, Camera3D cam, OceanGfx& g, int sw, int sh);

// Soft vertical streak used for the underwater light shafts
Texture2D MakeRayTexture();

// =====================================================================
//  JUMPSCARE SOUND
// =====================================================================
// The jumpscare's sound, made from scratch (no sound files needed): a rushing swell as it comes at you,
// a heavy hit when it arrives, then a growling, shrieking roar.
Sound MakeScareSound();

// =====================================================================
//  GRAPHICS SETTINGS (the Settings screen): four quality presets
// =====================================================================
enum Quality { Q_LOW, Q_MEDIUM, Q_HIGH, Q_ULTRA, Q_COUNT };
struct GraphicsSettings {
    const char* name;
    const char* blurb;      // shown on the settings card ('\n' = new line)
    float renderScale;      // the 3D picture is drawn at this fraction of the screen's resolution (2 = supersampled)
    bool  pixelated;        // blow the picture up with hard pixel edges instead of smoothing
    int   chunkRange;       // full-detail seabed squares (40 m) drawn in every direction around you
    float viewDist;         // metres: far seabed life and animals are drawn out to here
    float farLodScale;      // how far away the far seabed keeps its smaller objects
    int   plankton;         // specks floating in the water around you
    int   waterGrid;        // water surface mesh: this many vertices along each side
    int   fishScale;        // schools of each (small) fish species
};
extern const GraphicsSettings QUALITY[Q_COUNT];
extern int g_quality;                       // index into QUALITY (starts on High)
const GraphicsSettings& Gfx();              // the settings in use right now
void ApplyRenderScale(OceanGfx& g, int sw, int sh);   // (re)makes the 3D picture's render targets
void BuildWaterMesh(OceanGfx& g);                     // (re)builds the water surface mesh
Texture2D MakeQualityPreview(int quality, int w, int h);   // little picture showing what each preset looks like

// Menu art (ocean-themed buttons)
void DrawGear(Vector2 c, float r, float angle, Color col);
void DrawShell(Vector2 c, float r, Color col);
void DrawPorthole(Vector2 c, float r, bool hover, float t, int icon, Color edgeCol);   // icon: 0 = shell, 1 = gear
void DrawRisingBubbles(int sw, int sh, float t, int count);