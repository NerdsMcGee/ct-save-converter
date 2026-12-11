/* Windows front end: From and To panels, each with a format, a location and its slots.
 * Run with arguments to use the command line instead (see cli.c). */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "saves.h"
#include "cli.h"
#include "io.h"

enum {
    ID_F_BASE = 100, ID_T_BASE = 200,       /* +0..2 format radios, +3 path, +4 browse, +5 slot list, +6 group */
    ID_BACKUP = 300, ID_WARN, ID_STATUS, ID_CONVERT, ID_REFRESH
};
#define R_STEAM 0
#define R_PATH 3
#define R_BROWSE 4
#define R_LIST 5

typedef struct {
    int base;                  /* ID_F_BASE or ID_T_BASE */
    ct_fmt fmt;
    ct_slot slots[CT_MAX_SLOTS];
    int listed;                /* ct_list result */
    int sel;
    wchar_t last_dir[2][IO_PATH_MAX]; /* remembered location per kind: [0] folder (Steam/Mobile), [1] DS file */
} side_t;

static side_t g_side[2];
static HWND g_wnd, g_warn, g_status;
static HFONT g_font;
static int g_dpi = 96, g_filling;
#define S(v) MulDiv((v), g_dpi, 96)
#define FROM (&g_side[0])
#define TO   (&g_side[1])

static void to_utf8(const wchar_t *w, char *u, int n) { WideCharToMultiByte(CP_UTF8, 0, w, -1, u, n, NULL, NULL); }
static void to_wide(const char *u, wchar_t *w, int n) { MultiByteToWideChar(CP_UTF8, 0, u, -1, w, n); }
static HWND item(side_t *sd, int r) { return GetDlgItem(g_wnd, sd->base + r); }
static void get_path(side_t *sd, wchar_t *w, char *u) {
    GetWindowTextW(item(sd, R_PATH), w, IO_PATH_MAX);
    to_utf8(w, u, 3 * IO_PATH_MAX);
}
static const wchar_t *fmt_w(ct_fmt f) { return f == CT_STEAM ? L"Steam" : f == CT_MOBILE ? L"Mobile" : L"DS"; }
static void fmt_time(uint32_t t, wchar_t *b, int n) { _snwprintf(b, n, L"%u:%02u:%02u", t / 3600, t / 60 % 60, t % 60); }

static void steam_save_dir(wchar_t *dir, size_t n) {
    wchar_t docs[MAX_PATH];
    dir[0] = 0;
    if (SHGetFolderPathW(NULL, CSIDL_PERSONAL, NULL, 0, docs) == S_OK) {
        _snwprintf(dir, n, L"%s\\My Games\\Chrono Trigger", docs);
        if (GetFileAttributesW(dir) == INVALID_FILE_ATTRIBUTES) dir[0] = 0;
    }
}

