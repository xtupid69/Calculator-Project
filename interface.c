#include "interface.h"

#include "raylib.h"

#include <ctype.h>
#include <stdio.h>
#include <stdbool.h>

#define WIN_W       320
#define WIN_H       626
#define NUM_BUTTONS 29
#define FLASH_TIME  0.12f

static const Color COL_BG       = {32, 32, 32, 255};
static const Color COL_TEXT     = {255, 255, 255, 255};
static const Color COL_SUBTEXT  = {160, 160, 160, 255};
static const Color COL_DISABLED = {90, 90, 90, 255};
static const Color COL_NUM      = {58, 58, 58, 255};
static const Color COL_FUNC     = {44, 44, 44, 255};
static const Color COL_EQUALS   = {96, 205, 255, 255};
static const Color COL_DARK     = {16, 16, 16, 255};

static int clampi(int value) {
    return value < 0 ? 0 : (value > 255 ? 255 : value);
}

static Color shade(Color color, int delta) {
    return (Color){
        (unsigned char)clampi(color.r + delta),
        (unsigned char)clampi(color.g + delta),
        (unsigned char)clampi(color.b + delta),
        color.a
    };
}

/* ---------- button layout ---------- */
typedef enum { KIND_NUM, KIND_FUNC, KIND_EQUALS, KIND_MEM } Kind;

typedef struct {
    const char *label;
    char action;        /* what calculatorPressKey() receives */
    Kind kind;
    Rectangle rect;
} Button;

typedef struct {
    const char *ascii;  /* used if no Unicode-capable font is found */
    const char *uni;    /* used when a Unicode font is loaded */
} KeyLabel;

static const KeyLabel memLabels[5] = {
    {"MC", "MC"}, {"MR", "MR"}, {"M+", "M+"}, {"M-", "M-"}, {"MS", "MS"}
};
static const char memActions[5] = {'M', 'R', 'P', 'm', 'S'};

static const KeyLabel gridLabels[6][4] = {
    { {"%", "%"},      {"CE", "CE"},   {"C", "C"},     {"<-", "\u2190"} },
    { {"1/x", "1/x"},  {"x^2", "x\u00b2"}, {"sqrt", "\u221ax"}, {"/", "\u00f7"} },
    { {"7", "7"},      {"8", "8"},     {"9", "9"},     {"*", "\u00d7"} },
    { {"4", "4"},      {"5", "5"},     {"6", "6"},     {"-", "\u2212"} },
    { {"1", "1"},      {"2", "2"},     {"3", "3"},     {"+", "+"} },
    { {"+/-", "\u00b1"}, {"0", "0"},   {".", "."},     {"=", "="} }
};
static const char gridActions[6][4] = {
    {'%', 'E', 'C', 'b'},
    {'i', 'q', 'r', '/'},
    {'7', '8', '9', '*'},
    {'4', '5', '6', '-'},
    {'1', '2', '3', '+'},
    {'n', '0', '.', '='}
};


static Button buttons[NUM_BUTTONS];
static Font gFont;
static bool gFontLoaded = false;
static bool gUnicode = false;
static int gHover = -1;
static int gFlashIdx = -1;
static float gFlashTimer = 0.0f;
static Calc *gCalc;

/* ---------- input: keyboard and mouse ---------- */
static void flashAction(char a) {
    for (int i = 0; i < NUM_BUTTONS; i++) {
        if (buttons[i].action == a) {
            gFlashIdx = i;
            gFlashTimer = FLASH_TIME;
            return;
        }
    }
}

static bool buttonEnabled(const Button *b) {
    if ((b->action == 'M' || b->action == 'R') && !gCalc->hasMemory) return false;
    return true;
}

static void handleKeyboard(void) {
    int c;
    while ((c = GetCharPressed()) != 0) {
        char k = 0;
        if (c >= '0' && c <= '9') k = (char)c;
        else if (c == '.' || c == ',') k = '.';
        else if (c == '+' || c == '-' || c == '*' || c == '/' || c == '%' || c == '=') k = (char)c;
        else if (c == 'x' || c == 'X') k = '*';
        if (k) { calculatorPressKey(k); flashAction(k); }
    }
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) { calculatorPressKey('='); flashAction('='); }
    if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) { calculatorPressKey('b'); flashAction('b'); }
    if (IsKeyPressed(KEY_DELETE)) { calculatorPressKey('E'); flashAction('E'); }
    if (IsKeyPressed(KEY_ESCAPE)) { calculatorPressKey('C'); flashAction('C'); }
}

static void handleMouse(void) {
    Vector2 m = GetMousePosition();
    gHover = -1;
    for (int i = 0; i < NUM_BUTTONS; i++) {
        if (CheckCollisionPointRec(m, buttons[i].rect)) {
            gHover = i;
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && buttonEnabled(&buttons[i])) {
                calculatorPressKey(buttons[i].action);
                gFlashIdx = i;
                gFlashTimer = FLASH_TIME;
            }
        }
    }
}

/* ---------- drawing ---------- */
static float measureW(const char *t, float size) {
    return MeasureTextEx(gFont, t, size, 1).x;
}

static void drawRightText(const char *t, float y, float size, Color c) {
    float w = measureW(t, size);
    DrawTextEx(gFont, t, (Vector2){WIN_W - 16 - w, y}, size, 1, c);
}

static Color buttonBase(Kind k) {
    switch (k) {
        case KIND_NUM:    return COL_NUM;
        case KIND_EQUALS: return COL_EQUALS;
        default:          return COL_FUNC;
    }
}

