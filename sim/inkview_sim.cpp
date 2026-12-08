#include "inkview.h"
#include "sqlite3.h"

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <dlfcn.h>
#include <png.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

// ============================================================================
// Runtime SQLite3 Loader (uses system libsqlite3.so.0 without needing -devel)
// ============================================================================
namespace
{
struct SqliteApi
{
    void *handle = NULL;
    int (*open)(const char *, sqlite3 **) = NULL;
    int (*close)(sqlite3 *) = NULL;
    const char *(*errmsg)(sqlite3 *) = NULL;
    int (*exec)(sqlite3 *, const char *, int (*)(void *, int, char **, char **), void *, char **) = NULL;
    void (*free_fn)(void *) = NULL;
    int (*prepare_v2)(sqlite3 *, const char *, int, sqlite3_stmt **, const char **) = NULL;
    int (*step)(sqlite3_stmt *) = NULL;
    int (*finalize)(sqlite3_stmt *) = NULL;
    int (*column_int)(sqlite3_stmt *, int) = NULL;
    sqlite3_int64 (*column_int64)(sqlite3_stmt *, int) = NULL;
    const unsigned char *(*column_text)(sqlite3_stmt *, int) = NULL;
    int (*bind_text)(sqlite3_stmt *, int, const char *, int, sqlite3_destructor_type) = NULL;
    int (*bind_int)(sqlite3_stmt *, int, int) = NULL;
    int (*bind_int64)(sqlite3_stmt *, int, sqlite3_int64) = NULL;
    sqlite3_int64 (*last_insert_rowid)(sqlite3 *) = NULL;

    bool init()
    {
        if (handle) return true;
        const char *libs[] = {"libsqlite3.so.0", "libsqlite3.so", "/usr/lib64/libsqlite3.so.0", "/usr/lib/x86_64-linux-gnu/libsqlite3.so.0"};
        for (size_t i = 0; i < sizeof(libs) / sizeof(libs[0]); i++)
        {
            handle = dlopen(libs[i], RTLD_LAZY);
            if (handle) break;
        }
        if (!handle)
        {
            fprintf(stderr, "[sim] Could not load libsqlite3: %s\n", dlerror());
            return false;
        }

        open = (int (*)(const char *, sqlite3 **))dlsym(handle, "sqlite3_open");
        close = (int (*)(sqlite3 *))dlsym(handle, "sqlite3_close");
        errmsg = (const char *(*)(sqlite3 *))dlsym(handle, "sqlite3_errmsg");
        exec = (int (*)(sqlite3 *, const char *, int (*)(void *, int, char **, char **), void *, char **))dlsym(handle, "sqlite3_exec");
        free_fn = (void (*)(void *))dlsym(handle, "sqlite3_free");
        prepare_v2 = (int (*)(sqlite3 *, const char *, int, sqlite3_stmt **, const char **))dlsym(handle, "sqlite3_prepare_v2");
        step = (int (*)(sqlite3_stmt *))dlsym(handle, "sqlite3_step");
        finalize = (int (*)(sqlite3_stmt *))dlsym(handle, "sqlite3_finalize");
        column_int = (int (*)(sqlite3_stmt *, int))dlsym(handle, "sqlite3_column_int");
        column_int64 = (sqlite3_int64 (*)(sqlite3_stmt *, int))dlsym(handle, "sqlite3_column_int64");
        column_text = (const unsigned char *(*)(sqlite3_stmt *, int))dlsym(handle, "sqlite3_column_text");
        bind_text = (int (*)(sqlite3_stmt *, int, const char *, int, sqlite3_destructor_type))dlsym(handle, "sqlite3_bind_text");
        bind_int = (int (*)(sqlite3_stmt *, int, int))dlsym(handle, "sqlite3_bind_int");
        bind_int64 = (int (*)(sqlite3_stmt *, int, sqlite3_int64))dlsym(handle, "sqlite3_bind_int64");
        last_insert_rowid = (sqlite3_int64 (*)(sqlite3 *))dlsym(handle, "sqlite3_last_insert_rowid");

        return open && close && exec && prepare_v2 && step && finalize;
    }
};

SqliteApi g_sql;
} // namespace