/* ---------- warnings and slot lists ---------- */
static void update_warning(void) {
    wchar_t w[1024] = L"", t[32], fpw[IO_PATH_MAX], tpw[IO_PATH_MAX];
    char fpu[3 * IO_PATH_MAX], tpu[3 * IO_PATH_MAX];
    get_path(FROM, fpw, fpu); get_path(TO, tpw, tpu);
#define ADD(...) do { size_t l = wcslen(w); _snwprintf(w + l, 1023 - l, __VA_ARGS__); w[1023] = 0; } while (0)
    if (FROM->fmt == TO->fmt) ADD(L"From and To are both %s. Pick a different format to convert to. ", fmt_w(TO->fmt));
    if (!fpw[0]) ADD(L"Choose where your %s saves are. ", fmt_w(FROM->fmt));
    else if (FROM->listed == -1) ADD(L"That %s folder doesn't exist. ", fmt_w(FROM->fmt));
    else if (FROM->listed == -2) ADD(L"That file isn't a Chrono Trigger DS save. ");
    else if (FROM->listed == 0) ADD(L"No %s saves found there. ", fmt_w(FROM->fmt));
    else if (FROM->sel >= 0 && FROM->slots[FROM->sel].state != 1) ADD(L"From slot %d is empty. ", FROM->sel + 1);
    if (!tpw[0]) ADD(L"Choose where to write the %s save. ", fmt_w(TO->fmt));
    else if (TO->listed == -1) ADD(L"That %s folder doesn't exist. ", fmt_w(TO->fmt));
    else if (TO->listed == -2) ADD(L"The To file isn't a Chrono Trigger DS save, so it can't be written into. ");
    else if (TO->sel >= 0 && TO->slots[TO->sel].state == 1) {
        fmt_time(TO->slots[TO->sel].play_seconds, t, 32);
        ADD(L"To slot %d already has a save (%s). It will be replaced%s. ", TO->sel + 1, t,
            IsDlgButtonChecked(g_wnd, ID_BACKUP) == BST_CHECKED ? L" (a .bak copy is kept)" : L"");
    }
    if (TO->fmt == CT_DS && tpw[0] && TO->listed == 0 && GetFileAttributesW(tpw) == INVALID_FILE_ATTRIBUTES)
        ADD(L"A new DS save file will be created. ");
    if (FROM->fmt != TO->fmt) {
        if (TO->fmt == CT_DS) ADD(L"DS-only settings come from a fresh DS save. ");
        if (FROM->fmt == CT_DS) ADD(L"Steam-only settings (volume and similar) use the game's defaults. ");
    }
    if (FROM->fmt != CT_DS && TO->fmt != CT_DS && FROM->fmt != TO->fmt && fpw[0] && tpw[0] && io_same(fpu, tpu))
        ADD(L"From and To are the same folder: keep Steam and Mobile saves in separate folders. ");
#undef ADD
    SetWindowTextW(g_warn, w);
}

