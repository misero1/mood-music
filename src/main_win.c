/* Mood Music - Copyright (C) 2026 misero1
 * SPDX-License-Identifier: GPL-3.0-only */
/* main_win.c - Mood Music: the Windows shell.
 * Window (resizable, DPI aware), mini player (borderless, always on top), fullscreen visualizer,
 * system tray, audio output (waveOut), file dialogs, clipboard and settings storage (registry).
 * The interface itself lives in ui*.c.
 */
#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#ifndef _WIN32_IE
#define _WIN32_IE 0x0600
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <windowsx.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <commdlg.h>
#include <xmmintrin.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "engine.h"
#include "ui.h"
#include "canvas_gdip.h"

#define SAMPLE_RATE 44100
#define NBUF 6
#define BUF_FRAMES 1024
#define TIMER_ID 1
#define WM_APP_AUDIOFAIL (WM_APP + 1)
#define WM_APP_TRAY (WM_APP + 2)
#define TRAY_ID 1
#define REG_KEY L"Software\\MoodMusic"

enum { TM_PLAY = 100, TM_NEXT, TM_SHOW, TM_QUIT };

static Engine *g_engine;
static Ui *g_ui;
static HWND g_hwnd;
static HINSTANCE g_inst;
static HANDLE g_audio_thread, g_audio_event;
static volatile LONG g_quit;
static int g_dpi = 96;
static HDC g_memdc;
static HBITMAP g_membmp, g_oldbmp;
static int g_bw, g_bh;
static int g_tray_shown, g_really_quit, g_tracking;
static UINT g_msg_taskbar_created, g_msg_show_me;
static HICON g_icon, g_icon_small;
static int g_mini, g_full;
static volatile int g_dirty = 1;
static ULONGLONG g_next_frame;
static WINDOWPLACEMENT g_normal_wp;      /* where the full window was before mini / fullscreen */
static LONG g_normal_style;

/* ------------------------------------------------------------------ */
/* UTF-8 <-> UTF-16                                                    */
/* ------------------------------------------------------------------ */
static void to_w(const char *s, wchar_t *out, int n) { if (MultiByteToWideChar(CP_UTF8, 0, s, -1, out, n) <= 0) out[0] = 0; }
static void to_u8(const wchar_t *s, char *out, int n) { if (WideCharToMultiByte(CP_UTF8, 0, s, -1, out, n, NULL, NULL) <= 0) out[0] = 0; }

/* ------------------------------------------------------------------ */
/* Platform services used by ui.c                                      */
/* ------------------------------------------------------------------ */
/* Repaints happen once per frame in do_frame(), never once per mouse message */
void plat_invalidate(void) { g_dirty = 1; }
void plat_capture(int on) { if (on) SetCapture(g_hwnd); else ReleaseCapture(); }

