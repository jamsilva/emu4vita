#ifndef __M_CHEAT_LIST_H__
#define __M_CHEAT_LIST_H__

#include "linked_list.h"

typedef struct CheatListEntryData
{
    uint32_t enable;                    // = "true"
    char *desc;                         // = "无限血量"
    char *code;                         // = ""
    uint32_t handler;                   // = "1"
    uint32_t cheat_type;                // = "1"
    uint32_t value;                     // = "38"
    uint32_t big_endian;                // = "false"
    uint32_t memory_search_size;        // = "3"
    uint32_t address;                   // = "20793"
    uint32_t address_mask;              // = "255"
    uint32_t repeat_count;              // = "1"
    uint32_t repeat_add_to_value;       // = "0"
    uint32_t repeat_add_to_address;     // = "1"
    uint32_t rumble_type;               // = "0" 震动金手指
    uint32_t rumble_value;              // = "0"
    uint32_t rumble_port;               // = "0"
    uint32_t rumble_primary_strength;   // = "0"
    uint32_t rumble_primary_duration;   // = "0"
    uint32_t rumble_secondary_strength; // = "0"
    uint32_t rumble_secondary_duration; // = "0"

    uint32_t rumble_prev_value; // 震动判断之前的值
} CheatListEntryData;

int CheatListGetEntriesFromBuffer(LinkedList *list, void *buffer, int size);
int CheatListGetEntries(LinkedList *list, const char *path);
LinkedList *NewCheatList();

int CheatListResetConfig(LinkedList *list);
int CheatListLoadConfig(LinkedList *list, const char *path);
int CheatListSaveConfig(LinkedList *list, const char *path);

#endif