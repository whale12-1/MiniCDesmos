/* theme.c — светлая и тёмная темы интерфейса.
 *
 * Тема следует настройке Windows «Режим приложений» (реестр AppsUseLightTheme) или
 * выбирается в меню «Вид → Тема». Тёмный заголовок окна — атрибут DWM 20
 * (DWMWA_USE_IMMERSIVE_DARK_MODE). Тёмные всплывающие меню и полосы прокрутки
 * включаются недокументированными функциями uxtheme.dll по номерам (так делают
 * Проводник и Блокнот++): при их отсутствии остаются светлыми — это не ошибка. */
#include "ui/ui.h"

#include <uxtheme.h>

UiTheme T;

typedef BOOL(WINAPI *PFN_AllowDark)(HWND, BOOL);
typedef int(WINAPI *PFN_SetAppMode)(int);
typedef void(WINAPI *PFN_Flush)(void);

static PFN_AllowDark p_allow_dark;
static PFN_SetAppMode p_set_app_mode;
static PFN_Flush p_flush_menus;

static void load_uxtheme_ordinals(void)
{
    static int done = 0;
    HMODULE ux;
    if (done) return;
    done = 1;
    ux = LoadLibraryExW(L"uxtheme.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!ux) return;
    p_allow_dark = (PFN_AllowDark)(void *)GetProcAddress(ux, MAKEINTRESOURCEA(133));
    p_set_app_mode = (PFN_SetAppMode)(void *)GetProcAddress(ux, MAKEINTRESOURCEA(135));
    p_flush_menus = (PFN_Flush)(void *)GetProcAddress(ux, MAKEINTRESOURCEA(136));
}

int system_prefers_dark(void)
{
    DWORD v = 1, sz = sizeof v;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &v, &sz) != ERROR_SUCCESS)
        return 0;
    return v == 0;
}

static void fill_light(UiTheme *t)
{
    t->window = RGB(0xF4, 0xF5, 0xF7);
    t->surface = RGB(0xFF, 0xFF, 0xFF);
    t->surface2 = RGB(0xEA, 0xEC, 0xF0);
    t->surface_hover = RGB(0xDF, 0xE2, 0xE8);
    t->border = RGB(0xD9, 0xDD, 0xE3);
    t->text = RGB(0x1E, 0x26, 0x33);
    t->text2 = RGB(0x4B, 0x55, 0x63);
    t->text3 = RGB(0x84, 0x8D, 0x9B);
    t->accent = RGB(0x25, 0x63, 0xEB);
    t->accent_hover = RGB(0x1D, 0x4E, 0xD8);
    t->accent_text = RGB(0xFF, 0xFF, 0xFF);
    t->error = RGB(0xDC, 0x26, 0x26);
    t->warn = RGB(0xC2, 0x6D, 0x05);
    t->syn_num = RGB(0x0E, 0x7C, 0x86);
    t->syn_fn = RGB(0x7C, 0x3A, 0xED);
    t->syn_var = RGB(0x1D, 0x4E, 0xD8);
    t->syn_comment = RGB(0x8A, 0x93, 0xA0);
    t->syn_op = RGB(0x4B, 0x55, 0x63);
    t->dark = 0;
    render_theme_light(&t->canvas);
}

static void fill_dark(UiTheme *t)
{
    t->window = RGB(0x1A, 0x1D, 0x23);
    t->surface = RGB(0x22, 0x26, 0x2E);
    t->surface2 = RGB(0x2B, 0x30, 0x39);
    t->surface_hover = RGB(0x35, 0x3B, 0x46);
    t->border = RGB(0x34, 0x3A, 0x45);
    t->text = RGB(0xE6, 0xE9, 0xEE);
    t->text2 = RGB(0xB3, 0xBB, 0xC7);
    t->text3 = RGB(0x7C, 0x86, 0x95);
    t->accent = RGB(0x3B, 0x82, 0xF6);
    t->accent_hover = RGB(0x60, 0xA5, 0xFA);
    t->accent_text = RGB(0xFF, 0xFF, 0xFF);
    t->error = RGB(0xF8, 0x71, 0x71);
    t->warn = RGB(0xFB, 0xBF, 0x24);
    t->syn_num = RGB(0x5E, 0xEA, 0xD4);
    t->syn_fn = RGB(0xC4, 0xB5, 0xFD);
    t->syn_var = RGB(0x93, 0xC5, 0xFD);
    t->syn_comment = RGB(0x6B, 0x75, 0x84);
    t->syn_op = RGB(0xB3, 0xBB, 0xC7);
    t->dark = 1;
    render_theme_dark(&t->canvas);
}

