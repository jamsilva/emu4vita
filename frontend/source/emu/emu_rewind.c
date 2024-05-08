#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>

#include <psp2/kernel/processmgr.h>

#include "gui/gui.h"
#include "emu.h"
#include "utils.h"
#include "config.h"

typedef enum RewindEventType
{
    TYPE_REWIND_EVENT_NONE,
    TYPE_REWIND_EVENT_SAVE,
    TYPE_REWIND_EVENT_LOAD,
} RewindEventType;

typedef struct RewindDiffMap
{
    size_t offset;
    size_t size;
} RewindDiffMap;

typedef struct RewindState
{
    void *diff_data;
    size_t diff_size;
    size_t diff_nmaps;
    RewindDiffMap *diff_maps;
    size_t state_size;
    void *parent_data;
    size_t parent_size;
    LinkedListEntry *entry;
} RewindState;

#define MICROS_PER_SECOND 1000000llu

static SceKernelLwMutexWork rewind_mutex = {0};
static SceUID rewind_thid = -1;
static LinkedList *rewind_list = NULL;
static uint64_t last_save_micros = 0;
static int rewind_okay = 0;
static int rewind_run = 0, rewind_pause = 0;
static int last_rewind_event = TYPE_REWIND_EVENT_NONE;

static void freeRewindEntryData(void *data)
{
    if (data)
    {
        RewindState *state = (RewindState *)data;

        if (state->diff_data)
            free(state->diff_data);

        if (state->diff_maps)
            free(state->diff_maps);

        if (state->parent_data) // 如果无其它条目在使用parent_data，释放parent_data
        {
            RewindState *prev_state = (RewindState *)LinkedListGetEntryData(LinkedListPrev(state->entry));
            RewindState *next_state = (RewindState *)LinkedListGetEntryData(LinkedListNext(state->entry));
            if ((!prev_state || prev_state->parent_data != state->parent_data) && (!next_state || next_state->parent_data != state->parent_data))
                free(state->parent_data);
        }

        free(state);
    }
}

static LinkedList *NewRewindList()
{
    LinkedList *list = NewLinkedList();
    if (!list)
        return NULL;

    LinkedListSetFreeEntryDataCallback(list, freeRewindEntryData);

    return list;
}