extern "C" {
int sqlite3_open(const char *filename, sqlite3 **ppDb) { return g_sql.init() ? g_sql.open(filename, ppDb) : 1; }
int sqlite3_close(sqlite3 *db) { return g_sql.close ? g_sql.close(db) : 0; }
const char *sqlite3_errmsg(sqlite3 *db) { return g_sql.errmsg ? g_sql.errmsg(db) : "sqlite3 unavailable"; }
int sqlite3_exec(sqlite3 *db, const char *sql, int (*cb)(void *, int, char **, char **), void *arg, char **errmsg) {
    return g_sql.exec ? g_sql.exec(db, sql, cb, arg, errmsg) : 1;
}
void sqlite3_free(void *p) { if (g_sql.free_fn) g_sql.free_fn(p); }
int sqlite3_prepare_v2(sqlite3 *db, const char *zSql, int nByte, sqlite3_stmt **ppStmt, const char **pzTail) {
    return g_sql.prepare_v2 ? g_sql.prepare_v2(db, zSql, nByte, ppStmt, pzTail) : 1;
}
int sqlite3_step(sqlite3_stmt *stmt) { return g_sql.step ? g_sql.step(stmt) : SQLITE_DONE; }
int sqlite3_finalize(sqlite3_stmt *stmt) { return g_sql.finalize ? g_sql.finalize(stmt) : 0; }
int sqlite3_column_int(sqlite3_stmt *stmt, int iCol) { return g_sql.column_int ? g_sql.column_int(stmt, iCol) : 0; }
sqlite3_int64 sqlite3_column_int64(sqlite3_stmt *stmt, int iCol) { return g_sql.column_int64 ? g_sql.column_int64(stmt, iCol) : 0; }
const unsigned char *sqlite3_column_text(sqlite3_stmt *stmt, int iCol) { return g_sql.column_text ? g_sql.column_text(stmt, iCol) : NULL; }
int sqlite3_bind_text(sqlite3_stmt *stmt, int idx, const char *val, int n, sqlite3_destructor_type d) {
    return g_sql.bind_text ? g_sql.bind_text(stmt, idx, val, n, d) : 1;
}
int sqlite3_bind_int(sqlite3_stmt *stmt, int idx, int val) { return g_sql.bind_int ? g_sql.bind_int(stmt, idx, val) : 1; }
int sqlite3_bind_int64(sqlite3_stmt *stmt, int idx, sqlite3_int64 val) { return g_sql.bind_int64 ? g_sql.bind_int64(stmt, idx, val) : 1; }
sqlite3_int64 sqlite3_last_insert_rowid(sqlite3 *db) { return g_sql.last_insert_rowid ? g_sql.last_insert_rowid(db) : 0; }
} // extern "C"

// ============================================================================
// InkView Simulator State & Rendering
// ============================================================================
struct ifont_s
{
    TTF_Font *ttf;
    int size;
    int aa;
};

