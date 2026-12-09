/* im.cpp - Instant Message windows, chat view, sign-on window */
#include "ui.h"
#include "tg/tg_client.h"
#include <stdio.h>
#include <stdlib.h>
#include <shellapi.h>
#include <olectl.h>

#define MAX_IMS 8

struct ImWin {
    HWND hwnd;
    HWND chat;
    HWND input;
    HWND send;
    int  contact;
    int  used;
    BOOL bold, italic, underline;
};

static ImWin g_im[MAX_IMS];
static int   g_nIm = 0;
static int   g_chatScroll[MAX_CONTACTS];
static BOOL  g_chatStick[MAX_CONTACTS];
static int   g_chatTotal[MAX_CONTACTS];
static int   g_chatTotalW[MAX_CONTACTS];
static int   g_chatTotalN[MAX_CONTACTS];
static HWND  g_hLogin = 0;
static WNDPROC g_oldEditProc = 0;
static WCHAR g_iniPath[MAX_PATH];

static const WCHAR* IniPath(void)
{
    if (!g_iniPath[0]) {
        WCHAR* p;
        GetModuleFileNameW(NULL, g_iniPath, MAX_PATH);
        p = wcsrchr(g_iniPath, L'\\');
        if (p) p[1] = 0;
        lstrcatW(g_iniPath, L"aimtg.ini");
    }
    return g_iniPath;
}

/* ------------------------------------------------------------------ text help */

static int ChatLineH(HDC dc)
{
    TEXTMETRICW tm;
    SelectObject(dc, g_fChat);
    GetTextMetricsW(dc, &tm);
    return tm.tmHeight + 3;
}

/* Wrap a chunk of text into maxw; returns chars consumed, writes line */
static int WrapChunk(HDC dc, const WCHAR* s, int maxw, WCHAR* out, int cap)
{
    int n = lstrlenW(s);
    int cut = 0, fit = 0;
    SIZE sz;

    if (n <= 0) { if (cap > 0) out[0] = 0; return 0; }
    if (n > cap - 1) n = cap - 1;

    GetTextExtentExPointW(dc, s, n, maxw, &fit, NULL, &sz);
    if (fit >= n) {
        lstrcpynW(out, s, n + 1);
        return n;
    }
    cut = fit;
    if (cut < 1) cut = 1;
    {
        int j;
        for (j = cut; j > 0; j--) {
            if (s[j - 1] == L' ') { cut = j; break; }
        }
    }
    if (cut > cap - 1) cut = cap - 1;
    if (cut < 1) cut = 1;

    lstrcpynW(out, s, cut + 1);
    return cut;
}

/* Draw one message, return new y. draw=FALSE only measures. */
static int DrawMessage(HDC dc, int x, int y, int w, const Msg* m, BOOL draw)
{
    int lh;
    WCHAR head[64];

    if (m->sys) {
        RECT r;
        int h;
        HGDIOBJ old = SelectObject(dc, g_fChat);
        SetTextColor(dc, RGB(120, 120, 120));
        SetRect(&r, x, y, x + w, y + 400);
        h = DrawTextW(dc, m->text, -1, &r,
                      DT_CENTER | DT_WORDBREAK | DT_NOPREFIX |
                      (draw ? 0 : DT_CALCRECT));
        SelectObject(dc, old);
        return y + h + 6;
    }

    SelectObject(dc, g_fChat);
    lh = ChatLineH(dc);
    wsprintfW(head, L"[%02d:%02d] ", m->t.wHour, m->t.wMinute);
    {
        SIZE sh, sn;
        WCHAR nm[80];
        int nx, ny;
        const WCHAR* p;
        int firstW;
        BOOL first = TRUE;

        SelectObject(dc, g_fChat);
        GetTextExtentPoint32W(dc, head, lstrlenW(head), &sh);

        wsprintfW(nm, L"%s:", m->from);
        SelectObject(dc, g_fChatBold);
        GetTextExtentPoint32W(dc, nm, lstrlenW(nm), &sn);

        if (draw) {
            SetBkMode(dc, TRANSPARENT);
            SelectObject(dc, g_fChat);
            SetTextColor(dc, RGB(128, 128, 128));
            TextOutW(dc, x, y, head, lstrlenW(head));
            SelectObject(dc, g_fChatBold);
            SetTextColor(dc, m->out ? C_RED : C_BLUE);
            TextOutW(dc, x + sh.cx, y, nm, lstrlenW(nm));
        }

        nx = x + sh.cx + sn.cx;
        ny = y;
        p = m->text;
        firstW = w - (sh.cx + sn.cx);
        if (firstW < 40) {
            firstW = w - 14;
            nx = x + 14;
            ny = y + lh;
        }

        while (*p) {
            WCHAR line[1200];
            int maxw = first ? firstW : (w - 14);
            int used;
            if (maxw < 40) maxw = 40;
            SelectObject(dc, g_fChat);
            used = WrapChunk(dc, p, maxw, line, 1200);
            if (used <= 0) break;
            if (draw) {
                SelectObject(dc, g_fChat);
                SetTextColor(dc, C_TEXT);
                TextOutW(dc, first ? nx : x + 14, ny, line, lstrlenW(line));
            }
            p += used;
            while (*p == L' ') p++;
            ny += lh;
            first = FALSE;
        }
        if (ny == y) ny += lh;
        return ny + 5;
    }
}

static void MediaScale(Msg* m, int maxw, int* pw, int* ph)
{
    int sw, sh, dw, dh;

    *pw = 0;
    *ph = 0;
    if (!m->media_kind || !m->img[0]) return;
    sw = m->media_w;
    sh = m->media_h;
    if (sw <= 0 || sh <= 0) { sw = 200; sh = 150; }
    dw = sw;
    dh = sh;
    if (dw > maxw) { dh = dh * maxw / dw; dw = maxw; }
    if (dh > 170) { dw = dw * 170 / dh; dh = 170; }
    *pw = dw;
    *ph = dh;
}

static int MediaH(Msg* m, int maxw)
{
    int dw, dh;
    MediaScale(m, maxw, &dw, &dh);
    return dh ? dh + 10 : 0;
}

static int ChatTotalH(HDC dc, int w, int contact)
{
    int y = 8, i;
    for (i = 0; i < g_hist[contact].n; i++) {
        y = DrawMessage(dc, 8, y, w, &g_hist[contact].v[i], FALSE);
        y += MediaH(&g_hist[contact].v[i], w - 16);
    }
    return y + 8;
}

/* ------------------------------------------------------------------ chat window */

