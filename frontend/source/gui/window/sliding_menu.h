#ifndef __M_SLIDING_MENU_H__
#define __M_SLIDING_MENU_H__

typedef enum SlidingMenuModeType
{
    TYPE_SLIDING_MENU_MODE_LEFT = 0x0001,
    TYPE_SLIDING_MENU_MODE_RIGHT = 0x0002,
    TYPE_SLIDING_MENU_MODE_TOP = 0x0004,
    TYPE_SLIDING_MENU_MODE_BOTTOM = 0x0008,
} SlidingMenuModeType;

typedef enum SlidingMenuChoiceType
{
    TYPE_SLIDING_MENU_CHOICE_NONE,
    TYPE_SLIDING_MENU_CHOICE_SINGLE,
    TYPE_SLIDING_MENU_CHOICE_MULTIPLE,
} SlidingMenuChoiceType;

typedef struct SlidingMenu SlidingMenu;

SlidingMenu *SlidingMenu_Create();
void SlidingMenu_Destroy(SlidingMenu *slidingMenu);

int SlidingMenu_Show(SlidingMenu *slidingMenu);
int SlidingMenu_Dismiss(SlidingMenu *slidingMenu);
int SlidingMenu_Open(SlidingMenu *slidingMenu);  // 和SlidingMenu_Dismiss不同的地方在于没有打开动画，直接打开
int SlidingMenu_Close(SlidingMenu *slidingMenu); // 和SlidingMenu_Dismiss不同的地方在于没有关闭动画，直接关闭

int SlidingMenu_SetAutoFree(SlidingMenu *slidingMenu, int auto_free);                // 设置关闭时是否自动销毁 (默认为自动销毁)
int SlidingMenu_SetMode(SlidingMenu *slidingMenu, SlidingMenuModeType mode);         // 设置从哪个位置滑出来
int SlidingMenu_SetChoiceType(SlidingMenu *slidingMenu, SlidingMenuChoiceType type); // 设置单选或多选或无选择框

int SlidingMenu_SetUserData(SlidingMenu *slidingMenu, void *data);
void *SlidingMenu_GetUserData(SlidingMenu *slidingMenu);

int SlidingMenu_SetItems(SlidingMenu *slidingMenu, const char *const *items, int n_items);
int SlidingMenu_GetItems(SlidingMenu *slidingMenu, const char *const **items, int *n_items);
int SlidingMenu_GetItemsLength(SlidingMenu *slidingMenu);

int SlidingMenu_SetItemSeclected(SlidingMenu *slidingMenu, int id, int seclected);
int SlidingMenu_IsItemSeclected(SlidingMenu *slidingMenu, int id);

int SlidingMenu_SetFocusPos(SlidingMenu *slidingMenu, int focus_pos, int smooth);
int SlidingMenu_GetFocusPos(SlidingMenu *slidingMenu);

int SlidingMenu_SetOnItemClickListener(SlidingMenu *slidingMenu, int (*onItemClickListener)(SlidingMenu *slidingMenu, int which));
int SlidingMenu_SetOnSelectChangedListener(SlidingMenu *slidingMenu, int (*onSelectChangedListener)(SlidingMenu *slidingMenu));
int SlidingMenu_SetOnCloseListener(SlidingMenu *slidingMenu, int (*onCloseListener)(SlidingMenu *slidingMenu));
int SlidingMenu_SetFreeUserDataCallback(SlidingMenu *slidingMenu, void (*freeUserData)(void *data));

#endif