static RewindState *RewindCreateState(void *current_data, size_t current_size, void *parent_data, size_t parent_size)
{
    if (!current_data)
        return NULL;

    RewindState *state = (RewindState *)calloc(1, sizeof(RewindState));
    if (!state)
        return NULL;

    if (!parent_data)
        goto SAVE_FULL;

    state->state_size = current_size;
    state->parent_data = parent_data;
    state->parent_size = parent_size;

    uint64_t *current_data64 = (uint64_t *)current_data;
    uint64_t *parent_data64 = (uint64_t *)parent_data;
    size_t compare_size = MIN(current_size, parent_size);
    size_t compare_step = sizeof(uint64_t);
    size_t remaining_size = compare_size % compare_step;
    size_t main_size = compare_size - remaining_size;
    size_t remaining_offset = main_size;
    size_t max_diff_num = (parent_size / 10) / sizeof(uint64_t);
    size_t total_diff_num = 0;
    size_t max_diff_size = max_diff_num * sizeof(uint64_t);
    size_t total_diff_size = 0;
    size_t max_diff_nmaps = 1024;
    size_t total_diff_nmaps = 0;
    size_t diff_size = 0;
    size_t diff_offset = 0;

    state->diff_data = malloc(max_diff_size);
    if (!state->diff_data)
        goto SAVE_FULL;
    state->diff_maps = (RewindDiffMap *)malloc(max_diff_nmaps * sizeof(RewindDiffMap));
    if (!state->diff_maps)
        goto SAVE_FULL;
    uint64_t *diff_data64 = (uint64_t *)state->diff_data;
    RewindDiffMap *diff_maps = state->diff_maps;

    int i;
    for (i = 0; i < main_size / compare_step; i++)
    {
        if (current_data64[i] != parent_data64[i])
        {
            if (total_diff_num >= max_diff_num)
                goto SAVE_FULL;
            diff_data64[total_diff_num++] = current_data64[i];
            if (diff_size == 0)
                diff_offset = i * compare_step;
            diff_size += compare_step;
            total_diff_size += compare_step;
        }
        else
        {
            if (diff_size > 0)
            {
                if (total_diff_nmaps >= max_diff_nmaps)
                {
                    max_diff_nmaps += 1024; // 预分配不够时每次增加1024个进行realloc
                    diff_maps = (RewindDiffMap *)realloc(state->diff_maps, max_diff_nmaps * sizeof(RewindDiffMap));
                    if (!diff_maps)
                        goto SAVE_FULL;
                    else
                        state->diff_maps = diff_maps;
                }
                diff_maps[total_diff_nmaps].size = diff_size;
                diff_maps[total_diff_nmaps].offset = diff_offset;
                ++total_diff_nmaps;
                diff_size = 0;
            }
        }
    }

    // 如果当前存档大于父存档，复制多出的部分
    if (current_size > parent_size)
        remaining_size += (current_size - parent_size);

    if (total_diff_size + remaining_size > max_diff_size)
        goto SAVE_FULL;

    if (remaining_size > 0)
    {
        memcpy(state->diff_data + total_diff_size, current_data + remaining_offset, remaining_size);
        total_diff_size += remaining_size;
    }

    state->diff_size = total_diff_size;
    if (state->diff_size < max_diff_size) // realloc减少内存占用
    {
        max_diff_size = state->diff_size;
        diff_data64 = (uint64_t *)realloc(state->diff_data, max_diff_size);
        if (!diff_data64)
            goto SAVE_FULL;
        else
            state->diff_data = diff_data64;
    }

    // 如果 diff_size > 0 则 main_size 里有剩余未保存到映射表里
    if (diff_size > 0)
    {
        remaining_size += diff_size;    // 增加大小
        remaining_offset = diff_offset; // 回退偏移
    }

    if (remaining_size > 0)
    {
        if (total_diff_nmaps >= max_diff_nmaps)
        {
            max_diff_nmaps = total_diff_nmaps + 1;
            diff_maps = (RewindDiffMap *)realloc(state->diff_maps, max_diff_nmaps * sizeof(RewindDiffMap));
            if (!diff_maps)
                goto SAVE_FULL;
            else
                state->diff_maps = diff_maps;
        }
        diff_maps[total_diff_nmaps].size = remaining_size;
        diff_maps[total_diff_nmaps].offset = remaining_offset;
        ++total_diff_nmaps;
    }

    state->diff_nmaps = total_diff_nmaps;
    if (state->diff_nmaps < max_diff_nmaps) // realloc减少内存占用
    {
        max_diff_nmaps = state->diff_nmaps;
        diff_maps = (RewindDiffMap *)realloc(state->diff_maps, max_diff_nmaps * sizeof(RewindDiffMap));
        if (!diff_maps)
            goto SAVE_FULL;
        else
            state->diff_maps = diff_maps;
    }

    return state;

SAVE_FULL:
    if (state)
    {
        if (state->diff_data)
        {
            free(state->diff_data);
            state->diff_data = NULL;
        }
        if (state->diff_maps)
        {
            free(state->diff_maps);
            state->diff_maps = NULL;
        }
        state->state_size = current_size;
        state->parent_data = current_data;
        state->parent_size = current_size;
    }
    return state;
}

static int RewindGetStateData(RewindState *state, void **data, size_t *size)
{
    if (!state || !state->parent_data || !data || !size)
        return -1;

    if (!state->diff_data || !state->diff_maps) // 是个完整的存档
    {
        *data = state->parent_data;
        *size = state->parent_size;
        return 0;
    }

    size_t state_size = state->state_size;
    void *state_data = malloc(state_size);
    if (!state_data)
        return -1;

    // 先复制parent_data
    memcpy(state_data, state->parent_data, MIN(state_size, state->parent_size));

    // 覆盖有差异的数据块
    size_t offset = 0;
    RewindDiffMap *map;
    int i;
    for (i = 0; i < state->diff_nmaps; i++)
    {
        map = &state->diff_maps[i];
        memcpy(state_data + map->offset, state->diff_data + offset, map->size);
        offset += map->size;
    }

    *data = state_data;
    *size = state_size;

    return 0;
}

