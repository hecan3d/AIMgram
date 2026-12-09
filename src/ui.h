#ifndef AIMTG_UI_H
#define AIMTG_UI_H

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include "resource.h"

#define APP_VER  L"5.9.3797"
#define APP_NAME L"AIM"

/* Theme palette (set by ApplyTheme) */
extern COLORREF C_FACE, C_LIGHT, C_LIGHT2, C_SHADOW, C_DARK;
extern COLORREF C_NAVY, C_BLUE, C_CYAN, C_YELLOW, C_GRAYTXT, C_BLACK, C_AWAY, C_RED;
extern COLORREF C_TEXT, C_LISTBG, C_SELBG, C_SELTEXT, C_GROUPHI, C_BAN1, C_BAN2, C_ACCENT;
extern int g_flat;
extern int g_btnStyle;
extern int g_themeIndex;
extern HBRUSH g_hbrListBg;
extern HBRUSH g_hbrFace;
void ApplyTheme(int idx);
int  AutoTheme(void);

enum { ST_OFFLINE = 0, ST_ONLINE = 1, ST_AWAY = 2 };

enum { K_NONE = 0, K_GROUP = 1, K_BUDDY = 2 };

#define MAX_GROUPS    8
#define MAX_CONTACTS  200
#define MAX_IMS       8

struct Group {
    WCHAR name[40];
    BOOL  expanded;
};

struct Contact {
    WCHAR name[40];
    int   group;
    int   status;
    int   color;      /* buddy icon palette index */
    int   unread;
    BOOL  typing;
    /* Telegram peer, 0 = demo contact */
    int    tg_type;
    int64_t tg_id;
    int64_t tg_access;
};

struct Msg {
    WCHAR    from[40];
    WCHAR    text[1200];
    SYSTEMTIME t;
    BOOL     out;
    BOOL     sys;
    int      media_kind;      /* 0 none, 1 photo, 2 video */
    int      media_w, media_h;
    char     img[260];        /* ANSI path to cached preview */
    void*    pic;             /* IPicture*, loaded lazily */
    void*    bmp;             /* HBITMAP, scaled preview cache */
    int      bmp_w, bmp_h;
    long long media_id;       /* for full-size download */
    long long media_access;
    int      media_dc;
    unsigned char* mref;
    int      mreflen;
};

void FreeMsgMedia(Msg* m);

struct MsgList {
    Msg* v;
    int  n;
    int  cap;
};

extern HINSTANCE g_hInst;
extern HWND      g_hMain;
extern HWND      g_hTree;
extern HFONT     g_fUI;
extern HFONT     g_fUIBold;
extern HFONT     g_fChat;
extern HFONT     g_fChatBold;
extern HFONT     g_fLogo;
extern HFONT     g_fLogoSub;
extern HFONT     g_fSmall;

extern Group   g_groups[MAX_GROUPS];
extern int     g_nGroups;
extern Contact g_contacts[MAX_CONTACTS];
extern int     g_nContacts;
extern MsgList g_hist[MAX_CONTACTS];

extern WCHAR g_myName[64];
extern BOOL  g_demo;
extern BOOL  g_away;
extern int   g_unreadTotal;

/* ui.cpp */
void UiInit(void);
void UiShutdown(void);
void FillBevel(HDC dc, RECT r, BOOL raised);
void FillBevelThin(HDC dc, RECT r, BOOL raised);
void DrawButtonFace(HDC dc, RECT r, BOOL pressed, BOOL hover);
COLORREF ButtonTextColor(BOOL pressed);
void DrawBanner(HDC dc, RECT r, BOOL small);
void DrawBuddyIcon(HDC dc, int x, int y, int color, int status);
void DrawRunner(HDC dc, int x, int y, int h, COLORREF fill);
void RegisterAimClasses(void);

/* buttons */
HWND CreateAimButton(HWND parent, int id, const WCHAR* text, int x, int y, int w, int h);
LRESULT CALLBACK AimButtonProc(HWND, UINT, WPARAM, LPARAM);

/* sound.cpp */
void SoundPlay(int id);

/* app.cpp */
void SeedContacts(void);
void RefreshBuddyList(void);
void CreateMainWindow(void);
int  FindContactByName(const WCHAR* name);
int  AddContact(const WCHAR* name, int group, int status);
void AddHistory(int contact, const WCHAR* from, const WCHAR* text, BOOL out, BOOL sys);
void AddHistoryTime(int contact, const WCHAR* from, const WCHAR* text, BOOL out, BOOL sys, int64_t unixsec);
void MarkRead(int contact);
void BuddyChanged(void);

/* im.cpp */
void CreateImWindow(int contact);
void CreateImageViewer(int contact, int msgIndex);
LRESULT CALLBACK ImageViewProc(HWND, UINT, WPARAM, LPARAM);
void CreateLoginWindow(void);
void CreateWizard(HWND parent);
LRESULT CALLBACK WizardProc(HWND, UINT, WPARAM, LPARAM);
void DestroyAllIm(void);
BOOL IsImOpen(int contact);
void ImDeliver(int contact);

/* Telegram glue (app.cpp) */
extern BOOL g_useTelegram;
extern WCHAR g_tgStatus[256];
extern char g_selfNameU[128];
extern char g_selfUserU[96];
int  TgInit(void);
void TgRefresh(void);
void TgShutdown(void);
void TgShutdown(void);
int  TgLoadHistory(int contact);
int  TgSaveFullImage(int contact, int msgIndex, char* out, int cap);
int  TgSend(int contact, const WCHAR* text);
void TgPoll(void);

#endif
