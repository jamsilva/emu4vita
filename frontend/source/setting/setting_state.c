#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <psp2/kernel/threadmgr.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>

#include "activity/activities.h"
#include "emu/emu.h"
#include "gui/gui.h"
#include "setting.h"
#include "setting_window.h"
#include "utils.h"
#include "config.h"
#include "lang.h"
#include "app.h"

#define STATE_LISTVIEW_PADDING 8

#define STATE_ITEMVIEW_PADDING 6
#define STATE_ITEMVIEW_MARGIN STATE_LISTVIEW_PADDING

#define OPTION_LINE_SPACE 3

#define STATE_PREVIEW_HEIGHT ((GUI_GetLineHeight() + OPTION_LINE_SPACE) * 4 - OPTION_LINE_SPACE)
#define STATE_PREVIEW_WIDTH(h) (h * 4.0f / 3.0f)

#define STATE_ITEMVIEW_COLOR_DEF_BG COLOR_ALPHA(COLOR_DARKGRAY, 0xAF)
#define STATE_ITEMVIEW_COLOR_FOCUS_BG GUI_DEF_COLOR_FOCUS

#define N_STATE_ENTRIES 30
#define N_STATE_COUNTS_PER_LINE 2

#define STATE_INFO_MARGIN_L 6
#define STATE_INFO_LINE_SPACE 3

#define STATE_PREVIEW_COLOR_BG COLOR_ALPHA(COLOR_GRAY, 0xAF)

typedef struct
{
    int exist;
    GUI_Texture *tex;
    SceOff size;
    SceDateTime time;
} StateEntry;

typedef struct
{
    int name;
    int enable;
} StateMenuItem;

static StateMenuItem state_menu[] = {
    {LANG_STATE_LOAD_STATE, 1},
    {LANG_STATE_SAVE_STATE, 1},
    {LANG_STATE_DELETE_STATE, 1},
    {LANG_CANCEL, 1},
};
#define N_MENU_ITEMS (sizeof(state_menu) / sizeof(StateMenuItem))

static StateEntry state_list[N_STATE_ENTRIES] = {0};
static SceUID state_thid = -1;
static int state_finish = 0;

static int listview_x = 0;
static int listview_y = 0;
static int listview_w = 0;
static int listview_h = 0;
static int listview_wrap_h = 0;
static int listview_current_y = 0;
static int listview_target_y = 0;
static int listview_scroll_step = 0;
static int itemview_w = 0;
static int itemview_h = 0;
static unsigned int preview_w = 0;
static unsigned int preview_h = 0;

static int state_list_pos = 0;
static int menu_open = 0;
static int state_menu_pos = 0;

static void updateContentView()
{
    SettingWindow_GetMenuLayoutPosition(&listview_x, &listview_y);
    SettingWindow_GetMenuAvailableSize(&listview_w, &listview_h);
    Setting_GetStatePreviewSize(&preview_w, &preview_h);

    int n_lines = (N_STATE_ENTRIES + N_STATE_COUNTS_PER_LINE - 1) / N_STATE_COUNTS_PER_LINE;
    int itemviews_w = listview_w - STATE_LISTVIEW_PADDING * 2;
    itemview_w = (itemviews_w - STATE_ITEMVIEW_MARGIN * (N_STATE_COUNTS_PER_LINE - 1)) / N_STATE_COUNTS_PER_LINE;
    itemview_h = preview_h + STATE_ITEMVIEW_PADDING * 2;

    int itemview_y_space = itemview_h + STATE_ITEMVIEW_MARGIN;
    int itemviews_wrap_h = itemview_y_space * n_lines - STATE_ITEMVIEW_MARGIN;
    listview_wrap_h = itemviews_wrap_h + STATE_LISTVIEW_PADDING * 2;
}

