#ifndef UI_H
#define UI_H

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <richedit.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "expr/document.h"
#include "platform/log.h"
#include "platform/par.h"
#include "scene/scene.h"
#include "output/render.h"
#include "output/png.h"
#include "output/svg.h"

#define APP_TITLE L"Графики функций — проект М3О-211БВ-25"
#define MAX_STYLES 256
#define MAX_RECENT 6
#define VIEW_HISTORY 64

enum {
    IDC_EDIT = 101, IDC_PLOT, IDC_RESET, IDC_SVG_ALL, IDC_SVG_ONE, IDC_GRAPHS, IDC_COLOR, IDC_WIDTH_DEC, IDC_WIDTH_INC,
    IDC_SHOWPTS, IDC_POINTS, IDC_MSG, IDC_STATUS, IDC_CANVAS, IDC_GUTTER,
    IDM_PLOT = 200, IDM_SAVE_ALL, IDM_SAVE_ONE, IDM_RESET, IDM_EQUAL, IDM_LOG, IDM_EXIT, IDM_HELP, IDM_ABOUT,
    IDM_COLOR, IDM_DEFSTYLE, IDM_ZOOMIN, IDM_ZOOMOUT, IDM_COPYPT, IDM_OPEN, IDM_SAVE_TXT, IDM_EXPORT_PNG, IDM_COPY_IMG,
    IDM_THEME_SYSTEM, IDM_THEME_LIGHT, IDM_THEME_DARK, IDM_PI_TICKS, IDM_EXTREMA, IDM_LABELS, IDM_AUTOPLOT,
    IDM_VIEW_BACK, IDM_VIEW_FWD, IDM_TRACE, IDM_COLOR_OTHER,
    IDM_PALETTE0 = 300,                   /* +k — цвет k палитры */
    IDM_RECENT0 = 340                     /* +k — недавний файл k */
};
#define TIMER_LISTS 1
#define TIMER_AUTOPLOT 2
#define TIMER_HILITE 3

enum { THEME_SYSTEM = 0, THEME_LIGHT = 1, THEME_DARK = 2 };

/* цвета интерфейса (COLORREF) и холста (RenderTheme) текущей темы */
typedef struct UiTheme {
    COLORREF window, surface, surface2, surface_hover, border, text, text2, text3;
    COLORREF accent, accent_hover, accent_text, error, warn;
    COLORREF syn_num, syn_fn, syn_var, syn_comment, syn_op; /* подсветка синтаксиса */
    RenderTheme canvas;
    HBRUSH br_window, br_surface;
    int dark;
} UiTheme;

/** Текущая тема (theme.c). */
extern UiTheme T;

typedef struct App {
    HINSTANCE hi;
    HWND wnd, edit, gutter, canvas, status, graphs, points, msg;
    HWND b_plot, b_reset, b_svg, b_svg1, b_color, b_wdec, b_winc, chk_pts;
    HFONT f_ui, f_ui_bold, f_small, f_mono, f_cv, f_cv_bold, f_tip;
    HIMAGELIST il;
    HACCEL accel;
    UINT dpi;
    double s;

    Scene scene;
    ViewState vs;
    int vs_valid;
    int dirty;
    GraphStyle styles[MAX_STYLES];
    int nstyles;
    int selected;
    int show_pts;
    int updating;
    char lastwarn[MAX_STYLES][320];

    HDC mdc;
    HBITMAP dib, old_bmp;
    uint32_t *bits;
    int bw, bh;
    Canvas cv;
    RenderOpts ro;
    int render_failed;

    int panning, rdrag, rmoved, tracking;
    POINT last, rstart;

    /* оформление и раскладка */
    int theme_mode;          /* THEME_* */
    int panel_w;             /* ширина левой панели в логических пикселях (перетаскивается) */
    int splitting;           /* перетаскивается разделитель */
    RECT hdr_rc[4];          /* заголовки разделов панели (рисует main_proc) */
    const wchar_t *hdr_txt[4];
    RECT width_rc;           /* надпись «2 px» между кнопками толщины */
    HWND hot;                /* кнопка под курсором */
    wchar_t status_txt[4][256];

    /* редактор */
    int autoplot;            /* строить по мере ввода */
    int recoloring;          /* идёт перекраска — не реагировать на EN_CHANGE */
    int text_dirty;          /* текст изменён после последнего построения */

    /* холст */
    int curve_labels, pi_ticks, extrema;
    int trace;               /* режим трассировки выбранной кривой */
    double trace_t;          /* параметр точки трассировки (x для y(x), y для x(y)) */
    ViewState hist[VIEW_HISTORY]; /* стек «назад» (Alt+←) */
    ViewState fwd[VIEW_HISTORY];  /* стек «вперёд» (Alt+→) */
    int hist_n, fwd_n;

    wchar_t recent[MAX_RECENT][MAX_PATH];
    wchar_t cur_file[MAX_PATH];
    wchar_t *loaded_text;    /* текст из grapher.ini (читается до создания окна) */

    wchar_t ini[MAX_PATH];
    wchar_t datadir[MAX_PATH]; /* каталог настроек и журнала (с завершающим \) */
} App;

