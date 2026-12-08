/* ui.cpp - classic AIM-style drawing helpers + owner-drawn button */
#include "ui.h"

HINSTANCE g_hInst = 0;
HFONT g_fUI = 0, g_fUIBold = 0, g_fChat = 0, g_fChatBold = 0;
HFONT g_fLogo = 0, g_fLogoSub = 0, g_fSmall = 0;

COLORREF C_FACE, C_LIGHT, C_LIGHT2, C_SHADOW, C_DARK;
COLORREF C_NAVY, C_BLUE, C_CYAN, C_YELLOW, C_GRAYTXT, C_BLACK, C_AWAY, C_RED;
COLORREF C_TEXT, C_LISTBG, C_SELBG, C_SELTEXT, C_GROUPHI, C_BAN1, C_BAN2, C_ACCENT;
int g_flat = 0;
int g_btnStyle = 0;
int g_themeIndex = 0;
HBRUSH g_hbrListBg = 0;
HBRUSH g_hbrFace = 0;

struct ThemeDef {
    const WCHAR* name;
    COLORREF face, light, light2, shadow, dark, text, gray;
    COLORREF listbg, selbg, seltext, grouphi, ban1, ban2, accent;
    int flat;
    int btnStyle;
    const WCHAR* font;
    int fh, ch;
};

static const ThemeDef g_themes[] = {
    { L"AIM Classic", RGB(192,192,192), RGB(255,255,255), RGB(223,223,223), RGB(128,128,128), RGB(64,64,64),
      RGB(0,0,0), RGB(128,128,128), RGB(255,255,255), RGB(0,0,128), RGB(255,255,255), RGB(255,255,0),
      RGB(0,16,70), RGB(0,90,180), RGB(0,51,153), 0, 0, L"Tahoma", -11, -12 },
    { L"XP Luna", RGB(236,233,216), RGB(255,255,255), RGB(245,243,234), RGB(172,168,153), RGB(113,111,100),
      RGB(0,0,0), RGB(128,128,128), RGB(255,255,255), RGB(49,106,197), RGB(255,255,255), RGB(255,233,160),
      RGB(10,36,106), RGB(58,110,165), RGB(49,106,197), 0, 1, L"Tahoma", -11, -12 },
    { L"Vista Aero", RGB(240,240,240), RGB(255,255,255), RGB(232,242,251), RGB(160,160,160), RGB(80,80,80),
      RGB(0,0,0), RGB(112,112,112), RGB(255,255,255), RGB(51,153,255), RGB(255,255,255), RGB(205,232,255),
      RGB(11,61,145), RGB(42,123,213), RGB(0,120,215), 0, 2, L"Segoe UI", -12, -13 },
    { L"7 Aero", RGB(240,240,240), RGB(255,255,255), RGB(234,246,255), RGB(168,168,168), RGB(96,96,96),
      RGB(0,0,0), RGB(112,112,112), RGB(255,255,255), RGB(42,140,224), RGB(255,255,255), RGB(217,240,255),
      RGB(10,76,138), RGB(46,155,230), RGB(30,144,255), 0, 2, L"Segoe UI", -12, -13 },
    { L"8 Metro", RGB(255,255,255), RGB(255,255,255), RGB(242,242,242), RGB(208,208,208), RGB(144,144,144),
      RGB(0,0,0), RGB(112,112,112), RGB(255,255,255), RGB(0,120,215), RGB(255,255,255), RGB(214,233,255),
      RGB(0,120,215), RGB(0,164,239), RGB(0,120,215), 1, 3, L"Segoe UI", -12, -13 },
    { L"10/11 Fluent", RGB(243,243,243), RGB(255,255,255), RGB(250,250,250), RGB(214,214,214), RGB(128,128,128),
      RGB(0,0,0), RGB(96,96,96), RGB(255,255,255), RGB(0,103,192), RGB(255,255,255), RGB(221,235,250),
      RGB(0,90,158), RGB(0,120,215), RGB(0,103,192), 1, 4, L"Segoe UI", -12, -13 },
    { L"AIM Dark", RGB(43,43,43), RGB(60,60,60), RGB(51,51,51), RGB(26,26,26), RGB(16,16,16),
      RGB(232,232,232), RGB(160,160,160), RGB(30,30,30), RGB(10,100,200), RGB(255,255,255), RGB(90,82,0),
      RGB(0,16,46), RGB(0,51,107), RGB(76,154,255), 0, 1, L"Tahoma", -11, -12 }
};

