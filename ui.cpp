#include "ui.h"
#include "utils.h"
#include "storage.h"
#include "export.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace
{
// 16-level E-Ink friendly monochrome palette
constexpr int COL_WHITE       = 0x00FFFFFF;
constexpr int COL_SURFACE     = 0x00F0F0F0;
constexpr int COL_SELECTED    = 0x00EAEAEA;
constexpr int COL_DISABLED_BG = 0x00E8E8E8;
constexpr int COL_GUIDE_LINE  = 0x00D8D8D8;
constexpr int COL_GUIDE_DOT   = 0x00AEAEAE;
constexpr int COL_DIVIDER     = 0x00D8D8D8;
constexpr int COL_BORDER      = 0x00BBBBBB;
constexpr int COL_BORDER_DARK = 0x00333333;
constexpr int COL_MUTED       = 0x00999999;
constexpr int COL_SECONDARY   = 0x00555555;
constexpr int COL_INK         = 0x00111111;
constexpr int COL_BLACK       = 0x00000000;

struct Rect
{
    int x;
    int y;
    int w;
    int h;

    bool contains(int px, int py) const
    {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

void fill_rounded_rect(int x, int y, int w, int h, int r, int color)
{
    if (w <= 0 || h <= 0) return;
    if (r < 0) r = 0;
    int max_r = std::min(w / 2, h / 2);
    if (r > max_r) r = max_r;

    if (r == 0)
    {
        FillArea(x, y, w, h, color);
        return;
    }

    for (int dy = 0; dy < r; dy++)
    {
        double yc = (double)r - (double)dy - 0.5;
        int chord = (int)std::lround(std::sqrt((double)r * (double)r - yc * yc));
        int inset = r - chord;
        if (inset < 0) inset = 0;
        int rw = w - 2 * inset;
        if (rw > 0)
        {
            FillArea(x + inset, y + dy, rw, 1, color);
            FillArea(x + inset, y + h - 1 - dy, rw, 1, color);
        }
    }

    int mid_h = h - 2 * r;
    if (mid_h > 0)
        FillArea(x, y + r, w, mid_h, color);
}

void draw_rounded_box(const Rect &rc, int r, int fill_col, int border_col, int border_w, bool shadow = false)
{
    if (shadow && rc.w > 2 * r)
    {
        FillArea(rc.x + r, rc.y + rc.h, rc.w - 2 * r, 1, COL_DIVIDER);
    }

    if (border_w > 0)
    {
        fill_rounded_rect(rc.x, rc.y, rc.w, rc.h, r, border_col);
        int inner_r = std::max(0, r - border_w);
        fill_rounded_rect(rc.x + border_w, rc.y + border_w,
                          rc.w - 2 * border_w, rc.h - 2 * border_w,
                          inner_r, fill_col);
    }
    else
    {
        fill_rounded_rect(rc.x, rc.y, rc.w, rc.h, r, fill_col);
    }
}

void draw_icon_plus(int cx, int cy, int r, int color)
{
    FillArea(cx - r, cy - 1, r * 2 + 1, 3, color);
    FillArea(cx - 1, cy - r, 3, r * 2 + 1, color);
}

void draw_icon_close(int cx, int cy, int r, int color)
{
    draw_thick_line(cx - r, cy - r, cx + r, cy + r, 1, color);
    draw_thick_line(cx + r, cy - r, cx - r, cy + r, 1, color);
}

void draw_icon_check(int cx, int cy, int r, int color)
{
    int x1 = cx - r + 2;
    int y1 = cy + 1;
    int x2 = cx - 2;
    int y2 = cy + r - 3;
    int x3 = cx + r - 1;
    int y3 = cy - r + 3;
    draw_thick_line(x1, y1, x2, y2, 2, color);
    draw_thick_line(x2, y2, x3, y3, 2, color);
}

void draw_icon_chevron_left(int cx, int cy, int r, int color)
{
    int tip_x = cx - r / 2;
    int tail_x = cx + r / 2;
    draw_thick_line(tail_x, cy - r, tip_x, cy, 1, color);
    draw_thick_line(tip_x, cy, tail_x, cy + r, 1, color);
}

void draw_icon_chevron_right(int cx, int cy, int r, int color)
{
    int tip_x = cx + r / 2;
    int tail_x = cx - r / 2;
    draw_thick_line(tail_x, cy - r, tip_x, cy, 1, color);
    draw_thick_line(tip_x, cy, tail_x, cy + r, 1, color);
}

void draw_icon_back_arrow(int cx, int cy, int r, int color)
{
    int left_x = cx - r;
    int right_x = cx + r;
    FillArea(left_x + 1, cy - 1, right_x - left_x, 3, color);
    draw_thick_line(left_x + r - 2, cy - r + 2, left_x, cy, 1, color);
    draw_thick_line(left_x, cy, left_x + r - 2, cy + r - 2, 1, color);
}

void draw_icon_checklist(int cx, int cy, int r, int color)
{
    int left = cx - r;
    int top1 = cy - r + 1;
    int top2 = cy + 2;
    int box = 8;

    // Top checkbox (filled) + bar
    DrawRect(left, top1, box, box, color);
    FillArea(left + 2, top1 + 2, box - 4, box - 4, color);
    FillArea(left + box + 4, top1 + 3, r * 2 - box - 3, 2, color);

    // Bottom checkbox + bar
    DrawRect(left, top2, box, box, color);
    FillArea(left + box + 4, top2 + 3, r * 2 - box - 3, 2, color);
}

void draw_icon_trash(int cx, int cy, int r, int color)
{
    int top_y = cy - r + 3;
    int bot_y = cy + r;
    int lid_w = r * 2;
    int body_w = r * 2 - 4;

    // Handle on top of lid
    DrawRect(cx - 4, top_y - 4, 9, 5, color);
    // Lid bar
    FillArea(cx - lid_w / 2, top_y, lid_w, 2, color);
    // Body outline
    int bx = cx - body_w / 2;
    int by = top_y + 3;
    int bh = bot_y - by;
    FillArea(bx, by, 2, bh, color);
    FillArea(bx + body_w - 2, by, 2, bh, color);
    FillArea(bx, bot_y - 2, body_w, 2, color);
    // Two inner vertical lines
    FillArea(cx - 3, by + 3, 2, bh - 7, color);
    FillArea(cx + 2, by + 3, 2, bh - 7, color);
}

void draw_icon_export(int cx, int cy, int r, int color)
{
    // Upward arrow
    int arrow_top = cy - r;
    int arrow_bot = cy + 2;
    FillArea(cx - 1, arrow_top + 1, 3, arrow_bot - arrow_top, color);
    draw_thick_line(cx - 6, arrow_top + 6, cx, arrow_top, 1, color);
    draw_thick_line(cx, arrow_top, cx + 6, arrow_top + 6, 1, color);

    // Open tray
    int tray_left = cx - r;
    int tray_w = r * 2 + 1;
    int tray_top = cy + 1;
    int tray_bot = cy + r;
    FillArea(tray_left, tray_top, 2, tray_bot - tray_top, color);
    FillArea(tray_left + tray_w - 2, tray_top, 2, tray_bot - tray_top, color);
    FillArea(tray_left, tray_bot - 2, tray_w, 2, color);
}

void draw_icon_undo(int cx, int cy, int r, int color)
{
    // Smooth U-turn arrow pointing left
    int top_y = cy - r / 2;
    int bot_y = cy + r / 2 + 2;
    int left_x = cx - r + 1;
    int arc_x = cx + r - 4;
    int arc_r = (bot_y - top_y) / 2;
    int mid_y = (top_y + bot_y) / 2;

    // Top horizontal shaft
    FillArea(left_x + 2, top_y - 1, arc_x - left_x - 1, 3, color);
    // Arrowhead pointing left
    draw_thick_line(left_x + 6, top_y - 5, left_x, top_y, 1, color);
    draw_thick_line(left_x, top_y, left_x + 6, top_y + 5, 1, color);
    // Smooth semicircular arc on the right
    int px = arc_x;
    int py = top_y;
    for (int step = 1; step <= 6; step++)
    {
        double a = -1.5707963 + (3.1415926 * step) / 6.0;
        int nx = arc_x + (int)std::lround(std::cos(a) * arc_r);
        int ny = mid_y + (int)std::lround(std::sin(a) * arc_r);
        draw_thick_line(px, py, nx, ny, 1, color);
        px = nx;
        py = ny;
    }
    // Bottom return stem
    FillArea(cx - 2, bot_y - 1, arc_x - cx + 3, 3, color);
}

void draw_icon_redo(int cx, int cy, int r, int color)
{
    // Smooth U-turn arrow pointing right
    int top_y = cy - r / 2;
    int bot_y = cy + r / 2 + 2;
    int right_x = cx + r - 1;
    int arc_x = cx - r + 4;
    int arc_r = (bot_y - top_y) / 2;
    int mid_y = (top_y + bot_y) / 2;

    // Top horizontal shaft
    FillArea(arc_x, top_y - 1, right_x - arc_x - 1, 3, color);
    // Arrowhead pointing right
    draw_thick_line(right_x - 6, top_y - 5, right_x, top_y, 1, color);
    draw_thick_line(right_x, top_y, right_x - 6, top_y + 5, 1, color);
    // Smooth semicircular arc on the left
    int px = arc_x;
    int py = top_y;
    for (int step = 1; step <= 6; step++)
    {
        double a = -1.5707963 - (3.1415926 * step) / 6.0;
        int nx = arc_x + (int)std::lround(std::cos(a) * arc_r);
        int ny = mid_y + (int)std::lround(std::sin(a) * arc_r);
        draw_thick_line(px, py, nx, ny, 1, color);
        px = nx;
        py = ny;
    }
    // Bottom return stem
    FillArea(arc_x, bot_y - 1, cx - arc_x + 3, 3, color);
}

void draw_icon_pencil(int cx, int cy, int r, int color)
{
    // Subtle diagonal pencil glyph (bottom-left tip to top-right eraser)
    int x1 = cx - r + 2;
    int y1 = cy + r - 2;
    int x2 = cx + r - 2;
    int y2 = cy - r + 2;
    draw_thick_line(x1 + 3, y1 - 3, x2, y2, 2, color);
    // Pointed tip
    draw_thick_line(x1, y1, x1 + 4, y1 - 4, 1, color);
}

void draw_icon_paper(int cx, int cy, int r, PaperStyle style, int color)
{
    int pw = r * 2 - 2;
    int ph = r * 2 + 2;
    int px = cx - pw / 2;
    int py = cy - ph / 2;

    // Crisp page outline
    DrawRect(px, py, pw, ph, color);
    DrawRect(px + 1, py + 1, pw - 2, ph - 2, color);

    if (style == PAPER_RULED)
    {
        int step = ph / 4;
        for (int i = 1; i <= 3; i++)
            FillArea(px + 4, py + step * i, pw - 8, 2, color);
    }
    else if (style == PAPER_DOTS)
    {
        for (int row = 1; row <= 3; row++)
        {
            for (int col = 1; col <= 3; col++)
            {
                int dx = px + (pw * col) / 4 - 1;
                int dy = py + (ph * row) / 4 - 1;
                FillArea(dx, dy, 2, 2, color);
            }
        }
    }
}

void draw_empty_illustration(int cx, int cy)
{
    // Minimalist notebook card + diagonal stylus illustration
    Rect page = {cx - 44, cy - 52, 88, 104};
    draw_rounded_box(page, 10, COL_WHITE, COL_BORDER, 2, true);

    // Subtle notebook binding spine on left
    FillArea(page.x + 12, page.y + 2, 2, page.h - 4, COL_DIVIDER);

    // Faint handwritten-like lines inside page
    FillArea(page.x + 22, page.y + 24, 46, 3, COL_DIVIDER);
    FillArea(page.x + 22, page.y + 40, 38, 3, COL_DIVIDER);
    FillArea(page.x + 22, page.y + 56, 42, 3, COL_DIVIDER);
    FillArea(page.x + 22, page.y + 72, 26, 3, COL_DIVIDER);

    // Stylus resting diagonally across bottom-right corner
    int sx1 = cx + 6;
    int sy1 = cy + 36;
    int sx2 = cx + 52;
    int sy2 = cy - 10;
    // White halo behind stylus for clean overlap
    draw_thick_line(sx1, sy1, sx2, sy2, 6, COL_WHITE);
    draw_thick_line(sx1 + 6, sy1 - 6, sx2, sy2, 3, COL_INK);
    draw_thick_line(sx1, sy1, sx1 + 7, sy1 - 7, 1, COL_INK);
}

void draw_paper_background(int x, int y, int w, int h)
{
    FillArea(x, y, w, h, COL_WHITE);

    if (_paper_style == PAPER_RULED)
    {
        const int margin_x = 28;
        const int spacing = 56;
        for (int ly = spacing; ly < h - 16; ly += spacing)
            FillArea(x + margin_x, y + ly, w - margin_x * 2, 1, COL_GUIDE_LINE);
    }
    else if (_paper_style == PAPER_DOTS)
    {
        const int margin = 32;
        const int spacing = 44;
        for (int dy = margin; dy < h - margin / 2; dy += spacing)
        {
            for (int dx = margin; dx < w - margin / 2; dx += spacing)
                FillArea(x + dx, y + dy, 3, 3, COL_GUIDE_DOT);
        }
    }
}

const char *paper_style_label(PaperStyle style)
{
    switch (style)
    {
    case PAPER_RULED: return "Ruled";
    case PAPER_DOTS:  return "Dots";
    default:          return "Blank";
    }
}

// ---- Shared Layout Geometry (used by both draw and hit-test) ----

Rect menu_select_all_rect()
{
    int w = 152;
    int h = 46;
    return {_width - 24 - w, (HEADER_HEIGHT - h) / 2, w, h};
}

Rect menu_pagination_prev_rect()
{
    int py = _height - FOOTER_HEIGHT - PAGINATION_HEIGHT;
    int w = std::min(184, (_width - 180) / 2);
    if (w < 110) w = 110;
    int h = 44;
    return {24, py + (PAGINATION_HEIGHT - h) / 2, w, h};
}

Rect menu_pagination_next_rect()
{
    int py = _height - FOOTER_HEIGHT - PAGINATION_HEIGHT;
    int w = std::min(184, (_width - 180) / 2);
    if (w < 110) w = 110;
    int h = 44;
    return {_width - 24 - w, py + (PAGINATION_HEIGHT - h) / 2, w, h};
}

void menu_footer_normal_rects(Rect &new_btn, Rect &select_btn)
{
    int fy = _height - FOOTER_HEIGHT;
    int pad_x = 18;
    int pad_y = 14;
    int gap = 14;
    int bh = FOOTER_HEIGHT - pad_y * 2;
    int inner_w = _width - pad_x * 2 - gap;
    int w_new = inner_w * 56 / 100;
    int w_sel = inner_w - w_new;

    new_btn = {pad_x, fy + pad_y, w_new, bh};
    select_btn = {pad_x + w_new + gap, fy + pad_y, w_sel, bh};
}

void menu_footer_selection_rects(Rect &cancel_btn, Rect &del_btn, Rect &exp_btn)
{
    int fy = _height - FOOTER_HEIGHT;
    int pad_x = 16;
    int pad_y = 14;
    int gap = 12;
    int bh = FOOTER_HEIGHT - pad_y * 2;
    int inner_w = _width - pad_x * 2 - gap * 2;
    int w1 = inner_w * 28 / 100;
    int w2 = inner_w * 36 / 100;
    int w3 = inner_w - w1 - w2;

    cancel_btn = {pad_x, fy + pad_y, w1, bh};
    del_btn = {pad_x + w1 + gap, fy + pad_y, w2, bh};
    exp_btn = {pad_x + w1 + gap + w2 + gap, fy + pad_y, w3, bh};
}

void canvas_titlebar_rects(Rect &title_hit, Rect &prev_visual, Rect &page_text, Rect &next_visual,
                           Rect &prev_hit, Rect &next_hit)
{
    int right_pad = 14;
    int btn_w = 56;
    int btn_h = 42;
    int btn_y = (TITLEBAR_HEIGHT - btn_h) / 2;
    int counter_w = 88;

    int next_x = _width - right_pad - btn_w;
    int counter_x = next_x - counter_w;
    int prev_x = counter_x - btn_w;

    prev_visual = {prev_x, btn_y, btn_w, btn_h};
    page_text = {counter_x, 0, counter_w, TITLEBAR_HEIGHT};
    next_visual = {next_x, btn_y, btn_w, btn_h};

    // Generous full-height hit zones for comfortable finger taps
    prev_hit = {prev_x - 8, 0, btn_w + 16, TITLEBAR_HEIGHT};
    next_hit = {next_x - 8, 0, btn_w + 22, TITLEBAR_HEIGHT};
    title_hit = {0, 0, prev_hit.x - 8, TITLEBAR_HEIGHT};
}

Rect canvas_toolbar_button_rect(int index)
{
    constexpr int count = 5;
    int fy = _height - TOOLBAR_HEIGHT;
    int pad_x = 14;
    int pad_y = 12;
    int gap = 10;
    int bh = TOOLBAR_HEIGHT - pad_y * 2;
    int total_w = _width - pad_x * 2 - gap * (count - 1);
    int bw = total_w / count;
    int bx = pad_x + index * (bw + gap);
    if (index == count - 1)
        bw = (_width - pad_x) - bx;
    return {bx, fy + pad_y, bw, bh};
}

int canvas_toolbar_hit_index(int x, int y)
{
    int fy = _height - TOOLBAR_HEIGHT;
    if (y < fy) return -1;
    for (int i = 0; i < 5; i++)
    {
        Rect r = canvas_toolbar_button_rect(i);
        // Extend vertical hit area to full toolbar height for easy taps
        if (x >= r.x - 5 && x < r.x + r.w + 5)
            return i;
    }
    return -1;
}

bool all_notes_selected()
{
    if (_notes.empty()) return false;
    return _selected_ids.size() == _notes.size();
}

} // namespace

static int canvas_draw_top()
{
    return TITLEBAR_HEIGHT;
}

static int canvas_draw_bottom()
{
    return _height - TOOLBAR_HEIGHT;
}

void destroy_ink_overlay()
{
    if (_ink_overlay)
    {
        free(_ink_overlay);
        _ink_overlay = NULL;
        _ink_overlay_width = 0;
        _ink_overlay_height = 0;
        _ink_overlay_valid = false;
    }
}

static long long monotonic_ms()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

static long long _last_flush_ms = 0;
static bool _flush_timer_armed = false;

int rows_per_page()
{
    int full_h = _height - HEADER_HEIGHT - FOOTER_HEIGHT;
    int full_n = full_h / ROW_HEIGHT;
    if (full_n < 1) full_n = 1;

    if ((int)_notes.size() <= full_n)
        return full_n;

    int paged_h = _height - HEADER_HEIGHT - FOOTER_HEIGHT - PAGINATION_HEIGHT;
    int paged_n = paged_h / ROW_HEIGHT;
    return paged_n < 1 ? 1 : paged_n;
}

int menu_total_pages()
{
    if (_notes.empty()) return 1;
    int n_per_page = rows_per_page();
    return ((int)_notes.size() + n_per_page - 1) / n_per_page;
}

static void keyboard_new_note_cb(char *text)
{
    if (!text)
        return;

    std::string title = (strlen(text) > 0) ? std::string(text) : std::string("Untitled");

    int id = db_create_note(title);
    if (id < 0)
    {
        Message(ICON_ERROR, "Notes", "Could not create note.", 2500);
        return;
    }

    open_note_for_editing(id, title);
}

static void open_keyboard_timer_cb()
{
    OpenKeyboard("New note title", _kbd_buffer, sizeof(_kbd_buffer) - 1,
                 KBD_NORMAL | KBD_FIRSTUPPER, keyboard_new_note_cb);
}

void start_new_note()
{
    _kbd_buffer[0] = '\0';
    SetWeakTimer("open_kbd", open_keyboard_timer_cb, 150);
}

static void keyboard_rename_note_cb(char *text)
{
    if (!text)
        return;

    std::string new_title = (strlen(text) > 0) ? std::string(text) : std::string("Untitled");
    if (new_title != _current_title)
    {
        _current_title = new_title;
        _dirty = true;
        save_current_note();
    }

    draw_canvas();
    FullUpdate();
}

static void open_rename_keyboard_timer_cb()
{
    OpenKeyboard("Rename note", _kbd_buffer, sizeof(_kbd_buffer) - 1,
                 KBD_NORMAL | KBD_FIRSTUPPER, keyboard_rename_note_cb);
}

static void start_rename_note()
{
    snprintf(_kbd_buffer, sizeof(_kbd_buffer), "%s", _current_title.c_str());
    SetWeakTimer("rename_kbd", open_rename_keyboard_timer_cb, 150);
}

void delete_selected_notes()
{
    if (_selected_ids.empty())
    {
        Message(ICON_WARNING, "Delete", "No notes selected.", 2000);
        return;
    }

    char msg[128];
    snprintf(msg, sizeof(msg), "Delete %zu %s? This cannot be undone.",
             _selected_ids.size(), _selected_ids.size() == 1 ? "note" : "notes");

    int result = DialogSynchro(ICON_QUESTION, "Delete notes", msg, "Delete", "Cancel", NULL);
    if (result == 1)
    {
        for (size_t i = 0; i < _selected_ids.size(); i++)
            db_delete_note(_selected_ids[i]);

        _selected_ids.clear();
        _selection_mode = false;
        db_load_notes();
        int total_pages = menu_total_pages();
        if (_page >= total_pages) _page = total_pages - 1;
        if (_page < 0) _page = 0;
    }

    draw_menu();
    FullUpdate();
}

void draw_menu()
{
    FillArea(0, 0, _width, _height, COL_WHITE);

    // ---- Top Header ----
    if (_selection_mode)
    {
        FillArea(0, 0, _width, HEADER_HEIGHT, COL_SURFACE);
        FillArea(0, HEADER_HEIGHT - 1, _width, 1, COL_BORDER);

        SetFont(_font_bold, COL_INK);
        DrawTextRect(28, 14, _width - 210, 32, "Select notes", ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

        char sel_sub[48];
        snprintf(sel_sub, sizeof(sel_sub), "%zu of %zu selected", _selected_ids.size(), _notes.size());
        SetFont(_font_small, COL_SECONDARY);
        DrawTextRect(28, 48, _width - 210, 24, sel_sub, ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

        Rect all_btn = menu_select_all_rect();
        draw_rounded_box(all_btn, 12, COL_WHITE, COL_BORDER, 1, true);
        SetFont(_font_small, COL_INK);
        DrawTextRect(all_btn.x, all_btn.y, all_btn.w, all_btn.h,
                     all_notes_selected() ? "Clear all" : "Select all",
                     ALIGN_CENTER | VALIGN_MIDDLE);
    }
    else
    {
        FillArea(0, 0, _width, HEADER_HEIGHT, COL_WHITE);
        FillArea(0, HEADER_HEIGHT - 1, _width, 1, COL_DIVIDER);

        SetFont(_font_title, COL_INK);
        DrawTextRect(28, 0, _width - 180, HEADER_HEIGHT, "MyNotes", ALIGN_LEFT | VALIGN_MIDDLE);

        if (!_notes.empty())
        {
            char count_str[32];
            snprintf(count_str, sizeof(count_str), "%zu %s",
                     _notes.size(), _notes.size() == 1 ? "note" : "notes");
            int pill_w = 112;
            int pill_h = 34;
            Rect pill = {_width - 24 - pill_w, (HEADER_HEIGHT - pill_h) / 2, pill_w, pill_h};
            draw_rounded_box(pill, pill_h / 2, COL_SURFACE, COL_SURFACE, 0);
            SetFont(_font_small, COL_SECONDARY);
            DrawTextRect(pill.x, pill.y, pill.w, pill.h, count_str, ALIGN_CENTER | VALIGN_MIDDLE);
        }
    }

    // ---- Note List or Empty State ----
    int n_per_page = rows_per_page();
    int total_pages = menu_total_pages();
    if (_page >= total_pages) _page = total_pages - 1;
    if (_page < 0) _page = 0;

    int start = _page * n_per_page;
    int list_bottom = _height - FOOTER_HEIGHT - (total_pages > 1 ? PAGINATION_HEIGHT : 0);

    if (_notes.empty())
    {
        int center_y = HEADER_HEIGHT + (list_bottom - HEADER_HEIGHT) / 2 - 24;
        draw_empty_illustration(_width / 2, center_y - 36);

        SetFont(_font_bold, COL_INK);
        DrawTextRect(32, center_y + 38, _width - 64, 34, "No notes yet", ALIGN_CENTER | VALIGN_MIDDLE);

        SetFont(_font_regular, COL_SECONDARY);
        DrawTextRect(40, center_y + 78, _width - 80, 32,
                     "Tap + New note below to start writing", ALIGN_CENTER | VALIGN_MIDDLE);
    }
    else
    {
        int y = HEADER_HEIGHT;
        int end = std::min((int)_notes.size(), start + n_per_page);

        for (int i = start; i < end; i++)
        {
            const NoteMeta &n = _notes[i];
            bool selected = _selection_mode && is_selected(n.id);

            if (selected)
            {
                Rect card = {14, y + 6, _width - 28, ROW_HEIGHT - 12};
                draw_rounded_box(card, 14, COL_SELECTED, COL_BORDER, 1);
            }
            else if (i + 1 < end)
            {
                FillArea(28, y + ROW_HEIGHT - 1, _width - 56, 1, COL_DIVIDER);
            }

            int text_x = 28;
            if (_selection_mode)
            {
                int cb_x = 28;
                int cb_y = y + (ROW_HEIGHT - CHECKBOX_SIZE) / 2;
                Rect cb = {cb_x, cb_y, CHECKBOX_SIZE, CHECKBOX_SIZE};
                if (selected)
                {
                    draw_rounded_box(cb, 8, COL_BLACK, COL_BLACK, 0);
                    draw_icon_check(cb.x + cb.w / 2, cb.y + cb.h / 2, 9, COL_WHITE);
                }
                else
                {
                    draw_rounded_box(cb, 8, COL_WHITE, COL_BORDER_DARK, 2);
                }
                text_x = cb_x + CHECKBOX_SIZE + 20;
            }

            // Right-side page badge (+ chevron in normal mode)
            int right_edge = _width - 24;
            if (!_selection_mode)
            {
                draw_icon_chevron_right(right_edge - 10, y + ROW_HEIGHT / 2, 8, COL_MUTED);
                right_edge -= 32;
            }

            int badge_w = 92;
            int badge_h = 32;
            Rect badge = {right_edge - badge_w, y + (ROW_HEIGHT - badge_h) / 2, badge_w, badge_h};
            draw_rounded_box(badge, badge_h / 2, selected ? COL_WHITE : COL_SURFACE,
                             selected ? COL_BORDER : COL_SURFACE, selected ? 1 : 0);

            char pg_buf[24];
            int pc = n.page_count < 1 ? 1 : n.page_count;
            snprintf(pg_buf, sizeof(pg_buf), "%d %s", pc, pc == 1 ? "page" : "pages");
            SetFont(_font_small, COL_SECONDARY);
            DrawTextRect(badge.x, badge.y, badge.w, badge.h, pg_buf, ALIGN_CENTER | VALIGN_MIDDLE);

            // Title & friendly timestamp
            int text_w = badge.x - text_x - 16;
            if (text_w < 60) text_w = 60;

            std::string title = n.title.empty() ? "Untitled" : n.title;
            SetFont(_font_bold, COL_INK);
            DrawTextRect(text_x, y + 18, text_w, 32, title.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

            std::string date_line = format_display_date(n.updated_at);
            SetFont(_font_small, COL_SECONDARY);
            DrawTextRect(text_x, y + 52, text_w, 26, date_line.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

            y += ROW_HEIGHT;
        }
    }

    // ---- Pagination Bar (if multiple pages) ----
    if (total_pages > 1)
    {
        int py = _height - FOOTER_HEIGHT - PAGINATION_HEIGHT;
        FillArea(0, py, _width, PAGINATION_HEIGHT, COL_WHITE);
        FillArea(0, py, _width, 1, COL_DIVIDER);

        Rect prev_rc = menu_pagination_prev_rect();
        Rect next_rc = menu_pagination_next_rect();
        bool has_prev = (_page > 0);
        bool has_next = (_page < total_pages - 1);

        draw_rounded_box(prev_rc, 12,
                         has_prev ? COL_WHITE : COL_DISABLED_BG,
                         has_prev ? COL_BORDER : COL_DISABLED_BG,
                         has_prev ? 1 : 0, has_prev);
        draw_icon_chevron_left(prev_rc.x + 22, prev_rc.y + prev_rc.h / 2, 7,
                               has_prev ? COL_INK : COL_MUTED);
        SetFont(_font_small, has_prev ? COL_INK : COL_MUTED);
        DrawTextRect(prev_rc.x + 28, prev_rc.y, prev_rc.w - 36, prev_rc.h,
                     "Previous", ALIGN_CENTER | VALIGN_MIDDLE);

        draw_rounded_box(next_rc, 12,
                         has_next ? COL_WHITE : COL_DISABLED_BG,
                         has_next ? COL_BORDER : COL_DISABLED_BG,
                         has_next ? 1 : 0, has_next);
        draw_icon_chevron_right(next_rc.x + next_rc.w - 22, next_rc.y + next_rc.h / 2, 7,
                                has_next ? COL_INK : COL_MUTED);
        SetFont(_font_small, has_next ? COL_INK : COL_MUTED);
        DrawTextRect(next_rc.x + 8, next_rc.y, next_rc.w - 36, next_rc.h,
                     "Next", ALIGN_CENTER | VALIGN_MIDDLE);

        char pg_str[32];
        snprintf(pg_str, sizeof(pg_str), "Page %d of %d", _page + 1, total_pages);
        SetFont(_font_small, COL_SECONDARY);
        DrawTextRect(prev_rc.x + prev_rc.w, py, next_rc.x - (prev_rc.x + prev_rc.w), PAGINATION_HEIGHT,
                     pg_str, ALIGN_CENTER | VALIGN_MIDDLE);
    }

    // ---- Bottom Action Footer ----
    int fy = _height - FOOTER_HEIGHT;
    FillArea(0, fy, _width, FOOTER_HEIGHT, COL_SURFACE);
    FillArea(0, fy, _width, 1, COL_BORDER);

    if (_selection_mode)
    {
        Rect cancel_rc, del_rc, exp_rc;
        menu_footer_selection_rects(cancel_rc, del_rc, exp_rc);
        bool has_sel = !_selected_ids.empty();

        // Cancel button
        draw_rounded_box(cancel_rc, 14, COL_WHITE, COL_BORDER, 1, true);
        int cancel_icon_x = std::max(cancel_rc.x + 24, cancel_rc.x + cancel_rc.w / 2 - 48);
        draw_icon_close(cancel_icon_x, cancel_rc.y + cancel_rc.h / 2, 7, COL_INK);
        SetFont(_font_regular, COL_INK);
        DrawTextRect(cancel_icon_x + 16, cancel_rc.y, cancel_rc.w - (cancel_icon_x + 16 - cancel_rc.x) - 10, cancel_rc.h,
                     "Cancel", ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

        // Delete button
        draw_rounded_box(del_rc, 14,
                         has_sel ? COL_WHITE : COL_DISABLED_BG,
                         has_sel ? COL_BORDER_DARK : COL_DIVIDER,
                         has_sel ? 2 : 1, has_sel);
        int del_icon_x = std::max(del_rc.x + 26, del_rc.x + del_rc.w / 2 - 72);
        draw_icon_trash(del_icon_x, del_rc.y + del_rc.h / 2, 10,
                        has_sel ? COL_INK : COL_MUTED);
        char del_label[32];
        snprintf(del_label, sizeof(del_label), "Delete (%zu)", _selected_ids.size());
        SetFont(_font_bold, has_sel ? COL_INK : COL_MUTED);
        DrawTextRect(del_icon_x + 18, del_rc.y, del_rc.w - (del_icon_x + 18 - del_rc.x) - 10, del_rc.h,
                     del_label, ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

        // Export primary CTA button
        draw_rounded_box(exp_rc, 14,
                         has_sel ? COL_BLACK : COL_DISABLED_BG,
                         has_sel ? COL_BLACK : COL_DIVIDER,
                         has_sel ? 0 : 1);
        int exp_icon_x = std::max(exp_rc.x + 26, exp_rc.x + exp_rc.w / 2 - 72);
        draw_icon_export(exp_icon_x, exp_rc.y + exp_rc.h / 2, 10,
                         has_sel ? COL_WHITE : COL_MUTED);
        char exp_label[32];
        snprintf(exp_label, sizeof(exp_label), "Export (%zu)", _selected_ids.size());
        SetFont(_font_bold, has_sel ? COL_WHITE : COL_MUTED);
        DrawTextRect(exp_icon_x + 18, exp_rc.y, exp_rc.w - (exp_icon_x + 18 - exp_rc.x) - 10, exp_rc.h,
                     exp_label, ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
    }
    else
    {
        Rect new_rc, sel_rc;
        menu_footer_normal_rects(new_rc, sel_rc);

        // Primary CTA: + New note
        draw_rounded_box(new_rc, 14, COL_BLACK, COL_BLACK, 0);
        int icon_x = std::max(new_rc.x + 28, new_rc.x + new_rc.w / 2 - 64);
        draw_icon_plus(icon_x, new_rc.y + new_rc.h / 2, 10, COL_WHITE);
        SetFont(_font_bold, COL_WHITE);
        DrawTextRect(icon_x + 18, new_rc.y, new_rc.w - (icon_x + 18 - new_rc.x) - 16, new_rc.h,
                     "New note", ALIGN_LEFT | VALIGN_MIDDLE);

        // Secondary action: Select
        bool can_select = !_notes.empty();
        draw_rounded_box(sel_rc, 14,
                         can_select ? COL_WHITE : COL_DISABLED_BG,
                         can_select ? COL_BORDER_DARK : COL_DIVIDER,
                         can_select ? 2 : 1, can_select);
        int sel_icon_x = std::max(sel_rc.x + 26, sel_rc.x + sel_rc.w / 2 - 50);
        draw_icon_checklist(sel_icon_x, sel_rc.y + sel_rc.h / 2, 10,
                            can_select ? COL_INK : COL_MUTED);
        SetFont(_font_bold, can_select ? COL_INK : COL_MUTED);
        DrawTextRect(sel_icon_x + 18, sel_rc.y, sel_rc.w - (sel_icon_x + 18 - sel_rc.x) - 14, sel_rc.h,
                     "Select", ALIGN_LEFT | VALIGN_MIDDLE);
    }

    SetFont(_font_regular, COL_INK);
}

static int hit_test_note_row(int x, int y)
{
    (void)x;
    int n_per_page = rows_per_page();
    int start = _page * n_per_page;
    int row_y = HEADER_HEIGHT;

    for (int i = start; i < (int)_notes.size() && i < start + n_per_page; i++)
    {
        if (y >= row_y && y < row_y + ROW_HEIGHT)
            return i;
        row_y += ROW_HEIGHT;
    }
    return -1;
}

void handle_menu_pointer_down(int x, int y)
{
    _menu_touch_active = true;
    _menu_touch_x = x;
    _menu_touch_y = y;
    _suppress_next_menu_tap = false;
}

void handle_menu_pointer_up(int x, int y)
{
    if (!_menu_touch_active)
        return;

    _menu_touch_active = false;
    if (_suppress_next_menu_tap)
    {
        _suppress_next_menu_tap = false;
        return;
    }

    int dx = x - _menu_touch_x;
    int dy = y - _menu_touch_y;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    if (dx > 80 || dy > 80)
        return;

    handle_menu_tap(x, y);
}

void handle_menu_tap(int x, int y)
{
    // Header "Select all / Clear all" in selection mode
    if (_selection_mode && y < HEADER_HEIGHT)
    {
        Rect all_rc = menu_select_all_rect();
        if (x >= all_rc.x - 16 && x < all_rc.x + all_rc.w + 16)
        {
            if (all_notes_selected())
            {
                _selected_ids.clear();
            }
            else
            {
                _selected_ids.clear();
                for (size_t i = 0; i < _notes.size(); i++)
                    _selected_ids.push_back(_notes[i].id);
            }
            draw_menu();
            PartialUpdate(0, 0, _width, _height);
        }
        return;
    }

    int fy = _height - FOOTER_HEIGHT;
    if (y >= fy)
    {
        if (_selection_mode)
        {
            Rect cancel_rc, del_rc, exp_rc;
            menu_footer_selection_rects(cancel_rc, del_rc, exp_rc);

            if (x < cancel_rc.x + cancel_rc.w + 6)
            {
                _selection_mode = false;
                _selected_ids.clear();
                draw_menu();
                FullUpdate();
            }
            else if (x < del_rc.x + del_rc.w + 6)
            {
                delete_selected_notes();
            }
            else
            {
                if (_selected_ids.empty())
                {
                    Message(ICON_WARNING, "Export", "No notes selected.", 2000);
                    return;
                }
                export_notes(_selected_ids);
                _selection_mode = false;
                _selected_ids.clear();
                draw_menu();
                FullUpdate();
            }
        }
        else
        {
            Rect new_rc, sel_rc;
            menu_footer_normal_rects(new_rc, sel_rc);

            if (x < new_rc.x + new_rc.w + 7)
            {
                start_new_note();
            }
            else if (!_notes.empty())
            {
                _selection_mode = true;
                _selected_ids.clear();
                draw_menu();
                FullUpdate();
            }
        }
        return;
    }

    int total_pages = menu_total_pages();
    int py = _height - FOOTER_HEIGHT - PAGINATION_HEIGHT;
    if (total_pages > 1 && y >= py && y < fy)
    {
        if (x < _width / 2)
        {
            if (_page > 0)
            {
                _page--;
                draw_menu();
                FullUpdate();
            }
        }
        else
        {
            if (_page < total_pages - 1)
            {
                _page++;
                draw_menu();
                FullUpdate();
            }
        }
        return;
    }

    int idx = hit_test_note_row(x, y);
    if (idx >= 0)
    {
        const NoteMeta &n = _notes[idx];
        if (_selection_mode)
        {
            toggle_selected(n.id);
            draw_menu();
            PartialUpdate(0, 0, _width, _height);
        }
        else
        {
            open_note_for_editing(n.id, n.title);
        }
    }
}

void handle_menu_long_press(int x, int y)
{
    int idx = hit_test_note_row(x, y);
    if (idx < 0) return;

    const NoteMeta &n = _notes[idx];
    _selection_mode = true;
    if (!is_selected(n.id))
        toggle_selected(n.id);

    _suppress_next_menu_tap = true;
    _menu_touch_active = false;

    draw_menu();
    FullUpdate();
}

void go_to_menu()
{
    _state = STATE_MENU;
    _menu_touch_active = false;
    _suppress_next_menu_tap = false;
    db_load_notes();
    int total_pages = menu_total_pages();
    if (_page >= total_pages) _page = total_pages - 1;
    if (_page < 0) _page = 0;
    draw_menu();
    FullUpdate();
}

void ensure_current_page()
{
    if (_current_page < 0)
        _current_page = 0;
    while ((int)_pages.size() <= _current_page)
        _pages.push_back(StrokeList());
}

static bool _toolbar_state_dirty = false;

static void draw_canvas_toolbar()
{
    int fy = _height - TOOLBAR_HEIGHT;
    FillArea(0, fy, _width, TOOLBAR_HEIGHT, COL_SURFACE);
    FillArea(0, fy, _width, 1, COL_BORDER);

    bool has_strokes = !_pages[_current_page].empty();
    bool has_redo = !_redo_strokes.empty();

    const char *labels[5] = {
        "Back",
        "Undo",
        "Redo",
        paper_style_label(_paper_style),
        "Clear"
    };
    bool enabled[5] = {
        true,
        has_strokes,
        has_redo,
        true,
        has_strokes
    };

    for (int i = 0; i < 5; i++)
    {
        Rect btn = canvas_toolbar_button_rect(i);
        bool en = enabled[i];
        int fg = en ? COL_INK : COL_MUTED;
        int bg = en ? COL_WHITE : COL_DISABLED_BG;
        int border = en ? COL_BORDER : COL_DIVIDER;

        draw_rounded_box(btn, 12, bg, border, 1, en);

        int icx = btn.x + btn.w / 2;
        int icy = btn.y + 27;

        switch (i)
        {
        case 0: draw_icon_back_arrow(icx, icy, 10, fg); break;
        case 1: draw_icon_undo(icx, icy, 10, fg); break;
        case 2: draw_icon_redo(icx, icy, 10, fg); break;
        case 3: draw_icon_paper(icx, icy, 10, _paper_style, fg); break;
        case 4: draw_icon_trash(icx, icy, 10, fg); break;
        default: break;
        }

        SetFont(_font_small, en ? COL_SECONDARY : COL_MUTED);
        DrawTextRect(btn.x + 4, btn.y + 44, btn.w - 8, 24, labels[i],
                     ALIGN_CENTER | VALIGN_MIDDLE | DOTS);
    }

    SetFont(_font_regular, COL_INK);
}

void draw_canvas()
{
    ensure_current_page();
    _toolbar_state_dirty = false;
    _dirty_rect_valid = false;
    _flush_timer_armed = false;

    // ---- Writing Canvas (drawn first so chrome cleanly clips any edge ink) ----
    int top = canvas_draw_top();
    int page_h = canvas_draw_bottom() - top;
    if (page_h > 0)
        draw_paper_background(0, top, _width, page_h);

    const int pen_r = PEN_WIDTH / 2;
    const int cap = pen_r * 2 + 1;
    const StrokeList &current_strokes = _pages[_current_page];
    for (size_t s = 0; s < current_strokes.size(); s++)
    {
        const Stroke &st = current_strokes[s];
        if (st.empty()) continue;
        FillArea(st[0].x - pen_r, st[0].y - pen_r, cap, cap, COL_BLACK);
        for (size_t p = 1; p < st.size(); p++)
            draw_stroke_segment(st[p - 1].x, st[p - 1].y, st[p].x, st[p].y, pen_r, COL_BLACK);
    }

    // ---- Top Titlebar (60px, light paper chrome) ----
    FillArea(0, 0, _width, TITLEBAR_HEIGHT, COL_SURFACE);
    FillArea(0, TITLEBAR_HEIGHT - 1, _width, 1, COL_BORDER);

    Rect title_hit, prev_vis, page_rc, next_vis, prev_hit, next_hit;
    canvas_titlebar_rects(title_hit, prev_vis, page_rc, next_vis, prev_hit, next_hit);

    // Subtle rename pencil indicator + bold note title
    draw_icon_pencil(28, TITLEBAR_HEIGHT / 2, 7, COL_SECONDARY);
    SetFont(_font_bold, COL_INK);
    std::string title = _current_title.empty() ? "Untitled" : _current_title;
    int title_x = 48;
    int title_w = prev_vis.x - title_x - 16;
    if (title_w < 40) title_w = 40;
    DrawTextRect(title_x, 0, title_w, TITLEBAR_HEIGHT, title.c_str(),
                 ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

    // Cohesive page navigation cluster: [ < ]  1 / 2  [ > / + ]
    bool has_prev = (_current_page > 0);
    bool is_last_page = (_current_page + 1 >= (int)_pages.size());

    draw_rounded_box(prev_vis, 10,
                     has_prev ? COL_WHITE : COL_DISABLED_BG,
                     has_prev ? COL_BORDER : COL_DIVIDER,
                     1, has_prev);
    draw_icon_chevron_left(prev_vis.x + prev_vis.w / 2, prev_vis.y + prev_vis.h / 2, 7,
                           has_prev ? COL_INK : COL_MUTED);

    char page_label[32];
    snprintf(page_label, sizeof(page_label), "%d / %zu", _current_page + 1, _pages.size());
    SetFont(_font_small, COL_INK);
    DrawTextRect(page_rc.x, page_rc.y, page_rc.w, page_rc.h, page_label,
                 ALIGN_CENTER | VALIGN_MIDDLE);

    draw_rounded_box(next_vis, 10, COL_WHITE, is_last_page ? COL_BORDER_DARK : COL_BORDER, 1, true);
    if (is_last_page)
        draw_icon_plus(next_vis.x + next_vis.w / 2, next_vis.y + next_vis.h / 2, 7, COL_INK);
    else
        draw_icon_chevron_right(next_vis.x + next_vis.w / 2, next_vis.y + next_vis.h / 2, 7, COL_INK);

    // ---- Bottom Toolbar (100px, 5 tactile icon+label buttons) ----
    draw_canvas_toolbar();
}

void open_note_for_editing(int id, const std::string &title)
{
    _current_id = id;
    _current_title = title;
    _pages = db_load_pages(id);
    if (_pages.empty())
        _pages.push_back(StrokeList());
    _current_page = 0;
    _redo_strokes.clear();
    _dirty = false;
    _drawing = false;
    _toolbar_touch_active = false;
    _titlebar_touch_active = false;
    _toolbar_state_dirty = false;
    _dirty_rect_valid = false;
    _flush_timer_armed = false;
    _state = STATE_CANVAS;
    _ink_overlay_valid = false;

    draw_canvas();
    FullUpdate();
}

void save_current_note()
{
    if (_current_id < 0) return;
    if (!_dirty) return;

    db_save_note(_current_id, _current_title, _pages);
    _dirty = false;
}

void handle_canvas_toolbar_tap(int x)
{
    int idx = canvas_toolbar_hit_index(x, _height - 1);
    if (idx < 0) return;

    ensure_current_page();
    StrokeList &current_strokes = _pages[_current_page];

    switch (idx)
    {
    case 0: // Back
        save_current_note();
        go_to_menu();
        break;

    case 1: // Undo
        if (!current_strokes.empty())
        {
            _redo_strokes.push_back(current_strokes.back());
            current_strokes.pop_back();
            _dirty = true;
            _ink_overlay_valid = false;
            draw_canvas();
            PartialUpdate(0, 0, _width, _height);
        }
        break;

    case 2: // Redo
        if (!_redo_strokes.empty())
        {
            current_strokes.push_back(_redo_strokes.back());
            _redo_strokes.pop_back();
            _dirty = true;
            _ink_overlay_valid = false;
            draw_canvas();
            PartialUpdate(0, 0, _width, _height);
        }
        break;

    case 3: // Paper guide style
        _paper_style = (PaperStyle)(((int)_paper_style + 1) % 3);
        _ink_overlay_valid = false;
        draw_canvas();
        PartialUpdate(0, 0, _width, _height);
        break;

    case 4: // Clear
        if (!current_strokes.empty())
        {
            int result = DialogSynchro(ICON_QUESTION, "Clear page",
                                       "Erase all strokes on this page?", "Clear", "Cancel", NULL);
            if (result == 1)
            {
                current_strokes.clear();
                _redo_strokes.clear();
                _dirty = true;
                _ink_overlay_valid = false;
                draw_canvas();
                FullUpdate();
            }
        }
        break;

    default:
        break;
    }
}

void handle_canvas_page_nav(int x, int y)
{
    ensure_current_page();

    Rect title_hit, prev_vis, page_rc, next_vis, prev_hit, next_hit;
    canvas_titlebar_rects(title_hit, prev_vis, page_rc, next_vis, prev_hit, next_hit);

    if (prev_hit.contains(x, y))
    {
        if (_current_page > 0)
        {
            _current_page--;
            _redo_strokes.clear();
            _ink_overlay_valid = false;
            draw_canvas();
            FullUpdate();
        }
        return;
    }

    if (next_hit.contains(x, y))
    {
        if (_current_page + 1 < (int)_pages.size())
        {
            _current_page++;
        }
        else
        {
            _pages.push_back(StrokeList());
            _current_page = (int)_pages.size() - 1;
            _dirty = true;
        }
        _redo_strokes.clear();
        _ink_overlay_valid = false;
        draw_canvas();
        FullUpdate();
        return;
    }

    if (title_hit.contains(x, y))
    {
        start_rename_note();
    }
}

static void expand_dirty_rect(int x1, int y1, int x2, int y2)
{
    if (!_dirty_rect_valid)
    {
        _dirty_x1 = x1; _dirty_y1 = y1; _dirty_x2 = x2; _dirty_y2 = y2;
        _dirty_rect_valid = true;
    }
    else
    {
        _dirty_x1 = std::min(_dirty_x1, x1);
        _dirty_y1 = std::min(_dirty_y1, y1);
        _dirty_x2 = std::max(_dirty_x2, x2);
        _dirty_y2 = std::max(_dirty_y2, y2);
    }
}

static void flush_dirty_rect()
{
    if (!_dirty_rect_valid) return;
    int top = canvas_draw_top();
    int bottom = canvas_draw_bottom();
    int x1 = std::max(0, _dirty_x1);
    int y1 = std::max(top, _dirty_y1);
    int x2 = std::min(_width, _dirty_x2);
    int y2 = std::min(bottom, _dirty_y2);
    _dirty_rect_valid = false;
    _last_flush_ms = monotonic_ms();
    if (x2 > x1 && y2 > y1)
        DynamicUpdateA2(x1, y1, x2 - x1, y2 - y1);
}

static void draw_flush_timer_cb()
{
    _flush_timer_armed = false;
    if (_dirty_rect_valid)
        flush_dirty_rect();
}

static void deferred_toolbar_refresh_cb()
{
    if (_state == STATE_CANVAS && !_drawing && _toolbar_state_dirty)
    {
        _toolbar_state_dirty = false;
        draw_canvas_toolbar();
        PartialUpdate(0, _height - TOOLBAR_HEIGHT, _width, TOOLBAR_HEIGHT);
    }
}

static void maybe_flush_live_ink()
{
    if (!_dirty_rect_valid) return;
    long long now = monotonic_ms();
    long long elapsed = now - _last_flush_ms;
    int span_w = _dirty_x2 - _dirty_x1;
    int span_h = _dirty_y2 - _dirty_y1;

    if (elapsed >= DRAW_FLUSH_INTERVAL_MS ||
        (elapsed >= DRAW_FAST_FLUSH_INTERVAL_MS &&
         (span_w >= DRAW_FAST_FLUSH_SPAN_PX || span_h >= DRAW_FAST_FLUSH_SPAN_PX)))
    {
        flush_dirty_rect();
    }
    else if (!_flush_timer_armed)
    {
        _flush_timer_armed = true;
        SetWeakTimer("draw_flush", draw_flush_timer_cb, DRAW_FLUSH_INTERVAL_MS + 4);
    }
}

static void draw_segment_and_mark_dirty(const Point &a, const Point &b)
{
    const int pen_r = PEN_WIDTH / 2;
    draw_stroke_segment(a.x, a.y, b.x, b.y, pen_r, COL_BLACK);
    const int pad = pen_r + 2;
    int minx = std::min((int)a.x, (int)b.x) - pad;
    int miny = std::min((int)a.y, (int)b.y) - pad;
    int maxx = std::max((int)a.x, (int)b.x) + pad + 1;
    int maxy = std::max((int)a.y, (int)b.y) + pad + 1;
    expand_dirty_rect(minx, miny, maxx, maxy);
}

static void discard_buffered_touch_samples()
{
    unsigned int count = 0;
    while (PopTouchSection(0, &count) != NULL)
        ;
}

static inline int clamp_canvas_x(int x)
{
    const int pad = PEN_WIDTH / 2;
    if (x < pad) return pad;
    if (x >= _width - pad) return _width - pad - 1;
    return x;
}

static inline int clamp_canvas_y(int y)
{
    const int min_y = canvas_draw_top() + PEN_WIDTH / 2 + 1;
    const int max_y = canvas_draw_bottom() - PEN_WIDTH / 2 - 2;
    if (y < min_y) return min_y;
    if (y > max_y) return max_y;
    return y;
}

void canvas_pointer_down(int x, int y)
{
    int fy = _height - TOOLBAR_HEIGHT;
    if (y < TITLEBAR_HEIGHT)
    {
        _titlebar_touch_active = true;
        _titlebar_touch_x = x;
        _titlebar_touch_y = y;
        _toolbar_touch_active = false;
        return;
    }
    _titlebar_touch_active = false;

    if (y >= fy)
    {
        _toolbar_touch_active = true;
        _toolbar_touch_x = x;
        return;
    }
    _toolbar_touch_active = false;

    if (y < canvas_draw_top()) return;

    ensure_current_page();
    StrokeList &current_strokes = _pages[_current_page];
    if (current_strokes.empty() || !_redo_strokes.empty())
        _toolbar_state_dirty = true;
    _redo_strokes.clear();

    discard_buffered_touch_samples();

    int cx = clamp_canvas_x(x);
    int cy = clamp_canvas_y(y);

    _drawing = true;
    current_strokes.push_back(Stroke());
    Stroke &st = current_strokes.back();
    st.reserve(64);
    Point p; p.x = (short)cx; p.y = (short)cy;
    st.push_back(p);

    const int pen_r = PEN_WIDTH / 2;
    const int cap = pen_r * 2 + 1;
    FillArea(cx - pen_r, cy - pen_r, cap, cap, COL_BLACK);
    const int pad = pen_r + 2;
    expand_dirty_rect(cx - pad, cy - pad, cx + pad + 1, cy + pad + 1);
    flush_dirty_rect();
}

void canvas_pointer_move(int x, int y)
{
    if (!_drawing) return;
    ensure_current_page();
    StrokeList &current_strokes = _pages[_current_page];
    if (current_strokes.empty()) return;

    Stroke &st = current_strokes.back();
    int top = canvas_draw_top();
    int bottom = canvas_draw_bottom();

    if (USE_TOUCH_SECTION_SMOOTHING)
    {
        static std::vector<Point> extra;
        extra.clear();
        unsigned int count = 0;
        iv_mtinfo_section *sec;
        while ((sec = PopTouchSection(0, &count)) != NULL)
        {
            iv_mtinfo &pt = (*sec)[0];
            if (pt.active)
            {
                Point p; p.x = (short)pt.x; p.y = (short)pt.y;
                extra.push_back(p);
            }
        }

        if (!extra.empty())
        {
            std::reverse(extra.begin(), extra.end());
            for (size_t i = 0; i < extra.size(); i++)
            {
                int px = extra[i].x;
                int py = extra[i].y;
                if (py < top || py >= bottom) continue;
                Point p; p.x = (short)clamp_canvas_x(px); p.y = (short)clamp_canvas_y(py);
                if (!st.empty() && st.back().x == p.x && st.back().y == p.y) continue;
                if (!st.empty())
                    draw_segment_and_mark_dirty(st.back(), p);
                st.push_back(p);
            }

            if (y >= top && y < bottom)
            {
                Point p; p.x = (short)clamp_canvas_x(x); p.y = (short)clamp_canvas_y(y);
                if (st.empty() || st.back().x != p.x || st.back().y != p.y)
                {
                    if (!st.empty())
                        draw_segment_and_mark_dirty(st.back(), p);
                    st.push_back(p);
                }
            }

            maybe_flush_live_ink();
            return;
        }
    }

    if (y < top || y >= bottom) return;

    Point p; p.x = (short)clamp_canvas_x(x); p.y = (short)clamp_canvas_y(y);
    if (!st.empty() && st.back().x == p.x && st.back().y == p.y) return;
    if (!st.empty())
        draw_segment_and_mark_dirty(st.back(), p);
    st.push_back(p);
    maybe_flush_live_ink();
}

void canvas_pointer_up(int x, int y)
{
    if (_titlebar_touch_active)
    {
        _titlebar_touch_active = false;
        if (y < TITLEBAR_HEIGHT + 24)
            handle_canvas_page_nav(_titlebar_touch_x, _titlebar_touch_y);
        return;
    }

    if (_toolbar_touch_active)
    {
        _toolbar_touch_active = false;
        int start_idx = canvas_toolbar_hit_index(_toolbar_touch_x, _height - 1);
        int end_idx = canvas_toolbar_hit_index(x, y);
        if (start_idx >= 0 && start_idx == end_idx)
            handle_canvas_toolbar_tap(_toolbar_touch_x);
        return;
    }

    if (_drawing)
    {
        _drawing = false;
        _dirty = true;
        flush_dirty_rect();
        if (_toolbar_state_dirty)
            SetWeakTimer("toolbar_refresh", deferred_toolbar_refresh_cb, 400);
    }
}