/* заголовок столбцов шлёт NM_CUSTOMDRAW своему родителю — списку, поэтому цвет его
 * текста задаётся в подклассе списка */
static LRESULT CALLBACK list_subclass(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id;
    (void)ref;
    if (msg == WM_NOTIFY && ((NMHDR *)lp)->hwndFrom == ListView_GetHeader(h) && ((NMHDR *)lp)->code == NM_CUSTOMDRAW) {
        NMCUSTOMDRAW *cd = (NMCUSTOMDRAW *)lp;
        if (cd->dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
        if (cd->dwDrawStage == CDDS_ITEMPREPAINT) {
            SetTextColor(cd->hdc, T.text3);
            return CDRF_DODEFAULT;
        }
    }
    return DefSubclassProc(h, msg, wp, lp);
}

/* применить тему ко всему окну: DWM-заголовок, меню, кисти, цвета элементов */
void theme_apply(void)
{
    int dark = A.theme_mode == THEME_DARK || (A.theme_mode == THEME_SYSTEM && system_prefers_dark());
    BOOL d = dark ? TRUE : FALSE;
    HWND themed[] = {A.graphs, A.points, A.msg, A.edit};
    size_t i;
    load_uxtheme_ordinals();
    if (dark)
        fill_dark(&T);
    else
        fill_light(&T);
    if (T.br_window) DeleteObject(T.br_window);
    if (T.br_surface) DeleteObject(T.br_surface);
    T.br_window = CreateSolidBrush(T.window);
    T.br_surface = CreateSolidBrush(T.surface);
    if (p_set_app_mode) p_set_app_mode(dark ? 2 /* ForceDark */ : 3 /* ForceLight */);
    if (p_flush_menus) p_flush_menus();
    if (A.wnd) {
        DwmSetWindowAttribute(A.wnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &d, sizeof d);
        DwmSetWindowAttribute(A.wnd, 19 /* то же в Windows 10 до 20H1 */, &d, sizeof d);
    }
    for (i = 0; i < sizeof themed / sizeof themed[0]; i++) {
        if (!themed[i]) continue;
        if (p_allow_dark) p_allow_dark(themed[i], d);
        SetWindowTheme(themed[i], dark ? L"DarkMode_Explorer" : L"Explorer", NULL);
    }
    {
        HWND lists[] = {A.graphs, A.points};
        for (i = 0; i < 2; i++) {
            HWND hdr;
            if (!lists[i]) continue;
            ListView_SetBkColor(lists[i], T.surface);
            ListView_SetTextBkColor(lists[i], T.surface);
            ListView_SetTextColor(lists[i], T.text);
            SetWindowSubclass(lists[i], list_subclass, 2, 0);
            hdr = ListView_GetHeader(lists[i]);
            if (hdr) {
                if (p_allow_dark) p_allow_dark(hdr, d);
                SetWindowTheme(hdr, dark ? L"DarkMode_ItemsView" : L"ItemsView", NULL);
            }
        }
    }
    editor_apply_theme();
    A.ro.th = T.canvas;
    if (A.wnd) {
        DrawMenuBar(A.wnd);
        RedrawWindow(A.wnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
    }
    if (A.scene.ng) update_graph_list();
}

/* цвет COLORREF → 0xRRGGBB */
uint32_t rgb_of(COLORREF c) { return ((uint32_t)GetRValue(c) << 16) | ((uint32_t)GetGValue(c) << 8) | GetBValue(c); }
