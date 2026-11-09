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

enum {
    IDC_EDIT = 101, IDC_PLOT, IDC_RESET, IDC_SVG_ALL, IDC_SVG_ONE, IDC_GRAPHS, IDC_COLOR, IDC_WIDTH,
    IDC_SHOWPTS, IDC_POINTS, IDC_MSG, IDC_STATUS, IDC_CANVAS,
    IDM_PLOT = 200, IDM_SAVE_ALL, IDM_SAVE_ONE, IDM_RESET, IDM_EQUAL, IDM_LOG, IDM_EXIT, IDM_HELP, IDM_ABOUT,
    IDM_COLOR, IDM_DEFSTYLE, IDM_ZOOMIN, IDM_ZOOMOUT, IDM_COPYPT
};
#define TIMER_LISTS 1

typedef struct App {
    HINSTANCE hi;
    HWND wnd, edit, canvas, status, graphs, points, msg;
    HWND b_plot, b_reset, b_svg, b_svg1, b_color, cb_width, chk_pts;
    HWND l_input, l_graphs, l_width, l_points, l_msg;
    HFONT f_ui, f_mono, f_cv, f_cv_bold;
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

    wchar_t ini[MAX_PATH];
    WNDPROC edit_proc;
} App;

/** Единственный экземпляр состояния интерфейса (определён в app_main.c). */
extern App A;

/* параметры пакетного режима (см. parse_cli) */
typedef struct CliOptions {
    const wchar_t *input, *svg, *svg_one_path, *snapshot;
    int svg_one, has_view, w, h, select, hover, no_ini;
    double view[4], hx, hy;
} CliOptions;

/** Параметры командной строки (определены в app_main.c). */
extern CliOptions C;

/* ---- actions.c ---- */
GraphStyle default_style(int k);
void do_plot(int from_user);
void save_svg(int only);
void choose_color(void);
void set_width_from_combo(void);
void reset_style(void);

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
LRESULT CALLBACK canvas_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);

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

/* ---- ui_util.c ---- */
int S(double v);
char *w2u(const wchar_t *w);
void u2w(const char *s, wchar_t *w, int cap);
int u8_to_u16_len(const char *s, int nbytes);
UINT get_dpi(HWND h);
void set_status(int part, const wchar_t *fmt, ...);
const wchar_t *axis_name(int axis);
const wchar_t *kind_name(int k);

/* ---- window.c ---- */
LRESULT CALLBACK edit_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
HWND mk(const wchar_t *cls, const wchar_t *text, DWORD style, DWORD ex, int id);
LRESULT CALLBACK main_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);

#endif /* UI_H */
