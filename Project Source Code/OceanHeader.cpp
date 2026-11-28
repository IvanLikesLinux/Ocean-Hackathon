// =====================================================================
//  OceanHeader.cpp - all the functions (world building, simulation,
//  shaders, drawing). Types are in OceanHeader.h; main() is in OceanMain.cpp.
// =====================================================================
#include "OceanHeader.h"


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
//    Fram Strait         HAUSGARTEN station HG-IV (79.07 N, 4.10 E), the deep gateway between Greenland and Svalbard
//                        set on 8 October 2026 (in late November it would be polar night here - no sun at all)
//                        UTC+2 (Svalbard summer time)   sun 4.5 deg up at noon, compass 157 deg (SSE)   facing W
//                        (a low golden sun from about 09:45 to 17:15, then night and northern lights)
// =====================================================================

const OceanEnv ENVS[3] = {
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
    {   // ---- Fram Strait: the deep Arctic gateway, at the HAUSGARTEN observatory (seafloor ~2,460 m) ----
        // Measured here: the HG-IV lander sits at 2,452 m and the HG-IV moorings at ~2,480 m (AWI). Open water over
        // the warm West Spitsbergen Current, with the sea-ice edge of the East Greenland Current off to the west.
        "Fram Strait",
        112.7f, 4.5f,                       // 12:00: low in the south-south-east
        { 1.00f, 0.82f, 0.62f }, { 0.30f, 0.45f, 0.70f }, { 0.86f, 0.80f, 0.78f },
        0.55f, 0.00016f,                    // a cloudy winter sky, a bit of sea smoke
        { 0.02f, 0.12f, 0.18f }, { 0.04f, 0.18f, 0.26f },
        2600.0f, { 3.2f, 1.0f, 0.75f },     // clear Atlantic Water (exaggerated so the deep floor stays visible)
        0.75f, 1.30f, 200.0f, 0.35f, 14.0f, // a rough winter sea: swell from the south-west, whitecaps
        1, 1400, { 220, 240, 255, 255 }     // falling snow; marine snow in the water
    },
};

static const float AIR_TEMP[3]   = { 29.0f, 16.0f, -4.2f };    // °C, typical air for the date (Fram Strait: Ny-Ålesund's October normal)
static const float FACING[3]     = { 0.0f, 270.0f, 270.0f };   // compass direction you face on arrival (0 = north). Fram Strait: west, toward the ice edge
static const float START_HOUR[3] = { 12.0f, 12.0f, 12.0f };    // clock time when you arrive: noon everywhere
// Where each place really is, for working out the sun's position at any time of day (22 November 2026; Fram Strait 8 October)
static const float SITE_LAT[3] = { -18.8f, 36.8f, 79.07f };       // degrees (+ = north). Fram Strait: HAUSGARTEN HG-IV
static const float SITE_LON[3] = { 147.65f, -121.95f, 4.10f };    // degrees (+ = east)
static const float SITE_TZ[3]  = { 10.0f, -8.0f, 2.0f };          // hours from UTC
static const int   SITE_DAY[3] = { 326, 326, 281 };               // day of the year: 22 November; Fram Strait 8 October
// The sun's height above the horizon and compass direction (0 = north, 90 = east) at a local clock time.
// NOAA's solar-position approximation, plus the bending of light near the horizon.
static void SolarPosition(int loc, float localHours, float& elevationDeg, float& compassDeg) {
    float g = 2.0f * PI / 365.0f * (SITE_DAY[loc] - 1 + (localHours - 12.0f) / 24.0f);
    float eqTime = 229.18f * (0.000075f + 0.001868f * cosf(g) - 0.032077f * sinf(g) - 0.014615f * cosf(2 * g) - 0.040849f * sinf(2 * g));
    float decl = 0.006918f - 0.399912f * cosf(g) + 0.070257f * sinf(g) - 0.006758f * cosf(2 * g) + 0.000907f * sinf(2 * g)
               - 0.002697f * cosf(3 * g) + 0.00148f * sinf(3 * g);
    float solarMinutes = localHours * 60.0f + eqTime + 4.0f * SITE_LON[loc] - 60.0f * SITE_TZ[loc];
    float H = (solarMinutes / 4.0f - 180.0f) * DEG2RAD, lat = SITE_LAT[loc] * DEG2RAD;
    float el = asinf(sinf(lat) * sinf(decl) + cosf(lat) * cosf(decl) * cosf(H)) * RAD2DEG;
    if (el > -2.0f) el += (1.02f / tanf((el + 10.3f / (el + 5.11f)) * DEG2RAD)) / 60.0f;   // refraction lifts it slightly
    elevationDeg = el;
    compassDeg = fmodf(atan2f(sinf(H), cosf(H) * sinf(lat) - tanf(decl) * cosf(lat)) * RAD2DEG + 180.0f + 360.0f, 360.0f);
}

static double SiteJD(int loc, double localHours) {                // Julian date (1 Jan 2026 00:00 UTC = 2461041.5)
    return 2461041.5 + (SITE_DAY[loc] - 1) + (localHours - SITE_TZ[loc]) / 24.0;
}
static SkyBody EclipticToSky(double lon, double lat, double dist) {
    const double e = 23.4397 * DEG2RAD;
    return { atan2(sin(lon) * cos(e) - tan(lat) * sin(e), cos(lon)), asin(sin(lat) * cos(e) + cos(lat) * sin(e) * sin(lon)), dist };
}
static SkyBody MoonCoords(double d) {                             // d = days since J2000
    double L = (218.316 + 13.176396 * d) * DEG2RAD, M = (134.963 + 13.064993 * d) * DEG2RAD, F = (93.272 + 13.229350 * d) * DEG2RAD;
    return EclipticToSky(L + 6.289 * DEG2RAD * sin(M), 5.128 * DEG2RAD * sin(F), 385001.0 - 20905.0 * cos(M));
}
static SkyBody SunCoords(double d) {
    double M = (357.5291 + 0.98560028 * d) * DEG2RAD;
    double C = (1.9148 * sin(M) + 0.02 * sin(2 * M) + 0.0003 * sin(3 * M)) * DEG2RAD;
    return EclipticToSky(M + C + 102.9372 * DEG2RAD + PI, 0.0, 149598000.0);
}
static double HourAngle(const SkyBody& b, double d, int loc) {    // radians; 0 = due south (or north), highest in the sky
    double lst = (280.16 + 360.9856235 * d + SITE_LON[loc]) * DEG2RAD;
    return lst - b.ra;
}
static MoonInfo MoonAt(int loc, double localHours) {
    double d = SiteJD(loc, localHours) - 2451545.0, lat = SITE_LAT[loc] * DEG2RAD;
    SkyBody m = MoonCoords(d), sn = SunCoords(d);
    double H = HourAngle(m, d, loc);
    double alt = asin(sin(lat) * sin(m.dec) + cos(lat) * cos(m.dec) * cos(H));
    alt -= 0.95 * DEG2RAD * cos(alt);                               // parallax: the moon is close enough to sit a bit lower
    double az = atan2(sin(H), cos(H) * sin(lat) - tan(m.dec) * cos(lat)) * RAD2DEG + 180.0;   // compass
    MoonInfo mi;
    mi.altitude = (float)(alt * RAD2DEG);
    float waz = (float)((FACING[loc] - az) * DEG2RAD);
    mi.dir = { cosf((float)alt) * sinf(waz), sinf((float)alt), cosf((float)alt) * cosf(waz) };
    double phi = acos(sin(sn.dec) * sin(m.dec) + cos(sn.dec) * cos(m.dec) * cos(sn.ra - m.ra));
    double inc = atan2(sn.dist * sin(phi), m.dist - sn.dist * cos(phi));
    double ang = atan2(cos(sn.dec) * sin(sn.ra - m.ra), sin(sn.dec) * cos(m.dec) - cos(sn.dec) * sin(m.dec) * cos(sn.ra - m.ra));
    mi.illum = (float)((1.0 + cos(inc)) * 0.5);
    mi.phase = (float)(0.5 + 0.5 * inc * (ang < 0 ? -1.0 : 1.0) / PI);
    return mi;
}
static const char* MoonPhaseName(float ph) {
    const char* n[8] = { "new moon", "waxing crescent", "first quarter", "waxing gibbous", "full moon", "waning gibbous", "last quarter", "waning crescent" };
    return n[(int)floorf(fmodf(ph * 8.0f + 0.5f, 8.0f))];
}
static Vector3 SunDirection(const OceanEnv& e) {
    float az = e.sunAzimuth * DEG2RAD, el = e.sunElevation * DEG2RAD;
    return { cosf(el) * sinf(az), sinf(el), cosf(el) * cosf(az) };
}

// =====================================================================
//  NOISE + RANDOM (CPU side)
// =====================================================================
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

static uint32_t HashCell(int x, int z) { return (uint32_t)x * 73856093u ^ (uint32_t)z * 19349663u ^ 0x5bd1e995u; }

// =====================================================================
//  TERRAIN HEIGHT PER LOCATION  (y < 0 = seabed, y > 0 = land)
// =====================================================================
static const float TERRAIN_R = 8000.0f;   // terrain covers -R..R on both axes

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

// Fram Strait around HAUSGARTEN station HG-IV: no land for ~100 km. The seafloor is the lower continental slope of
// Svalbard, ~2,460 m deep where you arrive, getting deeper toward the west (+Z, the way you face), toward the
// Molloy Hole (5,550 m, the deepest point of the Arctic Ocean, about 25 km further west). Gentle mud slopes, low
// sediment waves and shallow gullies; the stones lying around were dropped by melting icebergs (dropstones).
static float FramHeight(float x, float z) {
    float slope = -2460.0f - z * 0.035f;                                                // ~35 m deeper per km westward
    float swell = (Fbm2(x * 0.00045f + 3.0f, z * 0.00045f - 1.0f, 4) - 0.5f) * 140.0f;   // broad rises and hollows
    float waves = 3.0f * sinf((x * 0.8f + z * 0.6f) * 0.0045f + Fbm2(x * 0.001f, z * 0.001f, 2) * 4.0f);   // sediment waves
    float g = fabsf(sinf(x * 0.0011f + Fbm2(x * 0.0006f, z * 0.0006f + 9.0f, 3) * 5.0f));
    float gully = -55.0f * (1.0f - SmoothStepF(0.0f, 0.22f, g)) * SmoothStepF(-3000.0f, 3000.0f, z + 1500.0f);   // gullies running downslope
    float fine = (Fbm2(x * 0.03f, z * 0.03f, 3) - 0.5f) * 1.2f;                          // small lumps and mounds in the mud
    return slope + swell + waves + gully + fine;
}

static float LocationHeight(int loc, float x, float z) {
    float h = (loc == 0) ? ReefHeight(x, z) : (loc == 1) ? MontereyHeight(x, z) : FramHeight(x, z);
    // sink everything into the sea near the edge of the terrain so there is no hard cut-off
    float edge = SmoothStepF(0.78f * TERRAIN_R, 0.97f * TERRAIN_R, fmaxf(fabsf(x), fabsf(z)));
    return Lerp(h, fminf(h, -150.0f), edge);
}

// The big terrain mesh is pushed down under each reef island; the island gets its own detailed patch on top
static float TerrainMeshHeight(int loc, float x, float z) {
    float h = LocationHeight(loc, x, z);
    if (loc == 0) {
        for (int k = 0; k < REEF_ISLAND_COUNT; k++) {
            const ReefIsland& I = REEF_ISLANDS[k];
            float q = fmaxf(fabsf(x - I.x), fabsf(z - I.z)) / (I.r * ISLAND_PATCH);
            if (q < 1.0f) h -= 6.0f * SmoothStepF(1.0f, 0.9f, q);
        }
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
    } else {   // Fram Strait: fine olive-grey mud, darker in the gullies, with paler patches of fresh phytodetritus
        c = Mix3({ 0.46f, 0.43f, 0.36f }, { 0.38f, 0.36f, 0.31f }, n);
        c = Mix3(c, { 0.30f, 0.29f, 0.27f }, SmoothStepF(0.97f, 0.90f, ny));
        c = Mix3(c, { 0.55f, 0.53f, 0.44f }, SmoothStepF(0.62f, 0.75f, n2) * 0.5f);
    }
    return ToColor(c);
}

// =====================================================================
//  WAVES (same Gerstner formula on the CPU and in the shader)
// =====================================================================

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
const char* GLSL_COMMON = R"(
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
uniform float daylight;    // 1 = day, 0 = night (from the time of day)
uniform float aurora;      // northern lights (Fram Strait, at night)
uniform vec3  moonDir;     // where the moon is
uniform float moonOn;      // 1 = above the horizon
uniform float moonIllum;   // how much of it is lit (0 new .. 1 full)
uniform float moonSouth;   // 1 = southern hemisphere, where the moon looks upside down
uniform vec3  starX;       // the celestial sphere's axes in world space (they turn with the Earth: stars rise and set)
uniform vec3  starY;
uniform vec3  starZ;       // = the celestial pole
uniform float skyDetail;   // 0 low .. 3 ultra (quality setting)
#ifdef MOON_PHOTO
uniform sampler2D moonTex; // photo of the full moon
#endif
uniform float beaconOn;    // the lighthouse (Fram Strait)
uniform vec3  beaconPos;   // its lamp
uniform vec3  beaconDir;   // one of its two beams (the other points the opposite way)
uniform float pollution;   // 0 in 1950 .. 1 in 2100: colour drains out, the water turns murky
uniform float bleachable;  // 1 = this can bleach and grey (corals, seabed, land); 0 = keeps its colours (fish, plastic)
uniform float darkness;    // 0..0.85: how much darker everything gets the deeper you are (your lamp isn't dimmed)
uniform float lampOn;      // your flashlight's strength (0 = off)
uniform vec3  lampDir;     // which way it points (where you look)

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

#ifdef NIGHT_SKY
// ---------------- The night sky (sky shader only): stars of every brightness and colour, and the Milky Way ----------------
vec2 hash22s(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.xx + p3.yz) * p3.zy);
}
vec3 cubeFaceDir(float face, vec2 uv) {
    if (face < 0.5) return normalize(vec3( 1.0, uv.x, uv.y));
    if (face < 1.5) return normalize(vec3(-1.0, uv.x, uv.y));
    if (face < 2.5) return normalize(vec3(uv.x,  1.0, uv.y));
    if (face < 3.5) return normalize(vec3(uv.x, -1.0, uv.y));
    if (face < 4.5) return normalize(vec3(uv.x, uv.y,  1.0));
    return normalize(vec3(uv.x, uv.y, -1.0));
}
// One layer of stars: the sky is cut into N x N cells on each face of a cube, and some cells hold a star
// somewhere inside. Each star is about a pixel wide whatever the resolution (px = how big a pixel is).
vec3 starLayer(vec3 s, float N, float density, float gain, float px, float seed, float twinkle) {
    vec3 a = abs(s); vec2 uv; float face;
    if (a.x >= a.y && a.x >= a.z) { uv = s.yz / a.x; face = s.x > 0.0 ? 0.0 : 1.0; }
    else if (a.y >= a.z)          { uv = s.xz / a.y; face = s.y > 0.0 ? 2.0 : 3.0; }
    else                          { uv = s.xy / a.z; face = s.z > 0.0 ? 4.0 : 5.0; }
    vec2 g = (uv * 0.5 + 0.5) * N;
    vec2 cell = floor(g);
    vec2 key = cell + vec2(face * 1013.0 + seed, seed * 0.37);
    float h = hash12(key);
    if (h > density) return vec3(0.0);
    vec2 jit = 0.2 + 0.6 * hash22s(key + 3.7);
    vec3 sd = cubeFaceDir(face, (cell + jit) / N * 2.0 - 1.0);
    float d = length(s - sd);
    float m = hash12(key + 11.3);
    float b = gain * (0.12 + 2.6 * pow(m, 7.0));                        // lots of faint stars, a few bright ones
    if (skyDetail > 2.5) b *= 2.5;      // ultra draws each star into 4x as many (smaller) pixels before averaging them down
    float r = px * (0.55 + 0.45 * sqrt(b / gain));
    float t = hash12(key + 5.1);                                        // colour: blue-white, white, yellow, orange
    vec3 c = t < 0.5 ? mix(vec3(0.68, 0.78, 1.0), vec3(1.0), t * 2.0) : mix(vec3(1.0), vec3(1.0, 0.72, 0.45), (t - 0.5) * 2.0);
    float tw = 1.0 - twinkle * (0.5 + 0.5 * sin(time * (3.0 + 6.0 * h / density) + m * 60.0));
    float core = exp(-d * d / (r * r));
    float halo = skyDetail > 2.5 ? 0.06 * b * exp(-d / (px * 5.0)) : 0.0;  // ultra: soft glow round the bright ones
    return c * (b * core + halo) * tw;
}
float mwNoise(vec2 p, int oct) {
    float s = 0.0, a = 0.5, n = 0.0;
    for (int i = 0; i < 8; i++) { if (i >= oct) break; s += a * vnoise(p); n += a; p = p * 2.07 + vec2(13.7, 5.3); a *= 0.5; }
    return s / max(n, 1e-3);
}
vec3 nightSky(vec3 dir, float px) {
    vec3 s = vec3(dot(dir, starX), dot(dir, starY), dot(dir, starZ));   // where on the celestial sphere we're looking
    // ---- the Milky Way: the plane of our galaxy, brightest and thickest toward its centre (in Sagittarius) ----
    const vec3 GNP = vec3(-0.86766, -0.19807, 0.45598);   // galactic north pole (RA 192.9, Dec +27.1)
    const vec3 GC  = vec3(-0.05495, -0.87339, -0.48393);  // galactic centre  (RA 266.4, Dec -28.9)
    vec3 GY = cross(GNP, GC);
    float b = asin(clamp(dot(s, GNP), -1.0, 1.0));       // galactic latitude
    float l = atan(dot(s, GY), dot(s, GC));               // galactic longitude (0 = centre)
    float centre = exp(-l * l / 0.45);
    float width = mix(0.11, 0.24, centre);
    int oct = skyDetail < 0.5 ? 2 : skyDetail < 1.5 ? 4 : skyDetail < 2.5 ? 6 : 8;
    float seam = smoothstep(3.14, 2.7, abs(l));           // fade the noise out where longitude wraps around
    vec2 gp = vec2(l * 3.0, b * 9.0);
    float clumps = mix(0.55, mwNoise(gp + 4.0, oct), seam);
    float band = exp(-pow(b / width, 2.0)) * (0.55 + 0.9 * centre) * (0.25 + 1.3 * clumps * clumps);
    band += 0.35 * exp(-pow(b / (width * 2.2), 2.0)) * (0.3 + 0.7 * centre);        // faint wider glow
    if (skyDetail > 1.5) {                                // dark dust lanes running along the middle (the Great Rift)
        float dn = mix(0.5, mwNoise(vec2(l * 5.0, b * 22.0) + 9.0, oct), seam);
        float lane = exp(-pow((b - 0.025 + 0.03 * (dn - 0.5)) / (0.035 + 0.03 * centre), 2.0));
        band *= 1.0 - 0.75 * lane * smoothstep(0.35, 0.7, dn) * (0.4 + 0.6 * smoothstep(1.6, 0.2, abs(l)));
    }
    vec3 warm = vec3(1.0, 0.80, 0.58), cool = vec3(0.55, 0.62, 0.95), violet = vec3(0.72, 0.52, 0.90);
    float tint = mix(0.5, mwNoise(gp * 0.5 + 21.0, 3), seam);
    vec3 mwCol = mix(mix(cool, violet, smoothstep(0.45, 0.8, tint)), warm, smoothstep(0.15, 0.85, centre));
    vec3 col = mwCol * band * 0.24;
    // ---- stars: big bright sparse ones down to dense faint dust, thicker inside the Milky Way ----
    float inMW = clamp(band, 0.0, 1.5);
    float tw = mix(0.08, 0.45, smoothstep(0.5, 0.0, dir.y));   // stars low in the sky twinkle more
    col += starLayer(s, 55.0, 0.30, 1.00, px, 1.0, tw);
    if (skyDetail > 0.5) col += starLayer(s, 150.0, 0.22 + 0.20 * inMW, 0.55, px, 2.0, tw);
    if (skyDetail > 1.5) col += starLayer(s, 380.0, 0.12 + 0.45 * inMW, 0.32, px, 3.0, tw * 0.5);
    if (skyDetail > 2.5) col += starLayer(s, 850.0, 0.05 + 0.55 * inMW, 0.20, px, 4.0, 0.0);
    return col;
}
#endif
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
    float moonOff = acos(clamp(dot(dir, moonDir), -1.0, 1.0)), moonDiscMask = 0.0;
    if (moonOn > 0.0) {                        // the moon: NASA's full-moon photo on a disc
        const float R = 0.028;                 // angular radius (about 6x the real size, so you can see the craters)
        float c = dot(dir, moonDir);
        float off = moonOff;
        col += vec3(0.55, 0.62, 0.78) * moonOn * moonIllum * (0.06 * exp(-max(off - R, 0.0) * 40.0) + 0.02 * exp(-off * 8.0)) * (1.0 - daylight * 0.8);
        if (off < R * 1.1) {
            vec3 o = dir - moonDir * c;
            float r = length(o) / sin(R);
            if (r < 1.0) {
                // picture axes: "up" points toward the top of the sky; flipped in the southern hemisphere
                vec3 side = cross(moonDir, vec3(0.0, 1.0, 0.0));
                side = dot(side, side) < 1e-4 ? vec3(1.0, 0.0, 0.0) : normalize(side);
                vec3 up = cross(side, moonDir);
                vec2 p = vec2(dot(o, side), dot(o, up)) / sin(R);
                if (moonSouth > 0.5) p = -p;
#ifdef MOON_PHOTO
                vec3 mc = vec3(texture(moonTex, vec2(p.x, -p.y) * 0.5 + 0.5).r) * vec3(1.02, 1.0, 0.97) * 1.12;
#else
                vec3 mc = vec3(0.92, 0.91, 0.88);    // reflections only need a plain disc
#endif
                moonDiscMask = smoothstep(1.0, 0.97, r) * moonOn;
                col = mix(col, mc * mix(1.0, 0.45, daylight) + col * daylight * 0.5, moonDiscMask);
            }
        }
    }
#ifdef NIGHT_SKY
    {
        float px = max(length(fwidth(dir)), 1e-5);   // how much sky one pixel covers
        float night = clamp(1.0 - daylight / 0.6, 0.0, 1.0);
        night *= night;
        if (night > 0.0 && dir.y > -0.02) {
            float wash = 1.0 - 0.35 * moonOn * moonIllum;               // a bright moon drowns out the faint stuff
            vec3 ns = nightSky(dir, px) * wash * smoothstep(-0.02, 0.18, dir.y);
            col += ns * night * (1.0 - moonDiscMask);
            col += vec3(0.010, 0.030, 0.022) * exp(-max(dir.y, 0.0) * 7.0) * night;   // faint green airglow low down
        }
    }
#endif
    if (aurora > 0.0 && dir.y > 0.0) {         // northern lights: slow green curtains with fine vertical rays (behind the clouds)
        vec2 p = dir.xz / (dir.y + 0.25);
        for (int k = 0; k < 2; k++) {
            float fk = float(k);
            float band = p.x * 0.45 + 0.7 * sin(p.y * (0.55 + 0.2 * fk) + time * 0.04 + fk * 2.0) + 0.25 * vnoise(p * 0.8 + time * 0.02);
            float curtain = exp(-pow((band - 0.35 + fk * 1.1) * 5.0, 2.0));
            float r = vnoise(vec2(p.y * 9.0 + band * 3.0 + time * 0.25, fk * 5.0 + time * 0.05));
            float rays = 0.25 + 0.75 * r * r;
            float g = curtain * rays * smoothstep(0.03, 0.3, dir.y) * (1.0 - smoothstep(0.55, 0.95, dir.y)) * (1.0 - 0.4 * fk);
            col += (vec3(0.10, 0.85, 0.40) * g + vec3(0.45, 0.12, 0.45) * g * g * 0.3) * 0.38 * aurora;
        }
    }
    if (dir.y > 0.0 && cloudCover > 0.0) {
        vec2 uv = dir.xz / (dir.y + 0.1) * 1.4 + vec2(time*0.006, time*0.003);
        float n = fbm(uv);
        float th = 0.72 - cloudCover*0.35;
        float c = smoothstep(th, th + 0.18, n) * smoothstep(0.0, 0.12, dir.y);
        float sd = max(dot(dir, sunDir), 0.0);
        vec3 cloudCol = (mix(vec3(1.0), sunColor, 0.3) * (0.82 + 0.25*pow(sd, 4.0)) - 0.12*vec3(n)) * mix(0.05, 1.0, daylight);   // dark at night
        // moonlit clouds: silver near the moon, which still glows through the thinner ones
        cloudCol += vec3(0.50, 0.55, 0.65) * moonOn * moonIllum * (0.05 + 0.6 * exp(-moonOff * 18.0)) * (1.0 - daylight);
        col = mix(col, cloudCol, c * mix(0.9, 0.45, moonDiscMask));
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
    vec3 c = waterDeep * (0.45 + 1.1*up*up) * exp(-absorb * max(-camPos.y, 0.0) * 0.6) * (1.0 - darkness);
    if (lampOn > 0.0) {                    // your flashlight lights up the water itself: a glowing cone where you look
        float k = dot(viewDir, lampDir);
        c += vec3(0.55, 0.68, 0.80) * lampOn * (smoothstep(0.5, 0.99, k) * 0.14 + smoothstep(0.90, 1.0, k) * 0.12);
    }
    return c;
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

const char* GLSL_GERSTNER = R"(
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
const char* GLSL_SHORE = R"(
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
const char* GLSL_RIPPLE = R"(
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
const char* SKY_VS = R"(
in vec3 vertexPosition;
uniform mat4 mvp;
out vec3 vDir;
void main() { vDir = vertexPosition; gl_Position = mvp * vec4(vertexPosition, 1.0); }
)";
const char* SKY_FS = R"(
in vec3 vDir;
out vec4 finalColor;
void main() {
    vec3 d = normalize(vDir);
    // Under water you never see the sky directly - only water. Without this, a thin bright line of sky
    // showed at the far horizon, in the gap between the edge of the water surface and the fogged seabed.
    if (camUnder > 0.5) { finalColor = vec4(waterScatter(d), 1.0); return; }
    vec3 col = skyColor(d, true);              // (stars and the Milky Way are drawn in there, behind the clouds)
    finalColor = vec4(col, 1.0);
}
)";

// ---- Terrain, coral, plants, animals, ice (lit, with underwater absorption + caustics) ----
const char* WORLD_VS = R"(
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
const char* WORLD_VS_INSTANCED = R"(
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
const char* WORLD_FS = R"(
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
    if (pollution > 0.0 && bleachable > 0.5) {   // the years go by: coral bleaches white, then dies grey; everything else dulls
        float lum = dot(base, vec3(0.299, 0.587, 0.114));
        float sat = max(max(base.r, base.g), base.b) - min(min(base.r, base.g), base.b);
        float under = 1.0 - smoothstep(-0.6, 0.2, vPos.y);
        float bleach = clamp(sat * 2.0, 0.0, 1.0) * under * smoothstep(0.15, 0.45, pollution) * (1.0 - smoothstep(0.55, 0.9, pollution));
        vec3 dead = vec3(lum) * vec3(0.98, 0.95, 0.88) * mix(1.0, 0.72, under);           // dull grey-brown
        base = mix(base, vec3(0.94, 0.93, 0.90), bleach * 0.9);
        base = mix(base, dead, smoothstep(mix(0.05, 0.4, clamp(sat * 2.0, 0.0, 1.0) * under), 1.0, pollution) * mix(0.6, 0.95, under));
    }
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
                   + vec3(0.5, 1.0, 1.0) * c * 1.4 * exp(-depth * 0.04) * daylight
                   + waterDeep * 0.3;
        col = base * light;
    } else {
        col = base * (sunColor * ndl + ambient);
    }
    col *= 1.0 - darkness;                     // the deeper you are, the darker the world...

    float inBeam = 0.0;
    if (lampOn > 0.0) {                        // ...except what your flashlight hits: a wide beam with a bright hot spot
        vec3 Ld = toFrag / max(dist, 0.001);
        float k = dot(Ld, lampDir);
        float beam = smoothstep(0.62, 0.95, k) + 0.5 * smoothstep(0.94, 1.0, k);
        float att = exp(-dist * 0.004) / (1.0 + dist * dist * 0.00004);            // reaches well over 100 m
        float facing = 0.4 + 0.6 * max(dot(N, -Ld), 0.0);
        col += base * vec3(1.0, 0.96, 0.88) * lampOn * (beam * 2.4 + 0.35) * att * facing;
        inBeam = lampOn * smoothstep(0.62, 0.95, k);
    }

    if (beaconOn > 0.0) {                      // the lighthouse: a glow all round it, and its two sweeping beams
        vec3 tb = vPos - beaconPos; float db = length(tb); vec3 bd = tb / max(db, 0.001);
        float bm = max(smoothstep(0.990, 0.9985, dot(bd, beaconDir)), smoothstep(0.990, 0.9985, dot(bd, vec3(-beaconDir.x, beaconDir.y, -beaconDir.z))));
        float omni = 1.4 / (1.0 + db * db * 0.0005);
        float beamL = bm * 10.0 / (1.0 + db * db * 0.000006);
        float face = 0.3 + 0.7 * max(dot(N, -bd), 0.0);
        col += base * vec3(1.0, 0.93, 0.75) * (omni + beamL) * face * exp(-max(-vPos.y, 0.0) * 0.08) * beaconOn;
    }

    float frac = underFrac(vPos.y);
    if (frac > 0.0) {                          // things in the beam keep their true colours and show from further away
        vec3 T = exp(-mix(absorb, vec3(absorb.g), 0.8 * inBeam) * dist * frac * (1.0 - 0.85 * inBeam));
        col = col * T + waterScatter(toFrag / max(dist, 0.001)) * (1.0 - T);
    }
    if (camUnder < 0.5) { float f; col = applyFog(col, vPos, f); }
    finalColor = vec4(col, 1.0);
}
)";

// ---- Water surface ----
const char* WATER_VS = R"(
in vec3 vertexPosition;
uniform mat4 mvp;
uniform mat4 matModel;
uniform float time;
uniform vec3 camPos;
out vec3 vPos;
out vec2 vXZ;
out float vHeight;
)";   // + GLSL_GERSTNER + GLSL_SHORE + GLSL_RIPPLE + WATER_VS_MAIN
const char* WATER_VS_MAIN = R"(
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
const char* WATER_FS = R"(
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
        if (dot(t, t) > 0.0001) col = mix(col, skyColor(normalize(t), true) * 1.1 * (1.0 - darkness), smoothstep(0.0, 0.3, t.y));
        col = mix(col, vec3(0.85, 0.95, 1.0) * (1.0 - darkness), foam * 0.6);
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
    vec3 surfCol = mix(waterSurface, mix(vec3(0.20, 0.80, 0.76), vec3(0.42, 0.47, 0.42), pollution), shallow);
    vec3 sunFlat = normalize(vec3(sunDir.x, 0.25, sunDir.z));
    float sss = pow(max(dot(-V, sunFlat), 0.0), 4.0) * smoothstep(0.0, 1.0, crest);
    vec3 body = surfCol * (0.5 + 0.5*max(dot(N, sunDir), 0.0)) + vec3(0.10, 0.70, 0.60) * sss * 0.8;
    refr = mix(refr, body, 0.15 + 0.25*(1.0 - shallow));

    float sr = max(dot(R, sunDir), 0.0);
    float P = mix(1200.0, 150.0, smoothstep(0.01, 0.2, fp));       // glints widen (and dim) far away instead of flickering
    float spec = pow(sr, P) * 40.0 * pow(P / 1200.0, 0.8) + pow(sr, 80.0) * 0.5;   // sun glitter
    vec3 col = mix(refr, refl, fres) + sunColor * spec;
    if (pollution > 0.0) {                    // oil slicks: dark patches with a rainbow sheen
        float slick = smoothstep(0.56, 0.74, fbm(vXZ * 0.010 + vec2(time * 0.004, 0.0))) * smoothstep(0.25, 0.9, pollution)
                    * (1.0 - smoothstep(300.0, 2500.0, dist));
        vec3 rainbow = 0.5 + 0.5 * cos(6.2831 * (vec3(0.0, 0.33, 0.67) + fbm(vXZ * 0.07) * 2.5 + dot(N, V) * 1.5));
        col = mix(col, col * 0.8 + rainbow * 0.06, slick * 0.45);   // a faint sheen, not a rainbow
    }
    if (beaconOn > 0.0) {                     // the lighthouse: a glittering path on the water, and the beams sweeping over it
        vec3 toB = beaconPos - vPos; float dB = length(toB); vec3 Lb = toB / dB;
        float glit = pow(max(dot(R, Lb), 0.0), 350.0) * 30.0 / (1.0 + dB * dB * 0.00001);
        float bm = max(smoothstep(0.990, 0.9985, dot(-Lb, beaconDir)), smoothstep(0.990, 0.9985, dot(-Lb, vec3(-beaconDir.x, beaconDir.y, -beaconDir.z))));
        col += vec3(1.0, 0.93, 0.75) * (glit + bm * 0.45 / (1.0 + dB * dB * 0.000004) + 0.35 / (1.0 + dB * dB * 0.0003)) * beaconOn;
    }
    vec3 foamCol = mix(vec3(0.94, 0.97, 0.98), vec3(0.66, 0.60, 0.50), pollution * 0.8);   // foam turns into brown scum
    col = mix(col, foamCol * (0.75 + 0.25*max(dot(N, sunDir), 0.0)), foam);

    float fogA;
    col = applyFog(col, vPos, fogA);
    finalColor = vec4(col, 1.0);
}
)";

// The moon photo, 128 x 128 greyscale pixels (MOON_TEX_SIZE is in OceanHeader.h)
const unsigned char MOON_PIXELS[MOON_TEX_SIZE * MOON_TEX_SIZE] = {
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,
    1,0,0,0,0,1,5,10,18,34,43,43,55,57,61,68,69,63,59,60,51,42,44,32,16,4,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,0,0,0,0,9,20,40,53,67,75,72,72,80,83,87,89,93,94,91,
    95,97,102,96,102,97,99,94,79,70,56,40,31,17,8,1,0,0,0,1,2,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,1,1,0,0,0,6,18,31,50,69,80,88,95,96,93,92,98,101,93,96,98,102,98,110,101,101,113,112,108,111,110,97,92,96,100,90,78,67,54,37,
    26,15,6,0,0,0,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,5,23,45,66,81,84,
    87,93,91,95,101,98,93,95,100,102,106,107,107,107,110,113,107,108,120,121,123,117,114,112,106,105,109,99,96,89,83,79,70,68,64,56,33,7,0,0,0,1,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,2,21,39,61,86,94,95,101,92,105,108,104,102,102,105,108,105,108,116,116,108,109,111,116,115,
    124,129,128,133,134,125,127,128,123,122,120,113,117,112,106,98,98,93,86,95,99,72,55,28,6,0,0,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,1,0,0,4,28,54,66,75,90,99,100,106,99,105,111,104,108,110,113,118,115,117,120,121,122,115,117,123,127,125,130,133,135,133,132,137,136,133,127,126,125,124,115,114,131,120,
    112,108,106,96,91,91,83,79,71,41,10,0,0,2,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,10,34,57,84,90,87,94,104,114,114,111,124,120,
    117,121,122,122,123,124,121,123,121,124,129,126,128,136,137,133,133,130,132,135,138,138,139,141,142,140,139,140,132,114,112,123,127,115,111,117,112,105,97,100,99,91,82,54,12,0,0,1,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,0,6,33,69,84,93,95,97,107,128,122,120,122,134,130,121,126,129,122,122,127,129,128,125,124,127,126,132,135,137,136,133,
    130,129,128,128,132,133,138,138,136,137,138,131,140,139,137,131,128,126,119,116,117,117,120,115,107,108,97,99,86,50,10,0,0,2,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,
    24,64,75,86,94,100,104,106,118,131,129,131,135,136,137,138,133,131,126,128,131,147,139,130,132,130,134,134,135,132,129,127,120,118,117,122,126,126,131,136,144,140,145,145,140,134,134,130,
    130,120,117,123,122,123,125,126,114,112,117,108,100,105,82,45,4,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,14,46,75,82,89,98,98,108,113,118,125,124,130,140,144,150,137,132,
    130,136,141,133,134,135,142,138,136,134,139,136,130,122,117,118,115,111,113,112,114,122,131,136,144,149,149,146,143,141,141,139,141,130,119,121,121,112,109,124,127,96,107,112,106,113,106,90,
    68,26,0,0,3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,2,0,1,34,67,82,90,98,120,114,116,121,127,129,127,124,132,133,133,137,137,136,136,138,132,133,132,135,139,140,134,135,126,124,127,123,121,120,
    120,119,119,118,119,122,138,143,147,151,151,147,147,153,158,149,153,154,144,134,126,124,119,117,122,121,111,109,115,113,116,111,101,90,58,11,0,1,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,14,56,79,81,93,
    95,106,112,121,124,121,130,128,124,128,130,133,133,143,138,136,138,136,138,135,138,134,129,128,131,135,126,124,128,126,123,125,122,121,124,126,130,129,129,148,153,147,154,164,156,150,151,153,
    148,157,156,139,136,140,139,135,124,125,133,124,122,116,109,116,106,96,95,85,29,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,2,0,1,34,72,80,84,94,99,103,109,118,119,117,123,121,125,130,124,127,137,133,126,125,129,
    131,143,139,139,137,139,135,130,131,133,133,130,128,128,130,134,129,128,129,136,146,136,134,147,159,152,155,159,161,156,155,152,155,154,155,150,145,142,140,149,155,141,129,131,138,131,116,111,
    106,99,92,92,95,50,2,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,2,0,5,43,83,93,106,100,101,107,112,116,122,120,121,126,117,119,126,126,134,126,110,113,118,127,126,126,134,138,135,142,139,136,134,131,128,132,137,140,147,137,
    136,140,137,147,149,137,138,150,164,151,152,157,156,151,153,150,152,153,152,154,155,147,135,134,146,149,145,138,140,136,123,124,114,104,103,99,95,95,63,11,0,1,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,14,55,80,90,102,108,104,109,111,
    116,125,128,125,131,121,112,111,115,117,123,114,108,115,124,131,130,129,133,136,136,139,134,139,139,136,135,169,174,160,153,146,143,150,154,155,150,144,136,144,159,152,145,147,149,151,152,147,
    149,151,150,166,166,158,154,143,145,144,151,144,147,151,139,133,125,115,112,111,104,96,93,74,24,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,29,69,80,89,97,102,109,113,111,114,120,121,128,120,110,110,115,118,115,115,118,115,117,120,126,135,
    135,131,131,138,142,140,144,153,143,140,154,170,160,153,158,152,157,158,161,153,145,155,164,149,164,157,152,155,155,159,158,155,158,162,158,159,160,162,156,152,148,152,154,153,141,154,155,142,
    134,125,125,125,117,111,110,97,88,37,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,1,0,28,72,76,89,104,103,108,116,113,111,117,117,115,106,105,113,115,116,120,115,122,132,139,137,141,146,151,148,129,124,146,151,140,151,162,152,150,153,155,160,156,158,160,
    165,161,158,148,150,157,157,151,163,162,160,158,161,157,155,152,162,172,164,157,164,162,156,156,162,154,154,161,155,153,170,161,147,138,124,119,121,123,116,107,91,86,46,0,0,1,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,34,70,89,96,103,109,111,115,111,109,117,111,
    113,109,110,110,116,114,115,120,127,140,143,146,144,149,151,166,172,149,142,154,164,156,146,146,147,152,154,160,157,153,160,176,183,178,175,156,146,146,148,156,174,173,166,160,160,149,148,156,
    141,160,167,169,171,154,160,164,165,166,153,151,156,154,150,156,151,139,131,120,118,115,121,118,106,97,87,50,3,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,43,75,99,100,102,104,114,109,114,115,118,120,112,112,116,113,114,118,117,116,129,146,143,149,149,146,143,154,175,
    176,174,172,164,163,166,160,149,153,162,166,157,159,180,195,173,170,172,167,166,167,156,154,157,167,160,153,158,158,149,138,129,129,144,173,177,171,166,170,176,168,170,163,160,156,158,163,156,
    158,149,141,133,127,124,123,124,114,107,98,98,59,2,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    1,0,50,77,81,99,105,104,108,110,114,117,118,114,126,117,120,126,115,127,125,119,132,154,143,150,136,129,146,156,159,164,171,180,179,171,174,174,169,160,160,165,177,182,181,197,187,173,
    176,181,177,166,162,155,145,145,157,150,140,159,165,158,152,134,130,135,153,166,163,178,178,178,173,173,171,166,166,162,159,161,156,155,146,137,137,137,132,122,123,115,110,105,95,53,1,1,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,40,77,74,91,103,106,110,117,120,126,114,121,123,126,123,
    126,125,131,128,146,155,174,162,152,126,96,118,153,151,157,159,167,173,177,176,175,176,174,174,173,175,172,172,177,185,182,185,183,181,181,155,148,146,143,143,143,147,148,153,154,148,137,136,
    133,133,141,150,145,149,175,189,177,172,181,175,171,166,160,166,160,166,166,152,140,145,138,141,138,129,113,113,94,103,50,0,2,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,36,81,71,90,107,110,112,116,125,116,107,108,110,120,135,131,127,139,130,131,147,148,155,149,156,137,130,158,159,150,156,173,
    174,173,173,178,174,185,185,179,179,179,173,186,192,189,188,186,187,179,177,177,163,152,145,143,144,150,153,142,149,153,150,142,136,135,147,161,160,163,172,178,182,173,175,187,184,167,173,165,
    162,167,160,155,157,155,150,126,136,130,115,124,110,109,108,47,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,31,
    73,70,91,99,104,112,108,109,107,98,104,102,115,137,145,133,138,139,135,145,131,113,118,131,132,138,143,130,125,126,133,141,137,151,167,169,172,182,179,187,185,184,178,185,182,189,188,186,
    188,190,184,181,179,173,150,138,138,155,146,133,143,156,164,146,146,141,146,169,179,177,181,182,183,178,184,180,184,178,179,176,165,161,146,141,151,146,139,131,125,125,130,122,122,105,104,102,
    38,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,14,60,70,88,102,101,107,108,107,102,97,103,109,125,138,143,139,139,
    140,137,144,134,108,104,124,136,129,132,126,123,127,128,131,132,131,143,170,177,174,175,182,187,192,197,184,185,189,188,162,176,191,195,188,183,182,173,169,164,168,147,126,131,132,147,171,175,
    167,151,158,171,179,189,185,186,186,189,185,187,181,185,191,176,171,172,163,137,141,142,139,144,127,130,136,106,116,119,106,96,94,25,0,1,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,6,48,64,80,95,103,107,105,102,98,106,113,114,132,140,139,140,139,139,153,147,126,117,126,115,115,129,153,132,125,145,132,127,126,133,
    136,137,140,171,193,175,174,186,178,177,183,193,201,201,195,190,171,170,167,164,165,160,156,169,159,142,130,127,134,140,165,185,191,175,166,168,182,188,188,190,190,188,189,182,182,179,192,181,
    168,172,173,163,155,149,145,126,114,113,132,112,107,109,115,103,102,78,8,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,39,61,67,
    85,100,99,98,91,97,118,127,117,132,148,145,137,131,140,147,153,125,116,128,125,114,114,121,128,127,124,131,125,127,126,130,134,139,147,151,165,167,176,190,185,170,176,197,195,203,188,154,
    132,129,129,134,138,144,152,152,136,137,138,129,128,135,167,185,189,184,177,178,188,188,189,192,192,190,192,190,181,175,175,170,166,165,164,154,156,165,145,117,103,102,106,108,111,110,117,113,
    108,95,53,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,31,65,57,76,96,98,94,98,90,99,121,125,131,138,142,136,132,136,139,143,
    134,113,114,113,115,114,116,122,121,125,124,127,136,127,128,134,139,142,156,158,156,167,166,171,175,171,183,205,192,200,176,139,128,128,129,129,138,138,139,134,132,137,134,125,123,122,141,164,
    174,175,174,177,184,192,193,190,192,193,188,188,175,177,182,165,166,152,160,154,155,164,135,108,109,104,93,87,88,96,109,107,115,93,81,26,0,2,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,1,0,19,66,59,59,97,98,89,84,89,91,104,119,143,144,133,157,156,147,138,148,148,120,104,107,111,114,117,121,118,117,126,133,129,128,127,127,131,
    139,142,155,169,165,168,166,160,173,185,181,191,192,182,150,130,136,137,135,133,134,134,133,128,127,139,136,124,126,119,118,122,134,149,164,177,181,195,201,202,202,190,188,195,188,180,168,151,
    168,164,156,161,161,148,120,113,112,109,97,89,80,74,81,112,114,108,89,67,18,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,5,57,67,54,72,82,
    86,76,74,81,94,104,124,144,137,147,163,137,117,108,112,122,102,97,99,105,109,118,121,120,121,127,124,122,127,127,128,134,140,146,161,170,167,166,164,160,173,175,180,183,203,196,151,130,
    141,139,136,135,132,133,127,126,127,131,136,131,132,123,115,116,115,127,150,166,182,195,198,204,215,200,193,183,181,183,170,154,169,169,160,168,161,139,117,114,111,104,96,89,84,81,77,83,
    118,127,103,84,48,2,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,42,72,57,65,76,80,79,74,77,85,97,116,137,139,149,156,116,106,114,108,107,104,
    100,97,98,100,105,116,117,118,124,129,122,119,126,124,135,139,145,148,162,162,160,159,161,157,169,167,167,177,197,196,149,132,126,130,129,128,128,128,123,123,128,131,135,131,125,125,114,111,
    110,113,118,129,163,183,201,195,198,195,192,198,185,188,175,154,169,178,173,165,176,149,115,117,110,102,95,91,88,80,80,76,97,128,118,82,68,21,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,1,0,16,68,67,62,73,78,85,86,80,85,100,116,141,140,140,166,117,101,107,115,114,113,104,96,97,97,105,109,106,116,119,120,126,128,124,121,129,136,137,
    139,149,154,158,161,165,173,163,168,172,159,164,166,177,155,132,126,119,121,134,128,128,126,128,125,131,132,137,129,119,119,117,107,109,122,137,161,167,186,189,186,188,176,188,186,191,182,174,
    178,175,167,173,179,168,134,122,107,105,99,93,90,82,78,84,81,103,129,110,80,55,4,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,3,52,68,59,67,75,82,85,
    88,84,113,127,137,137,138,147,158,111,103,104,112,116,110,99,99,101,98,105,110,108,112,120,122,126,129,126,124,132,133,136,141,139,145,162,168,180,202,179,169,170,170,167,175,163,152,135,
    129,119,126,135,126,125,130,131,124,132,130,137,135,122,120,128,119,114,117,138,158,160,162,175,175,176,163,151,163,194,197,172,179,188,182,181,182,181,158,130,105,110,102,94,91,85,80,81,
    100,109,120,126,98,80,34,0,2,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,24,69,54,61,69,77,81,85,99,99,123,126,135,140,130,149,152,111,103,102,104,103,99,100,
    107,107,105,113,110,109,108,116,124,124,127,132,128,127,131,133,144,139,141,155,167,183,177,179,169,174,176,159,177,151,142,142,136,128,130,129,126,127,132,139,129,134,131,129,130,125,125,130,
    130,120,111,120,140,162,171,168,180,169,164,142,145,175,199,190,193,195,194,198,191,193,176,156,127,111,102,94,92,89,87,78,108,134,113,124,105,100,79,20,0,1,0,0,0,0,0,0,
    0,0,0,0,0,1,1,3,55,65,52,64,71,78,81,92,99,92,117,132,134,138,136,147,143,105,106,99,96,94,96,98,101,103,101,105,102,110,114,111,121,128,131,130,126,122,120,121,
    150,143,135,151,154,167,176,182,181,178,170,157,160,146,141,139,139,136,137,132,126,127,134,138,130,131,136,135,134,123,120,126,129,128,116,113,135,153,173,171,178,171,170,153,142,164,164,153,
    171,194,200,204,203,201,196,175,158,112,105,100,97,92,88,82,82,128,133,114,112,98,100,65,6,0,0,0,0,0,0,0,0,0,0,0,0,2,0,28,58,52,59,66,71,78,85,87,
    83,87,115,127,127,131,132,148,139,118,109,97,94,93,96,97,97,99,103,105,104,116,112,114,117,125,129,128,127,120,114,116,127,132,135,146,152,169,180,186,187,187,168,159,156,143,136,134,
    141,146,146,131,130,126,130,132,131,132,138,136,134,126,119,121,124,130,125,117,124,122,157,173,175,164,148,154,143,134,135,129,148,171,179,183,198,207,196,173,157,126,110,99,98,96,88,89,
    88,120,141,121,116,106,101,90,36,0,1,0,0,0,0,0,0,0,0,0,0,0,8,48,47,50,60,69,69,82,83,77,81,86,109,126,128,128,135,144,132,121,106,97,97,101,98,96,
    97,98,102,106,111,118,112,119,121,124,124,126,126,127,121,120,122,123,136,146,150,168,181,182,179,188,179,162,168,157,146,134,131,134,135,130,128,128,129,128,130,133,138,133,126,124,120,121,
    126,130,125,125,116,116,151,169,169,163,144,133,143,131,116,130,165,172,172,174,173,184,192,186,170,142,117,106,99,98,92,92,92,126,129,129,118,101,109,94,67,8,0,0,0,0,0,0,
    0,0,0,0,1,0,25,53,47,54,64,69,73,85,80,82,83,98,124,126,131,129,129,132,109,99,104,106,110,101,99,101,101,100,101,107,109,113,115,118,119,120,117,121,126,122,124,123,
    123,135,154,155,163,173,176,186,195,192,181,177,182,169,155,137,129,126,131,126,127,128,128,127,126,135,140,137,128,123,122,123,126,126,125,117,113,127,145,151,168,155,156,134,133,129,114,116,
    143,162,168,178,168,172,187,197,195,179,143,128,108,95,94,97,111,132,128,131,104,104,108,100,92,35,0,1,0,0,0,0,0,0,0,0,0,4,46,46,58,59,66,72,77,80,80,87,
    83,98,127,130,131,136,134,116,97,103,108,107,107,98,98,105,107,102,105,106,107,112,116,124,117,114,119,123,129,123,122,130,131,150,151,148,158,159,166,183,185,187,181,186,185,169,159,137,
    127,126,123,116,117,125,133,129,121,133,151,138,134,129,127,125,123,131,127,117,110,119,139,132,152,145,148,138,129,125,118,115,112,143,161,167,174,169,172,192,192,189,177,155,141,116,102,122,
    142,138,125,129,108,95,97,100,99,73,5,0,0,0,0,0,0,0,0,1,0,18,53,49,54,61,66,69,77,79,83,86,81,97,125,126,120,130,146,115,100,105,106,104,109,106,108,110,
    109,107,105,108,109,106,113,123,122,121,124,127,130,125,121,129,133,148,150,152,153,149,154,160,156,153,152,165,177,167,190,148,123,128,123,122,115,122,129,128,125,130,146,139,135,126,126,128,
    127,130,122,115,118,117,116,115,123,129,135,139,128,117,116,116,102,121,158,168,173,165,170,172,178,183,177,173,167,165,140,149,147,145,115,121,121,86,91,93,101,99,23,0,1,0,0,0,
    0,0,0,0,1,41,62,53,54,63,66,69,77,78,84,85,85,105,121,111,114,114,119,110,102,101,104,113,116,108,110,106,108,106,104,110,107,105,112,116,121,120,121,129,125,126,124,126,
    143,159,157,159,161,156,154,161,157,142,147,170,185,179,174,154,118,126,122,120,117,122,128,130,126,129,136,137,138,132,125,126,127,118,114,127,133,124,119,111,112,113,117,124,124,116,112,113,
    101,97,117,139,132,135,156,152,162,177,179,172,167,168,153,151,150,146,129,116,112,85,94,104,106,100,47,0,1,0,0,0,0,0,1,0,11,63,68,50,59,65,66,74,82,78,83,92,
    89,108,118,115,130,124,118,104,100,102,113,118,112,108,106,109,112,105,105,107,111,115,118,120,117,118,123,126,127,131,126,134,159,167,169,174,166,165,170,157,158,161,172,194,199,201,173,152,
    119,115,115,119,126,125,128,128,128,131,133,133,135,132,129,127,118,110,109,114,122,125,118,112,111,109,110,108,106,110,108,109,106,97,94,105,98,101,110,135,152,180,182,176,171,166,163,151,
    148,151,150,141,122,104,102,114,112,105,80,7,0,0,0,0,0,0,0,0,31,64,59,53,60,64,70,80,84,78,87,93,91,102,114,115,108,124,108,95,101,108,117,117,112,106,105,104,
    107,107,105,115,116,107,118,131,120,120,123,129,137,136,137,155,160,169,166,174,181,175,170,168,174,169,191,199,190,187,176,159,141,120,120,110,127,137,117,118,122,129,133,132,135,129,131,120,
    119,114,133,126,111,116,112,117,114,112,114,110,102,101,104,98,98,100,98,115,104,118,133,147,144,146,154,163,168,166,167,156,154,152,153,144,139,112,101,112,113,99,90,28,0,1,0,0,
    0,0,0,3,44,48,48,56,61,67,76,79,80,79,91,93,92,100,105,102,103,115,102,96,106,113,120,117,109,105,105,103,103,110,115,122,113,114,116,136,129,124,127,152,158,146,136,150,
    168,175,165,169,179,169,171,182,183,196,217,217,197,184,172,160,150,139,152,124,115,142,134,125,128,125,128,129,121,132,144,145,142,123,155,144,109,110,112,116,117,120,122,116,106,104,105,102,
    98,103,111,113,102,127,161,140,136,123,123,134,151,159,165,166,156,152,150,137,138,124,111,110,106,92,93,51,0,1,0,0,0,1,0,18,50,47,53,57,65,71,76,77,80,82,90,93,
    95,99,100,100,104,108,105,99,108,113,120,120,112,111,112,115,112,113,115,122,119,116,112,124,130,123,137,167,162,149,134,134,153,169,168,176,182,169,176,179,193,195,220,221,201,183,170,160,
    154,138,136,142,135,141,157,159,145,149,160,184,166,154,154,167,149,114,118,115,112,113,113,113,114,124,119,107,106,105,104,108,102,103,116,112,109,128,155,142,136,129,135,127,130,130,142,161,
    152,151,151,145,128,127,104,117,116,95,97,73,7,0,0,0,0,1,0,35,49,56,57,58,68,77,76,76,80,83,89,95,95,98,97,100,104,110,108,105,109,113,113,113,113,115,114,112,
    117,121,115,118,121,111,112,120,130,124,129,142,138,135,131,132,131,137,151,163,162,149,168,190,188,201,217,216,207,176,175,167,148,138,151,145,156,148,154,142,144,161,197,217,200,176,158,147,
    130,112,108,109,114,114,115,118,118,124,115,101,106,110,103,108,104,99,105,109,109,139,131,129,134,142,153,137,120,111,99,127,140,154,139,133,122,128,99,103,117,106,99,87,22,0,1,0,
    0,0,3,39,46,49,56,61,71,75,73,78,78,80,92,97,95,99,99,104,108,115,118,107,118,117,114,114,112,115,117,117,125,123,124,120,120,118,115,122,136,124,125,126,132,131,131,131,
    123,126,135,129,129,138,154,173,177,204,206,196,198,188,156,144,153,161,146,127,135,146,152,149,148,141,154,175,166,170,165,144,112,111,110,109,111,111,117,133,129,125,113,106,110,111,105,104,
    106,105,106,105,105,128,120,120,142,153,154,147,115,107,102,98,97,117,113,95,115,116,95,99,113,106,101,102,50,0,0,0,1,0,16,53,45,50,59,62,72,74,74,77,79,86,95,96,
    99,103,103,106,112,113,116,109,118,120,125,117,106,109,118,121,126,117,121,118,123,125,112,112,135,127,122,125,136,134,135,128,119,128,131,128,128,130,142,178,186,194,198,190,169,176,180,163,
    163,163,148,142,157,157,169,158,135,138,157,153,155,178,143,135,114,106,119,117,109,109,115,129,127,118,112,111,110,113,110,110,109,107,107,109,113,117,117,120,138,142,141,134,117,105,98,92,
    90,87,90,96,111,110,106,99,105,108,103,107,71,5,0,0,1,0,28,54,41,55,68,67,74,74,76,81,82,95,93,97,107,104,102,106,106,105,105,111,124,129,121,117,110,108,107,120,
    128,120,114,120,125,134,119,117,133,133,125,125,132,132,137,132,133,137,133,128,129,133,153,184,175,187,200,203,171,161,171,163,142,151,152,153,196,216,190,147,123,147,171,176,182,165,131,125,
    115,108,117,117,109,108,110,109,114,112,114,112,112,107,111,111,105,112,120,124,118,117,118,119,134,137,124,125,109,107,102,95,92,90,84,91,107,115,114,108,117,120,105,100,83,22,0,1,
    0,2,38,42,41,64,74,62,64,71,83,85,88,93,96,101,107,105,107,106,103,106,107,115,131,130,117,115,112,109,107,112,125,122,123,130,128,129,134,127,132,135,129,127,133,133,139,136,
    137,144,131,126,138,145,173,178,183,192,181,187,175,156,140,141,135,134,138,149,194,214,184,177,159,152,169,186,191,159,137,127,114,114,113,112,107,109,118,115,109,112,114,112,120,116,114,110,
    109,118,121,125,120,120,127,125,138,148,131,125,115,107,104,105,98,88,89,91,101,105,114,117,121,123,111,97,99,42,0,1,0,7,43,36,47,72,70,57,66,73,81,86,92,90,101,110,
    113,118,106,109,112,107,110,116,118,116,107,112,118,112,108,112,118,121,126,130,123,121,139,140,128,142,135,127,134,139,136,135,147,145,126,137,145,160,182,176,188,193,176,167,155,146,142,139,
    137,135,141,137,137,158,163,156,148,150,159,167,200,188,167,141,126,109,105,111,110,114,124,130,120,111,107,110,116,122,114,118,119,123,127,124,121,109,118,125,137,152,125,113,119,106,105,106,
    98,88,96,97,99,101,109,128,127,117,115,106,102,62,2,0,0,13,45,41,51,58,59,62,67,69,73,88,96,83,93,114,114,109,106,116,119,112,112,111,110,109,103,108,116,119,116,111,
    111,128,136,135,131,124,130,143,127,131,141,133,139,141,137,142,161,145,132,149,183,186,177,171,169,176,177,154,141,145,146,148,136,131,132,131,134,146,160,135,140,166,172,189,187,159,175,155,
    131,113,109,113,114,117,122,127,119,116,111,108,114,117,113,123,118,119,132,125,120,111,117,125,139,136,118,107,117,113,101,101,101,92,96,102,109,106,102,116,124,115,112,103,96,79,17,0,
    0,23,46,44,56,60,63,65,67,68,74,88,86,90,107,111,114,106,113,125,120,108,112,111,105,109,110,110,112,146,140,120,115,123,135,128,121,159,142,133,131,132,143,139,135,143,142,141,
    156,149,143,154,179,170,177,177,164,173,162,152,148,149,153,145,136,132,122,120,118,137,152,140,143,176,194,202,188,163,168,161,130,119,116,117,126,125,125,128,113,118,119,109,118,117,125,126,
    126,123,122,119,117,115,120,132,145,135,112,116,112,113,105,97,98,102,99,100,110,112,105,113,120,112,109,107,96,88,44,0,0,24,45,56,65,65,66,65,65,70,82,87,84,91,119,138,
    122,113,123,126,119,110,107,114,106,104,110,115,113,145,154,132,131,130,129,122,121,144,134,139,136,139,151,142,147,151,146,151,154,158,168,170,157,156,167,168,159,149,156,154,151,149,141,137,
    132,135,122,117,110,115,135,150,151,169,213,209,206,197,183,172,157,125,118,119,135,134,128,122,113,112,125,120,116,118,128,133,134,154,146,151,127,133,143,134,151,146,113,118,113,114,112,97,
    100,103,100,104,110,112,104,110,121,119,115,116,99,95,69,0,2,34,50,68,72,65,64,68,68,74,80,81,86,96,118,144,126,120,117,122,123,113,103,105,110,107,115,119,124,136,144,141,
    137,126,142,141,132,125,125,144,141,141,150,149,161,154,152,156,156,166,156,145,136,142,161,150,135,134,134,151,144,137,137,132,124,128,131,116,113,119,137,154,161,183,215,214,213,216,191,176,
    165,148,124,125,129,128,129,120,120,117,120,123,118,121,138,129,131,184,195,174,158,166,169,167,167,146,113,119,120,112,110,101,106,102,102,105,114,114,102,117,119,120,124,118,112,93,79,7,
    8,39,50,68,70,65,62,70,71,72,75,84,94,100,123,140,125,123,119,118,117,106,100,102,112,113,119,125,129,146,139,136,130,129,136,141,138,139,134,144,141,140,157,167,156,164,175,164,
    171,146,139,144,144,141,137,127,112,109,120,142,153,149,147,152,144,133,137,136,138,141,150,156,158,166,194,212,213,216,197,183,172,156,135,132,131,121,126,117,119,128,125,117,120,124,124,127,
    132,179,206,193,192,183,167,162,170,142,118,119,116,113,113,109,107,103,104,106,107,114,115,142,146,129,125,111,111,100,82,13,8,39,51,58,76,65,63,68,70,70,80,86,92,105,131,198,
    148,126,118,112,108,111,109,115,110,123,121,123,130,139,136,135,129,141,146,149,140,132,131,147,155,153,167,175,167,174,181,167,175,162,150,154,146,138,134,130,112,101,120,141,158,176,182,178,
    174,162,144,162,169,162,168,182,182,184,195,218,209,209,205,188,183,176,146,137,128,119,124,121,121,135,133,122,124,128,128,128,135,196,217,184,192,189,183,166,161,153,138,112,118,116,115,111,
    107,101,103,105,108,115,127,150,167,136,126,119,105,111,89,17,16,41,52,63,63,61,61,68,69,70,79,83,90,109,144,155,126,124,123,113,109,111,111,128,113,115,116,114,119,131,123,127,
    133,148,154,160,149,139,151,165,162,163,167,168,167,174,181,163,159,168,158,157,151,138,134,132,113,111,127,147,171,193,199,190,186,179,169,181,176,172,172,173,200,209,215,220,209,207,203,194,
    179,181,166,157,148,124,122,125,123,130,137,129,125,127,134,127,156,186,195,184,175,184,185,172,173,164,171,142,124,113,113,111,108,104,104,112,117,120,133,147,166,142,136,121,114,106,99,32,
    27,50,51,73,61,64,63,70,71,77,79,83,92,115,126,109,113,114,115,120,116,107,108,110,112,112,111,116,127,137,131,134,135,156,158,161,168,163,165,168,177,171,174,171,166,179,180,171,
    172,166,152,149,149,145,138,129,117,135,150,166,187,196,197,211,197,190,197,193,179,185,173,192,218,217,229,227,217,210,197,197,179,197,217,162,168,155,141,126,132,126,132,130,128,124,134,129,
    164,191,190,184,181,184,179,171,179,164,162,155,132,119,113,113,111,103,104,108,116,122,141,144,163,141,129,127,115,100,98,43,29,47,57,83,65,62,70,72,71,71,76,86,96,106,106,109,
    109,108,114,118,125,122,116,116,115,110,112,116,120,135,144,150,158,173,166,162,177,184,173,172,189,186,179,177,174,175,172,179,173,162,154,151,149,136,132,134,130,142,167,176,182,187,200,211,
    206,199,200,213,207,204,200,218,228,231,233,235,230,220,210,205,192,190,198,187,171,158,147,143,145,141,141,144,143,131,138,127,157,197,185,189,189,176,177,174,173,163,140,137,134,120,119,111,
    112,98,101,110,123,125,136,150,154,133,126,117,111,98,98,47,40,49,70,74,61,62,75,67,68,70,74,81,89,93,100,103,108,106,105,108,126,124,114,118,117,112,122,123,124,135,150,177,
    182,165,163,159,170,186,193,196,190,190,186,183,175,174,171,174,175,171,166,160,146,134,131,149,150,152,166,182,191,190,199,211,194,186,205,231,231,218,210,219,230,236,243,241,242,236,224,217,
    208,198,194,201,172,167,186,188,168,181,178,172,145,139,137,137,148,185,188,186,188,185,189,186,175,171,165,154,135,134,122,111,110,109,107,118,125,124,124,139,140,127,142,118,111,100,95,53,
    41,53,69,62,62,84,71,64,64,73,77,83,86,91,94,102,101,100,101,103,117,125,126,124,118,104,103,113,121,138,153,170,177,158,167,163,162,173,188,188,197,199,183,181,178,176,175,172,
    167,167,159,152,144,129,123,135,137,146,164,193,206,190,190,205,194,177,205,233,229,211,211,214,229,237,242,243,243,240,228,224,222,217,207,207,199,203,209,205,204,206,202,194,163,150,141,151,
    164,185,193,192,189,193,202,205,192,185,186,166,144,140,149,120,112,120,113,115,123,119,121,122,133,130,132,118,112,108,95,60,40,57,66,57,63,87,69,64,68,72,78,83,84,89,89,94,
    95,97,98,107,118,122,136,139,125,115,111,123,147,136,130,151,169,176,175,177,173,175,175,190,210,226,196,178,177,168,169,179,176,171,161,156,144,127,126,123,125,143,159,184,189,188,197,198,
    212,204,203,212,217,221,223,227,228,237,239,237,242,239,223,222,225,220,217,209,220,216,218,217,219,220,213,205,189,152,149,162,162,174,191,187,195,196,200,214,209,197,192,158,172,162,155,145,
    119,127,119,119,127,121,125,124,133,131,127,118,109,105,104,78,53,57,62,55,57,71,67,63,65,69,75,81,83,85,86,89,94,101,98,109,119,120,130,138,147,115,110,117,143,128,146,170,
    166,176,190,195,186,177,181,211,228,235,221,196,182,175,167,165,155,163,163,159,141,121,109,117,127,142,150,165,178,181,195,200,210,201,204,209,209,224,229,237,236,232,235,243,238,232,222,218,
    227,226,217,218,223,218,235,239,227,224,220,184,169,156,151,159,157,163,191,189,195,193,198,207,208,195,211,187,192,155,151,151,129,123,125,128,134,117,121,128,138,125,124,124,104,105,105,87,
    62,59,54,55,55,67,65,60,65,68,76,83,80,86,88,91,100,99,100,105,113,118,122,134,144,122,114,123,127,121,143,159,166,169,181,189,179,175,194,228,230,231,212,185,179,171,158,146,
    144,156,153,152,124,106,100,112,131,140,146,151,167,161,161,178,178,170,189,212,222,225,227,232,232,233,231,232,237,229,227,223,226,228,223,225,224,223,239,237,231,226,207,175,158,151,165,168,
    157,164,186,191,195,202,195,204,195,193,203,199,200,175,143,128,151,147,138,138,136,120,116,129,133,122,118,125,103,101,99,87,50,63,51,55,58,70,60,59,65,67,75,78,81,86,85,92,
    97,95,99,99,106,119,123,131,126,138,137,123,116,118,129,143,166,179,176,172,178,182,195,216,213,211,200,166,167,170,154,149,155,150,146,153,140,107,98,117,129,142,133,132,148,160,149,156,
    167,173,178,195,209,223,227,225,221,232,232,223,227,226,222,224,223,222,216,222,231,236,241,241,235,221,209,190,174,164,168,169,161,169,184,187,195,198,192,198,196,191,193,205,197,178,172,162,
    163,171,160,156,146,119,115,128,127,110,115,117,102,102,104,86,49,70,52,58,59,67,59,61,65,67,69,73,80,85,82,89,95,99,99,95,107,117,125,126,129,140,147,132,118,116,125,143,
    150,165,168,179,179,182,178,183,176,172,170,156,157,160,136,125,137,134,136,154,146,124,113,120,124,138,131,126,140,160,143,143,164,177,181,208,216,230,227,224,224,230,230,223,225,226,226,228,
    222,227,223,221,222,239,245,245,231,222,213,198,186,177,175,170,167,169,177,182,183,176,168,164,176,189,185,196,199,172,181,174,166,167,159,172,153,122,119,134,131,111,120,114,102,108,105,73,
    59,71,63,70,58,59,61,68,67,71,67,71,75,82,78,85,97,104,105,98,111,114,124,138,141,140,151,142,122,117,131,153,140,146,158,168,171,170,167,167,166,160,161,157,155,156,137,119,
    125,137,134,147,149,139,138,128,139,149,146,133,148,163,142,141,151,162,189,209,218,228,230,223,225,235,237,220,224,229,225,226,214,223,228,226,226,241,248,249,235,223,207,200,188,183,196,189,
    180,170,179,184,169,165,156,154,154,159,155,189,195,176,178,168,155,173,158,163,138,125,121,125,135,129,123,119,108,106,102,69,46,69,59,63,60,60,67,69,68,69,69,71,74,78,78,84,
    89,105,107,100,110,112,113,139,148,147,149,147,130,131,129,135,144,143,141,151,162,177,177,166,172,162,163,157,156,156,153,129,137,145,146,150,135,138,142,138,143,144,165,160,157,171,152,140,
    145,175,199,198,212,218,226,230,226,232,231,223,225,230,225,220,214,215,223,221,234,244,242,243,240,221,215,217,208,211,212,200,197,171,202,208,188,180,162,156,151,150,158,183,202,191,192,169,
    171,178,147,141,138,125,135,120,140,130,124,120,107,105,101,69,41,75,60,57,58,60,66,69,70,66,67,73,75,80,88,84,87,98,94,91,102,115,113,136,158,156,154,160,139,131,128,130,
    131,129,152,151,171,178,166,156,175,158,155,157,157,150,139,133,140,148,138,148,154,136,136,144,145,155,172,177,171,177,170,158,155,182,203,198,213,220,220,230,230,223,227,224,222,229,231,229,
    225,222,229,222,229,234,232,231,237,235,230,227,226,231,227,217,204,185,200,195,193,177,153,153,152,154,166,192,191,193,179,168,186,163,146,137,134,124,143,151,154,136,121,118,109,104,105,66,
    38,76,63,69,62,62,65,70,69,67,69,72,75,85,89,85,86,91,88,88,99,114,129,142,157,163,162,162,152,142,127,128,143,145,172,159,166,170,182,171,181,165,161,157,156,159,156,136,
    130,134,136,139,147,143,139,145,157,179,205,197,188,190,203,202,189,200,205,200,213,221,218,229,231,221,228,236,229,239,235,229,228,225,229,224,222,227,231,226,232,239,225,229,236,233,226,231,
    217,212,201,194,182,165,150,152,153,158,160,185,202,187,148,155,177,159,143,128,125,122,146,173,150,137,122,121,114,103,101,60,39,83,62,79,69,63,65,68,71,71,70,75,78,78,82,81,
    85,86,88,93,104,115,125,143,159,171,168,173,155,149,141,144,154,155,153,166,172,170,183,176,175,175,175,171,153,150,161,150,139,137,135,138,140,145,152,149,164,180,186,189,195,197,198,198,
    199,204,208,215,215,224,215,226,231,222,227,245,243,244,240,229,230,227,224,224,230,229,234,225,232,241,226,227,237,229,227,229,220,210,200,182,172,159,153,160,153,155,145,173,210,196,155,158,
    170,164,153,124,125,120,147,162,152,137,126,121,109,103,98,46,25,88,73,69,67,73,67,67,71,72,71,75,77,77,81,82,87,87,85,83,100,112,125,145,155,158,169,170,148,135,135,135,
    143,143,143,155,154,155,169,166,155,173,182,171,179,179,161,164,143,143,142,139,142,146,146,157,172,176,166,187,222,224,201,203,211,205,214,221,220,222,216,224,231,230,230,243,250,247,237,231,
    222,221,222,222,234,244,243,236,238,234,226,232,235,238,228,229,218,214,201,175,164,161,155,150,150,143,133,156,196,187,171,161,152,168,169,141,123,126,147,157,156,143,128,119,114,104,93,34,
    15,67,85,75,73,79,68,67,69,71,75,77,80,80,81,86,87,84,85,94,104,125,126,132,148,149,157,162,147,125,133,133,149,134,127,138,147,153,169,161,150,171,178,155,182,194,168,169,
    162,151,148,154,152,149,147,161,183,187,192,197,224,227,209,217,218,216,217,216,221,220,223,226,224,233,229,237,246,240,230,229,221,227,231,230,236,249,241,231,230,228,228,237,240,246,238,232,
    225,227,209,183,167,165,162,150,151,140,135,140,180,177,173,173,148,148,159,149,133,145,150,156,142,139,136,123,116,97,94,24,7,54,82,79,79,84,70,63,70,70,75,81,81,85,84,86,
    91,92,90,100,101,104,113,118,129,140,146,173,143,122,130,142,139,139,131,129,149,154,158,157,152,166,171,152,150,168,174,169,168,156,161,168,159,169,164,178,203,219,208,199,207,204,208,220,
    222,227,218,216,214,222,224,224,227,230,230,228,232,226,230,226,228,229,221,227,239,241,230,228,221,221,228,231,244,243,240,227,237,226,211,188,175,174,156,152,154,143,130,134,165,168,167,172,
    172,147,166,161,151,152,154,153,143,146,139,124,117,99,91,13,5,52,75,87,87,93,79,69,69,73,85,92,79,85,89,88,89,92,93,92,96,98,114,124,122,125,126,150,141,119,124,139,
    138,138,136,139,144,145,139,147,144,155,167,162,140,145,160,164,170,167,152,159,155,167,179,202,221,230,220,214,206,206,211,220,214,217,218,214,211,221,224,224,221,211,219,221,222,222,228,219,
    222,224,217,222,232,235,225,229,220,218,225,228,233,236,230,237,238,230,220,199,177,178,172,149,139,142,153,153,161,162,172,178,165,170,172,166,162,154,156,157,151,152,139,133,119,103,86,9,
    1,40,79,93,93,100,88,78,67,71,94,91,82,86,85,87,85,84,92,92,94,94,97,116,128,120,114,139,147,114,125,130,123,129,145,146,144,156,147,139,138,149,143,146,139,138,151,160,
    171,169,163,159,152,154,156,184,204,217,218,216,205,205,213,220,213,207,203,204,202,218,217,207,201,201,208,217,220,216,214,224,224,225,234,219,216,225,233,226,214,218,228,227,227,226,225,233,
    238,232,219,205,190,186,196,175,169,149,185,198,176,158,174,182,165,184,174,164,173,155,154,151,148,152,144,130,120,102,76,2,0,30,82,102,93,98,90,78,73,70,77,79,78,82,86,88,
    89,85,96,98,92,92,90,99,126,127,120,137,133,126,126,128,120,132,130,125,133,149,149,146,139,140,133,133,137,137,146,159,168,172,180,171,152,150,139,153,179,198,194,204,202,204,205,210,
    199,194,189,192,194,208,210,196,197,197,201,217,223,210,213,224,226,221,222,213,229,223,219,215,216,214,224,221,222,218,230,226,233,227,217,211,208,212,184,168,187,189,204,196,165,152,178,182,
    174,186,174,174,177,162,156,160,154,155,139,129,116,104,64,0,0,14,70,95,98,93,105,91,77,75,74,76,76,79,82,87,88,84,96,92,86,92,90,90,109,125,123,126,123,125,123,124,
    120,122,123,124,130,128,133,146,143,132,128,130,137,141,145,167,172,170,170,165,142,149,146,140,170,187,175,191,200,203,210,205,192,187,190,188,194,208,210,205,203,204,204,220,219,208,213,224,
    224,218,219,216,227,224,208,213,214,220,230,220,216,213,223,226,222,220,215,216,216,209,180,171,189,202,200,196,171,173,190,186,176,186,173,176,175,171,166,160,159,143,134,131,104,100,37,0,
    0,11,69,88,92,100,114,118,89,80,75,73,73,77,81,80,89,88,87,90,89,91,92,87,97,115,105,109,115,115,117,120,124,112,125,136,127,146,139,138,139,128,122,128,149,161,157,167,
    174,173,170,167,162,152,137,133,149,158,156,174,191,197,204,215,204,188,186,191,200,206,204,211,208,204,219,219,204,213,215,222,230,225,226,225,221,214,208,210,212,225,229,215,214,218,230,221,
    216,215,213,215,218,207,186,186,205,190,190,186,172,186,193,181,187,179,175,180,175,180,167,155,151,141,135,133,111,95,17,0,0,5,61,81,89,104,110,117,100,84,75,72,74,73,78,78,
    87,92,89,89,89,95,95,95,90,103,102,101,108,106,111,119,128,124,135,147,118,144,149,136,127,139,128,125,130,157,152,158,170,170,175,176,175,155,134,121,135,140,143,155,177,187,196,214,
    208,203,207,204,207,204,196,208,219,212,223,211,207,212,213,226,229,234,233,223,220,219,219,209,213,225,219,215,211,216,224,214,220,216,215,220,216,200,194,199,201,190,188,181,172,180,189,189,
    186,179,180,177,180,169,169,164,151,138,139,123,114,82,3,1,1,0,43,79,90,103,104,119,109,86,82,77,73,75,78,78,83,92,87,88,91,94,90,91,84,92,104,102,103,103,108,113,
    123,121,127,145,119,127,128,126,130,128,139,129,130,148,140,152,167,166,180,194,176,143,130,125,131,131,137,159,183,178,198,197,197,201,213,199,200,207,197,204,205,206,214,209,207,214,220,225,
    229,251,229,212,220,215,216,218,220,220,215,220,204,212,222,217,216,215,217,228,213,200,194,192,200,192,195,187,180,175,193,194,174,180,192,182,178,171,175,165,148,148,144,124,111,56,0,1,
    1,0,24,74,84,101,105,123,115,92,77,81,75,77,82,82,83,89,89,87,89,88,89,89,86,88,110,104,99,102,103,107,116,120,120,122,124,143,139,144,147,129,129,125,125,146,147,146,
    159,162,172,198,184,163,150,132,138,125,135,155,184,185,194,179,196,199,197,200,196,206,201,204,209,199,212,215,203,218,224,222,220,223,221,216,222,207,206,212,223,218,215,211,203,205,208,210,
    214,220,223,226,208,200,196,203,204,201,189,184,182,177,193,174,164,182,187,176,183,179,166,163,149,140,126,111,104,27,0,1,0,0,7,61,84,94,103,113,115,97,74,79,79,77,82,83,
    80,85,91,87,87,85,94,89,86,94,111,108,101,98,102,107,114,124,119,120,131,144,148,155,152,131,118,120,125,133,134,134,132,145,166,169,169,175,176,153,143,155,141,143,161,183,180,152,
    173,194,197,206,195,208,204,207,209,201,219,225,212,214,213,208,212,210,218,219,218,217,219,215,220,211,217,208,202,201,206,211,225,223,228,214,207,204,204,208,203,197,186,188,182,183,191,171,
    172,173,183,180,185,165,161,166,148,142,123,108,87,7,0,0,0,0,1,52,81,98,105,105,116,103,82,76,81,81,81,76,79,82,85,87,87,85,93,89,79,95,104,102,104,98,101,108,
    114,130,128,113,129,155,165,171,165,126,111,114,127,129,127,131,130,129,147,150,160,182,185,174,144,140,131,144,147,152,152,144,152,188,208,217,198,210,218,207,214,227,235,237,230,216,221,203,
    202,212,216,212,216,220,223,227,214,210,211,201,205,209,213,214,228,229,225,216,212,211,206,211,198,193,187,194,183,184,184,176,183,175,187,188,179,177,172,164,138,127,114,110,72,0,1,0,
    0,1,0,30,76,89,108,100,115,106,87,91,76,84,80,77,78,80,92,99,88,86,85,90,89,90,99,97,100,113,104,107,111,120,127,121,122,161,184,166,156,124,117,112,125,129,128,130,
    132,128,133,142,151,166,186,190,152,133,125,134,161,176,161,174,160,186,195,206,205,204,209,205,210,213,220,229,213,225,222,201,198,210,222,217,225,216,224,225,222,210,202,202,198,204,211,216,
    228,228,212,210,209,208,208,204,195,190,189,199,186,182,175,176,176,176,178,182,173,173,166,141,137,119,102,107,42,0,1,0,0,0,0,8,64,80,92,108,122,106,91,90,80,81,80,79,
    76,80,100,103,95,90,87,91,102,97,97,91,104,118,112,106,107,113,117,138,133,142,155,158,158,125,124,117,118,125,125,126,131,127,134,138,146,142,164,181,153,138,123,145,162,174,158,171,
    160,186,195,209,208,212,218,214,209,208,208,221,212,214,217,202,202,210,221,223,220,228,233,223,221,217,215,206,201,206,206,222,223,208,209,209,202,210,202,195,192,190,196,204,181,178,172,171,
    175,184,175,171,164,165,152,140,135,121,112,82,8,0,0,0,0,0,1,0,49,77,81,91,115,108,109,99,109,80,73,76,75,78,86,87,103,87,92,103,88,97,95,96,102,106,122,109,
    103,113,115,127,126,136,149,153,163,123,117,116,114,119,123,125,131,130,131,155,160,134,148,162,143,139,125,133,137,137,140,147,169,195,192,204,209,219,228,216,201,204,210,212,207,219,214,206,
    211,214,221,219,223,221,227,221,218,217,214,202,205,209,210,218,208,207,208,206,206,209,194,207,198,183,196,197,191,189,176,175,182,180,181,170,164,163,137,137,123,121,110,59,0,1,0,0,
    0,0,1,0,28,72,77,73,119,105,108,117,105,96,76,76,76,76,80,82,99,96,91,94,90,94,92,98,99,101,111,106,107,110,105,118,119,122,128,133,145,120,118,131,112,116,126,131,
    133,136,141,162,155,137,145,146,142,143,135,130,121,126,122,146,197,214,204,204,213,216,219,199,195,202,210,203,208,215,203,203,207,203,224,224,223,226,223,222,216,212,208,206,221,219,226,220,
    203,214,214,202,201,199,194,201,185,178,188,189,182,179,179,182,176,174,173,166,163,156,140,139,120,117,95,24,0,1,0,0,0,0,0,0,5,57,79,84,110,93,82,117,107,111,100,92,
    75,77,77,80,84,101,94,87,88,93,97,96,99,107,112,112,104,106,106,118,123,114,120,130,133,124,115,121,121,125,153,153,133,150,147,150,148,138,130,132,143,142,150,144,128,131,128,160,
    202,211,213,208,215,213,212,200,196,204,220,213,215,212,198,206,212,231,228,224,228,229,227,216,206,212,205,204,216,227,226,206,201,212,206,199,198,191,189,186,183,185,186,183,176,174,177,172,
    163,158,165,167,155,151,140,120,120,107,73,1,0,0,0,0,0,0,0,1,0,34,73,81,101,94,65,91,118,114,103,95,80,80,80,79,79,84,90,95,97,94,94,92,99,104,105,115,
    108,107,104,111,119,108,110,123,132,133,130,113,145,155,180,169,127,128,139,139,146,138,140,139,142,137,136,138,141,145,129,153,191,210,204,206,217,209,213,209,206,212,217,219,222,218,208,214,
    219,236,232,228,236,226,218,213,205,206,207,209,216,225,218,210,203,198,205,207,198,190,189,187,183,178,178,186,179,178,177,160,154,173,168,159,142,141,133,121,99,90,39,0,1,0,0,0,
    0,0,0,0,1,10,70,80,97,101,61,73,136,133,108,99,96,83,83,83,82,83,86,94,98,101,100,91,95,108,131,122,103,108,113,107,105,111,108,109,123,120,132,130,151,160,180,180,
    140,127,139,133,133,158,139,135,137,125,110,123,141,147,131,139,164,191,204,205,216,218,222,211,206,209,219,225,222,214,207,209,229,229,233,236,238,216,221,207,211,213,204,217,228,222,209,197,
    197,202,210,203,200,186,180,191,182,175,180,185,180,176,172,159,174,173,164,148,132,131,125,116,96,78,15,0,1,0,0,0,0,0,0,0,1,0,44,80,86,104,80,57,120,134,115,111,
    108,92,88,94,91,86,96,91,100,95,95,97,94,110,140,160,133,107,119,113,112,115,110,107,103,109,119,138,148,152,173,182,145,129,138,133,138,147,133,133,134,124,117,143,139,138,124,140,
    166,177,198,198,202,215,208,200,199,210,227,237,229,214,212,210,225,222,236,230,222,220,211,206,208,211,203,213,221,219,199,209,213,210,206,204,199,183,193,196,177,179,183,181,174,170,171,166,
    164,164,151,138,131,125,117,111,98,45,0,1,0,0,0,0,0,0,0,0,0,0,8,65,86,94,100,89,117,130,120,124,115,107,92,82,91,102,117,92,96,112,104,114,122,116,126,154,
    155,128,116,113,118,115,111,105,105,109,114,127,154,165,163,168,150,133,135,133,138,138,145,130,127,124,122,135,135,129,124,141,175,168,169,185,195,207,203,197,203,215,224,234,237,226,220,218,
    217,225,221,219,218,215,206,208,202,205,208,216,222,216,207,212,191,197,201,195,191,188,193,180,183,185,179,168,175,167,165,168,163,161,144,134,133,129,124,107,76,13,0,1,0,0,0,0,
    0,0,0,0,0,1,0,31,85,91,94,106,112,119,126,122,123,119,100,85,88,111,128,114,100,106,120,123,126,125,132,145,162,155,144,130,147,146,109,115,140,129,107,115,130,165,171,154,
    142,138,139,134,137,142,140,135,126,122,124,119,134,135,124,131,152,151,155,169,193,217,208,204,203,224,227,230,232,227,233,223,219,230,221,219,210,205,210,211,205,209,213,221,217,206,207,193,
    192,205,193,186,185,181,182,189,186,184,172,175,184,163,184,164,163,156,139,131,126,125,116,95,46,0,1,0,0,0,0,0,0,0,0,0,0,0,0,7,67,85,93,106,102,107,122,127,
    120,128,118,100,89,103,133,124,117,103,110,128,127,133,141,152,160,169,145,114,132,152,107,117,147,131,120,134,140,152,165,157,132,154,173,161,145,141,134,143,141,142,134,127,118,129,128,124,
    140,146,152,175,202,209,219,219,216,230,226,230,229,240,243,224,220,224,222,222,215,215,212,210,213,212,220,222,210,209,194,198,204,196,178,183,182,189,193,185,181,183,180,186,175,176,175,162,
    159,147,132,127,121,124,114,71,12,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,35,81,83,101,114,111,117,127,134,138,132,126,108,100,118,125,107,113,131,132,135,143,140,146,
    149,161,150,127,109,131,147,124,108,119,150,151,158,154,165,157,148,151,186,191,152,144,134,132,137,159,141,127,117,123,126,131,130,140,148,164,195,200,220,222,214,229,238,240,232,229,227,227,
    230,228,220,219,221,218,208,206,207,212,217,209,197,195,193,189,190,188,192,197,192,190,185,181,182,189,174,173,164,170,169,161,154,142,129,125,123,120,96,39,0,1,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,6,62,84,88,106,114,122,114,126,147,153,141,130,124,132,125,106,118,136,130,129,137,144,150,152,139,156,155,118,107,126,115,117,148,157,159,142,138,169,160,
    155,152,137,156,148,142,136,123,123,128,117,123,125,122,127,132,126,145,152,162,205,214,221,224,222,224,234,239,229,229,231,239,238,228,222,213,214,212,207,212,221,215,193,199,204,200,193,192,
    190,189,194,196,192,179,176,183,186,171,174,169,182,180,163,152,148,140,128,120,121,99,67,10,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,21,70,90,97,107,113,116,
    110,122,149,144,128,132,129,139,116,103,122,122,128,144,142,145,162,156,154,159,125,100,104,111,125,157,170,166,160,141,148,139,140,153,148,137,151,142,135,127,126,122,115,117,125,125,124,135,
    134,164,176,177,214,228,227,223,210,212,232,217,214,216,227,229,221,220,221,214,212,218,220,226,229,201,203,203,212,197,198,197,195,201,203,195,183,175,174,182,178,170,173,174,175,176,160,152,
    142,130,127,127,106,82,24,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,38,80,94,109,106,111,110,113,120,129,133,132,130,139,129,118,128,133,135,151,144,163,
    158,132,123,115,101,96,95,101,115,126,163,169,147,138,140,134,125,142,168,158,139,144,139,131,123,123,120,119,132,130,134,162,173,176,199,212,217,229,231,231,226,231,233,220,219,223,231,225,
    223,220,218,214,215,223,213,214,205,197,203,209,205,205,205,201,196,195,187,180,176,178,175,182,179,167,173,164,176,175,150,141,132,127,129,115,98,48,0,1,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,1,9,67,87,94,109,104,108,113,120,124,132,127,127,137,135,122,134,136,136,161,165,159,144,109,102,91,97,98,102,100,111,104,141,156,145,139,145,137,
    120,128,145,159,158,140,147,145,124,119,126,129,146,159,154,164,183,199,208,211,224,230,232,230,236,243,234,233,222,225,237,222,226,230,213,210,212,221,212,207,198,202,198,200,203,197,200,198,
    197,194,182,178,180,173,172,179,166,163,167,175,183,148,137,127,130,130,109,98,78,11,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,27,79,85,96,106,
    98,99,124,126,127,133,127,129,133,133,134,140,142,163,183,171,136,114,108,101,97,100,102,99,100,98,112,135,138,145,143,134,132,129,122,129,154,161,139,143,149,134,133,154,156,161,150,148,
    177,202,215,223,230,228,233,235,243,241,237,232,229,232,225,209,223,221,217,215,208,213,209,199,203,200,197,208,199,192,196,195,202,194,182,176,176,180,191,178,173,174,175,181,155,144,135,132,
    135,112,93,77,31,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,2,0,36,83,85,105,104,100,117,127,131,131,133,131,139,135,135,145,142,143,158,158,
    142,115,100,100,96,99,101,97,97,98,99,108,117,124,143,168,172,134,128,130,128,156,179,154,150,153,152,167,182,185,172,170,205,212,219,228,228,227,232,239,237,236,232,227,225,225,220,216,
    214,207,215,222,216,212,201,195,195,191,198,208,198,191,192,197,190,182,178,179,183,181,179,177,177,175,168,154,149,153,130,134,125,98,84,49,2,1,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,1,2,58,86,89,100,108,115,131,134,137,140,135,133,131,134,141,147,147,152,150,133,111,104,99,103,110,101,98,100,101,104,111,121,127,131,144,
    166,146,136,137,134,142,184,193,177,165,190,189,178,190,202,204,206,207,213,222,226,232,228,228,233,231,235,226,218,221,226,226,221,230,224,206,211,212,207,206,195,204,210,217,194,184,180,187,
    184,179,176,181,183,178,172,171,161,158,154,145,138,127,119,122,118,93,58,10,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,12,75,92,
    88,110,109,125,124,134,148,139,134,135,136,136,139,150,159,156,151,126,112,107,107,111,101,103,100,106,107,115,138,151,157,150,153,153,144,135,157,164,162,186,212,216,199,201,208,202,197,206,
    208,207,214,225,228,227,232,233,236,233,232,228,226,222,214,216,227,217,204,207,213,204,200,202,199,202,210,186,177,187,180,185,177,174,172,174,176,169,166,161,160,153,148,146,130,121,118,112,
    100,91,21,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,32,82,88,106,126,114,133,127,140,142,143,144,146,146,146,145,146,155,
    173,164,133,115,118,117,106,109,106,105,108,115,120,143,159,163,152,128,129,165,173,166,162,167,189,209,218,217,213,208,197,202,214,218,223,222,224,226,228,225,229,228,219,216,221,223,222,229,
    218,206,210,211,213,214,211,194,198,199,185,179,197,186,179,176,172,170,168,175,160,160,160,161,155,158,149,138,128,122,115,104,101,38,0,1,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,32,85,89,108,109,126,140,133,143,149,153,153,154,160,153,152,142,134,157,143,116,109,118,111,102,105,115,117,116,124,145,160,184,
    149,113,139,161,149,150,144,154,180,197,207,218,216,216,217,222,214,208,214,222,225,221,214,218,228,218,208,220,215,205,217,217,202,214,216,220,217,214,204,189,188,189,179,189,181,171,170,172,
    170,170,171,162,176,171,162,149,155,142,137,141,135,120,117,113,55,0,2,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,2,
    51,101,90,104,107,124,139,145,151,146,149,148,153,161,156,158,151,139,147,147,116,109,137,115,100,116,127,135,138,157,164,168,155,120,120,128,140,146,141,153,178,193,194,189,199,211,209,201,
    206,217,217,220,223,219,219,222,219,213,221,224,225,229,221,210,218,214,210,212,200,197,194,192,182,168,172,176,180,187,176,177,169,165,165,175,175,154,151,158,146,128,134,130,119,116,126,73,
    0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,2,3,56,91,88,100,114,131,138,144,140,138,149,144,146,158,169,
    159,162,153,145,155,151,139,143,134,118,126,156,145,150,171,158,133,137,121,137,167,152,149,172,179,190,191,181,195,199,212,212,210,211,215,218,217,218,222,220,213,220,229,223,211,211,209,208,
    207,203,208,200,192,194,191,193,185,190,197,181,182,168,170,169,167,168,167,154,143,161,165,144,137,140,127,119,106,111,77,3,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,3,54,83,87,98,111,126,132,140,137,132,137,142,147,168,165,157,161,163,156,168,150,124,148,152,139,137,139,145,163,170,
    151,136,125,132,153,157,178,191,182,181,189,194,200,196,192,198,208,213,209,215,215,210,214,212,213,209,204,208,216,215,206,198,202,207,205,195,184,205,194,181,187,195,182,182,171,180,171,167,
    167,161,159,146,159,159,147,137,134,123,118,110,109,72,3,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    1,1,6,65,90,94,102,105,116,124,137,133,130,143,138,139,155,162,157,157,165,160,164,156,149,154,150,142,150,147,153,168,169,158,148,168,169,156,159,176,179,185,192,194,184,196,195,207,
    216,212,220,204,203,208,201,206,202,200,209,216,218,206,205,205,205,202,199,195,198,201,177,177,190,175,175,170,168,180,172,168,164,164,153,159,151,136,138,131,135,130,105,105,87,8,0,1,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,9,67,101,89,96,100,103,120,135,132,136,140,137,
    153,160,160,172,171,173,162,156,138,148,152,158,161,155,157,156,152,159,177,178,180,184,184,181,187,195,192,177,189,198,206,209,208,206,201,197,208,213,224,224,202,207,215,202,202,209,205,204,
    201,196,195,190,185,194,174,192,180,177,170,167,166,165,168,162,158,154,143,140,137,145,135,127,123,113,116,77,8,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,4,55,94,90,98,103,110,118,119,132,138,136,137,149,147,158,162,166,153,151,147,128,137,147,141,148,152,157,
    153,150,166,167,167,163,151,161,156,165,171,177,193,198,184,188,194,204,204,211,202,203,216,206,194,201,207,206,202,194,196,199,197,199,192,192,201,185,177,172,171,171,165,165,167,168,163,150,
    152,145,140,142,132,129,128,121,112,112,71,8,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,1,0,1,47,92,88,91,101,107,110,116,124,127,128,129,134,139,139,140,135,138,150,132,121,115,121,144,154,161,169,175,175,171,162,170,161,173,175,166,175,190,190,184,180,193,
    195,200,200,202,194,197,198,192,201,205,194,183,187,196,194,202,178,174,194,197,182,171,169,169,166,162,160,159,160,156,153,150,142,139,139,136,123,127,132,120,109,62,0,0,1,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,28,87,94,92,94,104,112,117,118,
    125,111,126,135,139,143,146,155,152,139,138,131,122,127,150,155,161,163,162,166,173,171,179,175,181,180,175,179,182,180,188,197,191,191,198,198,207,197,192,197,204,196,186,191,193,192,203,190,
    176,180,180,188,171,169,171,165,159,161,162,168,159,157,151,147,144,137,129,120,124,123,124,113,44,0,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,2,0,29,81,92,93,96,104,108,117,115,127,133,132,137,137,140,141,137,132,135,144,150,142,146,156,
    153,156,170,174,180,176,167,163,171,170,168,171,174,179,183,192,193,193,183,196,193,191,197,192,192,191,198,193,191,199,193,176,173,171,173,175,171,172,163,162,172,164,163,158,152,145,148,145,
    140,138,129,118,125,119,97,35,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,2,0,14,70,91,92,103,100,97,106,109,131,135,133,124,124,131,117,134,133,134,149,153,152,153,160,161,159,165,154,161,164,164,171,170,176,169,164,168,175,178,
    166,161,162,174,180,180,189,188,186,185,186,194,187,183,172,173,174,164,163,161,165,158,160,165,160,157,155,144,146,141,134,133,137,125,118,125,131,84,22,0,2,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,4,51,89,94,99,106,
    100,97,114,125,131,129,123,121,131,135,137,143,141,146,147,140,145,153,153,156,167,166,170,173,162,162,168,166,159,170,172,156,158,165,169,181,188,181,176,184,186,185,184,179,178,170,167,171,
    171,159,164,171,161,148,160,147,156,157,144,139,137,130,127,123,119,118,112,112,57,4,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,27,77,93,95,103,103,101,102,118,122,124,121,115,120,128,140,137,129,132,128,
    127,136,150,155,147,151,154,153,162,167,167,158,161,162,158,160,175,178,184,196,178,164,170,180,179,171,160,162,161,159,169,164,155,153,153,154,156,162,154,141,145,147,146,136,133,138,131,117,
    117,112,80,30,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,2,0,8,49,87,94,98,102,106,110,121,121,118,105,88,96,115,130,135,135,132,126,125,134,146,145,135,148,149,149,159,158,154,160,152,153,156,
    157,170,175,167,162,159,165,162,159,163,161,161,161,158,163,154,153,149,142,146,147,157,143,145,147,141,132,125,132,131,115,121,111,48,3,0,3,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,2,0,0,20,
    61,91,104,101,99,103,108,114,122,111,96,109,119,111,116,127,122,122,122,127,136,133,131,137,136,145,151,157,151,147,147,147,149,151,157,166,165,154,153,146,159,168,162,162,162,169,157,144,
    140,141,152,161,150,139,143,133,131,142,126,114,122,122,99,72,22,0,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,24,72,93,97,96,93,107,112,115,129,122,124,122,111,126,
    121,114,115,112,116,120,138,138,131,131,131,144,139,142,147,145,146,150,155,156,152,153,149,159,164,161,162,164,177,168,157,148,138,145,149,147,136,145,135,133,129,128,122,117,106,77,29,0,
    0,2,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,0,0,27,76,90,94,91,98,97,103,113,124,129,128,126,118,114,112,112,113,114,113,132,142,144,145,144,136,138,144,145,
    145,143,147,148,145,142,144,152,154,158,161,160,144,142,137,132,147,141,127,130,124,129,127,125,123,127,112,74,33,1,0,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,1,1,0,2,21,60,88,103,107,96,95,95,98,103,110,111,115,118,116,116,110,101,97,103,117,122,128,128,129,134,136,126,131,138,135,145,149,147,133,129,139,144,136,139,136,135,149,
    131,129,138,124,107,124,125,114,105,78,25,0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,0,0,10,41,71,101,113,95,99,98,93,
    101,110,113,113,113,112,113,110,108,108,114,119,134,144,136,127,128,135,136,138,139,140,134,132,146,149,134,131,125,121,126,123,124,125,123,110,112,105,99,68,34,0,0,1,1,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,0,0,0,17,48,74,94,95,93,89,99,104,108,107,109,116,118,119,116,121,123,120,130,130,131,
    125,121,125,119,117,119,121,123,124,110,110,114,120,113,111,116,122,107,101,91,79,37,6,0,0,2,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,1,2,1,0,0,1,16,38,62,77,87,94,95,105,100,105,109,108,117,114,124,135,122,120,123,125,118,117,123,118,112,111,108,114,112,108,113,117,111,102,84,
    83,65,20,7,0,0,0,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,0,0,0,0,
    8,24,50,73,92,100,94,103,102,100,95,108,107,100,105,111,111,110,114,114,107,112,114,112,105,110,96,90,69,53,39,11,3,0,0,0,1,1,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,0,0,0,2,10,23,35,46,57,61,69,82,79,81,80,88,
    92,95,88,84,91,73,62,58,42,24,14,2,0,0,0,0,0,2,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
};

Shader LoadShaderParts(std::initializer_list<const char*> vs, std::initializer_list<const char*> fs, const char* name) {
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
Mesh MakeMesh(const std::vector<Vector3>& pos, const std::vector<Vector3>& nrm, const std::vector<Color>* col) {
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

// Smooth-shaded height grid split into tiles (so each tile fits 16-bit indices)
void BuildTiledGrid(std::vector<Mesh>& out, const std::vector<float>& ax, const std::vector<float>& az,
                           const std::function<float(float, float)>& heightFn,
                           const std::function<Color(float, float, float, float)>& colorFn, bool skirt,
                           std::vector<float>* heightsOut) {        // (defaults to nullptr, see OceanHeader.h)
    int NX = (int)ax.size(), NZ = (int)az.size();
    std::vector<float> H(NX * NZ);
    std::vector<Vector3> Nn(NX * NZ);
    std::vector<Color> Cc(NX * NZ, WHITE);
    for (int j = 0; j < NZ; j++)
        for (int i = 0; i < NX; i++) H[j * NX + i] = heightFn(ax[i], az[j]);
    for (int j = 0; j < NZ; j++)
        for (int i = 0; i < NX; i++) {
            int i0 = i > 0 ? i - 1 : i, i1 = i < NX - 1 ? i + 1 : i;
            int j0 = j > 0 ? j - 1 : j, j1 = j < NZ - 1 ? j + 1 : j;
            float dhdx = (H[j * NX + i1] - H[j * NX + i0]) / (ax[i1] - ax[i0]);
            float dhdz = (H[j1 * NX + i] - H[j0 * NX + i]) / (az[j1] - az[j0]);
            Nn[j * NX + i] = Vector3Normalize({ -dhdx, 1.0f, -dhdz });
            if (colorFn) Cc[j * NX + i] = colorFn(ax[i], az[j], H[j * NX + i], Nn[j * NX + i].y);
        }
    if (heightsOut) *heightsOut = H;
    if (skirt) {   // pull the outer edge down so no cracks show where this patch meets the big terrain
        for (int i = 0; i < NX; i++) { H[i] -= 6.0f; H[(NZ - 1) * NX + i] -= 6.0f; }
        for (int j = 1; j < NZ - 1; j++) { H[j * NX] -= 6.0f; H[j * NX + NX - 1] -= 6.0f; }
    }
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

// Grid coordinates that are dense near the middle (where you are) and sparse far away
std::vector<float> WarpedAxis(int n, float R, float k) {
    std::vector<float> a(n + 1);
    for (int i = 0; i <= n; i++) {
        float u = -1.0f + 2.0f * i / n;
        a[i] = R * (k * u + (1.0f - k) * u * u * u);
    }
    return a;
}
static std::vector<float> UniformAxis(float from, float to, int cells) {
    std::vector<float> a(cells + 1);
    for (int i = 0; i <= cells; i++) a[i] = from + (to - from) * i / cells;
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
// No seaweed (kelp or sargassum) may reach higher than this: each plant keeps its own height, but if that
// would take it above 25 m below the surface, it's cut off there. (The shader's sway only moves it sideways.)
static const float SEAWEED_TOP = -25.0f;
static void ClampToSeaweedTop(MeshBuilder& mb, size_t from) {   // nothing (blade tips etc.) may poke above it
    for (size_t i = from; i < mb.P.size(); i++) mb.P[i].y = fminf(mb.P[i].y, SEAWEED_TOP);
}
static const float KELP_TOP = -3.0f;   // kelp may grow to within 3 m of the surface (each plant has its own height below that)
static void ClampToKelpTop(MeshBuilder& mb, size_t from) { for (size_t i = from; i < mb.P.size(); i++) mb.P[i].y = fminf(mb.P[i].y, KELP_TOP); }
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
    float height = fminf(water, maxHeight);       // its own height...
    height = fminf(height, KELP_TOP - base.y);    // ...but never quite up to the surface
    if (height < 3.0f) return;
    size_t first = mb.P.size();
    const bool canopy = false;                    // it can't reach the surface, so no floating canopy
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
        if (!reaches && lod == 0) {                       // the curved "scimitar" blade at the tip, bending over sideways
            Vector3 out = Vector3Normalize(Vector3Add(drift, Vector3Scale(UP, 0.3f)));
            AddKelpBlade(mb, sr, prev, out, Vector3Normalize(Vector3Add(drift, Vector3Scale(UP, -0.3f))), bladeL * 0.8f, bladeW * 0.8f, 1.0f, KelpBladeColor(sr), false, 3, true, false);
        }
    }
    ClampToKelpTop(mb, first);
}
// Tall bushy seaweed (Sargassum) that grows in patches on Great Barrier Reef lagoon floors
static void AddSargassum(MeshBuilder& mb, Rng& rng, Vector3 base, float h) {
    size_t first = mb.P.size();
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
    ClampToSeaweedTop(mb, first);
}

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

// ---------------- ISLAND PLANTS ----------------
static void AddPalm(MeshBuilder& mb, Rng& rng, Vector3 base, Vector3 leanDir, float H) {
    const int SEG = 5;
    float lean = rng.r(0.12f, 0.4f);
    auto P = [&](float t) {
        return Vector3Add(Vector3Add(base, Vector3Scale(UP, H * t)), Vector3Scale(leanDir, H * lean * powf(t, 1.7f)));
    };
    Color barkA = ToColor({ 0.50f, 0.40f, 0.28f }), barkB = ToColor({ 0.40f, 0.31f, 0.22f });
    for (int i = 0; i < SEG; i++) {
        float t0 = (float)i / SEG, t1 = (float)(i + 1) / SEG;
        Color c = (i % 2) ? barkA : barkB;
        AddTube(mb, P(t0 - (i == 0 ? 0.08f : 0.0f)), P(t1), Lerp(0.28f, 0.17f, t0), Lerp(0.28f, 0.17f, t1), 5,
                WithSway(c, 0.12f * t0), WithSway(c, 0.12f * t1), c, CAP_NONE);
    }
    Vector3 top = P(1.0f);
    int n = rng.i(7, 9);
    float L = H * rng.r(0.36f, 0.48f);
    for (int i = 0; i < n; i++) {
        float a = 2.0f * PI * i / n + rng.r(-0.2f, 0.2f);
        Vector3 dirH = { cosf(a), 0, sinf(a) };
        Color leaf = ToColor(Mix3({ 0.22f, 0.50f, 0.14f }, { 0.40f, 0.62f, 0.20f }, rng.f()));
        AddFrond(mb, top, dirH, L * rng.r(0.85f, 1.1f), rng.r(0.25f, 0.5f), rng.r(0.7f, 1.0f), L * 0.16f, 3, leaf, 0.12f, 0.5f);
    }
    for (int i = 0; i < 3; i++) {   // coconuts
        float a = rng.r(0, 2.0f * PI);
        Vector3 c = Vector3Add(top, { cosf(a) * 0.25f, -0.3f, sinf(a) * 0.25f });
        AddBlob(mb, rng, c, { 0.16f, 0.18f, 0.16f }, 2, 5, ToColor({ 0.40f, 0.33f, 0.12f }), 0.1f, 0.1f, false, false, 0.12f);
    }
}
static void AddJungleTree(MeshBuilder& mb, Rng& rng, Vector3 base, float size, bool trunk) {
    float th = size * rng.r(0.8f, 1.2f);
    if (trunk) AddTube(mb, Vector3Subtract(base, Vector3Scale(UP, 1.5f)), Vector3Add(base, Vector3Scale(UP, th)),
                       0.1f * size, 0.06f * size, 5, ToColor({ 0.36f, 0.28f, 0.20f }), ToColor({ 0.40f, 0.31f, 0.22f }), WHITE, CAP_NONE);
    Vector3 leafBase = rng.f() < 0.06f ? Vector3{ 0.85f, 0.25f, 0.20f }    // a flowering flame tree now and then
                                       : Mix3({ 0.10f, 0.30f, 0.10f }, { 0.30f, 0.50f, 0.16f }, rng.f());
    int n = trunk ? rng.i(1, 3) : 1;
    for (int i = 0; i < n; i++) {
        Vector3 c = Vector3Add(base, { rng.r(-0.35f, 0.35f) * size, th + size * rng.r(0.2f, 0.5f), rng.r(-0.35f, 0.35f) * size });
        float r = size * rng.r(0.6f, 0.9f);
        AddBlob(mb, rng, c, { r, r * 0.75f, r }, 3, 6, ToColor(leafBase), 0.3f, 0.2f, false, false, 0.04f);
    }
}
static void AddHoopPine(MeshBuilder& mb, Rng& rng, Vector3 base, float H) {
    Color dark = ToColor(Mix3({ 0.08f, 0.22f, 0.12f }, { 0.12f, 0.30f, 0.14f }, rng.f()));
    AddTube(mb, Vector3Subtract(base, Vector3Scale(UP, 1.0f)), Vector3Add(base, Vector3Scale(UP, H)), 0.25f, 0.08f, 4,
            ToColor({ 0.35f, 0.27f, 0.20f }), ToColor({ 0.35f, 0.27f, 0.20f }), WHITE, CAP_NONE);
    for (int t = 0; t < 3; t++) {
        float y0 = H * (0.35f + 0.2f * t), r = H * (0.22f - 0.05f * t);
        AddTube(mb, Vector3Add(base, Vector3Scale(UP, y0)), Vector3Add(base, Vector3Scale(UP, y0 + H * 0.3f)), r, 0.02f, 6,
                dark, Shade(dark, 1.2f), dark, CAP_NONE);
    }
}
static void AddBush(MeshBuilder& mb, Rng& rng, Vector3 base, float r, bool flowers) {
    Color g = ToColor(Mix3({ 0.15f, 0.38f, 0.12f }, { 0.32f, 0.55f, 0.18f }, rng.f()));
    AddBlob(mb, rng, Vector3Add(base, Vector3Scale(UP, r * 0.35f)), { r, r * 0.7f, r }, 3, 6, g, 0.3f, 0.2f, false, false, 0.05f);
    if (!flowers) return;
    static const Vector3 fc[] = { { 0.95f, 0.20f, 0.30f }, { 1.0f, 0.45f, 0.70f }, { 1.0f, 0.85f, 0.25f }, { 0.98f, 0.98f, 0.95f } };
    Color f = ToColor(fc[rng.i(0, 3)]);
    for (int i = 0; i < 5; i++) {
        float a = rng.r(0, 2.0f * PI), e = rng.r(0.2f, 1.2f);
        Vector3 p = Vector3Add(base, { cosf(a) * r * 0.85f * cosf(e * 0.5f), r * 0.35f + r * 0.6f * sinf(e), sinf(a) * r * 0.85f * cosf(e * 0.5f) });
        AddBlob(mb, rng, p, { 0.14f, 0.1f, 0.14f }, 2, 5, f, 0.1f, 0.1f, false, false, 0.05f);
    }
}
static void AddFern(MeshBuilder& mb, Rng& rng, Vector3 base, float L) {
    int n = rng.i(5, 8);
    Color g = ToColor(Mix3({ 0.20f, 0.50f, 0.15f }, { 0.35f, 0.62f, 0.22f }, rng.f()));
    for (int i = 0; i < n; i++) {
        float a = 2.0f * PI * i / n + rng.r(-0.3f, 0.3f);
        AddFrond(mb, Vector3Add(base, Vector3Scale(UP, 0.05f)), { cosf(a), 0, sinf(a) }, L * rng.r(0.7f, 1.1f),
                 rng.r(0.8f, 1.3f), rng.r(1.0f, 1.4f), L * 0.18f, 3, g, 0.0f, 0.35f);
    }
}

// Builds a realistic iceberg: a snowy top (flat table, dome, or jagged spires), sheer striped cliffs with a
// wave-cut notch at the waterline, and a much bigger body under the water glowing turquoise.
static Mesh BuildIceberg(BergShape& sh, int type, float R0, float seed) {
    Rng rng((uint32_t)(seed * 1000.0f) + 17u);
    const int A = BergShape::A;
    float elong = type == BERG_TABULAR ? rng.r(1.3f, 1.7f) : rng.r(1.0f, 1.3f), rot = rng.r(0, 2 * PI);
    auto foot = [&](float a) {                       // waterline outline: lumpy, a bit elongated
        float ca = cosf(a - rot), sa = sinf(a - rot);
        float e = 1.0f / sqrtf(ca * ca / (elong * elong) + sa * sa);           // ellipse radius (major axis = elong)
        float n = Fbm2(cosf(a) * 1.8f + seed, sinf(a) * 1.8f - seed * 0.7f, 4);
        float bays = type == BERG_TABULAR ? 0.18f : 0.35f;
        return R0 * e / sqrtf(elong) * (1.0f - bays * 0.5f + bays * n);
    };
    float Hs = type == BERG_TABULAR ? R0 * rng.r(0.28f, 0.4f) : type == BERG_DOME ? R0 * rng.r(0.45f, 0.6f)
             : type == BERG_PINNACLE ? R0 * rng.r(0.9f, 1.2f) : R0 * rng.r(0.45f, 0.6f);
    float rim = type == BERG_TABULAR ? Hs : type == BERG_BLOCKY ? Hs * 0.8f : Hs * rng.r(0.25f, 0.4f);   // cliff height
    float D = Hs * (type == BERG_PINNACLE ? 2.2f : 3.6f);                                              // draft below the water
    // levels: cliff rim down to the water (with a notch the waves cut), then the underwater body
    // cliff levels every ~3.5 m (so the layers in the ice read as horizontal bands), then the waterline and below
    std::vector<float> ly, widen;
    int nCliff = std::max(3, (int)(rim / 3.5f));
    for (int k = 0; k < nCliff; k++) { ly.push_back(Lerp(rim, 2.5f, (float)k / nCliff)); widen.push_back(1.0f); }
    const float lowY[] = { 2.5f, 0.8f, -1.2f, -3.5f, -D * 0.08f, -D * 0.2f, -D * 0.38f, -D * 0.58f, -D * 0.76f, -D * 0.9f, -D };
    const float lowW[] = { 1.0f, 0.96f, 0.92f, 1.0f, 1.1f, 1.2f, 1.22f, 1.1f, 0.85f, 0.5f, 0.12f };
    for (int k = 0; k < 11; k++) { ly.push_back(lowY[k]); widen.push_back(lowW[k]); }
    const int L = (int)ly.size(), CL = nCliff;      // levels [0, CL) are the cliffs above the water
    sh.levelY = ly; sh.R.assign(L * A, 0.0f);
    std::vector<Vector3> ring(L * A);
    for (int l = 0; l < L; l++)
        for (int i = 0; i < A; i++) {
            float a = 2.0f * PI * i / A;
            float groove = 1.0f + 0.035f * (Hash2i(i, (int)seed + 5) - 0.5f) * 2.0f;          // vertical grooves down the cliffs
            float ledge = l < CL ? 1.0f + 0.03f * (Noise2(l * 0.45f + seed, i * 0.3f) - 0.5f) * 2.0f : 1.0f;
            float jag = l < CL + 4 ? groove * ledge
                       : 1.0f + 0.22f * (Fbm2(cosf(a) * 2.5f + l * 0.7f, sinf(a) * 2.5f + seed, 3) - 0.5f) * 2.0f;
            float r = foot(a) * widen[l] * jag;
            float y = ly[l] + (l > CL + 4 ? (rng.f() - 0.5f) * D * 0.05f : 0.0f);
            if (l == 0 && type != BERG_TABULAR) y = rim * (0.8f + 0.4f * Fbm2(cosf(a) * 3.0f + seed, sinf(a) * 3.0f, 2));   // uneven rim
            ring[l * A + i] = { cosf(a) * r, y, sinf(a) * r };
            sh.R[l * A + i] = r;
        }
    // ---- the top: a height field inside the rim ----
    std::vector<Vector3> peaks;
    int np = type == BERG_PINNACLE ? rng.i(2, 4) : type == BERG_DOME ? 1 : type == BERG_BLOCKY ? 1 : 0;
    for (int k = 0; k < np; k++) {
        float a = rng.r(0, 2 * PI), d = rng.r(0.0f, 0.45f) * (k == 0 ? 0.5f : 1.0f);
        peaks.push_back({ cosf(a) * d, k == 0 ? Hs : Hs * rng.r(0.5f, 0.85f), sinf(a) * d });
    }
    auto topH = [&](float rho, float a, float rimY) {
        Vector2 q = { cosf(a) * rho, sinf(a) * rho };
        float h = rimY;
        if (type == BERG_TABULAR) h = rimY + 1.2f * Fbm2(q.x * 4.0f + seed, q.y * 4.0f, 3) * (1.0f - rho);       // flat, with snowdrifts
        else if (type == BERG_DOME) h = Lerp(rimY, Hs, powf(Clamp(1.0f - rho * rho, 0.0f, 1.0f), 0.6f)) + 2.0f * Fbm2(q.x * 3.0f + seed, q.y * 3.0f, 3);
        else if (type == BERG_BLOCKY) h = rimY + (Hs - rimY) * Clamp(0.5f + q.x * 0.6f + q.y * 0.3f, 0.0f, 1.0f) * (1.0f - rho * 0.3f);   // tilted slab
        else {                                                                     // pinnacles: sharp spires and ridges
            for (const Vector3& pk : peaks) {
                float d = sqrtf((q.x - pk.x) * (q.x - pk.x) + (q.y - pk.z) * (q.y - pk.z));
                h = fmaxf(h, rimY + (pk.y - rimY) * powf(Clamp(1.0f - d / 0.55f, 0.0f, 1.0f), 1.4f));
            }
            h += R0 * 0.08f * Ridged2(q.x * 3.0f + seed, q.y * 3.0f, 3) * (1.0f - rho);
        }
        return h;
    };
    const int RT = 10;
    std::vector<Vector3> topv((RT + 1) * A);
    for (int k = 0; k <= RT; k++)
        for (int i = 0; i < A; i++) {
            float a = 2.0f * PI * i / A, rho = (float)k / RT;
            Vector3 rimP = ring[i];
            topv[k * A + i] = { rimP.x * rho, k == RT ? rimP.y : topH(rho, a, rimP.y), rimP.z * rho };
        }
    float top = 0; for (auto& v : topv) top = fmaxf(top, v.y);
    sh.type = type;
    if (type != BERG_PINNACLE)
        for (int k = 2; k <= 6; k += 2) for (int i = k; i < A; i += 7) sh.spots.push_back(topv[k * A + i]);
    sh.top = top;
    // ---- colours ----
    MeshBuilder mb;
    Vector3 quadCtr = {}; bool useQuad = false;
    auto shade = [&](Vector3 a, Vector3 b, Vector3 c, int col) {
        Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a)));
        Vector3 ctr = useQuad ? quadCtr : Vector3Scale(Vector3Add(Vector3Add(a, b), c), 1.0f / 3.0f);
        float h = Hash2i(col * 7 + (int)(ctr.y * 3.0f), (int)(seed * 10.0f)), y = ctr.y;
        Vector3 cc;
        if (y < -2.0f) {                              // under water: glowing turquoise, deeper blue further down
            float t = Clamp(-y / (D * 0.6f), 0.0f, 1.0f);
            cc = Vector3Lerp({ 0.50f, 0.88f, 0.94f }, { 0.14f, 0.45f, 0.68f }, t);
            cc = Vector3Scale(cc, 0.9f + 0.15f * h);
        } else if (y < 3.0f && fabsf(n.y) < 0.6f) {   // wave-washed waterline: smooth and blue-green
            cc = Vector3Scale({ 0.60f, 0.88f, 0.93f }, 0.92f + 0.1f * h);
        } else if (n.y > 0.55f) {                     // snow on top
            cc = Vector3Scale({ 0.96f, 0.98f, 1.0f }, 0.95f + 0.05f * h);
        } else {                                      // cliffs: white-blue with layers and the odd deep-blue streak of clear ice
            float layer = Noise2(y * 0.35f + seed, 0.5f);                                // layers of old snow, in bands
            cc = Vector3Lerp({ 0.86f, 0.93f, 0.98f }, { 0.68f, 0.84f, 0.95f }, layer * 0.7f);
            if (Hash2i(col, 913 + (int)seed) < 0.08f) cc = { 0.45f, 0.72f, 0.90f };   // a vertical streak of clear blue ice
            cc = Vector3Scale(cc, 0.93f + 0.08f * h);
        }
        mb.tri(a, b, c, ToColor(cc), n);
    };
    Vector3 centre = { 0, (top - D) * 0.5f, 0 };
    auto quad = [&](Vector3 a, Vector3 b, Vector3 c, Vector3 d, int col) {     // a-b on one row, c-d on the next
        Vector3 out = Vector3Subtract(Vector3Scale(Vector3Add(Vector3Add(a, b), Vector3Add(c, d)), 0.25f), centre);
        out.y *= 0.2f;
        Vector3 n1 = Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(d, a));
        quadCtr = Vector3Scale(Vector3Add(Vector3Add(a, b), Vector3Add(c, d)), 0.25f); useQuad = true;
        if (Vector3DotProduct(n1, out) < 0) { shade(a, d, b, col); shade(a, c, d, col); }
        else { shade(a, b, d, col); shade(a, d, c, col); }
        useQuad = false;
    };
    for (int k = 0; k < RT; k++)                     // top
        for (int i = 0; i < A; i++) {
            int j = (i + 1) % A;
            Vector3 p0 = topv[k * A + i], p1 = topv[k * A + j], p2 = topv[(k + 1) * A + i], p3 = topv[(k + 1) * A + j];
            Vector3 n1 = Vector3CrossProduct(Vector3Subtract(p1, p0), Vector3Subtract(p3, p0));
            if (n1.y < 0) { shade(p0, p3, p1, i); if (k > 0) shade(p0, p2, p3, i); else shade(p0, p2, p3, i); }
            else { shade(p0, p1, p3, i); shade(p0, p3, p2, i); }
        }
    for (int l = 0; l + 1 < L; l++)                  // sides
        for (int i = 0; i < A; i++) {
            int j = (i + 1) % A;
            quad(ring[l * A + i], ring[l * A + j], ring[(l + 1) * A + i], ring[(l + 1) * A + j], i);
        }
    Vector3 bottom = { 0, -D * 1.02f, 0 };            // close the bottom
    for (int i = 0; i < A; i++) {
        int j = (i + 1) % A;
        Vector3 a = ring[(L - 1) * A + i], b = ring[(L - 1) * A + j];
        Vector3 n = Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(bottom, a));
        if (n.y > 0) shade(a, bottom, b, i); else shade(a, b, bottom, i);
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
    // ---- Fram Strait (HAUSGARTEN, 79 N). Depths below the surface, except the bottom dwellers further down ----
    // Greenland sharks patrol the deep slopes off Svalbard; polar cod live near the ice; glacier lanternfish, armhook
    // squid and beaked redfish are the common mid-water animals in the Atlantic Water of the West Spitsbergen Current.
    { "Greenland shark",         BODY_SHARK,   PAT_SHARK,     4.5f,  6.5f, 10, 1, 0.35f, 15.0f, 900.0f, { 0.30f, 0.30f, 0.29f }, { 0.40f, 0.40f, 0.38f }, { 0.32f, 0.32f, 0.30f }, 2, true },
    { "Polar cod",               BODY_TORPEDO, PAT_GRADIENT,  0.15f, 0.25f, 4, 35, 0.7f,   5.0f, 150.0f, { 0.45f, 0.42f, 0.35f }, { 0.85f, 0.85f, 0.82f }, { 0.55f, 0.52f, 0.45f }, 2, true },
    { "Glacier lanternfish",     BODY_SMALL,   PAT_GRADIENT,  0.05f, 0.08f, 4, 40, 0.6f, 200.0f, 600.0f, { 0.12f, 0.14f, 0.18f }, { 0.75f, 0.78f, 0.82f }, { 0.20f, 0.22f, 0.26f }, 2, true },
    { "Armhook squid",           BODY_SQUID,   PAT_SHARK,     0.20f, 0.35f, 3, 10, 0.9f, 100.0f, 500.0f, { 0.62f, 0.30f, 0.22f }, { 0.85f, 0.55f, 0.45f }, { 0.50f, 0.22f, 0.16f }, 2, true },
    { "Beaked redfish",          BODY_SMALL,   PAT_GRADIENT,  0.30f, 0.45f, 2, 12, 0.5f, 300.0f, 700.0f, { 0.88f, 0.22f, 0.16f }, { 0.95f, 0.55f, 0.45f }, { 0.80f, 0.20f, 0.15f }, 2, true },
    // ---- Bottom dwellers (heights are above the seafloor) ----
    { "Pacific grenadier",       BODY_LONG,    PAT_GRADIENT,  0.60f, 0.90f, 3,  4, 0.3f,   0.5f,   4.0f, { 0.45f, 0.42f, 0.40f }, { 0.62f, 0.60f, 0.56f }, { 0.40f, 0.38f, 0.36f }, 1, false },
    { "Sablefish",               BODY_TORPEDO, PAT_GRADIENT,  0.60f, 0.90f, 2,  6, 0.6f,   1.0f,   8.0f, { 0.16f, 0.16f, 0.18f }, { 0.36f, 0.36f, 0.40f }, { 0.15f, 0.15f, 0.17f }, 1, false },
    { "Pacific hagfish",         BODY_LONG,    PAT_GRADIENT,  0.40f, 0.50f, 3,  3, 0.25f,  0.2f,   1.0f, { 0.72f, 0.52f, 0.52f }, { 0.85f, 0.68f, 0.66f }, { 0.70f, 0.50f, 0.50f }, 1, false },
    { "Vampire squid",           BODY_SQUID,   PAT_SHARK,     0.25f, 0.30f, 3,  1, 0.3f,  20.0f, 150.0f, { 0.35f, 0.08f, 0.10f }, { 0.55f, 0.15f, 0.18f }, { 0.20f, 0.04f, 0.06f }, 1, false },
    // Fram Strait deep floor (~2,500 m): the fish caught and filmed at HAUSGARTEN
    { "Glacial eelpout",         BODY_LONG,    PAT_GRADIENT,  0.40f, 0.70f, 3,  2, 0.25f,  0.2f,   2.0f, { 0.55f, 0.45f, 0.42f }, { 0.72f, 0.62f, 0.58f }, { 0.45f, 0.38f, 0.36f }, 2, false },
    { "Scalebelly eelpout",      BODY_LONG,    PAT_GRADIENT,  0.20f, 0.30f, 3,  3, 0.25f,  0.2f,   1.5f, { 0.62f, 0.52f, 0.45f }, { 0.80f, 0.72f, 0.64f }, { 0.55f, 0.45f, 0.40f }, 2, false },
    { "Black seasnail",          BODY_LONG,    PAT_GRADIENT,  0.15f, 0.25f, 3,  2, 0.2f,   0.5f,   6.0f, { 0.10f, 0.09f, 0.11f }, { 0.22f, 0.20f, 0.24f }, { 0.08f, 0.08f, 0.10f }, 2, false },
    { "Silvery rockling",        BODY_LONG,    PAT_GRADIENT,  0.25f, 0.40f, 2,  2, 0.3f,   0.3f,   3.0f, { 0.60f, 0.38f, 0.32f }, { 0.82f, 0.70f, 0.62f }, { 0.52f, 0.32f, 0.28f }, 2, false },
};
static const int FISH_SPECIES = sizeof(FISH) / sizeof(FISH[0]);
static const float FISH_SIZE_SCALE  = 2.5f;   // fish under 1.2 m are drawn this many times bigger (big animals stay life-size)
// every small species gets Gfx().fishScale times more schools (3 on High)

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

static const float CHUNK = 40.0f;          // coral is built in 40 m squares around you
static int ChunkRange(int) { return Gfx().chunkRange; }   // this many squares in every direction (3 on High); past this, the far tiles take over
static const int   TILE_CHUNKS = 5;        // far seabed tiles are 5 x 5 chunks = 200 x 200 m
static const float TILE = CHUNK * TILE_CHUNKS;
static float ViewDist() { return Gfx().viewDist; }   // everything is drawn out to this far (2 km on High)
static const float FAR_MIN_SIZE[3] = { 0.0f, 1.0f, 2.0f };   // far tiles: smallest object kept at each level...
static const float FAR_LEVEL_DIST[2] = { 600.0f, 1200.0f };  // ...and where the levels start (each about 1.5 pixels)
static const float SHORE_EXTENT = 5000.0f; // shore map covers -5000..5000 m
static const float EYE = 2.2f;             // eye height above the waves when floating

// =====================================================================
//  INTERACTIVE WATER: a 64 x 64 m patch around you that follows the wave equation.
//  Splashes and your wake spread out as real rings at ~2.4 m/s, bounce off each other and fade.
// =====================================================================

static Vector3 CurrentAt(const World& w, float y);   // the water's flow (tide + ocean current), see SEA STATE
static void UpdateSeaState(World& w);
static float Rand01() { return GetRandomValue(0, 100000) / 100000.0f; }
static float RandRange(float a, float b) { return a + (b - a) * Rand01(); }

void UnloadMeshes(std::vector<Mesh>& v) { for (Mesh& m : v) UnloadMesh(m); v.clear(); }
static void UnloadFarTile(FarTile& t);
void UnloadWorld(World& w) {
    UnloadMeshes(w.trashMesh);
    UnloadMeshes(w.terrain); UnloadMeshes(w.islandPatches); UnloadMeshes(w.vegetation); UnloadMeshes(w.bergs); UnloadMeshes(w.fishMesh);
    for (CoralChunk& c : w.chunks) if (c.mesh.vertexCount > 0) UnloadMesh(c.mesh);
    for (FarTile& t : w.tiles) UnloadFarTile(t);
    Mesh* ms[] = { &w.floeMesh, &w.turtleMesh, &w.crabMesh, &w.birdBody, &w.birdWing, &w.monBody, &w.monUpper, &w.monLower, &w.monTail,
                   &w.isletMesh, &w.towerMesh, &w.orcaBody, &w.orcaFlukes, &w.penguinMesh };
    for (Mesh* m : ms) if (m->vertexCount > 0) UnloadMesh(*m);
    if (w.shoreTex.id > 0) UnloadTexture(w.shoreTex);
    w = World();
}

// ---------------- Coral chunks ----------------

// =====================================================================
//  DEEP-SEA GARDENS (Monterey canyon floor ~1,000 m)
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
    size_t first = mb.P.size();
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
    ClampToSeaweedTop(mb, first);
}
static Vector3 ReefColor(Rng& rng, int family);
static void FarCoralCluster(MeshBuilder& mb, Rng& rng, const GroundSampler& gs, float cx, float cz, float S) {
    // seen from far off a bommie is a mottled mound with blotches of coral colour on top
    float gy = gs.at(cx, cz);
    FarLump(mb, { cx, gy - 0.3f, cz }, 0.9f * S, 0.55f * S, ToColor(ReefColor(rng, 6 /*RF_ROCK*/)));
    for (int i = 0; i < 7; i++) {
        float a = rng.r(0, 2.0f * PI), off = rng.r(0.05f, 0.7f) * S;
        float bx = cx + cosf(a) * off, bz = cz + sinf(a) * off;
        static const int fams[7] = { 0, 2, 3, 4, 0, 2, 5 };      // acropora, massive, pocillopora, soft, ..., fan
        FarLump(mb, { bx, gy + (0.45f - 0.4f * off / S) * S * 0.9f, bz }, rng.r(0.22f, 0.4f) * S, rng.r(0.25f, 0.45f) * S, ToColor(ReefColor(rng, fams[i])));
    }
}

// ---------------- One 40 x 40 m chunk of seabed life ----------------
// Every object's place and size come from a random stream of its own kind, and its shape from its own seed.
// So the full-detail chunk (near you) and the low-detail far version put the same things in the same places.
// far = build the low-detail version (small things like seagrass and sea stars are left out).
// minSize (far only) = also leave out anything smaller than this many metres: from far enough away it would be
// smaller than a pixel and just flicker.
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
            } else continue;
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
        } else if (t < 0.40f) {                           // brittle stars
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
        } else {                                          // rocks
            Vector3 rad = { ir.r(0.3f, 0.9f), ir.r(0.2f, 0.5f), ir.r(0.3f, 0.9f) };
            Color col = ToColor(Mix3({ 0.42f, 0.40f, 0.38f }, { 0.30f, 0.30f, 0.32f }, ir.f()));
            if (!far) AddBlob(mb, ir, c, rad, 3, 6, col, 0.3f, 0.15f);
            else if (rad.x + rad.z >= minSize) FarLump(mb, c, 0.5f * (rad.x + rad.z), rad.y, col, -5.0f);
        }
    }
}

// =====================================================================
//  HAUSGARTEN (Fram Strait, ~2,500 m): the animals seen on the seafloor by the AWI observatory's towed cameras
//  (Soltwedel et al. 2009; Taylor et al. 2016, 2017; Bergmann et al.). Small animals are drawn ~3x life size so
//  you can see them, like the small fish. Everything is pale: there is no light down here to show off colours in.
//   - brittle star Ophiocten gracilis: the most common animal on the slope, in carpets on the mud
//   - sea cucumbers Kolga hyalina (translucent pink, in swarms) and Elpidia heckeri (small, pale, thousands)
//   - stalked glass sponge Caulophacus arcticus and the carnivorous sponge Cladorhiza gelida
//   - sea lily Bathycrinus carpenterii: a stalked crinoid, a feathery crown on a thread-thin stem
//   - anemones (Bathyphellia margaritacea, a purple actinian) and the soft coral Gersemia fruticosa
//   - cushion star Hymenaster pellucidus, the urchin Pourtalesia jeffreysi, the sea spider Ascorhynchus abyssi
//   - dropstones: rocks rafted out by icebergs and dropped as they melted - the only hard ground, so sponges and
//     anemones settle on them; and the tubes of worms (Byglides groenlandica) sticking out of the mud
// =====================================================================
static void AddStalkedSponge(MeshBuilder& mb, Rng& rng, Vector3 base, float h) {          // Caulophacus arcticus
    Color c = ToColor(Mix3({ 0.92f, 0.90f, 0.82f }, { 0.85f, 0.83f, 0.74f }, rng.f()));
    Vector3 top = { base.x + rng.r(-0.08f, 0.08f) * h, base.y + h, base.z + rng.r(-0.08f, 0.08f) * h };
    AddTube(mb, Vector3Subtract(base, Vector3Scale(UP, 0.05f)), top, 0.035f * h, 0.03f * h, 5, Shade(c, 0.8f), c, c, CAP_NONE);
    AddBlob(mb, rng, top, { 0.38f * h, 0.06f * h, 0.38f * h }, 2, 9, c, 0.15f, 0.1f);       // the flat disc on top
}
static void AddCarnivorousSponge(MeshBuilder& mb, Rng& rng, Vector3 base, float h) {      // Cladorhiza gelida
    Color c = ToColor({ 0.90f, 0.88f, 0.80f });
    Vector3 top = { base.x, base.y + h, base.z };
    AddTube(mb, Vector3Subtract(base, Vector3Scale(UP, 0.03f)), top, 0.03f * h, 0.012f * h, 4, Shade(c, 0.85f), c, c, CAP_NONE);
    int n = rng.i(5, 8);
    for (int i = 0; i < n; i++) {                                    // the hooked side filaments it catches food with
        float t = 0.3f + 0.65f * i / n, a = rng.r(0, 2 * PI);
        Vector3 p = { base.x, base.y + h * t, base.z };
        Vector3 q = Vector3Add(p, { cosf(a) * 0.18f * h, 0.05f * h, sinf(a) * 0.18f * h });
        AddTube(mb, p, q, 0.008f * h, 0.004f * h, 3, c, Shade(c, 1.05f), c, CAP_NONE);
    }
}
static void AddSeaLily(MeshBuilder& mb, Rng& rng, Vector3 base, float h) {                // Bathycrinus carpenterii
    Color stem = ToColor({ 0.82f, 0.78f, 0.66f }), crown = ToColor({ 0.94f, 0.90f, 0.78f });
    float lean = rng.r(0, 2 * PI);
    Vector3 top = { base.x + cosf(lean) * 0.12f * h, base.y + h, base.z + sinf(lean) * 0.12f * h };   // bent by the current
    AddTube(mb, Vector3Subtract(base, Vector3Scale(UP, 0.03f)), top, 0.012f * h, 0.01f * h, 4, stem, stem, stem, CAP_NONE);
    for (int i = 0; i < 10; i++) {                                   // ten feathery arms, held up like a closed hand
        float a = 2 * PI * i / 10 + rng.r(-0.1f, 0.1f);
        Vector3 tip = Vector3Add(top, { cosf(a) * 0.09f * h, 0.16f * h, sinf(a) * 0.09f * h });
        AddTube(mb, top, tip, 0.012f * h, 0.004f * h, 3, crown, Shade(crown, 1.05f), crown, CAP_NONE);
    }
}
static void AddDeepAnemone(MeshBuilder& mb, Rng& rng, Vector3 base, float h, Color c) {    // low column, short tentacles
    AddTube(mb, Vector3Subtract(base, Vector3Scale(UP, 0.03f)), Vector3Add(base, Vector3Scale(UP, h)), 0.32f * h, 0.36f * h, 7, Shade(c, 0.85f), c, c, CAP_NONE);
    for (int i = 0; i < 12; i++) {
        float a = 2 * PI * i / 12;
        Vector3 p = Vector3Add(base, { cosf(a) * 0.3f * h, h, sinf(a) * 0.3f * h });
        AddTube(mb, p, Vector3Add(p, { cosf(a) * 0.35f * h, 0.25f * h, sinf(a) * 0.35f * h }), 0.04f * h, 0.01f * h, 3, c, Shade(c, 1.1f), c, CAP_NONE);
    }
    (void)rng;
}
static void AddSmallCucumber(MeshBuilder& mb, Rng& rng, Vector3 c, float len, Color col) {  // a plain little sausage
    float a = rng.r(0, 2 * PI);
    Vector3 dir = { cosf(a), 0, sinf(a) };
    AddBlob(mb, rng, Vector3Add(c, Vector3Scale(UP, len * 0.2f)),
            { len * 0.5f * fabsf(dir.x) + len * 0.2f, len * 0.2f, len * 0.5f * fabsf(dir.z) + len * 0.2f }, 2, 6, col, 0.15f, 0.1f);
}
static void AddSeaSpider(MeshBuilder& mb, Rng& rng, Vector3 c, float r) {                 // Ascorhynchus abyssi
    Color col = ToColor({ 0.88f, 0.62f, 0.40f });
    Vector3 body = Vector3Add(c, Vector3Scale(UP, r * 0.35f));
    AddBlob(mb, rng, body, { r * 0.12f, r * 0.08f, r * 0.3f }, 2, 5, col, 0.0f, 0.1f);
    for (int i = 0; i < 8; i++) {
        float a = (i < 4 ? -1.0f : 1.0f) * (0.5f + 0.35f * (i % 4)) + (i < 4 ? 0.0f : PI);
        Vector3 knee = Vector3Add(body, { cosf(a) * r * 0.55f, r * 0.25f, sinf(a) * r * 0.55f });
        Vector3 foot = Vector3Add(c, { cosf(a) * r, 0.0f, sinf(a) * r });
        AddTube(mb, body, knee, r * 0.02f, r * 0.015f, 3, col, col, col, CAP_NONE);
        AddTube(mb, knee, foot, r * 0.015f, r * 0.01f, 3, col, col, col, CAP_NONE);
    }
}
static void AddHausgarten(MeshBuilder& mb, const GroundSampler& gs, int cx, int cz, bool far, float minSize, std::vector<Obstacle>* obs) {
    float x0 = cx * CHUNK, z0 = cz * CHUNK;
    const float S = 3.0f;                                            // small animals drawn this many times bigger
    Rng dr(HashCell(cx, cz) ^ 0x7A55u);
    for (int k = 0; k < 4; k++) {                                    // dropstones, with sponges and anemones on them
        float x = x0 + dr.f() * CHUNK, z = z0 + dr.f() * CHUNK, roll = dr.f();
        Vector3 rad = { dr.r(0.25f, 0.9f), dr.r(0.2f, 0.55f), dr.r(0.25f, 0.9f) };
        uint32_t seed = dr.next();
        if (roll > 0.55f) continue;
        float h = gs.at(x, z);
        Vector3 c = { x, h, z };
        Color col = ToColor(Mix3({ 0.40f, 0.39f, 0.37f }, { 0.30f, 0.30f, 0.31f }, Hash2i(cx * 7 + k, cz)));
        Rng ir(seed);
        if (far) { if (rad.x + rad.z >= minSize) FarLump(mb, c, 0.5f * (rad.x + rad.z), rad.y, col, -5.0f); continue; }
        AddBlob(mb, ir, c, rad, 3, 7, col, 0.35f, 0.15f);
        Vector3 top = { x, h + rad.y * 0.9f, z };
        int n = ir.i(0, 3);
        for (int i = 0; i < n; i++) {
            Vector3 p = { top.x + ir.r(-0.4f, 0.4f) * rad.x, top.y, top.z + ir.r(-0.4f, 0.4f) * rad.z };
            if (ir.f() < 0.5f) AddDeepAnemone(mb, ir, p, ir.r(0.04f, 0.07f) * S, ir.f() < 0.6f ? Color{ 236, 230, 222, 255 } : Color{ 150, 90, 160, 255 });
            else AddStalkedSponge(mb, ir, p, ir.r(0.15f, 0.3f) * S);
        }
        if (obs && rad.x > 0.5f) obs->push_back({ x, z, rad.x, h + rad.y });
    }
    Rng gr(HashCell(cx, cz) ^ 0x8B66u);
    for (int k = 0; k < 40; k++) {                                   // the upright animals: sponges, sea lilies, anemones, soft corals
        float x = x0 + gr.f() * CHUNK, z = z0 + gr.f() * CHUNK, t = gr.f(), u = gr.f();
        uint32_t seed = gr.next();
        float patch = SmoothStepF(0.4f, 0.65f, Fbm2(x * 0.03f + 21.0f, z * 0.03f - 8.0f, 3));
        if (gr.f() > 0.25f + 0.75f * patch) continue;
        float h = gs.at(x, z) - 0.03f;
        Vector3 b = { x, h, z };
        Rng ir(seed);
        float size;
        if (t < 0.30f) {                                             // stalked glass sponges, up to ~25 cm tall (x3)
            size = Lerp(0.15f, 0.25f, u) * S;
            if (far) { if (size >= minSize) FarSpire(mb, b, size, size * 0.3f, ToColor({ 0.90f, 0.88f, 0.80f }), -5.0f); continue; }
            AddStalkedSponge(mb, ir, b, size);
        } else if (t < 0.50f) {                                      // sea lilies
            size = Lerp(0.12f, 0.2f, u) * S;
            if (far) continue;
            AddSeaLily(mb, ir, b, size);
        } else if (t < 0.65f) {                                      // carnivorous sponges
            size = Lerp(0.1f, 0.18f, u) * S;
            if (far) continue;
            AddCarnivorousSponge(mb, ir, b, size);
        } else if (t < 0.88f) {                                      // anemones: pearly white or purple
            size = Lerp(0.03f, 0.06f, u) * S;
            if (far) continue;
            AddDeepAnemone(mb, ir, b, size, ir.f() < 0.65f ? Color{ 236, 230, 222, 255 } : Color{ 150, 90, 160, 255 });
        } else {                                                     // soft coral Gersemia
            size = Lerp(0.08f, 0.15f, u) * S;
            if (far) continue;
            AddSoftCoral(mb, ir, b, size);
        }
    }
    if (far) return;                                                 // everything below is too small to see from far away
    Rng br(HashCell(cx, cz) ^ 0x9C77u);
    float swarm = SmoothStepF(0.55f, 0.7f, Fbm2(x0 * 0.006f + 3.0f, z0 * 0.006f + 17.0f, 3));   // where Kolga gathers
    for (int k = 0; k < 320; k++) {                                  // the little things lying on the mud
        float x = x0 + br.f() * CHUNK, z = z0 + br.f() * CHUNK, t = br.f();
        uint32_t seed = br.next();
        Vector3 c = { x, gs.at(x, z), z };
        Rng ir(seed);
        if (t < 0.45f) {                                             // brittle stars (Ophiocten gracilis)
            AddSeaStar(mb, ir, c, ir.r(0.035f, 0.05f) * S, ToColor(Mix3({ 0.86f, 0.84f, 0.78f }, { 0.72f, 0.68f, 0.62f }, ir.f())), 5, 0.2f);
        } else if (t < 0.70f) {                                      // Elpidia heckeri: small pale sea cucumbers
            AddSmallCucumber(mb, ir, c, ir.r(0.02f, 0.04f) * S, ToColor({ 0.90f, 0.82f, 0.80f }));
        } else if (t < 0.70f + 0.18f * swarm) {                      // Kolga hyalina: translucent pink, in swarms
            AddSmallCucumber(mb, ir, c, ir.r(0.03f, 0.06f) * S, ToColor({ 0.95f, 0.66f, 0.70f }));
        } else if (t < 0.92f) {                                      // worm tubes sticking out of the mud
            Vector3 tip = Vector3Add(c, { ir.r(-0.01f, 0.01f), ir.r(0.02f, 0.04f) * S, ir.r(-0.01f, 0.01f) });
            AddTube(mb, Vector3Subtract(c, Vector3Scale(UP, 0.02f)), tip, 0.006f * S, 0.005f * S, 3, ToColor({ 0.56f, 0.52f, 0.45f }), ToColor({ 0.64f, 0.60f, 0.52f }), ToColor({ 0.3f, 0.3f, 0.3f }), CAP_NONE);
        } else if (t < 0.96f) {                                      // cushion star Hymenaster
            AddSeaStar(mb, ir, c, ir.r(0.04f, 0.07f) * S, ToColor({ 0.92f, 0.78f, 0.76f }), 5, 0.7f);
        } else if (t < 0.985f) {                                     // urchin Pourtalesia: a small pink bottle
            AddBlob(mb, ir, Vector3Add(c, Vector3Scale(UP, 0.03f * S)), { 0.02f * S, 0.025f * S, 0.045f * S }, 2, 6, ToColor({ 0.85f, 0.55f, 0.65f }), 0.1f, 0.1f);
        } else {                                                     // sea spider
            AddSeaSpider(mb, ir, c, ir.r(0.04f, 0.07f) * S);
        }
    }
}

// =====================================================================
//  GREAT BARRIER REEF CORAL (detailed)
//  The reef grows as "bommies": mounds of old reef rock crusted in purple-pink coralline algae and turf,
//  every surface taken over by corals - table and branching Acropora with pale growing tips, cauliflower
//  Pocillopora, big lumpy Porites, brain corals, plate corals, leather and finger soft corals, sea fans -
//  with anemones, giant clams, sponges and green algae tucked in between, and rubble on the sand around.
//  How fine the detail goes (tips, tentacles, branch depth) follows the quality setting.
// =====================================================================
static inline Vector3 vadd(Vector3 a, Vector3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
static inline Vector3 vsub(Vector3 a, Vector3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
static inline Vector3 vmul(Vector3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
static inline Vector3 vmad(Vector3 a, Vector3 b, float k) { return { a.x + b.x * k, a.y + b.y * k, a.z + b.z * k }; }
static float g_coralDetScale = 1.0f;   // set while building a chunk: full detail right around you, lighter further out
static float CoralDet() { static const float d[Q_COUNT] = { 0.4f, 0.7f, 1.0f, 1.5f }; return d[g_quality] * g_coralDetScale; }
static int DetCount(float n) { return std::max(1, (int)roundf(n * CoralDet())); }
static Color ShadeV(Vector3 v, float k) { return ToColor(Vector3Scale(v, k)); }

enum ReefFamily { RF_ACRO, RF_TIP, RF_MASSIVE, RF_POCILLO, RF_SOFT, RF_FAN, RF_ROCK, RF_SPONGE };
static Vector3 ReefColor(Rng& rng, int family) {
    static const Vector3 acro[]    = { { 0.74f, 0.48f, 0.30f }, { 0.82f, 0.56f, 0.34f }, { 0.64f, 0.44f, 0.52f }, { 0.88f, 0.42f, 0.30f },
                                       { 0.58f, 0.62f, 0.42f }, { 0.52f, 0.58f, 0.72f }, { 0.80f, 0.62f, 0.46f }, { 0.92f, 0.34f, 0.28f } };
    static const Vector3 tips[]    = { { 0.96f, 0.93f, 0.86f }, { 0.70f, 0.84f, 0.98f }, { 0.84f, 0.66f, 0.95f }, { 0.98f, 0.86f, 0.70f } };
    static const Vector3 massive[] = { { 0.82f, 0.74f, 0.56f }, { 0.70f, 0.60f, 0.42f }, { 0.62f, 0.66f, 0.46f }, { 0.58f, 0.48f, 0.54f },
                                       { 0.86f, 0.80f, 0.66f }, { 0.76f, 0.62f, 0.46f } };
    static const Vector3 pocillo[] = { { 0.90f, 0.56f, 0.66f }, { 0.86f, 0.78f, 0.62f }, { 0.64f, 0.46f, 0.34f }, { 0.68f, 0.46f, 0.74f },
                                       { 0.96f, 0.68f, 0.60f } };
    static const Vector3 soft[]    = { { 0.78f, 0.62f, 0.84f }, { 0.94f, 0.66f, 0.72f }, { 0.96f, 0.76f, 0.56f }, { 0.88f, 0.80f, 0.54f },
                                       { 0.66f, 0.74f, 0.58f } };
    static const Vector3 fan[]     = { { 0.86f, 0.26f, 0.24f }, { 0.96f, 0.56f, 0.22f }, { 0.62f, 0.30f, 0.66f }, { 0.96f, 0.84f, 0.36f } };
    static const Vector3 rock[]    = { { 0.56f, 0.42f, 0.60f }, { 0.70f, 0.48f, 0.56f }, { 0.42f, 0.44f, 0.27f }, { 0.34f, 0.31f, 0.34f },
                                       { 0.62f, 0.52f, 0.62f } };
    static const Vector3 sponge[]  = { { 0.62f, 0.32f, 0.62f }, { 0.40f, 0.52f, 0.80f }, { 0.72f, 0.36f, 0.26f }, { 0.86f, 0.66f, 0.30f } };
    const Vector3* p; int n;
    switch (family) {
        case RF_ACRO: p = acro; n = 8; break;          case RF_TIP: p = tips; n = 4; break;
        case RF_MASSIVE: p = massive; n = 6; break;    case RF_POCILLO: p = pocillo; n = 5; break;
        case RF_SOFT: p = soft; n = 5; break;          case RF_FAN: p = fan; n = 4; break;
        case RF_ROCK: p = rock; n = 5; break;          default: p = sponge; n = 4; break;
    }
    return Vector3Scale(p[rng.i(0, n - 1)], rng.r(0.9f, 1.08f));
}

// A tiny 3-sided cone: one corallite / growing tip / tentacle stub
static void AddSpike(MeshBuilder& mb, Vector3 p, Vector3 dir, float len, float r, Color c0, Color c1, float sway = 0.0f) {
    Vector3 u, v; Basis(dir, &u, &v);
    Vector3 tip = vmad(p, dir, len);
    Vector3 b[3];
    for (int i = 0; i < 3; i++) { float a = i * 2.0944f; b[i] = vadd(p, vadd(vmul(u, cosf(a) * r), vmul(v, sinf(a) * r))); }
    Color ct = sway > 0.0f ? WithSway(c1, sway) : c1;
    for (int i = 0; i < 3; i++) mb.tri(b[i], b[(i + 1) % 3], tip, c0, c0, ct, vsub(vmul(vadd(b[i], b[(i + 1) % 3]), 0.5f), p));
}

// ---- Table coral (Acropora hyacinthus): a flat, lobed plate on a short stalk, its top bristling with tips ----
static void AddTableCoral(MeshBuilder& mb, Rng& rng, Vector3 base, float R, Vector3 col, Vector3 tipC, float maxY) {
    float stalkH = R * rng.r(0.22f, 0.45f);
    Vector3 top = vmad(base, UP, stalkH);
    if (top.y > maxY - 0.15f) { top.y = maxY - 0.15f; stalkH = top.y - base.y; if (stalkH < 0.05f) return; }
    AddTube(mb, vmad(base, UP, -0.1f), top, R * 0.13f, R * 0.09f, 6, ShadeV(col, 0.55f), ShadeV(col, 0.7f), ShadeV(col, 0.7f), CAP_NONE);
    Vector3 n = Vector3Normalize({ rng.r(-0.12f, 0.12f), 1.0f, rng.r(-0.12f, 0.12f) });
    Vector3 u, v; Basis(n, &u, &v);
    int SL = std::max(16, DetCount(34)), RG = std::max(3, DetCount(6));
    float ph1 = rng.r(0, 6.28f), ph2 = rng.r(0, 6.28f), curl = rng.r(0.04f, 0.12f);
    float thick = R * 0.05f;
    auto P = [&](int k, int s, bool bottom) {
        float t = (float)k / RG, th = 2.0f * PI * s / SL;
        float rr = R * t * (1.0f + 0.13f * sinf(5.0f * th + ph1) * t + 0.05f * sinf(13.0f * th + ph2) * t);
        float h = R * curl * t * t * t - (bottom ? thick * (1.0f - 0.5f * t) : 0.0f);
        return vmad(vadd(top, vadd(vmul(u, cosf(th) * rr), vmul(v, sinf(th) * rr))), n, h);
    };
    Vector3 dark = Vector3Scale(col, 0.62f);
    for (int k = 0; k < RG; k++)
        for (int s = 0; s < SL; s++) {
            float t0 = (float)k / RG, t1 = (float)(k + 1) / RG;
            Color c0 = ToColor(Mix3(col, Mix3(col, tipC, 0.75f), SmoothStepF(0.65f, 1.0f, t0)));
            Color c1 = ToColor(Mix3(col, Mix3(col, tipC, 0.75f), SmoothStepF(0.65f, 1.0f, t1)));
            Vector3 a = P(k, s, false), b = P(k, s + 1, false), c = P(k + 1, s, false), d = P(k + 1, s + 1, false);
            mb.tri(a, c, d, c0, c1, c1, n); mb.tri(a, d, b, c0, c1, c0, n);
            Vector3 a2 = P(k, s, true), b2 = P(k, s + 1, true), c2 = P(k + 1, s, true), d2 = P(k + 1, s + 1, true);
            Color cb = ToColor(dark);
            mb.tri(a2, c2, d2, cb, Vector3Negate(n)); mb.tri(a2, d2, b2, cb, Vector3Negate(n));
            if (k == RG - 1) {                                                   // the rim, pale where it's growing
                Color cr = ToColor(Mix3(col, tipC, 0.85f));
                Vector3 out = vsub(vmul(vadd(c, d), 0.5f), top);
                mb.tri(c, d, d2, cr, out); mb.tri(c, d2, c2, cr, out);
            }
        }
    int tips = std::min(320, DetCount(60.0f * R * R));                         // the bristly top: little upright branchlets
    for (int i = 0; i < tips; i++) {
        float t = sqrtf(rng.f()) * 0.97f, th = rng.r(0, 2.0f * PI);
        float rr = R * t * (1.0f + 0.13f * sinf(5.0f * th + ph1) * t + 0.05f * sinf(13.0f * th + ph2) * t);
        Vector3 p = vmad(vadd(top, vadd(vmul(u, cosf(th) * rr), vmul(v, sinf(th) * rr))), n, R * curl * t * t * t);
        Vector3 d = Vector3Normalize(vadd(n, { rng.r(-0.3f, 0.3f), 0, rng.r(-0.3f, 0.3f) }));
        Vector3 cc = Mix3(col, tipC, SmoothStepF(0.55f, 1.0f, t) * 0.9f + rng.r(0.0f, 0.15f));
        AddSpike(mb, p, d, R * rng.r(0.035f, 0.07f), R * 0.018f, ShadeV(col, 0.9f), ToColor(cc));
    }
}

// ---- Branching Acropora (staghorn / bushy): forking branches, darker at the base, pale at the growing tips ----
static void AcroBranch(MeshBuilder& mb, Rng& rng, Vector3 p, Vector3 dir, float len, float r, int depth, int maxDepth,
                       Vector3 col, Vector3 tipC, float maxY) {
    Vector3 e = vmad(p, dir, len);
    if (e.y > maxY) { len = fmaxf(0.04f, (maxY - p.y) / fmaxf(dir.y, 0.25f)); e = vmad(p, dir, len); }
    float t0 = 1.0f - (float)depth / maxDepth, t1 = 1.0f - (float)(depth - 1) / maxDepth;
    Color c0 = ToColor(Mix3(Vector3Scale(col, 0.7f), col, t0)), c1 = ToColor(Mix3(Vector3Scale(col, 0.7f), col, fminf(t1, 1.0f)));
    bool leaf = depth == 0;
    Color tipCol = ToColor(tipC);
    AddTube(mb, p, e, r, r * 0.82f, r > 0.035f ? 5 : 4, c0, leaf ? ToColor(Mix3(col, tipC, 0.7f)) : c1, tipCol, leaf ? CAP_SOLID : CAP_NONE);
    if (CoralDet() >= 0.7f) {                                                    // little side corallites
        int nc = (int)(len / (r * 3.0f) * CoralDet());
        for (int i = 0; i < std::min(nc, 6); i++) {
            Vector3 u, v; Basis(dir, &u, &v);
            float a = rng.r(0, 6.28f);
            Vector3 side = vadd(vmul(u, cosf(a)), vmul(v, sinf(a)));
            Vector3 at = vmad(vmad(p, dir, len * rng.r(0.15f, 0.9f)), side, r * 0.8f);
            AddSpike(mb, at, Vector3Normalize(vadd(side, vmul(dir, 0.9f))), r * 0.9f, r * 0.35f, c1, ToColor(Mix3(col, tipC, 0.5f)));
        }
    }
    if (leaf) return;
    int n = rng.f() < 0.35f ? 3 : 2;
    for (int i = 0; i < n; i++) {
        Vector3 u, v; Basis(dir, &u, &v);
        float around = rng.r(0, 2.0f * PI);
        Vector3 axis = vadd(vmul(u, cosf(around)), vmul(v, sinf(around)));
        Vector3 nd = RotateAxis(dir, axis, rng.r(0.3f, 0.75f));
        nd = Vector3Normalize(vmad(nd, UP, 0.35f));
        AcroBranch(mb, rng, vmad(e, nd, -r * 0.4f), nd, len * rng.r(0.68f, 0.88f), r * 0.76f, depth - 1, maxDepth, col, tipC, maxY);
    }
}
static void AddAcroBush(MeshBuilder& mb, Rng& rng, Vector3 base, float S, Vector3 col, Vector3 tipC, float maxY) {
    int stems = std::max(3, DetCount(rng.r(4.0f, 6.0f)));
    int depth = CoralDet() >= 1.0f ? 3 : 2;
    for (int i = 0; i < stems; i++) {
        float a = rng.r(0, 6.28f), spread = rng.r(0.15f, 0.7f);
        Vector3 d = Vector3Normalize({ cosf(a) * spread, 1.0f, sinf(a) * spread });
        Vector3 p = vadd(base, { cosf(a) * S * 0.12f, -0.05f, sinf(a) * S * 0.12f });
        AcroBranch(mb, rng, p, d, S * rng.r(0.28f, 0.4f), S * 0.045f, depth, depth, col, tipC, maxY);
    }
}

// ---- Digitate Acropora: a low crust with a crowd of short upright fingers ----
static void AddDigitate(MeshBuilder& mb, Rng& rng, Vector3 base, float S, Vector3 col, Vector3 tipC, float maxY) {
    AddBlob(mb, rng, base, { S * 0.5f, S * 0.12f, S * 0.5f }, 2, 9, ShadeV(col, 0.75f), 0.2f, 0.1f, true);
    int n = std::max(8, DetCount(rng.r(18.0f, 32.0f)));
    for (int i = 0; i < n; i++) {
        float rr = S * 0.45f * sqrtf(rng.f()), a = rng.r(0, 6.28f);
        Vector3 p = vadd(base, { cosf(a) * rr, S * 0.06f, sinf(a) * rr });
        float h = fminf(S * rng.r(0.22f, 0.42f) * (1.0f - 0.5f * rr / S), maxY - p.y);
        if (h < 0.03f) continue;
        Vector3 d = Vector3Normalize({ cosf(a) * 0.15f, 1.0f, sinf(a) * 0.15f });
        float r = S * rng.r(0.035f, 0.05f);
        AddTube(mb, p, vmad(p, d, h), r, r * 0.8f, 5, ShadeV(col, 0.85f), ToColor(Mix3(col, tipC, 0.5f)), ToColor(tipC), CAP_SOLID);
        if (CoralDet() >= 1.0f)
            for (int k = 0; k < 3; k++) {
                Vector3 u, v; Basis(d, &u, &v); float b = rng.r(0, 6.28f);
                Vector3 side = vadd(vmul(u, cosf(b)), vmul(v, sinf(b)));
                AddSpike(mb, vmad(vmad(p, d, h * rng.r(0.3f, 0.85f)), side, r * 0.8f), Vector3Normalize(vadd(side, d)), r * 0.9f, r * 0.35f,
                         ShadeV(col, 0.9f), ToColor(Mix3(col, tipC, 0.6f)));
            }
    }
}

// ---- Cauliflower coral (Pocillopora): a compact, rounded bush of stubby knobbly branches ----
static void AddPocillopora(MeshBuilder& mb, Rng& rng, Vector3 base, float S, Vector3 col, float maxY) {
    int n = std::max(6, DetCount(rng.r(12.0f, 20.0f)));
    Color dark = ShadeV(col, 0.7f), c = ToColor(col), light = ToColor(Mix3(col, { 1, 1, 1 }, 0.25f));
    for (int i = 0; i < n; i++) {
        float a = rng.r(0, 6.28f), e = rng.r(0.25f, 1.4f);
        Vector3 d = Vector3Normalize({ cosf(a) * cosf(e), sinf(e) + 0.4f, sinf(a) * cosf(e) });
        Vector3 p = vadd(base, { 0, S * 0.05f, 0 });
        float L = S * rng.r(0.25f, 0.38f), r = S * 0.07f;
        Vector3 m = vmad(p, d, L);
        if (m.y > maxY) continue;
        AddTube(mb, p, m, r, r * 0.85f, 5, dark, c, c, CAP_NONE);
        int kids = rng.i(2, 3);
        for (int k = 0; k < kids; k++) {
            Vector3 u, v; Basis(d, &u, &v); float b = rng.r(0, 6.28f);
            Vector3 d2 = Vector3Normalize(vadd(d, vmul(vadd(vmul(u, cosf(b)), vmul(v, sinf(b))), 0.6f)));
            Vector3 e2 = vmad(m, d2, L * rng.r(0.4f, 0.6f));
            if (e2.y > maxY) continue;
            AddTube(mb, m, e2, r * 0.8f, r * 0.75f, 5, c, c, c, CAP_NONE);
            AddBlob(mb, rng, e2, { r * 1.15f, r * 1.0f, r * 1.15f }, 2, 6, light, 0.35f, 0.1f);   // the knobbly end
        }
    }
}

// ---- Massive Porites: huge, smooth-ish lumpy boulders that grow a centimetre a year ----
static void AddPorites(MeshBuilder& mb, Rng& rng, Vector3 base, float R, Vector3 col, float maxY) {
    int lobes = rng.i(1, 4);
    for (int l = 0; l < lobes; l++) {
        float a = rng.r(0, 6.28f), off = l == 0 ? 0.0f : R * rng.r(0.35f, 0.6f), rr = l == 0 ? R : R * rng.r(0.45f, 0.7f);
        Vector3 c = vadd(base, { cosf(a) * off, -rr * 0.15f, sinf(a) * off });
        float ry = fminf(rr * rng.r(0.7f, 0.95f), maxY - c.y);
        if (ry < 0.1f) continue;
        Vector3 cv = Vector3Scale(col, rng.r(0.92f, 1.06f));
        int RI = std::max(3, DetCount(7)), SL = std::max(8, DetCount(18));
        float seed = rng.r(0, 50);
        auto P = [&](int k, int s) {
            float e = (float)k / RI * PI * 0.5f, th = 2.0f * PI * s / SL;
            float bump = 1.0f + 0.10f * (Fbm2(cosf(th) * 2.0f + seed, e * 3.0f + sinf(th) * 2.0f, 3) - 0.5f) * 2.0f
                              + 0.035f * sinf(th * 9.0f + e * 7.0f + seed);
            return vadd(c, { cosf(e) * cosf(th) * rr * bump, sinf(e) * ry * bump, cosf(e) * sinf(th) * rr * bump });
        };
        for (int k = 0; k < RI; k++)
            for (int s = 0; s < SL; s++) {
                Vector3 p00 = P(k, s), p01 = P(k, s + 1), p10 = P(k + 1, s), p11 = P(k + 1, s + 1);
                float sh = 0.82f + 0.25f * (float)k / RI + rng.r(-0.04f, 0.04f);
                Color q = ShadeV(cv, sh);
                mb.triIn(p00, p10, p11, q, c); mb.triIn(p00, p11, p01, q, c);
            }
    }
}

// ---- Brain coral: a dome covered in winding ridges and valleys ----
static void AddBrainCoral(MeshBuilder& mb, Rng& rng, Vector3 base, float R, Vector3 col, float maxY) {
    float ry = fminf(R * rng.r(0.55f, 0.8f), maxY - base.y);
    if (ry < 0.08f) return;
    Vector3 c = vadd(base, { 0, -R * 0.08f, 0 });
    Vector3 ridgeC = Mix3(col, { 0.95f, 0.92f, 0.80f }, 0.35f), valleyC = Vector3Scale(Mix3(col, { 0.35f, 0.45f, 0.25f }, 0.3f), 0.7f);
    int RI = std::max(4, DetCount(12)), SL = std::max(10, DetCount(30));
    float seed = rng.r(0, 50), freq = 22.0f / fmaxf(R, 0.3f) * 0.6f;
    auto meander = [&](Vector3 d) {       // winding grooves: stripes whose direction wanders with noise
        float w = Fbm2(d.x * 2.5f + seed, d.z * 2.5f + d.y * 2.0f, 3) * 6.0f;
        return sinf((d.x * cosf(w) + d.z * sinf(w) + d.y * 0.7f) * freq * R);
    };
    auto P = [&](int k, int s, float* m) {
        float e = (float)k / RI * PI * 0.5f, th = 2.0f * PI * s / SL;
        Vector3 d = { cosf(e) * cosf(th), sinf(e), cosf(e) * sinf(th) };
        *m = meander(d);
        float bump = 1.0f + 0.03f * (*m) + 0.06f * (Noise2(th * 2.0f + seed, e * 3.0f) - 0.5f);
        return vadd(c, { d.x * R * bump, d.y * ry * bump, d.z * R * bump });
    };
    for (int k = 0; k < RI; k++)
        for (int s = 0; s < SL; s++) {
            float m00, m01, m10, m11;
            Vector3 p00 = P(k, s, &m00), p01 = P(k, s + 1, &m01), p10 = P(k + 1, s, &m10), p11 = P(k + 1, s + 1, &m11);
            auto cc = [&](float m) { return ToColor(Mix3(valleyC, ridgeC, m * 0.5f + 0.5f)); };
            mb.tri(p00, p10, p11, cc(m00), cc(m10), cc(m11), vsub(p00, c));
            mb.tri(p00, p11, p01, cc(m00), cc(m11), cc(m01), vsub(p00, c));
        }
}

// ---- Plate / foliose coral (Turbinaria, Montipora): curled overlapping plates in a whorl ----
static void AddFoliose(MeshBuilder& mb, Rng& rng, Vector3 base, float S, Vector3 col, Vector3 tipC, float maxY) {
    int petals = rng.i(4, 7);
    int GU = std::max(3, DetCount(6)), GV = std::max(2, DetCount(4));
    for (int p = 0; p < petals; p++) {
        float a0 = 2.0f * PI * p / petals + rng.r(-0.3f, 0.3f), span = rng.r(0.9f, 1.4f), L = S * rng.r(0.5f, 0.8f);
        float tiltUp = rng.r(0.25f, 0.7f), y0 = rng.r(0.0f, 0.35f) * S;
        Vector3 pc = Mix3(col, tipC, 0.0f);
        for (int i = 0; i < GU; i++)
            for (int j = 0; j < GV; j++) {
                auto Q = [&](int ii, int jj) {
                    float t = (float)ii / GU, w = ((float)jj / GV - 0.5f) * span;
                    float rr = L * t, ang = a0 + w;
                    float y = y0 + rr * tiltUp + rr * rr / L * 0.35f * S / L - fabsf(w) * 0.15f * S * t;
                    return vadd(base, { cosf(ang) * rr, fminf(y, maxY - base.y), sinf(ang) * rr });
                };
                Vector3 a = Q(i, j), b = Q(i + 1, j), c = Q(i, j + 1), d = Q(i + 1, j + 1);
                Color ca = ToColor(Mix3(pc, tipC, SmoothStepF(0.6f, 1.0f, (float)i / GU))), cb = ToColor(Mix3(pc, tipC, SmoothStepF(0.6f, 1.0f, (float)(i + 1) / GU)));
                mb.tri(a, b, d, ca, cb, cb, UP); mb.tri(a, d, c, ca, cb, ca, UP);
            }
    }
}

// ---- Leather coral (Sarcophyton): a thick stalk under a big, ruffled mushroom cap ----
static void AddLeatherCoral(MeshBuilder& mb, Rng& rng, Vector3 base, float S, Vector3 col, float maxY) {
    float H = fminf(S * rng.r(0.3f, 0.5f), maxY - base.y - S * 0.1f);
    if (H < 0.05f) return;
    Vector3 top = vmad(base, UP, H);
    Color stem = ToColor(Mix3(col, { 0.95f, 0.92f, 0.8f }, 0.3f));
    AddTube(mb, base, top, S * 0.16f, S * 0.12f, 8, stem, stem, stem, CAP_NONE);
    int SL = std::max(14, DetCount(32)), RG = std::max(2, DetCount(4));
    float ph = rng.r(0, 6.28f), R = S * rng.r(0.4f, 0.55f);
    auto P = [&](int k, int s) {
        float t = (float)k / RG, th = 2.0f * PI * s / SL;
        float rr = R * (0.15f + 0.85f * t);
        float y = R * 0.15f * t * sinf(th * 6.0f + ph) * t + R * 0.12f * t;
        return vadd(top, { cosf(th) * rr, y, sinf(th) * rr });
    };
    for (int k = 0; k < RG; k++)
        for (int s = 0; s < SL; s++) {
            Vector3 a = P(k, s), b = P(k, s + 1), c = P(k + 1, s), d = P(k + 1, s + 1);
            Color q = WithSway(ShadeV(col, 0.9f + 0.12f * k / RG + rng.r(-0.04f, 0.04f)), 0.08f * k / RG);
            mb.tri(a, c, d, q, UP); mb.tri(a, d, b, q, UP);
        }
}
// ---- Finger leather / Sinularia: a clump of fat, soft, bendy fingers (they sway) ----
static void AddFingerSoftCoral(MeshBuilder& mb, Rng& rng, Vector3 base, float S, Vector3 col, float maxY) {
    int n = std::max(5, DetCount(rng.r(10.0f, 20.0f)));
    Color c0 = ShadeV(col, 0.8f), c1 = ToColor(col), tip = ToColor(Mix3(col, { 1, 1, 1 }, 0.3f));
    for (int i = 0; i < n; i++) {
        float a = rng.r(0, 6.28f), rr = S * 0.3f * sqrtf(rng.f());
        Vector3 p = vadd(base, { cosf(a) * rr, -0.03f, sinf(a) * rr });
        Vector3 d = Vector3Normalize({ cosf(a) * rng.r(0.1f, 0.5f), 1.0f, sinf(a) * rng.r(0.1f, 0.5f) });
        float L = fminf(S * rng.r(0.35f, 0.7f), maxY - p.y), r = S * rng.r(0.05f, 0.08f);
        if (L < 0.05f) continue;
        Vector3 m = vmad(p, d, L * 0.55f);
        Vector3 d2 = Vector3Normalize(vadd(d, { rng.r(-0.4f, 0.4f), 0.1f, rng.r(-0.4f, 0.4f) }));
        Vector3 e = vmad(m, d2, L * 0.45f);
        AddTube(mb, p, m, r, r * 0.9f, 6, c0, WithSway(c1, 0.15f), c1, CAP_NONE);
        AddTube(mb, m, e, r * 0.9f, r * 0.75f, 6, WithSway(c1, 0.15f), WithSway(tip, 0.35f), WithSway(tip, 0.35f), CAP_SOLID);
    }
}

// ---- Sea fan (gorgonian): a flat lace of thin branches facing across the current ----
static void FanBranch(MeshBuilder& mb, Rng& rng, Vector3 p, Vector3 dir, Vector3 planeN, float len, float r, int depth, Color c, float maxY, float sway) {
    Vector3 e = vmad(p, dir, len);
    if (e.y > maxY) return;
    AddTube(mb, p, e, r, r * 0.8f, 3, WithSway(c, sway), WithSway(c, fminf(sway + 0.12f, 0.6f)), c, CAP_NONE);
    if (depth == 0) return;
    for (int s = -1; s <= 1; s += 2) {
        if (rng.f() < 0.15f) continue;
        Vector3 nd = Vector3Normalize(RotateAxis(dir, planeN, s * rng.r(0.25f, 0.6f)));
        FanBranch(mb, rng, e, nd, planeN, len * rng.r(0.7f, 0.9f), r * 0.75f, depth - 1, c, maxY, fminf(sway + 0.12f, 0.6f));
    }
}
static void AddSeaFan(MeshBuilder& mb, Rng& rng, Vector3 base, float S, Vector3 col, float maxY) {
    float a = rng.r(0, 6.28f);
    Vector3 planeN = { cosf(a), 0, sinf(a) };
    Color c = ToColor(col);
    int depth = CoralDet() >= 1.0f ? 5 : CoralDet() >= 0.7f ? 4 : 3;
    int stems = rng.i(2, 3);
    for (int i = 0; i < stems; i++) {
        Vector3 d = Vector3Normalize(RotateAxis(UP, planeN, rng.r(-0.5f, 0.5f)));
        FanBranch(mb, rng, base, d, planeN, S * rng.r(0.22f, 0.3f), S * 0.025f, depth, c, maxY, 0.0f);
    }
}

// ---- Magnificent sea anemone (Heteractis): a magenta column with a carpet of tentacles (home to clownfish) ----
static void AddReefAnemone(MeshBuilder& mb, Rng& rng, Vector3 base, float S, float maxY) {
    static const Vector3 colm[] = { { 0.80f, 0.20f, 0.50f }, { 0.85f, 0.35f, 0.25f }, { 0.55f, 0.30f, 0.65f } };
    static const Vector3 tent[] = { { 0.75f, 0.82f, 0.50f }, { 0.86f, 0.74f, 0.55f }, { 0.60f, 0.80f, 0.72f } };
    Vector3 cc = colm[rng.i(0, 2)], tc = tent[rng.i(0, 2)];
    float H = fminf(S * 0.25f, maxY - base.y - 0.1f);
    if (H < 0.02f) return;
    AddTube(mb, base, vmad(base, UP, H), S * 0.35f, S * 0.42f, 10, ShadeV(cc, 0.8f), ToColor(cc), ShadeV(cc, 0.9f), CAP_SOLID);
    int n = std::min(180, DetCount(110.0f * S * S + 30.0f));
    for (int i = 0; i < n; i++) {
        float rr = S * 0.4f * sqrtf(rng.f()), a = rng.r(0, 6.28f);
        Vector3 p = vadd(base, { cosf(a) * rr, H, sinf(a) * rr });
        Vector3 d = Vector3Normalize({ cosf(a) * (rr / S) * 1.5f + rng.r(-0.3f, 0.3f), 1.0f, sinf(a) * (rr / S) * 1.5f + rng.r(-0.3f, 0.3f) });
        AddSpike(mb, p, d, S * rng.r(0.12f, 0.2f), S * 0.025f, ToColor(tc), ToColor(Mix3(tc, { 1, 1, 1 }, 0.35f)), 0.35f);
    }
}
// ---- Giant clam (Tridacna): wavy shell lips and a brilliant patterned mantle ----
static void AddGiantClam(MeshBuilder& mb, Rng& rng, Vector3 base, float S) {
    static const Vector3 mant[] = { { 0.20f, 0.55f, 0.85f }, { 0.25f, 0.75f, 0.65f }, { 0.55f, 0.35f, 0.80f }, { 0.75f, 0.70f, 0.30f } };
    Vector3 mc = mant[rng.i(0, 3)];
    float a = rng.r(0, 6.28f);
    Vector3 f = { cosf(a), 0, sinf(a) }, s = { -sinf(a), 0, cosf(a) };
    AddBlob(mb, rng, base, { S * 0.55f, S * 0.35f, S * 0.55f }, 2, 8, { 205, 200, 185, 255 }, 0.08f, 0.1f, true);   // shell
    int N = std::max(8, DetCount(20));
    Vector3 top = vmad(base, UP, S * 0.33f);
    for (int i = 0; i < N; i++) {                                     // mantle: an oval with a wavy edge, spotted
        float t0 = 2.0f * PI * i / N, t1 = 2.0f * PI * (i + 1) / N;
        auto E = [&](float t) { float w = 1.0f + 0.12f * sinf(t * 7.0f); return vadd(top, vadd(vmul(f, cosf(t) * S * 0.5f * w), vmul(s, sinf(t) * S * 0.22f * w))); };
        Color c0 = ToColor(Vector3Scale(mc, 0.6f)), c1 = ToColor(rng.f() < 0.3f ? Mix3(mc, { 1, 1, 1 }, 0.5f) : mc);
        mb.tri(top, E(t0), E(t1), c0, c1, c1, UP);
    }
}
// ---- Sponges: purple tube sponges and big barrel sponges ----
static void AddReefSponge(MeshBuilder& mb, Rng& rng, Vector3 base, float S, float maxY) {
    Vector3 col = ReefColor(rng, RF_SPONGE);
    if (rng.f() < 0.5f) {
        int n = rng.i(3, 6);
        for (int i = 0; i < n; i++) {
            float a = rng.r(0, 6.28f), off = S * rng.r(0.0f, 0.2f);
            Vector3 p = vadd(base, { cosf(a) * off, -0.03f, sinf(a) * off });
            Vector3 d = Vector3Normalize({ cosf(a) * 0.25f, 1.0f, sinf(a) * 0.25f });
            float L = fminf(S * rng.r(0.4f, 0.9f), maxY - p.y), r = S * rng.r(0.07f, 0.11f);
            if (L < 0.05f) continue;
            AddTube(mb, p, vmad(p, d, L), r, r * 1.15f, 8, ShadeV(col, 0.8f), ToColor(col), ShadeV(col, 0.5f), CAP_HOLLOW);
        }
    } else {                                                          // barrel: ridged, hollow, wider at the top
        float H = fminf(S * rng.r(0.6f, 0.9f), maxY - base.y);
        int SL = std::max(10, DetCount(20)), RG = 4;
        for (int k = 0; k < RG; k++)
            for (int sI = 0; sI < SL; sI++) {
                auto P = [&](int kk, int ss) {
                    float t = (float)kk / RG, th = 2.0f * PI * ss / SL;
                    float r = S * (0.28f + 0.14f * t) * (1.0f + 0.08f * ((ss % 2) ? 1.0f : -1.0f));
                    return vadd(base, { cosf(th) * r, t * H, sinf(th) * r });
                };
                Vector3 a = P(k, sI), b = P(k, sI + 1), c = P(k + 1, sI), d = P(k + 1, sI + 1);
                Color q = ShadeV(col, 0.75f + 0.2f * k / RG);
                Vector3 ax = { base.x, (a.y + d.y) * 0.5f, base.z };
                mb.triIn(a, c, d, q, ax); mb.triIn(a, d, b, q, ax);
            }
    }
}
// ---- Green bubble algae / Halimeda: a lime-green clump ----
static void AddGreenAlgae(MeshBuilder& mb, Rng& rng, Vector3 base, float S) {
    Color c = ToColor(Mix3({ 0.55f, 0.78f, 0.20f }, { 0.35f, 0.62f, 0.25f }, rng.f()));
    int n = std::max(3, DetCount(9));
    for (int i = 0; i < n; i++) {
        float a = rng.r(0, 6.28f), rr = S * 0.3f * sqrtf(rng.f());
        AddBlob(mb, rng, vadd(base, { cosf(a) * rr, S * rng.r(0.05f, 0.25f), sinf(a) * rr }), { S * 0.18f, S * 0.15f, S * 0.18f }, 2, 6, c, 0.2f, 0.15f);
    }
}
// ---- Mushroom coral (Fungia): a free-living disc on the sand, ridged like the underside of a mushroom ----
static void AddMushroomCoral(MeshBuilder& mb, Rng& rng, Vector3 base, float S) {
    Vector3 col = ReefColor(rng, RF_MASSIVE);
    int N = std::max(12, DetCount(28));
    Vector3 top = vmad(base, UP, S * 0.12f);
    for (int i = 0; i < N; i++) {
        float t0 = 2.0f * PI * i / N, t1 = 2.0f * PI * (i + 1) / N;
        float h0 = (i % 2) ? 0.02f : 0.0f;
        Vector3 e0 = vadd(base, { cosf(t0) * S * 0.5f, h0 * S, sinf(t0) * S * 0.32f }), e1 = vadd(base, { cosf(t1) * S * 0.5f, (0.02f - h0) * S, sinf(t1) * S * 0.32f });
        mb.tri(top, e0, e1, ShadeV(col, 1.0f), ShadeV(col, (i % 2) ? 1.05f : 0.8f), ShadeV(col, (i % 2) ? 0.8f : 1.05f), UP);
    }
}

// One coral, picked by kind, sized by S
enum ReefKind { RK_TABLE, RK_BUSH, RK_DIGITATE, RK_POCILLO, RK_PORITES, RK_BRAIN, RK_FOLIOSE, RK_LEATHER, RK_FINGER, RK_FAN,
                RK_ANEMONE, RK_CLAM, RK_SPONGE, RK_ALGAE, RK_MUSHROOM, RK_COUNT };
static float AddReefCoral(MeshBuilder& mb, Rng& rng, int kind, Vector3 p, float S, float maxY) {   // returns its height
    switch (kind) {
        case RK_TABLE:    AddTableCoral(mb, rng, p, S * 0.8f, ReefColor(rng, RF_ACRO), ReefColor(rng, RF_TIP), maxY); return S * 0.45f;
        case RK_BUSH:     AddAcroBush(mb, rng, p, S, ReefColor(rng, RF_ACRO), ReefColor(rng, RF_TIP), maxY); return S * 0.8f;
        case RK_DIGITATE: AddDigitate(mb, rng, p, S * 0.8f, ReefColor(rng, RF_ACRO), ReefColor(rng, RF_TIP), maxY); return S * 0.35f;
        case RK_POCILLO:  AddPocillopora(mb, rng, p, S * 0.8f, ReefColor(rng, RF_POCILLO), maxY); return S * 0.55f;
        case RK_PORITES:  AddPorites(mb, rng, p, S * 0.6f, ReefColor(rng, RF_MASSIVE), maxY); return S * 0.55f;
        case RK_BRAIN:    AddBrainCoral(mb, rng, p, S * 0.45f, ReefColor(rng, RF_MASSIVE), maxY); return S * 0.35f;
        case RK_FOLIOSE:  AddFoliose(mb, rng, p, S * 0.7f, ReefColor(rng, RF_ACRO), ReefColor(rng, RF_TIP), maxY); return S * 0.5f;
        case RK_LEATHER:  AddLeatherCoral(mb, rng, p, S * 0.8f, ReefColor(rng, RF_SOFT), maxY); return S * 0.5f;
        case RK_FINGER:   AddFingerSoftCoral(mb, rng, p, S * 0.8f, ReefColor(rng, RF_SOFT), maxY); return S * 0.55f;
        case RK_FAN:      AddSeaFan(mb, rng, p, S * 1.3f, ReefColor(rng, RF_FAN), maxY); return S * 1.1f;
        case RK_ANEMONE:  AddReefAnemone(mb, rng, p, S * 0.5f, maxY); return S * 0.2f;
        case RK_CLAM:     AddGiantClam(mb, rng, p, S * 0.4f); return S * 0.15f;
        case RK_SPONGE:   AddReefSponge(mb, rng, p, S * 0.7f, maxY); return S * 0.6f;
        case RK_ALGAE:    AddGreenAlgae(mb, rng, p, S * 0.4f); return S * 0.15f;
        default:          AddMushroomCoral(mb, rng, p, S * 0.3f); return S * 0.05f;
    }
}
static int PickReefKind(Rng& rng, float elev) {     // elev: 0 = low on the sides / sand .. 1 = on top
    struct W { int kind; float w; };
    static const W top[]  = { { RK_TABLE, 26 }, { RK_DIGITATE, 16 }, { RK_BUSH, 14 }, { RK_PORITES, 12 }, { RK_BRAIN, 10 },
                              { RK_POCILLO, 10 }, { RK_FOLIOSE, 6 }, { RK_ALGAE, 6 } };                      // tops catch the most light
    static const W side[] = { { RK_BUSH, 20 }, { RK_POCILLO, 12 }, { RK_FOLIOSE, 12 }, { RK_BRAIN, 10 }, { RK_FAN, 9 },
                              { RK_TABLE, 9 }, { RK_FINGER, 8 }, { RK_SPONGE, 7 }, { RK_CLAM, 6 }, { RK_ALGAE, 7 } };
    static const W foot[] = { { RK_FINGER, 18 }, { RK_LEATHER, 14 }, { RK_ANEMONE, 12 }, { RK_SPONGE, 10 }, { RK_PORITES, 10 },
                              { RK_CLAM, 10 }, { RK_BRAIN, 10 }, { RK_BUSH, 8 }, { RK_ALGAE, 4 }, { RK_MUSHROOM, 4 } };
    const W* t = elev > 0.65f ? top : elev > 0.25f ? side : foot;
    int n = elev > 0.65f ? 8 : 10;
    float sum = 0; for (int i = 0; i < n; i++) sum += t[i].w;
    float r = rng.f() * sum;
    for (int i = 0; i < n; i++) { r -= t[i].w; if (r <= 0.0f) return t[i].kind; }
    return t[n - 1].kind;
}

// A bommie: a rock mound crusted in coralline algae, completely covered in coral
static void AddBommie(MeshBuilder& mb, Rng& rng, const GroundSampler& gs, float cx, float cz, float h0, float S,
                      std::vector<Obstacle>* obs) {
    const float maxY = -0.8f;
    float R = S * rng.r(0.75f, 1.0f);
    float H = fminf(R * rng.r(0.45f, 0.7f), (maxY - h0) * 0.6f);      // a rounded mound (flatter only where it's shallow)
    if (H < 0.2f) H = 0.2f;
    float gy = gs.at(cx, cz) - 0.3f;
    Vector3 c = { cx, gy, cz };
    float seed = rng.r(0, 100);
    auto shape = [&](float e, float th) {          // radius multiplier of the mound in this direction
        return 1.0f + 0.28f * (Fbm2(cosf(th) * 1.8f + seed, sinf(th) * 1.8f + e * 1.5f, 3) - 0.5f) * 2.0f
                    + 0.08f * (Noise2(th * 4.0f + seed, e * 6.0f) - 0.5f);
    };
    auto surf = [&](float e, float th) {
        float k = shape(e, th);
        return vadd(c, { cosf(e) * cosf(th) * R * k, sinf(e) * H * k + 0.0f, cosf(e) * sinf(th) * R * k });
    };
    // the rock: coralline crust (dusky purple and pink) blending into olive turf and dark crevices, colour per corner
    auto rockCol = [&](Vector3 p) {
        float m = Fbm2(p.x * 0.9f + seed, p.z * 0.9f + p.y * 1.1f, 4), f = Noise2(p.x * 3.1f - seed, p.z * 3.1f + p.y * 2.7f);
        Vector3 purple = { 0.38f, 0.30f, 0.40f }, pink = { 0.54f, 0.38f, 0.45f }, turf = { 0.34f, 0.36f, 0.22f }, dark = { 0.22f, 0.20f, 0.22f };
        Vector3 col = Mix3(purple, pink, SmoothStepF(0.35f, 0.6f, m));
        col = Mix3(col, turf, SmoothStepF(0.55f, 0.75f, m) * 0.85f);
        col = Mix3(col, dark, SmoothStepF(0.65f, 0.9f, f) * 0.6f);
        return ToColor(Vector3Scale(col, 0.9f + 0.2f * f));
    };
    int RI = std::max(5, DetCount(11)), SL = std::max(14, DetCount(36));
    for (int k = 0; k < RI; k++)
        for (int s = 0; s < SL; s++) {
            float e0 = (float)k / RI * PI * 0.5f, e1 = (float)(k + 1) / RI * PI * 0.5f, t0 = 2.0f * PI * s / SL, t1 = 2.0f * PI * (s + 1) / SL;
            Vector3 a = surf(e0, t0), b = surf(e0, t1), d = surf(e1, t0), f = surf(e1, t1);
            Vector3 mid = vmul(vadd(vadd(a, b), vadd(d, f)), 0.25f);
            Vector3 out = vsub(mid, c);
            mb.tri(a, d, f, rockCol(a), rockCol(d), rockCol(f), out);
            mb.tri(a, f, b, rockCol(a), rockCol(f), rockCol(b), out);
        }
    // corals all over it, biggest first so the small ones fill the gaps
    struct Placed { Vector3 p; float r; };
    std::vector<Placed> placed;
    int want = std::max(8, DetCount(10.0f + 4.5f * S));
    float topY = gy + H;
    for (int tries = 0; tries < want * 4 && (int)placed.size() < want; tries++) {
        float frac = (float)placed.size() / want;
        float sz = S * Lerp(0.62f, 0.22f, frac) * rng.r(0.75f, 1.2f);
        float e = rng.f() < 0.6f ? rng.r(0.55f, 1.5f) : rng.r(0.0f, 0.7f), th = rng.r(0, 2.0f * PI);
        Vector3 p = surf(e, th);
        bool clash = false;
        for (const Placed& q : placed) if (Vector3Distance(q.p, p) < (q.r + sz * 0.45f) * 0.62f) { clash = true; break; }   // (corals crowd and overlap)
        if (clash) continue;
        int kind = PickReefKind(rng, e / 1.45f);
        if (p.y > maxY - 0.3f) continue;
        float h = AddReefCoral(mb, rng, kind, vmad(p, UP, -0.05f), sz, maxY);
        placed.push_back({ p, sz * 0.5f });
        topY = fmaxf(topY, fminf(p.y + h, maxY));
    }
    // then a carpet of small corals into every gap that's left, so hardly any bare rock shows
    static const int carpetKinds[6] = { RK_DIGITATE, RK_POCILLO, RK_BRAIN, RK_ALGAE, RK_PORITES, RK_BUSH };
    int carpet = DetCount(18.0f + 6.0f * S);
    for (int tries = 0, done = 0; tries < carpet * 3 && done < carpet; tries++) {
        float e = rng.r(0.15f, 1.5f), th = rng.r(0, 2.0f * PI);
        Vector3 p = surf(e, th);
        float sz = S * rng.r(0.09f, 0.17f);
        bool clash = false;
        for (const Placed& q : placed) if (Vector3Distance(q.p, p) < (q.r + sz * 0.45f) * 0.55f) { clash = true; break; }
        if (clash || p.y > maxY - 0.2f) continue;
        AddReefCoral(mb, rng, carpetKinds[rng.i(0, 5)], vmad(p, UP, -0.04f), sz, maxY);
        placed.push_back({ p, sz * 0.5f });
        done++;
    }
    // around the foot: a ring of corals, soft corals and clams on the sand, and coral rubble
    int ring = std::max(4, DetCount(5.0f + 1.5f * S));
    for (int i = 0; i < ring; i++) {
        float th = rng.r(0, 6.28f), rr = R * rng.r(1.0f, 1.6f);
        float x = cx + cosf(th) * rr, z = cz + sinf(th) * rr;
        Vector3 p = { x, gs.at(x, z) - 0.05f, z };
        float sz = S * rng.r(0.15f, 0.35f);
        AddReefCoral(mb, rng, PickReefKind(rng, 0.0f), p, sz, maxY);
    }
    int rubble = DetCount(14.0f + 4.0f * S);
    for (int i = 0; i < rubble; i++) {
        float th = rng.r(0, 6.28f), rr = R * rng.r(0.9f, 2.0f);
        float x = cx + cosf(th) * rr, z = cz + sinf(th) * rr;
        float s = rng.r(0.05f, 0.2f);
        Color rc = ToColor(Mix3({ 0.88f, 0.85f, 0.78f }, { 0.62f, 0.58f, 0.55f }, rng.f()));
        AddBlob(mb, rng, { x, gs.at(x, z) - 0.02f, z }, { s, s * 0.5f, s * rng.r(0.5f, 1.5f) }, 1, 4, rc, 0.3f, 0.1f);
    }
    if (obs) obs->push_back({ cx, cz, R * 1.15f, topY });
}

static void FillSeabedChunk(MeshBuilder& mb, int loc, const GroundSampler& gs, int cx, int cz, bool far, float minSize, std::vector<Obstacle>* obs) {
    float x0 = cx * CHUNK, z0 = cz * CHUNK;
    if (loc == 1) {   // Monterey: kelp forests on the shelf (4-35 m) and scattered giants in the canyon, all capped at 25 m below the surface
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
                if (-h <= 35.0f) { if (roll >= 0.75f * m) continue; maxH = 1e9f; }   // shelf: up toward the surface (see below)
                else             { if (roll >= 0.12f * m) continue; maxH = tall; }   // deep: 100-500 m giants
                // How tall it actually gets: whole stands grow taller or shorter together (slow noise across the
                // forest), and each plant varies on top of that (young ones, old ones), so only a few reach the
                // 25 m-below-the-surface ceiling and the tops make a ragged, uneven canopy instead of a flat line.
                {
                    // Height scales with the water depth, so toward the shore (shallower) the forest gets
                    // shorter and its tops follow the slope of the seabed instead of a flat line.
                    Rng hr(seed ^ 0x6B1Du);
                    float depth = -h;
                    float stand = Fbm2(x * 0.012f + 31.0f, z * 0.012f - 17.0f, 3);
                    float f = 0.25f + 0.75f * stand + hr.r(-0.2f, 0.2f);          // fraction of the water column
                    f = Clamp(f, 0.25f, 0.88f) * (hr.f() < 0.2f ? hr.r(0.35f, 0.7f) : 1.0f);   // and some youngsters
                    maxH = fminf(maxH, depth * f);
                }
                Rng ir(seed);
                AddKelp(mb, ir, { x, h - 0.05f, z }, maxH, !far ? 0 : minSize > 0.0f ? 2 : 1);   // (capped at 25 m down inside)
            }
    }
    if (loc == 1) {   // deep-sea gardens on the canyon floor
        AddDeepGarden(mb, loc, gs, cx, cz, far, minSize, obs);
        return;
    }
    if (loc == 2) {   // the Fram Strait floor, as filmed at HAUSGARTEN
        AddHausgarten(mb, gs, cx, cz, far, minSize, obs);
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
            else     AddBommie(mb, ir, gs, x, z, h, S, obs);
        }
    Rng sr(HashCell(cx, cz) ^ 0x6F66u);
    for (int k = 0; k < 14; k++) {   // single corals scattered over the sand
        float x = x0 + sr.f() * CHUNK, z = z0 + sr.f() * CHUNK;
        float roll = sr.f(), t = sr.f(), sz = sr.f();
        uint32_t seed = sr.next();
        float h = gs.at(x, z) - 0.1f;
        if (h > -2.0f || roll > 0.15f + 0.5f * ReefCoralDensity(x, z)) continue;
        Rng ir(seed);
        float room = -0.8f - h;
        float S = fminf(Lerp(0.6f, 1.6f, sz) * 1.6f, room);
        if (S < 0.3f) continue;
        static const int sandKinds[8] = { RK_PORITES, RK_BRAIN, RK_POCILLO, RK_BUSH, RK_FINGER, RK_ANEMONE, RK_CLAM, RK_MUSHROOM };
        int kind = sandKinds[(int)(t * 8.0f) % 8];
        if (far) {
            Color c = ToColor(ReefColor(ir, kind == RK_POCILLO ? RF_POCILLO : kind == RK_BUSH ? RF_ACRO : kind == RK_FINGER ? RF_SOFT : RF_MASSIVE));
            if (S * 0.8f >= minSize) FarLump(mb, { x, h, z }, 0.4f * S, 0.45f * S, c);
        } else {
            float hh = AddReefCoral(mb, ir, kind, { x, h, z }, S, -0.8f);
            if (obs && hh > 0.3f) obs->push_back({ x, z, S * 0.4f, h + hh });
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
        Rng ir(seed);
        Vector3 base = { x, h - 0.05f, z };
        float height = fminf(hh, SEAWEED_TOP - base.y);     // its own height, but never above 25 m below the surface
        if (height < 1.5f) continue;
        if (far) FarSargassum(mb, ir, base, height);
        else     AddSargassum(mb, ir, base, height);
    }
}
// Detail level each reef chunk was built at (0 = full, 1 = lighter), kept here so OceanHeader.h didn't need to change
static long long CellKey(int x, int z);
static std::unordered_map<long long, int> g_chunkLevel;
static int ChunkLevel(const CoralChunk& c) { auto it = g_chunkLevel.find(CellKey(c.cx, c.cz)); return it == g_chunkLevel.end() ? 0 : it->second; }
static CoralChunk BuildSeabedChunk(int loc, const GroundSampler& gs, int cx, int cz, int level = 0) {
    CoralChunk ch = {};
    ch.cx = cx; ch.cz = cz;
    g_chunkLevel[CellKey(cx, cz)] = level;
    MeshBuilder mb;
    g_coralDetScale = level == 0 ? 1.0f : 0.45f;     // (the same corals in the same places either way, just fewer tips and tentacles)
    FillSeabedChunk(mb, loc, gs, cx, cz, false, 0.0f, &ch.obs);
    g_coralDetScale = 1.0f;
    if (!mb.empty()) ch.mesh = mb.build();
    return ch;
}
static bool HasChunk(const World& w, int cx, int cz) {
    for (const CoralChunk& c : w.chunks) if (c.cx == cx && c.cz == cz) return true;
    return false;
}
// Builds the nearest missing chunks (up to maxBuild per call) and drops far ones
static void UpdateCoralChunks(World& w, int maxBuild) {
    // reef: coral + seaweed; Monterey: kelp on the shelf + deep-sea gardens; Fram Strait: HAUSGARTEN seafloor life
    int ccx = (int)floorf(w.pos.x / CHUNK), ccz = (int)floorf(w.pos.z / CHUNK);
    for (size_t i = 0; i < w.chunks.size();) {
        CoralChunk& c = w.chunks[i];
        if (abs(c.cx - ccx) > ChunkRange(w.loc) + 1 || abs(c.cz - ccz) > ChunkRange(w.loc) + 1) {
            if (c.mesh.vertexCount > 0) UnloadMesh(c.mesh);
            w.chunks[i] = w.chunks.back();
            w.chunks.pop_back();
        } else i++;
    }
    if (w.loc == 0) {   // reef coral: full detail in the 3 x 3 squares around you, lighter beyond (with some slack)
        int rebuilt = 0;
        for (CoralChunk& c : w.chunks) {
            int cheb = std::max(abs(c.cx - ccx), abs(c.cz - ccz));
            int have = ChunkLevel(c), want = cheb <= 1 ? 0 : cheb >= 3 ? 1 : have;
            if (want != have && rebuilt < maxBuild) {
                if (c.mesh.vertexCount > 0) UnloadMesh(c.mesh);
                c = BuildSeabedChunk(w.loc, w.ground, c.cx, c.cz, want);
                rebuilt++;
            }
        }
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
        int lvl = (w.loc == 0 && std::max(abs(bx - ccx), abs(bz - ccz)) > 1) ? 1 : 0;
        w.chunks.push_back(BuildSeabedChunk(w.loc, w.ground, bx, bz, lvl));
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
static int FarLevel(float d) { float k = Gfx().farLodScale; return d < FAR_LEVEL_DIST[0] * k ? 0 : d < FAR_LEVEL_DIST[1] * k ? 1 : 2; }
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
        if (d > ViewDist() + 250.0f) {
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
    int R = (int)ceilf(ViewDist() / TILE) + 1;
    for (int built = 0; built < maxBuild; built++) {
        int bx = 0, bz = 0; float best = 1e9f;
        for (int dz = -R; dz <= R; dz++)
            for (int dx = -R; dx <= R; dx++) {
                float d = TileDist(w, ptx + dx, ptz + dz);
                if (d > ViewDist() || d >= best || w.tileKeys.count(CellKey(ptx + dx, ptz + dz))) continue;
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
        MeshBuilder mb;
        bool close = (k == 0);
        float cell = close ? 3.5f : I.cay ? 6.0f : fmaxf(12.0f, I.r / 40.0f);
        float ext = I.r * 1.25f;
        for (float gz = -ext; gz <= ext; gz += cell)
            for (float gx = -ext; gx <= ext; gx += cell) {
                float x = I.x + gx + rng.r(-0.45f, 0.45f) * cell, z = I.z + gz + rng.r(-0.45f, 0.45f) * cell;
                float r = rng.f(), r2 = rng.f();
                float h = ReefHeight(x, z);
                if (h < 0.7f) continue;
                float gxh = (ReefHeight(x + 1.0f, z) - ReefHeight(x - 1.0f, z)) * 0.5f;
                float gzh = (ReefHeight(x, z + 1.0f) - ReefHeight(x, z - 1.0f)) * 0.5f;
                float slope = sqrtf(gxh * gxh + gzh * gzh);
                Vector3 downhill = slope > 1e-4f ? Vector3{ -gxh / slope, 0, -gzh / slope } : Vector3{ 1, 0, 0 };
                float gy = w.ground.at(x, z);                 // the ground as drawn (can differ from the exact shape)
                if (gy < 0.4f) continue;
                Vector3 p = { x, gy - 0.25f, z };
                float forest = Fbm2(x * 0.01f + k * 7.0f, z * 0.01f, 3);
                if (h < 3.2f) {                                                    // beach
                    if (r < (I.cay ? 0.22f : 0.10f)) AddPalm(mb, rng, p, downhill, rng.r(6.0f, 11.0f));
                    else if (close && r < 0.27f) AddFern(mb, rng, p, rng.r(0.6f, 1.2f));
                    else if (close && r < 0.30f) AddBlob(mb, rng, { x, gy, z }, { 0.5f, 0.3f, 0.4f }, 2, 5, ToColor({ 0.55f, 0.52f, 0.5f }), 0.25f, 0.2f);
                } else if (slope < 1.1f) {
                    if (I.cay || h < 10.0f) {                                      // low island / coastal strip
                        if (r < 0.30f)      AddPalm(mb, rng, p, downhill, rng.r(7.0f, 12.0f));
                        else if (r < 0.50f) AddBush(mb, rng, p, rng.r(0.8f, 1.8f), r2 < 0.35f);
                        else if (r < 0.62f && close) AddFern(mb, rng, p, rng.r(0.8f, 1.4f));
                        else if (r < 0.85f) AddJungleTree(mb, rng, p, rng.r(3.0f, 5.0f), true);
                    } else {                                                       // forested hills
                        if (h > 60.0f && r < 0.25f) AddHoopPine(mb, rng, p, rng.r(14.0f, 24.0f));
                        else if (r < 0.35f + 0.6f * SmoothStepF(0.35f, 0.55f, forest))
                            AddJungleTree(mb, rng, p, fmaxf(cell * 0.55f, 5.0f) * rng.r(0.8f, 1.2f), cell < 12.0f);
                        else if (r < 0.95f) AddBush(mb, rng, p, rng.r(1.5f, 3.0f), false);
                    }
                } else if (r < 0.3f) {
                    AddBush(mb, rng, p, rng.r(1.0f, 2.2f), false);                // cliffs: a few shrubs
                }
            }
        if (!mb.empty()) w.vegetation.push_back(mb.build());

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
static float LifeRange(float len) { return Clamp(140.0f + 150.0f * len, 140.0f, ViewDist()); }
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
        int schools = S.lenMax < 3.0f ? S.schools * Gfx().fishScale : S.schools;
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
    if (w.loc == 1) {                // crabs on the deep bottom: Tanner/box crabs in Monterey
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

// =====================================================================
//  MONSTERS: the (made-up) beasts at the bottom of Monterey Canyon and the Fram Strait
//  Built from blocks, each face split into little squares of slightly different shades (a pixel-art look).
//  Long boxy jaws lined with teeth, a glowing lure on a stalk over the mouth, ragged fins at the tail.
// =====================================================================
static const BlockPalette PAL_HIDE  = { { { 14, 18, 28, 255 }, { 24, 31, 44, 255 }, { 36, 45, 60, 255 }, { 54, 66, 84, 255 } } };
static const BlockPalette PAL_BELLY = { { { 22, 26, 36, 255 }, { 34, 40, 54, 255 }, { 46, 54, 70, 255 }, { 62, 72, 90, 255 } } };
static const BlockPalette PAL_GUMS  = { { { 70, 10, 16, 255 }, { 96, 16, 24, 255 }, { 120, 26, 34, 255 }, { 50, 6, 12, 255 } } };
static const BlockPalette PAL_THROAT= { { { 8, 2, 4, 255 }, { 16, 4, 6, 255 }, { 24, 6, 10, 255 }, { 4, 1, 2, 255 } } };
static const BlockPalette PAL_TEETH = { { { 236, 236, 242, 255 }, { 214, 216, 226, 255 }, { 245, 245, 250, 255 }, { 196, 198, 210, 255 } } };
static const BlockPalette PAL_EYE   = { { { 255, 60, 40, 255 }, { 230, 40, 30, 255 }, { 255, 110, 80, 255 }, { 200, 30, 25, 255 } } };
static const BlockPalette PAL_STALK = { { { 110, 20, 28, 255 }, { 135, 30, 38, 255 }, { 90, 14, 22, 255 }, { 150, 40, 48, 255 } } };
static const BlockPalette PAL_BULB  = { { { 255, 150, 140, 255 }, { 255, 120, 110, 255 }, { 255, 190, 180, 255 }, { 255, 100, 90, 255 } } };
static const BlockPalette PAL_FIN   = { { { 8, 10, 16, 255 }, { 16, 20, 30, 255 }, { 26, 32, 44, 255 }, { 12, 14, 22, 255 } } };

// A box from mn to mx (in the part's own space, then moved by m). faces: -X +X -Y +Y -Z +Z, each with its own palette.
static void AddBlock(MeshBuilder& mb, Matrix m, Vector3 mn, Vector3 mx, const BlockPalette* faces[6], uint32_t seed, float cell = 0.34f) {
    Rng rng(seed);
    for (int f = 0; f < 6; f++) {
        int ax = f / 2; bool pos = f % 2;
        int ua = (ax + 1) % 3, va = (ax + 2) % 3;                      // the face's two in-plane axes
        float lo[3] = { mn.x, mn.y, mn.z }, hi[3] = { mx.x, mx.y, mx.z };
        int nu = std::max(1, (int)roundf((hi[ua] - lo[ua]) / cell)), nv = std::max(1, (int)roundf((hi[va] - lo[va]) / cell));
        float nrm[3] = { 0, 0, 0 }; nrm[ax] = pos ? 1.0f : -1.0f;
        Vector3 outW = Vector3Subtract(Vector3Transform({ nrm[0], nrm[1], nrm[2] }, m), Vector3Transform({ 0, 0, 0 }, m));
        for (int i = 0; i < nu; i++)
            for (int j = 0; j < nv; j++) {
                float q[4][3];
                for (int k = 0; k < 4; k++) {
                    q[k][ax] = pos ? hi[ax] : lo[ax];
                    q[k][ua] = lo[ua] + (hi[ua] - lo[ua]) * (i + (k == 1 || k == 2)) / nu;
                    q[k][va] = lo[va] + (hi[va] - lo[va]) * (j + (k >= 2)) / nv;
                }
                Vector3 v[4];
                for (int k = 0; k < 4; k++) v[k] = Vector3Transform({ q[k][0], q[k][1], q[k][2] }, m);
                float r = rng.f();
                Color c = faces[f]->c[r < 0.42f ? 0 : r < 0.78f ? 1 : r < 0.94f ? 2 : 3];
                mb.tri(v[0], v[1], v[2], c, outW); mb.tri(v[0], v[2], v[3], c, outW);
            }
    }
}
static void AddBlock(MeshBuilder& mb, Matrix m, Vector3 mn, Vector3 mx, const BlockPalette& pal, uint32_t seed, float cell = 0.34f) {
    const BlockPalette* f[6] = { &pal, &pal, &pal, &pal, &pal, &pal };
    AddBlock(mb, m, mn, mx, f, seed, cell);
}
// A square beam from a to b (for the lure's stalk and the ragged fins)
static void AddBeam(MeshBuilder& mb, Vector3 a, Vector3 b, float thick, const BlockPalette& pal, uint32_t seed) {
    Vector3 d = Vector3Subtract(b, a); float len = Vector3Length(d);
    Vector3 F = Vector3Scale(d, 1.0f / len);
    Vector3 helper = fabsf(F.y) > 0.9f ? Vector3{ 1, 0, 0 } : Vector3{ 0, 1, 0 };
    Vector3 R = Vector3Normalize(Vector3CrossProduct(helper, F)), U = Vector3CrossProduct(F, R);
    Matrix m = { R.x, U.x, F.x, a.x,  R.y, U.y, F.y, a.y,  R.z, U.z, F.z, a.z,  0, 0, 0, 1 };
    AddBlock(mb, m, { -thick * 0.5f, -thick * 0.5f, 0 }, { thick * 0.5f, thick * 0.5f, len }, pal, seed, 0.3f);
}
// Local space: +Z = forward (the snout), +Y = up, origin = the jaw hinge. About 15 m long.
static void BuildMonster(Mesh& body, Mesh& upper, Mesh& lower, Mesh& tail) {
    Matrix I = MatrixIdentity();
    {   // ---- body: torso, throat, pectoral fins, spines along the back ----
        MeshBuilder mb;
        const BlockPalette* torso[6] = { &PAL_HIDE, &PAL_HIDE, &PAL_BELLY, &PAL_HIDE, &PAL_HIDE, &PAL_THROAT };
        AddBlock(mb, I, { -1.3f, -1.4f, -6.5f }, { 1.3f, 1.3f, 0.2f }, torso, 11);
        AddBlock(mb, I, { -1.0f, -1.1f, -11.0f }, { 1.0f, 1.0f, -6.5f }, PAL_HIDE, 12);
        for (int sgn = -1; sgn <= 1; sgn += 2) {     // pectoral fins, angled down and back
            Matrix fm = MatrixMultiply(MatrixMultiply(MatrixRotateZ(sgn * -0.45f), MatrixRotateY(sgn * 0.35f)), MatrixTranslate(sgn * 1.3f, -0.8f, -3.0f));
            AddBlock(mb, fm, { sgn > 0 ? 0.0f : -2.6f, -0.08f, -1.4f }, { sgn > 0 ? 2.6f : 0.0f, 0.08f, 0.6f }, PAL_FIN, 20 + sgn);
        }
        for (int i = 0; i < 7; i++) {                // spines along the back
            float z = -1.5f - i * 1.3f, h = 0.5f + 0.35f * (i % 2) + (i < 3 ? 0.3f : 0.0f);
            float top = z > -6.5f ? 1.3f : 1.0f;
            AddBlock(mb, MatrixMultiply(MatrixRotateX(-0.5f), MatrixTranslate(0, top, z)), { -0.12f, 0, -0.15f }, { 0.12f, h, 0.15f }, PAL_FIN, 30 + i, 0.2f);
        }
        body = mb.build();
    }
    {   // ---- upper jaw: the skull and snout, teeth hanging down, eyes, the lure on its stalk ----
        MeshBuilder mb;
        const BlockPalette* skull[6] = { &PAL_HIDE, &PAL_HIDE, &PAL_GUMS, &PAL_HIDE, &PAL_HIDE, &PAL_HIDE };
        AddBlock(mb, I, { -1.35f, 0.0f, -0.4f }, { 1.35f, 1.45f, 3.2f }, skull, 41);
        AddBlock(mb, I, { -1.2f, 0.0f, 3.2f }, { 1.2f, 1.05f, 6.0f }, skull, 42);           // snout
        AddBlock(mb, I, { -0.9f, 1.45f, -0.2f }, { 0.9f, 1.8f, 2.4f }, PAL_HIDE, 43);       // brow ridge
        Rng rng(77);
        for (int sgn = -1; sgn <= 1; sgn += 2)                                              // fangs down both sides
            for (float z = 0.5f; z < 5.8f; z += 0.62f) {
                float x = sgn * (z > 3.2f ? 1.0f : 1.12f), len = rng.r(0.45f, 1.0f) * (z > 4.5f ? 1.25f : 1.0f), wdt = rng.r(0.13f, 0.2f);
                AddBlock(mb, I, { x - wdt, -len, z - wdt }, { x + wdt, 0.0f, z + wdt }, PAL_TEETH, 50 + (int)(z * 10) + sgn, 0.25f);
            }
        for (float x = -0.8f; x <= 0.81f; x += 0.4f) {                                       // front teeth
            float len = rng.r(0.6f, 1.15f);
            AddBlock(mb, I, { x - 0.14f, -len, 5.55f }, { x + 0.14f, 0.0f, 5.85f }, PAL_TEETH, 90 + (int)(x * 10), 0.25f);
        }
        for (int sgn = -1; sgn <= 1; sgn += 2)                                              // eyes
            AddBlock(mb, I, { sgn > 0 ? 1.3f : -1.42f, 0.55f, 0.5f }, { sgn > 0 ? 1.42f : -1.3f, 0.95f, 1.15f }, PAL_EYE, 100 + sgn, 0.2f);
        Vector3 stalk[5] = { { 0, 1.75f, 1.2f }, { 0, 3.4f, 1.9f }, { 0, 4.3f, 3.6f }, { 0, 4.2f, 5.4f }, { 0, 3.3f, 6.4f } };
        for (int i = 0; i < 4; i++) AddBeam(mb, stalk[i], stalk[i + 1], 0.2f, PAL_STALK, 110 + i);
        AddBlock(mb, I, { -0.32f, 2.75f, 6.1f }, { 0.32f, 3.35f, 6.7f }, PAL_BULB, 120, 0.2f);   // the lure (it glows)
        upper = mb.build();
    }
    {   // ---- lower jaw: teeth pointing up ----
        MeshBuilder mb;
        const BlockPalette* jaw[6] = { &PAL_HIDE, &PAL_HIDE, &PAL_BELLY, &PAL_GUMS, &PAL_HIDE, &PAL_HIDE };
        AddBlock(mb, I, { -1.25f, -1.2f, -0.4f }, { 1.25f, 0.0f, 6.3f }, jaw, 61);
        Rng rng(78);
        for (int sgn = -1; sgn <= 1; sgn += 2)
            for (float z = 0.8f; z < 6.0f; z += 0.7f) {
                float x = sgn * 1.0f, len = rng.r(0.4f, 0.95f), wdt = rng.r(0.13f, 0.19f);
                AddBlock(mb, I, { x - wdt, 0.0f, z - wdt }, { x + wdt, len, z + wdt }, PAL_TEETH, 130 + (int)(z * 10) + sgn, 0.25f);
            }
        for (float x = -0.75f; x <= 0.76f; x += 0.5f)
            AddBlock(mb, I, { x - 0.14f, 0.0f, 5.9f }, { x + 0.14f, rng.r(0.5f, 0.9f), 6.2f }, PAL_TEETH, 170 + (int)(x * 10), 0.25f);
        lower = mb.build();
    }
    {   // ---- tail (its own part so it can sway; pivot where it meets the body at z = -11) ----
        MeshBuilder mb;
        AddBlock(mb, I, { -0.65f, -0.75f, -3.5f }, { 0.65f, 0.65f, 0.0f }, PAL_HIDE, 180);
        Rng rng(79);
        for (int k = 0; k < 7; k++) {                // ragged, kinked fin strands fanning out from the end
            float ang = -1.1f + k * (2.2f / 6.0f);
            Vector3 a = { 0.5f * sinf(ang), 0.5f * cosf(ang) * 0.8f - 0.05f, -3.3f };
            Vector3 dir = Vector3Normalize({ sinf(ang) * 0.8f, cosf(ang) * 0.6f, -1.0f });
            for (int sgm = 0; sgm < 3; sgm++) {
                float L = rng.r(0.8f, 1.4f);
                Vector3 b = Vector3Add(a, Vector3Scale(dir, L));
                AddBeam(mb, a, b, 0.2f - sgm * 0.04f, PAL_FIN, 190 + k * 5 + sgm);
                a = b;
                dir = Vector3Normalize(Vector3Add(dir, { rng.r(-0.5f, 0.5f), rng.r(-0.5f, 0.5f), rng.r(-0.2f, 0.2f) }));
            }
        }
        tail = mb.build();
    }
}

// =====================================================================
//  POLLUTION: as the years go by (1950 -> 2100) plastic piles up on the water and in it, fish die,
//  coral bleaches and greys (in the shaders), the water turns murky and the sky smoggy.
// =====================================================================
static float WrapAxis(float p, float c, float half);
static float Pollution(float year) { return powf(Clamp((year - 1950.0f) / 150.0f, 0.0f, 1.0f), 1.15f); }

// ---------------- Climate change in the Fram Strait, by year ----------------
// Sea ice: Arctic sea-ice extent in October has fallen ~9.8% per decade since satellites began in 1979 (relative to
// the 1981-2010 average; NSIDC). Before 1979 there's no satellite record, so it stays at the 1979 level; after 2025 the
// same trend just carries on (a straight line, not a climate model). 1.0 = the 1981-2010 average.
static float SeaIceFraction(float year) {
    float y = fmaxf(year, 1979.0f);
    return Clamp(1.0f - 0.098f * (y - 1995.5f) / 10.0f, 0.0f, 1.2f);
}
// Icebergs melt faster in warmer water: they shrink with the upper-ocean warming (~0.3 °C per decade since 1982, the
// trend used for the water temperature). 1.0 = their size in 1982 and before; ~0.3 by 2100.
static float BergMeltScale(float year) {
    float warming = 0.03f * (fmaxf(year, 1982.0f) - 1982.0f);
    return Clamp(1.0f - 0.2f * warming, 0.25f, 1.0f);
}
// King penguins: under business-as-usual warming, ~70% are expected to relocate or disappear before 2100
// (Cristofari et al. 2018, Nature Climate Change). Fraction still alive here: all of them until 2000, 30% by 2100.
static float PenguinsAlive(float year) { return Lerp(1.0f, 0.3f, Clamp((year - 2000.0f) / 100.0f, 0.0f, 1.0f)); }
// Orcas: as the sea ice that used to keep them out disappears, killer whales are moving into the Arctic (e.g. Kimber
// et al. 2025). More of them the less ice there is: 3 in the 1970s, ~7 today, up to 14 by 2100.
static int OrcaCount(float year) {
    float lost = Clamp((SeaIceFraction(1979.0f) - SeaIceFraction(year)) / SeaIceFraction(1979.0f), 0.0f, 1.0f);
    return (int)roundf(Lerp(3.0f, 14.0f, lost));
}
// How big an iceberg is this year (0 = it has melted away completely)
static float BergScaleOf(float year, const BergShape& b) {
    float s = BergMeltScale(year);
    return b.radiusAt(0.0f, 0.0f) * s < 12.0f ? 0.0f : s;
}
// Is this ice floe still there this year (fewer as the sea ice declines), and how big
static float FloeScaleOf(float year, int i, float scale) {
    float ice = Clamp(SeaIceFraction(year) / SeaIceFraction(1979.0f), 0.0f, 1.0f);
    if (Hash2i(i, 4711) > ice) return 0.0f;
    return scale * (0.6f + 0.4f * ice);
}
// 0 = alive, 1 = dead, 2 = gone (moved away / never found)
static int PenguinFate(float year, float seed) {
    float P = PenguinsAlive(year), r = Hash2i((int)(seed * 1000.0f), 977);
    return r < P ? 0 : r < P + 0.4f * (1.0f - P) ? 1 : 2;
}

static const float TRASH_SCALE[TRASH_KINDS] = { 2.6f, 2.6f, 2.2f, 2.2f, 3.2f, 1.6f, 1.4f, 1.7f, 2.6f, 1.2f, 2.0f, 1.4f };

static void TrashBox(MeshBuilder& mb, Vector3 mn, Vector3 mx, Color c, Matrix m = MatrixIdentity()) {
    BlockPalette pal = { { c, c, c, c } };
    AddBlock(mb, m, mn, mx, pal, 1, 10.0f);
}
// cylinder along Y from y0 to y1 (radius r0 at the bottom, r1 at the top), closed at both ends
static void TrashCyl(MeshBuilder& mb, float y0, float y1, float r0, float r1, Color side, Color cap, int seg = 10, Matrix m = MatrixIdentity()) {
    Vector3 c0 = Vector3Transform({ 0, y0, 0 }, m), c1 = Vector3Transform({ 0, y1, 0 }, m), mid = Vector3Lerp(c0, c1, 0.5f);
    for (int i = 0; i < seg; i++) {
        float a = 2 * PI * i / seg, b = 2 * PI * (i + 1) / seg;
        Vector3 p0 = Vector3Transform({ cosf(a) * r0, y0, sinf(a) * r0 }, m), p1 = Vector3Transform({ cosf(b) * r0, y0, sinf(b) * r0 }, m);
        Vector3 q0 = Vector3Transform({ cosf(a) * r1, y1, sinf(a) * r1 }, m), q1 = Vector3Transform({ cosf(b) * r1, y1, sinf(b) * r1 }, m);
        mb.triIn(p0, p1, q1, side, mid); mb.triIn(p0, q1, q0, side, mid);
        mb.triIn(c0, p1, p0, cap, mid);  mb.triIn(c1, q0, q1, cap, mid);
    }
}
// lumpy squashed ball (bags, buoys, foam chunks)
static void TrashBlob(MeshBuilder& mb, Vector3 c, Vector3 r, Color col, float lumpy, uint32_t seed, int segU = 10, int segV = 6) {
    Rng rng(seed);
    std::vector<float> bump((segU + 1) * (segV + 1));
    for (float& b : bump) b = 1.0f + lumpy * (rng.f() - 0.5f) * 2.0f;
    for (int v = 0; v <= segV; v++) bump[v * (segU + 1) + segU] = bump[v * (segU + 1)];
    auto P = [&](int u, int v) {
        float th = 2 * PI * u / segU, ph = PI * v / segV - PI / 2, k = bump[v * (segU + 1) + u];
        return Vector3{ c.x + cosf(ph) * cosf(th) * r.x * k, c.y + sinf(ph) * r.y * k, c.z + cosf(ph) * sinf(th) * r.z * k };
    };
    for (int v = 0; v < segV; v++)
        for (int u = 0; u < segU; u++) {
            Color cc = rng.f() < 0.3f ? ToColor(Vector3Scale({ col.r / 255.0f, col.g / 255.0f, col.b / 255.0f }, 0.88f)) : col;
            mb.triIn(P(u, v), P(u + 1, v), P(u + 1, v + 1), cc, c); mb.triIn(P(u, v), P(u + 1, v + 1), P(u, v + 1), cc, c);
        }
}
// Each piece is built lying the way it floats: y = 0 is the waterline
static void BuildTrashMeshes(std::vector<Mesh>& out) {
    out.resize(TRASH_KINDS);
    Matrix lying = MatrixMultiply(MatrixRotateZ(PI / 2), MatrixTranslate(0, 0.02f, 0));   // bottles and cans float on their side
    for (int k = 0; k < TRASH_KINDS; k++) {
        MeshBuilder mb;
        switch (k) {
        case TR_BOTTLE_CLEAR: case TR_BOTTLE_GREEN: {
            Color body = k == TR_BOTTLE_CLEAR ? Color{ 190, 225, 235, 255 } : Color{ 70, 150, 90, 255 };
            TrashCyl(mb, -0.15f, 0.08f, 0.085f, 0.085f, body, body, 10, lying);
            TrashCyl(mb, 0.08f, 0.14f, 0.085f, 0.035f, body, body, 10, lying);
            TrashCyl(mb, 0.14f, 0.175f, 0.04f, 0.04f, k == TR_BOTTLE_CLEAR ? Color{ 30, 90, 200, 255 } : Color{ 240, 240, 240, 255 }, WHITE, 8, lying);
            TrashCyl(mb, -0.05f, 0.03f, 0.088f, 0.088f, k == TR_BOTTLE_CLEAR ? Color{ 220, 40, 40, 255 } : Color{ 245, 210, 60, 255 }, body, 10, lying);   // label
        } break;
        case TR_BAG_WHITE: TrashBlob(mb, { 0, 0.0f, 0 }, { 0.36f, 0.07f, 0.28f }, { 235, 235, 230, 255 }, 0.45f, 11, 12, 6);
                           TrashBlob(mb, { 0.28f, 0.02f, 0.05f }, { 0.12f, 0.05f, 0.05f }, { 225, 225, 220, 255 }, 0.3f, 12, 6, 4); break;
        case TR_BAG_BLUE:  TrashBlob(mb, { 0, 0.0f, 0 }, { 0.34f, 0.07f, 0.30f }, { 120, 170, 225, 255 }, 0.5f, 13, 12, 6); break;
        case TR_CAN: TrashCyl(mb, -0.06f, 0.06f, 0.033f, 0.033f, { 210, 30, 35, 255 }, { 200, 200, 205, 255 }, 10, lying); break;
        case TR_FOAM: {
            Rng r(5);
            TrashBox(mb, { -0.32f, -0.1f, -0.22f }, { 0.32f, 0.12f, 0.22f }, { 240, 240, 236, 255 });
            for (int i = 0; i < 3; i++) TrashBlob(mb, { r.r(-0.5f, 0.5f), 0.0f, r.r(-0.4f, 0.4f) }, { 0.12f, 0.07f, 0.1f }, { 236, 236, 230, 255 }, 0.5f, 20 + i, 6, 4);
        } break;
        case TR_TYRE: {
            const int A = 16, B = 6; float R = 0.32f, r = 0.11f;
            auto T = [&](int i, int j) { float a = 2 * PI * i / A, b = 2 * PI * j / B; return Vector3{ (R + r * cosf(b)) * cosf(a), r * sinf(b), (R + r * cosf(b)) * sinf(a) }; };
            for (int i = 0; i < A; i++) for (int j = 0; j < B; j++) {
                float a = 2 * PI * (i + 0.5f) / A;
                Vector3 ring = { R * cosf(a), 0, R * sinf(a) };
                Color c = (j % 2) ? Color{ 22, 22, 24, 255 } : Color{ 34, 34, 36, 255 };
                mb.triIn(T(i, j), T(i + 1, j), T(i + 1, j + 1), c, ring); mb.triIn(T(i, j), T(i + 1, j + 1), T(i, j + 1), c, ring);
            }
        } break;
        case TR_JERRYCAN:
            TrashBox(mb, { -0.2f, -0.12f, -0.14f }, { 0.2f, 0.14f, 0.14f }, { 235, 190, 30, 255 });
            TrashCyl(mb, 0.14f, 0.22f, 0.04f, 0.04f, { 30, 30, 30, 255 }, { 30, 30, 30, 255 }, 8, MatrixTranslate(0.12f, 0, 0));
            TrashBox(mb, { -0.12f, 0.14f, -0.03f }, { 0.02f, 0.2f, 0.03f }, { 220, 175, 25, 255 }); break;
        case TR_FLIPFLOP:
            TrashBlob(mb, { 0, 0.0f, 0 }, { 0.13f, 0.02f, 0.05f }, { 240, 90, 140, 255 }, 0.05f, 31, 10, 3);
            TrashBox(mb, { -0.02f, 0.015f, -0.035f }, { 0.04f, 0.035f, 0.035f }, { 40, 40, 40, 255 }); break;
        case TR_NET: {                                   // a tangle of old fishing net with orange floats
            Rng r(41);
            for (int i = 0; i < 26; i++) {
                Vector3 a = { r.r(-0.8f, 0.8f), r.r(-0.25f, 0.1f), r.r(-0.6f, 0.6f) };
                Vector3 b = Vector3Add(a, { r.r(-0.6f, 0.6f), r.r(-0.15f, 0.15f), r.r(-0.6f, 0.6f) });
                BlockPalette pal = { { { 60, 90, 70, 255 }, { 70, 100, 60, 255 }, { 90, 95, 60, 255 }, { 50, 75, 60, 255 } } };
                AddBeam(mb, a, b, 0.035f, pal, 50 + i);
            }
            for (int i = 0; i < 3; i++) TrashBlob(mb, { r.r(-0.7f, 0.7f), 0.0f, r.r(-0.5f, 0.5f) }, { 0.09f, 0.09f, 0.09f }, { 245, 120, 30, 255 }, 0.05f, 60 + i, 8, 5);
        } break;
        case TR_BUOY: TrashBlob(mb, { 0, 0.02f, 0 }, { 0.16f, 0.15f, 0.16f }, { 245, 110, 25, 255 }, 0.04f, 71, 10, 6);
                      TrashCyl(mb, 0.14f, 0.22f, 0.025f, 0.025f, { 200, 200, 200, 255 }, { 200, 200, 200, 255 }, 6); break;
        case TR_CRATE: {
            Color c = { 40, 110, 200, 255 };
            TrashBox(mb, { -0.3f, -0.15f, -0.2f }, { 0.3f, -0.11f, 0.2f }, c);
            for (int sgn = -1; sgn <= 1; sgn += 2) {
                TrashBox(mb, { -0.3f, -0.15f, sgn * 0.2f - 0.02f }, { 0.3f, 0.12f, sgn * 0.2f + 0.02f }, c);
                TrashBox(mb, { sgn * 0.3f - 0.02f, -0.15f, -0.2f }, { sgn * 0.3f + 0.02f, 0.12f, 0.2f }, c);
            }
        } break;
        }
        out[k] = mb.build();
    }
}
static const float FLOAT_HALF = 150.0f, SUNK_HALF = 110.0f, DEAD_HALF = 130.0f, MICRO_HALF = 24.0f, CARCASS_HALF = 260.0f;
// Puts a piece of rubbish somewhere (relative to 'around'); things on the water need water there, things below need depth
static void PlaceLitter(int loc, Litter& L, bool onWater) {
    float g = LocationHeight(loc, L.pos.x, L.pos.z);
    L.ok = g < (onWater ? -1.0f : -3.0f);
    if (!onWater && L.ok) {
        if (L.depthFrac < 0.0f) L.pos.y = g + 0.12f;                                   // lying on the bottom
        else L.pos.y = Lerp(-2.0f, g + 2.0f, L.depthFrac);                             // drifting in the water
    }
}
static void SpawnPollution(World& w) {
    BuildTrashMeshes(w.trashMesh);
    // floating rubbish: mostly in drifting patches, the rest scattered
    std::vector<Vector2> patches;
    for (int i = 0; i < 45; i++) patches.push_back({ RandRange(-FLOAT_HALF, FLOAT_HALF), RandRange(-FLOAT_HALF, FLOAT_HALF) });
    w.floating.resize(2600);
    for (Litter& L : w.floating) {
        if (Rand01() < 0.7f) { Vector2 c = patches[GetRandomValue(0, (int)patches.size() - 1)]; float a = RandRange(0, 2 * PI), r = 18.0f * sqrtf(-2.0f * logf(fmaxf(Rand01(), 1e-4f))) * 0.6f; L.pos = { c.x + cosf(a) * r, 0, c.y + sinf(a) * r }; }
        else L.pos = { RandRange(-FLOAT_HALF, FLOAT_HALF), 0, RandRange(-FLOAT_HALF, FLOAT_HALF) };
        float r = Rand01();
        L.kind = r < 0.16f ? TR_BOTTLE_CLEAR : r < 0.26f ? TR_BOTTLE_GREEN : r < 0.42f ? TR_BAG_WHITE : r < 0.50f ? TR_BAG_BLUE : r < 0.58f ? TR_CAN
               : r < 0.70f ? TR_FOAM : r < 0.74f ? TR_TYRE : r < 0.78f ? TR_JERRYCAN : r < 0.85f ? TR_FLIPFLOP : r < 0.90f ? TR_NET : r < 0.95f ? TR_BUOY : TR_CRATE;
        L.yaw = RandRange(0, 2 * PI); L.roll = RandRange(-0.25f, 0.25f); L.scale = TRASH_SCALE[L.kind] * RandRange(0.8f, 1.2f);
        L.rank = Rand01(); L.seed = RandRange(0, 100); L.depthFrac = 0;
        PlaceLitter(w.loc, L, true);
    }
    // sunken rubbish: bags drifting like jellyfish, bottles and tyres on the bottom
    w.sunk.resize(420);
    for (Litter& L : w.sunk) {
        L.pos = { RandRange(-SUNK_HALF, SUNK_HALF), 0, RandRange(-SUNK_HALF, SUNK_HALF) };
        bool drifting = Rand01() < 0.45f;
        float r = Rand01();
        L.kind = drifting ? (r < 0.6f ? TR_BAG_WHITE : r < 0.85f ? TR_BAG_BLUE : TR_NET)
                          : (r < 0.25f ? TR_BOTTLE_CLEAR : r < 0.4f ? TR_BOTTLE_GREEN : r < 0.55f ? TR_CAN : r < 0.7f ? TR_TYRE : r < 0.8f ? TR_CRATE : r < 0.9f ? TR_BAG_WHITE : TR_NET);
        L.depthFrac = drifting ? RandRange(0.05f, 0.9f) : -1.0f;
        L.yaw = RandRange(0, 2 * PI); L.roll = RandRange(-0.6f, 0.6f); L.scale = TRASH_SCALE[L.kind] * RandRange(0.8f, 1.2f);
        L.rank = Rand01(); L.seed = RandRange(0, 100);
        PlaceLitter(w.loc, L, false);
    }
    // dead fish floating belly-up (species from this location, not the big animals)
    std::vector<int> species;
    for (int sp = 0; sp < FISH_SPECIES; sp++) if (FISH[sp].loc == w.loc && FISH[sp].lenMax < 2.5f) species.push_back(sp);
    w.deadFish.resize(species.empty() ? 0 : 450);
    for (Litter& L : w.deadFish) {
        L.pos = { RandRange(-DEAD_HALF, DEAD_HALF), 0, RandRange(-DEAD_HALF, DEAD_HALF) };
        L.kind = species[GetRandomValue(0, (int)species.size() - 1)];
        const FishSpecies& S = FISH[L.kind];
        L.scale = RandRange(S.lenMin, S.lenMax) * (S.lenMax < 1.2f ? FISH_SIZE_SCALE : 1.0f);
        L.yaw = RandRange(0, 2 * PI); L.roll = PI * RandRange(0.55f, 1.0f) * (Rand01() < 0.5f ? 1 : -1);   // on its side or belly-up
        L.rank = Rand01(); L.seed = RandRange(0, 100); L.depthFrac = 0;
        PlaceLitter(w.loc, L, true);
    }
    // the deep-sea monsters (canyon and Fram Strait only): by the end of the century their bodies float up, belly-up
    w.deadMonsters.resize((w.loc == 1 || w.loc == 2) ? 8 : 0);
    for (size_t i = 0; i < w.deadMonsters.size(); i++) {
        Litter& L = w.deadMonsters[i];
        L.pos = i == 0 ? Vector3{ RandRange(-40.0f, 40.0f), 0, RandRange(35.0f, 70.0f) }               // one not far from where you start
                       : Vector3{ RandRange(-CARCASS_HALF, CARCASS_HALF), 0, RandRange(-CARCASS_HALF, CARCASS_HALF) };
        L.yaw = RandRange(0, 2 * PI); L.roll = PI + RandRange(-0.55f, 0.55f);                        // belly-up, some tipped on their side
        L.scale = RandRange(0.9f, 1.2f); L.rank = i == 0 ? 0.0f : Rand01(); L.seed = RandRange(0, 100); L.depthFrac = 0; L.kind = 0;
        L.ok = LocationHeight(w.loc, L.pos.x, L.pos.z) < -20.0f;
    }
    // microplastics: tiny coloured specks all through the water
    w.micro.resize(3000);
    for (Particle& p : w.micro) {
        p.p = { RandRange(-MICRO_HALF, MICRO_HALF), RandRange(-40.0f, -0.8f), RandRange(-MICRO_HALF, MICRO_HALF) };
        p.v = { RandRange(-0.08f, 0.08f), RandRange(-0.03f, 0.02f), RandRange(-0.08f, 0.08f) };
        p.size = RandRange(0.03f, 0.09f); p.life = Rand01(); p.maxLife = (float)GetRandomValue(0, 6); p.seed = RandRange(0, 100);
    }
}
// Keeps the rubbish, dead fish and microplastics around you as you swim (like the plankton)
static void UpdatePollution(World& w, float dt) {
    float pol = Pollution(w.year);
    if (pol <= 0.0f) return;
    for (Litter& L : w.floating) {
        float ox = L.pos.x, oz = L.pos.z;
        L.pos.x = WrapAxis(L.pos.x, w.pos.x, FLOAT_HALF); L.pos.z = WrapAxis(L.pos.z, w.pos.z, FLOAT_HALF);
        if (ox != L.pos.x || oz != L.pos.z) PlaceLitter(w.loc, L, true);
        { Vector3 c = CurrentAt(w, 0.0f); L.pos.x += c.x * dt; L.pos.z += c.z * dt; }  // drifting with the current
    }
    for (Litter& L : w.deadFish) {
        float ox = L.pos.x, oz = L.pos.z;
        L.pos.x = WrapAxis(L.pos.x, w.pos.x, DEAD_HALF); L.pos.z = WrapAxis(L.pos.z, w.pos.z, DEAD_HALF);
        if (ox != L.pos.x || oz != L.pos.z) PlaceLitter(w.loc, L, true);
        { Vector3 c = CurrentAt(w, 0.0f); L.pos.x += c.x * dt; L.pos.z += c.z * dt; }
    }
    for (Litter& L : w.deadMonsters) {
        float ox = L.pos.x, oz = L.pos.z;
        L.pos.x = WrapAxis(L.pos.x, w.pos.x, CARCASS_HALF); L.pos.z = WrapAxis(L.pos.z, w.pos.z, CARCASS_HALF);
        if (ox != L.pos.x || oz != L.pos.z) L.ok = LocationHeight(w.loc, L.pos.x, L.pos.z) < -20.0f;
        { Vector3 c = CurrentAt(w, 0.0f); L.pos.x += c.x * dt; L.pos.z += c.z * dt; }
    }
    for (Litter& L : w.sunk) {
        float ox = L.pos.x, oz = L.pos.z;
        L.pos.x = WrapAxis(L.pos.x, w.pos.x, SUNK_HALF); L.pos.z = WrapAxis(L.pos.z, w.pos.z, SUNK_HALF);
        if (ox != L.pos.x || oz != L.pos.z) PlaceLitter(w.loc, L, false);
    }
    if (!w.under) return;
    for (Particle& p : w.micro) {
        { Vector3 c = CurrentAt(w, p.p.y); p.p.x += c.x * dt; p.p.z += c.z * dt; }
        p.p.x += (p.v.x + 0.05f * sinf(w.time * 0.6f + p.seed)) * dt;
        p.p.y += (p.v.y + 0.03f * sinf(w.time * 0.9f + p.seed * 2.0f)) * dt;
        p.p.z += (p.v.z + 0.05f * cosf(w.time * 0.5f + p.seed)) * dt;
        p.p.x = WrapAxis(p.p.x, w.pos.x, MICRO_HALF); p.p.z = WrapAxis(p.p.z, w.pos.z, MICRO_HALF);
        float c = fminf(w.pos.y, -1.0f);
        if (p.p.y > c + MICRO_HALF) p.p.y -= 2 * MICRO_HALF;
        if (p.p.y < c - MICRO_HALF) p.p.y += 2 * MICRO_HALF;
        if (p.p.y > -0.6f) p.p.y -= MICRO_HALF;
    }
}

// =====================================================================
//  FRAM EXTRAS: a lighthouse on a rock, orcas, and penguins.
//  (The lighthouse and its rock are made up - there's no land for ~100 km around HAUSGARTEN - and so are the
//  penguins: real penguins only live in the southern hemisphere. The orcas are real visitors to these waters.)
// =====================================================================
static const Vector3 ISLET_POS = { -450.0f, 0.0f, 650.0f };       // ahead and to the right when you arrive
// The rock under the lighthouse, below the waterline, built the way a real skerry looks:
//  - a wave-cut platform just under the surface (waves grind the rock flat there), strewn with boulders and kelp
//  - below it, cliffs broken into ledges (benches) and walls, split by vertical gullies and cracked into blocks
//    along joints - like the dolerite cliffs of Svalbard
//  - the slope gets less steep the deeper it goes, and ends in a fan of fallen rock (talus) on the seabed
//  - what grows on it changes with depth: barnacles and weed at the waterline, kelp and pink coralline crust in
//    the light, white anemones and sponges further down, and grey ooze settling on every ledge in the deep
static float IsletProfile(float D) {                              // radius (m) at depth D below the surface, before the rough detail
    float r;
    if (D < 4.0f)        r = 55.0f + 9.0f * SmoothStepF(0.0f, 3.0f, D);              // wave-cut platform
    else if (D < 60.0f)  r = 64.0f + 0.30f * (D - 4.0f);
    else if (D < 300.0f) r = 80.8f + 0.42f * (D - 60.0f);
    else if (D < 2250.0f) r = 181.6f + 0.115f * (D - 300.0f);
    else                 r = 405.9f + 0.85f * (D - 2250.0f);                         // the talus fan at the bottom
    // terraces: the radius grows in steps (a wall, then a ledge), with taller steps deeper down
    float P = D < 40.0f ? 7.0f : D < 400.0f ? 28.0f : 110.0f;
    float k = D < 40.0f ? 0.30f : D < 400.0f ? 0.42f : 0.115f;
    float f = D / P - floorf(D / P);
    float stepf = f * f * f * (f * (f * 6.0f - 15.0f) + 10.0f);   // smootherstep: flat-ish, then a jump
    return r + (stepf - f) * P * k * 0.9f;
}
static float IsletUnderRadius(float D, float a) {
    float r = IsletProfile(D);
    float ca = cosf(a), sa = sinf(a);
    // buttresses and gullies: noise that changes slowly downward, so the features run vertically
    float big = Fbm2(ca * 2.2f + D * 0.0018f + 3.0f, sa * 2.2f - D * 0.0011f, 4) - 0.5f;
    float gully = 1.0f - fabsf(2.0f * Noise2(ca * 6.0f + 11.0f + D * 0.004f, sa * 6.0f - 4.0f) - 1.0f);   // ridged: sharp cuts
    float amp = 4.0f + 0.045f * D;
    r += big * amp * 2.2f - gully * gully * gully * amp * 0.9f;
    // jointing: blocks a few metres across, each pushed in or out a little (gives the broken, blocky cliff faces)
    float bw = 5.0f + D * 0.01f, bh = 3.0f + D * 0.01f;
    int cells = std::max(12, (int)roundf(2.0f * PI * r / bw));
    int iv = (int)floorf(D / bh);
    float u = a / (2.0f * PI) * cells + Noise2(iv * 3.71f + 0.5f, 7.5f) * 3.0f;     // each row of blocks offset (like brickwork)
    int iu = ((int)floorf(u) % cells + cells) % cells;
    float h = Noise2(iu * 17.31f + 0.5f, iv * 9.13f + 0.5f);
    r += (h - 0.5f) * (0.8f + 0.005f * D);
    return fmaxf(r, 20.0f);
}
static float IsletAboveRadius(float y, float a) {
    float n = 1.0f + 0.12f * (Fbm2(cosf(a) * 2.0f + 7.0f, sinf(a) * 2.0f + y * 0.002f, 3) - 0.5f) * 2.0f;
    return Lerp(55.0f, 44.0f, SmoothStepF(0.0f, 16.0f, y)) * n;
}
static float IsletRadius(float y, float a) {                     // the rock's outline at height y, direction a
    if (y >= 0.0f) return IsletAboveRadius(y, a);
    float D = -y;                                                 // blend into the cliff above over the top few metres
    return Lerp(IsletAboveRadius(0.0f, a), IsletUnderRadius(D, a), SmoothStepF(0.0f, 4.0f, D));
}
static Color IsletRockColor(Vector3 c, Vector3 n) {               // c: local position, n: face normal
    float D = -c.y;
    float k = 0.85f + 0.3f * Noise2(c.x * 0.2f + c.y * 0.1f, c.z * 0.2f);
    float patch = Fbm2(c.x * 0.05f + c.y * 0.02f, c.z * 0.05f - c.y * 0.03f, 3);
    if (c.y > 5.0f && n.y > 0.75f) return ToColor(Vector3Scale({ 0.93f, 0.95f, 0.98f }, 0.95f + 0.05f * k));   // snow
    if (c.y > 1.5f) return ToColor(Vector3Scale({ 0.36f, 0.35f, 0.34f }, k));                                   // grey rock cliffs
    if (c.y > -1.5f) {                                                                                           // the splash zone:
        if (Noise2(c.x * 1.3f, c.z * 1.3f + c.y) > 0.62f) return ToColor(Vector3Scale({ 0.72f, 0.70f, 0.64f }, k));   // barnacles
        if (c.y < -0.5f) return ToColor(Vector3Scale({ 0.22f, 0.20f, 0.12f }, k));                               // wrack weed
        return ToColor(Vector3Scale({ 0.17f, 0.16f, 0.15f }, k));                                                // wet black rock
    }
    bool ledge = n.y > 0.5f;
    if (D < 25.0f) {                                                     // in the light: pink coralline crust, weedy ledges
        if (ledge) return ToColor(Vector3Scale(patch > 0.5f ? Vector3{ 0.25f, 0.24f, 0.13f } : Vector3{ 0.42f, 0.31f, 0.32f }, k));
        float mottle = Noise2(c.x * 0.6f + c.y * 0.4f, c.z * 0.6f - c.y * 0.3f);       // crust in blotches, bare rock between
        Vector3 pink = Vector3Lerp({ 0.44f, 0.31f, 0.34f }, { 0.34f, 0.27f, 0.29f }, mottle);
        return ToColor(Vector3Scale(patch > 0.52f || mottle > 0.72f ? Vector3{ 0.24f, 0.22f, 0.21f } : pink, k));
    }
    if (D < 150.0f) {                                                    // twilight: grey rock with patches of sponge and crust
        if (ledge) return ToColor(Vector3Scale(Vector3Lerp({ 0.34f, 0.32f, 0.29f }, { 0.44f, 0.42f, 0.38f }, SmoothStepF(25.0f, 150.0f, D)), k));
        if (patch > 0.72f) return ToColor(Vector3Scale({ 0.62f, 0.46f, 0.30f }, k));    // orange encrusting sponge
        if (patch < 0.26f) return ToColor(Vector3Scale({ 0.56f, 0.54f, 0.51f }, k));    // white crust
        return ToColor(Vector3Scale(Vector3Lerp({ 0.33f, 0.31f, 0.29f }, { 0.27f, 0.26f, 0.26f }, patch), k));
    }
    // the deep: dark basalt, every ledge draped in pale grey ooze (more of it the deeper you go)
    float ooze = SmoothStepF(0.3f, 0.7f, n.y + 0.15f * SmoothStepF(150.0f, 2000.0f, D));
    Vector3 rock = Vector3Lerp({ 0.24f, 0.23f, 0.22f }, { 0.18f, 0.18f, 0.20f }, patch);
    return ToColor(Vector3Scale(Vector3Lerp(rock, { 0.50f, 0.48f, 0.44f }, ooze), k));
}
// Arctic kelp (Laminaria / Alaria): a short stalk and one long, broad, ruffled blade that streams with the water
static void AddArcticKelp(MeshBuilder& mb, Rng& rng, Vector3 base, Vector3 out) {
    float stalk = rng.r(0.4f, 1.4f), L = rng.r(1.5f, 3.5f), W = rng.r(0.18f, 0.4f);
    Vector3 dir = Vector3Normalize(Vector3Add(Vector3Scale(out, 0.35f), { rng.r(-0.2f, 0.2f), 1.0f, rng.r(-0.2f, 0.2f) }));
    Vector3 top = Vector3Add(base, Vector3Scale(dir, stalk));
    Color sc = { 95, 75, 30, 255 };
    AddTube(mb, base, top, 0.035f, 0.025f, 3, WithTallSway(sc, 0.0f), WithTallSway(sc, 0.2f), sc, CAP_NONE);
    Vector3 stream = Vector3Normalize(Vector3Add(dir, { rng.r(-0.6f, 0.6f), 0.15f, rng.r(-0.6f, 0.6f) }));
    Vector3 side = Vector3Normalize(Vector3CrossProduct(stream, { 0.3f, 1.0f, 0.2f }));
    Color bc = ToColor(Mix3({ 0.38f, 0.30f, 0.11f }, { 0.30f, 0.24f, 0.09f }, rng.f()));
    const int S = 6;
    Vector3 prevL = Vector3Add(top, Vector3Scale(side, -0.02f)), prevR = Vector3Add(top, Vector3Scale(side, 0.02f));
    for (int s = 1; s <= S; s++) {
        float t = (float)s / S;
        float wdt = W * sinf(fminf(t * 1.3f, 1.0f) * PI * 0.5f) * (1.0f - 0.6f * t * t) * 0.5f;
        Vector3 c = Vector3Add(top, Vector3Add(Vector3Scale(stream, L * t), { 0, -0.35f * L * t * t, 0 }));   // droops as it gets longer
        float ruffle = 0.08f * sinf(t * 11.0f + rng.f() * 2.0f);
        Vector3 l = Vector3Add(c, Vector3Add(Vector3Scale(side, -wdt), { 0, ruffle, 0 }));
        Vector3 r = Vector3Add(c, Vector3Add(Vector3Scale(side, wdt), { 0, -ruffle, 0 }));
        Color cc = WithTallSway(Shade(bc, 0.9f + 0.2f * t), 0.2f + 0.8f * t);
        mb.tri(prevL, prevR, r, cc, UP); mb.tri(prevL, r, l, cc, UP);
        prevL = l; prevR = r;
    }
}
// Frilled anemone (Metridium): a white column with a fluffy crown of tentacles
static void AddFrilledAnemone(MeshBuilder& mb, Rng& rng, Vector3 base, Vector3 out, float s) {
    Vector3 dir = Vector3Normalize(Vector3Add(out, { 0, 1.2f, 0 }));
    Vector3 top = Vector3Add(base, Vector3Scale(dir, 0.35f * s));
    Color col = rng.f() < 0.75f ? Color{ 235, 232, 222, 255 } : Color{ 240, 170, 120, 255 };
    AddTube(mb, base, top, 0.07f * s, 0.09f * s, 5, Shade(col, 0.8f), col, col, CAP_NONE);
    AddBlob(mb, rng, Vector3Add(top, Vector3Scale(dir, 0.06f * s)), { 0.16f * s, 0.09f * s, 0.16f * s }, 2, 7, col, 0.35f, 0.15f);
}
static void BuildLighthouse(World& w) {
    const int A = BergShape::A;
    // ---- collision: the outline sampled every 48th of a turn at these heights (above the water as before) ----
    std::vector<float> ly = { 14.0f, 9.0f, 4.0f, 1.0f };
    for (float D = 0.5f; D < 2620.0f; D += D < 30.0f ? 2.0f : D < 300.0f ? 10.0f : 50.0f) ly.push_back(-D);
    BergShape& sh = w.isletShape;
    sh.levelY = ly; sh.R.assign(ly.size() * A, 0.0f); sh.pos = ISLET_POS; sh.top = 16.0f;
    for (size_t l = 0; l < ly.size(); l++)
        for (int i = 0; i < A; i++) sh.R[l * A + i] = IsletRadius(ly[l], 2.0f * PI * i / A);

    // ---- the rock itself: finer rings (every half metre near the surface, wider apart deeper down) ----
    const int AM = 144;
    std::vector<float> my = { 14.0f, 9.0f, 4.0f, 1.0f, 0.3f };
    for (float D = 0.4f; D < 2620.0f; D += D < 25.0f ? 0.6f : D < 120.0f ? 1.5f : D < 600.0f ? 4.0f : 12.0f) my.push_back(-D);
    std::vector<Vector3> ring(my.size() * AM);
    for (size_t l = 0; l < my.size(); l++)
        for (int i = 0; i < AM; i++) {
            float a = 2.0f * PI * i / AM, r = IsletRadius(my[l], a);
            float y = my[l] + (l == 0 ? 2.0f * (Noise2(i * 0.35f, 3.0f) - 0.5f) : 0.0f);
            ring[l * AM + i] = { cosf(a) * r, y, sinf(a) * r };
        }
    MeshBuilder mb;
    for (size_t l = 0; l + 1 < my.size(); l++)
        for (int i = 0; i < AM; i++) {
            int j = (i + 1) % AM;
            Vector3 a = ring[l * AM + i], b = ring[l * AM + j], c = ring[(l + 1) * AM + i], d = ring[(l + 1) * AM + j];
            Vector3 mid = Vector3Scale(Vector3Add(Vector3Add(a, b), Vector3Add(c, d)), 0.25f);
            Vector3 out = Vector3Subtract(mid, { 0, mid.y, 0 });
            Vector3 n1 = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(d, a)));
            if (Vector3DotProduct(n1, out) < 0) n1 = Vector3Negate(n1);
            Vector3 n2 = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(d, a), Vector3Subtract(c, a)));
            if (Vector3DotProduct(n2, out) < 0) n2 = Vector3Negate(n2);
            Color qc = IsletRockColor(mid, Vector3Normalize(Vector3Add(n1, n2)));   // one colour per quad: no zig-zag stripes
            mb.tri(a, b, d, qc, out);
            mb.tri(a, d, c, qc, out);
        }
    Vector3 cap = { 0, 16.0f, 0 };                                    // the top: a snowy dome of rock
    for (int i = 0; i < AM; i++) {
        int j = (i + 1) % AM;
        Vector3 a = ring[i], b = ring[j];
        Vector3 m1 = Vector3Lerp(cap, a, 0.55f), m2 = Vector3Lerp(cap, b, 0.55f);
        m1.y += 0.8f; m2.y += 0.8f;
        mb.tri(cap, m1, m2, IsletRockColor({ 0, 15, 0 }, UP), UP);
        mb.tri(m1, a, b, IsletRockColor(Vector3Lerp(m1, b, 0.5f), UP), UP); mb.tri(m1, b, m2, IsletRockColor(Vector3Lerp(m1, b, 0.5f), UP), UP);
    }

    // ---- things lying on and growing from the rock ----
    Rng rng(0x5ECA11u);
    auto surfaceAt = [&](float D, float a, float inset) {             // a point on the rock face (local), and which way is out
        float r = IsletRadius(-D, a) - inset;
        return Vector3{ cosf(a) * r, -D, sinf(a) * r };
    };
    auto isLedge = [&](float D, float a) { return IsletUnderRadius(D + 1.0f, a) - IsletUnderRadius(D, a) > 0.9f; };   // steps outward below
    Color boulderCols[3] = { { 70, 66, 62, 255 }, { 55, 53, 52, 255 }, { 88, 80, 72, 255 } };
    // boulders: on the wave-cut platform, on ledges all the way down, and piled up in the talus at the bottom
    for (int b = 0; b < 520; b++) {
        float a = rng.r(0.0f, 2.0f * PI), D, s;
        int zone = b < 120 ? 0 : b < 400 ? 1 : 2;
        if (zone == 0)      { D = rng.r(2.5f, 5.0f); s = rng.r(0.6f, 2.2f); }
        else if (zone == 1) { D = rng.r(6.0f, 2200.0f) * rng.f(); s = rng.r(0.8f, 3.0f) * (1.0f + D * 0.002f); if (!isLedge(D, a)) continue; }
        else                { D = rng.r(2280.0f, 2470.0f); s = rng.r(3.0f, 9.0f); }
        Vector3 p = surfaceAt(D, a, -s * 0.5f);
        if (zone == 2) {                                              // resting on the seabed around the foot
            float gx = ISLET_POS.x + p.x, gz = ISLET_POS.z + p.z;
            p.y = fmaxf(p.y, FramHeight(gx, gz) + s * 0.3f);    // never buried in the mud
        }
        Color c = boulderCols[rng.i(0, 2)];
        if (D > 150.0f) c = ColorLerp(c, { 150, 146, 135, 255 }, 0.45f);   // ooze-dusted
        else if (D < 25.0f && rng.f() < 0.5f) c = { 140, 85, 95, 255 };     // coralline-covered
        AddBlob(mb, rng, p, { s, s * rng.r(0.55f, 0.85f), s * rng.r(0.7f, 1.0f) }, 3, 7, c, 0.3f, 0.15f);
    }
    // kelp: thick on the shallow platform, thinning out to 25 m
    for (int k = 0; k < 900; k++) {
        float a = rng.r(0.0f, 2.0f * PI), D = 1.5f + 23.0f * powf(rng.f(), 1.6f);
        if (D > 4.5f && !isLedge(D, a) && rng.f() < 0.7f) continue;
        Vector3 p = surfaceAt(D, a, 0.15f);
        AddArcticKelp(mb, rng, p, Vector3Normalize({ cosf(a), 0, sinf(a) }));
    }
    // frilled anemones on the walls of the twilight zone
    for (int k = 0; k < 450; k++) {
        float a = rng.r(0.0f, 2.0f * PI), D = rng.r(18.0f, 140.0f);
        Vector3 p = surfaceAt(D, a, 0.1f);
        AddFrilledAnemone(mb, rng, p, Vector3Normalize({ cosf(a), 0, sinf(a) }), rng.r(0.8f, 2.2f));
    }
    // green sea urchins grazing on the platform
    for (int k = 0; k < 160; k++) {
        float a = rng.r(0.0f, 2.0f * PI), D = rng.r(2.0f, 12.0f);
        Vector3 p = surfaceAt(D, a, -0.05f);
        AddBlob(mb, rng, p, { 0.07f, 0.05f, 0.07f }, 2, 6, { 70, 95, 45, 255 }, 0.5f, 0.2f, true);
    }
    w.isletMesh = mb.build();
    // the lighthouse: a red-and-white striped tower, a gallery, the lantern, and a keeper's hut
    MeshBuilder tb;
    float base = 15.5f;
    Color red = { 190, 30, 35, 255 }, white = { 240, 240, 236, 255 };
    for (int k = 0; k < 6; k++) {
        float y0 = base + k * 4.0f, y1 = y0 + 4.0f;
        Color c = (k % 2 == 0) ? red : white;
        AddTube(tb, { 0, y0, 0 }, { 0, y1, 0 }, Lerp(3.2f, 2.3f, k / 6.0f), Lerp(3.2f, 2.3f, (k + 1) / 6.0f), 16, c, c, c, CAP_NONE);
    }
    float top = base + 24.0f;
    AddTube(tb, { 0, top, 0 }, { 0, top + 0.4f, 0 }, 3.4f, 3.4f, 16, { 40, 40, 42, 255 }, { 40, 40, 42, 255 }, { 50, 50, 52, 255 }, CAP_SOLID);   // gallery
    AddTube(tb, { 0, top + 0.4f, 0 }, { 0, top + 3.4f, 0 }, 1.9f, 1.9f, 12, { 255, 245, 200, 255 }, { 255, 245, 200, 255 }, { 255, 245, 200, 255 }, CAP_NONE);   // the lantern
    AddTube(tb, { 0, top + 3.4f, 0 }, { 0, top + 5.2f, 0 }, 2.1f, 0.2f, 12, { 30, 30, 32, 255 }, { 30, 30, 32, 255 }, { 30, 30, 32, 255 }, CAP_SOLID);   // dome
    TrashBox(tb, { 5.0f, base - 0.5f, -3.0f }, { 11.0f, base + 3.5f, 3.0f }, { 200, 60, 50, 255 });                         // keeper's hut
    TrashBox(tb, { 4.6f, base + 3.5f, -3.4f }, { 11.4f, base + 4.1f, 3.4f }, { 60, 60, 64, 255 });
    w.towerMesh = tb.build();
    w.isletPos = ISLET_POS;
    w.beaconPos = Vector3Add(ISLET_POS, { 0, top + 1.9f, 0 });
    w.hasLighthouse = true;
}
// Orca (killer whale): ~7 m, black with a white chin and belly, white eye patch, grey saddle, tall dorsal fin.
// The flukes are a separate mesh so they can beat up and down. Local: +Z = snout, +Y = up.
static void BuildOrca(Mesh& body, Mesh& flukes) {
    const int SL = 24, AR = 16;
    auto rad = [](float t) { return 0.05f + 0.88f * powf(sinf(PI * powf(Clamp(t, 0.0f, 1.0f), 0.85f)), 0.75f); };   // t: 0 tail .. 1 snout
    auto col = [](Vector3 p, float r) -> Color {
        Vector3 black = { 0.04f, 0.04f, 0.05f }, white = { 0.93f, 0.93f, 0.92f }, grey = { 0.42f, 0.43f, 0.45f };
        float yr = p.y / fmaxf(r, 0.01f);
        if (p.z > 1.0f && yr < -0.25f) return ToColor(white);                                            // chin and belly
        if (p.z > -1.9f && p.z < -0.5f && yr < 0.15f && fabsf(p.x) > 0.2f * r) return ToColor(white);     // the white flank sweep
        if (p.z > -1.6f && p.z < 1.0f && yr < -0.55f) return ToColor(white);
        if (p.z > 1.7f && p.z < 2.7f && yr > 0.1f && yr < 0.55f && fabsf(p.x) > 0.55f * r) return ToColor(white);   // eye patch
        if (p.z > -1.0f && p.z < 0.1f && yr > 0.75f) return ToColor(grey);                               // saddle patch
        return ToColor(black);
    };
    MeshBuilder mb;
    std::vector<Vector3> g((SL + 1) * AR);
    std::vector<float> R(SL + 1);
    for (int i = 0; i <= SL; i++) {
        float t = (float)i / SL, z = -3.5f + 7.0f * t, r = rad(t);
        R[i] = r;
        for (int k = 0; k < AR; k++) {
            float a = 2 * PI * k / AR;
            g[i * AR + k] = { cosf(a) * r * 0.9f, sinf(a) * r * 1.05f, z };
        }
    }
    for (int i = 0; i < SL; i++)
        for (int k = 0; k < AR; k++) {
            int k1 = (k + 1) % AR;
            Vector3 a = g[i * AR + k], b = g[i * AR + k1], c = g[(i + 1) * AR + k], d = g[(i + 1) * AR + k1];
            Vector3 mid = Vector3Scale(Vector3Add(Vector3Add(a, b), Vector3Add(c, d)), 0.25f);
            Vector3 out = { mid.x, mid.y, 0 };
            float r = 0.5f * (R[i] + R[i + 1]);
            mb.tri(a, b, d, col(a, r), col(b, r), col(d, r), out); mb.tri(a, d, c, col(a, r), col(d, r), col(c, r), out);
        }
    Color fin = ToColor({ 0.04f, 0.04f, 0.05f });
    float rTop = rad((0.3f + 3.5f) / 7.0f) * 1.05f;
    for (int s2 = -1; s2 <= 1; s2 += 2) {                              // dorsal fin (two faces)
        Vector3 f0 = { 0.06f * s2, rTop - 0.1f, 0.9f }, f1 = { 0.06f * s2, rTop - 0.1f, -0.4f }, tip = { 0.0f, rTop + 1.55f, -0.35f };
        mb.tri(f0, f1, tip, fin, { (float)s2, 0, 0 });
    }
    for (int s2 = -1; s2 <= 1; s2 += 2) {                              // pectoral flippers: big paddles
        Vector3 root = { 0.7f * s2, -0.45f, 1.7f };
        Vector3 out = { 1.5f * s2, -0.9f, 1.1f }, fwd = { 1.1f * s2, -0.75f, 1.75f }, back = { 1.0f * s2, -0.75f, 0.95f };
        mb.tri(root, fwd, out, fin, { 0, 1, 0 }); mb.tri(root, out, back, fin, { 0, 1, 0 });
        mb.tri(root, out, fwd, fin, { 0, -1, 0 }); mb.tri(root, back, out, fin, { 0, -1, 0 });
    }
    body = mb.build();
    MeshBuilder fb;                                                     // flukes, pivot at the origin (placed at z = -3.4)
    Color top = fin, under = ToColor({ 0.85f, 0.85f, 0.84f });
    for (int s2 = -1; s2 <= 1; s2 += 2) {
        Vector3 root0 = { 0.0f, 0.0f, 0.1f }, root1 = { 0.0f, 0.0f, -0.35f };
        Vector3 tipF = { 1.25f * s2, 0.0f, -0.45f }, tipB = { 1.2f * s2, 0.0f, -0.75f }, notch = { 0.15f * s2, 0.0f, -0.6f };
        fb.tri(root0, tipF, tipB, top, UP); fb.tri(root0, tipB, notch, top, UP); fb.tri(root0, notch, root1, top, UP);
        fb.tri(root0, tipB, tipF, under, Vector3Negate(UP)); fb.tri(root0, notch, tipB, under, Vector3Negate(UP)); fb.tri(root0, root1, notch, under, Vector3Negate(UP));
    }
    flukes = fb.build();
}
// Penguin (king penguin, ~0.95 m): black back, white front, orange ear patches and chest, a long beak. +Z = front.
static Mesh BuildPenguin() {
    MeshBuilder mb;
    const int SL = 12, AR = 12;
    auto col = [](Vector3 p) -> Color {
        Vector3 back = { 0.10f, 0.11f, 0.13f }, front = { 0.95f, 0.95f, 0.93f }, orange = { 1.0f, 0.62f, 0.12f };
        float ang = atan2f(p.x, p.z);                                   // 0 = straight ahead
        bool isFront = fabsf(ang) < 1.05f;
        if (p.y > 0.78f) {                                              // head: black, with orange ear patches
            if (p.y < 0.9f && fabsf(fabsf(ang) - 1.4f) < 0.35f) return ToColor(orange);
            return ToColor(back);
        }
        if (isFront && p.y > 0.62f) return ToColor(Vector3Lerp(front, orange, SmoothStepF(0.62f, 0.76f, p.y)));   // orange upper chest
        return ToColor(isFront ? front : back);
    };
    auto rad = [](float y) {                                            // body + head profile
        if (y < 0.75f) return 0.21f * powf(sinf(PI * Clamp((y + 0.02f) / 0.82f, 0.0f, 1.0f)), 0.55f) + 0.02f;
        return 0.1f * sqrtf(Clamp(1.0f - powf((y - 0.86f) / 0.12f, 2.0f), 0.0f, 1.0f)) + 0.005f;
    };
    std::vector<Vector3> g((SL + 1) * AR);
    for (int i = 0; i <= SL; i++) {
        float y = 0.98f * i / SL, r = rad(y), lean = y > 0.75f ? 0.03f : 0.0f;
        for (int k = 0; k < AR; k++) {
            float a = 2 * PI * k / AR;
            g[i * AR + k] = { sinf(a) * r * 0.9f, y, cosf(a) * r + lean };
        }
    }
    for (int i = 0; i < SL; i++)
        for (int k = 0; k < AR; k++) {
            int k1 = (k + 1) % AR;
            Vector3 a = g[i * AR + k], b = g[i * AR + k1], c = g[(i + 1) * AR + k], d = g[(i + 1) * AR + k1];
            Vector3 mid = Vector3Scale(Vector3Add(Vector3Add(a, b), Vector3Add(c, d)), 0.25f);
            Vector3 out = { mid.x, 0, mid.z - 0.01f };
            mb.tri(a, b, d, col(a), col(b), col(d), out); mb.tri(a, d, c, col(a), col(d), col(c), out);
        }
    Color beak = { 30, 30, 32, 255 }, beakLow = { 240, 120, 40, 255 }, flip = { 26, 28, 33, 255 };
    AddTube(mb, { 0, 0.86f, 0.09f }, { 0, 0.83f, 0.23f }, 0.025f, 0.004f, 5, beak, beakLow, beak, CAP_NONE);   // beak
    for (int s2 = -1; s2 <= 1; s2 += 2) {                                 // flippers held slightly out
        Vector3 r0 = { 0.19f * s2, 0.6f, 0.0f }, r1 = { 0.19f * s2, 0.42f, -0.05f }, tip = { 0.27f * s2, 0.22f, 0.02f };
        mb.tri(r0, r1, tip, flip, { (float)s2, 0, 0 }); mb.tri(r0, tip, r1, flip, { -(float)s2, 0, 0 });
    }
    for (int s2 = -1; s2 <= 1; s2 += 2) {                                 // feet
        Vector3 f = { 0.07f * s2, 0.0f, 0.06f };
        mb.tri(Vector3Add(f, { -0.04f, 0.01f, -0.04f }), Vector3Add(f, { 0.04f, 0.01f, -0.04f }), Vector3Add(f, { 0.0f, 0.01f, 0.07f }), { 60, 50, 45, 255 }, UP);
    }
    return mb.build();
}
static void SpawnFramExtras(World& w) {
    BuildLighthouse(w);
    BuildOrca(w.orcaBody, w.orcaFlukes);
    w.penguinMesh = BuildPenguin();
    // keep sea ice and icebergs off the rock
    for (size_t i = 0; i < w.floes.size();) {
        float d = Vector2Distance({ w.floes[i].x, w.floes[i].z }, { ISLET_POS.x, ISLET_POS.z });
        if (d < IsletRadius(0.0f, 0.0f) * 1.3f + w.floes[i].scale) { w.floes[i] = w.floes.back(); w.floes.pop_back(); } else i++;
    }
    // up to three pods of orcas (how many show up depends on the year, see OrcaCount)
    for (int i = 0; i < 14; i++) {
        Orca o = {};
        o.pod = i < 5 ? 0 : i < 9 ? 1 : 0;
        o.slot = { RandRange(-12.0f, 12.0f), RandRange(-3.0f, 0.0f), RandRange(-15.0f, 15.0f) };
        o.pos = { (o.pod == 0 ? 120.0f : -160.0f) + o.slot.x, -5.0f, (o.pod == 0 ? 220.0f : 120.0f) + o.slot.z };
        o.vel = { 0, 0, 3.0f };
        o.phase = RandRange(0, 6.28f); o.breath = RandRange(5.0f, 30.0f); o.seed = RandRange(0, 100);
        w.orcas.push_back(o);
    }
    // penguins on the floes in front of you (the first 14 floes), and on the flat-topped icebergs nearby
    for (int f = 0; f < 14 && f < (int)w.floes.size(); f++) {
        int n = GetRandomValue(1, 6);
        for (int k = 0; k < n; k++) {
            float a = RandRange(0, 2 * PI), r = RandRange(0.0f, 0.55f) * w.floes[f].scale;
            w.penguins.push_back({ f, -1, { cosf(a) * r, 0.22f, sinf(a) * r }, RandRange(0, 2 * PI), RandRange(0, 100), Rand01() < 0.3f });
        }
    }
    for (size_t b = 0; b < w.bergShape.size(); b++) {
        const BergShape& bs = w.bergShape[b];
        if (Vector2Length({ bs.pos.x, bs.pos.z }) > 2500.0f || bs.spots.empty()) continue;
        int n = GetRandomValue(4, 14);
        for (int k = 0; k < n; k++) {
            Vector3 sp = bs.spots[GetRandomValue(0, (int)bs.spots.size() - 1)];
            sp.x += RandRange(-1.5f, 1.5f); sp.z += RandRange(-1.5f, 1.5f);
            w.penguins.push_back({ -1, (int)b, sp, RandRange(0, 2 * PI), RandRange(0, 100), false });
        }
    }
    for (int k = 0; k < 16; k++)                                        // and a group swimming near you
        w.penguins.push_back({ -1, -1, { RandRange(-4.0f, 4.0f), RandRange(-1.5f, 1.5f), RandRange(-4.0f, 4.0f) }, 0, RandRange(0, 100), false });
}

void BuildWorld(World& w, int loc) {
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
    for (int i = 0; i < WAVE_COUNT; i++) w.baseWaves[i] = w.waves[i];
    w.baseWaveAmp = w.waveAmp;

    if (loc == 0) {   // Great Barrier Reef: detailed islands, plants, animals, coral
        for (int k = 0; k < REEF_ISLAND_COUNT; k++) {
            const ReefIsland& I = REEF_ISLANDS[k];
            float half = I.r * ISLAND_PATCH;
            int cells = (k == 0) ? 252 : 180;   // finest patch on the island next to you
            std::vector<float> px = UniformAxis(I.x - half, I.x + half, cells), pz = UniformAxis(I.z - half, I.z + half, cells);
            TerrainGrid grid;
            BuildTiledGrid(w.islandPatches, px, pz,
                           [](float x, float z) { return LocationHeight(0, x, z); },
                           [](float x, float z, float h, float ny) { return TerrainColor(0, x, z, h, ny); }, true, &grid.H);
            grid.ax = px; grid.az = pz;
            w.ground.patches.push_back(grid);
        }
        BuildReefIslands(w);
        w.shoreTex = BuildShoreMap();
    }

    if (loc == 2) {   // Fram Strait: open water over the warm West Spitsbergen Current where you are; the sea ice of
                      // the East Greenland Current lies to the west (+Z, the way you face). In reality the ice edge
                      // is usually tens of km further west - here it's pulled in to the far side of the map.
        w.floeMesh = BuildFloe();
        // icebergs from Greenland's glaciers, drifting south with the ice: mostly out in the ice to the west
        struct Plan { Vector3 p; int type; float R; };
        std::vector<Plan> plan = {
            { {  -250.0f, 0, 1300.0f }, BERG_TABULAR, 70.0f },     // one that has drifted out of the ice, ahead of you
            { {   700.0f, 0, 2900.0f }, BERG_BLOCKY,  45.0f },
            { {  -900.0f, 0, 3600.0f }, BERG_TABULAR, 95.0f },
            { {   300.0f, 0, 4300.0f }, BERG_DOME,    55.0f },
            { { -1900.0f, 0, 4700.0f }, BERG_PINNACLE, 40.0f },
            { {  1800.0f, 0, 4900.0f }, BERG_TABULAR, 80.0f },
            // more, some close: you meet these on your way out to the ice
            { {   320.0f, 0,  520.0f }, BERG_DOME,    32.0f },
            { {  -120.0f, 0,  340.0f }, BERG_BLOCKY,  22.0f },
            { {   900.0f, 0, 1100.0f }, BERG_PINNACLE, 38.0f },
            { { -1300.0f, 0, 1600.0f }, BERG_TABULAR, 60.0f },
            { {   -80.0f, 0, -600.0f }, BERG_DOME,    28.0f },
            { {   600.0f, 0, -350.0f }, BERG_BLOCKY,  25.0f },
            { { -1600.0f, 0,  -500.0f }, BERG_TABULAR, 45.0f },
            { {  1500.0f, 0, 2200.0f }, BERG_DOME,    50.0f },
            { { -2600.0f, 0, 3200.0f }, BERG_BLOCKY,  60.0f },
            { {  2600.0f, 0, 3600.0f }, BERG_PINNACLE, 45.0f },
            { {  -400.0f, 0, 2400.0f }, BERG_TABULAR, 75.0f },
        };
        for (size_t i = 0; i < plan.size(); i++) {
            BergShape sh;
            w.bergs.push_back(BuildIceberg(sh, plan[i].type, plan[i].R, (float)i * 13.7f + 3.1f));
            sh.pos = plan[i].p;
            w.bergShape.push_back(sh);
        }
        // a little group of floes right in front of you (the penguins stand on these)
        for (int i = 0; i < 14; i++) {
            float a = RandRange(-1.0f, 1.0f), d = RandRange(30.0f, 170.0f);
            w.floes.push_back({ sinf(a) * d, cosf(a) * d, RandRange(4.0f, 10.0f), RandRange(0, 360) });
        }
        // sea ice: a few loose floes nearby, more and bigger toward the west, close pack beyond ~3.5 km
        for (int i = 0; i < 420; i++) {
            float z = Lerp(300.0f, 5400.0f, sqrtf(Rand01())), x = RandRange(-5000.0f, 5000.0f);
            float pack = SmoothStepF(1500.0f, 4200.0f, z);
            if (Rand01() > 0.12f + 0.88f * pack) continue;
            Floe f = { x, z, Lerp(2.0f, 14.0f, Rand01() * (0.4f + 0.6f * pack)), RandRange(0, 360) };
            bool inBerg = false;
            for (const BergShape& bs : w.bergShape)
                if (Vector2Distance({ f.x, f.z }, { bs.pos.x, bs.pos.z }) < bs.radiusAt(0.0f, atan2f(f.z - bs.pos.z, f.x - bs.pos.x)) + f.scale * 1.5f) inBerg = true;
            if (!inBerg) w.floes.push_back(f);
        }
    }

    // Particles suspended in the water
    float top = -(w.waveAmp + 0.6f);
    for (int i = 0; i < Gfx().plankton; i++) {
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
    UpdateCoralChunks(w, 1000);
    UpdateFarTiles(w, 100000);
    SpawnLife(w);
    SpawnPollution(w);
    if (loc == 2) SpawnFramExtras(w);
    if (loc == 1 || loc == 2) {                 // sea monsters lurk at the bottom of the canyon and the Fram Strait
        BuildMonster(w.monBody, w.monUpper, w.monLower, w.monTail);
        w.lurkers.resize(6);
        for (size_t i = 0; i < w.lurkers.size(); i++) w.lurkers[i].home = { 1e9f, 0, 1e9f };   // placed near you once you're down there
        w.scareDelay = RandRange(1.0f, 3.5f);
    }
}

static float WrapAxis(float p, float c, float half) {
    float d = p - c;
    if (d > half)  return p - 2 * half;
    if (d < -half) return p + 2 * half;
    return p;
}

// Pushes (x, z) back out to sea whenever the ground there is too close to the surface (islands, beaches, coast)
static void PushOutOfLand(int loc, Vector3& pos, Vector3& vel) {
    const float LIMIT = -0.6f;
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

// ---------------- Monsters: lurking, and the jumpscare when you reach the bottom ----------------
Sound g_scareSound = {};          // made in main() (see MakeScareSound); silent if there's no audio device
bool  g_haveAudio = false;

// ---------------- Fram extras: moving the orcas and penguins ----------------
static Vector3 BeaconBeamDir(const World& w) {                    // the lighthouse turns once every 10 s (two beams)
    float a = w.time * 2.0f * PI / 10.0f;
    return Vector3Normalize({ cosf(a), -0.015f, sinf(a) });
}
static float BeaconFlash(const World& w, Vector3 camPos) {        // 0..1: how directly a beam is pointing at you
    if (!w.hasLighthouse) return 0.0f;
    Vector3 d = BeaconBeamDir(w), to = Vector3Subtract(camPos, w.beaconPos);
    float dist = Vector3Length(to);
    to = Vector3Scale(to, 1.0f / fmaxf(dist, 0.01f));
    float k = fmaxf(Vector3DotProduct(d, to), Vector3DotProduct({ -d.x, d.y, -d.z }, to));
    return SmoothStepF(0.990f, 0.9993f, k) * Clamp(1.2f - dist / 6000.0f, 0.0f, 1.0f);
}
static void UpdateFramExtras(World& w, float dt) {
    if (!w.hasLighthouse) return;
    // orcas: two pods cruising round you a couple of hundred metres out, coming up to breathe now and then
    for (int pod = 0; pod < 2; pod++) {
        float ang = (pod == 0 ? 0.0f : 3.0f) + w.time * (pod == 0 ? 0.025f : -0.02f), R = pod == 0 ? 150.0f : 230.0f;
        Vector3 centre = { w.pos.x + cosf(ang) * R, 0, w.pos.z + sinf(ang) * R };
        Vector3 travel = Vector3Normalize({ -sinf(ang) * (pod == 0 ? 1.0f : -1.0f), 0, cosf(ang) * (pod == 0 ? 1.0f : -1.0f) });
        Vector3 side = { -travel.z, 0, travel.x };
        int nOrca = OrcaCount(w.year), idx = -1;
        for (Orca& o : w.orcas) {
            idx++;
            if (o.pod != pod || idx >= nOrca) continue;
            Vector3 want = Vector3Add(centre, Vector3Add(Vector3Scale(side, o.slot.x), Vector3Scale(travel, o.slot.z)));
            Vector3 to = Vector3Subtract({ want.x, o.pos.y, want.z }, o.pos);
            float d = Vector3Length(to);
            float spd = Clamp(d * 0.25f, 2.5f, 9.0f);
            Vector3 desired = d > 0.1f ? Vector3Scale(to, spd / d) : Vector3Scale(travel, 2.5f);
            o.breath -= dt;
            float targetY = o.breath < 0.0f ? -0.35f : -6.0f + o.slot.y;
            if (o.breath < -4.0f) o.breath = RandRange(15.0f, 35.0f);
            if (o.breath < 0.0f && o.breath + dt >= 0.0f && Vector3Distance(o.pos, w.pos) < 700.0f) {   // the blow
                Vector3 fwd = Vector3Normalize({ o.vel.x, 0, o.vel.z });
                SpawnSplash(w, { o.pos.x + fwd.x * 2.4f, 0.4f, o.pos.z + fwd.z * 2.4f }, 30, 1.5f);
            }
            desired.y = Clamp((targetY - o.pos.y) * 0.8f, -1.5f, 1.5f);
            o.vel = Vector3Lerp(o.vel, desired, 1.0f - expf(-dt * 1.2f));
            o.pos = Vector3Add(o.pos, Vector3Scale(o.vel, dt));
            o.phase += dt * (1.6f + Vector3Length(o.vel) * 0.35f);
        }
    }
    // penguins: the standing ones shuffle round; the walkers wander about their floe; the swimmers shoot along near you
    for (Penguin& p : w.penguins) {
        if (p.floe >= 0) {
            p.yaw += 0.25f * sinf(w.time * 0.3f + p.seed) * dt;
            if (p.walker) {
                const Floe& f = w.floes[p.floe];
                p.at.x += sinf(p.yaw) * 0.25f * dt; p.at.z += cosf(p.yaw) * 0.25f * dt;
                float r = sqrtf(p.at.x * p.at.x + p.at.z * p.at.z), lim = 0.6f * f.scale;
                if (r > lim) { p.at.x *= lim / r; p.at.z *= lim / r; p.yaw += PI * 0.7f; }
            }
        } else if (p.berg >= 0) {
            p.yaw += 0.2f * sinf(w.time * 0.25f + p.seed) * dt;
        }
    }
}

static Matrix MonsterMatrix(const MonsterPose& p) {
    Vector3 F = Vector3Normalize(p.fwd);
    Vector3 R = Vector3CrossProduct(p.up, F);
    if (Vector3Length(R) < 1e-3f) R = Vector3CrossProduct({ 1, 0, 0 }, F);
    R = Vector3Normalize(R);
    Vector3 U = Vector3CrossProduct(F, R);
    R = Vector3Scale(R, p.scale); U = Vector3Scale(U, p.scale); F = Vector3Scale(F, p.scale);
    return { R.x, U.x, F.x, p.pos.x,  R.y, U.y, F.y, p.pos.y,  R.z, U.z, F.z, p.pos.z,  0, 0, 0, 1 };
}
static void MonsterParts(const MonsterPose& p, Matrix& body, Matrix& upper, Matrix& lower, Matrix& tail) {
    body  = MonsterMatrix(p);
    upper = MatrixMultiply(MatrixRotateX(-p.jaw), body);
    lower = MatrixMultiply(MatrixRotateX(p.jaw * 0.6f), body);
    tail  = MatrixMultiply(MatrixMultiply(MatrixRotateY(p.tail), MatrixTranslate(0, 0, -11.0f)), body);
}
static float EaseInOut(float x) { x = Clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

static void UpdateMonsters(World& w, Camera3D& cam, Vector3 look, Vector3 right, float dt) {
    w.shake = 0.0f;
    if (w.loc != 1 && w.loc != 2) return;
    // ---- lurkers: slow circles a few metres above the floor, always somewhere out in the dark near you ----
    for (Lurker& L : w.lurkers) {
        float dx = L.home.x - w.pos.x, dz = L.home.z - w.pos.z;
        if (dx * dx + dz * dz > 450.0f * 450.0f) {
            for (int tries = 0; tries < 12; tries++) {
                float a = RandRange(0, 2 * PI), r = RandRange(140.0f, 320.0f);
                Vector3 h = { w.pos.x + cosf(a) * r, 0, w.pos.z + sinf(a) * r };
                if (LocationHeight(w.loc, h.x, h.z) < -300.0f) { L.home = h; break; }   // only in the deep parts
                L.home = { w.pos.x + 5000.0f, 0, w.pos.z };                               // nowhere deep: park it far away
            }
            L.radius = RandRange(15.0f, 40.0f); L.speed = RandRange(2.5f, 5.0f); L.height = RandRange(6.0f, 22.0f);
            L.angle = RandRange(0, 2 * PI); L.seed = RandRange(0, 100);
            L.pos = { L.home.x + cosf(L.angle) * L.radius, 0, L.home.z + sinf(L.angle) * L.radius };
            L.pos.y = LocationHeight(w.loc, L.pos.x, L.pos.z) + L.height;
            L.fwd = { -sinf(L.angle), 0, cosf(L.angle) };
        }
        L.angle += L.speed / L.radius * dt;
        Vector3 np = { L.home.x + cosf(L.angle) * L.radius, 0, L.home.z + sinf(L.angle) * L.radius };
        np.y = LocationHeight(w.loc, np.x, np.z) + L.height + 1.5f * sinf(w.time * 0.4f + L.seed);
        Vector3 d = Vector3Subtract(np, L.pos);
        if (Vector3Length(d) > 1e-4f) L.fwd = Vector3Normalize(Vector3Lerp(L.fwd, Vector3Normalize(d), 1.0f - expf(-dt * 3.0f)));
        L.pos = np;
    }

    // ---- the jumpscare: a little while after you reach the bottom, one comes out of the dark at you ----
    float above = w.pos.y - LocationHeight(w.loc, w.pos.x, w.pos.z);
    bool atBottom = w.under && above < 22.0f && -w.pos.y > 300.0f;
    Vector3 camUp = Vector3CrossProduct(right, look);
    if (w.scareT < 0.0f) {
        w.scareCooldown -= dt;
        w.bottomTime = atBottom ? w.bottomTime + dt : 0.0f;
        if (atBottom && w.scareCooldown <= 0.0f && w.bottomTime > w.scareDelay) {
            w.scareT = 0.0f;
            w.scareCooldown = 45.0f;                       // then it can happen again if you stay down there
            w.scareDelay = RandRange(1.0f, 3.5f);
            w.scareSide = GetRandomValue(0, 1) ? 1.0f : -1.0f;   // which way its head is turned
            w.scaleScare = RandRange(1.1f, 1.25f);
            if (g_haveAudio) PlaySound(g_scareSound);
        }
    }
    if (w.scareT >= 0.0f) {
        w.scareT += dt;
        float t = w.scareT;
        const float RUSH = 0.55f, HOLD = 1.75f, END = 2.9f;
        MonsterPose& P = w.scarePose;
        P.scale = w.scaleScare;
        P.tail = 0.5f * sinf(t * 14.0f);
        if (t < HOLD) {                                   // rushes straight at your face from 60 m out, jaws opening
            float D, jaw;
            if (t < RUSH) { float u = t / RUSH; D = 62.0f - 51.5f * powf(u, 2.2f); jaw = Lerp(0.15f, 1.05f, u * u * u); }
            else {
                float h = t - RUSH;
                D = 10.5f - 1.2f * sinf(fminf(h / 0.22f, 1.0f) * PI * 0.5f);                   // a last lunge
                jaw = 1.0f + 0.14f * sinf(h * 26.0f) * expf(-h * 1.2f);                        // snapping
            }
            float wob = (t > RUSH ? 0.07f * expf(-(t - RUSH) * 1.8f) : 0.0f) * sinf(t * 38.0f);   // shaking its head
            // head turned 35 degrees so you see down its jaws and teeth, mouth in the middle of the screen
            float turn = 0.61f * w.scareSide + wob;
            Vector3 F = Vector3Normalize(Vector3Subtract(Vector3Scale(Vector3Negate(look), cosf(turn)), Vector3Scale(right, sinf(turn))));
            P.pos = Vector3Add(Vector3Add(w.pos, Vector3Scale(look, D)), Vector3Add(Vector3Scale(camUp, -0.4f * P.scale), Vector3Scale(right, 1.6f * P.scale * w.scareSide)));
            P.fwd = F; P.up = camUp; P.jaw = jaw;
            w.scareHold = P.pos;
            w.scareAway = Vector3Normalize(Vector3Add(Vector3Add(Vector3Scale(look, 0.5f), Vector3Scale(right, 0.8f * w.scareSide)), Vector3Scale(camUp, -0.4f)));
        } else if (t < END) {                             // then turns and vanishes back into the dark
            float u = (t - HOLD) / (END - HOLD);
            Vector3 faceYou = Vector3Normalize(Vector3Subtract(Vector3Scale(Vector3Negate(look), cosf(0.61f * w.scareSide)), Vector3Scale(right, sinf(0.61f * w.scareSide))));
            P.fwd = Vector3Normalize(Vector3Lerp(faceYou, w.scareAway, EaseInOut(u * 2.5f)));
            P.pos = Vector3Add(w.scareHold, Vector3Scale(w.scareAway, 55.0f * u * u));
            P.up = camUp;
            P.jaw = Lerp(1.0f, 0.2f, EaseInOut(u * 2.0f));
        } else {
            w.scareT = -1.0f;
        }
        if (w.scareT >= 0.0f && t > RUSH - 0.05f && t < HOLD + 0.3f)
            w.shake = 0.32f * expf(-(t - RUSH) * 2.2f);
    }
    if (w.shake > 0.0f) {                                 // shake the camera (not you)
        float st = w.time;
        Vector3 off = Vector3Add(Vector3Scale(right, w.shake * (sinf(st * 61.0f) * 0.6f + sinf(st * 37.0f) * 0.4f)),
                                 Vector3Scale(camUp, w.shake * (sinf(st * 53.0f + 1.3f) * 0.6f + sinf(st * 29.0f) * 0.4f)));
        cam.position = Vector3Add(cam.position, off);
        cam.target = Vector3Add(cam.target, Vector3Add(off, Vector3Scale(right, w.shake * 0.25f * sinf(st * 47.0f))));
    }
}

void UpdateOcean(World& w, Camera3D& cam, float dt) {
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
    // timeline: tap N / B for one year, hold to travel faster (pollution builds up as the years pass)
    float tdir = (IsKeyDown(KEY_N) ? 1.0f : 0.0f) - (IsKeyDown(KEY_B) ? 1.0f : 0.0f);
    if (IsKeyPressed(KEY_N)) w.year += 1.0f;
    if (IsKeyPressed(KEY_B)) w.year -= 1.0f;
    if (IsKeyPressed(KEY_F)) w.lampOff = !w.lampOff;
    // time of day: tap J for +10 minutes, H for -10 minutes; hold to keep going
    float hdir = (IsKeyDown(KEY_J) ? 1.0f : 0.0f) - (IsKeyDown(KEY_H) ? 1.0f : 0.0f);
    if (IsKeyPressed(KEY_J)) w.timeShift += 10.0f / 60.0f;
    if (IsKeyPressed(KEY_H)) w.timeShift -= 10.0f / 60.0f;
    if (hdir != 0.0f) { w.timeHold += dt; if (w.timeHold > 0.4f) w.timeShift += hdir * 2.0f * dt; }   // 2 hours a second
    else w.timeHold = 0.0f;
    if (tdir != 0.0f) { w.yearHold += dt; if (w.yearHold > 0.4f) w.year += tdir * 15.0f * dt; }
    else { w.yearHold = 0.0f; w.year = roundf(w.year); }
    w.year = Clamp(w.year, 1950.0f, 2100.0f);
    UpdateSeaState(w);                               // waves and tide for this time of day
    const float sens = 0.0025f * (w.fov / 70.0f);
    w.yaw   -= md.x * sens;
    w.pitch  = Clamp(w.pitch - md.y * sens, -1.5f, 1.5f);
    Vector3 look = { sinf(w.yaw) * cosf(w.pitch), sinf(w.pitch), cosf(w.yaw) * cosf(w.pitch) };

    // ---- Swim: W/S follow the camera once you're under water (or looking steeply down at the surface) ----
    Vector3 fwdH  = { sinf(w.yaw), 0, cosf(w.yaw) };
    Vector3 right = { -cosf(w.yaw), 0, sinf(w.yaw) };
    Vector3 fwd   = (w.dive > 1.5f || w.pitch < -0.45f) ? look : fwdH;
    Vector3 wish  = { 0, 0, 0 };
    if (IsKeyDown(KEY_W)) wish = Vector3Add(wish, fwd);
    if (IsKeyDown(KEY_S)) wish = Vector3Subtract(wish, fwd);
    if (IsKeyDown(KEY_D)) wish = Vector3Add(wish, right);
    if (IsKeyDown(KEY_A)) wish = Vector3Subtract(wish, right);
    if (IsKeyDown(KEY_SPACE))        wish.y += 1.0f;
    if (IsKeyDown(KEY_LEFT_CONTROL)) wish.y -= 1.0f;
    float speed = IsKeyDown(KEY_LEFT_SHIFT) ? 50.0f : 25.0f;
    if (Vector3Length(wish) > 0) wish = Vector3Scale(Vector3Normalize(wish), speed);
    w.vel = Vector3Lerp(w.vel, wish, 1.0f - expf(-dt * 3.5f));      // a little drag, like water

    {   // the current pushes you along too (you can swim against it)
        Vector3 c = CurrentAt(w, w.pos.y);
        w.pos.x += c.x * dt; w.pos.z += c.z * dt;
    }
    w.pos.x += w.vel.x * dt;
    w.pos.z += w.vel.z * dt;
    w.dive  -= w.vel.y * dt;
    if (w.dive < 0) { w.dive = 0; if (w.vel.y > 0) w.vel.y = 0; }    // can't rise above where you started
    float r = sqrtf(w.pos.x * w.pos.x + w.pos.z * w.pos.z);
    if (r > 5500.0f) { w.pos.x *= 5500.0f / r; w.pos.z *= 5500.0f / r; }

    PushOutOfLand(w.loc, w.pos, w.vel);
    std::vector<const BergShape*> solid;
    for (const BergShape& b : w.bergShape) solid.push_back(&b);
    if (w.hasLighthouse) solid.push_back(&w.isletShape);
    for (const BergShape* bp : solid) {             // you can't swim through icebergs (or the lighthouse rock), above or below the water
        const BergShape& b = *bp;
        float sc = bp == &w.isletShape ? 1.0f : BergScaleOf(w.year, b);   // icebergs shrink as the years go by
        if (sc <= 0.0f) continue;
        float dx = w.pos.x - b.pos.x, dz = w.pos.z - b.pos.z, d = sqrtf(dx * dx + dz * dz);
        float eyeY = w.pos.y;                       // your height (from last frame; close enough)
        float R = b.radiusAt(fminf(eyeY / sc, b.levelY.front()), atan2f(dz, dx)) * sc;
        if (R <= 0.0f) continue;
        R += 1.5f;                                  // keep your face a little off the ice
        if (d < R) {
            Vector3 n = d > 1e-3f ? Vector3{ dx / d, 0, dz / d } : Vector3{ 1, 0, 0 };
            w.pos.x = b.pos.x + n.x * R; w.pos.z = b.pos.z + n.z * R;
            float vn = w.vel.x * n.x + w.vel.z * n.z;
            if (vn < 0) { w.vel.x -= vn * n.x; w.vel.z -= vn * n.z; }   // slide along it
        }
    }

    // ---- Height: ride the waves at the surface, or swim freely below ----
    w.ripple.follow(w.pos.x, w.pos.z);
    Vector3 wn;
    float surf = Gerstner(w.waves, w.pos.x, w.pos.z, w.time, &wn).y + w.ripple.heightAt(w.pos.x, w.pos.z);
    float bob  = expf(-w.dive / 2.0f);
    float eye  = surf * bob + EYE - w.dive;
    float ground = w.ground.at(w.pos.x, w.pos.z) + 1.0f;
    if (eye < ground) {                              // don't sink into the seabed
        w.dive = fmaxf(0.0f, w.dive - (ground - eye));
        eye = surf * expf(-w.dive / 2.0f) + EYE - w.dive;
        if (w.vel.y < 0) w.vel.y = 0;
    }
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
    if (w.dive < 0.3f && w.lookSkip == 0) {         // floating: a buoyant body lags behind the waves and settles with a bounce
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

    Vector3 upTarget = Vector3Normalize(Vector3Lerp({ 0, 1, 0 }, wn, 0.3f * bob));
    w.up = Vector3Normalize(Vector3Lerp(w.up, upTarget, 1.0f - expf(-dt * 4.0f)));
    cam.position = w.pos;
    cam.target   = Vector3Add(w.pos, look);
    cam.up       = w.up;
    UpdateMonsters(w, cam, look, right, dt);
    UpdatePollution(w, dt);
    UpdateFramExtras(w, dt);

    UpdateCoralChunks(w, 1);
    UpdateFarTiles(w, 1);
    UpdateLife(w, dt);

    // ---- Particles ----
    float top = -(w.waveAmp + 0.6f);
    // the water flows: the tide (and in the Fram Strait the West Spitsbergen Current) carries everything along
    auto current = [&](float y) { return CurrentAt(w, y); };
    for (Particle& p : w.plankton) {
        Vector3 cur = current(p.p.y);
        p.p.x += cur.x * dt; p.p.z += cur.z * dt;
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

// The deeper you go, the darker everything gets (darkest at the bottom of each location)
static float DepthDarkness(const World& w) {
    static const float floorDepth[3] = { 22.0f, 983.0f, 2460.0f };   // reef lagoon, Monterey canyon floor, Fram Strait floor at HG-IV
    return w.under ? 0.85f * Clamp(-w.pos.y / floorDepth[w.loc], 0.0f, 1.0f) : 0.0f;
}
// Your flashlight: on underwater (F turns it off), and stronger the darker it is around you
static float Daylight(const World&, float el);
static Vector3 SunNow(const World& w, float* elevation);
static float LampStrength(const World& w) {
    if (w.lampOff) return 0.0f;
    if (!w.under) { float el; SunNow(w, &el); return 0.8f * (1.0f - Daylight(w, el)); }   // above water: only in the dark
    return 0.7f + 0.3f * DepthDarkness(w) / 0.85f;
}
// Local clock time at this location (0..24): when you arrived, plus time passed, plus J / H
static float TimeOfDay(const World& w) {
    float h = fmodf(START_HOUR[w.loc] + w.clock / 3600.0f + w.timeShift, 24.0f);
    return h < 0 ? h + 24.0f : h;
}
// ---------------- SEA STATE: the wind waves and the tidal current change through the day ----------------
// Wind: an afternoon sea breeze builds the short, choppy waves (and whitecaps) and dies down at night; the long swell
// from far away hardly changes. Monterey Bay is famous for its strong afternoon sea breeze; the reef's trade winds
// pick up a little after midday; out in the Fram Strait there is almost no daily cycle.
static const float WIND_DAILY[3] = { 0.15f, 0.40f, 0.05f };   // how much stronger at the peak (and weaker at night)
static const float WIND_PEAK[3]  = { 14.0f, 15.0f, 14.0f };   // hour of the strongest wind
// Tides, from the real positions of the moon and the sun (see MoonAt / SunCoords):
//  - the moon's pull raises two bulges, so the main tide (M2) comes in twice per lunar day (every 12 h 25 min),
//    highest a fixed time after the moon passes overhead (or underfoot)
//  - the sun's pull (S2) is about half as strong: when sun and moon line up (new and full moon) they add up to big
//    spring tides; at the quarter moons they partly cancel into small neap tides
//  - when the moon is far north or south of the equator, one of the two daily tides gets bigger than the other
//    (the diurnal tide, strongest in Monterey's "mixed" tides)
// Amplitudes are rough typical values for these places, not tide tables.
static const float TIDE_M2[3]    = { 0.70f, 0.50f, 0.25f };   // m, lunar semi-diurnal
static const float TIDE_S2[3]    = { 0.30f, 0.13f, 0.08f };   // m, solar semi-diurnal
static const float TIDE_D[3]     = { 0.15f, 0.37f, 0.06f };   // m, diurnal (at the moon's largest declination)
static const float TIDE_LAG[3]   = { 2.5f, 1.0f, 3.0f };      // hours from the moon passing overhead to high water
static const float TIDE_SPEED[3] = { 0.45f, 0.10f, 0.05f };   // m/s: tidal current when the water rises / falls fastest
static const float TIDE_DIR[3]   = { 315.0f, 90.0f, 0.0f };   // compass direction of the flood (reef: NW along the shelf; Monterey: into the bay)
static Vector3 CompassToWorld(int loc, float compassDeg) {
    float az = (FACING[loc] - compassDeg) * DEG2RAD;          // world azimuth: 0 = ahead at spawn (+Z), + = left (+X)
    return { sinf(az), 0, cosf(az) };
}
static double LocalHours(const World& w) { return START_HOUR[w.loc] + w.clock / 3600.0 + w.timeShift; }   // keeps counting past midnight
static float TideHeightAt(int loc, double localHours) {       // metres above mean sea level
    double d = SiteJD(loc, localHours) - 2451545.0;
    SkyBody m = MoonCoords(d), sn = SunCoords(d);
    double Hm = HourAngle(m, d, loc), Hs = HourAngle(sn, d, loc);
    double lag = TIDE_LAG[loc];
    double decl = sin(2.0 * m.dec) / sin(2.0 * 23.44 * DEG2RAD);   // the moon's declination makes one daily tide bigger
    return (float)(TIDE_M2[loc] * cos(2.0 * Hm - 2.0 * PI * lag / 12.42) + TIDE_S2[loc] * cos(2.0 * Hs - 2.0 * PI * lag / 12.0)
                 + TIDE_D[loc] * decl * cos(Hm - 2.0 * PI * lag / 24.84));
}
static float TideNow(const World& w) {                        // tidal current: +1 = strongest flood (rising), -1 = strongest ebb
    double h = LocalHours(w);
    float rate = (TideHeightAt(w.loc, h + 0.1) - TideHeightAt(w.loc, h - 0.1)) / 0.2f;   // metres per hour
    float maxRate = 2.0f * PI / 12.42f * (TIDE_M2[w.loc] + TIDE_S2[w.loc]) + 2.0f * PI / 24.84f * TIDE_D[w.loc];
    return Clamp(rate / maxRate, -1.0f, 1.0f);
}
static Vector3 CurrentAt(const World& w, float y) {
    Vector3 c = Vector3Scale(CompassToWorld(w.loc, TIDE_DIR[w.loc]), TIDE_SPEED[w.loc] * TideNow(w));
    float depth = fmaxf(-y, 0.0f);
    c = Vector3Scale(c, 1.0f - 0.4f * SmoothStepF(0.0f, 300.0f, depth));        // tidal flow runs through the whole water column
    if (w.loc == 2) c = Vector3Add(c, Vector3Scale(CompassToWorld(2, 0.0f), 0.02f + 0.10f * expf(-depth / 600.0f)));   // + the West Spitsbergen Current, north
    return c;
}
static void UpdateSeaState(World& w) {
    float h = TimeOfDay(w);
    w.windFactor = 1.0f + WIND_DAILY[w.loc] * cosf(2.0f * PI * (h - WIND_PEAK[w.loc]) / 24.0f);
    w.waveAmp = 0.0f;
    float var = 0.0f;
    for (int i = 0; i < WAVE_COUNT; i++) {
        float t = (float)i / (WAVE_COUNT - 1);                 // 0 = long swell .. 1 = short chop
        float f = 1.0f + (w.windFactor - 1.0f) * (0.3f + 0.7f * t);
        w.waves[i] = w.baseWaves[i];
        w.waves[i].steep *= f;
        float a = w.waves[i].steep * w.waves[i].length / (2.0f * PI);
        w.waveAmp += a;
        var += 0.5f * a * a;
    }
    w.waveHs = 4.0f * sqrtf(var);                    // Hs = 4 x the standard deviation of the surface height
}
// The sun right now: direction in the world (y = up) and its height above the horizon in degrees
static Vector3 SunNow(const World& w, float* elevation = nullptr) {
    float el, compass;
    SolarPosition(w.loc, TimeOfDay(w), el, compass);
    if (elevation) *elevation = el;
    float az = (FACING[w.loc] - compass) * DEG2RAD, e = el * DEG2RAD;   // world azimuth: 0 = ahead at spawn, + = left
    return { cosf(e) * sinf(az), sinf(e), cosf(e) * cosf(az) };
}
// How much daylight there is (1 = as bright as this place's noon, 0 = night). Twilight fades over the
// sun's last degrees below the horizon.
static float Daylight(const World&, float el) {
    return SmoothStepF(-14.0f, 4.0f, el);     // full day once the sun is 4 deg up; twilight fades out by 14 deg below
}
static void SetEnvUniforms(Shader s, const World& w, Vector3 camPos) {
    const OceanEnv& e = ENVS[w.loc];
    float pol = Pollution(w.year);                         // later years: smoggy sky, murky grey-green water
    auto murk = [](Vector3 c) { float l = 0.3f * c.x + 0.59f * c.y + 0.11f * c.z; return Vector3{ l * 1.05f, l * 1.12f, l * 0.85f }; };
    float sunEl;
    Vector3 sunDir = SunNow(w, &sunEl);
    float day = Daylight(w, sunEl);
    // low sun: warm light and an orange horizon (only when it's lower than this place's noon sun)
    float dusk = SmoothStepF(15.0f, 0.0f, sunEl) * SmoothStepF(-10.0f, -2.0f, sunEl);   // orange near the horizon; deep twilight stays blue
    float sunUp = SmoothStepF(-3.0f, 3.0f, sunEl);
    Vector3 sunCol = Vector3Scale(Vector3Lerp(e.sunColor, { 1.0f, 0.55f, 0.30f }, dusk), sunUp);
    Vector3 zen = Vector3Lerp({ 0.012f, 0.018f, 0.045f }, Vector3Lerp(e.skyZenith, { 0.28f, 0.32f, 0.55f }, dusk * 0.6f), day);
    Vector3 hor = Vector3Lerp({ 0.03f, 0.04f, 0.08f }, Vector3Lerp(e.skyHorizon, { 0.98f, 0.58f, 0.36f }, dusk * 0.8f), day);
    MoonInfo moon = MoonAt(w.loc, LocalHours(w));
    float moonUp = SmoothStepF(-1.0f, 2.0f, moon.altitude);
    if (sunUp < 0.02f && moonUp > 0.0f) {                  // at night the moon lights the world: dim, cold, by how full it is
        sunDir = moon.dir;
        sunCol = Vector3Scale({ 0.60f, 0.66f, 0.80f }, 0.12f * moon.illum * SmoothStepF(-1.0f, 10.0f, moon.altitude) * (1.0f - day));
        sunUp = 0.0f;
    }
    SetU3(s, "sunDir", sunDir);
    SetU3(s, "sunColor", Vector3Lerp(sunCol, Vector3Scale({ 0.95f, 0.84f, 0.68f }, sunUp), 0.45f * pol));
    SetU3(s, "moonDir", moon.dir);
    SetU1(s, "moonOn", moonUp);
    SetU1(s, "moonIllum", moon.illum);
    SetU1(s, "moonSouth", SITE_LAT[w.loc] < 0.0f ? 1.0f : 0.0f);
    {   // the celestial sphere: tilted by the latitude, turned by the sidereal time (stars wheel round the pole)
        double dd = SiteJD(w.loc, LocalHours(w)) - 2451545.0;
        float lst = (float)(fmod(280.16 + 360.9856235 * dd + SITE_LON[w.loc], 360.0) * DEG2RAD);
        float lat = SITE_LAT[w.loc] * DEG2RAD;
        Vector3 N = CompassToWorld(w.loc, 0.0f), E = CompassToWorld(w.loc, 90.0f), U = { 0, 1, 0 };
        Vector3 ez  = Vector3Add(Vector3Scale(U, sinf(lat)), Vector3Scale(N, cosf(lat)));
        Vector3 ex0 = Vector3Subtract(Vector3Scale(U, cosf(lat)), Vector3Scale(N, sinf(lat)));
        Vector3 ey0 = Vector3Negate(E);
        SetU3(s, "starX", Vector3Add(Vector3Scale(ex0, cosf(lst)), Vector3Scale(ey0, sinf(lst))));
        SetU3(s, "starY", Vector3Subtract(Vector3Scale(ey0, cosf(lst)), Vector3Scale(ex0, sinf(lst))));
        SetU3(s, "starZ", ez);
        SetU1(s, "skyDetail", (float)g_quality);
    }
    SetU3(s, "skyZenith", Vector3Lerp(zen, Vector3Scale({ 0.50f, 0.52f, 0.54f }, day), 0.6f * pol));
    SetU3(s, "skyHorizon", Vector3Lerp(hor, Vector3Scale({ 0.74f, 0.70f, 0.62f }, day), 0.65f * pol));
    SetU1(s, "daylight", day);
    SetU1(s, "aurora", w.loc == 2 ? 1.0f - day : 0.0f);   // northern lights over the Fram Strait at night
    SetU1(s, "beaconOn", w.hasLighthouse ? 1.0f : 0.0f);
    SetU3(s, "beaconPos", w.beaconPos);
    SetU3(s, "beaconDir", BeaconBeamDir(w));
    SetU1(s, "cloudCover", Lerp(e.cloudCover, 0.75f, 0.5f * pol));
    SetU1(s, "time", w.time);
    SetU3(s, "camPos", camPos);
    SetU1(s, "fogDensity", e.fogDensity);
    float waterLight = 0.12f + 0.88f * day;                // the water is dark at night too
    SetU3(s, "waterDeep", Vector3Scale(Vector3Lerp(e.waterDeep, murk(e.waterDeep), 0.85f * pol), waterLight));
    SetU3(s, "waterSurface", Vector3Scale(Vector3Lerp(e.waterSurface, murk(e.waterSurface), 0.85f * pol), waterLight));
    SetU3(s, "absorb", Vector3Scale(e.absorbRatio, 1.0f / e.clarity));
    SetU1(s, "pollution", pol);
    SetU1(s, "bleachable", 1.0f);
    SetU1(s, "camUnder", w.under ? 1.0f : 0.0f);
    SetU1(s, "darkness", DepthDarkness(w));
    SetU1(s, "lampOn", LampStrength(w));
    SetU3(s, "lampDir", { sinf(w.yaw) * cosf(w.pitch), sinf(w.pitch), cosf(w.yaw) * cosf(w.pitch) });
    SetU3(s, "fishWag", { 0, 0, 0 });
    SetU1(s, "waveAmp", w.waveAmp);
    SetU1(s, "foamAmount", e.foam * powf(w.windFactor, 2.0f));   // more whitecaps when the breeze is up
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
static float WaterTemperature(int loc, float depth, float year) {
    if (loc == 0) return 27.4f - 0.035f * depth;                                     // warm, well-mixed tropical water
    if (loc == 1) return 4.0f + 10.0f * expf(-depth / 120.0f);                       // ~14 °C at the top, ~4 °C down in the canyon
    // Fram Strait at HG-IV, from the AWI / NPI mooring array at 78°50'N:
    //  - top ~250 m: Atlantic Water of the West Spitsbergen Current, 3.1 °C on average (Beszczynska-Möller et al. 2012)
    //  - ~2,500 m: deep water at -0.85 °C in the 2020s, up from about -0.95 °C in the 1980s (Karam et al. 2024)
    //  - in between: a smooth blend through the bottom of the Atlantic layer (0 °C at ~900 m)
    float t = depth < 250.0f ? 3.1f
            : depth < 900.0f ? Lerp(3.1f, 0.0f, SmoothStepF(250.0f, 900.0f, depth))
            : Lerp(0.0f, -0.85f, SmoothStepF(900.0f, 2500.0f, depth));
    // Through the years (relative to the mid-2020s): the upper ocean warms ~0.3 °C per decade (NOAA Arctic Report
    // Card, Arctic SST 1982-2025) and the deep water ~0.025 °C per decade (~0.1 °C since the 1980s). Before 1982 there's
    // no record, so it stays at the 1982 value; after 2025 the same trends simply carry on (not a climate model).
    float yrs = fmaxf(year, 1982.0f) - 2025.0f;
    float upper = 1.0f - SmoothStepF(250.0f, 1200.0f, depth);
    return t + yrs * (0.03f * upper + 0.0025f * (1.0f - upper));
}

// Triangle helper: raylib wants a fixed winding order, so fix it here
static void Tri2(Vector2 a, Vector2 b, Vector2 c, Color col) {
    if ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) > 0) std::swap(b, c);
    DrawTriangle(a, b, c, col);
}
// Compass rose (north always up) with an arrow showing which way you are looking. heading: 0 = N, 90 = E

// ---------------- Controls card (bottom-left): a little picture of each key or the mouse, lit while in use ----------------
static const Color CTRL_ACCENT = { 130, 210, 255, 255 };
static void DrawKeycap(float x, float y, float wdt, float hgt, const char* label, bool down, int font) {
    float depth = std::max(2.0f, hgt * 0.12f);
    Rectangle base = { x, y + depth, wdt, hgt - depth };               // the key's side, peeking out underneath
    Rectangle top  = { x, y + (down ? depth : 0.0f), wdt, hgt - depth }; // pressed keys sink down onto it
    DrawRectangleRounded(base, 0.3f, 6, Fade(BLACK, 0.55f));
    DrawRectangleRounded(top, 0.3f, 6, down ? Fade(CTRL_ACCENT, 0.9f) : Color{ 60, 72, 88, 235 });
    DrawRectangleRoundedLinesEx(top, 0.3f, 6, 1.0f, down ? WHITE : Fade(WHITE, 0.45f));
    int tw = MeasureText(label, font);
    DrawText(label, (int)(x + (wdt - tw) / 2), (int)(top.y + (top.height - font) / 2), font, down ? Color{ 15, 25, 40, 255 } : WHITE);
}
static void DrawArrowHead(Vector2 tip, Vector2 dir, float size, Color c) {   // small filled triangle pointing along dir
    Vector2 side = { -dir.y, dir.x };
    Vector2 b = Vector2Subtract(tip, Vector2Scale(dir, size));
    Vector2 p1 = Vector2Add(b, Vector2Scale(side, size * 0.6f)), p2 = Vector2Subtract(b, Vector2Scale(side, size * 0.6f));
    DrawTriangle(tip, p2, p1, c); DrawTriangle(tip, p1, p2, c);      // both windings, so it shows whichever way round
}
static void DrawMouseIcon(float cx, float cy, float wdt, float hgt, bool moving, bool wheel, bool showWheelArrows) {
    Rectangle body = { cx - wdt / 2, cy - hgt / 2, wdt, hgt };
    DrawRectangleRounded(body, 0.9f, 12, moving ? Fade(CTRL_ACCENT, 0.35f) : Color{ 60, 72, 88, 235 });
    DrawRectangleRoundedLinesEx(body, 0.9f, 12, 1.0f, moving ? WHITE : Fade(WHITE, 0.45f));
    float split = body.y + hgt * 0.42f;
    DrawLineEx({ body.x + 2, split }, { body.x + wdt - 2, split }, 1.0f, Fade(WHITE, 0.45f));   // the two buttons
    DrawLineEx({ cx, body.y + 1 }, { cx, split }, 1.0f, Fade(WHITE, 0.45f));
    Rectangle wh = { cx - wdt * 0.13f, body.y + hgt * 0.12f, wdt * 0.26f, hgt * 0.24f };       // the wheel
    DrawRectangleRounded(wh, 1.0f, 6, wheel ? CTRL_ACCENT : Fade(WHITE, 0.75f));
    float a = wdt * 0.36f;
    Color ac = moving || wheel ? CTRL_ACCENT : Fade(WHITE, 0.6f);
    if (showWheelArrows) {   // up / down beside the wheel
        DrawArrowHead({ cx + wdt * 0.5f + a * 1.3f, wh.y + wh.height * 0.5f - a * 1.5f }, { 0, -1 }, a, ac);
        DrawArrowHead({ cx + wdt * 0.5f + a * 1.3f, wh.y + wh.height * 0.5f + a * 1.5f }, { 0, 1 }, a, ac);
    } else {                 // look around: arrows on all four sides
        float gx = wdt * 0.5f + a * 1.2f, gy = hgt * 0.5f + a * 1.0f;
        DrawArrowHead({ cx - gx, cy }, { -1, 0 }, a, ac); DrawArrowHead({ cx + gx, cy }, { 1, 0 }, a, ac);
        DrawArrowHead({ cx, cy - gy }, { 0, -1 }, a, ac); DrawArrowHead({ cx, cy + gy }, { 0, 1 }, a, ac);
    }
}
static void DrawControlsCard(const World& w, int sw, int sh, int small) {
    (void)sw;
    enum Icon { IC_LOOK, IC_ZOOM, IC_WASD, IC_SHIFT, IC_SPACE, IC_CTRL, IC_BN, IC_HJ, IC_F, IC_ESC };
    struct Cell { Icon icon; const char* label; };
    static const Cell cells[10] = {
        { IC_LOOK, "Look" },  { IC_ZOOM, "Zoom" },
        { IC_WASD, "Swim" },  { IC_SHIFT, "Faster" },
        { IC_SPACE, "Rise" }, { IC_CTRL, "Dive" },
        { IC_BN, "Year" },    { IC_HJ, "Time of day" },
        { IC_F, "Flashlight" }, { IC_ESC, "Back" },
    };
    float u = small * 1.25f;                                     // one key
    int kf = std::max(9, (int)(u * 0.5f)), lf = std::max(10, (int)(small * 0.85f));
    float iconW = 2.6f * u, rowH = 1.75f * u, pad = u * 0.45f, gap = u * 0.35f;
    float colW[2] = { 0, 0 };
    for (int i = 0; i < 10; i++) colW[i % 2] = std::max(colW[i % 2], iconW + gap + (float)MeasureText(cells[i].label, lf));
    float colGap = u * 0.9f;
    float cw = pad * 2 + colW[0] + colGap + colW[1], ch = pad * 2 + rowH * 5;
    float x0 = 20.0f, y0 = sh - ch - 20.0f;
    DrawRectangleRounded({ x0, y0, cw, ch }, 0.08f, 8, Fade(BLACK, 0.4f));
    DrawRectangleRoundedLinesEx({ x0, y0, cw, ch }, 0.08f, 8, 1.0f, Fade(WHITE, 0.15f));

    Vector2 md = GetMouseDelta();
    bool looking = md.x * md.x + md.y * md.y > 0.5f, zooming = fabsf(w.fov - w.fovTarget) > 0.3f;
    for (int i = 0; i < 10; i++) {
        float cx = x0 + pad + (i % 2) * (colW[0] + colGap), cy = y0 + pad + (i / 2) * rowH;
        float mid = cy + rowH / 2, ic = cx + iconW / 2;          // centre of the icon area
        switch (cells[i].icon) {
        case IC_LOOK: DrawMouseIcon(ic, mid, u * 0.75f, u * 1.15f, looking, false, false); break;
        case IC_ZOOM: DrawMouseIcon(ic - u * 0.25f, mid, u * 0.75f, u * 1.15f, false, zooming, true); break;
        case IC_WASD: {
            float m = u * 0.78f, g = u * 0.08f, x = ic - (3 * m + 2 * g) / 2, y = mid - (2 * m + g) / 2;
            DrawKeycap(x + m + g, y, m, m, "W", IsKeyDown(KEY_W), kf);
            DrawKeycap(x, y + m + g, m, m, "A", IsKeyDown(KEY_A), kf);
            DrawKeycap(x + m + g, y + m + g, m, m, "S", IsKeyDown(KEY_S), kf);
            DrawKeycap(x + 2 * (m + g), y + m + g, m, m, "D", IsKeyDown(KEY_D), kf);
        } break;
        case IC_SHIFT: DrawKeycap(ic - u * 1.0f, mid - u / 2, u * 2.0f, u, "Shift", IsKeyDown(KEY_LEFT_SHIFT), kf); break;
        case IC_SPACE: DrawKeycap(ic - u * 1.3f, mid - u / 2, u * 2.6f, u, "Space", IsKeyDown(KEY_SPACE), kf); break;
        case IC_CTRL:  DrawKeycap(ic - u * 0.8f, mid - u / 2, u * 1.6f, u, "Ctrl", IsKeyDown(KEY_LEFT_CONTROL), kf); break;
        case IC_BN:
            DrawKeycap(ic - u * 1.05f, mid - u / 2, u, u, "B", IsKeyDown(KEY_B), kf);
            DrawKeycap(ic + u * 0.05f, mid - u / 2, u, u, "N", IsKeyDown(KEY_N), kf);
            break;
        case IC_HJ:
            DrawKeycap(ic - u * 1.05f, mid - u / 2, u, u, "H", IsKeyDown(KEY_H), kf);
            DrawKeycap(ic + u * 0.05f, mid - u / 2, u, u, "J", IsKeyDown(KEY_J), kf);
            break;
        case IC_F:   DrawKeycap(ic - u / 2, mid - u / 2, u, u, "F", IsKeyDown(KEY_F), kf); break;
        case IC_ESC: DrawKeycap(ic - u * 0.65f, mid - u / 2, u * 1.3f, u, "Esc", IsKeyDown(KEY_ESCAPE), kf); break;
        }
        DrawText(cells[i].label, (int)(cx + iconW + gap), (int)(mid - lf / 2.0f), lf, Fade(WHITE, 0.9f));
    }
}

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

// A clock in the same style as the compass: 12 at the top, an hour hand (the compass arrow's colour) and a
// thinner minute hand, the time written underneath, and a little sun or moon showing whether it's day.
static void DrawClock(float cx, float cy, float r, float hours, bool sunUp, int fontSize) {
    Vector2 c = { cx, cy };
    auto at = [&](float deg, float rad) { float a = deg * DEG2RAD; return Vector2{ cx + sinf(a) * rad, cy - cosf(a) * rad }; };
    DrawCircleV(c, r, Fade(BLACK, 0.35f));
    DrawRing(c, r - 2.0f, r, 0.0f, 360.0f, 64, Fade(WHITE, 0.85f));
    DrawRing(c, r * 0.62f, r * 0.62f + 1.0f, 0.0f, 360.0f, 48, Fade(WHITE, 0.35f));
    for (int m = 0; m < 60; m++) {                // tick marks: longer every 5 minutes, longest at 12 / 3 / 6 / 9
        if (m % 5 != 0 && r < 30.0f) continue;   // small dial: only the 5-minute ticks
        float len = (m % 15 == 0) ? 0.22f : (m % 5 == 0) ? 0.15f : 0.05f;
        DrawLineEx(at(m * 6.0f, r - 2.0f), at(m * 6.0f, r * (1.0f - len)), m % 5 == 0 ? 2.0f : 1.0f, Fade(WHITE, m % 5 == 0 ? 0.7f : 0.35f));
    }
    const char* lbl[4] = { "12", "3", "6", "9" };
    for (int i = 0; i < 4; i++) {                 // numbers just outside the ring, like the compass letters
        Vector2 p = at(i * 90.0f, r + fontSize * 0.85f);
        int tw = MeasureText(lbl[i], fontSize);
        DrawText(lbl[i], (int)(p.x - tw / 2.0f), (int)(p.y - fontSize / 2.0f), fontSize, i == 0 ? Color{ 255, 110, 90, 255 } : WHITE);
    }
    // day / night badge inside the dial
    Vector2 badge = { cx, cy + r * 0.38f };
    if (sunUp) {
        DrawCircleV(badge, r * 0.10f, Color{ 255, 210, 90, 220 });
        for (int k = 0; k < 8; k++) DrawLineEx(Vector2Add(badge, { sinf(k * PI / 4) * r * 0.14f, cosf(k * PI / 4) * r * 0.14f }),
                                               Vector2Add(badge, { sinf(k * PI / 4) * r * 0.19f, cosf(k * PI / 4) * r * 0.19f }), 1.5f, Color{ 255, 210, 90, 200 });
    } else {
        DrawCircleV(badge, r * 0.11f, Color{ 220, 230, 255, 220 });
        DrawCircleV(Vector2Add(badge, { r * 0.05f, -r * 0.03f }), r * 0.095f, Color{ 20, 25, 40, 255 });   // crescent
    }
    float minutes = fmodf(hours, 1.0f) * 60.0f;
    float hourDeg = fmodf(hours, 12.0f) * 30.0f, minDeg = minutes * 6.0f;
    Color arrow = { 150, 255, 250, 255 };
    {   // hour hand: short and wide, shaped like the compass arrow
        Vector2 tip = at(hourDeg, r * 0.55f), tail = at(hourDeg + 180.0f, r * 0.16f);
        Vector2 l = at(hourDeg - 90.0f, r * 0.10f), rr = at(hourDeg + 90.0f, r * 0.10f);
        Tri2(tip, l, c, arrow); Tri2(tip, c, rr, Shade(arrow, 0.75f));
        Tri2(c, l, tail, Fade(arrow, 0.45f)); Tri2(c, tail, rr, Fade(arrow, 0.35f));
    }
    {   // minute hand: long and thin
        Vector2 tip = at(minDeg, r * 0.86f), tail = at(minDeg + 180.0f, r * 0.18f);
        Vector2 l = at(minDeg - 90.0f, r * 0.045f), rr = at(minDeg + 90.0f, r * 0.045f);
        Tri2(tip, l, c, WHITE); Tri2(tip, c, rr, Fade(WHITE, 0.8f));
        Tri2(c, l, tail, Fade(WHITE, 0.4f)); Tri2(c, tail, rr, Fade(WHITE, 0.3f));
    }
    DrawCircleV(c, r * 0.07f, WHITE);
    int hh = (int)hours % 24, mm = (int)minutes;
    const char* t = TextFormat("%02d:%02d", hh, mm);
    int tw = MeasureText(t, fontSize);
    DrawText(t, (int)(cx - tw / 2.0f), (int)(cy + r + fontSize * 1.3f), fontSize, Fade(WHITE, 0.85f));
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

static void DrawAnimals(const World& w, Camera3D cam, OceanGfx& g) {
    float t = w.time;
    for (const Critter& c : w.turtles) {        // crawl slowly up and down the beach
        if (Vector3Distance(c.base, cam.position) > ViewDist()) continue;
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
    float pol = Pollution(w.year);
    for (const Fish& f : w.fish) {
        if (pol > 0.0f && Hash2i((int)(&f - w.fish.data()), 977) < 0.8f * powf(pol, 1.3f)) continue;   // fewer and fewer fish are left alive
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

// Floating rubbish, dead fish on the surface, sunken plastic (instanced, no swimming wiggle)
static void DrawPollution(const World& w, Camera3D cam, OceanGfx& g) {
    float pol = Pollution(w.year);
    if (pol <= 0.0f || w.trashMesh.empty()) return;
    static std::vector<Matrix> batch[TRASH_KINDS], fishBatch[64];
    for (auto& b : batch) b.clear();
    for (auto& b : fishBatch) b.clear();
    Vector3 fwd = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    float floatAmount = powf(pol, 1.1f), deadAmount = powf(pol, 1.6f), sunkAmount = powf(pol, 1.2f);
    auto onSurface = [&](const Litter& L, float sink) {
        Vector3 n;
        float y = Gerstner(w.waves, L.pos.x, L.pos.z, w.time, &n).y;
        float bobRoll = 0.15f * sinf(w.time * 1.3f + L.seed), bobPitch = 0.12f * sinf(w.time * 1.1f + L.seed * 1.7f);
        return MatrixMultiply(MatrixMultiply(MatrixRotateXYZ({ bobPitch, L.yaw, bobRoll }), MatrixScale(1, 1, 1)),
                              MatrixTranslate(L.pos.x, y - sink, L.pos.z));
    };
    auto visible = [&](Vector3 p, float range, float size) {
        Vector3 to = Vector3Subtract(p, cam.position);
        float d = Vector3Length(to);
        return d < range && Vector3DotProduct(to, fwd) > -size * 2.0f - 1.0f;
    };
    for (const Litter& L : w.floating) {
        if (!L.ok || L.rank > floatAmount || !visible(L.pos, 260.0f, L.scale)) continue;
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(L.scale, L.scale, L.scale), MatrixRotateZ(L.roll)), onSurface(L, 0.0f));
        m.m3 = 0; m.m7 = 0;
        batch[L.kind].push_back(m);
    }
    for (const Litter& L : w.deadFish) {
        if (!L.ok || L.rank > deadAmount || !visible(L.pos, 220.0f, L.scale)) continue;
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(L.scale, L.scale, L.scale), MatrixRotateZ(L.roll)), onSurface(L, L.scale * 0.04f));
        m.m3 = 0; m.m7 = 0;                                       // no tail beat: it's dead
        fishBatch[L.kind].push_back(m);
    }
    for (const Litter& L : w.sunk) {
        if (!L.ok || L.rank > sunkAmount || !visible(L.pos, 140.0f, L.scale)) continue;
        Vector3 p = L.pos;
        float sway = 0.0f;
        if (L.depthFrac >= 0.0f) {                               // bags drift and billow like jellyfish
            p.y += 0.6f * sinf(w.time * 0.35f + L.seed);
            p.x += 0.8f * sinf(w.time * 0.12f + L.seed * 3.0f);
            sway = 0.4f * sinf(w.time * 0.5f + L.seed);
        }
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(L.scale, L.scale * (L.depthFrac >= 0 ? 1.0f + 0.25f * sinf(w.time * 0.8f + L.seed) : 1.0f), L.scale),
                                  MatrixRotateXYZ({ L.roll + sway, L.yaw, 0.3f * sway })), MatrixTranslate(p.x, p.y, p.z));
        m.m3 = 0; m.m7 = 0;
        batch[L.kind].push_back(m);
    }
    for (int k = 0; k < TRASH_KINDS; k++)
        if (!batch[k].empty()) DrawMeshInstanced(w.trashMesh[k], g.fishMat, batch[k].data(), (int)batch[k].size());
    // dead monsters floating belly-up: they start washing up in the 2050s, and by 2100 they're all there
    float carcassAmount = SmoothStepF(0.55f, 0.97f, pol);
    if (w.monBody.vertexCount > 0)
        for (const Litter& L : w.deadMonsters) {
            if (!L.ok || L.rank > carcassAmount || !visible(L.pos, 900.0f, 15.0f * L.scale)) continue;
            Vector3 n;
            float y = Gerstner(w.waves, L.pos.x, L.pos.z, w.time, &n).y;
            float roll = L.roll + 0.06f * sinf(w.time * 0.7f + L.seed), yaw = L.yaw + 0.03f * sinf(w.time * 0.2f + L.seed);
            Vector3 fwdM = { sinf(yaw), 0.03f * sinf(w.time * 0.5f + L.seed), cosf(yaw) }, rightM = { cosf(yaw), 0, -sinf(yaw) };
            MonsterPose P;
            P.scale = L.scale;
            P.fwd = fwdM;
            P.up = Vector3Add(Vector3Scale(rightM, sinf(roll)), { 0, cosf(roll), 0 });
            P.pos = { L.pos.x, y + L.scale * (1.9f + 1.4f * cosf(roll)), L.pos.z };   // bloated: floats high, belly and teeth up out of the water
            P.jaw = 0.45f;                                                             // jaw hanging open
            P.tail = 0.12f * sinf(w.time * 0.4f + L.seed);
            Matrix body, upper, lower, tail;
            MonsterParts(P, body, upper, lower, tail);
            DrawMesh(w.monBody, g.worldMat, body);  DrawMesh(w.monUpper, g.worldMat, upper);
            DrawMesh(w.monLower, g.worldMat, lower); DrawMesh(w.monTail, g.worldMat, tail);
        }
    for (int sp = 0; sp < FISH_SPECIES && sp < 64; sp++)
        if (!fishBatch[sp].empty()) DrawMeshInstanced(w.fishMesh[sp], g.fishMat, fishBatch[sp].data(), (int)fishBatch[sp].size());
}

// The lighthouse rock and tower, the orcas and the penguins
static void DrawFramExtras(const World& w, Camera3D cam, OceanGfx& g) {
    if (!w.hasLighthouse) return;
    DrawMesh(w.isletMesh, g.worldMat, MatrixTranslate(w.isletPos.x, 0, w.isletPos.z));
    DrawMesh(w.towerMesh, g.worldMat, MatrixTranslate(w.isletPos.x, 0, w.isletPos.z));
    int nOrca = OrcaCount(w.year), oi = -1;
    for (const Orca& o : w.orcas) {
        if (++oi >= nOrca) break;
        if (Vector3Distance(o.pos, cam.position) > 900.0f) continue;
        float yaw = atan2f(o.vel.x, o.vel.z), hs = sqrtf(o.vel.x * o.vel.x + o.vel.z * o.vel.z);
        float pitch = atan2f(o.vel.y, fmaxf(hs, 0.1f)) + 0.04f * sinf(o.phase);
        Matrix body = MatrixMultiply(MatrixMultiply(MatrixRotateX(-pitch), MatrixRotateY(yaw)), MatrixTranslate(o.pos.x, o.pos.y, o.pos.z));
        DrawMesh(w.orcaBody, g.worldMat, body);
        Matrix fl = MatrixMultiply(MatrixMultiply(MatrixRotateX(0.38f * sinf(o.phase)), MatrixTranslate(0, 0, -3.4f)), body);
        DrawMesh(w.orcaFlukes, g.worldMat, fl);
    }
    // swimming penguins follow a point that circles you, a few metres down
    float sa = w.time * 0.22f;
    Vector3 sc = { w.pos.x + cosf(sa) * 16.0f, Clamp(w.pos.y, -60.0f, -2.5f), w.pos.z + sinf(sa) * 16.0f };
    Vector3 sdir = { -sinf(sa), 0, cosf(sa) };
    float syaw = atan2f(sdir.x, sdir.z);
    Matrix lying = MatrixMultiply(MatrixRotateZ(PI / 2), MatrixTranslate(0, 0.17f, 0));   // a dead penguin, on its side
    for (const Penguin& p : w.penguins) {
        Matrix m;
        int fate = PenguinFate(w.year, p.seed);
        if (fate == 2) continue;
        if (p.floe >= 0) {
            const Floe& f = w.floes[p.floe];
            float fs = FloeScaleOf(w.year, p.floe, f.scale);
            if (fs <= 0.0f) continue;                                  // its floe has melted
            float y = Gerstner(w.waves, f.x, f.z, w.time, nullptr).y;
            float k = fs / f.scale;
            Vector3 pos = { f.x + p.at.x * k, y + p.at.y, f.z + p.at.z * k };
            if (Vector3Distance(pos, cam.position) > 600.0f) continue;
            if (fate == 1) m = MatrixMultiply(MatrixMultiply(lying, MatrixRotateY(p.yaw)), MatrixTranslate(pos.x, pos.y, pos.z));
            else {
                float waddle = p.walker ? 0.08f * sinf(w.time * 7.0f + p.seed) : 0.02f * sinf(w.time * 1.5f + p.seed);
                m = MatrixMultiply(MatrixMultiply(MatrixRotateZ(waddle), MatrixRotateY(p.yaw)), MatrixTranslate(pos.x, pos.y, pos.z));
            }
        } else if (p.berg >= 0) {
            const BergShape& b = w.bergShape[p.berg];
            float sc = BergScaleOf(w.year, b);
            if (sc <= 0.0f) continue;                                  // its iceberg has melted away
            Vector3 pos = Vector3Add(b.pos, Vector3Scale(p.at, sc));
            if (Vector3Distance(pos, cam.position) > 900.0f) continue;
            m = MatrixMultiply(fate == 1 ? MatrixMultiply(lying, MatrixRotateY(p.yaw)) : MatrixRotateY(p.yaw), MatrixTranslate(pos.x, pos.y, pos.z));
        } else if (fate == 1) {                                        // dead swimmers float belly-up near where you start
            Vector3 pos = { p.at.x * 4.0f, 0, 40.0f + p.at.z * 4.0f };
            pos.y = Gerstner(w.waves, pos.x, pos.z, w.time, nullptr).y - 0.05f;
            if (Vector3Distance(pos, cam.position) > 600.0f) continue;
            m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixTranslate(0, -0.45f, 0), MatrixRotateX(-PI / 2)), MatrixRotateY(p.yaw + p.seed)),
                               MatrixTranslate(pos.x, pos.y, pos.z));
        } else {
            Vector3 pos = Vector3Add(sc, { p.at.x + 0.6f * sinf(w.time * 1.3f + p.seed), p.at.y + 0.5f * sinf(w.time * 2.1f + p.seed), p.at.z });
            if (pos.y > -0.6f) pos.y = -0.6f;
            m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixTranslate(0, -0.45f, 0), MatrixRotateX(PI / 2)),
                               MatrixRotateY(syaw + 0.15f * sinf(w.time * 1.7f + p.seed))), MatrixTranslate(pos.x, pos.y, pos.z));
        }
        DrawMesh(w.penguinMesh, g.worldMat, m);
    }
}
// The lighthouse beams: two long cones of light sweeping round, and the blazing lamp itself
static void DrawLighthouseBeams(const World& w, Camera3D cam, OceanGfx& g) {
    if (!w.hasLighthouse) return;
    Vector3 L = w.beaconPos, d = BeaconBeamDir(w);
    rlDrawRenderBatchActive(); rlDisableDepthMask(); rlDisableBackfaceCulling();
    BeginBlendMode(BLEND_ADDITIVE);
    for (int b = 0; b < 2; b++) {
        Vector3 axis = b == 0 ? d : Vector3{ -d.x, d.y, -d.z };
        Vector3 u = Vector3Normalize(Vector3CrossProduct(axis, UP)), v = Vector3CrossProduct(u, axis);
        for (int layer = 0; layer < 2; layer++) {                  // a soft wide cone and a bright narrow core
            float len = layer == 0 ? 2600.0f : 1800.0f, half = layer == 0 ? 0.065f : 0.022f;
            unsigned char a0 = layer == 0 ? 90 : 200;
            const int N = 16;
            rlBegin(RL_TRIANGLES);
            for (int k = 0; k < N; k++) {
                float t0 = 2 * PI * k / N, t1 = 2 * PI * (k + 1) / N;
                Vector3 e = Vector3Add(L, Vector3Scale(axis, len));
                Vector3 p0 = Vector3Add(e, Vector3Add(Vector3Scale(u, cosf(t0) * len * half), Vector3Scale(v, sinf(t0) * len * half)));
                Vector3 p1 = Vector3Add(e, Vector3Add(Vector3Scale(u, cosf(t1) * len * half), Vector3Scale(v, sinf(t1) * len * half)));
                rlColor4ub(255, 240, 200, a0); rlVertex3f(L.x, L.y, L.z);
                rlColor4ub(255, 230, 180, 0);  rlVertex3f(p0.x, p0.y, p0.z);
                rlColor4ub(255, 230, 180, 0);  rlVertex3f(p1.x, p1.y, p1.z);
            }
            rlEnd();
        }
    }
    float flash = BeaconFlash(w, cam.position);
    DrawBillboard(cam, g.dot, L, 14.0f + 220.0f * flash, Fade({ 255, 245, 215, 255 }, 1.0f));
    DrawBillboard(cam, g.dot, L, 5.0f, WHITE);
    EndBlendMode();
    rlDrawRenderBatchActive(); rlEnableBackfaceCulling(); rlEnableDepthMask();
}

// Draws the lurking monsters and the one in the middle of a jumpscare, plus the glow of their eyes and lures
static void DrawMonsters(const World& w, Camera3D cam, OceanGfx& g) {
    if (w.monBody.vertexCount == 0 || !w.under) return;
    std::vector<MonsterPose> poses;
    for (const Lurker& L : w.lurkers)
        if (Vector3Distance(L.pos, cam.position) < 600.0f)
            poses.push_back({ L.pos, L.fwd, { 0, 1, 0 }, 0.25f + 0.1f * sinf(w.time * 0.7f + L.seed), 0.3f * sinf(w.time * 2.0f + L.seed), 1.0f });
    if (w.scareT >= 0.0f) poses.push_back(w.scarePose);
    struct Glow { Vector3 p; float size; Color c; };
    std::vector<Glow> glows;
    for (const MonsterPose& P : poses) {
        Matrix body, upper, lower, tail;
        MonsterParts(P, body, upper, lower, tail);
        DrawMesh(w.monBody, g.worldMat, body);
        DrawMesh(w.monUpper, g.worldMat, upper);
        DrawMesh(w.monLower, g.worldMat, lower);
        DrawMesh(w.monTail, g.worldMat, tail);
        float pulse = 0.75f + 0.25f * sinf(w.time * 3.0f + P.pos.x);
        glows.push_back({ Vector3Transform({ 0, 3.05f, 6.4f }, upper), 3.2f * P.scale * pulse, { 255, 90, 80, 255 } });   // the lure
        glows.push_back({ Vector3Transform({ 0, 3.05f, 6.4f }, upper), 1.0f * P.scale, { 255, 220, 210, 255 } });
        for (int sgn = -1; sgn <= 1; sgn += 2)                                                                              // eyes
            glows.push_back({ Vector3Transform({ sgn * 1.45f, 0.75f, 0.85f }, upper), 0.9f * P.scale, { 255, 40, 30, 255 } });
    }
    rlDrawRenderBatchActive(); rlDisableDepthMask();
    BeginBlendMode(BLEND_ADDITIVE);
    for (const Glow& gl : glows) {
        float d = Vector3Distance(gl.p, cam.position);
        float a = Clamp(expf(-d / 140.0f) * 1.1f, 0.0f, 1.0f);    // visible from a long way off in the dark, fading with distance
        if (a > 0.01f) DrawBillboard(cam, g.dot, gl.p, gl.size, Fade(gl.c, a));
    }
    EndBlendMode();
    rlDrawRenderBatchActive(); rlEnableDepthMask();
}

// ---------------- Conditions card (top-left): every reading with a little picture ----------------
static const Color ICON_BODY = { 60, 72, 88, 235 };
static Color TempColor(float c) { float t = Clamp((c + 2.0f) / 32.0f, 0.0f, 1.0f); return ColorFromHSV(215.0f * (1.0f - t), 0.7f, 0.95f); }
static void DrawThermometer(float cx, float cy, float h, float tempC, bool air) {
    float tw = h * 0.24f, br = h * 0.19f, top = cy - h / 2, bulbY = cy + h / 2 - br;
    Color col = TempColor(tempC), edge = Fade(WHITE, 0.45f);
    DrawRectangleRounded({ cx - tw / 2, top, tw, bulbY - top }, 1.0f, 6, ICON_BODY);
    DrawRectangleRoundedLinesEx({ cx - tw / 2, top, tw, bulbY - top }, 1.0f, 6, 1.0f, edge);
    DrawCircleV({ cx, bulbY }, br, ICON_BODY);
    DrawCircleLinesV({ cx, bulbY }, br, edge);
    float f = Clamp((tempC + 5.0f) / 40.0f, 0.06f, 1.0f);                // -5 .. 35 C fills the tube
    float fillTop = bulbY - (bulbY - top - tw * 0.35f) * f;
    DrawRectangleRounded({ cx - tw * 0.22f, fillTop, tw * 0.44f, bulbY - fillTop }, 1.0f, 4, col);
    DrawCircleV({ cx, bulbY }, br * 0.68f, col);
    for (int i = 1; i <= 3; i++) { float y = top + (bulbY - top) * i / 4.0f; DrawLineEx({ cx + tw / 2 + 1, y }, { cx + tw / 2 + h * 0.1f, y }, 1.0f, edge); }
    float sx = cx - tw / 2 - h * 0.28f;                                     // what it's measuring, on the left
    if (air) {   // wind
        for (int i = 0; i < 3; i++) { float y = cy - h * 0.25f + i * h * 0.17f, len = h * (i == 1 ? 0.26f : 0.18f);
            DrawLineEx({ sx - len / 2, y }, { sx + len / 2, y }, 1.5f, Fade(WHITE, 0.7f)); }
    } else {     // a drop of water
        float r = h * 0.11f, dy = cy + h * 0.05f;
        DrawCircleV({ sx, dy }, r, Color{ 110, 180, 235, 255 });
        Tri2({ sx, dy - r * 2.3f }, { sx - r * 0.95f, dy - r * 0.3f }, { sx + r * 0.95f, dy - r * 0.3f }, Color{ 110, 180, 235, 255 });
    }
}
static void DrawDepthGauge(float cx, float cy, float h, float frac, bool under) {   // surface at the top, seafloor at the bottom
    float bw = h * 0.28f;
    Rectangle bar = { cx - bw / 2, cy - h / 2, bw, h };
    DrawRectangleGradientV((int)bar.x, (int)bar.y, (int)bar.width, (int)bar.height, Color{ 90, 190, 235, 255 }, Color{ 5, 15, 45, 255 });
    DrawRectangle((int)bar.x, (int)(bar.y + h - 3), (int)bw, 3, Color{ 150, 120, 80, 255 });   // the seafloor
    DrawRectangleLinesEx(bar, 1.0f, Fade(WHITE, 0.45f));
    float y = bar.y + h * Clamp(frac, 0.0f, 1.0f);
    DrawLineEx({ bar.x - 2, y }, { bar.x + bw + 2, y }, 2.0f, under ? CTRL_ACCENT : WHITE);
    Tri2({ bar.x - 3, y }, { bar.x - h * 0.2f, y - h * 0.1f }, { bar.x - h * 0.2f, y + h * 0.1f }, under ? CTRL_ACCENT : WHITE);
}
static void DrawSeafloorIcon(float cx, float cy, float h) {
    float gy = cy + h * 0.3f, wdt = h * 0.9f;
    DrawLineEx({ cx, cy - h * 0.45f }, { cx, gy - h * 0.22f }, 2.0f, Fade(WHITE, 0.75f));          // down to the floor
    DrawArrowHead({ cx, gy - h * 0.1f }, { 0, 1 }, h * 0.14f, Fade(WHITE, 0.75f));
    for (int i = 0; i < 5; i++) {                                                               // bumpy sand
        float x = cx - wdt / 2 + wdt * i / 4.0f;
        DrawCircleV({ x, gy + h * 0.06f }, h * 0.1f + (i % 2) * h * 0.04f, Color{ 150, 120, 80, 255 });
    }
    DrawRectangle((int)(cx - wdt / 2 - h * 0.08f), (int)(gy + h * 0.06f), (int)(wdt + h * 0.16f), (int)(h * 0.12f), Color{ 150, 120, 80, 255 });
}
static void DrawFishIcon(float cx, float cy, float h, float health) {
    Color c = ColorLerp(Color{ 130, 135, 140, 255 }, Color{ 255, 170, 70, 255 }, health);   // goes grey as the sea gets dirtier
    float rx = h * 0.36f, ry = h * 0.2f;
    Tri2({ cx + rx * 0.7f, cy }, { cx + rx * 1.45f, cy - ry * 1.1f }, { cx + rx * 1.45f, cy + ry * 1.1f }, c);   // tail
    DrawEllipse((int)(cx - rx * 0.2f), (int)cy, rx, ry, c);
    DrawCircleV({ cx - rx * 0.75f, cy - ry * 0.25f }, h * 0.045f, Color{ 15, 25, 40, 255 });
}
static void DrawTideIcon(float cx, float cy, float h, float level, float flow) {   // level -1 .. 1, flow > 0 rising
    float bw = h * 0.5f;
    Rectangle box = { cx - bw / 2 - h * 0.12f, cy - h / 2, bw, h };
    float wy = box.y + box.height * (0.5f - 0.42f * Clamp(level, -1.0f, 1.0f));
    DrawRectangle((int)box.x, (int)wy, (int)box.width, (int)(box.y + box.height - wy), Color{ 60, 140, 200, 255 });
    DrawRectangleLinesEx(box, 1.0f, Fade(WHITE, 0.45f));
    for (int i = 1; i < 4; i++) { float y = box.y + box.height * i / 4.0f; DrawLineEx({ box.x, y }, { box.x + bw * 0.3f, y }, 1.0f, Fade(WHITE, 0.45f)); }
    float ax = box.x + bw + h * 0.25f, a = h * 0.17f;
    Color up = flow > 0.15f ? CTRL_ACCENT : Fade(WHITE, 0.25f), dn = flow < -0.15f ? CTRL_ACCENT : Fade(WHITE, 0.25f);
    DrawArrowHead({ ax, cy - h * 0.38f }, { 0, -1 }, a, up);
    DrawArrowHead({ ax, cy + h * 0.38f }, { 0, 1 }, a, dn);
}
static void DrawCurrentIcon(float cx, float cy, float h, float screenAngleDeg, float strength) {   // 0 = straight ahead of you
    float r = h * 0.45f;
    DrawCircleV({ cx, cy }, r, ICON_BODY);
    DrawCircleLinesV({ cx, cy }, r, Fade(WHITE, 0.45f));
    DrawLineEx({ cx, cy - r }, { cx, cy - r + h * 0.1f }, 2.0f, Fade(WHITE, 0.6f));          // tick = the way you're facing
    float a = screenAngleDeg * DEG2RAD;
    Vector2 d = { sinf(a), -cosf(a) };
    float len = r * (0.45f + 0.45f * Clamp(strength, 0.0f, 1.0f));
    Vector2 tip = { cx + d.x * len, cy + d.y * len }, tail = { cx - d.x * len * 0.7f, cy - d.y * len * 0.7f };
    DrawLineEx(tail, tip, 2.0f, CTRL_ACCENT);
    DrawArrowHead({ tip.x + d.x * 2, tip.y + d.y * 2 }, d, h * 0.16f, CTRL_ACCENT);
}
static void DrawWavesIcon(float cx, float cy, float h, float hs) {
    float amp = h * 0.08f * Clamp(0.4f + hs / 1.5f, 0.4f, 2.0f), wdt = h * 0.95f;
    for (int row = 0; row < 2; row++) {
        float by = cy - h * 0.15f + row * h * 0.32f;
        Vector2 prev = { 0, 0 };
        for (int i = 0; i <= 16; i++) {
            float t = i / 16.0f;
            Vector2 p = { cx - wdt / 2 + wdt * t, by - amp * sinf(t * 2.0f * PI * 1.5f + row * 1.2f) };
            if (i > 0) DrawLineEx(prev, p, 2.0f, row == 0 ? Color{ 140, 205, 245, 255 } : Color{ 70, 140, 200, 255 });
            prev = p;
        }
    }
}
static void DrawIcebergIcon(float cx, float cy, float h, float frac) {
    float s = 0.35f + 0.65f * sqrtf(Clamp(frac, 0.0f, 1.0f)), wy = cy + h * 0.1f, wdt = h * 0.5f * s;
    DrawRectangle((int)(cx - h * 0.5f), (int)wy, (int)h, (int)(h * 0.4f), Color{ 40, 90, 140, 200 });       // sea
    Vector2 top[5] = { { cx - wdt, wy }, { cx - wdt * 0.45f, wy - h * 0.38f * s }, { cx + wdt * 0.1f, wy - h * 0.5f * s }, { cx + wdt * 0.6f, wy - h * 0.22f * s }, { cx + wdt, wy } };
    for (int i = 1; i < 4; i++) Tri2(top[0], top[i], top[i + 1], Color{ 235, 245, 250, 255 });
    Tri2({ cx - wdt * 1.1f, wy }, { cx + wdt * 1.1f, wy }, { cx + wdt * 0.2f, wy + h * 0.36f * s }, Color{ 150, 200, 225, 200 });   // most of it hides underwater
    DrawLineEx({ cx - h * 0.5f, wy }, { cx + h * 0.5f, wy }, 1.0f, Fade(WHITE, 0.5f));
}
static void DrawMoonPhaseIcon(float cx, float cy, float r, float phase, bool south) {   // lit part drawn line by line
    DrawCircleV({ cx, cy }, r, Color{ 38, 44, 58, 255 });
    float k = cosf(2.0f * PI * phase);
    int ri = (int)ceilf(r);
    for (int yi = -ri; yi <= ri; yi++) {
        float y = (float)yi + 0.5f;
        if (fabsf(y) > r) continue;
        float hw = sqrtf(r * r - y * y), a, b;
        if (phase < 0.5f) { a = hw * k; b = hw; } else { a = -hw; b = -hw * k; }   // waxing: right side lit (northern sky)
        if (south) { float t = a; a = -b; b = -t; }                             // and the other way round down south
        if (b > a) DrawRectangleRec({ cx + a, cy + y - 0.5f, b - a, 1.0f }, Color{ 235, 233, 222, 255 });
    }
    DrawCircleLinesV({ cx, cy }, r, Fade(WHITE, 0.35f));
}

static void DrawInfoCard(const World& w, const char* name, float x0, float y0, int small, int big) {
    float seabed = LocationHeight(w.loc, w.pos.x, w.pos.z), floorDepth = fmaxf(-seabed, 1.0f);
    float depthNow = w.under ? fmaxf(-w.pos.y, 0.0f) : 0.0f;
    float waterT = WaterTemperature(w.loc, depthNow, w.year), airT = AIR_TEMP[w.loc];
    float health = 1.0f - 0.8f * powf(Pollution(w.year), 1.3f);
    Vector3 c = CurrentAt(w, w.under ? w.pos.y : 0.0f);
    float spd = sqrtf(c.x * c.x + c.z * c.z);
    float curCompass = fmodf(FACING[w.loc] - atan2f(c.x, c.z) * RAD2DEG + 720.0f, 360.0f);
    float heading = FACING[w.loc] - w.yaw * RAD2DEG;
    static const char* DIRS[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    float flow = TideNow(w), height = TideHeightAt(w.loc, LocalHours(w));
    float amp = TIDE_M2[w.loc] + TIDE_S2[w.loc] + TIDE_D[w.loc];
    MoonInfo mi = MoonAt(w.loc, LocalHours(w));
    float spring = cosf(4.0f * PI * mi.phase);
    std::string phaseName = MoonPhaseName(mi.phase);
    phaseName[0] = (char)toupper(phaseName[0]);
    bool south = SITE_LAT[w.loc] < 0.0f;

    std::vector<std::vector<InfoCell>> rows = {
        { { IC_DEPTH, "Depth", w.under ? FormatMetres(-w.pos.y) : "At the surface" },
          { IC_FLOOR, w.under ? "Seafloor below you" : "Seafloor below the surface", FormatMetres(fmaxf(w.under ? w.pos.y - seabed : -seabed, 0.0f)) } },
        { { IC_WATER, "Water", TextFormat("%.1f°C", waterT) }, { IC_AIR, "Air", TextFormat("%.0f°C", airT) } },
        { { IC_TIDE, "Tide", TextFormat("%+.2f m, %s", height, fabsf(flow) < 0.15f ? "turning" : flow > 0 ? "rising" : "falling") },
          { IC_CURRENT, "Current", TextFormat("%.2f m/s toward %s", spd, DIRS[(int)roundf(curCompass / 45.0f) % 8]) } },
        { { IC_WAVES, "Waves", TextFormat("%.1f m", w.waveHs) }, { IC_FISH, "Active fish", TextFormat("%d", (int)(w.fish.size() * health)) } },
    };
    if (w.loc == 2) rows.push_back({ { IC_ICE, "Sea ice (October)", TextFormat("%d%% of the 1981-2010 average", (int)roundf(SeaIceFraction(w.year) * 100.0f)) } });
    rows.push_back({ { IC_MOON, "Moon", phaseName + (spring > 0.5f ? ", spring tides" : spring < -0.5f ? ", neap tides" : "") } });

    float u = small * 1.25f;
    int lf = std::max(10, (int)(small * 0.78f)), vf = small;
    float iconW = 1.5f * u, gap = u * 0.35f, pad = u * 0.5f, colGap = u * 0.9f;
    float rowH = std::max(1.45f * u, (float)(lf + vf + 8)), stripH = u * 1.0f;
    auto cellW = [&](const InfoCell& ce) { return iconW + gap + (float)std::max(MeasureText(ce.label.c_str(), lf), MeasureText(ce.value.c_str(), vf)); };
    float col0 = 0, col1 = 0, single = (float)MeasureText(name, big);
    for (auto& r : rows) {
        if (r.size() == 2) { col0 = std::max(col0, cellW(r[0])); col1 = std::max(col1, cellW(r[1])); }
        else single = std::max(single, cellW(r[0]));
    }
    float stripW = 8 * u * 0.85f;
    float innerW = std::max({ col0 + colGap + col1, single, stripW });
    float headH = big + u * 0.35f;
    float cw = pad * 2 + innerW, ch = pad * 2 + headH + rowH * rows.size() + stripH;
    DrawRectangleRounded({ x0, y0, cw, ch }, 0.06f, 8, Fade(BLACK, 0.4f));
    DrawRectangleRoundedLinesEx({ x0, y0, cw, ch }, 0.06f, 8, 1.0f, Fade(WHITE, 0.15f));
    DrawText(name, (int)(x0 + pad), (int)(y0 + pad), big, WHITE);

    float y = y0 + pad + headH;
    for (auto& r : rows) {
        for (size_t k = 0; k < r.size(); k++) {
            const InfoCell& ce = r[k];
            float cx = x0 + pad + (k == 1 ? col0 + colGap : 0.0f), mid = y + rowH / 2, ic = cx + iconW / 2, ih = rowH * 0.78f;
            switch (ce.icon) {
            case IC_DEPTH:   DrawDepthGauge(ic + u * 0.1f, mid, ih, depthNow / floorDepth, w.under); break;
            case IC_FLOOR:   DrawSeafloorIcon(ic, mid, ih); break;
            case IC_WATER:   DrawThermometer(ic + u * 0.15f, mid, ih, waterT, false); break;
            case IC_AIR:     DrawThermometer(ic + u * 0.15f, mid, ih, airT, true); break;
            case IC_TIDE:    DrawTideIcon(ic, mid, ih, height / amp, flow); break;
            case IC_CURRENT: DrawCurrentIcon(ic, mid, ih, curCompass - heading, spd / 0.5f); break;
            case IC_WAVES:   DrawWavesIcon(ic, mid, ih, w.waveHs); break;
            case IC_FISH:    DrawFishIcon(ic - u * 0.1f, mid, ih, health); break;
            case IC_ICE:     DrawIcebergIcon(ic, mid, ih, SeaIceFraction(w.year)); break;
            case IC_MOON:    DrawMoonPhaseIcon(ic, mid, ih * 0.42f, mi.phase, south); break;
            }
            float tx = cx + iconW + gap, ty = mid - (lf + vf + 3) / 2.0f;
            DrawText(ce.label.c_str(), (int)tx, (int)ty, lf, Fade(WHITE, 0.55f));
            DrawText(ce.value.c_str(), (int)tx, (int)(ty + lf + 3), vf, WHITE);
        }
        y += rowH;
    }
    // the moon's whole cycle, with where we are in it
    float sp = u * 0.85f, sx = x0 + pad + sp / 2, sy = y + stripH * 0.4f, rr = u * 0.28f;
    int nowIdx = (int)floorf(fmodf(mi.phase * 8.0f + 0.5f, 8.0f));
    for (int i = 0; i < 8; i++) {
        float mx = sx + i * sp;
        if (i == nowIdx) DrawCircleV({ mx, sy }, rr + 3.0f, Fade(CTRL_ACCENT, 0.9f));
        DrawMoonPhaseIcon(mx, sy, rr, i / 8.0f, south);
    }
    float mk = sx + fmodf(mi.phase * 8.0f + 0.0f, 8.0f) * sp;                 // exact spot, between the icons
    Tri2({ mk, sy + rr + 5 }, { mk - u * 0.14f, sy + rr + 5 + u * 0.2f }, { mk + u * 0.14f, sy + rr + 5 + u * 0.2f }, CTRL_ACCENT);
}

void DrawOcean(const World& w, Camera3D cam, OceanGfx& g, int sw, int sh) {
    const OceanEnv& e = ENVS[w.loc];
    ClearBackground(ToColor(e.waterDeep));

    SetEnvUniforms(g.sky, w, cam.position);
    SetEnvUniforms(g.world, w, cam.position);
    SetEnvUniforms(g.fish, w, cam.position);
    SetU1(g.fish, "bleachable", 0.0f);          // fish and plastic keep their colours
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
        DrawSeabed(w, cam, aspect, g);
        DrawAnimals(w, cam, g);
        DrawMonsters(w, cam, g);
        DrawPollution(w, cam, g);
        DrawFramExtras(w, cam, g);
        for (size_t i = 0; i < w.bergs.size(); i++)
        {
            float sc = BergScaleOf(w.year, w.bergShape[i]);        // melting as the water warms
            if (sc > 0.0f) DrawMesh(w.bergs[i], g.worldMat, MatrixMultiply(MatrixScale(sc, sc, sc), MatrixTranslate(w.bergShape[i].pos.x, 0, w.bergShape[i].pos.z)));
        }
        for (size_t fi = 0; fi < w.floes.size(); fi++) {
            const Floe& f = w.floes[fi];
            float fs = FloeScaleOf(w.year, (int)fi, f.scale);     // less sea ice every decade
            if (fs <= 0.0f) continue;
            float y = Gerstner(w.waves, f.x, f.z, w.time, nullptr).y;
            Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(fs, 1, fs), MatrixRotateY(f.rot * DEG2RAD)),
                                      MatrixTranslate(f.x, y, f.z));
            DrawMesh(w.floeMesh, g.worldMat, m);
        }
        rlEnableBackfaceCulling();
        DrawLighthouseBeams(w, cam, g);

        auto drawPlankton = [&]() {   // particles and bubbles in the water
            rlDrawRenderBatchActive(); rlDisableDepthMask();
            BeginBlendMode(BLEND_ADDITIVE);
            float lit = 1.0f - DepthDarkness(w), lamp = LampStrength(w);
            Vector3 fwdCam = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
            for (const Particle& p : w.plankton) {
                float dist = Vector3Distance(p.p, cam.position);
                float a = (w.under ? 0.6f : expf(p.p.y / 12.0f) * 0.8f) * (1.0f - Clamp(dist / 42.0f, 0.0f, 1.0f));
                if (w.under) {                           // specks your flashlight catches stay bright
                    float inBeam = SmoothStepF(0.62f, 0.95f, Vector3DotProduct(Vector3Scale(Vector3Subtract(p.p, cam.position), 1.0f / fmaxf(dist, 0.01f)), fwdCam));
                    a *= Clamp(lit + lamp * 3.0f * inBeam * expf(-dist * 0.01f), 0.0f, 1.0f);
                }
                if (a > 0.01f) DrawBillboard(cam, g.dot, p.p, p.size, Fade(e.planktonTint, a));
            }
            for (const Particle& p : w.bubbles)
                DrawBillboard(cam, g.dot, p.p, p.size * 2.5f, Fade({ 220, 245, 255, 255 }, 0.55f * (w.under ? fmaxf(lit, 0.35f) : 1.0f)));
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
        if (w.under && Pollution(w.year) > 0.0f) {      // microplastics: coloured specks drifting all around you
            static const Color MICRO_COL[7] = { { 230, 60, 60, 255 }, { 60, 120, 235, 255 }, { 245, 245, 245, 255 }, { 70, 195, 95, 255 },
                                                { 248, 205, 50, 255 }, { 245, 125, 40, 255 }, { 205, 95, 210, 255 } };
            float amount = powf(Pollution(w.year), 1.1f), lit = 1.0f - DepthDarkness(w), lamp = LampStrength(w);
            Vector3 fwdCam = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
            rlDrawRenderBatchActive(); rlDisableDepthMask();
            BeginBlendMode(BLEND_ALPHA);
            for (const Particle& p : w.micro) {
                if (p.life > amount) continue;
                Vector3 to = Vector3Subtract(p.p, cam.position);
                float dist = Vector3Length(to);
                if (dist > MICRO_HALF || Vector3DotProduct(to, fwdCam) < 0.0f) continue;
                float inBeam = SmoothStepF(0.62f, 0.95f, Vector3DotProduct(to, fwdCam) / fmaxf(dist, 0.01f));
                float a = 0.9f * (1.0f - dist / MICRO_HALF) * Clamp(lit + lamp * 3.0f * inBeam * expf(-dist * 0.01f), 0.0f, 1.0f);
                if (a > 0.02f) DrawBillboard(cam, g.dot, p.p, p.size * 2.0f, Fade(MICRO_COL[(int)p.maxLife % 7], a));
            }
            EndBlendMode();
            rlDrawRenderBatchActive(); rlEnableDepthMask();
        }

        if (w.under) {                // shafts of sunlight
            float shaftEl;
            Vector3 sunNow = SunNow(w, &shaftEl);
            if (sunNow.y < 0.05f) sunNow = Vector3Normalize({ sunNow.x, 0.05f, sunNow.z });
            Vector3 down = RefractV(Vector3Negate(sunNow), UP, 1.0f / 1.333f);
            Vector3 rayUp = Vector3Normalize(Vector3Negate(down));
            float strength = expf(-fmaxf(-cam.position.y, 0.0f) / 25.0f) * (1.0f - DepthDarkness(w)) * Daylight(w, shaftEl);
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

    // ---- The lighthouse beam sweeping across you: a blinding flash ----
    if (w.hasLighthouse && !w.under) {
        float f = BeaconFlash(w, cam.position);
        if (f > 0.01f) DrawRectangle(0, 0, sw, sh, Fade({ 255, 248, 225, 255 }, 0.7f * f));
    }
    // ---- Jumpscare: dark edges closing in, and a red flash when it reaches you ----
    if (w.scareT >= 0.0f) {
        float t = w.scareT;
        float edge = 0.75f * EaseInOut(t / 0.5f) * (1.0f - EaseInOut((t - 2.0f) / 0.9f));
        int bw = sw / 5, bh = sh / 4;
        DrawRectangleGradientH(0, 0, bw, sh, Fade(BLACK, edge), Fade(BLACK, 0.0f));
        DrawRectangleGradientH(sw - bw, 0, bw, sh, Fade(BLACK, 0.0f), Fade(BLACK, edge));
        DrawRectangleGradientV(0, 0, sw, bh, Fade(BLACK, edge), Fade(BLACK, 0.0f));
        DrawRectangleGradientV(0, sh - bh, sw, bh, Fade(BLACK, 0.0f), Fade(BLACK, edge));
        if (t > 0.5f) DrawRectangle(0, 0, sw, sh, Fade({ 180, 0, 0, 255 }, 0.45f * expf(-(t - 0.5f) * 4.0f)));
    }

    // ---- HUD ----
    if (w.under) DrawRectangle(0, 0, sw, sh, Fade(ToColor(Vector3Scale(e.waterDeep, 0.6f)), 0.12f));
    int big = sh / 26, small = sh / 48;
    int fps = GetFPS();                                                     // frame-rate counter, top left
    Color fpsCol = fps >= 60 ? LIME : fps >= 30 ? YELLOW : RED;
    const char* fpsTxt = TextFormat("FPS: %d", fps);
    DrawText(fpsTxt, 24 + 1, 14 + 1, small, Fade(BLACK, 0.5f));
    DrawText(fpsTxt, 24, 14, small, fpsCol);
    int top = 14 + small + 10;                                              // everything else starts below it
    DrawInfoCard(w, e.name, 20.0f, (float)top, small, big);
    DrawControlsCard(w, sw, sh, small);
    float cr = sh / 22.0f, cy = cr + small * 1.7f + 10.0f;                 // leave room above for the "N"
    float gap = cr * 2.0f;                                                 // compass on the left, clock on the right
    DrawCompass(sw / 2.0f - gap, cy, cr, FACING[w.loc] - w.yaw * RAD2DEG, small);
    float sunElHud;
    SunNow(w, &sunElHud);
    DrawClock(sw / 2.0f + gap, cy, cr, TimeOfDay(w), sunElHud > -0.5f, small);
    float tlY = cy + cr + small * 2.3f + small + 18.0f;
    DrawTimeline(sw / 2.0f, tlY, sh * 0.45f, w.year, small);
    {   // ocean health (a game meter, not real data): falls as pollution builds up
        float health = 1.0f - 0.92f * Pollution(w.year);
        int lab = std::max(10, (int)(small * 0.8f));
        float bw = sh * 0.22f, bx = sw / 2.0f - bw / 2.0f, by = tlY + lab + 34.0f;
        Color hc = ColorFromHSV(120.0f * health, 0.75f, 0.9f);
        const char* ht = TextFormat("Ocean health: %d%%", (int)roundf(health * 100.0f));
        DrawRectangleRounded({ bx - 12, by - 6, bw + 24, (float)lab + 22.0f }, 0.3f, 8, Fade(BLACK, 0.35f));
        DrawText(ht, (int)(sw / 2.0f - MeasureText(ht, lab) / 2.0f), (int)by, lab, Fade(WHITE, 0.9f));
        DrawRectangle((int)bx, (int)(by + lab + 4), (int)bw, 6, Fade(WHITE, 0.2f));
        DrawRectangle((int)bx, (int)(by + lab + 4), (int)(bw * health), 6, hc);
    }
}

// Soft vertical streak used for the underwater light shafts
Texture2D MakeRayTexture() {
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
//  JUMPSCARE SOUND
// =====================================================================
// The jumpscare's sound, made from scratch (no sound files needed): a rushing swell as it comes at you,
// a heavy hit when it arrives, then a growling, shrieking roar.
Sound MakeScareSound() {
    const int SR = 44100;
    const float LEN = 2.8f, HIT = 0.52f;
    int n = (int)(SR * LEN);
    std::vector<short> buf(n);
    uint32_t seed = 12345u;
    auto noise = [&]() { seed = seed * 1664525u + 1013904223u; return ((seed >> 8) & 0xFFFF) / 32768.0f - 1.0f; };
    float lp1 = 0, lp2 = 0, lp3 = 0, lp4 = 0, phThump = 0, phSaw = 0, phSaw2 = 0, phFl = 0, phScr = 0, phScr2 = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / SR, nz = noise();
        // rushing swell, rising until it hits
        float swell = t < HIT ? powf(t / HIT, 2.5f) : expf(-(t - HIT) * 9.0f);
        lp1 += (0.015f + 0.3f * swell) * (nz - lp1);
        float out = lp1 * swell * 2.2f;
        float h = t - HIT;
        if (h >= 0.0f) {
            // the hit: a deep thump dropping in pitch, with a crack of noise
            phThump += 2.0f * PI * (32.0f + 70.0f * expf(-h * 7.0f)) / SR;
            out += sinf(phThump) * expf(-h * 4.5f) * 1.4f + nz * expf(-h * 40.0f) * 0.9f;
            // the roar: two detuned growling saws, fluttering, plus a band of rough noise...
            float env = (1.0f - expf(-h * 30.0f)) * expf(-h * 0.7f) * (h < 1.9f ? 1.0f : expf(-(h - 1.9f) * 5.0f));
            float f0 = 78.0f - 22.0f * h + 5.0f * sinf(h * 9.0f);
            phSaw += f0 / SR; phSaw2 += f0 * 1.51f / SR;
            float saw = 2.0f * (phSaw - floorf(phSaw)) - 1.0f, saw2 = 2.0f * (phSaw2 - floorf(phSaw2)) - 1.0f;
            phFl += 2.0f * PI * (24.0f + 7.0f * sinf(h * 2.3f)) / SR;
            float flutter = 0.55f + 0.45f * sinf(phFl);
            lp2 += 0.10f * (nz - lp2); lp3 += 0.02f * (lp2 - lp3);
            float band = (lp2 - lp3) * 4.0f;
            // ...and a shriek on top that slides down
            phScr += 2.0f * PI * (1300.0f * expf(-h * 1.3f) + 380.0f) / SR;
            phScr2 += 2.0f * PI * (1300.0f * expf(-h * 1.3f) + 380.0f) * 1.07f / SR;
            float shriek = (sinf(phScr) + sinf(phScr2)) * 0.5f * expf(-h * 2.2f);
            float roar = env * ((0.5f * saw + 0.3f * saw2) * flutter + 0.9f * band * (0.5f + 0.5f * flutter) + 0.35f * shriek);
            lp4 += 0.35f * (roar - lp4);                 // take the fizz off the top
            out += lp4 * 1.3f;
        }
        out = tanhf(out * 1.5f) * 0.9f;                  // grit
        buf[i] = (short)(Clamp(out, -1.0f, 1.0f) * 32000.0f);
    }
    Wave wv = {};
    wv.frameCount = (unsigned int)n; wv.sampleRate = SR; wv.sampleSize = 16; wv.channels = 1; wv.data = buf.data();
    return LoadSoundFromWave(wv);
}

// =====================================================================
//  GRAPHICS SETTINGS
//  Low:    the 3D picture at a quarter of your screen's resolution, blown up with hard edges (chunky pixels),
//          and everything trimmed back.
//  Medium: 60% resolution (soft), a bit less around you and far away.
//  High:   the game as designed.
//  Ultra:  every frame drawn at twice the screen's width and height (4x the pixels) and averaged down
//          (supersampling: no jagged edges), with far more of the world drawn in full detail.
// =====================================================================
const GraphicsSettings QUALITY[Q_COUNT] = {
    //  name      blurb                                                              scale  pixel  chunks  view    lod    specks water fish
    { "Low",    "Chunky pixels, short\nview distance. Runs\non just about anything.",  0.25f, true,  1,  800.0f, 0.5f,   250, 120, 1 },
    { "Medium", "Softer, lower-resolution\npicture, less detail\nfar away.",          0.6f,  false, 2, 1400.0f, 0.75f,  600, 250, 2 },
    { "High",   "The full picture, as\nthe game was designed.\n(default)",            1.0f,  false, 3, 2000.0f, 1.0f,   900, 400, 3 },
    { "Ultra",  "2x supersampling, huge\ndraw distance. Built for\nan RTX 5090.",      2.0f,  false, 5, 3200.0f, 2.0f,  2000, 700, 4 },
};
int g_quality = Q_HIGH;
const GraphicsSettings& Gfx() { return QUALITY[g_quality]; }

void ApplyRenderScale(OceanGfx& g, int sw, int sh) {
    if (g.scene.id > 0)     UnloadRenderTexture(g.scene);
    if (g.sceneCopy.id > 0) UnloadRenderTexture(g.sceneCopy);
    float s = Gfx().renderScale;
    int w = std::min(16384, std::max(64, (int)roundf(sw * s))), h = std::min(16384, std::max(36, (int)roundf(sh * s)));
    g.scene     = LoadRenderTexture(w, h);
    g.sceneCopy = LoadRenderTexture(w, h);
    // Low: hard square pixels when the small picture is stretched over the screen. Ultra: bilinear filtering
    // at exactly half size averages each 2 x 2 block of pixels into one (that's the supersampling).
    SetTextureFilter(g.scene.texture, Gfx().pixelated ? TEXTURE_FILTER_POINT : TEXTURE_FILTER_BILINEAR);
    SetTextureFilter(g.sceneCopy.texture, TEXTURE_FILTER_BILINEAR);   // smooth refraction instead of pixel jumps
}

void BuildWaterMesh(OceanGfx& g) {
    UnloadMeshes(g.waterMesh);
    std::vector<float> wax = WarpedAxis(Gfx().waterGrid, 12000.0f, 0.006f);   // flat grid, waves are added in the shader
    BuildTiledGrid(g.waterMesh, wax, wax, [](float, float) { return 0.0f; }, nullptr, false);
}

// A little seaside picture (sky, sun, waves, a clownfish, bubbles, coral) drawn the way each preset would:
// Low in big hard pixels, Medium soft and blurry, High sharp, Ultra sharp with smoothed (anti-aliased) edges.
static Color PreviewScene(float x, float y, float A) {      // x: 0..A across, y: 0..1 down
    auto mixc = [](Color a, Color b, float t) { return ColorLerp(a, b, Clamp(t, 0.0f, 1.0f)); };
    auto in = [](float x, float y, float cx, float cy, float r) { return (x - cx) * (x - cx) + (y - cy) * (y - cy) < r * r; };
    float surf = 0.40f + 0.03f * sinf(x * 9.0f + 1.0f) + 0.012f * sinf(x * 31.0f);
    if (y < surf) {
        if (in(x, y, A * 0.80f, 0.17f, 0.085f)) return { 255, 226, 130, 255 };
        return mixc({ 95, 170, 225, 255 }, { 205, 235, 250, 255 }, y / 0.4f);
    }
    float floorY = 0.88f + 0.04f * sinf(x * 13.0f);
    if (in(x, y, A * 0.78f, 0.86f, 0.07f) || in(x, y, A * 0.86f, 0.83f, 0.045f) || in(x, y, A * 0.71f, 0.88f, 0.04f)) return { 240, 105, 140, 255 };
    if (y > floorY) return { 210, 190, 140, 255 };
    for (int i = 0; i < 6; i++) {                              // rising bubbles
        float bx = A * (0.15f + 0.06f * i + 0.02f * sinf(i * 3.0f)), by = 0.82f - 0.07f * i, br = 0.012f + 0.004f * (i % 3);
        if (in(x, y, bx, by, br)) return { 225, 245, 255, 255 };
    }
    float fx = A * 0.45f, fy = 0.64f;                          // the fish
    float ex = (x - fx) / 0.14f, ey = (y - fy) / 0.07f;
    bool body = ex * ex + ey * ey < 1.0f;
    float tx = x - (fx + 0.12f);                               // tail: a triangle behind the body
    bool tail = tx > 0.0f && tx < 0.09f && fabsf(y - fy) < tx * 0.8f;
    if (body || tail) {
        if (in(x, y, fx - 0.085f, fy - 0.012f, 0.012f)) return { 20, 20, 30, 255 };   // eye
        if (body && (fabsf(x - (fx - 0.04f)) < 0.012f || fabsf(x - (fx + 0.05f)) < 0.01f)) return { 250, 250, 250, 255 };   // stripes
        return { 255, 135, 40, 255 };
    }
    return mixc({ 45, 150, 200, 255 }, { 10, 45, 95, 255 }, (y - surf) / (1.0f - surf));
}
Texture2D MakeQualityPreview(int q, int w, int h) {
    int block = q == Q_LOW ? 9 : q == Q_MEDIUM ? 3 : 1;          // picture resolution
    int ss = q == Q_ULTRA ? 4 : 1;                               // samples per pixel, each way
    int iw = std::max(1, w / block), ih = std::max(1, h / block);
    float A = (float)w / (float)h;
    Image img = GenImageColor(iw, ih, BLACK);
    Color* px = (Color*)img.data;
    for (int j = 0; j < ih; j++)
        for (int i = 0; i < iw; i++) {
            int r = 0, gg = 0, b = 0;
            for (int sj = 0; sj < ss; sj++)
                for (int si = 0; si < ss; si++) {
                    float u = (i + (si + 0.5f) / ss) / iw, v = (j + (sj + 0.5f) / ss) / ih;
                    Color c = PreviewScene(u * A, v, A);
                    r += c.r; gg += c.g; b += c.b;
                }
            int n = ss * ss;
            px[j * iw + i] = { (unsigned char)(r / n), (unsigned char)(gg / n), (unsigned char)(b / n), 255 };
        }
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    SetTextureFilter(t, q == Q_MEDIUM ? TEXTURE_FILTER_BILINEAR : TEXTURE_FILTER_POINT);
    return t;
}

// ---------------- Menu art ----------------
void DrawGear(Vector2 c, float r, float angle, Color col) {
    const int teeth = 8;
    DrawRing(c, r * 0.30f, r * 0.72f, 0.0f, 360.0f, 48, col);
    for (int i = 0; i < teeth; i++) {
        float a = angle + i * 2.0f * PI / teeth;
        Vector2 d = { cosf(a), sinf(a) }, s = { -d.y, d.x };
        float r0 = r * 0.66f, r1 = r, w0 = r * 0.19f, w1 = r * 0.13f;
        Vector2 p1 = { c.x + d.x * r0 + s.x * w0, c.y + d.y * r0 + s.y * w0 }, p2 = { c.x + d.x * r0 - s.x * w0, c.y + d.y * r0 - s.y * w0 };
        Vector2 p3 = { c.x + d.x * r1 - s.x * w1, c.y + d.y * r1 - s.y * w1 }, p4 = { c.x + d.x * r1 + s.x * w1, c.y + d.y * r1 + s.y * w1 };
        Tri2(p1, p2, p3, col); Tri2(p1, p3, p4, col);
    }
}
void DrawShell(Vector2 c, float r, Color col) {            // a scallop shell: a fan of ribs over a little hinge
    Vector2 hinge = { c.x, c.y + r * 0.55f };
    DrawCircleSector(hinge, r * 1.15f, 205.0f, 335.0f, 40, col);
    Color rib = ColorBrightness(col, -0.35f);
    for (int i = 0; i <= 6; i++) {
        float a = (210.0f + i * 20.0f) * DEG2RAD;
        DrawLineEx(hinge, { hinge.x + cosf(a) * r * 1.13f, hinge.y + sinf(a) * r * 1.13f }, std::max(2.0f, r * 0.05f), rib);
    }
    for (int i = 0; i < 7; i++) {                            // scalloped edge
        float a = (211.0f + i * 19.7f) * DEG2RAD;
        DrawCircleV({ hinge.x + cosf(a) * r * 1.12f, hinge.y + sinf(a) * r * 1.12f }, r * 0.12f, col);
    }
    Rectangle h = { hinge.x - r * 0.28f, hinge.y - r * 0.06f, r * 0.56f, r * 0.26f };
    DrawRectangleRounded(h, 0.4f, 6, col);
    DrawRectangleRoundedLinesEx(h, 0.4f, 6, 2.0f, rib);
}
void DrawPorthole(Vector2 c, float r, bool hover, float t, int icon, Color edgeCol) {
    // brass-and-sea porthole: a thick riveted rim, a round window of water sloshing inside, the icon behind the glass
    DrawCircleV(c, r, Color{ 20, 55, 70, 255 });
    DrawRing(c, r * 0.80f, r, 0.0f, 360.0f, 64, hover ? ColorBrightness(edgeCol, 0.25f) : edgeCol);
    for (int i = 0; i < 12; i++) {
        float a = i * 2.0f * PI / 12.0f + 0.13f;
        Vector2 p = { c.x + cosf(a) * r * 0.90f, c.y + sinf(a) * r * 0.90f };
        DrawCircleV(p, r * 0.035f, Color{ 15, 40, 55, 255 });
        DrawCircleV({ p.x - r * 0.008f, p.y - r * 0.008f }, r * 0.022f, Fade(WHITE, 0.55f));
    }
    float gr = r * 0.80f;                                     // the glass
    DrawCircleV(c, gr, Color{ 30, 90, 125, 255 });
    float level = c.y - gr * (hover ? 0.30f : 0.05f);
    for (int x = (int)(c.x - gr); x <= (int)(c.x + gr); x++) {   // water, one column at a time, with a moving wave on top
        float dx = x + 0.5f - c.x;
        if (fabsf(dx) >= gr) continue;
        float hh = sqrtf(gr * gr - dx * dx);
        float ys = level + gr * 0.05f * sinf(dx / gr * 5.0f + t * 2.2f) + gr * 0.025f * sinf(dx / gr * 11.0f - t * 3.1f);
        float y0 = std::max(ys, c.y - hh), y1 = c.y + hh;
        if (y1 <= y0) continue;
        DrawRectangleGradientV(x, (int)y0, 1, (int)(y1 - y0) + 1, Color{ 60, 170, 210, 255 }, Color{ 10, 50, 100, 255 });
        if (ys > c.y - hh) DrawRectangle(x, (int)ys, 1, 2, Fade(WHITE, 0.6f));   // foam line
    }
    for (int i = 0; i < 7; i++) {                             // bubbles drifting up behind the glass
        float sp = 0.18f + 0.07f * (i % 3), ph = fmodf(t * sp + i * 0.37f, 1.0f);
        Vector2 b = { c.x + gr * (-0.6f + 0.2f * i) + sinf(t * 1.5f + i) * gr * 0.05f, c.y + gr * 0.9f - ph * gr * 1.6f };
        if (b.y > level && Vector2Distance(b, c) < gr * 0.92f) DrawCircleLinesV(b, gr * (0.03f + 0.012f * (i % 3)), Fade(WHITE, 0.7f));
    }
    Color ic = { 235, 250, 250, 255 };
    if (icon == 1) DrawGear(c, gr * 0.55f, t * (hover ? 0.8f : 0.15f), ic);
    else           DrawShell({ c.x, c.y - gr * 0.08f }, gr * 0.48f, Color{ 250, 205, 185, 255 });
    DrawRing(c, gr * 0.62f, gr * 0.70f, 200.0f, 250.0f, 16, Fade(WHITE, 0.18f));   // a glint on the glass
    DrawRing(c, gr - 3.0f, gr, 0.0f, 360.0f, 64, Fade(BLACK, 0.4f));
}
void DrawRisingBubbles(int sw, int sh, float t, int count) {
    for (int i = 0; i < count; i++) {
        float h1 = fmodf(sinf(i * 12.9898f) * 43758.5453f, 1.0f), h2 = fmodf(sinf(i * 78.233f) * 12345.678f, 1.0f);
        h1 = fabsf(h1); h2 = fabsf(h2);
        float speed = 40.0f + 90.0f * h2, r = 2.0f + 7.0f * h1 * h2;
        float y = sh + 20.0f - fmodf(t * speed + h1 * (sh + 40.0f), sh + 40.0f);
        float x = h1 * sw + sinf(t * (0.6f + h2) + i) * 12.0f;
        DrawCircleLinesV({ x, y }, r, Fade(WHITE, 0.25f + 0.25f * h2));
    }
}