static void updateCurrentScroll()
{
    if (listview_current_y != listview_target_y)
    {
        int scroll_y = listview_current_y;
        if (scroll_y < listview_target_y)
        {
            scroll_y += listview_scroll_step;
            if (scroll_y > listview_target_y)
                scroll_y = listview_target_y;
        }
        else if (scroll_y > listview_target_y)
        {
            scroll_y -= listview_scroll_step;
            if (scroll_y < listview_target_y)
                scroll_y = listview_target_y;
        }
        listview_current_y = scroll_y;
    }
}

static void updateTargetSrcoll()
{
    int itemviews_h = listview_h - STATE_LISTVIEW_PADDING * 2;
    int itemviews_wrap_h = listview_wrap_h - STATE_LISTVIEW_PADDING * 2;
    int itemview_y_space = itemview_h + STATE_ITEMVIEW_MARGIN;
    int scroll_y = 0 - (state_list_pos / N_STATE_COUNTS_PER_LINE) * itemview_y_space;
    scroll_y += (itemviews_h - itemview_h) / 2;

    int max_scroll_y = 0;
    int min_scroll_y = MIN(itemviews_h - itemviews_wrap_h, 0);

    if (scroll_y < min_scroll_y)
        scroll_y = min_scroll_y;
    if (scroll_y > max_scroll_y)
        scroll_y = max_scroll_y;

    if (listview_target_y != scroll_y)
    {
        listview_target_y = scroll_y;
        listview_scroll_step = (listview_target_y - listview_current_y) / 10;
        if (listview_scroll_step < 0)
            listview_scroll_step = 0 - listview_scroll_step;
        if (listview_scroll_step < 1)
            listview_scroll_step = 1;
    }
}

static void moveStateListPos(int type)
{
    int pos = state_list_pos;

    if ((type == TYPE_MOVE_UP))
    {
        if (pos >= N_STATE_COUNTS_PER_LINE)
            pos -= N_STATE_COUNTS_PER_LINE;
    }
    else if ((type == TYPE_MOVE_DOWN))
    {
        if (pos < N_STATE_ENTRIES - N_STATE_COUNTS_PER_LINE)
            pos += N_STATE_COUNTS_PER_LINE;
    }
    else if (type == TYPE_MOVE_LEFT)
    {
        if (pos > 0)
            pos--;
    }
    else if (type == TYPE_MOVE_RIGHT)
    {
        if (pos < N_STATE_ENTRIES - 1)
            pos++;
    }

    if (pos > N_STATE_ENTRIES - 1)
        pos = N_STATE_ENTRIES - 1;
    if (pos < 0)
        pos = 0;

    if (state_list_pos != pos)
    {
        state_list_pos = pos;
        updateTargetSrcoll();
    }
}

static void cleanStateEntry(int num)
{
    if (num < 0 || num >= N_STATE_ENTRIES)
        return;

    if (state_list[num].exist)
    {
        GUI_LockDrawMutex();
        state_list[num].exist = 0;
        if (state_list[num].tex)
        {
            GUI_DestroyTexture(state_list[num].tex);
            state_list[num].tex = NULL;
        }
        GUI_UnlockDrawMutex();
    }
}

static void cleanStateList()
{
    GUI_LockDrawMutex();
    int i;
    for (i = 0; i < N_STATE_ENTRIES; i++)
    {
        if (state_list[i].exist)
        {
            state_list[i].exist = 0;
            if (state_list[i].tex)
            {
                GUI_DestroyTexture(state_list[i].tex);
                state_list[i].tex = NULL;
            }
        }
    }
    GUI_UnlockDrawMutex();
}

static int refreshStateEntry(int num)
{
    char path[MAX_PATH_LENGTH];

    if (num < 0 || num >= N_STATE_ENTRIES)
        return 0;

    cleanStateEntry(num);

    // Get preview
    state_list[num].tex = Emu_GetStatePreviewTexture(num);

    MakeSavestateDataPath(path, num);
    SceIoStat stat;
    memset(&stat, 0, sizeof(SceIoStat));
    if (sceIoGetstat(path, &stat) < 0)
        goto FAILED;

    state_list[num].size = stat.st_size;
    state_list[num].time = stat.st_mtime;
    state_list[num].exist = 1;
    return 1;

FAILED:
    state_list[num].exist = 0;
    if (state_list[num].tex)
    {
        GUI_DestroyTexture(state_list[num].tex);
        state_list[num].tex = NULL;
    }
    return 0;
}