int plat_cfg_get_int(const char *key, int def)
{
    HKEY k;
    DWORD v, sz = sizeof(v), type;
    wchar_t wk[64];
    int r = def;
    to_w(key, wk, 64);
    if (RegOpenKeyExW(HKEY_CURRENT_USER, REG_KEY, 0, KEY_READ, &k) != ERROR_SUCCESS) return def;
    if (RegQueryValueExW(k, wk, NULL, &type, (BYTE *)&v, &sz) == ERROR_SUCCESS && type == REG_DWORD) r = (int)v;
    RegCloseKey(k);
    return r;
}
void plat_cfg_set_int(const char *key, int v)
{
    HKEY k;
    wchar_t wk[64];
    DWORD d = (DWORD)v;
    to_w(key, wk, 64);
    if (RegCreateKeyExW(HKEY_CURRENT_USER, REG_KEY, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) != ERROR_SUCCESS) return;
    RegSetValueExW(k, wk, 0, REG_DWORD, (BYTE *)&d, sizeof(d));
    RegCloseKey(k);
}
int plat_cfg_get_str(const char *key, char *out, int n)
{
    HKEY k;
    wchar_t wk[64], *buf;
    DWORD sz = 0, type;
    int ok = 0;
    to_w(key, wk, 64);
    if (RegOpenKeyExW(HKEY_CURRENT_USER, REG_KEY, 0, KEY_READ, &k) != ERROR_SUCCESS) return 0;
    if (RegQueryValueExW(k, wk, NULL, &type, NULL, &sz) == ERROR_SUCCESS && type == REG_SZ && sz > 0) {
        buf = (wchar_t *)calloc(sz / 2 + 2, sizeof(wchar_t));
        if (buf && RegQueryValueExW(k, wk, NULL, &type, (BYTE *)buf, &sz) == ERROR_SUCCESS) {
            if (WideCharToMultiByte(CP_UTF8, 0, buf, -1, out, n, NULL, NULL) <= 0) {
                /* too long for the caller's buffer: give back as much as fits instead of nothing */
                int len = WideCharToMultiByte(CP_UTF8, 0, buf, -1, NULL, 0, NULL, NULL);
                char *tmp = len > 0 ? (char *)malloc(len) : NULL;
                out[0] = 0;
                if (tmp && WideCharToMultiByte(CP_UTF8, 0, buf, -1, tmp, len, NULL, NULL) > 0) {
                    int c = n - 1;
                    while (c > 0 && ((unsigned char)tmp[c] & 0xC0) == 0x80) c--;
                    memcpy(out, tmp, c);
                    out[c] = 0;
                }
                free(tmp);
            }
            ok = 1;
        }
        free(buf);
    }
    RegCloseKey(k);
    return ok;
}
int plat_cfg_str_len(const char *key)
{
    HKEY k;
    wchar_t wk[64], *buf;
    DWORD sz = 0, type;
    int len = 0;
    to_w(key, wk, 64);
    if (RegOpenKeyExW(HKEY_CURRENT_USER, REG_KEY, 0, KEY_READ, &k) != ERROR_SUCCESS) return 0;
    if (RegQueryValueExW(k, wk, NULL, &type, NULL, &sz) == ERROR_SUCCESS && type == REG_SZ && sz > 0) {
        buf = (wchar_t *)calloc(sz / 2 + 2, sizeof(wchar_t));
        if (buf && RegQueryValueExW(k, wk, NULL, &type, (BYTE *)buf, &sz) == ERROR_SUCCESS)
            len = WideCharToMultiByte(CP_UTF8, 0, buf, -1, NULL, 0, NULL, NULL);
        free(buf);
    }
    RegCloseKey(k);
    return len;
}
void plat_cfg_set_str(const char *key, const char *v)
{
    HKEY k;
    wchar_t wk[64], *buf;
    int n = (int)strlen(v) + 1;
    to_w(key, wk, 64);
    buf = (wchar_t *)calloc(n + 1, sizeof(wchar_t));
    if (!buf) return;
    to_w(v, buf, n + 1);
    if (RegCreateKeyExW(HKEY_CURRENT_USER, REG_KEY, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) == ERROR_SUCCESS) {
        RegSetValueExW(k, wk, 0, REG_SZ, (BYTE *)buf, (DWORD)((wcslen(buf) + 1) * sizeof(wchar_t)));
        RegCloseKey(k);
    }
    free(buf);
}

int plat_open_file(char *out, int n, int kind)
{
    OPENFILENAMEW ofn;
    wchar_t file[1024] = L"";
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFile = file;
    ofn.nMaxFile = 1024;
    if (kind == 0) {
        ofn.lpstrFilter = L"Images (*.png;*.jpg;*.jpeg;*.bmp;*.gif)\0*.png;*.jpg;*.jpeg;*.bmp;*.gif\0All files\0*.*\0";
        ofn.lpstrTitle = L"Choose a background image";
    } else {
        ofn.lpstrFilter = L"Mood Music theme (*.moodtheme)\0*.moodtheme\0All files\0*.*\0";
        ofn.lpstrTitle = L"Import a theme";
    }
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!GetOpenFileNameW(&ofn)) return 0;
    to_u8(file, out, n);
    return 1;
}
int plat_save_file(char *out, int n, int kind, const char *suggested)
{
    OPENFILENAMEW ofn;
    wchar_t file[1024];
    (void)kind;
    to_w(suggested, file, 1024);
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFile = file;
    ofn.nMaxFile = 1024;
    ofn.lpstrFilter = L"Mood Music theme (*.moodtheme)\0*.moodtheme\0";
    ofn.lpstrDefExt = L"moodtheme";
    ofn.lpstrTitle = L"Export theme";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!GetSaveFileNameW(&ofn)) return 0;
    to_u8(file, out, n);
    return 1;
}
int plat_read_file(const char *path, char *buf, int n)
{
    wchar_t w[1024];
    FILE *f;
    int r;
    to_w(path, w, 1024);
    f = _wfopen(w, L"rb");
    if (!f) return -1;
    r = (int)fread(buf, 1, n, f);
    fclose(f);
    /* skip a UTF-8 byte-order mark */
    if (r >= 3 && (unsigned char)buf[0] == 0xEF && (unsigned char)buf[1] == 0xBB && (unsigned char)buf[2] == 0xBF) { memmove(buf, buf + 3, r - 3); r -= 3; }
    return r;
}
int plat_write_file(const char *path, const char *data)
{
    wchar_t w[1024];
    FILE *f;
    to_w(path, w, 1024);
    f = _wfopen(w, L"wb");
    if (!f) return 0;
    fputs(data, f);
    fclose(f);
    return 1;
}
int plat_clipboard_get(char *out, int n)
{
    HANDLE h;
    int ok = 0;
    if (!OpenClipboard(g_hwnd)) return 0;
    h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        wchar_t *w = (wchar_t *)GlobalLock(h);
        if (w) { to_u8(w, out, n); ok = 1; GlobalUnlock(h); }
    }
    CloseClipboard();
    return ok;
}
void plat_clipboard_set(const char *s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    HGLOBAL g;
    if (n <= 0 || !OpenClipboard(g_hwnd)) return;
    EmptyClipboard();
    g = GlobalAlloc(GMEM_MOVEABLE, n * sizeof(wchar_t));
    if (g) {
        MultiByteToWideChar(CP_UTF8, 0, s, -1, (wchar_t *)GlobalLock(g), n);
        GlobalUnlock(g);
        SetClipboardData(CF_UNICODETEXT, g);
    }
    CloseClipboard();
}
int plat_local_hour(void) { SYSTEMTIME st; GetLocalTime(&st); return st.wHour; }
int plat_today(void)
{
    SYSTEMTIME st;
    FILETIME ft;
    ULARGE_INTEGER u;
    GetLocalTime(&st);
    st.wHour = st.wMinute = st.wSecond = st.wMilliseconds = 0;
    SystemTimeToFileTime(&st, &ft);
    u.LowPart = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    return (int)(u.QuadPart / 864000000000ULL);   /* days since 1601 */
}
int plat_has_tray(void) { return 1; }
void plat_open_url(const char *url)
{
    wchar_t w[512];
    if (strncmp(url, "https://", 8)) return;   /* only ever open web links */
    to_w(url, w, 512);
    ShellExecuteW(NULL, L"open", w, NULL, NULL, SW_SHOWNORMAL);
}
int plat_font_installed(const char *family) { return cvg_font_installed(family); }

