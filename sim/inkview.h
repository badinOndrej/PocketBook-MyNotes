#ifndef SIM_INKVIEW_H
#define SIM_INKVIEW_H

#include <stddef.h>

#define FLASHDIR "./sim_data"

#define BLACK 0x000000
#define DGRAY 0x555555
#define LGRAY 0xAAAAAA
#define WHITE 0xFFFFFF

#define ALIGN_LEFT    1
#define ALIGN_CENTER  2
#define ALIGN_RIGHT   4
#define ALIGN_FIT     8
#define VALIGN_TOP    16
#define VALIGN_MIDDLE 32
#define VALIGN_BOTTOM 64
#define DOTS          512

#define PANEL_DISABLED 0

#define ICON_INFORMATION 1
#define ICON_QUESTION    2
#define ICON_WARNING     3
#define ICON_ERROR       4

#define KBD_NORMAL     0
#define KBD_FIRSTUPPER 1

#define EVT_INIT        1
#define EVT_EXIT        2
#define EVT_KEYPRESS    3
#define EVT_POINTERDOWN 4
#define EVT_POINTERMOVE 5
#define EVT_POINTERUP   6
#define EVT_POINTERLONG 7

#define IV_KEY_PREV  10
#define IV_KEY_PREV2 11
#define IV_KEY_NEXT  12
#define IV_KEY_NEXT2 13
#define HWKEY_PREV   14

typedef struct ifont_s ifont;

typedef struct ibitmap_s {
    int width;
    int height;
    int depth;
    int scanline;
    unsigned char data[1];
} ibitmap;

typedef struct icanvas_s {
    int width;
    int height;
    int scanline;
    int depth;
    int clipx1, clipy1, clipx2, clipy2;
    unsigned char *addr;
} icanvas;

typedef struct iv_mtinfo_s {
    int active;
    int x;
    int y;
    int pressure;
} iv_mtinfo;

typedef iv_mtinfo iv_mtinfo_section[10];

typedef int (*iv_handler)(int type, int par1, int par2);
typedef void (*iv_keyboardhandler)(char *text);
typedef void (*iv_timerproc)(void);

#ifdef __cplusplus
extern "C" {
#endif

void InkViewMain(iv_handler h);
int ScreenWidth(void);
int ScreenHeight(void);
void SetPanelType(int type);
void ClearScreen(void);
void FullUpdate(void);
void PartialUpdate(int x, int y, int w, int h);
void DynamicUpdateA2(int x, int y, int w, int h);
void CloseApp(void);

ifont *OpenFont(const char *name, int size, int aa);
void CloseFont(ifont *f);
void SetFont(ifont *f, int color);

void FillArea(int x, int y, int w, int h, int color);
void DrawRect(int x, int y, int w, int h, int color);
void DrawLine(int x1, int y1, int x2, int y2, int color);
void DrawLineEx(int x1, int y1, int x2, int y2, int color, int step);
void DrawCircle(int x0, int y0, int r, int color);
char *DrawTextRect(int x, int y, int w, int h, const char *s, int flags);

ibitmap *NewBitmap(int w, int h);
ibitmap *NewBitmap24(int w, int h);
void DrawBitmap(int x, int y, const ibitmap *b);
void DrawBitmapArea(int x, int y, const ibitmap *b, int bx, int by, int bw, int bh);
icanvas *GetCanvas(void);
void SetCanvas(icanvas *c);

int SavePNG(const char *path, const ibitmap *b);
ibitmap *LoadPNG(const char *path, int dither);
int base64_encode(const unsigned char *in, int len, char *out);

void Message(int icon, const char *title, const char *text, int timeout);
int DialogSynchro(int icon, const char *title, const char *text, const char *b1, const char *b2, const char *b3);
void OpenKeyboard(const char *title, char *buffer, int maxlen, int flags, iv_keyboardhandler cb);
void SetWeakTimer(const char *name, iv_timerproc proc, int ms);
iv_mtinfo_section *PopTouchSection(int id, unsigned int *count);

int iv_mkdir(const char *path, int mode);
void iv_buildpath(const char *path);
int iv_access(const char *path, int mode);
int iv_unlink(const char *path);

#ifdef __cplusplus
}
#endif

#endif // SIM_INKVIEW_H