static HFONT MakeFont(int h, int weight, BOOL italic, const WCHAR* face)
{
    return CreateFontW(h, 0, 0, 0, weight, italic, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       DEFAULT_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
}

void ApplyTheme(int idx)
{
    const ThemeDef* t;
    if (idx < 0 || idx >= (int)(sizeof(g_themes) / sizeof(g_themes[0]))) idx = 0;
    g_themeIndex = idx;
    t = &g_themes[idx];

    C_FACE = t->face; C_LIGHT = t->light; C_LIGHT2 = t->light2;
    C_SHADOW = t->shadow; C_DARK = t->dark; C_TEXT = t->text;
    C_GRAYTXT = t->gray; C_LISTBG = t->listbg; C_SELBG = t->selbg;
    C_SELTEXT = t->seltext; C_GROUPHI = t->grouphi;
    C_BAN1 = t->ban1; C_BAN2 = t->ban2; C_ACCENT = t->accent;
    C_NAVY = t->selbg; C_YELLOW = t->grouphi; C_BLACK = t->text;
    C_AWAY = t->gray; C_BLUE = t->accent; C_CYAN = t->accent;
    C_RED = (GetRValue(t->text) > 128) ? RGB(255,140,140) : RGB(128,0,0);
    g_flat = t->flat;
    g_btnStyle = t->btnStyle;

    if (g_hbrListBg) DeleteObject(g_hbrListBg);
    g_hbrListBg = CreateSolidBrush(C_LISTBG);
    if (g_hbrFace) DeleteObject(g_hbrFace);
    g_hbrFace = CreateSolidBrush(C_FACE);

    if (g_fUI) DeleteObject(g_fUI);
    if (g_fUIBold) DeleteObject(g_fUIBold);
    if (g_fChat) DeleteObject(g_fChat);
    if (g_fChatBold) DeleteObject(g_fChatBold);
    if (g_fSmall) DeleteObject(g_fSmall);
    if (g_fLogo) DeleteObject(g_fLogo);
    if (g_fLogoSub) DeleteObject(g_fLogoSub);

    g_fUI       = MakeFont(t->fh, FW_NORMAL, FALSE, t->font);
    g_fUIBold   = MakeFont(t->fh, FW_BOLD,   FALSE, t->font);
    g_fChat     = MakeFont(t->ch, FW_NORMAL, FALSE, t->font);
    g_fChatBold = MakeFont(t->ch, FW_BOLD,   FALSE, t->font);
    g_fSmall    = MakeFont(t->fh + 2, FW_NORMAL, FALSE, t->font);
    g_fLogo     = MakeFont(-30, FW_HEAVY, TRUE, L"Arial");
    g_fLogoSub  = MakeFont(-12, FW_BOLD,  TRUE, L"Arial");
}

int AutoTheme(void)
{
    typedef LONG(WINAPI * PRTLGETVERSION)(OSVERSIONINFOW*);
    OSVERSIONINFOW vi;
    HMODULE nt;
    PRTLGETVERSION rtl;
    ZeroMemory(&vi, sizeof(vi));
    vi.dwOSVersionInfoSize = sizeof(vi);
    nt = GetModuleHandleW(L"ntdll.dll");
    rtl = nt ? (PRTLGETVERSION)GetProcAddress(nt, "RtlGetVersion") : NULL;
    if (rtl) rtl(&vi);
    else {
        vi.dwMajorVersion = 6;
        vi.dwMinorVersion = 1;
    }
    if (vi.dwMajorVersion <= 5) return 1;
    if (vi.dwMajorVersion == 6 && vi.dwMinorVersion == 0) return 2;
    if (vi.dwMajorVersion == 6 && vi.dwMinorVersion == 1) return 3;
    if (vi.dwMajorVersion == 6) return 4;
    return 5;
}

void UiInit(void)
{
    ApplyTheme(0);
}
void UiShutdown(void)
{
    if (g_fUI) DeleteObject(g_fUI);
    if (g_fUIBold) DeleteObject(g_fUIBold);
    if (g_fChat) DeleteObject(g_fChat);
    if (g_fChatBold) DeleteObject(g_fChatBold);
    if (g_fLogo) DeleteObject(g_fLogo);
    if (g_fLogoSub) DeleteObject(g_fLogoSub);
    if (g_fSmall) DeleteObject(g_fSmall);
}

void FillBevel(HDC dc, RECT r, BOOL raised)
{
    HBRUSH fb = CreateSolidBrush(C_FACE);
    FillRect(dc, &r, fb);
    DeleteObject(fb);
    if (g_flat) {
        HPEN p = CreatePen(PS_SOLID, 1, C_SHADOW);
        HBRUSH ob = (HBRUSH)SelectObject(dc, GetStockObject(NULL_BRUSH));
        HPEN op = (HPEN)SelectObject(dc, p);
        Rectangle(dc, r.left, r.top, r.right, r.bottom);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(p);
        return;
    }

    COLORREF tl1 = raised ? C_LIGHT  : C_DARK;
    COLORREF tl2 = raised ? C_LIGHT2 : C_SHADOW;
    COLORREF br1 = raised ? C_DARK   : C_LIGHT;
    COLORREF br2 = raised ? C_SHADOW : C_LIGHT2;
    RECT t;
    HBRUSH b;

    /* outer top/left */
    b = CreateSolidBrush(tl1);
    SetRect(&t, r.left, r.top, r.right, r.top + 1);       FillRect(dc, &t, b);
    SetRect(&t, r.left, r.top, r.left + 1, r.bottom);     FillRect(dc, &t, b);
    /* inner top/left */
    SetRect(&t, r.left + 1, r.top + 1, r.right - 1, r.top + 2);  FillRect(dc, &t, b);
    SetRect(&t, r.left + 1, r.top + 1, r.left + 2, r.bottom - 1); FillRect(dc, &t, b);
    DeleteObject(b);

    b = CreateSolidBrush(br1);
    SetRect(&t, r.left, r.bottom - 1, r.right, r.bottom);       FillRect(dc, &t, b);
    SetRect(&t, r.right - 1, r.top, r.right, r.bottom);         FillRect(dc, &t, b);
    DeleteObject(b);

    b = CreateSolidBrush(br2);
    SetRect(&t, r.left + 1, r.bottom - 2, r.right - 1, r.bottom - 1); FillRect(dc, &t, b);
    SetRect(&t, r.right - 2, r.top + 1, r.right - 1, r.bottom - 1);   FillRect(dc, &t, b);
    DeleteObject(b);
}

void FillBevelThin(HDC dc, RECT r, BOOL raised)
{
    if (g_flat) {
        HPEN p = CreatePen(PS_SOLID, 1, C_SHADOW);
        HBRUSH ob = (HBRUSH)SelectObject(dc, GetStockObject(NULL_BRUSH));
        HPEN op = (HPEN)SelectObject(dc, p);
        Rectangle(dc, r.left, r.top, r.right, r.bottom);
        SelectObject(dc, ob); SelectObject(dc, op);
        DeleteObject(p);
        return;
    }
    RECT t;
    HBRUSH b;
    COLORREF tl = raised ? C_LIGHT : C_SHADOW;
    COLORREF br = raised ? C_SHADOW : C_LIGHT;

    b = CreateSolidBrush(tl);
    SetRect(&t, r.left, r.top, r.right, r.top + 1);   FillRect(dc, &t, b);
    SetRect(&t, r.left, r.top, r.left + 1, r.bottom); FillRect(dc, &t, b);
    DeleteObject(b);
    b = CreateSolidBrush(br);
    SetRect(&t, r.left, r.bottom - 1, r.right, r.bottom); FillRect(dc, &t, b);
    SetRect(&t, r.right - 1, r.top, r.right, r.bottom);   FillRect(dc, &t, b);
    DeleteObject(b);
}

static COLORREF BtnBlend(COLORREF a, COLORREF b, int t)
{
    int r = GetRValue(a) + (GetRValue(b) - GetRValue(a)) * t / 100;
    int g = GetGValue(a) + (GetGValue(b) - GetGValue(a)) * t / 100;
    int bl = GetBValue(a) + (GetBValue(b) - GetBValue(a)) * t / 100;
    if (r < 0) r = 0; if (r > 255) r = 255;
    if (g < 0) g = 0; if (g > 255) g = 255;
    if (bl < 0) bl = 0; if (bl > 255) bl = 255;
    return RGB(r, g, bl);
}

COLORREF ButtonTextColor(BOOL pressed)
{
    if (g_btnStyle == 3 && pressed) return C_SELTEXT;
    return C_TEXT;
}

void DrawButtonFace(HDC dc, RECT r, BOOL pressed, BOOL hover)
{
    int st = g_btnStyle;

    if (st == 0) { FillBevel(dc, r, !pressed); return; }

    if (st == 3) {
        COLORREF face = pressed ? C_ACCENT : (hover ? C_LIGHT2 : C_FACE);
        HBRUSH b = CreateSolidBrush(face);
        FillRect(dc, &r, b);
        DeleteObject(b);
        {
            HPEN p = CreatePen(PS_SOLID, 1, pressed ? C_ACCENT : C_SHADOW);
            HBRUSH ob = (HBRUSH)SelectObject(dc, GetStockObject(NULL_BRUSH));
            HPEN op = (HPEN)SelectObject(dc, p);
            Rectangle(dc, r.left, r.top, r.right, r.bottom);
            SelectObject(dc, ob); SelectObject(dc, op);
            DeleteObject(p);
        }
        return;
    }

    {
        int rad = (st == 2) ? 6 : 4;
        int h = r.bottom - r.top;
        int y;
        HRGN rgn = CreateRoundRectRgn(r.left, r.top, r.right + 1, r.bottom + 1, rad, rad);
        int saved = SaveDC(dc);
        SelectClipRgn(dc, rgn);

        for (y = 0; y < h; y++) {
            COLORREF c;
            int t = h > 1 ? y * 100 / (h - 1) : 0;
            if (pressed) c = BtnBlend(C_LIGHT2, C_SHADOW, t);
            else if (st == 2) {
                if (t < 45) c = BtnBlend(C_LIGHT, C_FACE, t * 100 / 45);
                else c = BtnBlend(C_FACE, BtnBlend(C_FACE, C_SHADOW, 35), (t - 45) * 100 / 55);
            } else if (st == 4) {
                c = BtnBlend(hover ? C_LIGHT : C_LIGHT2, C_FACE, t);
            } else {
                c = BtnBlend(C_LIGHT, C_FACE, t);
            }
            SetDCBrushColor(dc, c);
            {
                RECT line;
                SetRect(&line, r.left, r.top + y, r.right, r.top + y + 1);
                FillRect(dc, &line, (HBRUSH)GetStockObject(DC_BRUSH));
            }
        }
        RestoreDC(dc, saved);
        DeleteObject(rgn);

        {
            HPEN p = CreatePen(PS_SOLID, 1, pressed ? C_DARK : C_SHADOW);
            HBRUSH ob = (HBRUSH)SelectObject(dc, GetStockObject(NULL_BRUSH));
            HPEN op = (HPEN)SelectObject(dc, p);
            RoundRect(dc, r.left, r.top, r.right, r.bottom, rad, rad);
            SelectObject(dc, ob); SelectObject(dc, op);
            DeleteObject(p);
        }
        if (hover && st == 4) {
            HPEN p = CreatePen(PS_SOLID, 1, C_ACCENT);
            HBRUSH ob = (HBRUSH)SelectObject(dc, GetStockObject(NULL_BRUSH));
            HPEN op = (HPEN)SelectObject(dc, p);
            RoundRect(dc, r.left + 1, r.top + 1, r.right - 1, r.bottom - 1, rad - 1, rad - 1);
            SelectObject(dc, ob); SelectObject(dc, op);
            DeleteObject(p);
        }
    }
}
void DrawRunner(HDC dc, int x, int y, int h, COLORREF fill)
{
    double s = (double)h / 40.0;
    int ox = x, oy = y;

#define SX(v) (ox + (int)((v) * s))
#define SY(v) (oy + (int)((v) * s))

    LOGBRUSH lb;
    lb.lbStyle = BS_SOLID;
    lb.lbColor = RGB(40, 30, 0);
    lb.lbHatch = 0;
    HPEN outline = ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_ROUND | PS_JOIN_ROUND,
                                (DWORD)(9.0 * s), &lb, 0, NULL);
    lb.lbColor = fill;
    HPEN body = ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_ROUND | PS_JOIN_ROUND,
                             (DWORD)(6.5 * s), &lb, 0, NULL);

    HPEN old = (HPEN)SelectObject(dc, outline);

    /* limbs, dark outline first */
    MoveToEx(dc, SX(24), SY(13), NULL); LineTo(dc, SX(18), SY(24));   /* torso */
    MoveToEx(dc, SX(22), SY(16), NULL); LineTo(dc, SX(31), SY(11));   /* front arm */
    MoveToEx(dc, SX(21), SY(18), NULL); LineTo(dc, SX(12), SY(23));   /* back arm */
    MoveToEx(dc, SX(19), SY(23), NULL); LineTo(dc, SX(10), SY(32));   /* back leg */
    MoveToEx(dc, SX(19), SY(23), NULL); LineTo(dc, SX(30), SY(32));   /* front leg */

    SelectObject(dc, body);
    lb.lbColor = fill;
    MoveToEx(dc, SX(24), SY(13), NULL); LineTo(dc, SX(18), SY(24));
    MoveToEx(dc, SX(22), SY(16), NULL); LineTo(dc, SX(31), SY(11));
    MoveToEx(dc, SX(21), SY(18), NULL); LineTo(dc, SX(12), SY(23));
    MoveToEx(dc, SX(19), SY(23), NULL); LineTo(dc, SX(10), SY(32));
    MoveToEx(dc, SX(19), SY(23), NULL); LineTo(dc, SX(30), SY(32));

    SelectObject(dc, old);
    DeleteObject(outline);
    DeleteObject(body);

    /* head */
    HBRUSH hb = CreateSolidBrush(fill);
    HPEN hp = CreatePen(PS_SOLID, (int)(2.0 * s), RGB(40, 30, 0));
    HBRUSH ob = (HBRUSH)SelectObject(dc, hb);
    HPEN op = (HPEN)SelectObject(dc, hp);
    Ellipse(dc, SX(22), SY(2), SX(32), SY(12));
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(hb);
    DeleteObject(hp);
