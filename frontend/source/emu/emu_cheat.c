#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>

#include <psp2/kernel/processmgr.h>

#include "activity/activity.h"
#include "list/cheat_list.h"
#include "setting/setting.h"
#include "emu/emu.h"
#include "config.h"
#include "utils.h"

enum cheat_handler_type
{
    CHEAT_HANDLER_TYPE_EMU = 0,
    CHEAT_HANDLER_TYPE_RETRO,
    CHEAT_HANDLER_TYPE_END
};

enum cheat_type
{
    CHEAT_TYPE_DISABLED = 0,
    CHEAT_TYPE_SET_TO_VALUE,
    CHEAT_TYPE_INCREASE_VALUE,
    CHEAT_TYPE_DECREASE_VALUE,
    CHEAT_TYPE_RUN_NEXT_IF_EQ,
    CHEAT_TYPE_RUN_NEXT_IF_NEQ,
    CHEAT_TYPE_RUN_NEXT_IF_LT,
    CHEAT_TYPE_RUN_NEXT_IF_GT
};

enum cheat_rumble_type
{
    RUMBLE_TYPE_DISABLED = 0,
    RUMBLE_TYPE_CHANGES,
    RUMBLE_TYPE_DOES_NOT_CHANGE,
    RUMBLE_TYPE_INCREASE,
    RUMBLE_TYPE_DECREASE,
    RUMBLE_TYPE_EQ_VALUE,
    RUMBLE_TYPE_NEQ_VALUE,
    RUMBLE_TYPE_LT_VALUE,
    RUMBLE_TYPE_GT_VALUE,
    RUMBLE_TYPE_INCREASE_BY_VALUE,
    RUMBLE_TYPE_DECREASE_BY_VALUE,
    RUMBLE_TYPE_END_LIST
};

typedef struct CheatMemoryMap
{
    uint8_t **memory_buf_list;
    size_t *memory_size_list;
    size_t total_memory_size;
    size_t num_memory_buffers;
} CheatMemoryMap;

static CheatMemoryMap cheat_mmaps = {0};
static SceKernelLwMutexWork cheat_mutex = {0};
static SceUID cheat_thid = -1;
static int cheat_okay = 0;
static int cheat_run = 0;
static int cheat_pause = 1;
static int cheat_reset = 0;

void Emu_PauseCheat()
{
    if (Emu_IsGameExiting())
    {
        sceKernelLockLwMutex(&cheat_mutex, 1, NULL);
        cheat_pause = 1;
        sceKernelUnlockLwMutex(&cheat_mutex, 1);
    }
    else
    {
        cheat_pause = 1;
    }
}

void Emu_ResumeCheat()
{
    cheat_pause = 0;
}

int Emu_CleanCheatOption()
{
    Setting_SetCheatMenu(NULL);
    LinkedListDestroy(core_cheat_list);
    core_cheat_list = NULL;

    return 0;
}

int Emu_UpdateCheatOption()
{
    cheat_reset = 1;

    return 0;
}

int Emu_ResetCheatOption()
{
    return CheatListResetConfig(core_cheat_list);
}

int Emu_LoadCheatOption()
{
    char path[1024];

    if (!core_cheat_list)
    {
        core_cheat_list = NewCheatList();
        if (!core_cheat_list)
            return -1;
    }

    MakeCheatPath(path);
    if (CheatListGetEntries(core_cheat_list, path) < 0)
    {
        MakeCheatPath2(path);
        CheatListGetEntries(core_cheat_list, path);
    }
    if (LinkedListGetLength(core_cheat_list) <= 0)
        return -1;

    MakeConfigPath(path, CHEAT_CONFIG_NAME, TYPE_CONFIG_GAME);
    CheatListLoadConfig(core_cheat_list, path);
    Setting_SetCheatMenu(core_cheat_list);

    return 0;
}

int Emu_SaveCheatOption()
{
    if (!core_cheat_list)
        return -1;

    char path[1024];
    MakeConfigPath(path, CHEAT_CONFIG_NAME, TYPE_CONFIG_GAME);
    return CheatListSaveConfig(core_cheat_list, path);
}

