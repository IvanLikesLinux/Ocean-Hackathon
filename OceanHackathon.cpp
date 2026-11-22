#include <iostream> 
#include <cmath>
#include "raylib.h"

enum Screen { SCREEN_START, SCREEN_LOCATIONS };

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

int main() {
   //g++ OceanHackathon.cpp -o Trajectory $(pkg-config --cflags --libs raylib) 
    InitWindow(800, 600, "Ocean Hackathon");   // temporary size, must come first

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
    const char* iconFiles[3] = { "L1_Icon.png", "L2_Icon.png", "L3_icon.png" };
    for (int i = 0; i < 3; i++) {
        icons[i] = LoadTexture(iconFiles[i]);
        if (icons[i].id == 0) TraceLog(LOG_ERROR, "%s failed to load!", iconFiles[i]);
        else SetTextureFilter(icons[i], TEXTURE_FILTER_BILINEAR);   // smoother when scaled
    }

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

    const char* names[3] = { "Great Barrier Reef", "Monterey Canyon", "Farm Strait" };   // TODO: real names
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
    int selected = -1;

    SetTargetFPS(60);
    while(!WindowShouldClose()) {
        // ---- Input ----
        Vector2 mouse = GetMousePosition();
        bool hoverAny = false;

        if (screen == SCREEN_START) {
            bool hover = CheckCollisionPointRec(mouse, startBtn);
            hoverAny = hover;
            if ((hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || IsKeyPressed(KEY_ENTER)) {
                screen = SCREEN_LOCATIONS;
            }
        } else {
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
                        selected = i;   // TODO: load the chosen location
                    }
                }
            }
        }
        SetMouseCursor(hoverAny ? MOUSE_CURSOR_POINTING_HAND : MOUSE_CURSOR_DEFAULT);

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
            } else {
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
            }
        EndDrawing();
    }
    UnloadTexture(bgStart);
    UnloadTexture(bg); 
    for (int i = 0; i < 3; i++) UnloadTexture(icons[i]);
    CloseWindow();
    return 0;
}