#undef SX
#undef SY
}

void DrawBanner(HDC dc, RECT r, BOOL small)
{
    int w = r.right - r.left;
    int h = r.bottom - r.top;
    int i;

    for (i = 0; i < h; i++) {
        int rr = GetRValue(C_BAN1) + i * (GetRValue(C_BAN2) - GetRValue(C_BAN1)) / (h ? h : 1);
        int gg = GetGValue(C_BAN1) + i * (GetGValue(C_BAN2) - GetGValue(C_BAN1)) / (h ? h : 1);
        int bb = GetBValue(C_BAN1) + i * (GetBValue(C_BAN2) - GetBValue(C_BAN1)) / (h ? h : 1);
        RECT line;
        SetRect(&line, r.left, r.top + i, r.right, r.top + i + 1);
        SetDCBrushColor(dc, RGB(rr, gg, bb));
        FillRect(dc, &line, (HBRUSH)GetStockObject(DC_BRUSH));
    }

    /* diagonal highlight */
    if (w > 60) {
        POINT pts[4];
        pts[0].x = r.left + w * 55 / 100; pts[0].y = r.bottom;
        pts[1].x = r.left + w * 70 / 100; pts[1].y = r.bottom;
        pts[2].x = r.left + w;            pts[2].y = r.top;
        pts[3].x = r.left + w * 85 / 100; pts[3].y = r.top;
        HBRUSH b = CreateSolidBrush(RGB((GetRValue(C_BAN2)+40)>255?255:(GetRValue(C_BAN2)+40), (GetGValue(C_BAN2)+40)>255?255:(GetGValue(C_BAN2)+40), (GetBValue(C_BAN2)+40)>255?255:(GetBValue(C_BAN2)+40)));
        HBRUSH ob = (HBRUSH)SelectObject(dc, b);
        HPEN op = (HPEN)SelectObject(dc, GetStockObject(NULL_PEN));
        Polygon(dc, pts, 4);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(b);
    }

    DrawRunner(dc, r.left + (small ? 6 : 12), r.top + (small ? 8 : 9),
               small ? 36 : 42, RGB(255, 204, 0));

    {
        int tx = r.left + (small ? 50 : 64);
        int ty = r.top + (small ? 8 : 7);
        SetBkMode(dc, TRANSPARENT);

        if (!small) {
            SelectObject(dc, g_fLogo);
            SetTextColor(dc, RGB(0, 18, 72));
            TextOutW(dc, tx + 2, ty + 2, L"AIMgram", 7);
            SetTextColor(dc, RGB(255, 255, 255));
            TextOutW(dc, tx, ty, L"AIMgram", 7);

            SelectObject(dc, g_fLogoSub);
            SetTextColor(dc, RGB(190, 225, 255));
            TextOutW(dc, tx + 2, ty + 34, L"Instant Messenger", 17);
        } else {
            SelectObject(dc, g_fLogo);
            SetTextColor(dc, RGB(255, 255, 255));
            TextOutW(dc, tx, ty - 2, L"AIMgram", 7);
            SelectObject(dc, g_fSmall);
            SetTextColor(dc, RGB(190, 225, 255));
            TextOutW(dc, tx + 2, ty + 27, L"Instant Messenger", 17);
        }
    }
}