static void cleanMemoryMaps()
{
    if (cheat_mmaps.memory_buf_list)
        free(cheat_mmaps.memory_buf_list);
    if (cheat_mmaps.memory_size_list)
        free(cheat_mmaps.memory_size_list);
    memset(&cheat_mmaps, 0, sizeof(CheatMemoryMap));
}

static int createMemoryMaps()
{
    cleanMemoryMaps();

    if (core_memory_maps.num_descriptors > 0)
    {
        cheat_mmaps.memory_buf_list = calloc(core_memory_maps.num_descriptors, sizeof(uint8_t *));
        if (!cheat_mmaps.memory_buf_list)
            goto FAILED;
        cheat_mmaps.memory_size_list = calloc(core_memory_maps.num_descriptors, sizeof(size_t));
        if (!cheat_mmaps.memory_size_list)
            goto FAILED;

        int i;
        for (i = 0; i < core_memory_maps.num_descriptors; i++)
        {
            if ((core_memory_maps.descriptors[i].flags & RETRO_MEMDESC_SYSTEM_RAM) && core_memory_maps.descriptors[i].ptr && core_memory_maps.descriptors[i].len > 0)
            {
                cheat_mmaps.memory_buf_list[cheat_mmaps.num_memory_buffers] = core_memory_maps.descriptors[i].ptr;
                cheat_mmaps.memory_size_list[cheat_mmaps.num_memory_buffers] = core_memory_maps.descriptors[i].len;
                cheat_mmaps.total_memory_size += core_memory_maps.descriptors[i].len;
                cheat_mmaps.num_memory_buffers++;
            }
        }

        if (cheat_mmaps.num_memory_buffers > 0)
        {
            void *tmp;
            tmp = realloc(cheat_mmaps.memory_buf_list, cheat_mmaps.num_memory_buffers * sizeof(uint8_t *));
            if (!tmp)
                goto FAILED;
            cheat_mmaps.memory_buf_list = (uint8_t **)tmp;
            tmp = realloc(cheat_mmaps.memory_size_list, cheat_mmaps.num_memory_buffers * sizeof(size_t));
            if (!tmp)
                goto FAILED;
            cheat_mmaps.memory_size_list = (size_t *)tmp;
        }
        else
            cleanMemoryMaps();
    }

    if (cheat_mmaps.num_memory_buffers == 0)
    {
        void *memory_data = retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        size_t memory_size = retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM);
        if (!memory_data || memory_size == 0)
            goto FAILED;

        cheat_mmaps.memory_buf_list = calloc(1, sizeof(uint8_t *));
        if (!cheat_mmaps.memory_buf_list)
            goto FAILED;
        cheat_mmaps.memory_size_list = calloc(1, sizeof(size_t));
        if (!cheat_mmaps.memory_size_list)
            goto FAILED;

        cheat_mmaps.num_memory_buffers = 1;
        cheat_mmaps.memory_buf_list[0] = memory_data;
        cheat_mmaps.memory_size_list[0] = memory_size;
        cheat_mmaps.total_memory_size = memory_size;
    }

    return 0;

FAILED:
    cleanMemoryMaps();
    return -1;
}

static int setupSearchMeta(int bitsize, int *bytes_per_item, int *bits, uint32_t *mask)
{
    switch (bitsize)
    {
    case 0:
        *bytes_per_item = 1;
        *bits = 1;
        *mask = 0x01;
        break;

    case 1:
        *bytes_per_item = 1;
        *bits = 2;
        *mask = 0x03;
        break;

    case 2:
        *bytes_per_item = 1;
        *bits = 4;
        *mask = 0x0F;
        break;

    case 3:
        *bytes_per_item = 1;
        *bits = 8;
        *mask = 0xFF;
        break;

    case 4:
        *bytes_per_item = 2;
        *bits = 8;
        *mask = 0xFFFF;
        break;

    case 5:
        *bytes_per_item = 4;
        *bits = 8;
        *mask = 0xFFFFFFFF;
        break;

    default:
        // APP_LOG("Unkown value of memory_search_size: %d", bitsize);
        return -1;
    }

    return 0;
}

