/* app.cpp - buddy list window, AIM tree, demo engine, WinMain */
#include "ui.h"
#include "tg/tg_client.h"
#include <shellapi.h>
#include <time.h>
#include <ole2.h>
#include <string.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>

HWND g_hMain = 0;
HWND g_hTree = 0;

Group   g_groups[MAX_GROUPS];
int     g_nGroups = 0;
Contact g_contacts[MAX_CONTACTS];
int     g_nContacts = 0;
MsgList g_hist[MAX_CONTACTS];

WCHAR g_myName[64] = L"BL1nkbab3e927";
BOOL  g_demo = TRUE;
BOOL  g_away = FALSE;
BOOL  g_exitApp = FALSE;
int   g_unreadTotal = 0;

#define OFFLINE_GROUP (g_nGroups - 1)

static int  g_selKind = K_NONE;
static int  g_selIdx = -1;
static int  g_scroll = 0;
static int  g_activeTab = 0;

struct Row { int kind; int idx; int y; int h; };
static Row g_rows[MAX_CONTACTS + MAX_GROUPS];
static int g_nRows = 0;
static int g_contentH = 0;
static int g_tick = 0;
static int g_nextMsg = 14;
static BOOL g_blink = FALSE;
static BOOL g_inTray = FALSE;
TgClient g_tg;
BOOL g_useTelegram = FALSE;
WCHAR g_tgStatus[256];
char g_selfNameU[128];
char g_selfUserU[96];
static int g_tg_last[MAX_CONTACTS];
static int g_tg_pollTick = 0;
static HMENU g_hThemeMenu = 0;
static int g_themeSel = 0;
static void CheckThemeMenu(void);
static void ApplyThemeToWindows(void);
static void ExeDir(WCHAR* out, int cap);
static UINT g_wmTaskbar = 0;
static NOTIFYICONDATAW g_nid;
#define WM_TRAY (WM_APP + 10)
#define IDM_SHOW 1030
static BOOL g_awayMenuChecked = FALSE;

/* ------------------------------------------------------------------ data */

static void MsgListAdd(int c, const WCHAR* from, const WCHAR* text, BOOL out, BOOL sys)
{
    MsgList* L;
    Msg* m;
    if (c < 0 || c >= g_nContacts) return;
    L = &g_hist[c];
    if (L->n == L->cap) {
        int nc = L->cap ? L->cap * 2 : 48;
        Msg* nv = (Msg*)realloc(L->v, (size_t)nc * sizeof(Msg));
        if (!nv) return;
        L->v = nv;
        L->cap = nc;
    }
    m = &L->v[L->n++];
    ZeroMemory(m, sizeof(*m));
    lstrcpynW(m->from, from, 40);
    lstrcpynW(m->text, text, 1200);
    m->out = out;
    m->sys = sys;
    GetLocalTime(&m->t);
}

void AddHistory(int contact, const WCHAR* from, const WCHAR* text, BOOL out, BOOL sys)
{
    MsgListAdd(contact, from, text, out, sys);
}

void AddHistoryTime(int contact, const WCHAR* from, const WCHAR* text, BOOL out, BOOL sys, int64_t unixsec)
{
    time_t t = (time_t)unixsec;
    struct tm* lt;
    MsgListAdd(contact, from, text, out, sys);
    if (unixsec <= 0) return;
    lt = localtime(&t);
    if (!lt || contact < 0 || contact >= g_nContacts) return;
    if (g_hist[contact].n > 0) {
        SYSTEMTIME* st = &g_hist[contact].v[g_hist[contact].n - 1].t;
        st->wYear = (WORD)(lt->tm_year + 1900);
        st->wMonth = (WORD)(lt->tm_mon + 1);
        st->wDay = (WORD)lt->tm_mday;
        st->wHour = (WORD)lt->tm_hour;
        st->wMinute = (WORD)lt->tm_min;
        st->wSecond = (WORD)lt->tm_sec;
    }
}

int AddContact(const WCHAR* name, int group, int status)
{
    Contact* c;
    if (g_nContacts >= MAX_CONTACTS) return -1;
    c = &g_contacts[g_nContacts];
    ZeroMemory(c, sizeof(*c));
    lstrcpynW(c->name, name, 40);
    c->group = group;
    c->status = status;
    c->color = g_nContacts % 8;
    return g_nContacts++;
}

void SeedContacts(void)
{
    int i;
    static const WCHAR* bff[]  = { L"PixieGal1999", L"CatLoverrr04", L"DancingGirl229",
                                   L"PrincessJ9966532", L"xXxTiGerLilyxXx" };
    static const WCHAR* fam[]  = { L"RoLLTheDice9285", L"FairyQueen2286532",
                                   L"PunkRockGrrrl95229", L"BigSis1987" };
    static const WCHAR* camp[] = { L"Sk8erBoi2001", L"xXDarkAngelXx87", L"MCRmy4ever" };
    static const WCHAR* off[]  = { L"AIMfan1993", L"SoccerStar11", L"IluvBritney",
                                   L"ChIcKfLiCkA2000", L"LinkinParkFan4", L"Sn0wBunny88",
                                   L"JuicyFruit92", L"EmoKidx2006", L"GameBoyAdvance",
                                   L"SweetChick16", L"RaVeN_88", L"BlueEyes2004" };

    g_nGroups = 0;
    lstrcpynW(g_groups[0].name, L"BFFs", 40);
    lstrcpynW(g_groups[1].name, L"Family", 40);
    lstrcpynW(g_groups[2].name, L"Camp Friends", 40);
    lstrcpynW(g_groups[3].name, L"Telegram", 40);
    lstrcpynW(g_groups[4].name, L"Offline", 40);
    g_nGroups = 5;

    for (i = 0; i < 4; i++) g_groups[i].expanded = TRUE;
    g_groups[0].expanded = TRUE;
    g_groups[4].expanded = FALSE;

    g_nContacts = 0;
    for (i = 0; i < 5; i++)
        AddContact(bff[i], 0, i == 4 ? ST_AWAY : ST_ONLINE);
    AddContact(fam[0], 1, ST_AWAY);
    AddContact(fam[1], 1, ST_ONLINE);
    AddContact(fam[2], 1, ST_OFFLINE);
    AddContact(fam[3], 1, ST_ONLINE);
    AddContact(camp[0], 2, ST_ONLINE);
    AddContact(camp[1], 2, ST_AWAY);
    AddContact(camp[2], 2, ST_OFFLINE);
    for (i = 0; i < 12; i++)
        AddContact(off[i], i % 3, ST_OFFLINE);
}

int FindContactByName(const WCHAR* name)
{
    int i;
    for (i = 0; i < g_nContacts; i++)
        if (!lstrcmpiW(g_contacts[i].name, name)) return i;
    return -1;
}

static int GroupTotal(int g)
{
    int i, n = 0;
    for (i = 0; i < g_nContacts; i++) {
        if (g == OFFLINE_GROUP) {
            if (g_contacts[i].status == ST_OFFLINE) n++;
        } else if (g_contacts[i].group == g) {
            n++;
        }
    }
    return n;
}