namespace
{
int g_screen_w = 1072;
int g_screen_h = 1448;
SDL_Window *g_window = NULL;
SDL_Renderer *g_renderer = NULL;
SDL_Texture *g_texture = NULL;

std::vector<unsigned char> g_fb;       // 24-bit RGB screen framebuffer
std::vector<unsigned char> g_present;  // snapshot shown on screen (updated by FullUpdate/PartialUpdate/DynamicUpdateA2)
icanvas g_screen_canvas;
icanvas *g_active_canvas = &g_screen_canvas;

ifont *g_cur_font = NULL;
int g_cur_color = BLACK;
bool g_running = true;
bool g_needs_present = true;

struct TimerEntry
{
    iv_timerproc proc;
    Uint64 due_ms;
};
std::map<std::string, TimerEntry> g_timers;

// Toast message overlay
struct ToastState
{
    bool active = false;
    std::string title;
    std::string text;
    Uint64 expire_ms = 0;
};
ToastState g_toast;

// Built-in simulator fonts for dialogs / keyboard / toasts
ifont *g_ui_font_bold = NULL;
ifont *g_ui_font_reg = NULL;
ifont *g_ui_font_small = NULL;

static inline void put_px(icanvas *c, int x, int y, int color)
{
    if (!c || !c->addr) return;
    if (x < c->clipx1 || x > c->clipx2 || y < c->clipy1 || y > c->clipy2) return;
    unsigned char *p = c->addr + (size_t)y * (size_t)c->scanline + (size_t)x * 3;
    p[0] = (unsigned char)((color >> 16) & 0xFF);
    p[1] = (unsigned char)((color >> 8) & 0xFF);
    p[2] = (unsigned char)(color & 0xFF);
}

static inline void blend_px(icanvas *c, int x, int y, unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
    if (!c || !c->addr || a == 0) return;
    if (x < c->clipx1 || x > c->clipx2 || y < c->clipy1 || y > c->clipy2) return;
    unsigned char *p = c->addr + (size_t)y * (size_t)c->scanline + (size_t)x * 3;
    if (a == 255)
    {
        p[0] = r; p[1] = g; p[2] = b;
    }
    else
    {
        unsigned int inv = 255 - a;
        p[0] = (unsigned char)((r * a + p[0] * inv) / 255);
        p[1] = (unsigned char)((g * a + p[1] * inv) / 255);
        p[2] = (unsigned char)((b * a + p[2] * inv) / 255);
    }
}

SDL_Rect compute_viewport()
{
    int win_w = 536, win_h = 724;
    if (g_renderer)
        SDL_GetRendererOutputSize(g_renderer, &win_w, &win_h);
    double scale_x = (double)win_w / (double)g_screen_w;
    double scale_y = (double)win_h / (double)g_screen_h;
    double scale = std::min(scale_x, scale_y);
    int dw = (int)std::lround(g_screen_w * scale);
    int dh = (int)std::lround(g_screen_h * scale);
    SDL_Rect rc = {(win_w - dw) / 2, (win_h - dh) / 2, dw, dh};
    return rc;
}

bool map_window_to_screen(int wx, int wy, int &sx, int &sy)
{
    SDL_Rect vp = compute_viewport();
    if (vp.w <= 0 || vp.h <= 0) return false;
    // Handle HiDPI scaling between window coords and renderer output size
    int ww = 0, wh = 0, rw = 0, rh = 0;
    SDL_GetWindowSize(g_window, &ww, &wh);
    SDL_GetRendererOutputSize(g_renderer, &rw, &rh);
    double dpr_x = (ww > 0) ? (double)rw / (double)ww : 1.0;
    double dpr_y = (wh > 0) ? (double)rh / (double)wh : 1.0;
    double rx = wx * dpr_x;
    double ry = wy * dpr_y;

    sx = (int)std::floor(((rx - vp.x) / (double)vp.w) * g_screen_w);
    sy = (int)std::floor(((ry - vp.y) / (double)vp.h) * g_screen_h);
    if (sx < 0) sx = 0;
    if (sx >= g_screen_w) sx = g_screen_w - 1;
    if (sy < 0) sy = 0;
    if (sy >= g_screen_h) sy = g_screen_h - 1;
    return true;
}

void copy_fb_rect_to_present(int x, int y, int w, int h)
{
    int x1 = std::max(0, x);
    int y1 = std::max(0, y);
    int x2 = std::min(g_screen_w, x + w);
    int y2 = std::min(g_screen_h, y + h);
    if (x2 <= x1 || y2 <= y1) return;
    size_t row_bytes = (size_t)(x2 - x1) * 3;
    for (int yy = y1; yy < y2; yy++)
    {
        size_t off = (size_t)yy * (size_t)g_screen_w * 3 + (size_t)x1 * 3;
        memcpy(&g_present[off], &g_fb[off], row_bytes);
    }
    g_needs_present = true;
}

void render_buffer_to_window(const std::vector<unsigned char> &buf)
{
    if (!g_renderer || !g_texture) return;
    SDL_UpdateTexture(g_texture, NULL, buf.data(), g_screen_w * 3);
    SDL_SetRenderDrawColor(g_renderer, 34, 34, 34, 255);
    SDL_RenderClear(g_renderer);
    SDL_Rect vp = compute_viewport();
    SDL_RenderCopy(g_renderer, g_texture, NULL, &vp);
    SDL_RenderPresent(g_renderer);
}

void draw_modal_backdrop(std::vector<unsigned char> &overlay)
{
    overlay = g_present;
    for (size_t i = 0; i < overlay.size(); i++)
        overlay[i] = (unsigned char)((int)overlay[i] * 55 / 100);
}

void present_frame()
{
    if (!g_renderer || !g_texture) return;

    if (g_toast.active && SDL_GetTicks64() >= g_toast.expire_ms)
    {
        g_toast.active = false;
        g_needs_present = true;
    }

    if (!g_toast.active)
    {
        render_buffer_to_window(g_present);
        g_needs_present = false;
        return;
    }

    // Compose toast onto a temporary copy
    std::vector<unsigned char> tmp = g_present;
    icanvas c = g_screen_canvas;
    c.addr = tmp.data();
    icanvas *prev_c = g_active_canvas;
    ifont *prev_f = g_cur_font;
    int prev_col = g_cur_color;
    g_active_canvas = &c;

    int box_w = std::min(g_screen_w - 80, 760);
    int box_h = 140;
    int bx = (g_screen_w - box_w) / 2;
    int by = g_screen_h - box_h - 140;

    FillArea(bx - 2, by - 2, box_w + 4, box_h + 4, 0x00222222);
    FillArea(bx, by, box_w, box_h, WHITE);
    if (g_ui_font_bold)
    {
        SetFont(g_ui_font_bold, BLACK);
        DrawTextRect(bx + 24, by + 18, box_w - 48, 32, g_toast.title.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
    }
    if (g_ui_font_small)
    {
        SetFont(g_ui_font_small, 0x00444444);
        DrawTextRect(bx + 24, by + 58, box_w - 48, 64, g_toast.text.c_str(), ALIGN_LEFT | VALIGN_TOP);
    }

    g_active_canvas = prev_c;
    g_cur_font = prev_f;
    g_cur_color = prev_col;

    render_buffer_to_window(tmp);
    g_needs_present = false;
}

std::string find_font_file(const char *name)
{
    bool bold = (name && strstr(name, "Bold") != NULL);
    bool italic = (name && strstr(name, "Italic") != NULL);

    std::vector<std::string> candidates;
    if (bold && italic)
    {
        candidates.push_back("/usr/share/fonts/liberation-sans-fonts/LiberationSans-BoldItalic.ttf");
        candidates.push_back("/usr/share/fonts/truetype/liberation/LiberationSans-BoldItalic.ttf");
    }
    else if (bold)
    {
        candidates.push_back("/usr/share/fonts/liberation-sans-fonts/LiberationSans-Bold.ttf");
        candidates.push_back("/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf");
        candidates.push_back("/usr/share/fonts/TTF/LiberationSans-Bold.ttf");
    }
    else if (italic)
    {
        candidates.push_back("/usr/share/fonts/liberation-sans-fonts/LiberationSans-Italic.ttf");
        candidates.push_back("/usr/share/fonts/truetype/liberation/LiberationSans-Italic.ttf");
    }
    candidates.push_back("/usr/share/fonts/liberation-sans-fonts/LiberationSans-Regular.ttf");
    candidates.push_back("/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf");
    candidates.push_back("/usr/share/fonts/TTF/LiberationSans-Regular.ttf");
    candidates.push_back("/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf");
    candidates.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf");

    for (size_t i = 0; i < candidates.size(); i++)
    {
        if (access(candidates[i].c_str(), R_OK) == 0)
            return candidates[i];
    }
    return "";
}

void pop_utf8_char(std::string &s)
{
    while (!s.empty())
    {
        unsigned char c = (unsigned char)s.back();
        s.pop_back();
        if ((c & 0xC0) != 0x80) break;
    }
}

void blit_ttf_surface(icanvas *c, SDL_Surface *surf, int dx, int dy, int clip_x1, int clip_y1, int clip_x2, int clip_y2)
{
    if (!surf || !c) return;
    SDL_Surface *rgba = SDL_ConvertSurfaceFormat(surf, SDL_PIXELFORMAT_RGBA32, 0);
    if (!rgba) return;

    const unsigned char *pixels = (const unsigned char *)rgba->pixels;
    for (int row = 0; row < rgba->h; row++)
    {
        int yy = dy + row;
        if (yy < clip_y1 || yy > clip_y2) continue;
        const unsigned char *src = pixels + row * rgba->pitch;
        for (int col = 0; col < rgba->w; col++)
        {
            int xx = dx + col;
            if (xx < clip_x1 || xx > clip_x2) continue;
            unsigned char r = src[col * 4 + 0];
            unsigned char g = src[col * 4 + 1];
            unsigned char b = src[col * 4 + 2];
            unsigned char a = src[col * 4 + 3];
            if (a > 0)
                blend_px(c, xx, yy, r, g, b, a);
        }
    }
    SDL_FreeSurface(rgba);
}

void mkdir_p(const std::string &path)
{
    if (path.empty()) return;
    std::string cur;
    for (size_t i = 0; i < path.size(); i++)
    {
        cur.push_back(path[i]);
        if (path[i] == '/' && cur.size() > 1)
            mkdir(cur.c_str(), 0777);
    }
    mkdir(cur.c_str(), 0777);
}
} // namespace

// ============================================================================
// InkView Public C API Implementation
// ============================================================================
extern "C" {

int ScreenWidth(void) { return g_screen_w; }
int ScreenHeight(void) { return g_screen_h; }
void SetPanelType(int) {}

void ClearScreen(void)
{
    FillArea(0, 0, g_screen_w, g_screen_h, WHITE);
}

void FullUpdate(void)
{
    copy_fb_rect_to_present(0, 0, g_screen_w, g_screen_h);
    present_frame();
}

void PartialUpdate(int x, int y, int w, int h)
{
    copy_fb_rect_to_present(x, y, w, h);
    present_frame();
}

void DynamicUpdateA2(int x, int y, int w, int h)
{
    copy_fb_rect_to_present(x, y, w, h);
    present_frame();
}

void CloseApp(void)
{
    g_running = false;
}

ifont *OpenFont(const char *name, int size, int aa)
{
    std::string path = find_font_file(name);
    if (path.empty()) return NULL;
    TTF_Font *ttf = TTF_OpenFont(path.c_str(), size > 4 ? size : 16);
    if (!ttf) return NULL;
    ifont *f = (ifont *)calloc(1, sizeof(ifont));
    f->ttf = ttf;
    f->size = size;
    f->aa = aa;
    return f;
}

void CloseFont(ifont *f)
{
    if (!f) return;
    if (f->ttf) TTF_CloseFont(f->ttf);
    free(f);
}

void SetFont(ifont *f, int color)
{
    g_cur_font = f;
    g_cur_color = color;
}

void FillArea(int x, int y, int w, int h, int color)
{
    icanvas *c = g_active_canvas;
    if (!c || !c->addr || w <= 0 || h <= 0) return;
    int x1 = std::max(c->clipx1, x);
    int y1 = std::max(c->clipy1, y);
    int x2 = std::min(c->clipx2 + 1, x + w);
    int y2 = std::min(c->clipy2 + 1, y + h);
    if (x2 <= x1 || y2 <= y1) return;

    unsigned char r = (unsigned char)((color >> 16) & 0xFF);
    unsigned char g = (unsigned char)((color >> 8) & 0xFF);
    unsigned char b = (unsigned char)(color & 0xFF);

    for (int yy = y1; yy < y2; yy++)
    {
        unsigned char *p = c->addr + (size_t)yy * (size_t)c->scanline + (size_t)x1 * 3;
        for (int xx = x1; xx < x2; xx++)
        {
            p[0] = r; p[1] = g; p[2] = b;
            p += 3;
        }
    }
}

void DrawRect(int x, int y, int w, int h, int color)
{
    if (w <= 0 || h <= 0) return;
    FillArea(x, y, w, 1, color);
    FillArea(x, y + h - 1, w, 1, color);
    FillArea(x, y, 1, h, color);
    FillArea(x + w - 1, y, 1, h, color);
}

void DrawLine(int x1, int y1, int x2, int y2, int color)
{
    icanvas *c = g_active_canvas;
    int dx = abs(x2 - x1), sx = x1 < x2 ? 1 : -1;
    int dy = -abs(y2 - y1), sy = y1 < y2 ? 1 : -1;
    int err = dx + dy;
    while (true)
    {
        put_px(c, x1, y1, color);
        if (x1 == x2 && y1 == y2) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x1 += sx; }
        if (e2 <= dx) { err += dx; y1 += sy; }
    }
}

void DrawLineEx(int x1, int y1, int x2, int y2, int color, int)
{
    DrawLine(x1, y1, x2, y2, color);
}

void DrawCircle(int x0, int y0, int r, int color)
{
    icanvas *c = g_active_canvas;
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++)
            if (dx * dx + dy * dy <= r * r)
                put_px(c, x0 + dx, y0 + dy, color);
}