static void apply_window_style(void)
{
    HMODULE dwm;
    float op;
    LONG ex;
    if (!g_hwnd || !g_ui) return;
    dwm = GetModuleHandleW(L"dwmapi.dll");
    if (!dwm) dwm = LoadLibraryW(L"dwmapi.dll");
    if (dwm) {
        typedef HRESULT(WINAPI * SetAttr)(HWND, DWORD, LPCVOID, DWORD);
        SetAttr f = (SetAttr)(void *)GetProcAddress(dwm, "DwmSetWindowAttribute");
        if (f) {
            BOOL dark = ui_is_dark(g_ui) ? TRUE : FALSE;
            unsigned c = ui_window_color(g_ui);
            COLORREF cap = RGB((c >> 16) & 255, (c >> 8) & 255, c & 255);
            f(g_hwnd, 20, &dark, sizeof(dark));   /* DWMWA_USE_IMMERSIVE_DARK_MODE */
            f(g_hwnd, 35, &cap, sizeof(cap));     /* DWMWA_CAPTION_COLOR (Windows 11) */
        }
    }
    op = ui_opacity(g_ui);
    ex = GetWindowLongW(g_hwnd, GWL_EXSTYLE);
    if (op < 0.995f) {
        if (!(ex & WS_EX_LAYERED)) SetWindowLongW(g_hwnd, GWL_EXSTYLE, ex | WS_EX_LAYERED);
        SetLayeredWindowAttributes(g_hwnd, 0, (BYTE)(op * 255), LWA_ALPHA);
    } else if (ex & WS_EX_LAYERED) {
        SetWindowLongW(g_hwnd, GWL_EXSTYLE, ex & ~WS_EX_LAYERED);
        RedrawWindow(g_hwnd, NULL, NULL, RDW_ERASE | RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
    }
}
void plat_window_style_changed(void) { apply_window_style(); }

/* ------------------------------------------------------------------ */
/* Audio                                                               */
/* ------------------------------------------------------------------ */
/* Plays until quit. If the device disappears (headphones unplugged, output switched) or stops taking
 * buffers, it closes and reopens the default device instead of going silent forever. */
static DWORD WINAPI audio_thread(LPVOID param)
{
    WAVEFORMATEX fmt;
    static short pcm[NBUF][BUF_FRAMES * 2];
    static float fbuf[BUF_FRAMES * 2];
    int warned = 0;
    (void)param;
    _mm_setcsr(_mm_getcsr() | 0x8040);   /* flush denormals to zero */
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    ZeroMemory(&fmt, sizeof(fmt));
    fmt.wFormatTag = WAVE_FORMAT_PCM;
    fmt.nChannels = 2;
    fmt.nSamplesPerSec = SAMPLE_RATE;
    fmt.wBitsPerSample = 16;
    fmt.nBlockAlign = 4;
    fmt.nAvgBytesPerSec = SAMPLE_RATE * 4;
    while (!g_quit) {
        HWAVEOUT hwo;
        WAVEHDR hdr[NBUF];
        ULONGLONG last_done;
        int i, broken = 0;
        if (waveOutOpen(&hwo, WAVE_MAPPER, &fmt, (DWORD_PTR)g_audio_event, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
            if (!warned) { PostMessageW(g_hwnd, WM_APP_AUDIOFAIL, 0, 0); warned = 1; }
            for (i = 0; i < 20 && !g_quit; i++) Sleep(100);   /* try again in 2 s: a device may be plugged in */
            continue;
        }
        warned = 0;
        for (i = 0; i < NBUF; i++) {
            ZeroMemory(&hdr[i], sizeof(WAVEHDR));
            hdr[i].lpData = (LPSTR)pcm[i];
            hdr[i].dwBufferLength = BUF_FRAMES * 4;
            waveOutPrepareHeader(hwo, &hdr[i], sizeof(WAVEHDR));
            hdr[i].dwFlags |= WHDR_DONE;
        }
        last_done = GetTickCount64();
        while (!g_quit && !broken) {
            for (i = 0; i < NBUF; i++) {
                if (hdr[i].dwFlags & WHDR_DONE) {
                    int j;
                    engine_render(g_engine, fbuf, BUF_FRAMES);
                    for (j = 0; j < BUF_FRAMES * 2; j++) {
                        float x = fbuf[j] * 32767.0f;
                        if (!(x == x)) x = 0;   /* never pass NaN to the converter */
                        if (x > 32767.0f) x = 32767.0f;
                        if (x < -32768.0f) x = -32768.0f;
                        pcm[i][j] = (short)x;
                    }
                    hdr[i].dwFlags &= ~WHDR_DONE;
                    if (waveOutWrite(hwo, &hdr[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) { broken = 1; break; }
                    last_done = GetTickCount64();
                }
            }
            WaitForSingleObject(g_audio_event, 50);
            if (GetTickCount64() - last_done > 1500) broken = 1;   /* nothing played for 1.5 s: the device is gone */
        }
        waveOutReset(hwo);
        for (i = 0; i < NBUF; i++) waveOutUnprepareHeader(hwo, &hdr[i], sizeof(WAVEHDR));
        waveOutClose(hwo);
        if (broken && !g_quit) Sleep(300);
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Tray                                                                */
/* ------------------------------------------------------------------ */
static void tray_tip(NOTIFYICONDATAW *nid)
{
    char tip[256];
    wchar_t w[128];
    ui_now_playing(g_ui, tip, sizeof(tip));
    to_w(tip, w, 128);
    wcsncpy(nid->szTip, w, 127);
    nid->szTip[127] = 0;
}

static void tray_add(int show_hint)
{
    NOTIFYICONDATAW nid;
    ZeroMemory(&nid, sizeof(nid));
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_hwnd;
    nid.uID = TRAY_ID;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_APP_TRAY;
    nid.hIcon = g_icon_small;
    tray_tip(&nid);
    if (!g_tray_shown) Shell_NotifyIconW(NIM_ADD, &nid);
    else Shell_NotifyIconW(NIM_MODIFY, &nid);
    g_tray_shown = 1;
    if (show_hint && !plat_cfg_get_int("TrayHintShown", 0)) {
        nid.uFlags = NIF_INFO;
        wcscpy(nid.szInfoTitle, L"Mood Music is still here");
        wcscpy(nid.szInfo, L"The music keeps playing. Click the tray icon to open the window, or right-click it for controls.");
        nid.dwInfoFlags = NIIF_INFO;
        Shell_NotifyIconW(NIM_MODIFY, &nid);
        plat_cfg_set_int("TrayHintShown", 1);
    }
}

static void tray_remove(void)
{
    NOTIFYICONDATAW nid;
    if (!g_tray_shown) return;
    ZeroMemory(&nid, sizeof(nid));
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_hwnd;
    nid.uID = TRAY_ID;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    g_tray_shown = 0;
}

static void hide_to_tray(void)
{
    tray_add(1);
    ShowWindow(g_hwnd, SW_HIDE);
}

static void show_from_tray(void)
{
    ShowWindow(g_hwnd, SW_SHOW);
    if (IsIconic(g_hwnd)) ShowWindow(g_hwnd, SW_RESTORE);
    SetForegroundWindow(g_hwnd);
    tray_remove();
}

static void tray_menu(void)
{
    HMENU m = CreatePopupMenu();
    POINT pt;
    int cmd;
    AppendMenuW(m, MF_STRING, TM_PLAY, ui_playing(g_ui) ? L"Pause" : L"Play");
    AppendMenuW(m, MF_STRING, TM_NEXT, L"Next");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, TM_SHOW, L"Open Mood Music");
    AppendMenuW(m, MF_STRING, TM_QUIT, L"Quit");
    SetMenuDefaultItem(m, TM_SHOW, FALSE);
    GetCursorPos(&pt);
    SetForegroundWindow(g_hwnd);
    cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, g_hwnd, NULL);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    DestroyMenu(m);
    switch (cmd) {
    case TM_PLAY: ui_toggle_play(g_ui); break;
    case TM_NEXT: ui_next(g_ui); break;
    case TM_SHOW: show_from_tray(); break;
    case TM_QUIT: g_really_quit = 1; DestroyWindow(g_hwnd); break;
    }
    if (g_tray_shown) tray_add(0);   /* refresh the tooltip */
}

/* ------------------------------------------------------------------ */
/* Mini player and fullscreen                                          */
/* ------------------------------------------------------------------ */
static void set_corner_pref(int round_small)
{
    HMODULE dwm = GetModuleHandleW(L"dwmapi.dll");
    if (!dwm) dwm = LoadLibraryW(L"dwmapi.dll");
    if (dwm) {
        typedef HRESULT(WINAPI * SetAttr)(HWND, DWORD, LPCVOID, DWORD);
        SetAttr f = (SetAttr)(void *)GetProcAddress(dwm, "DwmSetWindowAttribute");
        int pref = round_small ? 2 : 0;   /* DWMWCP_ROUND / DEFAULT (Windows 11) */
        if (f) f(g_hwnd, 33, &pref, sizeof(pref));
    }
}

static void remember_normal(void)
{
    if (g_mini || g_full) return;
    g_normal_wp.length = sizeof(g_normal_wp);
    GetWindowPlacement(g_hwnd, &g_normal_wp);
    g_normal_style = GetWindowLongW(g_hwnd, GWL_STYLE);
}

static void restore_normal(void)
{
    SetWindowLongW(g_hwnd, GWL_STYLE, g_normal_style ? g_normal_style : (LONG)(WS_OVERLAPPEDWINDOW | WS_VISIBLE));
    SetWindowPos(g_hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED | SWP_NOACTIVATE);
    if (g_normal_wp.length == sizeof(g_normal_wp)) SetWindowPlacement(g_hwnd, &g_normal_wp);
    set_corner_pref(0);
    apply_window_style();
}

void plat_set_mini(int on, int w, int h)
{
    if (on == g_mini) return;
    if (on) {
        MONITORINFO mi;
        int x, y;
        if (g_full) plat_set_fullscreen(0);
        remember_normal();
        g_mini = 1;
        if (IsZoomed(g_hwnd)) ShowWindow(g_hwnd, SW_RESTORE);
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST), &mi);
        w = plat_cfg_get_int("MiniW", w);
        h = plat_cfg_get_int("MiniH", h);
        x = plat_cfg_get_int("MiniX", mi.rcWork.right - w - 24);
        y = plat_cfg_get_int("MiniY", mi.rcWork.bottom - h - 24);
        {   /* keep it on a screen that still exists */
            POINT c = {x + w / 2, y + h / 2};
            if (!MonitorFromPoint(c, MONITOR_DEFAULTTONULL)) { x = mi.rcWork.right - w - 24; y = mi.rcWork.bottom - h - 24; }
        }
        SetWindowLongW(g_hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(g_hwnd, HWND_TOPMOST, x, y, w, h, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        set_corner_pref(1);
    } else {
        RECT r;
        if (GetWindowRect(g_hwnd, &r)) {
            plat_cfg_set_int("MiniX", r.left); plat_cfg_set_int("MiniY", r.top);
            plat_cfg_set_int("MiniW", r.right - r.left); plat_cfg_set_int("MiniH", r.bottom - r.top);
        }
        g_mini = 0;
        restore_normal();
    }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

void plat_set_fullscreen(int on)
{
    if (on == g_full) return;
    if (on) {
        MONITORINFO mi;
        remember_normal();
        g_full = 1;
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLongW(g_hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(g_hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    } else {
        g_full = 0;
        restore_normal();
    }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

/* ------------------------------------------------------------------ */
/* Painting                                                            */
/* ------------------------------------------------------------------ */
static void ensure_backbuffer(HDC hdc, int w, int h)
{
    if (g_memdc && g_bw == w && g_bh == h) return;
    if (g_memdc) { SelectObject(g_memdc, g_oldbmp); DeleteObject(g_membmp); DeleteDC(g_memdc); }
    g_memdc = CreateCompatibleDC(hdc);
    {
        BITMAPINFO bi;
        void *bits;
        ZeroMemory(&bi, sizeof(bi));
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        g_membmp = CreateDIBSection(hdc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    }
    g_oldbmp = (HBITMAP)SelectObject(g_memdc, g_membmp);
    g_bw = w;
    g_bh = h;
}

static void paint(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT cr;
    GetClientRect(hwnd, &cr);
    if (cr.right > 0 && cr.bottom > 0) {
        Canvas *c;
        ensure_backbuffer(hdc, cr.right, cr.bottom);
        c = cvg_begin(g_memdc);
        ui_paint(g_ui, c, cr.right, cr.bottom);
        cvg_end(c);
        BitBlt(hdc, 0, 0, cr.right, cr.bottom, g_memdc, 0, 0, SRCCOPY);
    }
    EndPaint(hwnd, &ps);
}

/* ------------------------------------------------------------------ */
/* Window                                                              */
/* ------------------------------------------------------------------ */
static int map_key(WPARAM vk)
{
    switch (vk) {
    case VK_SPACE: return UK_SPACE;
    case VK_ESCAPE: return UK_ESC;
    case VK_TAB: return UK_TAB;
    case VK_RETURN: return UK_ENTER;
    case VK_BACK: return UK_BACK;
    case VK_DELETE: return UK_DEL;
    case VK_LEFT: return UK_LEFT;
    case VK_RIGHT: return UK_RIGHT;
    case VK_UP: return UK_UP;
    case VK_DOWN: return UK_DOWN;
    case VK_HOME: return UK_HOME;
    case VK_END: return UK_END;
    case VK_F11: return UK_F11;
    }
    if (vk >= 'A' && vk <= 'Z') return (int)vk;
    if (vk >= '0' && vk <= '9') return (int)vk;
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return (int)('0' + vk - VK_NUMPAD0);
    return 0;
}

static void save_placement(void)
{
    WINDOWPLACEMENT wp;
    HKEY k;
    wp.length = sizeof(wp);
    if (!GetWindowPlacement(g_hwnd, &wp)) return;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, REG_KEY, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) != ERROR_SUCCESS) return;
    RegSetValueExW(k, L"Placement", 0, REG_BINARY, (BYTE *)&wp, sizeof(wp));
    RegCloseKey(k);
}

static int load_placement(WINDOWPLACEMENT *wp)
{
    HKEY k;
    DWORD sz = sizeof(*wp), type;
    int ok = 0;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, REG_KEY, 0, KEY_READ, &k) != ERROR_SUCCESS) return 0;
    if (RegQueryValueExW(k, L"Placement", NULL, &type, (BYTE *)wp, &sz) == ERROR_SUCCESS && type == REG_BINARY &&
        sz == sizeof(*wp) && wp->length == sizeof(*wp))
        ok = 1;
    RegCloseKey(k);
    return ok;
}

/* One animation frame: tick the UI if a frame is due, then paint right away if anything changed.
 * Called from the main loop (and from WM_TIMER while Windows runs a modal loop), so a stream of
 * mouse messages can no longer starve the animation the way WM_TIMER alone did. */
static void do_frame(void)
{
    ULONGLONG now = GetTickCount64();
    if (!g_ui || !g_hwnd) return;
    if (now >= g_next_frame) {
        int fm = ui_frame_ms(g_ui);
        ui_tick(g_ui, (double)now);
        g_next_frame += fm;
        if (g_next_frame + 200 < now || g_next_frame > now + 200) g_next_frame = now + fm;   /* after sleep / clock jumps */
        if (g_tray_shown) {
            static ULONGLONG last;
            if (now - last > 2000) { last = now; tray_add(0); }
        }
        {   /* keep the taskbar title in step with what's playing */
            static char last_t[300];
            char t[300];
            ui_now_playing(g_ui, t, sizeof(t));
            if (strcmp(t, last_t)) {
                wchar_t w[300];
                strcpy(last_t, t);
                to_w(t, w, 300);
                SetWindowTextW(g_hwnd, w);
            }
        }
    }
    {
        /* in the background (another app focused) small animations redraw at 15 fps; the visualizer stays smooth */
        static ULONGLONG last_paint;
        int background = GetForegroundWindow() != g_hwnd && !g_full && !g_mini && ui_view(g_ui) != 2;
        if (g_dirty && background && now - last_paint < 66) return;
        if (g_dirty && IsWindowVisible(g_hwnd) && !IsIconic(g_hwnd)) last_paint = now;
    }
    if (g_dirty && IsWindowVisible(g_hwnd) && !IsIconic(g_hwnd)) {
        g_dirty = 0;
        RedrawWindow(g_hwnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_NOERASE);
    }
}

static LRESULT CALLBACK wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == g_msg_taskbar_created && g_msg_taskbar_created) {   /* Explorer restarted */
        if (g_tray_shown) { g_tray_shown = 0; tray_add(0); }
        return 0;
    }
    if (msg == g_msg_show_me && g_msg_show_me) { show_from_tray(); return 0; }

    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: g_dirty = 0; paint(hwnd); return 0;
    case WM_TIMER:   /* only a fallback for modal loops (moving the window, menus, dialogs) */
        do_frame();
        return 0;
    case WM_SIZE:
        if (wp == SIZE_MINIMIZED && ui_min_to_tray(g_ui)) { hide_to_tray(); return 0; }
        g_dirty = 1;
        if (wp != SIZE_MINIMIZED) RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_NOERASE);   /* live resize */
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        RECT r = {0, 0, 0, 0};
        int w = 780, h = 640;
        if (g_ui) ui_min_size(g_ui, &w, &h);
        r.right = w; r.bottom = h;
        if (!g_mini && !g_full) AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW, FALSE, 0);
        mm->ptMinTrackSize.x = r.right - r.left;
        mm->ptMinTrackSize.y = r.bottom - r.top;
        return 0;
    }
    case 0x02E0: { /* WM_DPICHANGED */
        RECT *r = (RECT *)lp;
        g_dpi = HIWORD(wp);
        ui_set_scale(g_ui, g_dpi / 96.0f);
        SetWindowPos(hwnd, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_NCHITTEST:
        if (g_mini) {
            POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            RECT r;
            int edge = (int)(6 * g_dpi / 96), l, t, rr, b;
            GetWindowRect(hwnd, &r);
            l = pt.x < r.left + edge; rr = pt.x >= r.right - edge; t = pt.y < r.top + edge; b = pt.y >= r.bottom - edge;
            if (t && l) return HTTOPLEFT;
            if (t && rr) return HTTOPRIGHT;
            if (b && l) return HTBOTTOMLEFT;
            if (b && rr) return HTBOTTOMRIGHT;
            if (l) return HTLEFT;
            if (rr) return HTRIGHT;
            if (t) return HTTOP;
            if (b) return HTBOTTOM;
            ScreenToClient(hwnd, &pt);
            if (ui_drag_area(g_ui, pt.x, pt.y)) return HTCAPTION;
            return HTCLIENT;
        }
        break;
    case WM_NCLBUTTONDBLCLK:
        if (g_mini && wp == HTCAPTION) return 0;   /* no maximize-on-double-click for the mini player */
        break;
    case WM_MOUSEMOVE:
        if (!g_tracking) {
            TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&tme);
            g_tracking = 1;
        }
        ui_mouse_move(g_ui, GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        return 0;
    case WM_MOUSELEAVE: g_tracking = 0; ui_mouse_leave(g_ui); return 0;
    case WM_LBUTTONDOWN: SetFocus(hwnd); ui_mouse_down(g_ui, GET_X_LPARAM(lp), GET_Y_LPARAM(lp), 0, 0); return 0;
    case WM_LBUTTONDBLCLK: ui_mouse_down(g_ui, GET_X_LPARAM(lp), GET_Y_LPARAM(lp), 0, 1); return 0;
    case WM_LBUTTONUP: ui_mouse_up(g_ui, GET_X_LPARAM(lp), GET_Y_LPARAM(lp), 0); return 0;
    case WM_RBUTTONUP: ui_mouse_down(g_ui, GET_X_LPARAM(lp), GET_Y_LPARAM(lp), 1, 0); return 0;
    case WM_CAPTURECHANGED: ui_mouse_up(g_ui, 0, 0, 0); return 0;
    case WM_MOUSEWHEEL: {
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd, &pt);
        ui_wheel(g_ui, pt.x, pt.y, GET_WHEEL_DELTA_WPARAM(wp) / 120.0f);
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            int c = ui_cursor(g_ui);
            SetCursor(LoadCursor(NULL, c == CUR_HAND ? IDC_HAND : c == CUR_IBEAM ? IDC_IBEAM : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_KEYDOWN: {
        int k = map_key(wp);
        if (k && ui_key(g_ui, k, GetKeyState(VK_CONTROL) < 0, GetKeyState(VK_SHIFT) < 0)) return 0;
        break;
    }
    case WM_CHAR: {
        static wchar_t high;
        wchar_t ch = (wchar_t)wp;
        if (ch >= 0xD800 && ch < 0xDC00) { high = ch; return 0; }
        if (ch >= 0xDC00 && ch < 0xE000 && high) { ui_char(g_ui, 0x10000 + ((high - 0xD800) << 10) + (ch - 0xDC00)); high = 0; return 0; }
        if (ch >= 32) ui_char(g_ui, ch);
        return 0;
    }
    case WM_APPCOMMAND: {
        int cmd = GET_APPCOMMAND_LPARAM(lp);
        if (cmd == APPCOMMAND_MEDIA_PLAY_PAUSE) { ui_toggle_play(g_ui); return TRUE; }
        if (cmd == APPCOMMAND_MEDIA_PLAY) { if (!ui_playing(g_ui)) ui_toggle_play(g_ui); return TRUE; }
        if (cmd == APPCOMMAND_MEDIA_PAUSE || cmd == APPCOMMAND_MEDIA_STOP) { if (ui_playing(g_ui)) ui_toggle_play(g_ui); return TRUE; }
        if (cmd == APPCOMMAND_MEDIA_NEXTTRACK) { ui_next(g_ui); return TRUE; }
        break;
    }
    case WM_APP_TRAY:
        switch (LOWORD(lp)) {
        case WM_LBUTTONUP: case WM_LBUTTONDBLCLK: show_from_tray(); break;
        case WM_RBUTTONUP: case WM_CONTEXTMENU: tray_menu(); break;
        }
        return 0;
    case WM_APP_AUDIOFAIL:
        MessageBoxW(hwnd, L"Could not open an audio output device.\nCheck that speakers or headphones are connected, then restart Mood Music.",
                    L"Mood Music", MB_ICONWARNING | MB_OK);
        return 0;
    case WM_CLOSE:
        if (!g_really_quit && ui_close_to_tray(g_ui)) { hide_to_tray(); return 0; }
        DestroyWindow(hwnd);
        return 0;
    case WM_QUERYENDSESSION: g_really_quit = 1; return TRUE;
    case WM_DESTROY:
        if (g_mini || g_full) {   /* save the normal window, not the mini player */
            if (g_mini) ui_leave_mini(g_ui);
            if (g_full) plat_set_fullscreen(0);
        }
        save_placement();
        ui_save(g_ui);
        tray_remove();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void dpi_awareness(void)
{
    HMODULE u = GetModuleHandleW(L"user32.dll");
    typedef BOOL(WINAPI * SetCtx)(HANDLE);
    SetCtx f = u ? (SetCtx)(void *)GetProcAddress(u, "SetProcessDpiAwarenessContext") : NULL;
    if (!f || !f((HANDLE)(INT_PTR)-4)) SetProcessDPIAware();   /* -4 = per-monitor v2 */
}

static int window_dpi(HWND hwnd)
{
    HMODULE u = GetModuleHandleW(L"user32.dll");
    typedef UINT(WINAPI * GetDpi)(HWND);
    GetDpi f = u ? (GetDpi)(void *)GetProcAddress(u, "GetDpiForWindow") : NULL;
    if (f && hwnd) return (int)f(hwnd);
    {
        HDC dc = GetDC(NULL);
        int d = GetDeviceCaps(dc, LOGPIXELSY);
        ReleaseDC(NULL, dc);
        return d;
    }
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmdline, int show)
{
    WNDCLASSEXW wc;
    MSG msg;
    HANDLE mutex;
    WINDOWPLACEMENT wpl;
    int have_place;
    (void)prev; (void)cmdline;
    g_inst = inst;

    g_msg_show_me = RegisterWindowMessageW(L"MoodMusic.ShowWindow");
    mutex = CreateMutexW(NULL, TRUE, L"MoodMusic.SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(L"MoodMusicWnd", NULL);
        if (other) PostMessageW(other, g_msg_show_me, 0, 0);
        return 0;
    }

    dpi_awareness();
    g_dpi = window_dpi(NULL);
    cvg_startup();
    srand(GetTickCount());

    g_engine = engine_create(SAMPLE_RATE, GetTickCount() ^ (GetCurrentProcessId() << 16));
    g_ui = ui_create(g_engine, g_dpi / 96.0f);

    g_icon = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    g_icon_small = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = wndproc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = g_icon;
    wc.hIconSm = g_icon_small;
    wc.lpszClassName = L"MoodMusicWnd";
    RegisterClassExW(&wc);
    g_msg_taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");

    {
        float s = g_dpi / 96.0f;
        RECT r = {0, 0, (LONG)(980 * s), (LONG)(720 * s)};
        int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
        AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW, FALSE, 0);
        g_hwnd = CreateWindowExW(0, L"MoodMusicWnd", L"Mood Music", WS_OVERLAPPEDWINDOW,
                                 (sw - (r.right - r.left)) / 2, (sh - (r.bottom - r.top)) / 2,
                                 r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
    }
    {   /* the window may be on a monitor with a different scale */
        int d = window_dpi(g_hwnd);
        if (d != g_dpi) { g_dpi = d; ui_set_scale(g_ui, d / 96.0f); }
    }
    apply_window_style();
    have_place = load_placement(&wpl);
    if (have_place) {
        /* never come back hidden or minimized (it may have been in the tray when closed) */
        wpl.showCmd = wpl.showCmd == SW_SHOWMAXIMIZED ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
        SetWindowPlacement(g_hwnd, &wpl);
    } else ShowWindow(g_hwnd, show);
    UpdateWindow(g_hwnd);

    g_audio_event = CreateEventW(NULL, FALSE, FALSE, NULL);
    g_audio_thread = CreateThread(NULL, 0, audio_thread, NULL, 0, NULL);
    SetTimer(g_hwnd, TIMER_ID, 15, NULL);   /* fallback only: keeps frames going inside modal loops */
    timeBeginPeriod(1);                     /* accurate 16 ms waits for the visualizer */
    g_next_frame = GetTickCount64();

    for (;;) {
        int quit = 0;
        ULONGLONG now;
        DWORD wait;
        /* handle everything that's waiting, but never for longer than one frame */
        ULONGLONG budget = GetTickCount64() + 12;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { quit = 1; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (GetTickCount64() >= budget) break;
        }
        if (quit) break;
        do_frame();
        now = GetTickCount64();
        wait = g_next_frame > now ? (DWORD)(g_next_frame - now) : 0;
        if (wait > 100) wait = 100;
        if (wait) MsgWaitForMultipleObjectsEx(0, NULL, wait, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    }
    timeEndPeriod(1);

    InterlockedExchange(&g_quit, 1);
    SetEvent(g_audio_event);
    WaitForSingleObject(g_audio_thread, 2000);
    engine_destroy(g_engine);
    cvg_shutdown();
    if (mutex) CloseHandle(mutex);
    return 0;
}
