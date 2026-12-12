#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>

#include <psp2/io/fcntl.h>
#include <psp2/kernel/processmgr.h>

#include "activity/activities.h"
#include "setting/setting.h"
#include "gui/gui.h"
#include "emu/emu.h"
#include "config.h"
#include "utils.h"
#include "lang.h"

static int core_variable_need_update = 0;
static int core_options_display_need_update = 0;
static SceUInt64 last_time = 0;
static unsigned smooth_occ = 100;
static struct retro_audio_buffer_status_callback core_audio_buffer_status_callback = {0};

void Retro_RequestUpdateVariable()
{
    core_variable_need_update = 1;
}

void Retro_RequestUpdateOptionsDisplay()
{
    core_options_display_need_update = 1;
}

void retroLogCallback(enum retro_log_level level, const char *fmt, ...)
{
    int enable_loading_log = (app_config.show_log && Emu_IsGameLoading());

    if (!app_config.core_log && !enable_loading_log)
        return;

    va_list list;
    char buf[1024];

    va_start(list, fmt);
    vsprintf(buf, fmt, list);
    va_end(list);

#ifdef DEBUG_PRINTF
    printf(buf);
#endif

    if (enable_loading_log)
        Splash_AddLog(buf);

    if (!app_config.core_log)
        return;

    int fd = sceIoOpen((CORE_LOG_PATH), SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0777);
    if (fd < 0)
        return;

    sceIoWrite(fd, buf, strlen(buf));
    sceIoClose(fd);
}

static bool setPixelFormat(enum retro_pixel_format format)
{
    core_pixel_format = format;

    switch (format)
    {
    case RETRO_PIXEL_FORMAT_0RGB1555:
    {
        core_video_pixel_format = GUI_PIXEL_FORMAT_X1U5U5U5_1RGB;
        APP_LOG("[RETRO] RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: 0RGB1555\n");
    }
    break;
    case RETRO_PIXEL_FORMAT_RGB565:
    {
        core_video_pixel_format = GUI_PIXEL_FORMAT_U5U6U5_RGB;
        APP_LOG("[RETRO] RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: RGB565\n");
    }
    break;
    case RETRO_PIXEL_FORMAT_XRGB8888:
    {
        core_video_pixel_format = GUI_PIXEL_FORMAT_X8U8U8U8_1RGB;
        APP_LOG("[RETRO] RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: XRGB8888\n");
    }
    break;
    default:
    {
        APP_LOG("[RETRO] RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: %d is unknow!\n", format);
        return false;
    }
    }

    return true;
}

static bool setSystemAvInfo(struct retro_system_av_info *info)
{
    if (!info)
        return false;

    uint32_t old_sample_rate = (uint32_t)core_system_av_info.timing.sample_rate;
    uint32_t new_sample_rate = (uint32_t)info->timing.sample_rate;

    memcpy(&core_system_av_info, info, sizeof(struct retro_system_av_info));

    if ((new_sample_rate > 0) && (new_sample_rate != old_sample_rate))
    {
        APP_LOG("[RETRO] Audio frequency need reset: old %d => new %d\n", old_sample_rate, new_sample_rate);
        Emu_UpdateAudioSampleRate(new_sample_rate);
    }

    return true;
}

static bool getCurrentSoftwareFramebuffer(struct retro_framebuffer *fb)
{
    if (!fb)
        return false;

    GUI_Texture *texture = Emu_GetNextVideoTexture();
    if (!texture || GUI_GetTextureWidth(texture) != fb->width || GUI_GetTextureHeight(texture) != fb->height ||
        GUI_GetTextureFormat(texture) != core_video_pixel_format)
        return false;

    fb->format = core_pixel_format;
    fb->pitch = GUI_GetTextureStride(texture);
    fb->data = GUI_GetTextureDatap(texture);

    return true;
}

static bool setCoreOptionsUpdateDisplayCallback(struct retro_core_options_update_display_callback *cb)
{
    core_options_update_display_callback.callback = NULL;

    if (!cb)
        return false;

    core_options_update_display_callback.callback = cb->callback;

    if (core_options_display_need_update && core_options_update_display_callback.callback)
    {
        core_options_update_display_callback.callback();
        core_options_display_need_update = 0;
    }

    return true;
}