char *DrawTextRect(int x, int y, int w, int h, const char *s, int flags)
{
    if (!g_cur_font || !g_cur_font->ttf || !s || !s[0] || w <= 0 || h <= 0)
        return NULL;

    TTF_Font *ttf = g_cur_font->ttf;
    SDL_Color fg = {
        (Uint8)((g_cur_color >> 16) & 0xFF),
        (Uint8)((g_cur_color >> 8) & 0xFF),
        (Uint8)(g_cur_color & 0xFF),
        255
    };

    // Split on explicit newlines for multi-line dialogs/messages
    std::vector<std::string> lines;
    const char *p = s;
    while (*p)
    {
        const char *nl = strchr(p, '\n');
        if (nl)
        {
            lines.push_back(std::string(p, (size_t)(nl - p)));
            p = nl + 1;
        }
        else
        {
            lines.push_back(std::string(p));
            break;
        }
    }
    if (lines.empty()) return NULL;

    int line_skip = TTF_FontLineSkip(ttf);
    int total_h = (int)lines.size() * line_skip;
    int start_y = y;
    if (flags & VALIGN_MIDDLE)
        start_y = y + (h - total_h) / 2;
    else if (flags & VALIGN_BOTTOM)
        start_y = y + h - total_h;

    int cx1 = std::max(g_active_canvas->clipx1, x);
    int cy1 = std::max(g_active_canvas->clipy1, y);
    int cx2 = std::min(g_active_canvas->clipx2, x + w - 1);
    int cy2 = std::min(g_active_canvas->clipy2, y + h - 1);

    for (size_t i = 0; i < lines.size(); i++)
    {
        std::string line = lines[i];
        if (line.empty()) continue;

        int tw = 0, th = 0;
        TTF_SizeUTF8(ttf, line.c_str(), &tw, &th);
        if ((flags & DOTS) && tw > w)
        {
            while (!line.empty())
            {
                pop_utf8_char(line);
                std::string cand = line + "...";
                TTF_SizeUTF8(ttf, cand.c_str(), &tw, &th);
                if (tw <= w)
                {
                    line = cand;
                    break;
                }
            }
        }

        SDL_Surface *surf = TTF_RenderUTF8_Blended(ttf, line.c_str(), fg);
        if (!surf) continue;

        int dx = x;
        if (flags & ALIGN_CENTER)
            dx = x + (w - surf->w) / 2;
        else if (flags & ALIGN_RIGHT)
            dx = x + w - surf->w;

        int dy = start_y + (int)i * line_skip;
        blit_ttf_surface(g_active_canvas, surf, dx, dy, cx1, cy1, cx2, cy2);
        SDL_FreeSurface(surf);
    }

    return NULL;
}