void DrawBuddyIcon(HDC dc, int x, int y, int color, int status)
{
    static const COLORREF pal[8] = {
        RGB(0,128,255), RGB(255,128,0), RGB(128,0,255), RGB(0,160,80),
        RGB(200,0,120), RGB(0,120,120), RGB(180,60,0), RGB(80,80,200)
    };
    COLORREF c = pal[color & 7];
    COLORREF skin = RGB(255, 220, 170);
    COLORREF shirt = RGB(235, 235, 235);
    HBRUSH b;
    RECT r;
    int i;

    if (status == ST_OFFLINE) {
        int g = (GetRValue(c) * 30 + GetGValue(c) * 59 + GetBValue(c) * 11) / 100;
        c = RGB(g, g, g);
        skin = RGB(190, 190, 190);
        shirt = RGB(205, 205, 205);
    }

    b = CreateSolidBrush(c);
    SetRect(&r, x, y, x + 16, y + 16);
    FillRect(dc, &r, b);
    DeleteObject(b);

    b = CreateSolidBrush(skin);
    {
        HBRUSH ob = (HBRUSH)SelectObject(dc, b);
        HPEN op = (HPEN)SelectObject(dc, GetStockObject(NULL_PEN));
        Ellipse(dc, x + 5, y + 2, x + 11, y + 8);
        SelectObject(dc, ob);
        SelectObject(dc, op);
    }
    DeleteObject(b);

    /* shoulders */
    b = CreateSolidBrush(shirt);
    {
        POINT pts[6];
        pts[0].x = x + 3;  pts[0].y = y + 16;
        pts[1].x = x + 4;  pts[1].y = y + 11;
        pts[2].x = x + 6;  pts[2].y = y + 9;
        pts[3].x = x + 10; pts[3].y = y + 9;
        pts[4].x = x + 12; pts[4].y = y + 11;
        pts[5].x = x + 13; pts[5].y = y + 16;
        HBRUSH ob = (HBRUSH)SelectObject(dc, b);
        HPEN op = (HPEN)SelectObject(dc, GetStockObject(NULL_PEN));
        Polygon(dc, pts, 6);
        SelectObject(dc, ob);
        SelectObject(dc, op);
    }
    DeleteObject(b);

    {
        HPEN p = CreatePen(PS_SOLID, 1, RGB(32, 32, 32));
        HPEN op = (HPEN)SelectObject(dc, p);
        HBRUSH ob = (HBRUSH)SelectObject(dc, GetStockObject(NULL_BRUSH));
        Rectangle(dc, x, y, x + 16, y + 16);
        SelectObject(dc, op);
        SelectObject(dc, ob);
        DeleteObject(p);
    }

    (void)i;

    if (status == ST_AWAY) {
        /* little clock */
        int cx = x + 11, cy = y + 11;
        HBRUSH fb = CreateSolidBrush(RGB(255, 255, 255));
        HBRUSH ob = (HBRUSH)SelectObject(dc, fb);
        HPEN p = CreatePen(PS_SOLID, 1, RGB(0, 0, 0));
        HPEN op = (HPEN)SelectObject(dc, p);
        Ellipse(dc, cx - 5, cy - 5, cx + 6, cy + 6);
        MoveToEx(dc, cx, cy, NULL); LineTo(dc, cx, cy - 3);
        MoveToEx(dc, cx, cy, NULL); LineTo(dc, cx + 3, cy);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(fb);
        DeleteObject(p);
    }
}