/** Единственный экземпляр состояния интерфейса (определён в app_main.c). */
extern App A;

/* параметры пакетного режима (см. parse_cli) */
typedef struct CliOptions {
    const wchar_t *input, *svg, *svg_one_path, *snapshot;
    int svg_one, has_view, w, h, select, hover, no_ini, theme, pi;
    double view[4], hx, hy;
} CliOptions;

/** Параметры командной строки (определены в app_main.c). */
extern CliOptions C;

/* ---- actions.c ---- */
GraphStyle default_style(int k);
void do_plot(int from_user);
void save_svg(int only);
void choose_color(void);
void set_color(uint32_t c);
void step_width(int dir);
void reset_style(void);
void open_text_file(const wchar_t *path);
void cmd_open(void);
void cmd_save_text(void);
void cmd_export_png(void);
void cmd_copy_image(void);
void add_recent(const wchar_t *path);
void rebuild_recent_menu(void);

/* ---- batch.c ---- */
void parse_cli(void);
void load_input_file(const wchar_t *path);
int run_cli_actions(void);

/* ---- canvas.c ---- */
void compute_now(void);
void request_compute(void);
void request_redraw(void);
void hover_update(int mx, int my);
void canvas_size(int *w, int *h);
void zoom_at(double px, double py, double fx, double fy);
void reset_view(void);
void view_push(void);
void view_back(void);
void view_forward(void);
void trace_toggle(void);
LRESULT CALLBACK canvas_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);

/* ---- editor.c ---- */
HWND editor_create(void);
void editor_apply_theme(void);
void editor_set_font(void);
void editor_highlight(void);
char *editor_text_utf8(void);
void editor_set_text(const wchar_t *w);
void editor_select_error(void);
LRESULT CALLBACK gutter_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);

/* ---- help.c ---- */
void show_help(void);

/* ---- panels.c ---- */
void update_graph_list(void);
void refresh_graph_row(int i);
void sync_width_combo(void);
void update_points_list(void);
void update_messages(void);
void update_status_calc(void);
void log_calc_warnings(void);
void copy_selected_points(void);

/* ---- settings.c ---- */
void ini_init(void);
void load_settings(void);
void save_settings(void);

/* ---- theme.c ---- */
int system_prefers_dark(void);
void theme_apply(void);
uint32_t rgb_of(COLORREF c);

/* ---- ui_util.c ---- */
int S(double v);
char *w2u(const wchar_t *w);
void u2w(const char *s, wchar_t *w, int cap);
int u8_to_u16_len(const char *s, int nbytes);
UINT get_dpi(HWND h);
void set_status(int part, const wchar_t *fmt, ...);
const wchar_t *axis_name(int axis);
const wchar_t *kind_name(int k);

/* ---- widgets.c ---- */
void paint_round_rect(HDC dc, const RECT *r, int radius, COLORREF fill, COLORREF border, COLORREF bg);
uint32_t palette_swatch(int k);
void draw_button(const DRAWITEMSTRUCT *di);
void hover_track(HWND h);
void show_palette_menu(HWND anchor);
void measure_menu_item(MEASUREITEMSTRUCT *mi);
void draw_menu_item(const DRAWITEMSTRUCT *di);
LRESULT CALLBACK status_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
int menubar_custom_draw(HWND h, UINT msg, WPARAM wp, LPARAM lp, LRESULT *res);

/* ---- window.c ---- */
HWND mk(const wchar_t *cls, const wchar_t *text, DWORD style, DWORD ex, int id);
LRESULT CALLBACK main_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
void layout(void);
void set_points_header(int n);

#endif /* UI_H */