static bool setDiskControlCallback(const struct retro_disk_control_callback *cb)
{
    if (core_disk_control_ext_callback)
    {
        free(core_disk_control_ext_callback);
        core_disk_control_ext_callback = NULL;
    }

    if (!cb)
        return false;

    core_disk_control_ext_callback = calloc(1, sizeof(struct retro_disk_control_ext_callback));
    if (!core_disk_control_ext_callback)
        return false;

    core_disk_control_ext_callback->set_eject_state = cb->set_eject_state;
    core_disk_control_ext_callback->get_eject_state = cb->get_eject_state;
    core_disk_control_ext_callback->get_image_index = cb->get_image_index;
    core_disk_control_ext_callback->set_image_index = cb->set_image_index;
    core_disk_control_ext_callback->get_num_images = cb->get_num_images;
    core_disk_control_ext_callback->replace_image_index = cb->replace_image_index;
    core_disk_control_ext_callback->add_image_index = cb->add_image_index;

    return true;
}

static bool setDiskControlExtCallback(const struct retro_disk_control_ext_callback *cb)
{
    if (core_disk_control_ext_callback)
    {
        free(core_disk_control_ext_callback);
        core_disk_control_ext_callback = NULL;
    }

    if (!cb)
        return false;

    core_disk_control_ext_callback = calloc(1, sizeof(struct retro_disk_control_ext_callback));
    if (!core_disk_control_ext_callback)
        return false;

    core_disk_control_ext_callback->set_eject_state = cb->set_eject_state;
    core_disk_control_ext_callback->get_eject_state = cb->get_eject_state;
    core_disk_control_ext_callback->get_image_index = cb->get_image_index;
    core_disk_control_ext_callback->set_image_index = cb->set_image_index;
    core_disk_control_ext_callback->get_num_images = cb->get_num_images;
    core_disk_control_ext_callback->replace_image_index = cb->replace_image_index;
    core_disk_control_ext_callback->add_image_index = cb->add_image_index;

    core_disk_control_ext_callback->set_initial_image = cb->set_initial_image;
    core_disk_control_ext_callback->get_image_path = cb->get_image_path;
    core_disk_control_ext_callback->get_image_label = cb->get_image_label;

    return true;
}

static void cleanMemoryMaps(struct retro_memory_map *mmaps)
{
    if (mmaps)
    {
        if (mmaps->descriptors)
        {
            free((void *)mmaps->descriptors);
            mmaps->descriptors = NULL;
        }
        mmaps->num_descriptors = 0;
    }
}

static bool setMemoryMaps(const struct retro_memory_map *mmaps)
{
    cleanMemoryMaps(&core_memory_maps);

    if (!mmaps || !mmaps->descriptors || mmaps->num_descriptors == 0)
        return false;

    struct retro_memory_descriptor *descriptors = calloc(mmaps->num_descriptors, sizeof(struct retro_memory_descriptor));
    if (!descriptors)
        return false;

    int i;
    for (i = 0; i < mmaps->num_descriptors; i++)
        memcpy(&descriptors[i], &mmaps->descriptors[i], sizeof(struct retro_memory_descriptor));

    core_memory_maps.descriptors = descriptors;
    core_memory_maps.num_descriptors = mmaps->num_descriptors;

    return true;
}

void Retro_EnvironmentClean()
{
    cleanMemoryMaps(&core_memory_maps);
    core_audio_buffer_status_callback.callback = NULL;
    last_time = 0;
    smooth_occ = 100;
}

void Retro_UpdateAudioBufferStatus(void)
{
    if (!core_audio_buffer_status_callback.callback)
        return;

    SceUInt64 now = sceKernelGetProcessTimeWide();
    double fps = (core_system_av_info.timing.fps > 0.0) ? core_system_av_info.timing.fps : 60.0;
    SceUInt64 target_us = (SceUInt64)(1000000.0 / fps);

    if (last_time != 0 && Emu_IsGameRunning())
    {
        SceUInt64 elapsed = now - last_time;
        /* Se o frame demorou <= target_us, está a 100% de saúde (60 FPS).
         * Só baixa a ocupação reportada quando o frame excede o orçamento de tempo! */
        unsigned instant_occ;
        if (elapsed <= target_us)
            instant_occ = 100;
        else if (elapsed >= target_us * 2)
            instant_occ = 0;
        else
            instant_occ = (unsigned)(((target_us * 2 - elapsed) * 100) / target_us);

        /* Média móvel exponencial para não disparar por um pico isolado de 1 frame */
        smooth_occ = (smooth_occ * 3 + instant_occ) >> 2;
    }
    last_time = now;

    core_audio_buffer_status_callback.callback(true, smooth_occ, smooth_occ < 65);
}