static int translateAddress(uint32_t address, uint8_t **curr)
{
    uint32_t offset = 0;
    int i = 0;

    for (i = 0; i < cheat_mmaps.num_memory_buffers; i++)
    {
        if ((address >= offset) && (address < offset + cheat_mmaps.memory_size_list[i]))
        {
            *curr = cheat_mmaps.memory_buf_list[i] + (address - offset);
            return 0;
        }
        else
            offset += cheat_mmaps.memory_size_list[i];
    }

    return -1;
}

static void translateValue(uint8_t *curr, int big_endian, int bytes_per_item, uint32_t *curr_val)
{
    switch (bytes_per_item)
    {
    case 2:
        *curr_val = big_endian ? (((uint16_t)curr[0] << 8) | curr[1]) : (curr[0] | ((uint16_t)curr[1] << 8));
        break;
    case 4:
        *curr_val = big_endian ? (((uint32_t)curr[0] << 24) | ((uint32_t)curr[1] << 16) | ((uint32_t)curr[2] << 8) | curr[3])
                               : (curr[0] | ((uint32_t)curr[1] << 8) | ((uint32_t)curr[2] << 16) | ((uint32_t)curr[3] << 24));
        break;
    case 1:
    default:
        *curr_val = *curr;
        break;
    }
}

/* Wait for support
static void applyRumble(int rumble_type, int rumble_port, uint32_t rumble_value,
                       uint32_t primary_duration, uint32_t secondary_duration,
                       uint32_t primary_strength, uint32_t secondary_strength,
                       uint32_t *prev_val, uint32_t curr_val)
{
   int rumble = 0;

   switch (cheat->rumble_type)
   {
      case RUMBLE_TYPE_DISABLED:
         return;
      case RUMBLE_TYPE_CHANGES:
         rumble = (curr_value != cheat->rumble_prev_value);
         break;
      case RUMBLE_TYPE_DOES_NOT_CHANGE:
         rumble = (curr_value == cheat->rumble_prev_value);
         break;
      case RUMBLE_TYPE_INCREASE:
         rumble = (curr_value > cheat->rumble_prev_value);
         break;
      case RUMBLE_TYPE_DECREASE:
         rumble = (curr_value < cheat->rumble_prev_value);
         break;
      case RUMBLE_TYPE_EQ_VALUE:
         rumble = (curr_value == cheat->rumble_value);
         break;
      case RUMBLE_TYPE_NEQ_VALUE:
         rumble = (curr_value != cheat->rumble_value);
         break;
      case RUMBLE_TYPE_LT_VALUE:
         rumble = (curr_value < cheat->rumble_value);
         break;
      case RUMBLE_TYPE_GT_VALUE:
         rumble = (curr_value > cheat->rumble_value);
         break;
      case RUMBLE_TYPE_INCREASE_BY_VALUE:
         rumble = (curr_value == cheat->rumble_prev_value + cheat->rumble_value);
         break;
      case RUMBLE_TYPE_DECREASE_BY_VALUE:
         rumble = (curr_value == cheat->rumble_prev_value - cheat->rumble_value);
         break;
   }

   if (rumble)
   {
   }
}
*/

static int applyType(int cheat_type, uint32_t curr_val, uint32_t value, uint32_t *value_to_set, int *run_next)
{
    int set_value = 0;
    *run_next = 1;

    switch (cheat_type)
    {
    case CHEAT_TYPE_SET_TO_VALUE:
        set_value = 1;
        *value_to_set = value;
        break;
    case CHEAT_TYPE_INCREASE_VALUE:
        set_value = 1;
        *value_to_set = curr_val + value;
        break;
    case CHEAT_TYPE_DECREASE_VALUE:
        set_value = 1;
        *value_to_set = curr_val - value;
        break;
    case CHEAT_TYPE_RUN_NEXT_IF_EQ:
        if (!(curr_val == value))
            *run_next = 0;
        break;
    case CHEAT_TYPE_RUN_NEXT_IF_NEQ:
        if (!(curr_val != value))
            *run_next = 0;
        break;
    case CHEAT_TYPE_RUN_NEXT_IF_LT:
        if (!(value < curr_val))
            *run_next = 0;
        break;
    case CHEAT_TYPE_RUN_NEXT_IF_GT:
        if (!(value > curr_val))
            *run_next = 0;
        break;
    }

    return set_value;
}