static void refresh(side_t *sd) {
    wchar_t pw[IO_PATH_MAX], b[64];
    char pu[3 * IO_PATH_MAX];
    get_path(sd, pw, pu);
    sd->listed = ct_list(sd->fmt, pu, sd->slots);
    HWND lv = item(sd, R_LIST);
    int n = ct_slot_count(sd->fmt);
    if (sd->sel >= n) sd->sel = -1;
    if (sd == FROM && (sd->sel < 0 || sd->slots[sd->sel].state != 1)) {   /* pick the first save */
        sd->sel = -1;
        for (int i = 0; i < n && sd->sel < 0; i++) if (sd->slots[i].state == 1) sd->sel = i;
    }
    if (sd == TO && sd->sel < 0) {                                         /* pick the first empty slot */
        for (int i = 0; i < n && sd->sel < 0; i++) if (sd->slots[i].state == 0) sd->sel = i;
        if (sd->sel < 0) sd->sel = 0;
    }
    g_filling = 1;
    SendMessageW(lv, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(lv);
    for (int i = 0; i < n; i++) {
        const ct_slot *s = &sd->slots[i];
        LVITEMW it = {0};
        it.mask = LVIF_TEXT; it.iItem = i;
        _snwprintf(b, 64, L"%d", i + 1); it.pszText = b;
        ListView_InsertItem(lv, &it);
        if (s->state == 1) {
            fmt_time(s->play_seconds, b, 64); ListView_SetItemText(lv, i, 1, b);
            _snwprintf(b, 64, L"%u", s->gold); ListView_SetItemText(lv, i, 2, b);
            to_wide(s->name, b, 64); ListView_SetItemText(lv, i, 3, b);
        } else {
            wcscpy(b, s->state < 0 ? L"Unreadable" : L"Empty"); ListView_SetItemText(lv, i, 1, b);
        }
        to_wide(s->file, b, 64); ListView_SetItemText(lv, i, 4, b);
    }
    if (sd->sel >= 0) {
        ListView_SetItemState(lv, sd->sel, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(lv, sd->sel, FALSE);
    }
    SendMessageW(lv, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(lv, NULL, TRUE);
    g_filling = 0;
    update_warning();
}

static void set_format(side_t *sd, ct_fmt f, int keep_path) {
    int oldkind = sd->fmt == CT_DS, newkind = f == CT_DS;
    if (!keep_path && oldkind != newkind) {   /* folder <-> file: remember each kind's location separately */
        GetWindowTextW(item(sd, R_PATH), sd->last_dir[oldkind], IO_PATH_MAX);
        SetWindowTextW(item(sd, R_PATH), sd->last_dir[newkind]);
    }
    sd->fmt = f;
    CheckRadioButton(g_wnd, sd->base, sd->base + 2, sd->base + f);
    if (!keep_path && f == CT_STEAM) {
        wchar_t cur[IO_PATH_MAX];
        GetWindowTextW(item(sd, R_PATH), cur, IO_PATH_MAX);
        if (!cur[0]) { steam_save_dir(cur, IO_PATH_MAX); SetWindowTextW(item(sd, R_PATH), cur); }
    }
    sd->sel = -1;
    refresh(sd);
}

/* ---------- browsing ---------- */
static int CALLBACK bff_cb(HWND h, UINT m, LPARAM lp, LPARAM data) {
    (void)lp;
    if (m == BFFM_INITIALIZED && data && *(const wchar_t *)data) SendMessageW(h, BFFM_SETSELECTIONW, TRUE, data);
    return 0;
}

static void browse(side_t *sd) {
    wchar_t cur[IO_PATH_MAX], file[IO_PATH_MAX] = L"";
    GetWindowTextW(item(sd, R_PATH), cur, IO_PATH_MAX);
    int picked = 0;
    if (sd->fmt == CT_DS) {
        wcsncpy(file, cur, IO_PATH_MAX - 1);
        OPENFILENAMEW ofn = {0};
        ofn.lStructSize = sizeof ofn;
        ofn.hwndOwner = g_wnd;
        ofn.lpstrFilter = L"DS save (*.sav, *.dsv, Action Replay *.duc)\0*.sav;*.dsv;*.duc\0All files\0*.*\0";
        ofn.lpstrFile = file;
        ofn.nMaxFile = IO_PATH_MAX;
        ofn.lpstrDefExt = L"sav";
        ofn.Flags = OFN_EXPLORER | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
        if (sd == FROM) {
            ofn.lpstrTitle = L"Pick the DS save to convert";
            ofn.Flags |= OFN_FILEMUSTEXIST;
            picked = GetOpenFileNameW(&ofn);
        } else {
            ofn.lpstrTitle = L"DS save to write into (an existing file keeps its other slots)";
            picked = GetSaveFileNameW(&ofn);
        }
    } else {
        BROWSEINFOW bi = {0};
        wchar_t title[128];
        _snwprintf(title, 128, sd == FROM ? L"Pick the folder with your %s saves" : L"Pick the %s save folder to write into",
                   fmt_w(sd->fmt));
        bi.hwndOwner = g_wnd;
        bi.lpszTitle = title;
        bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
        bi.lpfn = bff_cb;
        bi.lParam = (LPARAM)cur;
        PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
        if (pidl) { picked = SHGetPathFromIDListW(pidl, file); CoTaskMemFree(pidl); }
    }
    if (!picked) return;
    SetWindowTextW(item(sd, R_PATH), file);
    char u[3 * IO_PATH_MAX]; to_utf8(file, u, sizeof u);
    int f = ct_detect(u);
    if (f >= 0 && (ct_fmt)f != sd->fmt && (f == CT_DS) == (sd->fmt == CT_DS)) set_format(sd, (ct_fmt)f, 1);
    else { sd->sel = -1; refresh(sd); }
}

/* ---------- convert ---------- */
static void do_convert(void) {
    wchar_t fpw[IO_PATH_MAX], tpw[IO_PATH_MAX], msg[2048], t[32], w1[IO_PATH_MAX], w2[IO_PATH_MAX];
    char fpu[3 * IO_PATH_MAX], tpu[3 * IO_PATH_MAX], err[512];
    get_path(FROM, fpw, fpu); get_path(TO, tpw, tpu);
    if (FROM->sel < 0 || FROM->slots[FROM->sel].state != 1) {
        SetWindowTextW(g_status, L"Pick a filled From slot first.");
        return;
    }
    if (TO->sel < 0) { SetWindowTextW(g_status, L"Pick a To slot first."); return; }
    if (TO->slots[TO->sel].state == 1 && IsDlgButtonChecked(g_wnd, ID_BACKUP) != BST_CHECKED) {
        wchar_t q[256];
        _snwprintf(q, 256, L"%s slot %d already has a save and no backup will be kept. Replace it?", fmt_w(TO->fmt), TO->sel + 1);
        if (MessageBoxW(g_wnd, q, L"Replace save?", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
    }
    ct_result r;
    int backup = IsDlgButtonChecked(g_wnd, ID_BACKUP) == BST_CHECKED;
    if (ct_transfer(FROM->fmt, fpu, FROM->sel, TO->fmt, tpu, TO->sel, backup, &r, err, sizeof err)) {
        wchar_t we[512]; to_wide(err, we, 512);
        _snwprintf(msg, 2048, L"Not converted: %s", we);
        SetWindowTextW(g_status, msg);
        return;
    }
    fmt_time(r.play_seconds, t, 32);
    wchar_t name[32]; to_wide(r.name, name, 32);
    const char *f1 = strrchr(r.written[0], '\\'); f1 = f1 ? f1 + 1 : r.written[0];
    to_wide(f1, w1, IO_PATH_MAX);
    to_wide(r.written[1][0] ? "meta.bin" : "", w2, IO_PATH_MAX);
    _snwprintf(msg, 2048, L"Done. Wrote %s slot %d (%s%s%s). Play time %s, gold %u, \"%s\".%s",
               fmt_w(TO->fmt), TO->sel + 1, w1, w2[0] ? L" and " : L"", w2, t, r.gold, name,
               r.backups[0][0] || r.backups[1][0] ? L" Backups of the replaced files were kept next to them." : L"");
    msg[2047] = 0;
    SetWindowTextW(g_status, msg);
    refresh(TO);
}

/* ---------- window ---------- */
static HWND add(const wchar_t *cls, const wchar_t *text, DWORD style, DWORD ex, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style,
                             S(x), S(y), S(w), S(h), g_wnd, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)g_font, TRUE);
    return c;
}

static void build_side(side_t *sd, const wchar_t *title, int x) {
    int b = sd->base;
    add(L"BUTTON", title, BS_GROUPBOX, 0, x, 8, 392, 384, b + 6);
    add(L"BUTTON", L"Steam", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 0, x + 14, 30, 80, 22, b + 0);
    add(L"BUTTON", L"Mobile", BS_AUTORADIOBUTTON, 0, x + 100, 30, 80, 22, b + 1);
    add(L"BUTTON", L"DS", BS_AUTORADIOBUTTON, 0, x + 186, 30, 80, 22, b + 2);
    add(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP | WS_GROUP, WS_EX_CLIENTEDGE, x + 14, 60, 284, 24, b + R_PATH);
    add(L"BUTTON", L"Browse…", WS_TABSTOP, 0, x + 304, 59, 76, 26, b + R_BROWSE);
    HWND lv = add(WC_LISTVIEWW, L"", WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER,
                  WS_EX_CLIENTEDGE, x + 14, 94, 366, 286, b + R_LIST);
    ListView_SetExtendedListViewStyle(lv, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    static const wchar_t *cols[] = {L"Slot", L"Play time", L"Gold", L"Name", L"File"};
    static const int widths[] = {40, 72, 64, 72, 112};
    for (int i = 0; i < 5; i++) {
        LVCOLUMNW c = {0};
        c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
        c.fmt = (i == 2) ? LVCFMT_RIGHT : LVCFMT_LEFT;
        c.cx = S(widths[i]);
        c.pszText = (LPWSTR)cols[i];
        ListView_InsertColumn(lv, i, &c);
    }
}

static LRESULT CALLBACK wndproc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        g_wnd = h;
        NONCLIENTMETRICSW ncm;
        ZeroMemory(&ncm, sizeof ncm);
        ncm.cbSize = sizeof ncm;
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0);
        g_font = CreateFontIndirectW(&ncm.lfMessageFont);
        FROM->base = ID_F_BASE; TO->base = ID_T_BASE;
        FROM->sel = TO->sel = -1;
        build_side(FROM, L"From", 12);
        build_side(TO, L"To", 416);
        HWND bk = add(L"BUTTON", L"Back up any file that gets replaced (.bak next to it)", BS_AUTOCHECKBOX | WS_TABSTOP | WS_GROUP, 0,
                      14, 402, 420, 22, ID_BACKUP);
        SendMessageW(bk, BM_SETCHECK, BST_CHECKED, 0);
        add(L"BUTTON", L"Refresh", WS_TABSTOP, 0, 610, 400, 76, 26, ID_REFRESH);
        g_warn = add(L"STATIC", L"", SS_LEFT, 0, 14, 430, 794, 36, ID_WARN);
        g_status = add(L"STATIC", L"Pick a save on the left and a slot on the right, then click Convert.", SS_LEFT, 0,
                       14, 470, 660, 52, ID_STATUS);
        add(L"BUTTON", L"Convert", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, 692, 398, 118, 30, ID_CONVERT);
        FROM->fmt = CT_MOBILE; TO->fmt = CT_STEAM;   /* so set_format sees a change */
        set_format(FROM, CT_STEAM, 0);
        set_format(TO, CT_MOBILE, 0);
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        for (int s = 0; s < 2; s++) {
            side_t *sd = &g_side[s];
            if (id >= sd->base && id <= sd->base + 2 && code == BN_CLICKED) {
                if ((ct_fmt)(id - sd->base) != sd->fmt) set_format(sd, (ct_fmt)(id - sd->base), 0);
                return 0;
            }
            if (id == sd->base + R_BROWSE) { browse(sd); return 0; }
            if (id == sd->base + R_PATH && code == EN_KILLFOCUS) { refresh(sd); return 0; }
        }
        if (id == ID_CONVERT) do_convert();
        else if (id == ID_REFRESH) { refresh(FROM); refresh(TO); }
        else if (id == ID_BACKUP) update_warning();
        return 0;
    }
    case WM_NOTIFY: {
        NMHDR *nh = (NMHDR *)lp;
        if (nh->code == LVN_ITEMCHANGED && !g_filling) {
            NMLISTVIEW *nl = (NMLISTVIEW *)lp;
            side_t *sd = (int)nh->idFrom == ID_F_BASE + R_LIST ? FROM : (int)nh->idFrom == ID_T_BASE + R_LIST ? TO : NULL;
            if (sd && (nl->uNewState & LVIS_SELECTED) && !(nl->uOldState & LVIS_SELECTED)) {
                sd->sel = nl->iItem;
                update_warning();
            }
        }
        return 0;
    }
    case WM_CTLCOLORSTATIC:
        SetBkMode((HDC)wp, TRANSPARENT);
        if ((HWND)lp == g_warn) SetTextColor((HDC)wp, RGB(0xA0, 0x4A, 0x00));
        return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
    case WM_ACTIVATEAPP:
        if (wp && g_status) { refresh(FROM); refresh(TO); }   /* pick up files copied in the meantime */
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static int run_cli(void) {
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        freopen("CONOUT$", "w", stdout);
        freopen("CONOUT$", "w", stderr);
    }
    int argc = 0;
    wchar_t **wargv = CommandLineToArgvW(GetCommandLineW(), &argc);
    char **argv = calloc(argc + 1, sizeof *argv);
    for (int i = 0; i < argc; i++) {
        int n = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, NULL, 0, NULL, NULL);
        argv[i] = malloc(n);
        WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, argv[i], n, NULL, NULL);
    }
    int rc = cli_main(argc, argv);
    fflush(stdout); fflush(stderr);
    return rc;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
    (void)prev;
    if (cmd && cmd[0]) return run_cli();
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof icc;
    icc.dwICC = ICC_STANDARD_CLASSES | ICC_LISTVIEW_CLASSES;
    InitCommonControlsEx(&icc);
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = wndproc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"CTSaveConverter";
    RegisterClassW(&wc);
    HDC dc = GetDC(NULL); g_dpi = GetDeviceCaps(dc, LOGPIXELSY); ReleaseDC(NULL, dc);
    RECT r = {0, 0, S(820), S(530)};
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&r, style, FALSE);
    HWND w = CreateWindowW(wc.lpszClassName, L"Chrono Trigger save converter: Steam, Mobile, DS", style,
                           CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
    ShowWindow(w, show);
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(w, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    }
    CoUninitialize();
    return 0;
}