static void openStateMenu()
{
    menu_open = 1;
    state_menu_pos = 0;

    if (state_list[state_list_pos].exist)
    {
        state_menu[0].enable = 1;
        state_menu[2].enable = 1;
    }
    else
    {
        state_menu[0].enable = 0;
        state_menu[2].enable = 0;
    }

    if (Emu_IsGameLoaded())
        state_menu[1].enable = 1;
    else
        state_menu[1].enable = 0;

    int i;
    for (i = 0; i < N_MENU_ITEMS; i++)
    {
        if (state_menu[i].enable)
        {
            state_menu_pos = i;
            break;
        }
    }
}

int Setting_LoadState(int num)
{
    if (!Emu_IsGameLoaded())
    {
        EmuGameInfo info;
        MakeCurrentGamePath(info.path);
        info.state_num = num;
        return Emu_StartGame(&info);
    }

    Emu_SetGameEventAction(EMU_GAME_EVENT_ACTION_LOAD_STATE);
    Emu_WaitGameEventDone();
    Emu_CleanAudio();
    return 0;
}

int Setting_SaveState(int num)
{
    if (!Emu_IsGameLoaded())
        return -1;

    Emu_SetGameEventAction(EMU_GAME_EVENT_ACTION_SAVE_STATE);
    Emu_WaitGameEventDone();
    refreshStateEntry(state_list_pos);
    return 0;
}

int Setting_DeleteState(int num)
{
    Emu_DeleteState(num);
    cleanStateEntry(num);
    return 0;
}

