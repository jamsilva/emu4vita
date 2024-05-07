#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>

#include <psp2/io/fcntl.h>
#include <miniz/zip.h>

#include "emu/emu_archive.h"
#include "config.h"
#include "file.h"
#include "utils.h"

static struct zip_t *current_zip = NULL;

int ZIP_OpenRom(const char *archive_path, uint32_t *crc, char *name)
{
    if (current_zip)
        zip_close(current_zip);

    current_zip = zip_open(archive_path, 0, 'r');
    if (!current_zip)
    {
        APP_LOG("[ZIP] ZIP_OpenRom failed: cannot open zip file!\n");
        return -1;
    }

    size_t total = zip_entries_total(current_zip);
    size_t i;
    for (i = 0; i < total; i++)
    {
        if (zip_entry_openbyindex(current_zip, i) == 0)
        {
            if (zip_entry_isdir(current_zip) == 0)
            {
                const char *entry_name = zip_entry_name(current_zip);
                if (entry_name && Emu_IsValidPath(entry_name))
                {
                    if (crc)
                        *crc = zip_entry_crc32(current_zip);
                    if (name)
                        strcpy(name, entry_name);
                    APP_LOG("[ZIP] ZIP_OpenRom OK!\n");
                    return 1;
                }
            }
            zip_entry_close(current_zip);
        }
    }

    APP_LOG("[ZIP] ZIP_OpenRom failed: no valid rom found!\n");

    zip_close(current_zip);
    current_zip = NULL;

    return 0;
}

int ZIP_CloseRom()
{
    if (current_zip)
    {
        zip_entry_close(current_zip);
        zip_close(current_zip);
        current_zip = NULL;
        APP_LOG("[ZIP] ZIP_CloseRom OK.\n");
    }
    return 0;
}

int ZIP_ExtractRomMemory(void **buf, size_t *size)
{
    if (!current_zip)
        return -1;

    if (zip_entry_read(current_zip, buf, size) <= 0)
    {
        APP_LOG("[ZIP] ZIP_ExtractRomMemory failed!\n");
        return -1;
    }

    APP_LOG("[ZIP] ZIP_ExtractRomMemory OK!\n");
    return 0;
}

int ZIP_ExtractRom(const char *extract_path)
{
    if (!current_zip)
        return -1;

    if (zip_entry_fread(current_zip, extract_path) != 0)
    {
        APP_LOG("[ZIP] ZIP_ExtractRom failed!\n");
        sceIoRemove(extract_path);
        return -1;
    }

    APP_LOG("[ZIP] ZIP_ExtractRom OK!\n");
    return 0;
}

ArchiveRomDriver archive_zip_driver = {
    "zip",
    ZIP_OpenRom,
    ZIP_CloseRom,
    ZIP_ExtractRomMemory,
    ZIP_ExtractRom,
};