static void applyValue(uint8_t *curr, uint32_t value_to_set, int bytes_per_item, int bits, int big_endian, uint32_t address_mask, uint32_t *mask)
{
    switch (bytes_per_item)
    {
    case 2:
        if (big_endian)
        {
            curr[0] = (value_to_set >> 8) & 0xFF;
            curr[1] = value_to_set & 0xFF;
        }
        else
        {
            curr[0] = value_to_set & 0xFF;
            curr[1] = (value_to_set >> 8) & 0xFF;
        }
        break;

    case 4:
        if (big_endian)
        {
            curr[0] = (value_to_set >> 24) & 0xFF;
            curr[1] = (value_to_set >> 16) & 0xFF;
            curr[2] = (value_to_set >> 8) & 0xFF;
            curr[3] = value_to_set & 0xFF;
        }
        else
        {
            curr[0] = value_to_set & 0xFF;
            curr[1] = (value_to_set >> 8) & 0xFF;
            curr[2] = (value_to_set >> 16) & 0xFF;
            curr[3] = (value_to_set >> 24) & 0xFF;
        }
        break;

    case 1:
        if (bits < 8)
        {
            int bitpos;
            uint8_t val = curr[0];
            for (bitpos = 0; bitpos < 8; bitpos++)
            {
                if ((address_mask >> bitpos) & 1)
                {
                    *mask = ~((1 << bitpos) & 0xff);
                    val &= *mask;
                    val |= ((value_to_set >> bitpos) & 0x01) << bitpos;
                }
            }
            curr[0] = val;
        }
        else
            curr[0] = value_to_set & 0xff;
        break;

    default:
        curr[0] = value_to_set & 0xff;
        break;
    }
}

static int applyRetroCheat(const CheatListEntryData *data, int *run_cheat)
{
    uint8_t *curr;
    uint32_t curr_val;
    uint32_t value_to_set = 0;
    int bytes_per_item;
    int bits;
    uint32_t mask;

    if (!*run_cheat)
    {
        *run_cheat = 1;
        return 0;
    }

    if (!cheat_mmaps.memory_buf_list && createMemoryMaps() < 0)
        return -1;

    if (setupSearchMeta(data->memory_search_size, &bytes_per_item, &bits, &mask) < 0)
        return -1;

    if (translateAddress(data->address, &curr) < 0)
        return -1;

    translateValue(curr, data->big_endian, bytes_per_item, &curr_val);

    // applyRumble(data->rumble_type, data->rumble_port, data->rumble_value,
    //             data->rumble_primary_duration, data->rumble_secondary_duration,
    //             data->rumble_primary_strength, data->rumble_secondary_strength,
    //             &data->rumble_prev_value, curr_val);

    if (applyType(data->cheat_type, curr_val, data->value, &value_to_set, run_cheat))
    {
        uint32_t offset = data->address;
        uint32_t address_mask = data->address_mask;
        int repeat_iter;
        int bit_iter;

        for (repeat_iter = 0; repeat_iter <= data->repeat_count; repeat_iter++)
        {
            applyValue(curr, value_to_set, bytes_per_item, bits, data->big_endian, address_mask, &mask);

            value_to_set += data->repeat_add_to_value;

            if (address_mask != 0)
                value_to_set = value_to_set % address_mask;

            if (bits < 8)
            {
                for (bit_iter = 0; bit_iter < data->repeat_add_to_address; bit_iter++)
                {
                    address_mask = (address_mask << mask) & 0xFF;
                    if (address_mask == 0)
                    {
                        address_mask = mask;
                        offset++;
                    }
                }
            }
            else
                offset += (data->repeat_add_to_address * bytes_per_item);

            offset = offset % cheat_mmaps.total_memory_size;

            if (translateAddress(offset, &curr) < 0)
                return -1;
        }
    }

    return 0;
}