void Setting_DrawState()
{
    updateCurrentScroll();

    GUI_SetClipping(listview_x, listview_y, listview_w, listview_h);

    int itemviews_sx = listview_x + STATE_LISTVIEW_PADDING;
    int itemviews_sy = listview_y + STATE_LISTVIEW_PADDING;
    int itemviews_w = listview_w - STATE_LISTVIEW_PADDING * 2;
    int itemviews_h = listview_h - STATE_LISTVIEW_PADDING * 2;
    int itemviews_wrap_h = listview_wrap_h - STATE_LISTVIEW_PADDING * 2;
    int itemviews_dx = itemviews_sx + itemviews_w;
    int itemviews_dy = itemviews_sy + itemviews_h;
    int itemview_x_space = itemview_w + STATE_ITEMVIEW_MARGIN;
    int itemview_y_space = itemview_h + STATE_ITEMVIEW_MARGIN;

    int itemview_x = itemviews_sx;
    int itemview_y = itemviews_sy + listview_current_y;

    GUI_SetClipping(itemviews_sx, itemviews_sy, itemviews_w, itemviews_h);

    int i;
    for (i = 0; i < N_STATE_ENTRIES; i++)
    {
        if (itemview_y + itemview_h <= itemviews_sy)
            goto NEXT;
        if (itemview_x >= itemviews_dx)
            goto NEXT;
        if (itemview_y >= itemviews_dy)
            break;

        uint32_t color = (i == state_list_pos) ? STATE_ITEMVIEW_COLOR_FOCUS_BG : STATE_ITEMVIEW_COLOR_DEF_BG;
        GUI_DrawFillRectangle(itemview_x, itemview_y, itemview_w, itemview_h, color);

        int preview_x = itemview_x + STATE_ITEMVIEW_PADDING;
        int preview_y = itemview_y + STATE_ITEMVIEW_PADDING;
        int info_sx = preview_x + preview_w + STATE_INFO_MARGIN_L;
        int info_sy = preview_y + preview_h - GUI_GetLineHeight();

        if (state_list[i].exist)
        {
            // Preview
            if (state_list[i].tex)
            {
                int tex_width = GUI_GetTextureWidth(state_list[i].tex);
                int tex_height = GUI_GetTextureHeight(state_list[i].tex);
                float x_scale = (float)preview_w / tex_width;
                float y_scale = (float)preview_h / tex_height;
                GUI_DrawTextureScale(state_list[i].tex, preview_x, preview_y, x_scale, y_scale);
            }

            // Date & time
            char date_string[24];
            GetDateString(date_string, system_date_format, &state_list[i].time);
            char time_string[16];
            GetTimeString(time_string, system_time_format, &state_list[i].time);
            GUI_DrawTextf(info_sx, info_sy, COLOR_LITEGRAY, "%s %s", date_string, time_string);
            info_sy -= (GUI_GetLineHeight() + STATE_INFO_LINE_SPACE);
            GUI_DrawTextf(info_sx, info_sy, COLOR_LITEGRAY, "%s %d", cur_lang[LANG_STATE_EXISTENT_STATE], i);
        }
        else
        {
            // Empty
            GUI_DrawFillRectangle(preview_x, preview_y, preview_w, preview_h, STATE_PREVIEW_COLOR_BG);
            GUI_DrawTextf(info_sx, info_sy, COLOR_LITEGRAY, "%s %d", cur_lang[LANG_STATE_EMPTY_STATE], i);
        }

        // If open menu
        if (menu_open && i == state_list_pos)
        {
            int j;
            int menu_dx = itemview_x + itemview_w - STATE_ITEMVIEW_PADDING;
            int menu_sy = itemview_y + STATE_ITEMVIEW_PADDING;
            for (j = 0; j < N_MENU_ITEMS; j++)
            {
                if (state_menu[j].enable)
                {
                    uint32_t color = (j == state_menu_pos) ? COLOR_GREEN : COLOR_WHITE;
                    char *name = cur_lang[state_menu[j].name];
                    GUI_DrawTextf(menu_dx - GUI_GetTextWidth(name), menu_sy, color, name);
                    menu_sy += (GUI_GetLineHeight() + OPTION_LINE_SPACE);
                }
            }
        }

    NEXT:
        if ((i + 1) % N_STATE_COUNTS_PER_LINE == 0) // Next line
        {
            itemview_x = itemviews_sx;
            itemview_y += itemview_y_space;
        }
        else
        {
            itemview_x += itemview_x_space;
        }
    }

    GUI_UnsetClipping();

    // Draw scrollbar
    int track_x = listview_x + listview_w - GUI_DEF_SCROLLBAR_SIZE;
    int track_y = listview_y;
    int track_h = listview_h;
    int max_len = itemviews_wrap_h;
    int draw_len = itemviews_h;
    int scroll_len = 0 - listview_current_y;
    GUI_DrawVerticalScrollbar(track_x, track_y, track_h, max_len, draw_len, scroll_len, 0);

    GUI_UnsetClipping();
}

static void ctrlStateList()
{
    if (hold_pad[PAD_UP] || hold_pad[PAD_LEFT_ANALOG_UP])
    {
        moveStateListPos(TYPE_MOVE_UP);
    }
    else if (hold_pad[PAD_DOWN] || hold_pad[PAD_LEFT_ANALOG_DOWN])
    {
        moveStateListPos(TYPE_MOVE_DOWN);
    }
    else if (hold_pad[PAD_LEFT] || hold_pad[PAD_LEFT_ANALOG_LEFT])
    {
        moveStateListPos(TYPE_MOVE_LEFT);
    }
    else if (hold_pad[PAD_RIGHT] || hold_pad[PAD_LEFT_ANALOG_RIGHT])
    {
        moveStateListPos(TYPE_MOVE_RIGHT);
    }
    else if (released_pad[PAD_ENTER])
    {
        openStateMenu();
    }
    else if (released_pad[PAD_CANCEL])
    {
        Setting_CloseMenu();
    }
}

