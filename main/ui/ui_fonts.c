/**
 * @file ui_fonts.c
 * @brief UI字体与语言切换实现
 */

#include "ui_fonts.h"

// Generated 16px CJK font for UI strings
extern const lv_font_t ui_cjk_16;

static bool g_fonts_inited = false;
static lv_font_t g_cjk_wrapped;
static lv_font_t g_latin_wrapped;

static void ui_init_fonts(void)
{
    if (g_fonts_inited) {
        return;
    }

    g_cjk_wrapped = ui_cjk_16;
    g_cjk_wrapped.fallback = &lv_font_montserrat_16;

    g_latin_wrapped = lv_font_montserrat_16;
    g_latin_wrapped.fallback = &g_cjk_wrapped;
    g_latin_wrapped.line_height = g_cjk_wrapped.line_height;

    g_fonts_inited = true;
}

static ui_language_t g_ui_lang = UI_LANG_ZH;

void ui_set_language(ui_language_t lang)
{
    g_ui_lang = lang;
}

ui_language_t ui_get_language(void)
{
    return g_ui_lang;
}

const char* ui_tr(const char *en, const char *zh)
{
    if (g_ui_lang == UI_LANG_ZH) {
        return (zh != NULL) ? zh : en;
    }
    return en;
}

const lv_font_t* ui_font_12(void)
{
    ui_init_fonts();
    return &g_latin_wrapped;
}

const lv_font_t* ui_font_14(void)
{
    ui_init_fonts();
    return &g_latin_wrapped;
}

const lv_font_t* ui_font_16(void)
{
    ui_init_fonts();
    return &g_latin_wrapped;
}

const lv_font_t* ui_font_20(void)
{
    ui_init_fonts();
    return &g_latin_wrapped;
}

const lv_font_t* ui_font_24(void)
{
    ui_init_fonts();
    return &g_latin_wrapped;
}

const lv_font_t* ui_font_number_20(void)
{
    return &lv_font_montserrat_20;
}

const lv_font_t* ui_font_cjk(void)
{
    ui_init_fonts();
    return &g_cjk_wrapped;
}