ibitmap *NewBitmap24(int w, int h)
{
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    size_t bytes = sizeof(ibitmap) + (size_t)w * (size_t)h * 3;
    ibitmap *b = (ibitmap *)calloc(1, bytes);
    if (!b) return NULL;
    b->width = w;
    b->height = h;
    b->depth = 24;
    b->scanline = w * 3;
    return b;
}

ibitmap *NewBitmap(int w, int h) { return NewBitmap24(w, h); }

void DrawBitmapArea(int x, int y, const ibitmap *b, int bx, int by, int bw, int bh)
{
    if (!b || !g_active_canvas) return;
    for (int row = 0; row < bh; row++)
    {
        int sy = by + row;
        if (sy < 0 || sy >= b->height) continue;
        for (int col = 0; col < bw; col++)
        {
            int sx = bx + col;
            if (sx < 0 || sx >= b->width) continue;
            const unsigned char *p = b->data + (size_t)sy * (size_t)b->scanline + (size_t)sx * 3;
            int col24 = ((int)p[0] << 16) | ((int)p[1] << 8) | (int)p[2];
            put_px(g_active_canvas, x + col, y + row, col24);
        }
    }
}

void DrawBitmap(int x, int y, const ibitmap *b)
{
    if (!b) return;
    DrawBitmapArea(x, y, b, 0, 0, b->width, b->height);
}

icanvas *GetCanvas(void) { return g_active_canvas; }
void SetCanvas(icanvas *c) { g_active_canvas = c ? c : &g_screen_canvas; }

int SavePNG(const char *path, const ibitmap *b)
{
    if (!path || !b) return -1;
    FILE *fp = fopen(path, "wb");
    if (!fp) return -1;

    png_structp png_ptr = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!png_ptr) { fclose(fp); return -1; }
    png_infop info_ptr = png_create_info_struct(png_ptr);
    if (!info_ptr) { png_destroy_write_struct(&png_ptr, NULL); fclose(fp); return -1; }

    if (setjmp(png_jmpbuf(png_ptr)))
    {
        png_destroy_write_struct(&png_ptr, &info_ptr);
        fclose(fp);
        return -1;
    }

    png_init_io(png_ptr, fp);
    png_set_IHDR(png_ptr, info_ptr, (png_uint_32)b->width, (png_uint_32)b->height,
                 8, PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE,
                 PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png_ptr, info_ptr);

    std::vector<png_bytep> rows((size_t)b->height);
    for (int y = 0; y < b->height; y++)
        rows[(size_t)y] = (png_bytep)(b->data + (size_t)y * (size_t)b->scanline);

    png_write_image(png_ptr, rows.data());
    png_write_end(png_ptr, NULL);
    png_destroy_write_struct(&png_ptr, &info_ptr);
    fclose(fp);
    return 0;
}

ibitmap *LoadPNG(const char *path, int)
{
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    unsigned char sig[8];
    if (fread(sig, 1, 8, fp) != 8 || png_sig_cmp(sig, 0, 8) != 0)
    {
        fclose(fp);
        return NULL;
    }
    fclose(fp);
    return NewBitmap24(1, 1);
}