static int RewindSaveState()
{
    int ret = 0;
    RewindState *state = NULL;
    void *state_data = NULL;
    size_t state_size = 0;

    if (!rewind_okay)
        goto FAILED;

    Emu_LockRunGameMutex();

    state_size = retro_serialize_size();
    if (state_size == 0)
        goto FAILED_UNLOCK;

    state_data = malloc(state_size);
    if (!state_data)
    {
        GUI_ShowToast("[REWIND] Failed to malloc state data, please try to reduce the max rewind count!", 2); // 无法分配内存
        while (!state_data && LinkedListGetLength(rewind_list) > 0)
        {
            LinkedListEntry *head = LinkedListHead(rewind_list);
            LinkedListRemove(rewind_list, head); // 释放旧存档
            state_data = malloc(state_size);
        }
        if (!state_data)
            goto FAILED_UNLOCK;
    }
    if (!retro_serialize(state_data, state_size))
        goto FAILED_UNLOCK;

    Emu_UnlockRunGameMutex();

    void *parent_data = NULL;
    size_t parent_size = 0;

    LinkedListEntry *tail = LinkedListTail(rewind_list);
    RewindState *tail_state = (RewindState *)LinkedListGetEntryData(tail);
    if (tail_state)
    {
        parent_data = tail_state->parent_data;
        parent_size = tail_state->parent_size;
    }

    state = RewindCreateState(state_data, state_size, parent_data, parent_size);
    if (!state)
        goto FAILED;

    // 存档已满，删除最早的存档
    while (LinkedListGetLength(rewind_list) >= misc_config.rewind_max_count)
    {
        LinkedListEntry *head = LinkedListHead(rewind_list);
        LinkedListRemove(rewind_list, head);
    }
    state->entry = LinkedListAdd(rewind_list, state);

    last_rewind_event = TYPE_REWIND_EVENT_SAVE;
    last_save_micros = sceKernelGetProcessTimeWide();

END:
    if (state_data && (!state || state->parent_data != state_data))
        free(state_data);
    return ret;

FAILED_UNLOCK:
    Emu_UnlockRunGameMutex();
FAILED:
    ret = -1;
    goto END;
}

static int RewindLoadState()
{
    int ret = 0;
    RewindState *state = NULL;
    void *state_data = NULL;
    size_t state_size = 0;

    if (!rewind_okay)
        goto FAILED;

    LinkedListEntry *entry = LinkedListTail(rewind_list);
    if (!entry)
        goto END;

    if (last_rewind_event == TYPE_REWIND_EVENT_LOAD)
    {
        // 如果是连续回退读取存档，且在当前存档前面还有存档，则删除当前存档，读取前面的存档
        LinkedListEntry *prev = LinkedListPrev(entry);
        if (prev)
        {
            LinkedListRemove(rewind_list, entry);
            entry = prev;
        }
    }

    state = (RewindState *)LinkedListGetEntryData(entry);
    if (!state)
        goto FAILED;

    if (RewindGetStateData(state, &state_data, &state_size) < 0)
        goto FAILED;

    if (!retro_unserialize(state_data, state_size))
        goto FAILED;

    last_rewind_event = TYPE_REWIND_EVENT_LOAD;
    last_save_micros = sceKernelGetProcessTimeWide();

END:
    if (state_data && (!state || state->parent_data != state_data))
        free(state_data);
    return ret;

FAILED:
    ret = -1;
    goto END;
}