static int GroupOnline(int g)
{
    int i, n = 0;
    for (i = 0; i < g_nContacts; i++) {
        if (g == OFFLINE_GROUP) {
            if (g_contacts[i].status == ST_OFFLINE) n++;
            continue;
        }
        if (g_contacts[i].group == g && g_contacts[i].status != ST_OFFLINE) n++;
    }
    return n;
}

/* ------------------------------------------------------------------ rows */

static void BuildRows(void)
{
    int g, i, y = 0;
    g_nRows = 0;
    for (g = 0; g < g_nGroups; g++) {
        if (g_nRows < MAX_CONTACTS + MAX_GROUPS) {
            g_rows[g_nRows].kind = K_GROUP;
            g_rows[g_nRows].idx = g;
            g_rows[g_nRows].y = y;
            g_rows[g_nRows].h = 18;
            g_nRows++;
        }
        y += 18;
        if (!g_groups[g].expanded) continue;
        for (i = 0; i < g_nContacts; i++) {
            BOOL show;
            if (g == OFFLINE_GROUP)
                show = (g_contacts[i].status == ST_OFFLINE);
            else
                show = (g_contacts[i].group == g && g_contacts[i].status != ST_OFFLINE);
            if (!show) continue;
            if (g_nRows < MAX_CONTACTS + MAX_GROUPS) {
                g_rows[g_nRows].kind = K_BUDDY;
                g_rows[g_nRows].idx = i;
                g_rows[g_nRows].y = y;
                g_rows[g_nRows].h = 17;
                g_nRows++;
            }
            y += 17;
        }
    }
    g_contentH = y;
}

static int ScrollMax(void)
{
    RECT r;
    int h;
    GetClientRect(g_hTree, &r);
    h = r.bottom - r.top;
    if (g_contentH <= h) return 0;
    return g_contentH - h;
}

static void UpdateScrollbar(void)
{
    SCROLLINFO si;
    RECT r;
    int h;
    if (!g_hTree) return;
    GetClientRect(g_hTree, &r);
    h = r.bottom - r.top;
    ZeroMemory(&si, sizeof(si));
    si.cbSize = sizeof(si);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMin = 0;
    si.nMax = g_contentH > 0 ? g_contentH - 1 : 0;
    si.nPage = h;
    si.nPos = g_scroll;
    SetScrollInfo(g_hTree, SB_VERT, &si, TRUE);
}

static void ClampScroll(void)
{
    int mx = ScrollMax();
    if (g_scroll < 0) g_scroll = 0;
    if (g_scroll > mx) g_scroll = mx;
}

static void EnsureVisible(int kind, int idx)
{
    int i;
    RECT r;
    int h, top, bot;
    if (!g_hTree) return;
    BuildRows();
    GetClientRect(g_hTree, &r);
    h = r.bottom - r.top;
    for (i = 0; i < g_nRows; i++) {
        if (g_rows[i].kind != kind || g_rows[i].idx != idx) continue;
        top = g_rows[i].y - g_scroll;
        bot = top + g_rows[i].h;
        if (top < 0) g_scroll = g_rows[i].y;
        else if (bot > h) g_scroll = g_rows[i].y + g_rows[i].h - h;
        break;
    }
    ClampScroll();
    UpdateScrollbar();
}

static BOOL SelectedVisible(void)
{
    if (g_selKind == K_NONE) return FALSE;
    if (g_selKind == K_GROUP)
        return g_groups[g_selIdx].expanded;
    return TRUE;
}

/* ------------------------------------------------------------------ tree paint */