/* ---------------- owner drawn button ---------------- */

#define BTN_PRESSED 1
#define BTN_HOVER 2

LRESULT CALLBACK AimButtonProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    LONG_PTR st = GetWindowLongPtrW(hwnd, 0);

    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT r;
        WCHAR text[128];
        BOOL pressed = (st & BTN_PRESSED) ? TRUE : FALSE;

        GetClientRect(hwnd, &r);
        DrawButtonFace(dc, r, pressed, (st & BTN_HOVER) ? TRUE : FALSE);

        GetWindowTextW(hwnd, text, 128);
        SelectObject(dc, g_fUI);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, IsWindowEnabled(hwnd) ? ButtonTextColor(pressed) : C_GRAYTXT);
        {
            int off = pressed ? 1 : 0;
            RECT t = r;
            t.left += off;
            t.top += off;
            DrawTextW(dc, text, -1, &t, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        RECT r;
        POINT p;
        GetClientRect(hwnd, &r);
        p.x = (short)LOWORD(lp);
        p.y = (short)HIWORD(lp);
        if (PtInRect(&r, p) && !(st & BTN_HOVER)) {
            TRACKMOUSEEVENT tme;
            SetWindowLongPtrW(hwnd, 0, st | BTN_HOVER);
            InvalidateRect(hwnd, NULL, FALSE);
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd;
            tme.dwHoverTime = 0;
            TrackMouseEvent(&tme);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (st & BTN_HOVER) {
            SetWindowLongPtrW(hwnd, 0, st & ~BTN_HOVER);
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN:
        if (!IsWindowEnabled(hwnd)) return 0;
        SetFocus(hwnd);
        SetCapture(hwnd);
        SetWindowLongPtrW(hwnd, 0, st | BTN_PRESSED);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_LBUTTONUP:
        if (st & BTN_PRESSED) {
            RECT r;
            POINT p;
            ReleaseCapture();
            SetWindowLongPtrW(hwnd, 0, st & ~BTN_PRESSED);
            InvalidateRect(hwnd, NULL, FALSE);
            GetClientRect(hwnd, &r);
            p.x = (short)LOWORD(lp);
            p.y = (short)HIWORD(lp);
            if (PtInRect(&r, p)) {
                int id = GetDlgCtrlID(hwnd);
                SendMessageW(GetParent(hwnd), WM_COMMAND,
                             MAKEWPARAM(id, BN_CLICKED), (LPARAM)hwnd);
            }
        }
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_SPACE || wp == VK_RETURN) {
            SetWindowLongPtrW(hwnd, 0, st | BTN_PRESSED);
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        break;
    case WM_KEYUP:
        if (wp == VK_SPACE || wp == VK_RETURN) {
            SetWindowLongPtrW(hwnd, 0, st & ~BTN_PRESSED);
            InvalidateRect(hwnd, NULL, FALSE);
            SendMessageW(GetParent(hwnd), WM_COMMAND,
                         MAKEWPARAM(GetDlgCtrlID(hwnd), BN_CLICKED), (LPARAM)hwnd);
            return 0;
        }
        break;
    case WM_SETFOCUS:
    case WM_KILLFOCUS: {
        HDC dc = GetDC(hwnd);
        RECT r;
        GetClientRect(hwnd, &r);
        InflateRect(&r, -3, -3);
        DrawFocusRect(dc, &r);
        ReleaseDC(hwnd, dc);
        return 0;
    }
    case WM_GETDLGCODE:
        return DLGC_BUTTON | DLGC_WANTCHARS;
    case BM_CLICK:
        SendMessageW(GetParent(hwnd), WM_COMMAND,
                     MAKEWPARAM(GetDlgCtrlID(hwnd), BN_CLICKED), (LPARAM)hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

HWND CreateAimButton(HWND parent, int id, const WCHAR* text, int x, int y, int w, int h)
{
    return CreateWindowExW(0, L"AimBtn", text,
                           WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                           x, y, w, h, parent, (HMENU)(INT_PTR)id, g_hInst, NULL);
}