static int RewindThreadEntry(SceSize args, void *argp)
{
    APP_LOG("[REWIND] Rewind thread start run.\n");
    last_save_micros = sceKernelGetProcessTimeWide();

    while (rewind_run)
    {
        sceKernelLockLwMutex(&rewind_mutex, 1, NULL);

        if (rewind_pause || !misc_config.enable_rewind)
        {
            sceKernelUnlockLwMutex(&rewind_mutex, 1);
            sceKernelDelayThread(1000);
            last_save_micros += 1000; // last_save_micros跟随休眠时间增加以对应正确的rewind_interval_micros
            continue;
        }

        uint64_t cur_micros = sceKernelGetProcessTimeWide();
        uint64_t rewind_interval_micros = (uint64_t)misc_config.rewind_interval_time * MICROS_PER_SECOND;
        uint64_t cur_interval_micros = cur_micros - last_save_micros;
        if (cur_interval_micros < rewind_interval_micros)
        {
            sceKernelUnlockLwMutex(&rewind_mutex, 1);
            // 不休眠全部时间差，最大只休眠1000，continue重新判断。因为休眠时有可能会打开菜单，如此会造成真实的游戏运行间隔时间出现错误
            uint64_t delay_micros = MIN(rewind_interval_micros - cur_interval_micros, 1000);
            sceKernelDelayThread(delay_micros);
            continue;
        }

        RewindSaveState();
        sceKernelUnlockLwMutex(&rewind_mutex, 1);
    }

    APP_LOG("[REWIND] Rewind thread stop run.\n");
    sceKernelExitThread(0);
    return 0;
}

static int startRewindThread()
{
    int ret = 0;

    if (rewind_thid < 0)
        ret = rewind_thid = sceKernelCreateThread("emu_rewind_thread", RewindThreadEntry, 0x10000100, 0x40000, 0, 0, NULL);
    if (rewind_thid >= 0)
    {
        rewind_run = 1;
        ret = sceKernelStartThread(rewind_thid, 0, NULL);
        if (ret < 0)
        {
            rewind_run = 0;
            sceKernelDeleteThread(rewind_thid);
            rewind_thid = -1;
        }
    }

    return ret;
}

static int finishRewindThread()
{
    rewind_run = 0;
    if (rewind_thid >= 0)
    {
        sceKernelWaitThreadEnd(rewind_thid, NULL, NULL);
        sceKernelDeleteThread(rewind_thid);
        rewind_thid = -1;
    }

    return 0;
}

void Emu_PauseRewind()
{
    if (Emu_IsGameExiting())
    {
        // 防止死锁，线程里有用到LockRunGameMutex，需确保线程处于暂停状态从而不会调用LockRunGameMutex造成死锁
        sceKernelLockLwMutex(&rewind_mutex, 1, NULL);
        rewind_pause = 1;
        sceKernelUnlockLwMutex(&rewind_mutex, 1);
    }
    else
    {
        rewind_pause = 1;
    }
}

void Emu_ResumeRewind()
{
    rewind_pause = 0;
}

int Emu_RewindGame()
{
    int ret = 0;

    if (rewind_okay && misc_config.enable_rewind)
    {
        sceKernelLockLwMutex(&rewind_mutex, 1, NULL);
        ret = RewindLoadState();
        sceKernelUnlockLwMutex(&rewind_mutex, 1);
    }

    return ret;
}

int Emu_InitRewind()
{
    if (rewind_okay)
        Emu_DeinitRewind();

    if (!misc_config.enable_rewind)
        return 0;

    APP_LOG("[REWIND] Rewind init...\n");

    rewind_list = NewRewindList();
    if (!rewind_list)
        goto FAILED;

    sceKernelCreateLwMutex(&rewind_mutex, "emu_rewind_mutex", 2, 0, NULL);

    last_rewind_event = TYPE_REWIND_EVENT_NONE;
    rewind_pause = 1;
    if (startRewindThread() < 0)
        goto FAILED_DEINIT;

    rewind_okay = 1;
    APP_LOG("[REWIND] Rewind init OK!\n");
    return 0;

FAILED_DEINIT:
    Emu_DeinitRewind();
FAILED:
    APP_LOG("[REWIND] Rewind init failed!\n");
    return -1;
}

int Emu_DeinitRewind()
{
    APP_LOG("[REWIND] Rewind deinit...\n");

    rewind_okay = 0;
    finishRewindThread();
    sceKernelDeleteLwMutex(&rewind_mutex);
    LinkedListDestroy(rewind_list);
    rewind_list = NULL;

    APP_LOG("[REWIND] Rewind deinit OK!\n");

    return 0;
}