static int DrawMedia(HDC dc, int x, int y, int maxw, Msg* m)
{
    WCHAR wp[MAX_PATH];
    int sw, sh, dw, dh;

    if (!m->media_kind || !m->img[0]) return y;
    if (!m->pic) {
        MultiByteToWideChar(CP_ACP, 0, m->img, -1, wp, MAX_PATH);
        if (OleLoadPicturePath(wp, NULL, 0, 0, IID_IPicture, (void**)&m->pic) != S_OK) {
            m->img[0] = 0;
            return y;
        }
    }
    {
        long hw = 0, hh = 0;
        ((IPicture*)m->pic)->get_Width(&hw);
        ((IPicture*)m->pic)->get_Height(&hh);
        sw = m->media_w;
        sh = m->media_h;
        if (sw <= 0 || sh <= 0) {
            sw = (int)(hw * 96 / 2540);
            sh = (int)(hh * 96 / 2540);
        }
        if (sw <= 0) sw = 200;
        if (sh <= 0) sh = 150;
        dw = sw;
        dh = sh;
        if (dw > maxw) { dh = dh * maxw / dw; dw = maxw; }
        if (dh > 170) { dw = dw * 170 / dh; dh = 170; }
        if (dw <= 0 || dh <= 0) return y;

        /* Scale once into a small bitmap, then just blit it on every repaint. */
        if (!m->bmp || m->bmp_w != dw || m->bmp_h != dh) {
            HDC cdc = CreateCompatibleDC(dc);
            HBITMAP bmp = CreateCompatibleBitmap(dc, dw, dh);
            if (cdc && bmp) {
                HGDIOBJ old = SelectObject(cdc, bmp);
                if (hw > 0 && hh > 0)
                    ((IPicture*)m->pic)->Render(cdc, 0, 0, dw, dh, 0, hh, hw, -hh, NULL);
                SelectObject(cdc, old);
                if (m->bmp) DeleteObject((HBITMAP)m->bmp);
                m->bmp = bmp;
                m->bmp_w = dw;
                m->bmp_h = dh;
            } else if (bmp) {
                DeleteObject(bmp);
            }
            if (cdc) DeleteDC(cdc);
        }

        {
            RECT r;
            SetRect(&r, x, y + 2, x + dw + 4, y + dh + 4);
            FillBevelThin(dc, r, FALSE);
        }
        if (m->bmp) {
            HDC cdc = CreateCompatibleDC(dc);
            HGDIOBJ old = SelectObject(cdc, (HBITMAP)m->bmp);
            BitBlt(dc, x + 2, y + 4, dw, dh, cdc, 0, 0, SRCCOPY);
            SelectObject(cdc, old);
            DeleteDC(cdc);
        }
    }
    if (m->media_kind == 2) {
        RECT vr;
        SetRect(&vr, x + 4, y + 4, x + 52, y + 20);
        HBRUSH b = CreateSolidBrush(RGB(0, 0, 0));
        FillRect(dc, &vr, b);
        DeleteObject(b);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        {
            HGDIOBJ oldf = SelectObject(dc, g_fSmall);
            DrawTextW(dc, L"VIDEO", -1, &vr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject(dc, oldf);
        }
    }
    return y + dh + 10;
}

void FreeMsgMedia(Msg* m)
{
    if (!m) return;
    if (m->pic) {
        ((IPicture*)m->pic)->Release();
        m->pic = 0;
    }
    if (m->bmp) {
        DeleteObject((HBITMAP)m->bmp);
        m->bmp = 0;
    }
    if (m->mref) {
        free(m->mref);
        m->mref = 0;
    }
    m->mreflen = 0;
    m->bmp_w = m->bmp_h = 0;
    m->img[0] = 0;
}

/* ---------------- photo viewer ---------------- */

struct ViewWin {
    IPicture* pic;
    int w, h;
    long hw, hh;
};

static void ViewDraw(HWND hwnd, HDC dc, ViewWin* v)
{
    RECT cr;
    int cw, ch, dw, dh, x, y;

    GetClientRect(hwnd, &cr);
    cw = cr.right;
    ch = cr.bottom;
    {
        HBRUSH b = CreateSolidBrush(RGB(32, 32, 32));
        FillRect(dc, &cr, b);
        DeleteObject(b);
    }
    if (!v || !v->pic || v->hw <= 0 || v->hh <= 0) return;
    dw = v->w;
    dh = v->h;
    if (dw > cw) { dh = dh * cw / dw; dw = cw; }
    if (dh > ch) { dw = dw * ch / dh; dh = ch; }
    if (dw < 1 || dh < 1) return;
    x = (cw - dw) / 2;
    y = (ch - dh) / 2;
    v->pic->Render(dc, x, y, dw, dh, 0, v->hh, v->hw, -v->hh, NULL);
}

LRESULT CALLBACK ImageViewProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    ViewWin* v = (ViewWin*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);

    switch (msg) {
    case WM_CREATE: {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        ViewDraw(hwnd, dc, v);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SIZE:
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_LBUTTONDOWN:
        DestroyWindow(hwnd);
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) DestroyWindow(hwnd);
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (v) {
            if (v->pic) v->pic->Release();
            free(v);
        }
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void CreateImageViewer(int contact, int msgIndex)
{
    Msg* m;
    ViewWin* v;
    HWND h;
    char path[MAX_PATH];
    WCHAR wpath[MAX_PATH], title[200];
    RECT wa, r;
    int dw, dh, maxw, maxh;

    if (contact < 0 || contact >= g_nContacts) return;
    if (msgIndex < 0 || msgIndex >= g_hist[contact].n) return;
    m = &g_hist[contact].v[msgIndex];
    if (!m->media_kind || !m->img[0]) return;

    SetCursor(LoadCursorW(NULL, IDC_WAIT));
    if (TgSaveFullImage(contact, msgIndex, path, sizeof(path)) != 0)
        lstrcpynA(path, m->img, sizeof(path));
    SetCursor(LoadCursorW(NULL, IDC_ARROW));

    MultiByteToWideChar(CP_ACP, 0, path, -1, wpath, MAX_PATH);
    v = (ViewWin*)calloc(1, sizeof(ViewWin));
    if (!v) return;
    if (OleLoadPicturePath(wpath, NULL, 0, 0, IID_IPicture, (void**)&v->pic) != S_OK) {
        free(v);
        return;
    }
    v->pic->get_Width(&v->hw);
    v->pic->get_Height(&v->hh);
    v->w = (int)(v->hw * 96 / 2540);
    v->h = (int)(v->hh * 96 / 2540);
    if (v->w <= 0) v->w = 320;
    if (v->h <= 0) v->h = 240;

    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    maxw = (wa.right - wa.left) * 9 / 10;
    maxh = (wa.bottom - wa.top) * 9 / 10;
    dw = v->w;
    dh = v->h;
    if (dw > maxw) { dh = dh * maxw / dw; dw = maxw; }
    if (dh > maxh) { dw = dw * maxh / dh; dh = maxh; }
    if (dw < 160) dw = 160;
    if (dh < 120) dh = 120;

    wsprintfW(title, L"%s - AIMgram photo", g_contacts[contact].name);
    SetRect(&r, 0, 0, dw, dh);
    AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, FALSE, 0);
    h = CreateWindowExW(0, L"AimView", title,
                        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                        wa.left + ((wa.right - wa.left) - (r.right - r.left)) / 2,
                        wa.top + ((wa.bottom - wa.top) - (r.bottom - r.top)) / 2,
                        r.right - r.left, r.bottom - r.top,
                        NULL, NULL, g_hInst, v);
    if (!h) {
        v->pic->Release();
        free(v);
        return;
    }
    ShowWindow(h, SW_SHOW);
    UpdateWindow(h);
}

static int ChatHitImage(HWND hwnd, int contact, int mx, int my)
{
    RECT cr;
    HDC dc;
    int y, i, w, mw;

    if (contact < 0 || contact >= g_nContacts) return -1;
    GetClientRect(hwnd, &cr);
    w = cr.right - 16;
    mw = cr.right - 32;
    dc = GetDC(hwnd);
    y = 8 - g_chatScroll[contact];
    for (i = 0; i < g_hist[contact].n; i++) {
        Msg* m = &g_hist[contact].v[i];
        int yEnd = DrawMessage(dc, 8, y, w, m, FALSE);
        int dw, dh;
        MediaScale(m, mw, &dw, &dh);
        if (m->img[0] && dw > 0 &&
            mx >= 8 && mx < 8 + dw + 4 &&
            my >= yEnd && my < yEnd + dh + 10) {
            ReleaseDC(hwnd, dc);
            return i;
        }
        y = yEnd + dh + 10;
        if (y > cr.bottom + 200) break;
    }
    ReleaseDC(hwnd, dc);
    return -1;
}
LRESULT CALLBACK ChatWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    int contact = (int)GetWindowLongPtrW(hwnd, GWLP_USERDATA);

    switch (msg) {
    case WM_LBUTTONDOWN: {
        static DWORD lastTick = 0;
        static int lastIdx = -1;
        int idx = ChatHitImage(hwnd, contact, (int)(short)LOWORD(lp),
                               (int)(short)HIWORD(lp));
        if (idx >= 0) {
            DWORD now = GetTickCount();
            if (idx == lastIdx && now - lastTick <= 500) {
                lastIdx = -1;
                CreateImageViewer(contact, idx);
            } else {
                lastIdx = idx;
                lastTick = now;
            }
        } else {
            lastIdx = -1;
        }
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT cr;
        HDC mem;
        HBITMAP bmp, ob;
        int i, y;
        int totalH, maxScroll, pageH;
        GetClientRect(hwnd, &cr);
        if (contact < 0 || contact >= g_nContacts) {
            EndPaint(hwnd, &ps);
            return 0;
        }

        mem = CreateCompatibleDC(dc);
        bmp = CreateCompatibleBitmap(dc, cr.right > 0 ? cr.right : 1,
                                     cr.bottom > 0 ? cr.bottom : 1);
        ob = (HBITMAP)SelectObject(mem, bmp);

        SetDCBrushColor(mem, C_LISTBG);
        FillRect(mem, &cr, (HBRUSH)GetStockObject(DC_BRUSH));

        if (g_chatTotalN[contact] != g_hist[contact].n ||
            g_chatTotalW[contact] != cr.right - 16) {
            g_chatTotal[contact] = ChatTotalH(mem, cr.right - 16, contact);
            g_chatTotalW[contact] = cr.right - 16;
            g_chatTotalN[contact] = g_hist[contact].n;
        }
        totalH = g_chatTotal[contact];
        pageH = cr.bottom;
        maxScroll = totalH - pageH;
        if (maxScroll < 0) maxScroll = 0;

        if (g_chatStick[contact]) g_chatScroll[contact] = maxScroll;
        if (g_chatScroll[contact] > maxScroll) g_chatScroll[contact] = maxScroll;
        if (g_chatScroll[contact] < 0) g_chatScroll[contact] = 0;

        y = 8 - g_chatScroll[contact];
        {
            int w = cr.right - 16;
            int mw = cr.right - 32;
            for (i = 0; i < g_hist[contact].n; i++) {
                Msg* mm = &g_hist[contact].v[i];
                int yEnd = DrawMessage(mem, 8, y, w, mm, FALSE);
                int mh = MediaH(mm, mw);
                if (yEnd + mh >= 0) {
                    y = DrawMessage(mem, 8, y, w, mm, TRUE);
                    if (mm->media_kind && mm->img[0])
                        y = DrawMedia(mem, 8, y, mw, mm);
                } else {
                    y = yEnd + mh;
                }
                if (y > cr.bottom + 200) break;
            }
        }

        BitBlt(dc, 0, 0, cr.right, cr.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, ob);
        DeleteObject(bmp);
        DeleteDC(mem);

        {
            SCROLLINFO si;
            ZeroMemory(&si, sizeof(si));
            si.cbSize = sizeof(si);
            si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
            si.nMin = 0;
            si.nMax = totalH;
            si.nPage = pageH;
            si.nPos = g_chatScroll[contact];
            SetScrollInfo(hwnd, SB_VERT, &si, TRUE);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_MOUSEWHEEL: {
        int d = (short)HIWORD(wp);
        if (contact >= 0 && contact < g_nContacts) {
            g_chatScroll[contact] -= (d / WHEEL_DELTA) * 3 * 15;
            if (g_chatScroll[contact] < 0) g_chatScroll[contact] = 0;
            g_chatStick[contact] = FALSE;
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_VSCROLL: {
        SCROLLINFO si;
        int pos;
        if (contact < 0 || contact >= g_nContacts) return 0;
        pos = g_chatScroll[contact];
        switch (LOWORD(wp)) {
        case SB_LINEUP:   pos -= 16; break;
        case SB_LINEDOWN: pos += 16; break;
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
        g_chatScroll[contact] = pos;
        if (g_chatScroll[contact] < 0) g_chatScroll[contact] = 0;
        g_chatStick[contact] = FALSE;
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* ------------------------------------------------------------------ edit subclass */

static LRESULT CALLBACK ImEditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_KEYDOWN && wp == VK_RETURN &&
        !(GetKeyState(VK_SHIFT) & 0x8000)) {
        SendMessageW(GetParent(hwnd), WM_COMMAND,
                     MAKEWPARAM(IDC_SEND, BN_CLICKED), 0);
        return 0;
    }
    return CallWindowProcW(g_oldEditProc, hwnd, msg, wp, lp);
}

/* ------------------------------------------------------------------ IM window */

static ImWin* SlotOf(HWND hwnd)
{
    int slot = (int)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (slot < 0 || slot >= MAX_IMS) return NULL;
    return &g_im[slot];
}

BOOL IsImOpen(int contact)
{
    int i;
    for (i = 0; i < MAX_IMS; i++)
        if (g_im[i].used && g_im[i].contact == contact && IsWindow(g_im[i].hwnd))
            return TRUE;
    return FALSE;
}

void ImDeliver(int contact)
{
    int i;
    for (i = 0; i < MAX_IMS; i++) {
        if (g_im[i].used && g_im[i].contact == contact && IsWindow(g_im[i].hwnd)) {
            g_chatStick[contact] = TRUE;
            g_contacts[contact].unread = 0;
            InvalidateRect(g_im[i].chat, NULL, FALSE);
            FlashWindow(g_im[i].hwnd, TRUE);
            return;
        }
    }
}

static void SendCurrent(ImWin* w)
{
    WCHAR buf[1300];
    int len;
    if (!w || !IsWindow(w->input)) return;
    GetWindowTextW(w->input, buf, 1200);
    len = lstrlenW(buf);
    if (len == 0) return;

    if (g_useTelegram && g_contacts[w->contact].tg_type) {
        if (TgSend(w->contact, buf) != 0) return;
        SetWindowTextW(w->input, L"");
        g_chatStick[w->contact] = TRUE;
        TgLoadHistory(w->contact);
        InvalidateRect(w->chat, NULL, FALSE);
        SoundPlay(IDW_IMSEND);
        InvalidateRect(w->hwnd, NULL, FALSE);
        SetFocus(w->input);
        return;
    }

    AddHistory(w->contact, g_myName, buf, TRUE, FALSE);
    g_chatStick[w->contact] = TRUE;
    InvalidateRect(w->chat, NULL, FALSE);
    SetWindowTextW(w->input, L"");
    SoundPlay(IDW_IMSEND);
    InvalidateRect(w->hwnd, NULL, FALSE);
    SetFocus(w->input);
}

static void LayoutIm(ImWin* w)
{
    RECT r;
    int inputH = 54, bottomH = 28;
    int inputY, chatH;
    GetClientRect(w->hwnd, &r);

    inputY = r.bottom - bottomH - inputH - 6;
    chatH = inputY - 6 - 32;
    if (chatH < 40) chatH = 40;

    MoveWindow(w->chat, 4, 32, r.right - 8, chatH, TRUE);
    MoveWindow(w->input, 4, inputY, r.right - 8, inputH, TRUE);
    MoveWindow(w->send, r.right - 4 - 84, r.bottom - bottomH, 84, 22, TRUE);
}

static void DrawToolbar(ImWin* w, HDC dc, RECT r)
{
    static const struct { int x, w; const WCHAR* cap; } tb[] = {
        { 4, 22, L"B" }, { 28, 22, L"I" }, { 52, 22, L"U" },
        { 78, 22, L"A" }, { 104, 26, L":)" }, { 134, 46, L"Warn" }
    };
    int i;
    BOOL pressed[7];

    pressed[0] = w->bold;
    pressed[1] = w->italic;
    pressed[2] = w->underline;
    pressed[3] = pressed[4] = pressed[5] = FALSE;

    for (i = 0; i < 6; i++) {
        RECT b;
        SetRect(&b, tb[i].x, 4, tb[i].x + tb[i].w, 26);
        DrawButtonFace(dc, b, FALSE, FALSE);
        if (pressed[i]) {
            RECT in;
            SetRect(&in, b.left + 2, b.top + 2, b.right - 2, b.bottom - 2);
            DrawButtonFace(dc, in, TRUE, FALSE);
        }
        SelectObject(dc, g_fUIBold);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, C_TEXT);
        DrawTextW(dc, tb[i].cap, -1, &b, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    (void)r;
}

LRESULT CALLBACK ImWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    ImWin* w = SlotOf(hwnd);

    switch (msg) {
    case WM_CREATE: {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
        int slot = (int)(INT_PTR)cs->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, slot);
        w = &g_im[slot];
        w->hwnd = hwnd;
        w->used = TRUE;
        w->bold = w->italic = w->underline = FALSE;

        w->chat = CreateWindowExW(0, L"AimChat", L"",
                                  WS_CHILD | WS_VISIBLE | WS_VSCROLL,
                                  4, 32, 400, 200, hwnd, NULL, g_hInst, NULL);
        SetWindowLongPtrW(w->chat, GWLP_USERDATA, (LONG_PTR)w->contact);

        w->input = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                   ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,
                                   4, 200, 400, 54, hwnd, (HMENU)(INT_PTR)IDC_INPUT,
                                   g_hInst, NULL);
        SendMessageW(w->input, WM_SETFONT, (WPARAM)g_fChat, TRUE);
        SendMessageW(w->input, EM_SETLIMITTEXT, 1024, 0);
        g_oldEditProc = (WNDPROC)SetWindowLongPtrW(w->input, GWLP_WNDPROC,
                                                   (LONG_PTR)ImEditProc);

        w->send = CreateAimButton(hwnd, IDC_SEND, L"Send", 300, 300, 84, 22);
        SendMessageW(w->send, WM_SETFONT, (WPARAM)g_fUI, TRUE);

        {
            WCHAR t[120];
            wsprintfW(t, L"%s - Instant Message", g_contacts[w->contact].name);
            SetWindowTextW(hwnd, t);
        }
        g_chatStick[w->contact] = TRUE;
        PostMessageW(hwnd, WM_SIZE, 0, 0);
        return 0;
    }
    case WM_SIZE:
        if (w) LayoutIm(w);
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mm = (MINMAXINFO*)lp;
        mm->ptMinTrackSize.x = 380;
        mm->ptMinTrackSize.y = 300;
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wp, C_TEXT);
        SetBkColor((HDC)wp, C_LISTBG);
        return (LRESULT)g_hbrListBg;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        HDC pdc = dc, mem;
        HBITMAP bmp, ob;
        RECT r, tb;
        WCHAR cnt[32];
        int len;

        GetClientRect(hwnd, &r);
        mem = CreateCompatibleDC(pdc);
        bmp = CreateCompatibleBitmap(pdc, r.right > 0 ? r.right : 1, r.bottom > 0 ? r.bottom : 1);
        ob = (HBITMAP)SelectObject(mem, bmp);
        dc = mem;

        SetDCBrushColor(dc, C_FACE);
        FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));

        SetRect(&tb, 0, 0, r.right, 30);
        FillBevel(dc, tb, TRUE);
        if (w) DrawToolbar(w, dc, tb);

        {
            RECT hb;
            SetRect(&hb, 0, 30, r.right, 34);
            SetDCBrushColor(dc, C_FACE);
            FillRect(dc, &hb, (HBRUSH)GetStockObject(DC_BRUSH));
            SetDCBrushColor(dc, C_SHADOW);
            SetRect(&hb, 0, 33, r.right, 34);
            FillRect(dc, &hb, (HBRUSH)GetStockObject(DC_BRUSH));
        }

        SelectObject(dc, g_fSmall);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, C_GRAYTXT);

        len = w ? GetWindowTextLengthW(w->input) : 0;
        wsprintfW(cnt, L"%d/1024", len);
        {
            RECT cr;
            SetRect(&cr, 6, r.bottom - 28 + 4, 120, r.bottom - 4);
            DrawTextW(dc, cnt, -1, &cr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
        {
            RECT cr;
            SetRect(&cr, 130, r.bottom - 28 + 4, r.right - 96, r.bottom - 4);
            if (w && g_contacts[w->contact].status == ST_AWAY)
                DrawTextW(dc, L"(away) - messages still arrive", -1, &cr,
                          DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
        BitBlt(pdc, 0, 0, r.right, r.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, ob);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_COMMAND:
        if (!w) break;
        if (LOWORD(wp) == IDC_SEND) {
            SendCurrent(w);
            return 0;
        }
        if (LOWORD(wp) == IDC_INPUT && HIWORD(wp) == EN_CHANGE) {
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        break;
    case WM_LBUTTONDOWN: {
        int mx = (short)LOWORD(lp);
        int my = (short)HIWORD(lp);
        if (my <= 30 && w) {
            if (mx >= 4 && mx < 26) w->bold = !w->bold;
            else if (mx >= 28 && mx < 50) w->italic = !w->italic;
            else if (mx >= 52 && mx < 74) w->underline = !w->underline;
            else if (mx >= 104 && mx < 130) {
                SendMessageW(w->input, EM_REPLACESEL, TRUE, (LPARAM)L":)");
                SetFocus(w->input);
            } else if (mx >= 134 && mx < 180) {
                MessageBoxW(hwnd, L"Warn недоступен. AIM 2003 скучает по тебе.",
                            L"AIM", MB_OK | MB_ICONINFORMATION);
            }
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE && w) {
            MarkRead(w->contact);
            SetFocus(w->input);
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY: {
        int slot = (int)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (slot >= 0 && slot < MAX_IMS) {
            g_im[slot].used = FALSE;
            g_im[slot].hwnd = 0;
        }
        if (g_nIm > 0) g_nIm--;
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void CreateImWindow(int contact)
{
    int slot = -1, i;
    WCHAR t[120];
    HWND h;

    if (contact < 0 || contact >= g_nContacts) return;
    for (i = 0; i < MAX_IMS; i++) {
        if (g_im[i].used && g_im[i].contact == contact && IsWindow(g_im[i].hwnd)) {
            ShowWindow(g_im[i].hwnd, SW_SHOW);
            SetForegroundWindow(g_im[i].hwnd);
            g_chatStick[contact] = TRUE;
            InvalidateRect(g_im[i].chat, NULL, FALSE);
            return;
        }
    }
    for (i = 0; i < MAX_IMS; i++)
        if (!g_im[i].used) { slot = i; break; }
    if (slot < 0) slot = 0;

    if (g_useTelegram && g_contacts[contact].tg_type)
        TgLoadHistory(contact);

    ZeroMemory(&g_im[slot], sizeof(g_im[slot]));
    g_im[slot].contact = contact;

    wsprintfW(t, L"%s - Instant Message", g_contacts[contact].name);
    h = CreateWindowExW(0, L"AimIm", t, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                        CW_USEDEFAULT, CW_USEDEFAULT, 560, 420,
                        NULL, NULL, g_hInst, (LPVOID)(INT_PTR)slot);
    if (!h) return;

    g_nIm++;
    ShowWindow(h, SW_SHOW);
    UpdateWindow(h);
    SetFocus(g_im[slot].input);
    MarkRead(contact);
    InvalidateRect(g_im[slot].chat, NULL, FALSE);
}

void DestroyAllIm(void)
{
    int i;
    for (i = 0; i < MAX_IMS; i++) {
        if (g_im[i].used && IsWindow(g_im[i].hwnd))
            DestroyWindow(g_im[i].hwnd);
        g_im[i].used = FALSE;
    }
}

/* ---------------- first time setup wizard ---------------- */

static HWND g_hWizard = 0;
static int g_wizStep = 0;

static const WCHAR* kWiz1 =
    L"Step 1 of 2 - get your free API keys\r\n\r\n"
    L"1. Click \"Open my.telegram.org\" below.\r\n"
    L"2. Sign in with your phone number (the code arrives in Telegram).\r\n"
    L"3. Open \"API development tools\".";
static const WCHAR* kWiz2 =
    L"Step 2 of 2 - create an application\r\n\r\n"
    L"App title: AIMgram\r\n"
    L"Short name: aimgram\r\n"
    L"Platform: Other\r\n\r\n"
    L"Press \"Create application\", then copy api_id and api_hash\r\n"
    L"into the Sign On window.";

static void WizUpdate(HWND hwnd)
{
    SetDlgItemTextW(hwnd, IDC_WIZ_TEXT, g_wizStep ? kWiz2 : kWiz1);
    SetDlgItemTextW(hwnd, IDC_WIZ_NEXT, g_wizStep ? L"Finish" : L"Next >");
}

LRESULT CALLBACK WizardProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        HWND t;
        g_wizStep = 0;
        t = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE,
                            12, 62, 436, 150, hwnd, (HMENU)(INT_PTR)IDC_WIZ_TEXT, g_hInst, NULL);
        SendMessageW(t, WM_SETFONT, (WPARAM)g_fUI, TRUE);
        CreateAimButton(hwnd, IDC_WIZ_OPEN, L"Open my.telegram.org", 12, 236, 180, 24);
        CreateAimButton(hwnd, IDC_WIZ_NEXT, L"Next >", 270, 236, 84, 24);
        CreateAimButton(hwnd, IDC_WIZ_CLOSE, L"Close", 362, 236, 84, 24);
        WizUpdate(hwnd);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_CTLCOLORSTATIC:
        SetBkColor((HDC)wp, C_FACE);
        SetTextColor((HDC)wp, C_TEXT);
        return (LRESULT)g_hbrFace;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT r, br;
        GetClientRect(hwnd, &r);
        SetDCBrushColor(dc, C_FACE);
        FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
        SetRect(&br, 0, 0, r.right, 54);
        DrawBanner(dc, br, TRUE);
        FillBevelThin(dc, br, TRUE);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_WIZ_OPEN:
            ShellExecuteW(hwnd, L"open", L"https://my.telegram.org", NULL, NULL, SW_SHOWNORMAL);
            return 0;
        case IDC_WIZ_NEXT:
            if (g_wizStep == 0) { g_wizStep = 1; WizUpdate(hwnd); }
            else DestroyWindow(hwnd);
            return 0;
        case IDC_WIZ_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (g_hWizard == hwnd) g_hWizard = 0;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void CreateWizard(HWND parent)
{
    RECT r;
    SetRect(&r, 0, 0, 470, 300);
    AdjustWindowRect(&r, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, FALSE);
    if (g_hWizard && IsWindow(g_hWizard)) {
        ShowWindow(g_hWizard, SW_SHOW);
        SetForegroundWindow(g_hWizard);
        return;
    }
    g_hWizard = CreateWindowExW(0, L"AimWizard", L"AIMgram - First Time Setup",
                                WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN,
                                CW_USEDEFAULT, CW_USEDEFAULT,
                                r.right - r.left, r.bottom - r.top,
                                parent, NULL, g_hInst, NULL);
    if (!g_hWizard) return;
    ShowWindow(g_hWizard, SW_SHOW);
    UpdateWindow(g_hWizard);
}


/* ------------------------------------------------------------------ login */

static int g_loginState = 0;
static char g_codeHash[256];
static char g_loginFile[64];
static char g_loginPhone[40];
static int  g_loginApiId = 0;
static TgClient g_loginTg;
static TgSessionMeta g_sessions[64];
static int g_nSessions = 0;

static void LoginSessPath(const char* phone, char* out, int cap)
{
    char dir[MAX_PATH];
    char digits[64];
    int i = 0, j = 0;
    tg_sessions_dir(dir, MAX_PATH);
    while (phone[i] && j < 60) {
        if (phone[i] >= '0' && phone[i] <= '9') digits[j++] = phone[i];
        i++;
    }
    digits[j] = 0;
    if (!j) lstrcpyA(digits, "account");
    _snprintf(g_loginFile, sizeof(g_loginFile), "%s.session", digits);
    _snprintf(out, cap, "%s\\%s", dir, g_loginFile);
}

static void LoginCachePathW(WCHAR* out, int cap)
{
    WCHAR d[MAX_PATH];
    WCHAR* p;
    GetModuleFileNameW(NULL, d, MAX_PATH);
    p = wcsrchr(d, L'\\');
    if (p) p[1] = 0;
    lstrcpynW(out, d, cap);
    lstrcatW(out, L"dialogs.cache");
}

static void LoginErr(HWND hwnd, const WCHAR* title, const char* err)
{
    WCHAR w[512];
    MultiByteToWideChar(CP_UTF8, 0, err, -1, w, 500);
    MessageBoxW(hwnd, w, title, MB_OK | MB_ICONWARNING);
}

static void AppRestart(void)
{
    WCHAR exe[MAX_PATH];
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));
    if (CreateProcessW(exe, NULL, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    ExitProcess(0);
}

static void LoginDone(HWND hwnd)
{
    WCHAR cache[MAX_PATH];
    (void)hwnd;
    tg_close(&g_loginTg);
    LoginCachePathW(cache, MAX_PATH);
    DeleteFileW(cache);
    if (g_loginFile[0]) {
        tg_session_set_current(g_loginFile);
        tg_session_save_meta(g_loginFile, g_loginPhone, "", "", g_loginApiId);
    }
    AppRestart();
}

static void LoginSignOn(HWND hwnd)
{
    WCHAR apiid[32], apihash[128], phone[64], code[80];
    char a_id[32], a_hash[128], a_phone[80], a_code[80];
    char err[256];
    char sess[MAX_PATH];
    int api_id, needpw = 0;

    GetDlgItemTextW(hwnd, IDC_APIID, apiid, 32);
    GetDlgItemTextW(hwnd, IDC_APIHASH, apihash, 128);
    GetDlgItemTextW(hwnd, IDC_PHONE, phone, 64);
    WideCharToMultiByte(CP_UTF8, 0, apiid, -1, a_id, sizeof(a_id), NULL, NULL);
    WideCharToMultiByte(CP_UTF8, 0, apihash, -1, a_hash, sizeof(a_hash), NULL, NULL);
    WideCharToMultiByte(CP_UTF8, 0, phone, -1, a_phone, sizeof(a_phone), NULL, NULL);
    api_id = atoi(a_id);
    LoginSessPath(a_phone, sess, MAX_PATH);

    if (g_loginState == 0) {
        WCHAR ini[MAX_PATH], d[MAX_PATH], v[16];
        if (!api_id || !a_hash[0]) {
            MessageBoxW(hwnd, L"Нужны api_id и api_hash с my.telegram.org.\nМожно пока нажать Demo.",
                        L"AIMgram", MB_OK | MB_ICONINFORMATION);
            return;
        }
        if (!a_phone[0]) {
            MessageBoxW(hwnd, L"Введи номер телефона в формате +375...", L"AIMgram", MB_OK | MB_ICONINFORMATION);
            return;
        }
        GetModuleFileNameW(NULL, d, MAX_PATH);
        {
            WCHAR* q = wcsrchr(d, L'\\');
            if (q) q[1] = 0;
        }
        lstrcpyW(ini, d); lstrcatW(ini, L"aimtg.ini");
        wsprintfW(v, L"%d", api_id);
        WritePrivateProfileStringW(L"telegram", L"api_id", v, ini);
        WritePrivateProfileStringW(L"telegram", L"api_hash", apiid, ini);
        WritePrivateProfileStringW(L"telegram", L"api_hash", apihash, ini);

        strncpy(g_loginPhone, a_phone, sizeof(g_loginPhone) - 1);
        g_loginPhone[sizeof(g_loginPhone) - 1] = 0;
        g_loginApiId = api_id;
        SetDlgItemTextW(hwnd, IDC_HINT, L"Connecting to Telegram...");
        UpdateWindow(hwnd);
        if (tg_login_send(&g_loginTg, sess, api_id, a_hash, a_phone,
                          g_codeHash, sizeof(g_codeHash), err, sizeof(err)) != 0) {
            SetDlgItemTextW(hwnd, IDC_HINT, L"Telegram: phone in +7..., code arrives in the app.");
            LoginErr(hwnd, L"Send code failed", err);
            return;
        }
        g_loginState = 1;
        SetDlgItemTextW(hwnd, IDC_CODE_LABEL, L"Code:");
        SetDlgItemTextW(hwnd, IDC_HINT, L"Code sent. Check Telegram and type it below.");
        SetDlgItemTextW(hwnd, IDC_CODE, L"");
        SetFocus(GetDlgItem(hwnd, IDC_CODE));
        return;
    }

    GetDlgItemTextW(hwnd, IDC_CODE, code, 80);
    WideCharToMultiByte(CP_UTF8, 0, code, -1, a_code, sizeof(a_code), NULL, NULL);

    if (g_loginState == 1) {
        if (tg_login_code(&g_loginTg, sess, api_id, a_phone, g_codeHash, a_code,
                          &needpw, err, sizeof(err)) != 0) {
            LoginErr(hwnd, L"Sign in failed", err);
            return;
        }
        if (needpw) {
            g_loginState = 2;
            SetDlgItemTextW(hwnd, IDC_CODE_LABEL, L"Cloud password:");
            SetDlgItemTextW(hwnd, IDC_HINT, L"Two-step verification password:");
            SetDlgItemTextW(hwnd, IDC_CODE, L"");
            SetFocus(GetDlgItem(hwnd, IDC_CODE));
            return;
        }
        LoginDone(hwnd);
        return;
    }

    if (g_loginState == 2) {
        if (tg_login_password(&g_loginTg, sess, api_id, a_code, err, sizeof(err)) != 0) {
            LoginErr(hwnd, L"Password check failed", err);
            return;
        }
        LoginDone(hwnd);
    }
}

static void LoginDemo(HWND hwnd)
{
    WCHAR name[64];
    GetDlgItemTextW(hwnd, IDC_PHONE, name, 64);
    if (name[0]) {
        int i;
        for (i = 0; name[i]; i++)
            if (name[i] == L'+' || name[i] == L' ' || name[i] == L'-' || name[i] == L'(' || name[i] == L')')
                name[i] = L'_';
        lstrcpynW(g_myName, name, 64);
    }
    WritePrivateProfileStringW(L"aim", L"name", g_myName, IniPath());
    g_demo = TRUE;
    CreateMainWindow();
    DestroyWindow(hwnd);
}


static void LoginFillSessions(HWND hwnd)
{
    HWND lb = GetDlgItem(hwnd, IDC_SESSIONS);
    int i;
    if (!lb) return;
    SendMessageW(lb, LB_RESETCONTENT, 0, 0);
    g_nSessions = tg_sessions_scan(g_sessions, 64);
    for (i = 0; i < g_nSessions; i++) {
        WCHAR w[300], nm[128], ph[64];
        if (g_sessions[i].name[0])
            MultiByteToWideChar(CP_UTF8, 0, g_sessions[i].name, -1, nm, 128);
        else
            MultiByteToWideChar(CP_UTF8, 0, g_sessions[i].file, -1, nm, 128);
        nm[127] = 0;
        if (g_sessions[i].phone[0]) {
            MultiByteToWideChar(CP_UTF8, 0, g_sessions[i].phone, -1, ph, 64);
            ph[63] = 0;
            wsprintfW(w, L"%s  (%s)", nm, ph);
        } else {
            lstrcpynW(w, nm, 300);
        }
        SendMessageW(lb, LB_ADDSTRING, 0, (LPARAM)w);
    }
    if (g_nSessions > 0) SendMessageW(lb, LB_SETCURSEL, 0, 0);
}

static void LoginUseSession(HWND hwnd)
{
    HWND lb = GetDlgItem(hwnd, IDC_SESSIONS);
    int sel = (int)SendMessageW(lb, LB_GETCURSEL, 0, 0);
    WCHAR st[300];
    if (sel < 0 || sel >= g_nSessions) return;
    tg_session_set_current(g_sessions[sel].file);
    AppRestart();
}

static void LoginDeleteSession(HWND hwnd)
{
    HWND lb = GetDlgItem(hwnd, IDC_SESSIONS);
    int sel = (int)SendMessageW(lb, LB_GETCURSEL, 0, 0);
    char cur[64];
    if (sel < 0 || sel >= g_nSessions) return;
    if (MessageBoxW(hwnd, L"Удалить сохранённую сессию?", L"AIMgram",
                    MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    if (tg_session_get_current(cur, sizeof(cur)) && !lstrcmpA(cur, g_sessions[sel].file))
        tg_session_set_current("");
    tg_session_delete(g_sessions[sel].file);
    LoginFillSessions(hwnd);
}
LRESULT CALLBACK LoginWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        HWND e;
        g_hLogin = hwnd;
        g_loginState = 0;

        CreateWindowExW(0, L"STATIC", L"Screen Name / Phone:", WS_CHILD | WS_VISIBLE,
                        12, 74, 122, 18, hwnd, NULL, g_hInst, NULL);
        e = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                            138, 70, 214, 22, hwnd, (HMENU)(INT_PTR)IDC_PHONE, g_hInst, NULL);
        SendMessageW(e, WM_SETFONT, (WPARAM)g_fUI, TRUE);

        CreateWindowExW(0, L"STATIC", L"Password / Code:", WS_CHILD | WS_VISIBLE,
                        12, 102, 122, 18, hwnd, (HMENU)(INT_PTR)IDC_CODE_LABEL, g_hInst, NULL);
        e = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_PASSWORD | ES_AUTOHSCROLL,
                            138, 98, 214, 22, hwnd, (HMENU)(INT_PTR)IDC_CODE, g_hInst, NULL);
        SendMessageW(e, WM_SETFONT, (WPARAM)g_fUI, TRUE);

        CreateWindowExW(0, L"BUTTON", L"Save password",
                        WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                        126, 124, 120, 18, hwnd, (HMENU)(INT_PTR)IDC_SAVEPASS, g_hInst, NULL);

        CreateWindowExW(0, L"STATIC",
                        L"Telegram: phone in +7..., code arrives in the app.",
                        WS_CHILD | WS_VISIBLE, 12, 148, 340, 16, hwnd, (HMENU)(INT_PTR)IDC_HINT, g_hInst, NULL);

        CreateWindowExW(0, L"STATIC", L"advanced:", WS_CHILD | WS_VISIBLE,
                        12, 174, 60, 16, hwnd, NULL, g_hInst, NULL);
        CreateWindowExW(0, L"STATIC", L"api_id:", WS_CHILD | WS_VISIBLE,
                        12, 196, 50, 16, hwnd, NULL, g_hInst, NULL);
        e = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_NUMBER,
                            70, 192, 70, 22, hwnd, (HMENU)(INT_PTR)IDC_APIID, g_hInst, NULL);
        SendMessageW(e, WM_SETFONT, (WPARAM)g_fUI, TRUE);

        CreateWindowExW(0, L"STATIC", L"api_hash:", WS_CHILD | WS_VISIBLE,
                        12, 222, 54, 16, hwnd, NULL, g_hInst, NULL);
        e = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                            70, 218, 282, 22, hwnd, (HMENU)(INT_PTR)IDC_APIHASH, g_hInst, NULL);
        SendMessageW(e, WM_SETFONT, (WPARAM)g_fUI, TRUE);

        CreateAimButton(hwnd, IDC_SIGNON, L"Sign On", 52, 258, 84, 24);
        CreateAimButton(hwnd, IDC_DEMO, L"Demo", 144, 258, 84, 24);
        CreateAimButton(hwnd, IDC_CANCEL, L"Cancel", 236, 258, 84, 24);

        CreateWindowExW(0, L"STATIC", L"Saved accounts:", WS_CHILD | WS_VISIBLE,
                        390, 72, 178, 16, hwnd, NULL, g_hInst, NULL);
        CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                        WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | WS_TABSTOP,
                        390, 90, 178, 190, hwnd, (HMENU)(INT_PTR)IDC_SESSIONS, g_hInst, NULL);
        CreateAimButton(hwnd, IDC_USESESS, L"Use", 390, 258, 84, 22);
        CreateAimButton(hwnd, IDC_DELSESS, L"Delete", 482, 258, 84, 22);
        CreateAimButton(hwnd, IDC_GUIDE, L"Setup guide", 290, 244, 92, 22);
        LoginFillSessions(hwnd);

        {
            WCHAR v[80];
            GetPrivateProfileStringW(L"telegram", L"api_id", L"", v, 80, IniPath());
            SetDlgItemTextW(hwnd, IDC_APIID, v);
            GetPrivateProfileStringW(L"telegram", L"api_hash", L"", v, 80, IniPath());
            SetDlgItemTextW(hwnd, IDC_APIHASH, v);
            GetPrivateProfileStringW(L"aim", L"name", L"", v, 80, IniPath());
            if (v[0]) lstrcpynW(g_myName, v, 64);
        }

        {
            HWND c = GetWindow(hwnd, GW_CHILD);
            while (c) {
                WCHAR cls[32];
                GetClassNameW(c, cls, 32);
                if (!lstrcmpiW(cls, L"STATIC") || !lstrcmpiW(cls, L"BUTTON"))
                    SendMessageW(c, WM_SETFONT, (WPARAM)g_fUI, TRUE);
                c = GetWindow(c, GW_HWNDNEXT);
            }
        }
        PostMessageW(hwnd, WM_SIZE, 0, 0);
        return 0;
    }
    case WM_SIZE: {
        RECT r;
        GetClientRect(hwnd, &r);
        MoveWindow(GetDlgItem(hwnd, IDC_PHONE), 138, 70, 214, 22, TRUE);
        MoveWindow(GetDlgItem(hwnd, IDC_CODE), 138, 98, 214, 22, TRUE);
        MoveWindow(GetDlgItem(hwnd, IDC_APIHASH), 70, 218, 214, 22, TRUE);
        MoveWindow(GetDlgItem(hwnd, IDC_SIGNON), 52, r.bottom - 36, 84, 24, TRUE);
        MoveWindow(GetDlgItem(hwnd, IDC_DEMO), 144, r.bottom - 36, 84, 24, TRUE);
        MoveWindow(GetDlgItem(hwnd, IDC_CANCEL), 236, r.bottom - 36, 84, 24, TRUE);
        MoveWindow(GetDlgItem(hwnd, IDC_USESESS), 390, r.bottom - 38, 84, 22, TRUE);
        MoveWindow(GetDlgItem(hwnd, IDC_DELSESS), 482, r.bottom - 38, 84, 22, TRUE);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wp, C_TEXT);
        SetBkColor((HDC)wp, C_LISTBG);
        return (LRESULT)g_hbrListBg;
    case WM_CTLCOLORSTATIC:
        SetBkColor((HDC)wp, C_FACE);
        SetTextColor((HDC)wp, C_TEXT);
        return (LRESULT)g_hbrFace;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT r, br;
        GetClientRect(hwnd, &r);
        SetDCBrushColor(dc, C_FACE);
        FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
        SetRect(&br, 0, 0, r.right, 62);
        DrawBanner(dc, br, TRUE);
        FillBevelThin(dc, br, TRUE);
        SelectObject(dc, g_fUI);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, C_TEXT);
        if (g_tgStatus[0]) {
            RECT sr;
            SelectObject(dc, g_fSmall);
            SetTextColor(dc, RGB(150, 0, 0));
            SetRect(&sr, 12, r.bottom - 76, r.right - 12, r.bottom - 40);
            DrawTextW(dc, g_tgStatus, -1, &sr, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_SIGNON: LoginSignOn(hwnd); return 0;
        case IDC_DEMO:   LoginDemo(hwnd);   return 0;
        case IDC_CANCEL: DestroyWindow(hwnd); return 0;
        case IDC_GUIDE: CreateWizard(hwnd); return 0;
        case IDC_USESESS: LoginUseSession(hwnd); return 0;
        case IDC_DELSESS: LoginDeleteSession(hwnd); return 0;
        case IDC_SESSIONS:
            if (HIWORD(wp) == LBN_DBLCLK) LoginUseSession(hwnd);
            return 0;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (g_hLogin == hwnd) g_hLogin = 0;
        if (!g_hMain) PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void CreateLoginWindow(void)
{
    RECT r;
    int w = 580, h = 330;

    if (g_hLogin && IsWindow(g_hLogin)) {
        ShowWindow(g_hLogin, SW_SHOW);
        SetForegroundWindow(g_hLogin);
        return;
    }

    SetRect(&r, 0, 0, w, h);
    AdjustWindowRect(&r, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN, FALSE);

    g_hLogin = CreateWindowExW(0, L"AimLogin", L"AIMgram - Sign On",
                               WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN,
                               CW_USEDEFAULT, CW_USEDEFAULT,
                               r.right - r.left, r.bottom - r.top,
                               NULL, NULL, g_hInst, NULL);
    if (!g_hLogin) return;
    ShowWindow(g_hLogin, SW_SHOW);
    UpdateWindow(g_hLogin);
    if (GetPrivateProfileIntW(L"telegram", L"api_id", 0, IniPath()) == 0)
        CreateWizard(g_hLogin);
    SetFocus(GetDlgItem(g_hLogin, IDC_PHONE));
}