bool Retro_EnvironmentCallback(unsigned int cmd, void *data)
{
    if (cmd == RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE)
    {
        *(bool *)data = core_variable_need_update;
        core_variable_need_update = 0;
        return true;
    }

    switch (cmd)
    {
    case RETRO_ENVIRONMENT_GET_OVERSCAN:
    {
        APP_LOG("[RETRO] RETRO_ENVIRONMENT_GET_OVERSCAN\n");
        if (data)
            *(bool *)data = true;
    }
    break;

    case RETRO_ENVIRONMENT_GET_CAN_DUPE:
    {
        APP_LOG("[RETRO] RETRO_ENVIRONMENT_GET_CAN_DUPE\n");
        if (data)
            *(bool *)data = true;
    }
    break;

    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
    {
        if (!data)
            return false;
        enum retro_pixel_format format = *(const enum retro_pixel_format *)data;
        return setPixelFormat(format);
    }
    break;

    case RETRO_ENVIRONMENT_GET_CORE_ASSETS_DIRECTORY:
    {
        if (data)
            *(const char **)data = core_assets_dir;
        CreateFolder(core_assets_dir);
    }
    break;

    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
    {
        if (data)
            *(const char **)data = core_system_dir;
        CreateFolder(core_system_dir);
    }
    break;

    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
    {
        char path[MAX_PATH_LENGTH];
        MakeSavefileDir(path);
        CreateFolder(path);
        if (data)
            *(const char **)data = path;
    }
    break;

    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
    {
        APP_LOG("[RETRO] RETRO_ENVIRONMENT_GET_LOG_INTERFACE\n");
        struct retro_log_callback *cb = (struct retro_log_callback *)data;
        if (cb)
            cb->log = retroLogCallback;
    }
    break;

    case RETRO_ENVIRONMENT_GET_LANGUAGE:
    {
        if (data)
        {
            *(unsigned *)data = GetRetroLangByLangId(app_config.language);
            APP_LOG("[RETRO] RETRO_ENVIRONMENT_GET_LANGUAGE: %u\n", *(unsigned *)data);
        }
    }
    break;

    case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
    {
        // APP_LOG("[RETRO] RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION\n");
        if (data)
            *(unsigned *)data = CORE_OPTIONS_VERSION;
    }
    break;

    case RETRO_ENVIRONMENT_GET_VARIABLE:
    {
        // APP_LOG("[RETRO] RETRO_ENVIRONMENT_GET_VARIABLE\n");
        struct retro_variable *var = (struct retro_variable *)data;
        Retro_GetVariable(var);
    }
    break;

    case RETRO_ENVIRONMENT_SET_VARIABLES:
    {
        APP_LOG("[RETRO] RETRO_ENVIRONMENT_SET_VARIABLES\n");
        Retro_SetOptionListFromVariables(data);
    }
    break;

    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS:
    {
        APP_LOG("[RETRO] RETRO_ENVIRONMENT_SET_CORE_OPTIONS\n");
        Retro_SetOptionListFromOptions(data, RETRO_ENVIRONMENT_SET_CORE_OPTIONS);
    }
    break;

    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL:
    {
        APP_LOG("[RETRO] RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL\n");
        Retro_SetOptionListFromOptions(data, RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL);
    }
    break;

    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:
    {
        APP_LOG("[RETRO] RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2\n");
        Retro_SetOptionListFromOptions(data, RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2);
        return false;
    }
    break;

    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL:
    {
        APP_LOG("[RETRO] RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL\n");
        Retro_SetOptionListFromOptions(data, RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL);
        return false;
    }
    break;

    case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
    {
        APP_LOG("[RETRO] RETRO_ENVIRONMENT_GET_INPUT_BITMASKS\n");
    }
    break;

    case RETRO_ENVIRONMENT_SET_ROTATION:
    {
        // It’s counterclockwise rotation // 0 0°CcW, 1 90°CCW, 2 180°CCW, 3 270°CCW
        if (data)
            core_display_rotate_ccw = *(unsigned *)data;
        APP_LOG("[RETRO] RETRO_ENVIRONMENT_SET_ROTATION: %d\n", core_display_rotate_ccw);
    }
    break;

    case RETRO_ENVIRONMENT_SET_GEOMETRY:
    {
        // APP_LOG("[RETRO] RETRO_ENVIRONMENT_SET_GEOMETRY\n");
        if (data)
            memcpy(&core_system_av_info.geometry, data, sizeof(struct retro_game_geometry));
    }
    break;

    case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
    {
        // APP_LOG("[RETRO] RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO\n");
        struct retro_system_av_info *info = (struct retro_system_av_info *)data;
        return setSystemAvInfo(info);
    }
    break;
    case RETRO_ENVIRONMENT_GET_CURRENT_SOFTWARE_FRAMEBUFFER:
    {
        // APP_LOG("[RETRO] RETRO_ENVIRONMENT_GET_CURRENT_SOFTWARE_FRAMEBUFFER\n");
        struct retro_framebuffer *fb = (struct retro_framebuffer *)data;
        return getCurrentSoftwareFramebuffer(fb);
    }
    break;
    case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE:
    {
        // APP_LOG("[RETRO] RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE\n");
        int result = 1 | 2;
        if (data)
            *(int *)data = result;
    }
    break;

    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_UPDATE_DISPLAY_CALLBACK:
    {
        APP_LOG("[RETRO] RETRO_ENVIRONMENT_SET_CORE_OPTIONS_UPDATE_DISPLAY_CALLBACK\n");
        struct retro_core_options_update_display_callback *cb = (struct retro_core_options_update_display_callback *)data;
        return setCoreOptionsUpdateDisplayCallback(cb);
    }
    break;

    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY:
    {
        // APP_LOG("[RETRO] RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY\n");
        const struct retro_core_option_display *option_display = (const struct retro_core_option_display *)data;
        Retro_SetCoreOptionsDisplay(option_display);
    }
    break;

    case RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION:
    {
        APP_LOG("[RETRO] RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION\n");
        if (data)
            *(unsigned *)data = CORE_DISK_CONTROL_INTERFACE_VERSION;
    }
    break;

    case RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE:
    {
        APP_LOG("[RETRO] RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE\n");
        const struct retro_disk_control_callback *cb = (const struct retro_disk_control_callback *)data;
        return setDiskControlCallback(cb);
    }
    break;

    case RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE:
    {
        APP_LOG("[RETRO] RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE\n");
        const struct retro_disk_control_ext_callback *cb = (const struct retro_disk_control_ext_callback *)data;
        return setDiskControlExtCallback(cb);
    }
    break;

    case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
    {
        APP_LOG("[RETRO] RETRO_ENVIRONMENT_SET_MEMORY_MAPS\n");
        const struct retro_memory_map *mmaps = (const struct retro_memory_map *)data;
        return setMemoryMaps(mmaps);
    }
    break;

    case RETRO_ENVIRONMENT_SET_MESSAGE:
    {
        const struct retro_message *msg = (const struct retro_message *)data;
        if (msg && msg->msg)
        {
            float seconds = msg->frames / (core_system_av_info.timing.fps > 0.0 ? (float)core_system_av_info.timing.fps : 60.0f);
            if (seconds < 1.0f)
                seconds = 1.0f;
            GUI_ShowToast(seconds, msg->msg);
        }
    }
    break;

    case RETRO_ENVIRONMENT_SET_MESSAGE_EXT:
    {
        const struct retro_message_ext *msg = (const struct retro_message_ext *)data;
        if (msg && msg->msg)
        {
            float seconds = msg->duration / 1000.0f;
            if (seconds < 1.0f)
                seconds = 1.0f;
            GUI_ShowToast(seconds, msg->msg);
        }
    }
    break;

    case RETRO_ENVIRONMENT_SET_AUDIO_BUFFER_STATUS_CALLBACK:
    {
        const struct retro_audio_buffer_status_callback *cb = (const struct retro_audio_buffer_status_callback *)data;
        core_audio_buffer_status_callback.callback = cb ? cb->callback : NULL;
    }
    break;

    case RETRO_ENVIRONMENT_SET_MINIMUM_AUDIO_LATENCY:
    {
        if (data)
            Emu_SetAudioMinimumLatency(*(const unsigned *)data);
    }
    break;

    default:
    {
        // printf("[Environ] UNSUPPORTED (#%u).\n", cmd);
        return false;
    }
    }

    return true;
}
