#ifndef __M_BROWSER_H__
#define __M_BROWSER_H__

#include <stdint.h>
#include <vita2d.h>

typedef struct
{
	float x, y;
	float w, h;
	float margin;
	float margin2;
	uint32_t selview_border_color;
	uint32_t selview_bg_color;
	uint32_t shortname_color;
	uint32_t shortname_bg_color;
} IconLayout;

typedef struct
{
	char *desc;
	char *core_name;
	char *assets_name;
} CoreEntry;

typedef struct
{
	char *short_name;
	vita2d_texture *icon;
	CoreEntry *entries;
	int n_entries;
	uint32_t *entries_pos;
	IconLayout layout;
} SoftwareEntry;

int BrowserInit();
int BrowserDeinit();

int BrowserDraw();
int BrowserCtrl();

#endif