static void DrawTree(HDC dc, RECT rc)
{
    HBRUSH wb = CreateSolidBrush(C_LISTBG);
    RECT cr;
    int i;

    GetClientRect(g_hTree, &cr);
    FillRect(dc, &cr, wb);
    DeleteObject(wb);

    SetBkMode(dc, TRANSPARENT);

    for (i = 0; i < g_nRows; i++) {
        int y = g_rows[i].y - g_scroll;
        int h = g_rows[i].h;
        RECT rowr;
        BOOL sel;

        if (y + h < 0 || y > cr.bottom) continue;
        SetRect(&rowr, 0, y, cr.right, y + h);

        sel = (g_selKind == g_rows[i].kind && g_selIdx == g_rows[i].idx);

        if (g_rows[i].kind == K_GROUP) {
            int g = g_rows[i].idx;
            int on = GroupOnline(g), tot;
            WCHAR cnt[48];
            WCHAR nm[40];
            SIZE sz;
            int tx = 16;

            tot = (g == OFFLINE_GROUP) ? g_nContacts : GroupTotal(g);

            if (sel) {
                HBRUSH yb = CreateSolidBrush(C_GROUPHI);
                FillRect(dc, &rowr, yb);
                DeleteObject(yb);
            }

            lstrcpynW(nm, g_groups[g].name, 40);
            wsprintfW(cnt, L" (%d/%d)", on, tot);

            /* expander */
            {
                POINT p[3];
                int cx = 6, cy = y + 9;
                if (g_groups[g].expanded) {
                    p[0].x = cx - 3; p[0].y = cy - 2;
                    p[1].x = cx + 4; p[1].y = cy - 2;
                    p[2].x = cx;     p[2].y = cy + 3;
                } else {
                    p[0].x = cx - 2; p[0].y = cy - 3;
                    p[1].x = cx - 2; p[1].y = cy + 4;
                    p[2].x = cx + 3; p[2].y = cy;
                }
                SelectObject(dc, g_fUI);
                SetTextColor(dc, C_TEXT);
                SetDCBrushColor(dc, C_TEXT);
                {
                    HBRUSH ob = (HBRUSH)SelectObject(dc, GetStockObject(DC_BRUSH));
                    HPEN op = (HPEN)SelectObject(dc, GetStockObject(NULL_PEN));
                    Polygon(dc, p, 3);
                    SelectObject(dc, ob);
                    SelectObject(dc, op);
                }
            }

            SelectObject(dc, g_fUIBold);
            SetTextColor(dc, g == OFFLINE_GROUP ? C_GRAYTXT : C_TEXT);
            GetTextExtentPoint32W(dc, nm, lstrlenW(nm), &sz);
            TextOutW(dc, tx, y + (h - sz.cy) / 2, nm, lstrlenW(nm));

            SelectObject(dc, g_fUI);
            SetTextColor(dc, g == OFFLINE_GROUP ? C_GRAYTXT : C_TEXT);
            TextOutW(dc, tx + sz.cx, y + (h - sz.cy) / 2, cnt, lstrlenW(cnt));

        } else {
            int ci = g_rows[i].idx;
            Contact* c = &g_contacts[ci];
            COLORREF col = C_TEXT;
            UINT style = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS;
            RECT tr;

            if (sel) {
                HBRUSH sb = CreateSolidBrush(C_SELBG);
                FillRect(dc, &rowr, sb);
                DeleteObject(sb);
                col = C_SELTEXT;
            } else if (c->status == ST_OFFLINE) {
                col = C_GRAYTXT;
            } else if (c->status == ST_AWAY) {
                col = C_AWAY;
            }

            DrawBuddyIcon(dc, 24, y + 1, c->color, c->status);

            SetRect(&tr, 44, y, cr.right - 4, y + h);
            SelectObject(dc, (c->unread > 0 && !sel) ? g_fUIBold : g_fUI);
            SetTextColor(dc, col);
            DrawTextW(dc, c->name, -1, &tr, style);

            if (c->unread > 0 && !sel) {
                SetTextColor(dc, RGB(200, 0, 0));
                tr.left = cr.right - 18;
                DrawTextW(dc, L"*", -1, &tr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            }
        }
    }
}

LRESULT CALLBACK AimTreeProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc, cr;
        HDC mem;
        HBITMAP bmp, ob;
        GetClientRect(hwnd, &rc);
        mem = CreateCompatibleDC(dc);
        bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
        ob = (HBITMAP)SelectObject(mem, bmp);

        BuildRows();
        ClampScroll();
        DrawTree(mem, rc);

        GetClientRect(hwnd, &cr);
        if (g_selKind != K_NONE && SelectedVisible()) {
            int i;
            for (i = 0; i < g_nRows; i++) {
                if (g_rows[i].kind == g_selKind && g_rows[i].idx == g_selIdx) {
                    RECT fr;
                    int y = g_rows[i].y - g_scroll;
                    SetRect(&fr, 1, y + 1, cr.right - 2, y + g_rows[i].h - 1);
                    if (GetFocus() == hwnd) DrawFocusRect(mem, &fr);
                    break;
                }
            }
        }

        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, ob);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_LBUTTONDOWN: {
        int my = (short)HIWORD(lp);
        int mx = (short)LOWORD(lp);
        int y = my + g_scroll;
        int i;
        BuildRows();
        for (i = 0; i < g_nRows; i++) {
            if (y >= g_rows[i].y && y < g_rows[i].y + g_rows[i].h) {
                SetFocus(hwnd);
                if (g_rows[i].kind == K_GROUP) {
                    int g = g_rows[i].idx;
                    g_selKind = K_GROUP;
                    g_selIdx = g;
                    if (mx < 16) {
                        g_groups[g].expanded = !g_groups[g].expanded;
                        ClampScroll();
                        UpdateScrollbar();
                    }
                } else {
                    g_selKind = K_BUDDY;
                    g_selIdx = g_rows[i].idx;
                    MarkRead(g_rows[i].idx);
                }
                InvalidateRect(hwnd, NULL, FALSE);
                break;
            }
        }
        return 0;
    }
    case WM_LBUTTONDBLCLK: {
        int y = (short)HIWORD(lp) + g_scroll;
        int i;
        BuildRows();
        for (i = 0; i < g_nRows; i++) {
            if (y >= g_rows[i].y && y < g_rows[i].y + g_rows[i].h) {
                if (g_rows[i].kind == K_GROUP) {
                    int g = g_rows[i].idx;
                    g_groups[g].expanded = !g_groups[g].expanded;
                    ClampScroll();
                    UpdateScrollbar();
                } else {
                    CreateImWindow(g_rows[i].idx);
                }
                InvalidateRect(hwnd, NULL, FALSE);
                break;
            }
        }
        return 0;
    }
    case WM_KEYDOWN: {
        int pos = -1, i;
        BuildRows();
        for (i = 0; i < g_nRows; i++)
            if (g_rows[i].kind == g_selKind && g_rows[i].idx == g_selIdx) { pos = i; break; }

        if (wp == VK_DOWN || wp == VK_UP) {
            int np = (pos < 0) ? 0 : pos + (wp == VK_DOWN ? 1 : -1);
            if (np < 0) np = 0;
            if (np >= g_nRows) np = g_nRows - 1;
            g_selKind = g_rows[np].kind;
            g_selIdx = g_rows[np].idx;
            if (g_selKind == K_BUDDY) MarkRead(g_selIdx);
            EnsureVisible(g_selKind, g_selIdx);
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        if (wp == VK_RIGHT && g_selKind == K_GROUP) {
            g_groups[g_selIdx].expanded = TRUE;
            UpdateScrollbar();
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        if (wp == VK_LEFT && g_selKind == K_GROUP) {
            g_groups[g_selIdx].expanded = FALSE;
            ClampScroll();
            UpdateScrollbar();
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        if (wp == VK_RETURN && g_selKind == K_BUDDY) {
            CreateImWindow(g_selIdx);
            return 0;
        }
        break;
    }
    case WM_MOUSEWHEEL: {
        int d = (short)HIWORD(wp);
        g_scroll -= (d / WHEEL_DELTA) * 3 * 17;
        ClampScroll();
        UpdateScrollbar();
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_VSCROLL: {
        SCROLLINFO si;
        int pos = g_scroll;
        switch (LOWORD(wp)) {
        case SB_LINEUP:   pos -= 17; break;
        case SB_LINEDOWN: pos += 17; break;
        case SB_PAGEUP:   pos -= 100; break;
        case SB_PAGEDOWN: pos += 100; break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION:
            ZeroMemory(&si, sizeof(si));
            si.cbSize = sizeof(si);
            si.fMask = SIF_TRACKPOS;
            GetScrollInfo(hwnd, SB_VERT, &si);
            pos = si.nTrackPos;
            break;
        }
        g_scroll = pos;
        ClampScroll();
        UpdateScrollbar();
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_LBUTTONUP:
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* ------------------------------------------------------------------ helpers used by im.cpp */

void RefreshBuddyList(void)
{
    if (g_hTree) InvalidateRect(g_hTree, NULL, FALSE);
    if (g_hMain) InvalidateRect(g_hMain, NULL, FALSE);
}

void BuddyChanged(void)
{
    RefreshBuddyList();
}

BOOL IsImOpen(int contact);

void MarkRead(int contact)
{
    if (contact < 0 || contact >= g_nContacts) return;
    if (g_contacts[contact].unread) {
        g_unreadTotal -= g_contacts[contact].unread;
        if (g_unreadTotal < 0) g_unreadTotal = 0;
        g_contacts[contact].unread = 0;
        RefreshBuddyList();
    }
}

static void TrayRemove(void)
{
    if (g_inTray) {
        Shell_NotifyIconW(NIM_DELETE, &g_nid);
        g_inTray = FALSE;
    }
}

static void TrayAdd(HWND hwnd)
{
    if (g_inTray) return;
    ZeroMemory(&g_nid, sizeof(g_nid));
    g_nid.cbSize = (DWORD)FIELD_OFFSET(NOTIFYICONDATAW, guidItem);
    g_nid.hWnd = hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAY;
    g_nid.hIcon = LoadIconW(g_hInst, MAKEINTRESOURCEW(IDI_APP));
    wsprintfW(g_nid.szTip, L"AIMgram %s - %s", APP_VER, g_myName);
    if (!Shell_NotifyIconW(NIM_ADD, &g_nid)) {
        /* XP and older shells only know the V2 layout */
        g_nid.cbSize = (DWORD)FIELD_OFFSET(NOTIFYICONDATAW, guidItem);
        if (!Shell_NotifyIconW(NIM_ADD, &g_nid)) return;
    }
    g_inTray = TRUE;
}

static void TrayBalloon(const WCHAR* text)
{
    if (!g_inTray) return;
    lstrcpynW(g_nid.szInfoTitle, L"AIM", 63);
    lstrcpynW(g_nid.szInfo, text, 255);
    g_nid.dwInfoFlags = NIIF_INFO;
    g_nid.uTimeout = 4000;
    g_nid.uFlags = NIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}

static void RestoreFromTray(HWND hwnd)
{
    TrayRemove();
    ShowWindow(hwnd, SW_SHOW);
    ShowWindow(hwnd, SW_RESTORE);
    SetForegroundWindow(hwnd);
}

static void UpdateTitle(void)
{
    WCHAR t[200];
    if (!g_hMain) return;
    if (g_unreadTotal > 0 && g_blink)
        wsprintfW(t, L"*** AIMgram %s - %s's Buddy List", APP_VER, g_myName);
    else
        wsprintfW(t, L"AIMgram %s - %s's Buddy List", APP_VER, g_myName);
    if (g_away) lstrcatW(t, L" [Away]");
    SetWindowTextW(g_hMain, t);
}

/* ------------------------------------------------------------------ main window */

static void DrawTab(HDC dc, RECT r, const WCHAR* text, BOOL active)
{
    DrawButtonFace(dc, r, FALSE, FALSE);
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, g_fUI);
    SetTextColor(dc, active ? C_TEXT : C_GRAYTXT);
    DrawTextW(dc, text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    if (active) {
        RECT t;
        SetRect(&t, r.left + 2, r.bottom - 2, r.right - 2, r.bottom - 1);
        SetDCBrushColor(dc, C_LIGHT2);
        FillRect(dc, &t, (HBRUSH)GetStockObject(DC_BRUSH));
    }
}

static void LayoutMain(HWND hwnd)
{
    RECT r;
    GetClientRect(hwnd, &r);
    if (g_hTree) {
        MoveWindow(g_hTree, 6, 86, r.right - 12, r.bottom - 86 - 26, TRUE);
    }
}

LRESULT CALLBACK AimBuddyProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (g_wmTaskbar && msg == g_wmTaskbar) {
        if (g_inTray) { g_inTray = FALSE; TrayAdd(hwnd); }
        return 0;
    }
    switch (msg) {
    case WM_CREATE: {
        HMENU m = CreateMenu();
        HMENU my = CreatePopupMenu();
        HMENU people = CreatePopupMenu();
        HMENU help = CreatePopupMenu();

        AppendMenuW(my, MF_STRING, IDM_SIGNON, L"Sign On / Switch Account...");
        AppendMenuW(my, MF_STRING, IDM_SIGNOFF, L"Sign Off");
        AppendMenuW(my, MF_SEPARATOR, 0, NULL);
        AppendMenuW(my, MF_STRING, IDM_AWAY, L"I'm Away");
        AppendMenuW(my, MF_STRING, IDM_REFRESH, L"Refresh Buddy List");
        {
            static const WCHAR* tn[] = { L"AIM Classic", L"XP Luna", L"Vista Aero", L"7 Aero",
                                         L"8 Metro", L"10/11 Fluent", L"AIM Dark" };
            int ti;
            g_hThemeMenu = CreatePopupMenu();
            AppendMenuW(g_hThemeMenu, MF_STRING, IDM_THEME_AUTO, L"Auto (by OS)");
            AppendMenuW(g_hThemeMenu, MF_SEPARATOR, 0, NULL);
            for (ti = 0; ti < 7; ti++)
                AppendMenuW(g_hThemeMenu, MF_STRING, IDM_THEME_BASE + ti, tn[ti]);
            AppendMenuW(my, MF_POPUP, (UINT_PTR)g_hThemeMenu, L"Themes");
        }
        AppendMenuW(my, MF_STRING, IDM_PREFS, L"Preferences...");
        AppendMenuW(my, MF_SEPARATOR, 0, NULL);
        AppendMenuW(my, MF_STRING, IDM_EXIT, L"Exit");

        AppendMenuW(people, MF_STRING, IDM_ADDBUDDY, L"Add Buddy...");
        AppendMenuW(people, MF_STRING, IDM_FIND, L"Find...");

        AppendMenuW(help, MF_STRING, IDM_ABOUT, L"About AIM");

        AppendMenuW(m, MF_POPUP, (UINT_PTR)my, L"My AIM");
        AppendMenuW(m, MF_POPUP, (UINT_PTR)people, L"People");
        AppendMenuW(m, MF_POPUP, (UINT_PTR)help, L"Help");
        SetMenu(hwnd, m);
        CheckThemeMenu();
        g_wmTaskbar = RegisterWindowMessageW(L"TaskbarCreated");

        g_hMain = hwnd;
        g_hTree = CreateWindowExW(0, L"AimTree", L"",
                                  WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP,
                                  6, 86, 260, 400, hwnd, NULL, g_hInst, NULL);
        SendMessageW(g_hTree, WM_SETFONT, (WPARAM)g_fUI, FALSE);

        UpdateTitle();
        SetTimer(hwnd, 1, 1000, NULL);
        PostMessageW(hwnd, WM_SIZE, 0, 0);
        return 0;
    }
    case WM_SIZE:
        LayoutMain(hwnd);
        return 0;
    case WM_SYSCOMMAND:
        if ((wp & 0xFFF0) == SC_MINIMIZE) {
            ShowWindow(hwnd, SW_HIDE);
            TrayAdd(hwnd);
            return 0;
        }
        break;
    case WM_TRAY:
        if (LOWORD(lp) == WM_LBUTTONDBLCLK) { RestoreFromTray(hwnd); return 0; }
        if (LOWORD(lp) == WM_RBUTTONUP) {
            POINT pt;
            HMENU tm = CreatePopupMenu();
            AppendMenuW(tm, MF_STRING | MF_GRAYED, 0, L"AIM - double-click to open");
            AppendMenuW(tm, MF_SEPARATOR, 0, NULL);
            AppendMenuW(tm, MF_STRING, IDM_SHOW, L"Open Buddy List");
            AppendMenuW(tm, MF_STRING | (g_away ? MF_CHECKED : 0), IDM_AWAY, L"I'm Away");
            AppendMenuW(tm, MF_SEPARATOR, 0, NULL);
            AppendMenuW(tm, MF_STRING, IDM_EXIT, L"Exit");
            GetCursorPos(&pt);
            SetForegroundWindow(hwnd);
            {
                int cmd = TrackPopupMenu(tm, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, NULL);
                DestroyMenu(tm);
                PostMessage(hwnd, WM_NULL, 0, 0);
                if (cmd == IDM_SHOW) RestoreFromTray(hwnd);
                else if (cmd == IDM_EXIT) { g_exitApp = TRUE; DestroyWindow(hwnd); }
                else if (cmd == IDM_AWAY) SendMessage(hwnd, WM_COMMAND, IDM_AWAY, 0);
            }
            return 0;
        }
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mm = (MINMAXINFO*)lp;
        mm->ptMinTrackSize.x = 250;
        mm->ptMinTrackSize.y = 340;
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        HDC pdc = dc;
        HDC mem;
        HBITMAP bmp, ob;
        RECT r, br, st;
        GetClientRect(hwnd, &r);
        mem = CreateCompatibleDC(pdc);
        bmp = CreateCompatibleBitmap(pdc, r.right > 0 ? r.right : 1, r.bottom > 0 ? r.bottom : 1);
        ob = (HBITMAP)SelectObject(mem, bmp);
        dc = mem;

        SetDCBrushColor(dc, C_FACE);
        FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));

        SetRect(&br, 0, 0, r.right, 60);
        DrawBanner(dc, br, FALSE);
        FillBevelThin(dc, br, TRUE);

        /* tabs */
        {
            RECT t1, t2;
            SetRect(&t1, 8, 62, 76, 84);
            SetRect(&t2, 78, 62, 156, 84);
            DrawTab(dc, t1, L"Online", g_activeTab == 0);
            DrawTab(dc, t2, L"List Setup", g_activeTab == 1);
        }

        /* list frame */
        {
            RECT lf;
            SetRect(&lf, 4, 84, r.right - 4, r.bottom - 24);
            FillBevel(dc, lf, FALSE);
        }

        /* status bar */
        SetRect(&st, 0, r.bottom - 24, r.right, r.bottom);
        FillBevel(dc, st, FALSE);
        {
            WCHAR txt[128];
            int on = 0, unreadChats = 0, i;
            for (i = 0; i < g_nContacts; i++) {
                if (g_contacts[i].status != ST_OFFLINE) on++;
                if (g_contacts[i].unread) unreadChats++;
            }
            SelectObject(dc, g_fSmall);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, C_TEXT);
            if (g_useTelegram) wsprintfW(txt, L"Unread: %d chats", unreadChats);
            else wsprintfW(txt, L"Online: %d/%d", on, g_nContacts);
            {
                RECT tr;
                SetRect(&tr, 8, r.bottom - 21, r.right - 8, r.bottom - 3);
                DrawTextW(dc, txt, -1, &tr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            }
            SetTextColor(dc, C_GRAYTXT);
            if (g_useTelegram) wsprintfW(txt, L"AIMgram %s  -  Telegram", APP_VER);
            else wsprintfW(txt, L"AIMgram %s  (demo build)", APP_VER);
            {
                RECT tr;
                SetRect(&tr, 8, r.bottom - 21, r.right - 8, r.bottom - 3);
                DrawTextW(dc, txt, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            }
        }
        BitBlt(pdc, 0, 0, r.right, r.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, ob);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int mx = (short)LOWORD(lp);
        int my = (short)HIWORD(lp);
        if (my >= 62 && my <= 84) {
            if (mx >= 8 && mx <= 76) g_activeTab = 0;
            else if (mx >= 78 && mx <= 156) g_activeTab = 1;
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDM_EXIT:
            g_exitApp = TRUE;
            DestroyWindow(hwnd);
            return 0;
        case IDM_SIGNON:
            CreateLoginWindow();
            return 0;
        case IDM_SIGNOFF:
            CreateLoginWindow();
            DestroyWindow(hwnd);
            return 0;
        case IDM_SHOW:
            RestoreFromTray(hwnd);
            return 0;
        case IDM_AWAY: {
            HMENU m = GetMenu(hwnd);
            g_away = !g_away;
            g_awayMenuChecked = g_away;
            CheckMenuItem(m, IDM_AWAY, MF_BYCOMMAND | (g_away ? MF_CHECKED : MF_UNCHECKED));
            UpdateTitle();
            RefreshBuddyList();
            return 0;
        }
        case IDM_THEME_AUTO:
        case IDM_THEME_BASE: case IDM_THEME_BASE + 1: case IDM_THEME_BASE + 2:
        case IDM_THEME_BASE + 3: case IDM_THEME_BASE + 4: case IDM_THEME_BASE + 5:
        case IDM_THEME_BASE + 6: {
            int cmd = LOWORD(wp);
            int sel = (cmd == IDM_THEME_AUTO) ? -1 : (cmd - IDM_THEME_BASE);
            WCHAR ini[MAX_PATH], v[16];
            WCHAR d[MAX_PATH];
            g_themeSel = sel;
            ApplyTheme(sel < 0 ? AutoTheme() : sel);
            CheckThemeMenu();
            ApplyThemeToWindows();
            RefreshBuddyList();
            ExeDir(d, MAX_PATH);
            lstrcpyW(ini, d); lstrcatW(ini, L"aimtg.ini");
            wsprintfW(v, L"%d", sel);
            WritePrivateProfileStringW(L"ui", L"theme", v, ini);
            return 0;
        }
        case IDM_REFRESH:
            TgRefresh();
            return 0;
        case IDM_PREFS:
            MessageBoxW(hwnd, L"Настройки появятся вместе с Telegram-слоем.", L"AIM",
                        MB_OK | MB_ICONINFORMATION);
            return 0;
        case IDM_ADDBUDDY:
            MessageBoxW(hwnd, L"Добавление контактов будет браться из Telegram.", L"AIM",
                        MB_OK | MB_ICONINFORMATION);
            return 0;
        case IDM_FIND:
            MessageBoxW(hwnd, L"Поиск по контактам появится позже.", L"AIM",
                        MB_OK | MB_ICONINFORMATION);
            return 0;
        case IDM_ABOUT:
            MessageBoxW(hwnd,
                        L"AIMgram 5.9.3797 (AIM-style Telegram client)\n\n"
                        L"Native Win32, one exe, XP/Vista friendly.\n"
                        L"Telegram MTProto layer is under construction.",
                        L"About AIM", MB_OK | MB_ICONINFORMATION);
            return 0;
        }
        break;
    case WM_TIMER:
        if (wp == 1) {
            g_tick++;
            if (g_useTelegram) {
                g_tg_pollTick++;
                if ((g_tg_pollTick % 4) == 0) TgPoll();
            }
            if (g_unreadTotal > 0) {
                g_blink = !g_blink;
                UpdateTitle();
            } else if (g_blink) {
                g_blink = FALSE;
                UpdateTitle();
            }

            if (g_demo && g_tick >= g_nextMsg) {
                static const WCHAR* msgs[] = {
                    L"hey", L"what's up?", L"lol", L"brb", L"did you see that?",
                    L"haha yeah", L"omg", L":)", L"i'm so bored", L"wanna chat?",
                    L"what r u doing", L"gtg soon", L"call me later"
                };
                int tries, idx = -1;
                for (tries = 0; tries < 40; tries++) {
                    int k = rand() % g_nContacts;
                    if (g_contacts[k].status != ST_OFFLINE) { idx = k; break; }
                }
                if (idx >= 0) {
                    const WCHAR* m = msgs[rand() % (sizeof(msgs) / sizeof(msgs[0]))];
                    AddHistory(idx, g_contacts[idx].name, m, FALSE, FALSE);
                    if (IsImOpen(idx)) {
                        ImDeliver(idx);
                        SoundPlay(IDW_IMRCV);
                    } else {
                        g_contacts[idx].unread++;
                        g_unreadTotal++;
                        SoundPlay(IDW_IMRCV);
                        FlashWindow(hwnd, TRUE);
                    }
                    if (g_inTray) {
                        WCHAR b[256];
                        wsprintfW(b, L"%s: %s", g_contacts[idx].name, m);
                        TrayBalloon(b);
                    }
                    RefreshBuddyList();
                }
                g_nextMsg = g_tick + 18 + (rand() % 22);
            }
        }
        return 0;
    case WM_CLOSE:
        g_exitApp = TRUE;
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        TrayRemove();
        g_hMain = 0;
        DestroyAllIm();
        if (g_exitApp) PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void CreateMainWindow(void)
{
    WCHAR t[200];
    if (g_hMain) {
        ShowWindow(g_hMain, SW_SHOW);
        SetForegroundWindow(g_hMain);
        return;
    }
    wsprintfW(t, L"AIMgram %s - %s's Buddy List", APP_VER, g_myName);
    g_hMain = CreateWindowExW(0, L"AimBuddy", t,
                              WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX | WS_CLIPCHILDREN,
                              CW_USEDEFAULT, CW_USEDEFAULT, 286, 560,
                              NULL, NULL, g_hInst, NULL);
    if (!g_hMain) return;
    ShowWindow(g_hMain, SW_SHOW);
    UpdateWindow(g_hMain);
    SoundPlay(IDW_WELCOME);
}


/* ---------------------------------------------------------------- telegram glue */

static void U8toW(const char* s, WCHAR* out, int cap)
{
    if (!s) { out[0] = 0; return; }
    MultiByteToWideChar(CP_UTF8, 0, s, -1, out, cap);
    out[cap - 1] = 0;
}

static void WtoU8(const WCHAR* s, char* out, int cap)
{
    WideCharToMultiByte(CP_UTF8, 0, s, -1, out, cap, NULL, NULL);
    out[cap - 1] = 0;
}

static void ExeDir(WCHAR* out, int cap)
{
    WCHAR* p;
    GetModuleFileNameW(NULL, out, cap);
    p = wcsrchr(out, L'\\');
    if (p) p[1] = 0;
}

static void TgLog(const char* msg)
{
    WCHAR dir[MAX_PATH];
    char path[MAX_PATH];
    FILE* f;
    ExeDir(dir, MAX_PATH);
    WideCharToMultiByte(CP_ACP, 0, dir, -1, path, MAX_PATH, NULL, NULL);
    strncat(path, "aimgram.log", MAX_PATH - strlen(path) - 1);
    f = fopen(path, "a");
    if (f) { fprintf(f, "%lu %s\n", (unsigned long)GetTickCount(), msg); fclose(f); }
}

static void TgStatus(const char* msg)
{
    U8toW(msg, g_tgStatus, 256);
    TgLog(msg);
}

static WCHAR g_cachePathW[MAX_PATH];
static char  g_cachePathA[MAX_PATH];
static char  g_sessPathA[MAX_PATH];

static void TgApplyDialogs(TgDialog* d, int n, int total)
{
    int i;

    g_nGroups = 0;
    lstrcpynW(g_groups[0].name, L"Pinned", 40);
    lstrcpynW(g_groups[1].name, L"Buddies", 40);
    lstrcpynW(g_groups[2].name, L"Groups & Channels", 40);
    lstrcpynW(g_groups[3].name, L"Archive", 40);
    g_nGroups = 4;
    for (i = 0; i < 4; i++) g_groups[i].expanded = (i != 3);

    for (i = 0; i < MAX_CONTACTS; i++) {
        g_hist[i].n = 0;
        g_tg_last[i] = 0;
    }
    g_nContacts = 0;
    g_unreadTotal = 0;

    for (i = 0; i < n; i++) {
        WCHAR title[128];
        int grp, ci;
        if (!d[i].title[0]) continue;
        if (d[i].pinned) grp = 0;
        else if (d[i].folder_id == 1) grp = 3;
        else if (d[i].type == 1) grp = 1;
        else grp = 2;
        U8toW(d[i].title, title, 128);
        ci = AddContact(title, grp, ST_ONLINE);
        if (ci < 0) break;
        g_contacts[ci].tg_type = d[i].type;
        g_contacts[ci].tg_id = d[i].id;
        g_contacts[ci].tg_access = d[i].access_hash;
        g_contacts[ci].unread = d[i].unread;
        g_unreadTotal += d[i].unread;
    }
    (void)total;
}

static int TgFetchAll(TgDialog* d, int max, int* total, char* err, int errlen)
{
    int n, n2 = 0, t2 = 0;
    *total = 0;
    n = tg_fetch_dialogs(&g_tg, d, max - 100, total, 0, err, errlen);
    if (n < 0) return -1;
    if (max - n > 0) {
        n2 = tg_fetch_dialogs(&g_tg, d + n, max - n, &t2, 1, err, errlen);
        if (n2 < 0) n2 = 0;
    }
    return n + n2;
}

int TgInit(void)
{
    WCHAR dir[MAX_PATH], ini[MAX_PATH], sess[MAX_PATH];
    char err[256];
    static TgDialog d[400];
    int api_id, n = 0, cn = 0, total = 0, ctotal = 0;
    char curSess[64];
    int migrated = 0;

    ExeDir(dir, MAX_PATH);
    lstrcpyW(ini, dir); lstrcatW(ini, L"aimtg.ini");
    lstrcpyW(sess, dir); lstrcatW(sess, L"login.session");
    lstrcpyW(g_cachePathW, dir); lstrcatW(g_cachePathW, L"dialogs.cache");
    WideCharToMultiByte(CP_ACP, 0, g_cachePathW, -1, g_cachePathA, MAX_PATH, NULL, NULL);
    WideCharToMultiByte(CP_ACP, 0, sess, -1, g_sessPathA, MAX_PATH, NULL, NULL);

    api_id = GetPrivateProfileIntW(L"telegram", L"api_id", 0, ini);
    if (!api_id) {
        TgStatus("Telegram: aimtg.ini not found or api_id missing");
        return 0;
    }

    curSess[0] = 0;
    {
        char sessA[MAX_PATH];
        if (tg_session_get_current(curSess, sizeof(curSess))) {
            tg_session_path(curSess, sessA, sizeof(sessA));
            if (GetFileAttributesA(sessA) == INVALID_FILE_ATTRIBUTES)
                WideCharToMultiByte(CP_ACP, 0, sess, -1, sessA, MAX_PATH, NULL, NULL);
        } else {
            WideCharToMultiByte(CP_ACP, 0, sess, -1, sessA, MAX_PATH, NULL, NULL);
            if (GetFileAttributesA(sessA) != INVALID_FILE_ATTRIBUTES) {
                char sdir[MAX_PATH], dst[MAX_PATH];
                tg_sessions_dir(sdir, MAX_PATH);
                _snprintf(dst, sizeof(dst), "%s\\account1.session", sdir);
                CopyFileA(sessA, dst, FALSE);
                DeleteFileA(sessA);
                lstrcpyA(curSess, "account1.session");
                tg_session_set_current(curSess);
                lstrcpyA(sessA, dst);
                migrated = 1;
            }
        }
        if (tg_open(&g_tg, sessA, api_id, err, sizeof(err)) != 0) {
            char m[300];
            sprintf(m, "Telegram: session open failed: %s", err);
            TgStatus(m);
            return 0;
        }
    }
    if (tg_fetch_self(&g_tg, err, sizeof(err)) != 0) {
        char m[300];
        sprintf(m, "Telegram: auth failed: %s", err);
        TgStatus(m);
        tg_close(&g_tg);
        return 0;
    }
    if (g_tg.self_name[0]) U8toW(g_tg.self_name, g_myName, 64);
    strncpy(g_selfNameU, g_tg.self_name, sizeof(g_selfNameU) - 1);
    strncpy(g_selfUserU, g_tg.self_username, sizeof(g_selfUserU) - 1);
    if (migrated) tg_session_save_meta(curSess, "", g_tg.self_name, g_tg.self_username, api_id);
    else if (curSess[0]) tg_session_update_name(curSess, g_tg.self_name, g_tg.self_username);

    g_tgStatus[0] = 0;
    if (tg_cache_load(g_cachePathA, d, 400, &cn, &ctotal) == 0 && cn > 0) {
        TgApplyDialogs(d, cn, ctotal);
        g_useTelegram = TRUE;
        g_demo = FALSE;
        TgLog("ready from cache");
        return 1;
    }

    n = TgFetchAll(d, 400, &total, err, sizeof(err));
    if (n <= 0) {
        char m[300];
        sprintf(m, "Telegram: dialogs failed: %s", err);
        TgStatus(m);
        tg_close(&g_tg);
        return 0;
    }
    tg_cache_save(g_cachePathA, d, n, total);
    TgApplyDialogs(d, n, total);
    g_useTelegram = TRUE;
    g_demo = FALSE;
    return 1;
}

void TgRefresh(void)
{
    static TgDialog d[400];
    char err[256];
    int n, total = 0;

    if (!g_useTelegram) return;
    n = TgFetchAll(d, 400, &total, err, sizeof(err));
    if (n <= 0) {
        WCHAR w[256];
        U8toW(err, w, 256);
        MessageBoxW(g_hMain, w, L"AIM - refresh failed", MB_OK | MB_ICONWARNING);
        return;
    }
    tg_cache_save(g_cachePathA, d, n, total);
    TgApplyDialogs(d, n, total);
    if (g_hTree) InvalidateRect(g_hTree, NULL, FALSE);
    RefreshBuddyList();
}

void TgShutdown(void)
{
    if (g_useTelegram) {
        tg_close(&g_tg);
        g_useTelegram = FALSE;
    }
}

int TgLoadHistory(int contact)
{
    static TgMsg m[80];
    char err[256];
    int n, i, dl = 0;

    if (!g_useTelegram || contact < 0 || contact >= g_nContacts) return 0;
    if (!g_contacts[contact].tg_type) return 0;
    n = tg_fetch_history(&g_tg, g_contacts[contact].tg_type, g_contacts[contact].tg_id,
                         g_contacts[contact].tg_access, 50, m, 80, err, sizeof(err));
    if (n < 0) return 0;

    for (i = 0; i < g_hist[contact].n; i++)
        FreeMsgMedia(&g_hist[contact].v[i]);
    g_hist[contact].n = 0;
    for (i = n - 1; i >= 0; i--) {
        WCHAR from[64], text[1200];
        U8toW(m[i].from, from, 64);
        U8toW(m[i].text, text, 1200);
        AddHistoryTime(contact, from, text, m[i].out, FALSE, m[i].date);
        if (g_hist[contact].n > 0) {
            Msg* mm = &g_hist[contact].v[g_hist[contact].n - 1];
            mm->media_kind = m[i].media_kind;
            mm->media_w = m[i].media_w;
            mm->media_h = m[i].media_h;
            mm->media_id = m[i].media_id;
            mm->media_access = m[i].media_access;
            mm->media_dc = m[i].media_dc;
            mm->mref = 0;
            mm->mreflen = 0;
            if (m[i].mreflen > 0) {
                mm->mref = (unsigned char*)malloc(m[i].mreflen);
                if (mm->mref) {
                    memcpy(mm->mref, m[i].mref, m[i].mreflen);
                    mm->mreflen = m[i].mreflen;
                }
            }
            mm->img[0] = 0;
            mm->pic = 0;
            mm->bmp = 0;
            mm->bmp_w = mm->bmp_h = 0;
        }
    }
    /* Newest messages are at the bottom of the IM window, so fetch their
       previews first; older ones stay as [photo]/[video] labels. */
    for (i = 0; i < n; i++) {
        Msg* mm;
        char exeA[MAX_PATH], dirA[MAX_PATH], apath[MAX_PATH];

        if (!(m[i].media_kind && m[i].thumb[0])) continue;
        mm = &g_hist[contact].v[(n - 1) - i];
        GetModuleFileNameA(NULL, exeA, MAX_PATH);
        {
            char* q = strrchr(exeA, '\\');
            if (q) q[1] = 0;
        }
        lstrcpyA(dirA, exeA);
        lstrcatA(dirA, "media_cache");
        CreateDirectoryA(dirA, NULL);
        wsprintfA(apath, "%s\\%I64d.jpg", dirA, (long long)m[i].media_id);
        if (GetFileAttributesA(apath) != INVALID_FILE_ATTRIBUTES) {
            lstrcpynA(mm->img, apath, sizeof(mm->img) - 1);
        } else if (dl < 10) {
            dl++;
            if (tg_download_preview(&g_tg, &m[i], apath, err, sizeof(err)) == 0)
                lstrcpynA(mm->img, apath, sizeof(mm->img) - 1);
        }
        if (!mm->img[0] && mm->text[0] == 0)
            lstrcpynW(mm->text, m[i].media_kind == 2 ? L"[video]" : L"[photo]", 1200);
    }
    g_tg_last[contact] = n > 0 ? m[0].id : 0;
    return 1;
}

int TgSaveFullImage(int contact, int msgIndex, char* out, int cap)
{
    char exeA[MAX_PATH], dirA[MAX_PATH], apath[MAX_PATH], err[256];
    Msg* m;

    if (!g_useTelegram || contact < 0 || contact >= g_nContacts) return -1;
    if (msgIndex < 0 || msgIndex >= g_hist[contact].n) return -1;
    m = &g_hist[contact].v[msgIndex];
    if (!m->media_id || !m->media_kind) return -1;

    GetModuleFileNameA(NULL, exeA, MAX_PATH);
    {
        char* q = strrchr(exeA, '\\');
        if (q) q[1] = 0;
    }
    lstrcpyA(dirA, exeA);
    lstrcatA(dirA, "media_cache");
    CreateDirectoryA(dirA, NULL);
    wsprintfA(apath, "%s\\%I64d_big.jpg", dirA, (long long)m->media_id);
    if (GetFileAttributesA(apath) == INVALID_FILE_ATTRIBUTES) {
        if (tg_download_full(&g_tg, m->media_kind, m->media_id, m->media_access,
                             m->media_dc, m->mref, m->mreflen, apath,
                             err, sizeof(err)) != 0)
            return -1;
    }
    lstrcpynA(out, apath, cap);
    return 0;
}

int TgSend(int contact, const WCHAR* text)
{
    char utf[4096], err[256];
    if (!g_useTelegram || contact < 0 || contact >= g_nContacts) return -1;
    if (!g_contacts[contact].tg_type) return -1;
    WtoU8(text, utf, sizeof(utf));
    if (tg_send_text(&g_tg, g_contacts[contact].tg_type, g_contacts[contact].tg_id,
                     g_contacts[contact].tg_access, utf, err, sizeof(err)) != 0) {
        WCHAR w[256];
        U8toW(err, w, 256);
        MessageBoxW(g_hMain, w, L"AIM - send failed", MB_OK | MB_ICONWARNING);
        return -1;
    }
    return 0;
}

void TgPoll(void)
{
    static TgMsg m[32];
    char err[256];
    int i, k, n;
    BOOL changed = FALSE, incoming = FALSE;

    if (!g_useTelegram) return;
    for (i = 0; i < g_nContacts; i++) {
        if (!g_contacts[i].tg_type || !IsImOpen(i)) continue;
        n = tg_fetch_history(&g_tg, g_contacts[i].tg_type, g_contacts[i].tg_id,
                             g_contacts[i].tg_access, 20, m, 32, err, sizeof(err));
        if (n < 0) continue;
        for (k = n - 1; k >= 0; k--) {
            if (m[k].id > g_tg_last[i]) {
                WCHAR from[64], text[1200];
                U8toW(m[k].from, from, 64);
                U8toW(m[k].text, text, 1200);
                AddHistoryTime(i, from, text, m[k].out, FALSE, m[k].date);
                g_tg_last[i] = m[k].id;
                changed = TRUE;
                if (!m[k].out) incoming = TRUE;
            }
        }
        if (changed) {
            TgLoadHistory(i);
            ImDeliver(i);
        }
    }
    if (incoming) SoundPlay(IDW_IMRCV);
    if (changed) RefreshBuddyList();
}

static void CheckThemeMenu(void)
{
    int i;
    if (!g_hThemeMenu) return;
    CheckMenuItem(g_hThemeMenu, IDM_THEME_AUTO, MF_BYCOMMAND |
                  (g_themeSel < 0 ? MF_CHECKED : MF_UNCHECKED));
    for (i = 0; i < 7; i++)
        CheckMenuItem(g_hThemeMenu, IDM_THEME_BASE + i, MF_BYCOMMAND |
                      (g_themeSel == i ? MF_CHECKED : MF_UNCHECKED));
}

static BOOL CALLBACK SetChildFontCB(HWND h, LPARAM lp)
{
    SendMessageW(h, WM_SETFONT, (WPARAM)g_fUI, TRUE);
    return TRUE;
}

static BOOL CALLBACK SetTopFontCB(HWND h, LPARAM lp)
{
    EnumChildWindows(h, SetChildFontCB, 0);
    InvalidateRect(h, NULL, TRUE);
    return TRUE;
}

static void ApplyThemeToWindows(void)
{
    EnumThreadWindows(GetCurrentThreadId(), SetTopFontCB, 0);
    if (g_hTree) {
        SendMessageW(g_hTree, WM_SETFONT, (WPARAM)g_fUI, TRUE);
        InvalidateRect(g_hTree, NULL, FALSE);
    }
}

static void LoadThemeSetting(void)
{
    WCHAR ini[MAX_PATH], d[MAX_PATH];
    ExeDir(d, MAX_PATH);
    lstrcpyW(ini, d); lstrcatW(ini, L"aimtg.ini");
    g_themeSel = GetPrivateProfileIntW(L"ui", L"theme", 0, ini);
    ApplyTheme(g_themeSel < 0 ? AutoTheme() : g_themeSel);
}
/* ------------------------------------------------------------------ registration + entry */

LRESULT CALLBACK ImWndProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK ChatWndProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK LoginWndProc(HWND, UINT, WPARAM, LPARAM);

void RegisterAimClasses(void)
{
    WNDCLASSEXW wc;

    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.hInstance = g_hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hIcon = LoadIconW(g_hInst, MAKEINTRESOURCEW(IDI_APP));
    wc.hIconSm = LoadIconW(g_hInst, MAKEINTRESOURCEW(IDI_APP));

    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = AimBuddyProc;
    wc.lpszClassName = L"AimBuddy";
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassExW(&wc);

    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = AimTreeProc;
    wc.lpszClassName = L"AimTree";
    wc.hbrBackground = NULL;
    RegisterClassExW(&wc);

    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = ImWndProc;
    wc.lpszClassName = L"AimIm";
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassExW(&wc);

    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = ChatWndProc;
    wc.lpszClassName = L"AimChat";
    wc.hbrBackground = NULL;
    RegisterClassExW(&wc);

    wc.style = 0;
    wc.lpfnWndProc = ImageViewProc;
    wc.lpszClassName = L"AimView";
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassExW(&wc);

    wc.style = 0;
    wc.lpfnWndProc = LoginWndProc;
    wc.lpszClassName = L"AimLogin";
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassExW(&wc);

    wc.style = 0;
    wc.lpfnWndProc = WizardProc;
    wc.lpszClassName = L"AimWizard";
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.hIcon = LoadIconW(g_hInst, MAKEINTRESOURCEW(IDI_APP));
    wc.cbWndExtra = 0;
    RegisterClassExW(&wc);

    wc.style = 0;
    wc.lpfnWndProc = AimButtonProc;
    wc.lpszClassName = L"AimBtn";
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.cbWndExtra = sizeof(LONG_PTR);
    RegisterClassExW(&wc);
}

static void MakeDpiAware(void)
{
    HMODULE u = GetModuleHandleW(L"user32.dll");
    typedef BOOL(WINAPI * PSETDPIAWARE)(void);
    PSETDPIAWARE f = (PSETDPIAWARE)GetProcAddress(u, "SetProcessDPIAware");
    if (f) f();
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmd, int show)
{
    MSG msg;
    (void)hPrev; (void)cmd; (void)show;

    g_hInst = hInst;
    OleInitialize(NULL);
    MakeDpiAware();
    UiInit();
    LoadThemeSetting();
    srand(GetTickCount());
    RegisterAimClasses();
    if (TgInit()) {
        CreateMainWindow();
        if (cmd && strstr(cmd, "-open ")) {
            int idx = atoi(strstr(cmd, "-open ") + 6);
            if (idx >= 0 && idx < g_nContacts) CreateImWindow(idx);
        }
    } else {
        SeedContacts();
        CreateLoginWindow();
    }

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    TgShutdown();
    UiShutdown();
    OleUninitialize();
    return (int)msg.wParam;
}