int Emu_ApplyCheatOption()
{
    if (cheat_reset)
    {
        retro_cheat_reset();
        cheat_reset = 0;
    }

    if (!core_cheat_list || LinkedListGetLength(core_cheat_list) <= 0)
        return -1;

    LinkedListEntry *entry = LinkedListHead(core_cheat_list);
    int index = 0;
    int run_cheat = 1;

    while (entry)
    {
        CheatListEntryData *data = (CheatListEntryData *)LinkedListGetEntryData(entry);
        if (data->enable)
        {
            if (data->handler == CHEAT_HANDLER_TYPE_RETRO)
            {
                // printf("[CHEAT] applyRetroCheat: %s\n", data->desc);
                applyRetroCheat(data, &run_cheat);
            }
            else if (data->code)
            {
                // printf("[CHEAT] applyNativeCheat: %s = %s\n", data->desc, data->code);
                retro_cheat_set(index, 1, data->code);
            }
        }

        entry = LinkedListNext(entry);
        index++;
    }

    return 0;
}

static int cheatThreadEntry(SceSize args, void *argp)
{
    APP_LOG("[CHEAT] Cheat thread start run.\n");

    while (cheat_run)
    {
        sceKernelLockLwMutex(&cheat_mutex, 1, NULL);

        if (cheat_pause || LinkedListGetLength(core_cheat_list) <= 0)
        {
            sceKernelUnlockLwMutex(&cheat_mutex, 1);
            sceKernelDelayThread(1000);
            continue;
        }

        uint64_t next_micros = sceKernelGetProcessTimeWide() + Emu_GetMicrosPerFrame();
        Emu_LockRunGameMutex();
        Emu_ApplyCheatOption();
        Emu_UnlockRunGameMutex();

        sceKernelUnlockLwMutex(&cheat_mutex, 1);

        uint64_t cur_micros = sceKernelGetProcessTimeWide();
        if (cur_micros < next_micros)
            sceKernelDelayThread(next_micros - cur_micros);
    }

    APP_LOG("[CHEAT] Cheat thread stop run.\n");
    sceKernelExitThread(0);
    return 0;
}

static int startCheatThread()
{
    int ret = 0;

    if (cheat_thid < 0)
        ret = cheat_thid = sceKernelCreateThread("emu_cheat_thread", cheatThreadEntry, 0x10000100, 0x40000, 0, 0, NULL);
    if (cheat_thid >= 0)
    {
        cheat_run = 1;
        ret = sceKernelStartThread(cheat_thid, 0, NULL);
        if (ret < 0)
        {
            cheat_run = 0;
            sceKernelDeleteThread(cheat_thid);
            cheat_thid = -1;
        }
    }

    return ret;
}

static int finishCheatThread()
{
    cheat_run = 0;
    if (cheat_thid >= 0)
    {
        sceKernelWaitThreadEnd(cheat_thid, NULL, NULL);
        sceKernelDeleteThread(cheat_thid);
        cheat_thid = -1;
    }

    return 0;
}

int Emu_ResetCheat()
{
    cleanMemoryMaps();
    createMemoryMaps();
    cheat_reset = 1;

    return 0;
}

int Emu_InitCheat()
{
    if (cheat_okay)
        Emu_DeinitCheat();

    APP_LOG("[CHEAT] Cheat init...\n");

    if (Emu_LoadCheatOption() < 0)
        goto FAILED;

    createMemoryMaps();

    sceKernelCreateLwMutex(&cheat_mutex, "emu_cheat_mutex", 2, 0, NULL);

    cheat_pause = 1;
    if (startCheatThread() < 0)
        goto FAILED_DEINIT;

    cheat_okay = 1;
    APP_LOG("[CHEAT] Cheat init OK!\n");
    return 0;

FAILED_DEINIT:
    Emu_DeinitCheat();
FAILED:
    APP_LOG("[CHEAT] Cheat init failed!\n");
    return -1;
}

int Emu_DeinitCheat()
{
    APP_LOG("[CHEAT] Cheat deinit...\n");

    cheat_okay = 0;
    finishCheatThread();
    sceKernelDeleteLwMutex(&cheat_mutex);
    Emu_CleanCheatOption();
    cleanMemoryMaps();

    APP_LOG("[CHEAT] Cheat deinit OK!\n");
    return 0;
}
