#ifndef __M_CONFIG_LIST_H__
#define __M_CONFIG_LIST_H__

#include "linked_list.h"

typedef struct ConfigEntryData
{
    char *key;
    char *value;
} ConfigEntryData;

LinkedListEntry *ConfigListFindEntryByKey(LinkedList *list, const char *key);
int ConfigListGetEntriesFromBuffer(LinkedList *list, void *buffer, int size);
int ConfigListGetEntries(LinkedList *list, const char *path);
LinkedList *NewConfigList();

#endif