int base64_encode(const unsigned char *in, int len, char *out)
{
    static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int o = 0;
    for (int i = 0; i < len; i += 3)
    {
        unsigned int v = ((unsigned int)in[i]) << 16;
        if (i + 1 < len) v |= ((unsigned int)in[i + 1]) << 8;
        if (i + 2 < len) v |= ((unsigned int)in[i + 2]);
        out[o++] = tbl[(v >> 18) & 0x3F];
        out[o++] = tbl[(v >> 12) & 0x3F];
        out[o++] = (i + 1 < len) ? tbl[(v >> 6) & 0x3F] : '=';
        out[o++] = (i + 2 < len) ? tbl[v & 0x3F] : '=';
    }
    out[o] = '\0';
    return o;
}

void Message(int, const char *title, const char *text, int timeout)
{
    g_toast.active = true;
    g_toast.title = title ? title : "";
    g_toast.text = text ? text : "";
    g_toast.expire_ms = SDL_GetTicks64() + (Uint64)(timeout > 0 ? timeout : 2500);
    g_needs_present = true;
    present_frame();
}

int DialogSynchro(int, const char *title, const char *text, const char *b1, const char *b2, const char *b3)
{
    std::vector<const char *> btns;
    if (b1) btns.push_back(b1);
    if (b2) btns.push_back(b2);
    if (b3) btns.push_back(b3);
    if (btns.empty()) return 0;

    int box_w = std::min(g_screen_w - 100, 740);
    int box_h = 280;
    int bx = (g_screen_w - box_w) / 2;
    int by = (g_screen_h - box_h) / 2;
    int btn_h = 68;
    int btn_y = by + box_h - btn_h - 24;
    int gap = 16;
    int btn_w = (box_w - 48 - gap * ((int)btns.size() - 1)) / (int)btns.size();

    auto draw_dialog = [&]() {
        std::vector<unsigned char> overlay;
        draw_modal_backdrop(overlay);

        icanvas c = g_screen_canvas;
        c.addr = overlay.data();
        icanvas *prev_c = g_active_canvas;
        ifont *prev_f = g_cur_font;
        int prev_col = g_cur_color;
        g_active_canvas = &c;

        FillArea(bx - 2, by - 2, box_w + 4, box_h + 4, 0x00222222);
        FillArea(bx, by, box_w, box_h, WHITE);

        SetFont(g_ui_font_bold, BLACK);
        DrawTextRect(bx + 28, by + 24, box_w - 56, 36, title ? title : "", ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

        SetFont(g_ui_font_reg, 0x00444444);
        DrawTextRect(bx + 28, by + 76, box_w - 56, 92, text ? text : "", ALIGN_LEFT | VALIGN_TOP);

        for (size_t i = 0; i < btns.size(); i++)
        {
            int x = bx + 24 + (int)i * (btn_w + gap);
            bool primary = (i == 0);
            FillArea(x, btn_y, btn_w, btn_h, primary ? BLACK : WHITE);
            DrawRect(x, btn_y, btn_w, btn_h, BLACK);
            SetFont(g_ui_font_bold, primary ? WHITE : BLACK);
            DrawTextRect(x, btn_y, btn_w, btn_h, btns[i], ALIGN_CENTER | VALIGN_MIDDLE);
        }

        g_active_canvas = prev_c;
        g_cur_font = prev_f;
        g_cur_color = prev_col;
        render_buffer_to_window(overlay);
    };

    draw_dialog();

    SDL_Event ev;
    while (g_running)
    {
        if (SDL_WaitEvent(&ev))
        {
            if (ev.type == SDL_QUIT)
            {
                g_running = false;
                return 0;
            }
            else if (ev.type == SDL_WINDOWEVENT)
            {
                draw_dialog();
            }
            else if (ev.type == SDL_KEYDOWN)
            {
                if (ev.key.keysym.sym == SDLK_RETURN || ev.key.keysym.sym == SDLK_KP_ENTER)
                    return 1;
                if (ev.key.keysym.sym == SDLK_ESCAPE)
                    return (int)btns.size() >= 2 ? 2 : 0;
            }
            else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT)
            {
                int sx = 0, sy = 0;
                map_window_to_screen(ev.button.x, ev.button.y, sx, sy);
                if (sy >= btn_y && sy < btn_y + btn_h)
                {
                    for (size_t i = 0; i < btns.size(); i++)
                    {
                        int x = bx + 24 + (int)i * (btn_w + gap);
                        if (sx >= x && sx < x + btn_w)
                        {
                            present_frame();
                            return (int)i + 1;
                        }
                    }
                }
            }
        }
    }
    return 0;
}