static void ctrlStateMenu()
{
    if (hold_pad[PAD_UP] || hold_pad[PAD_LEFT_ANALOG_UP])
    {
        int i;
        for (i = state_menu_pos - 1; i >= 0; i--)
        {
            if (state_menu[i].enable)
            {
                state_menu_pos = i;
                break;
            }
        }
    }
    else if (hold_pad[PAD_DOWN] || hold_pad[PAD_LEFT_ANALOG_DOWN])
    {
        int i;
        for (i = state_menu_pos + 1; i < N_MENU_ITEMS; i++)
        {
            if (state_menu[i].enable)
            {
                state_menu_pos = i;
                break;
            }
        }
    }
    else if (released_pad[PAD_ENTER])
    {
        switch (state_menu_pos)
        {
        case 0:
        {
            menu_open = 0;
            Setting_LoadState(state_list_pos);
            Setting_CloseMenu();
            break;
        }
        case 1:
        {
            menu_open = 0;
            Setting_SaveState(state_list_pos);
            break;
        }
        case 2:
        {
            menu_open = 0;
            Setting_DeleteState(state_list_pos);
            break;
        }
        case 3:
        {
            menu_open = 0;
            break;
        }
        }
    }
    else if (released_pad[PAD_CANCEL])
    {
        menu_open = 0;
    }
}

void Setting_CtrlState()
{
    if (menu_open)
        ctrlStateMenu();
    else
        ctrlStateList();
}

static int StateThreadEntry(SceSize args, void *argp)
{
    char dir_path[MAX_PATH_LENGTH];

    MakeSavestateDir(dir_path);

    SceUID dfd = sceIoDopen(dir_path);
    if (dfd >= 0)
    {
        int res = 0;

        do
        {
            SceIoDirent dir;
            memset(&dir, 0, sizeof(SceIoDirent));

            res = sceIoDread(dfd, &dir);
            if (res > 0)
            {
                char *ext = strrchr(dir.d_name, '.');
                if (ext++ && strcmp(ext, "data") == 0 && strncmp(dir.d_name, "state-", 6) == 0)
                {
                    char num_str[3];
                    num_str[0] = dir.d_name[6];
                    num_str[1] = dir.d_name[7];
                    num_str[2] = '\0';

                    if (num_str[0] >= '0' && num_str[0] <= '9' &&
                        num_str[1] >= '0' && num_str[1] <= '9')
                    {
                        int num = strtol(num_str, 0, 10);
                        refreshStateEntry(num);
                    }
                }
            }
        } while (res > 0 && !state_finish);

        sceIoDclose(dfd);
    }

    state_thid = -1;
    sceKernelExitDeleteThread(0);
    return 0;
}

static int startStateThread()
{
    int ret = 0;

    if (state_thid < 0)
        ret = state_thid = sceKernelCreateThread("setting_state_thread", StateThreadEntry, 0x10000100, 0x40000, 0, 0, NULL);
    if (state_thid >= 0)
    {
        state_finish = 0;
        ret = sceKernelStartThread(state_thid, 0, NULL);
    }

    return ret;
}

static void finishStateThread()
{
    state_finish = 1;
    if (state_thid >= 0)
    {
        sceKernelWaitThreadEnd(state_thid, NULL, NULL);
        sceKernelDeleteThread(state_thid);
        state_thid = -1;
    }
}

int Setting_InitState()
{
    menu_open = 0;
    updateContentView();
    moveStateListPos(TYPE_MOVE_NONE);
    updateTargetSrcoll();
    listview_current_y = listview_target_y;
    startStateThread();

    return 0;
}

int Setting_DeinitState()
{
    finishStateThread();
    cleanStateList();

    return 0;
}

int Setting_GetStatePreviewSize(unsigned int *width, unsigned int *height)
{
    unsigned int h = STATE_PREVIEW_HEIGHT;
    if (height)
        *height = h;
    if (width)
        *width = STATE_PREVIEW_WIDTH(h);
    return 0;
}

void Setting_SetStateSelectId(int id)
{
    state_list_pos = id;
}

int Setting_GetStateSelectId()
{
    return state_list_pos;
}
