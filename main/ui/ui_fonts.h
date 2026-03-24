/**
 * @file ui_fonts.h
 * @brief UI字体与语言切换接口
 */

#ifndef UI_FONTS_H
#define UI_FONTS_H

#include "lvgl.h"

typedef enum {
    UI_LANG_EN = 0,
    UI_LANG_ZH = 1
} ui_language_t;

/**
 * @brief 设置当前语言
 */
void ui_set_language(ui_language_t lang);

/**
 * @brief 获取当前语言
 */
ui_language_t ui_get_language(void);

/**
 * @brief 语言选择：返回英文或中文字符串
 */
const char* ui_tr(const char *en, const char *zh);

/**
 * @brief 字体选择（根据语言返回字体指针）
 */
const lv_font_t* ui_font_12(void);
const lv_font_t* ui_font_14(void);
const lv_font_t* ui_font_16(void);
const lv_font_t* ui_font_20(void);
const lv_font_t* ui_font_24(void);
const lv_font_t* ui_font_number_20(void);
const lv_font_t* ui_font_cjk(void);

#endif // UI_FONTS_H