void OpenKeyboard(const char *title, char *buffer, int maxlen, int, iv_keyboardhandler cb)
{
    std::string text = buffer ? buffer : "";
    int box_w = std::min(g_screen_w - 80, 780);
    int box_h = 280;
    int bx = (g_screen_w - box_w) / 2;
    int by = (g_screen_h - box_h) / 2 - 80;
    int input_x = bx + 28, input_y = by + 84, input_w = box_w - 56, input_h = 64;
    int btn_h = 64, btn_y = by + box_h - btn_h - 24;
    int gap = 16;
    int btn_w = (box_w - 56 - gap) / 2;
    int cancel_x = bx + 28;
    int ok_x = cancel_x + btn_w + gap;

    auto draw_kbd = [&]() {
        std::vector<unsigned char> overlay;
        draw_modal_backdrop(overlay);

        icanvas c = g_screen_canvas;
        c.addr = overlay.data();
        icanvas *prev_c = g_active_canvas;
        ifont *prev_f = g_cur_font;
        int prev_col = g_cur_color;
        g_active_canvas = &c;

        FillArea(bx - 2, by - 2, box_w + 4, box_h + 4, 0x00222222);
        FillArea(bx, by, box_w, box_h, WHITE);

        SetFont(g_ui_font_bold, BLACK);
        DrawTextRect(bx + 28, by + 24, box_w - 56, 36, title ? title : "Enter text", ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

        FillArea(input_x, input_y, input_w, input_h, 0x00F6F6F6);
        DrawRect(input_x, input_y, input_w, input_h, BLACK);
        DrawRect(input_x + 1, input_y + 1, input_w - 2, input_h - 2, BLACK);
        std::string shown = text + "|";
        SetFont(g_ui_font_reg, BLACK);
        DrawTextRect(input_x + 16, input_y, input_w - 32, input_h, shown.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

        // Cancel button
        FillArea(cancel_x, btn_y, btn_w, btn_h, WHITE);
        DrawRect(cancel_x, btn_y, btn_w, btn_h, 0x00444444);
        SetFont(g_ui_font_reg, BLACK);
        DrawTextRect(cancel_x, btn_y, btn_w, btn_h, "Cancel (Esc)", ALIGN_CENTER | VALIGN_MIDDLE);

        // OK button
        FillArea(ok_x, btn_y, btn_w, btn_h, BLACK);
        SetFont(g_ui_font_bold, WHITE);
        DrawTextRect(ok_x, btn_y, btn_w, btn_h, "Confirm (Enter)", ALIGN_CENTER | VALIGN_MIDDLE);

        g_active_canvas = prev_c;
        g_cur_font = prev_f;
        g_cur_color = prev_col;
        render_buffer_to_window(overlay);
    };

    SDL_StartTextInput();
    draw_kbd();

    bool confirmed = false;
    bool done = false;
    SDL_Event ev;
    while (g_running && !done)
    {
        if (SDL_WaitEvent(&ev))
        {
            if (ev.type == SDL_QUIT)
            {
                g_running = false;
                break;
            }
            else if (ev.type == SDL_WINDOWEVENT)
            {
                draw_kbd();
            }
            else if (ev.type == SDL_TEXTINPUT)
            {
                if ((int)(text.size() + strlen(ev.text.text)) < maxlen)
                {
                    text += ev.text.text;
                    draw_kbd();
                }
            }
            else if (ev.type == SDL_KEYDOWN)
            {
                if (ev.key.keysym.sym == SDLK_BACKSPACE && !text.empty())
                {
                    pop_utf8_char(text);
                    draw_kbd();
                }
                else if (ev.key.keysym.sym == SDLK_RETURN || ev.key.keysym.sym == SDLK_KP_ENTER)
                {
                    confirmed = true;
                    done = true;
                }
                else if (ev.key.keysym.sym == SDLK_ESCAPE)
                {
                    confirmed = false;
                    done = true;
                }
            }
            else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT)
            {
                int sx = 0, sy = 0;
                map_window_to_screen(ev.button.x, ev.button.y, sx, sy);
                if (sy >= btn_y && sy < btn_y + btn_h)
                {
                    if (sx >= ok_x && sx < ok_x + btn_w)
                    {
                        confirmed = true;
                        done = true;
                    }
                    else if (sx >= cancel_x && sx < cancel_x + btn_w)
                    {
                        confirmed = false;
                        done = true;
                    }
                }
            }
        }
    }

    SDL_StopTextInput();
    present_frame();

    if (confirmed && buffer && maxlen > 0)
    {
        snprintf(buffer, (size_t)maxlen + 1, "%s", text.c_str());
        if (cb) cb(buffer);
    }
    else if (cb)
    {
        cb(NULL);
    }
}

void SetWeakTimer(const char *name, iv_timerproc proc, int ms)
{
    if (!name || !proc) return;
    TimerEntry e;
    e.proc = proc;
    e.due_ms = SDL_GetTicks64() + (Uint64)(ms > 0 ? ms : 1);
    g_timers[name] = e;
}

iv_mtinfo_section *PopTouchSection(int, unsigned int *count)
{
    if (count) *count = 0;
    return NULL;
}

int iv_mkdir(const char *path, int)
{
    if (!path) return -1;
    mkdir_p(path);
    return 0;
}

void iv_buildpath(const char *path)
{
    if (!path) return;
    std::string s(path);
    size_t slash = s.find_last_of('/');
    if (slash != std::string::npos)
        mkdir_p(s.substr(0, slash));
}

int iv_access(const char *path, int mode)
{
    return path ? access(path, mode) : -1;
}

int iv_unlink(const char *path)
{
    return path ? unlink(path) : -1;
}

void InkViewMain(iv_handler handler)
{
    if (const char *ew = getenv("SIM_WIDTH"))
    {
        int v = atoi(ew);
        if (v >= 320 && v <= 2400) g_screen_w = v;
    }
    if (const char *eh = getenv("SIM_HEIGHT"))
    {
        int v = atoi(eh);
        if (v >= 320 && v <= 3200) g_screen_h = v;
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0)
    {
        fprintf(stderr, "[sim] SDL_Init failed: %s\n", SDL_GetError());
        return;
    }
    if (TTF_Init() != 0)
    {
        fprintf(stderr, "[sim] TTF_Init failed: %s\n", TTF_GetError());
        SDL_Quit();
        return;
    }

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");

    int win_h = 840;
    int win_w = (int)std::lround((double)win_h * (double)g_screen_w / (double)g_screen_h);
    g_window = SDL_CreateWindow("MyNotes — PocketBook Simulator",
                                SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                win_w, win_h,
                                SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!g_window)
    {
        fprintf(stderr, "[sim] SDL_CreateWindow failed: %s\n", SDL_GetError());
        TTF_Quit();
        SDL_Quit();
        return;
    }

    g_renderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!g_renderer)
        g_renderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_SOFTWARE);

    g_texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, g_screen_w, g_screen_h);

    g_fb.assign((size_t)g_screen_w * (size_t)g_screen_h * 3, 255);
    g_present = g_fb;
    g_screen_canvas.width = g_screen_w;
    g_screen_canvas.height = g_screen_h;
    g_screen_canvas.scanline = g_screen_w * 3;
    g_screen_canvas.depth = 24;
    g_screen_canvas.clipx1 = 0;
    g_screen_canvas.clipy1 = 0;
    g_screen_canvas.clipx2 = g_screen_w - 1;
    g_screen_canvas.clipy2 = g_screen_h - 1;
    g_screen_canvas.addr = g_fb.data();
    g_active_canvas = &g_screen_canvas;

    g_ui_font_bold = OpenFont("LiberationSans-Bold", 24, 1);
    g_ui_font_reg = OpenFont("LiberationSans", 22, 1);
    g_ui_font_small = OpenFont("LiberationSans", 18, 1);

    handler(EVT_INIT, 0, 0);

    bool mouse_down = false;
    bool long_press_fired = false;
    Uint64 down_time_ms = 0;
    int down_x = 0, down_y = 0;

    while (g_running)
    {
        SDL_Event ev;
        while (SDL_PollEvent(&ev))
        {
            switch (ev.type)
            {
            case SDL_QUIT:
                g_running = false;
                break;

            case SDL_WINDOWEVENT:
                g_needs_present = true;
                break;

            case SDL_MOUSEBUTTONDOWN:
                if (ev.button.button == SDL_BUTTON_LEFT)
                {
                    if (g_toast.active)
                    {
                        g_toast.active = false;
                        g_needs_present = true;
                    }
                    int sx = 0, sy = 0;
                    map_window_to_screen(ev.button.x, ev.button.y, sx, sy);
                    mouse_down = true;
                    long_press_fired = false;
                    down_time_ms = SDL_GetTicks64();
                    down_x = sx;
                    down_y = sy;
                    handler(EVT_POINTERDOWN, sx, sy);
                }
                break;

            case SDL_MOUSEMOTION:
                if (mouse_down)
                {
                    int sx = 0, sy = 0;
                    map_window_to_screen(ev.motion.x, ev.motion.y, sx, sy);
                    if (abs(sx - down_x) > 14 || abs(sy - down_y) > 14)
                        long_press_fired = true; // cancel long-press if dragged
                    handler(EVT_POINTERMOVE, sx, sy);
                }
                break;

            case SDL_MOUSEBUTTONUP:
                if (ev.button.button == SDL_BUTTON_LEFT && mouse_down)
                {
                    int sx = 0, sy = 0;
                    map_window_to_screen(ev.button.x, ev.button.y, sx, sy);
                    mouse_down = false;
                    handler(EVT_POINTERUP, sx, sy);
                }
                break;

            case SDL_KEYDOWN:
                switch (ev.key.keysym.sym)
                {
                case SDLK_LEFT:
                case SDLK_PAGEUP:
                    handler(EVT_KEYPRESS, IV_KEY_PREV, 0);
                    break;
                case SDLK_RIGHT:
                case SDLK_PAGEDOWN:
                    handler(EVT_KEYPRESS, IV_KEY_NEXT, 0);
                    break;
                case SDLK_ESCAPE:
                case SDLK_BACKSPACE:
                    handler(EVT_KEYPRESS, HWKEY_PREV, 0);
                    break;
                default:
                    break;
                }
                break;

            default:
                break;
            }
        }

        Uint64 now = SDL_GetTicks64();

        // Check long-press (450 ms stationary hold)
        if (mouse_down && !long_press_fired && now >= down_time_ms + 450)
        {
            long_press_fired = true;
            handler(EVT_POINTERLONG, down_x, down_y);
        }

        // Fire due weak timers
        std::vector<std::string> due_names;
        for (auto it = g_timers.begin(); it != g_timers.end(); ++it)
        {
            if (now >= it->second.due_ms)
                due_names.push_back(it->first);
        }
        for (size_t i = 0; i < due_names.size(); i++)
        {
            auto it = g_timers.find(due_names[i]);
            if (it != g_timers.end() && now >= it->second.due_ms)
            {
                iv_timerproc proc = it->second.proc;
                g_timers.erase(it);
                proc();
            }
        }

        if (g_toast.active && now >= g_toast.expire_ms)
        {
            g_toast.active = false;
            g_needs_present = true;
        }

        if (g_needs_present)
            present_frame();

        SDL_Delay(6);
    }

    handler(EVT_EXIT, 0, 0);

    CloseFont(g_ui_font_bold);
    CloseFont(g_ui_font_reg);
    CloseFont(g_ui_font_small);

    if (g_texture) SDL_DestroyTexture(g_texture);
    if (g_renderer) SDL_DestroyRenderer(g_renderer);
    if (g_window) SDL_DestroyWindow(g_window);
    TTF_Quit();
    SDL_Quit();
}

} // extern "C"
