// =====================================================================
//  OceanMain.cpp - main(): the window, the menus and the game loop.
//
//  ---- Build ----
//  Linux:
//    g++ -std=c++17 -O2 OceanMain.cpp OceanHeader.cpp -o Trajectory $(pkg-config --cflags --libs raylib)
//  macOS / Windows: built on GitHub by .github/workflows/build-macos.yml and build-windows.yml
// =====================================================================
#include "OceanHeader.h"

// =====================================================================
//  CREDITS  (location screen -> gear -> Credits)
//  Put the names in here. Add or remove lines freely: { "Role", "Name" },
// =====================================================================
static const char* CREDITS[][2] = {
    { "Coder",           "[insert name]" },
    { "Visual Designer", "[insert name]" },
    // { "Built with help from", "Claude (Anthropic)" },   // uncomment if you want to credit AI help
};

static const int CREDIT_COUNT = sizeof(CREDITS) / sizeof(CREDITS[0]);

int main() {
    InitWindow(800, 600, "Ocean Hackathon");   // temporary size, must come first
    SetExitKey(KEY_NULL);                      // Esc is handled per screen below
    InitAudioDevice();                         // for the monsters' roar (the game runs fine without sound)
    g_haveAudio = IsAudioDeviceReady();
    if (g_haveAudio) { g_scareSound = MakeScareSound(); SetSoundVolume(g_scareSound, 1.0f); }
    // Find the PNGs: next to the program, or inside a Mac .app bundle (Contents/Resources)
    ChangeDirectory(GetApplicationDirectory());
    if (DirectoryExists("../Resources")) ChangeDirectory("../Resources");

    // ---- App icon: icon.png (next to the program) on the window and taskbar while the game runs.
    //      Windows and Linux use this; a Mac app shows the icon its build baked into the .app instead. ----
    if (FileExists("icon.png")) {
        Image icon = LoadImage("icon.png");
        ImageResize(&icon, 256, 256);
        ImageFormat(&icon, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);   // the only format SetWindowIcon accepts
        SetWindowIcon(icon);
        UnloadImage(icon);
    }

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
    OceanGfx gfx{};
    gfx.sky   = LoadShaderParts({ SKY_VS },                                             { "#define MOON_PHOTO\n#define NIGHT_SKY\n", GLSL_COMMON, SKY_FS },   "Sky");
    gfx.world = LoadShaderParts({ WORLD_VS },                                           { GLSL_COMMON, WORLD_FS },                            "World");
    gfx.water = LoadShaderParts({ WATER_VS, GLSL_GERSTNER, GLSL_SHORE, GLSL_RIPPLE, WATER_VS_MAIN },
                                { GLSL_COMMON, GLSL_GERSTNER, GLSL_SHORE, GLSL_RIPPLE, WATER_FS }, "Water");
    gfx.skyMat   = LoadMaterialDefault(); gfx.skyMat.shader   = gfx.sky;
    {   // the moon photo rides along in a spare material slot, so DrawMesh binds it for the sky
        Image moonImg = { (void*)MOON_PIXELS, MOON_TEX_SIZE, MOON_TEX_SIZE, 1, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE };
        gfx.moonTex = LoadTextureFromImage(moonImg);
        GenTextureMipmaps(&gfx.moonTex);
        SetTextureFilter(gfx.moonTex, TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(gfx.moonTex, TEXTURE_WRAP_CLAMP);
        gfx.skyMat.maps[MATERIAL_MAP_EMISSION].texture = gfx.moonTex;
        gfx.sky.locs[SHADER_LOC_MAP_EMISSION] = GetShaderLocation(gfx.sky, "moonTex");
    }
    gfx.worldMat = LoadMaterialDefault(); gfx.worldMat.shader = gfx.world;
    gfx.fish     = LoadShaderParts({ WORLD_VS_INSTANCED }, { GLSL_COMMON, WORLD_FS }, "Fish");
#if RAYLIB_VERSION_MAJOR >= 6     // raylib 6 moved where the per-instance matrix is hooked up
    gfx.fish.locs[SHADER_LOC_VERTEX_INSTANCETRANSFORM] = GetShaderLocationAttrib(gfx.fish, "instanceTransform");
#else
    gfx.fish.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocationAttrib(gfx.fish, "instanceTransform");
#endif
    gfx.fishMat  = LoadMaterialDefault(); gfx.fishMat.shader  = gfx.fish;
    gfx.waterMat = LoadMaterialDefault(); gfx.waterMat.shader = gfx.water;
    gfx.whiteTex = gfx.waterMat.maps[MATERIAL_MAP_DIFFUSE].texture;
    gfx.skyMesh  = GenMeshSphere(1.0f, 24, 32);
    BuildWaterMesh(gfx);                                          // detail depends on the quality setting
    Image dotImg = GenImageGradientRadial(32, 32, 0.0f, WHITE, BLANK);
    gfx.dot = LoadTextureFromImage(dotImg);
    UnloadImage(dotImg);
    gfx.ray = MakeRayTexture();
    ApplyRenderScale(gfx, screenWidth, screenHeight);             // the 3D picture's size depends on the quality setting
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
    int centredX = (screenWidth - (cardW * 3 + cardGap * 2)) / 2;   // same margin on both sides...
    int nudge    = (int)roundf(screenWidth * 15.0f / 2560.0f);     // ...then 15 px left on a 2560-wide screen (scaled to any other)
    int cardsX   = centredX - nudge;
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
    Vector2 circleC = { (float)(centredX + circleR), screenHeight * 0.078f };   // the circles stay where they were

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

    // ---- Credits / Settings menu: two portholes ----
    float   portR = screenHeight * 0.17f;
    Vector2 portCredits  = { screenWidth / 2.0f - portR * 1.55f, screenHeight * 0.50f };
    Vector2 portSettings = { screenWidth / 2.0f + portR * 1.55f, screenHeight * 0.50f };
    int     portLabelSize = screenHeight / 18;

    // ---- Settings: one card per quality preset, details of the chosen one underneath ----
    float qCardW = screenWidth * 0.18f, qGap = screenWidth * 0.018f;
    float qCardH = screenHeight * 0.40f, qCardY = screenHeight * 0.30f;
    float qCardsX = (screenWidth - (qCardW * Q_COUNT + qGap * (Q_COUNT - 1))) / 2.0f;
    Rectangle qCards[Q_COUNT];
    for (int i = 0; i < Q_COUNT; i++) qCards[i] = { qCardsX + i * (qCardW + qGap), qCardY, qCardW, qCardH };
    float qPad = qCardW * 0.06f;
    int qPrevW = (int)(qCardW - qPad * 2), qPrevH = (int)(qPrevW * 0.56f);
    Texture2D qPreview[Q_COUNT];
    for (int i = 0; i < Q_COUNT; i++) qPreview[i] = MakeQualityPreview(i, qPrevW, qPrevH);

    const Color edge      = {  60, 130, 145, 255 };
    const Color edgeHover = { 130, 235, 235, 255 };
    const Color textCol   = { 150, 255, 250, 255 };

    auto drawBack = [&](Vector2 mouse) {      // the X in the top-right corner, with its arrow and "Back"
        bool overBack = CheckCollisionPointCircle(mouse, backC, (float)circleR);
        Color xc = overBack ? edgeHover : textCol;
        float a = circleR * 0.72f;
        DrawLineEx({ backC.x - a, backC.y - a }, { backC.x + a, backC.y + a }, 5.0f, xc);
        DrawLineEx({ backC.x - a, backC.y + a }, { backC.x + a, backC.y - a }, 5.0f, xc);
        Vector2 bTip = { backTipX, backC.y }, bTail = { backTailX, backC.y };
        DrawLineEx(bTail, bTip, 3, textCol);
        DrawLineEx(bTip, { bTip.x - arrowHead, bTip.y - arrowHead / 2 }, 3, textCol);
        DrawLineEx(bTip, { bTip.x - arrowHead, bTip.y + arrowHead / 2 }, 3, textCol);
        DrawText(backLabel, (int)backLabelX, (int)labelY, circleLabelSize, textCol);
    };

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
                screen = SCREEN_MENU;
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
        } else if (screen == SCREEN_MENU) {
            bool overC = CheckCollisionPointCircle(mouse, portCredits, portR);
            bool overS = CheckCollisionPointCircle(mouse, portSettings, portR);
            bool overBack = CheckCollisionPointCircle(mouse, backC, (float)circleR);
            if (overC || overS || overBack) hoverAny = true;
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                if (overC) screen = SCREEN_CREDITS;
                else if (overS) screen = SCREEN_SETTINGS;
                else if (overBack) screen = SCREEN_LOCATIONS;
            }
            if (IsKeyPressed(KEY_ESCAPE)) screen = SCREEN_LOCATIONS;
        } else if (screen == SCREEN_CREDITS) {
            bool overBack = CheckCollisionPointCircle(mouse, backC, (float)circleR);
            if (overBack) hoverAny = true;
            if ((overBack && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || IsKeyPressed(KEY_ESCAPE)) screen = SCREEN_MENU;
        } else if (screen == SCREEN_SETTINGS) {
            for (int i = 0; i < Q_COUNT; i++) {
                if (!CheckCollisionPointRec(mouse, qCards[i])) continue;
                hoverAny = true;
                if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && g_quality != i) {
                    g_quality = i;                                   // takes effect straight away for the picture;
                    ApplyRenderScale(gfx, screenWidth, screenHeight); // the world itself is rebuilt with it next dive
                    BuildWaterMesh(gfx);
                }
            }
            bool overBack = CheckCollisionPointCircle(mouse, backC, (float)circleR);
            if (overBack) hoverAny = true;
            if ((overBack && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || IsKeyPressed(KEY_ESCAPE)) screen = SCREEN_MENU;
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
                {   // a gear (turns while the mouse is over it)
                    static float gearAngle = 0.0f;
                    if (overCircle) gearAngle += GetFrameTime() * 1.5f;
                    DrawCircleV(circleC, circleR * 0.62f, Fade(BLACK, overCircle ? 0.35f : 0.15f));
                    DrawGear(circleC, (float)circleR, gearAngle, overCircle ? edgeHover : textCol);
                }

                // Arrow pointing left at the circle, with its label
                Vector2 tip  = { arrowTipX,  circleC.y };
                Vector2 tail = { arrowTailX, circleC.y };
                DrawLineEx(tail, tip, 3, textCol);
                DrawLineEx(tip, (Vector2){ tip.x + arrowHead, tip.y - arrowHead / 2 }, 3, textCol);
                DrawLineEx(tip, (Vector2){ tip.x + arrowHead, tip.y + arrowHead / 2 }, 3, textCol);
                DrawText(circleLabel, (int)labelX, (int)labelY, circleLabelSize, textCol);

                // Back button (mirrors the credits/settings button)
                bool overBack = CheckCollisionPointCircle(mouse, backC, (float)circleR);
                {   // the back button is an X, the same size and line thickness as the circle it replaced
                    Color xc = overBack ? edgeHover : textCol;
                    float a = circleR * 0.72f;                        // half-width of the X (fits inside the old circle)
                    DrawLineEx({ backC.x - a, backC.y - a }, { backC.x + a, backC.y + a }, 5.0f, xc);
                    DrawLineEx({ backC.x - a, backC.y + a }, { backC.x + a, backC.y - a }, 5.0f, xc);
                }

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
            } else if (screen == SCREEN_CREDITS) {
                DrawTexturePro(bg, src, dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
                DrawPixelGrid(screenWidth, screenHeight, 100, 2);
                DrawRectangle(0, 0, screenWidth, screenHeight, Fade(BLACK, 0.45f));
                const char* ct = "Credits";
                DrawText(ct, (screenWidth - MeasureText(ct, fontSize)) / 2, textY, fontSize, WHITE);

                // the names: role in small letters, name big underneath, one under another down the middle
                int roleSize = screenHeight / 30, nameBig = screenHeight / 16;
                int rowH = roleSize + nameBig + screenHeight / 18;
                int y = (screenHeight - rowH * CREDIT_COUNT) / 2 + screenHeight / 20;
                float panelW = screenWidth * 0.42f;
                Rectangle panel = { (screenWidth - panelW) / 2.0f, y - screenHeight * 0.04f, panelW, rowH * CREDIT_COUNT + screenHeight * 0.05f };
                DrawRectangleRec(panel, Fade(BLACK, 0.3f));
                DrawRectangleLinesEx(panel, 5, edge);
                for (int i = 0; i < CREDIT_COUNT; i++) {
                    const char* role = CREDITS[i][0];
                    const char* who  = CREDITS[i][1];
                    int ns = nameBig;
                    while (ns > 8 && MeasureText(who, ns) > panelW - 60) ns--;   // long names shrink to fit
                    DrawText(role, (screenWidth - MeasureText(role, roleSize)) / 2, y, roleSize, textCol);
                    DrawText(who, (screenWidth - MeasureText(who, ns)) / 2, y + roleSize + 10, ns, WHITE);
                    y += rowH;
                }
                const char* made = "Made with raylib";
                int ms = screenHeight / 45;
                DrawText(made, (screenWidth - MeasureText(made, ms)) / 2, screenHeight - ms - screenHeight / 25, ms, Fade(textCol, 0.7f));

                // the same X as the location screen, back to it
                bool overBack = CheckCollisionPointCircle(mouse, backC, (float)circleR);
                {
                    Color xc = overBack ? edgeHover : textCol;
                    float a = circleR * 0.72f;
                    DrawLineEx({ backC.x - a, backC.y - a }, { backC.x + a, backC.y + a }, 5.0f, xc);
                    DrawLineEx({ backC.x - a, backC.y + a }, { backC.x + a, backC.y - a }, 5.0f, xc);
                }
                Vector2 bTip  = { backTipX,  backC.y };
                Vector2 bTail = { backTailX, backC.y };
                DrawLineEx(bTail, bTip, 3, textCol);
                DrawLineEx(bTip, (Vector2){ bTip.x - arrowHead, bTip.y - arrowHead / 2 }, 3, textCol);
                DrawLineEx(bTip, (Vector2){ bTip.x - arrowHead, bTip.y + arrowHead / 2 }, 3, textCol);
                DrawText(backLabel, (int)backLabelX, (int)labelY, circleLabelSize, textCol);
            } else if (screen == SCREEN_MENU) {
                float t = (float)GetTime();
                DrawTexturePro(bg, src, dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
                DrawRectangleGradientV(0, 0, screenWidth, screenHeight, Fade({ 0, 30, 60, 255 }, 0.55f), Fade({ 0, 10, 30, 255 }, 0.85f));
                DrawRisingBubbles(screenWidth, screenHeight, t, 60);
                const char* mt = "Credits & Settings";
                DrawText(mt, (screenWidth - MeasureText(mt, fontSize)) / 2, textY, fontSize, WHITE);
                const char* plab[2] = { "Credits", "Settings" };
                Vector2 pc[2] = { portCredits, portSettings };
                for (int i = 0; i < 2; i++) {
                    bool over = CheckCollisionPointCircle(mouse, pc[i], portR);
                    float bob = sinf(t * 1.3f + i * 1.7f) * screenHeight * 0.006f;     // gently bobbing
                    Vector2 c = { pc[i].x, pc[i].y + bob };
                    DrawCircleV({ c.x, c.y + portR * 0.06f }, portR * 1.02f, Fade(BLACK, 0.35f));   // shadow
                    DrawPorthole(c, over ? portR * 1.04f : portR, over, t, i, over ? edgeHover : edge);
                    int lw = MeasureText(plab[i], portLabelSize);
                    DrawText(plab[i], (int)(c.x - lw / 2), (int)(c.y + portR * 1.18f), portLabelSize, over ? edgeHover : textCol);
                }
                drawBack(mouse);
            } else if (screen == SCREEN_SETTINGS) {
                float t = (float)GetTime();
                DrawTexturePro(bg, src, dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
                DrawRectangleGradientV(0, 0, screenWidth, screenHeight, Fade({ 0, 30, 60, 255 }, 0.6f), Fade({ 0, 10, 30, 255 }, 0.9f));
                DrawRisingBubbles(screenWidth, screenHeight, t, 40);
                const char* st = "Settings";
                DrawText(st, (screenWidth - MeasureText(st, fontSize)) / 2, textY, fontSize, WHITE);
                const char* sub = "Visual quality";
                int subSize = screenHeight / 30;
                DrawText(sub, (screenWidth - MeasureText(sub, subSize)) / 2, (int)(qCardY - subSize - screenHeight * 0.02f), subSize, textCol);

                int nameSz = screenHeight / 22, blurbSz = std::max(10, screenHeight / 50);
                for (int i = 0; i < Q_COUNT; i++) {
                    Rectangle c = qCards[i];
                    bool over = CheckCollisionPointRec(mouse, c), sel = g_quality == i;
                    DrawRectangleRounded(c, 0.06f, 8, Fade(sel ? Color{ 20, 80, 110, 255 } : BLACK, sel ? 0.75f : (over ? 0.5f : 0.35f)));
                    Rectangle pv = { c.x + qPad, c.y + qPad, (float)qPrevW, (float)qPrevH };
                    DrawTexturePro(qPreview[i], { 0, 0, (float)qPreview[i].width, (float)qPreview[i].height }, pv, { 0, 0 }, 0.0f, WHITE);
                    DrawRectangleLinesEx(pv, 2, Fade(WHITE, 0.3f));
                    const char* nm = QUALITY[i].name;
                    float ny = pv.y + pv.height + qPad * 0.8f;
                    DrawText(nm, (int)(c.x + (c.width - MeasureText(nm, nameSz)) / 2), (int)ny, nameSz, sel ? WHITE : textCol);
                    // blurb, one centred line at a time
                    const char* b = QUALITY[i].blurb;
                    float by = ny + nameSz + qPad * 0.6f;
                    char line[128]; int li = 0;
                    for (const char* p = b; ; p++) {
                        if (*p == '\n' || *p == 0) {
                            line[li] = 0;
                            DrawText(line, (int)(c.x + (c.width - MeasureText(line, blurbSz)) / 2), (int)by, blurbSz, Fade(WHITE, 0.8f));
                            by += blurbSz + 5; li = 0;
                            if (*p == 0) break;
                        } else if (li < 127) line[li++] = *p;
                    }
                    DrawRectangleRoundedLinesEx(c, 0.06f, 8, sel ? 4.0f : 2.0f, sel ? edgeHover : (over ? textCol : edge));
                    if (sel) {   // a little wave along the bottom of the chosen card
                        for (int k = 0; k < 40; k++) {
                            float x0 = c.x + qPad + (c.width - qPad * 2) * k / 40.0f, x1 = c.x + qPad + (c.width - qPad * 2) * (k + 1) / 40.0f;
                            float y0 = c.y + c.height - qPad + sinf(k * 0.6f + t * 3.0f) * 3.0f, y1 = c.y + c.height - qPad + sinf((k + 1) * 0.6f + t * 3.0f) * 3.0f;
                            DrawLineEx({ x0, y0 }, { x1, y1 }, 3.0f, edgeHover);
                        }
                    }
                }
                {   // what the chosen preset actually does
                    const GraphicsSettings& q = Gfx();
                    int dSz = std::max(10, screenHeight / 42);
                    std::string r0 = TextFormat("3D resolution: %d x %d (%d%% of your screen%s)", (int)roundf(screenWidth * q.renderScale), (int)roundf(screenHeight * q.renderScale),
                                                (int)roundf(q.renderScale * 100.0f), q.pixelated ? ", hard pixels" : q.renderScale > 1.0f ? ", averaged down" : "");
                    std::string r1 = TextFormat("Full-detail seabed: %d m around you", (int)((q.chunkRange + 0.5f) * 40.0f));
                    std::string r2 = TextFormat("Draw distance: %.1f km", q.viewDist / 1000.0f);
                    std::string r3 = TextFormat("Fish schools: %dx   Floating specks: %d", q.fishScale, q.plankton);
                    std::string r4 = TextFormat("Water surface mesh: %d x %d", q.waterGrid, q.waterGrid);
                    std::string r5 = g_quality == Q_ULTRA ? "Warning: Ultra is meant for an RTX 5090-class graphics card. Anything less may crawl."
                                   : "Changes the picture straight away; the world rebuilds with it on your next dive.";
                    std::string all[6] = { r0, r1, r2, r3, r4, r5 };
                    float dy = qCardY + qCardH + screenHeight * 0.03f;
                    float pw = screenWidth * 0.6f, ph = (dSz + 8) * 6 + dSz;
                    Rectangle panel = { (screenWidth - pw) / 2.0f, dy, pw, ph };
                    DrawRectangleRounded(panel, 0.08f, 8, Fade(BLACK, 0.4f));
                    DrawRectangleRoundedLinesEx(panel, 0.08f, 8, 2.0f, edge);
                    for (int k = 0; k < 6; k++) {
                        Color col = k == 5 ? (g_quality == Q_ULTRA ? Color{ 255, 190, 90, 255 } : Fade(textCol, 0.7f)) : WHITE;
                        DrawText(all[k].c_str(), (int)(panel.x + (pw - MeasureText(all[k].c_str(), dSz)) / 2), (int)(dy + dSz / 2 + k * (dSz + 8)), dSz, col);
                    }
                }
                drawBack(mouse);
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
    UnloadTexture(gfx.moonTex);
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

    for (int i = 0; i < Q_COUNT; i++) UnloadTexture(qPreview[i]);
    UnloadTexture(bgStart);
    UnloadTexture(bg);
    for (int i = 0; i < 3; i++) UnloadTexture(icons[i]);
    if (g_haveAudio) { UnloadSound(g_scareSound); CloseAudioDevice(); }
    CloseWindow();
    return 0;
}