static void drawUI(void) {
    ClearBackground(COL_BG);

    /* title bar: hamburger icon + mode name */
    for (int i = 0; i < 3; i++) {
        float y = 16.0f + i * 6.0f;
        DrawLineEx((Vector2){18, y}, (Vector2){30, y}, 1.5f, COL_SUBTEXT);
    }
    DrawTextEx(gFont, "Standard", (Vector2){42, 12}, 20, 1, COL_TEXT);

    /* memory indicator and expression line */
    if (gCalc->hasMemory) DrawTextEx(gFont, "M", (Vector2){16, 84}, 14, 1, COL_SUBTEXT);
    if (gCalc->expr[0]) drawRightText(gCalc->expr, 80, 16, COL_SUBTEXT);

    /* main result, shrinking to fit */
    char shown[64];
    float size = 56;
    if (gCalc->hasError) {
        snprintf(shown, sizeof shown, "%s", gCalc->error);
        size = 22;
        drawRightText(shown, 150, size, COL_TEXT);
    } else {
        if (gCalc->entering) snprintf(shown, sizeof shown, "%s", gCalc->input);
        else calculatorFormatNumber(gCalc->current, shown, sizeof shown);
        while (size > 20 && measureW(shown, size) > WIN_W - 32) size -= 2;
        drawRightText(shown, 120, size, COL_TEXT);
    }

    /* buttons */
    for (int i = 0; i < NUM_BUTTONS; i++) {
        Button *b = &buttons[i];
        bool enabled = buttonEnabled(b);
        bool hover = (i == gHover);
        bool pressed = (i == gFlashIdx && gFlashTimer > 0) ||
                       (hover && IsMouseButtonDown(MOUSE_BUTTON_LEFT));

        Color bg = buttonBase(b->kind);
        if (pressed)     bg = shade(bg, -14);
        else if (hover) bg = shade(bg, 10);
        DrawRectangleRounded(b->rect, 0.15f, 8, bg);

        Color fg = COL_TEXT;
        if (!enabled) fg = COL_DISABLED;
        else if (b->kind == KIND_EQUALS) fg = COL_DARK;

        float fs = (b->kind == KIND_MEM) ? 16 : 22;
        Vector2 s = MeasureTextEx(gFont, b->label, fs, 1);
        DrawTextEx(gFont, b->label,
                   (Vector2){b->rect.x + (b->rect.width - s.x) / 2,
                             b->rect.y + (b->rect.height - s.y) / 2},
                   fs, 1, fg);
    }
}

/* ---------- setup ---------- */
static void loadUIFont(void) {
    /* Prefer a font with real math glyphs (÷ × − √ ²); fall back to raylib's default. */
    static const char *paths[] = {
        "C:/Windows/Fonts/segoeui.ttf",
        "/Library/Fonts/Arial Unicode.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
    };
    static int cps[128];
    static const int extra[] = {0xB1, 0xB2, 0xD7, 0xF7, 0x2190, 0x221A, 0x2212};
    int n = 0;

    for (int cp = 32; cp <= 126; cp++) cps[n++] = cp;
    for (size_t i = 0; i < sizeof extra / sizeof extra[0]; i++) cps[n++] = extra[i];

    for (size_t i = 0; i < sizeof paths / sizeof paths[0]; i++) {
        if (!FileExists(paths[i])) continue;
        gFont = LoadFontEx(paths[i], 64, cps, n);
        if (gFont.texture.id != 0) {
            SetTextureFilter(gFont.texture, TEXTURE_FILTER_BILINEAR);
            gFontLoaded = true;
            gUnicode = true;
            calculatorSetUnicode(gUnicode);
            return;
        }
    }
    gFont = GetFontDefault();
    calculatorSetUnicode(gUnicode);
}

static void layoutButtons(void) {
    const float margin = 12, gap = 6;
    int n = 0;

    float memW = (WIN_W - 2 * margin - 4 * gap) / 5.0f;
    for (int i = 0; i < 5; i++) {
        Button *b = &buttons[n++];
        b->label = gUnicode ? memLabels[i].uni : memLabels[i].ascii;
        b->action = memActions[i];
        b->kind = KIND_MEM;
        b->rect = (Rectangle){margin + i * (memW + gap), 200, memW, 34};
    }

    float btnW = (WIN_W - 2 * margin - 3 * gap) / 4.0f;
    for (int r = 0; r < 6; r++) {
        for (int c = 0; c < 4; c++) {
            Button *b = &buttons[n++];
            const KeyLabel *L = &gridLabels[r][c];
            char a = gridActions[r][c];
            b->label = gUnicode ? L->uni : L->ascii;
            b->action = a;
            if (isdigit((unsigned char)a) || a == '.') b->kind = KIND_NUM;
            else if (a == '=') b->kind = KIND_EQUALS;
            else b->kind = KIND_FUNC;
            b->rect = (Rectangle){margin + c * (btnW + gap), 244 + r * (56 + gap), btnW, 56};
        }
    }
}


void interfaceInit(void) {
    gCalc = calculatorState();
    InitWindow(WIN_W, WIN_H, "Calculator");
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);

    loadUIFont();
    layoutButtons();
}

void interfaceUpdate(void) {
    if (gFlashTimer > 0) gFlashTimer -= GetFrameTime();
    handleKeyboard();
    handleMouse();
}

void interfaceDraw(void) {
    drawUI();
}

void interfaceShutdown(void) {
    if (gFontLoaded) UnloadFont(gFont);
    CloseWindow();
}
