#ifndef __M_GUI_TOAST_H__
#define __M_GUI_TOAST_H__

int GUI_InitToast();
int GUI_DeinitToast();

int GUI_ShowToast(float second, const char *message);
int GUI_ShowToastf(float second, const char *message, ...);

#endif
