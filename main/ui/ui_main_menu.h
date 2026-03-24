/**
 * @file ui_main_menu.h
 * @brief 主菜单界面
 *
 * 显示实验类型选择菜单
 */

#ifndef UI_MAIN_MENU_H
#define UI_MAIN_MENU_H

#include "ui_common.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 创建主菜单界面
 * @return LVGL屏幕对象
 */
lv_obj_t* ui_main_menu_create(void);

/**
 * @brief 显示主菜单
 */
void ui_main_menu_show(void);

/**
 * @brief 销毁主菜单界面
 */
void ui_main_menu_destroy(void);

#ifdef __cplusplus
}
#endif

#endif /* UI_MAIN_MENU_H */
