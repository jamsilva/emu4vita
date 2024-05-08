#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>

#include <psp2/kernel/processmgr.h>
#include <vita2d.h>

#include "gui_lib.h"
#include "file.h"
#include "config.h"
#include "utils.h"

typedef struct GUI_Font
{
    vita2d_pvf *font;
    int font_size;
    int line_space;
    int line_height;
} GUI_Font;

#define DEFAULT_FONT_SIZE 20
#define DEFAULT_LINE_SPACE 2

static GUI_Font *gui_font = NULL;

int GUI_InitFont()
{
    gui_font = calloc(1, sizeof(GUI_Font));
    if (!gui_font)
        goto FAILED;

    gui_font->font_size = DEFAULT_FONT_SIZE;

    gui_font->font = vita2d_load_pvf_file(FONT_TTF_PATH, gui_font->font_size);
    if (!gui_font->font)
        gui_font->font = vita2d_load_default_pvf(gui_font->font_size);
    if (!gui_font->font)
        goto FAILED;

    GUI_SetLineSpace(DEFAULT_LINE_SPACE);
    gui_font->line_height = vita2d_pvf_get_lineheight(gui_font->font);

    return 0;

FAILED:
    APP_LOG("[GUI] Font init failed!\n");
    sceKernelExitProcess(0);
    return -1;
}

void GUI_DeinitFont()
{
    if (gui_font->font)
    {
        vita2d_free_pvf(gui_font->font);
        gui_font->font = NULL;
    }
}

int GUI_SetFontSize(int size)
{
    if (gui_font->font_size != size)
    {
        vita2d_pvf_set_fontsize(gui_font->font, size);
        gui_font->font_size = size;
        gui_font->line_height = vita2d_pvf_get_lineheight(gui_font->font);
    }
    return 0;
}

int GUI_SetLineSpace(int space)
{
    gui_font->line_space = space;
    vita2d_pvf_set_linespace(gui_font->font, space);
    return 0;
}

int GUI_GetFontSize()
{
    return gui_font->font_size;
}

int GUI_GetLineSpace()
{
    return gui_font->line_space;
}

int GUI_GetLineHeight()
{
    return gui_font->line_height;
}

int GUI_DrawText(int x, int y, unsigned int color, const char *text)
{
    return vita2d_pvf_draw_text(gui_font->font, x, y, color, text);
}

int GUI_DrawTextf(int x, int y, unsigned int color, const char *text, ...)
{
    char buf[1024];
    va_list argptr;
    va_start(argptr, text);
    vsnprintf(buf, sizeof(buf), text, argptr);
    va_end(argptr);

    return GUI_DrawText(x, y, color, buf);
}

int GUI_GetTextWidth(const char *text)
{
    return vita2d_pvf_text_width(gui_font->font, text);
}

int GUI_GetTextHeight(const char *text)
{
    return vita2d_pvf_text_height(gui_font->font, text);
}

void vita2d_draw_empty_rectangle(float x, float y, float w, float h, float size, unsigned int color)
{
    int x2 = x + w;
    int y2 = y + h;
    vita2d_draw_rectangle(x, y, size, h - size, color);
    vita2d_draw_rectangle(x + size, y, w - size, size, color);
    vita2d_draw_rectangle(x2 - size, y + size, size, h - size, color);
    vita2d_draw_rectangle(x, y2 - size, w - size, size, color);
}

void GUI_StartDrawing()
{
    vita2d_start_drawing();
    vita2d_clear_screen();
}

void GUI_EndDrawing()
{
    vita2d_end_drawing();
    // vita2d_common_dialog_update();
}

void GUI_RenderPresent()
{
    vita2d_swap_buffers();
}

int GUI_InitLib()
{
    vita2d_init();
    vita2d_set_vblank_wait(1);
    GUI_InitFont();
    return 0;
}

int GUI_DeinitLib()
{
    vita2d_fini();
    GUI_DeinitFont();
    return 0;
}
