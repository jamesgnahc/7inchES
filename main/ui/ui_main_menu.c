/**
 * @file ui_main_menu.c
 * @brief 主菜单界面实现
 */

#include "ui_main_menu.h"
#include "ui_common.h"
#include "ui_fonts.h"
#include <stdio.h>

/* ========================================================================
 * 私有变量
 * ======================================================================== */

static lv_obj_t *screen = NULL;
static lv_obj_t *title_label = NULL;
static lv_obj_t *btn_dpv = NULL;
static lv_obj_t *btn_cv = NULL;
static lv_obj_t *btn_lsv = NULL;
static lv_obj_t *btn_it = NULL;
static lv_obj_t *btn_lang = NULL;
static lv_obj_t *lang_label = NULL;

/* ========================================================================
 * 事件回调
 * ======================================================================== */

static void btn_dpv_event_cb(lv_event_t *e)
{
    ui_context_t *ctx = ui_get_context();
    ctx->exp_type = EXPERIMENT_TYPE_DPV;
    ui_switch_screen(UI_SCREEN_DPV_PARAMS);
}

static void btn_cv_event_cb(lv_event_t *e)
{
    ui_context_t *ctx = ui_get_context();
    ctx->exp_type = EXPERIMENT_TYPE_CV;
    ui_switch_screen(UI_SCREEN_DPV_PARAMS);
}

static void btn_lsv_event_cb(lv_event_t *e)
{
    ui_context_t *ctx = ui_get_context();
    ctx->exp_type = EXPERIMENT_TYPE_LSV;
    ui_switch_screen(UI_SCREEN_DPV_PARAMS);
}

static void btn_it_event_cb(lv_event_t *e)
{
    ui_context_t *ctx = ui_get_context();
    ctx->exp_type = EXPERIMENT_TYPE_IT;
    ui_switch_screen(UI_SCREEN_DPV_PARAMS);
}

static void btn_lang_event_cb(lv_event_t *e)
{
    LV_UNUSED(e);

    ui_language_t lang = ui_get_language();
    ui_set_language((lang == UI_LANG_EN) ? UI_LANG_ZH : UI_LANG_EN);
    ui_rebuild_screens();
}

/* ========================================================================
 * 辅助函数：创建彩色按钮
 * ======================================================================== */

static lv_obj_t* create_method_button(lv_obj_t *parent, const char *title,
                                       const char *subtitle, uint32_t color_main,
                                       uint32_t color_dark, lv_event_cb_t event_cb)
{
    // 创建按钮
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_size(btn, 280, 150);

    // 扁平化按钮样式
    lv_obj_set_style_bg_color(btn, lv_color_hex(color_main), 0);
    lv_obj_set_style_bg_grad_color(btn, lv_color_hex(color_main), 0);
    lv_obj_set_style_bg_grad_dir(btn, LV_GRAD_DIR_VER, 0);

    // 按下时略深
    lv_obj_set_style_bg_color(btn, lv_color_hex(color_dark), LV_STATE_PRESSED);
    lv_obj_set_style_bg_grad_color(btn, lv_color_hex(color_dark), LV_STATE_PRESSED);

    // 边框与圆角
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(0xD1E3F0), 0);
    lv_obj_set_style_radius(btn, 10, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);

    // 创建标题标签
    lv_obj_t *label_title = lv_label_create(btn);
    lv_label_set_text(label_title, title);
    lv_obj_set_style_text_font(label_title, ui_font_16(), 0);
    lv_obj_set_style_text_color(label_title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(label_title, LV_ALIGN_CENTER, 0, -20);

    // 创建副标题标签
    lv_obj_t *label_subtitle = lv_label_create(btn);
    lv_label_set_text(label_subtitle, subtitle);
    lv_obj_set_style_text_font(label_subtitle, ui_font_16(), 0);
    lv_obj_set_style_text_color(label_subtitle, lv_color_hex(0xE8F2FA), 0);
    lv_obj_align(label_subtitle, LV_ALIGN_CENTER, 0, 12);

    // 添加事件
    lv_obj_add_event_cb(btn, event_cb, LV_EVENT_CLICKED, NULL);

    return btn;
}

/* ========================================================================
 * 公共接口实现
 * ======================================================================== */

lv_obj_t* ui_main_menu_create(void)
{
    // 创建屏幕
    screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0xEAF3F9), 0);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);  // 禁用屏幕滚动

    // 创建标题 - 充分利用800宽度
    title_label = lv_label_create(screen);
    lv_label_set_text(title_label, ui_tr("ELECTROCHEMICAL WORKSTATION", "电化学工作站"));
    lv_obj_set_style_text_font(title_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(title_label, lv_color_hex(0x1E88E5), 0);
    lv_obj_align(title_label, LV_ALIGN_TOP_MID, 0, 25);

    // 创建副标题
    lv_obj_t *subtitle = lv_label_create(screen);
    lv_label_set_text(subtitle, ui_tr("Select Voltammetry Method", "选择伏安法方法"));
    lv_obj_set_style_text_font(subtitle, ui_font_16(), 0);
    lv_obj_set_style_text_color(subtitle, lv_color_hex(0x5C6B74), 0);
    lv_obj_align(subtitle, LV_ALIGN_TOP_MID, 0, 58);

    // 创建按钮容器
    lv_obj_t *btn_container = lv_obj_create(screen);
    lv_obj_set_size(btn_container, 720, 360);
    lv_obj_align(btn_container, LV_ALIGN_CENTER, 0, 10);
    lv_obj_set_style_bg_opa(btn_container, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(btn_container, 0, 0);
    lv_obj_set_style_pad_all(btn_container, 0, 0);
    lv_obj_set_flex_flow(btn_container, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(btn_container, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(btn_container, 20, 0);
    lv_obj_set_style_pad_column(btn_container, 20, 0);

    // 创建四个彩色按钮 - 不同颜色方案
    // DPV - 蓝色 (Blue)
    btn_dpv = create_method_button(btn_container, ui_tr("DPV", "DPV"), ui_tr("Differential Pulse", "差分脉冲"),
                                    0x1E88E5, 0x1565C0, btn_dpv_event_cb);

    // CV - 绿色 (Green)
    btn_cv = create_method_button(btn_container, ui_tr("CV", "CV"), ui_tr("Cyclic Voltammetry", "循环伏安"),
                                   0x26A69A, 0x1E7F75, btn_cv_event_cb);

    // LSV - 橙色 (Orange)
    btn_lsv = create_method_button(btn_container, ui_tr("LSV", "LSV"), ui_tr("Linear Sweep", "线性扫描"),
                                    0x00ACC1, 0x00838F, btn_lsv_event_cb);

    // i-t - 紫色 (Purple)
    btn_it = create_method_button(btn_container, ui_tr("i-t", "i-t"), ui_tr("Chronoamperometry", "计时安培"),
                                   0x42A5F5, 0x1E88E5, btn_it_event_cb);

    // 语言切换按钮
    btn_lang = lv_btn_create(screen);
    lv_obj_set_size(btn_lang, 110, 36);
    lv_obj_align(btn_lang, LV_ALIGN_TOP_RIGHT, -20, 20);
    lv_obj_set_style_bg_color(btn_lang, lv_color_hex(0xB0BEC5), 0);
    lv_obj_set_style_bg_grad_color(btn_lang, lv_color_hex(0xB0BEC5), 0);
    lv_obj_set_style_radius(btn_lang, 8, 0);
    lv_obj_add_event_cb(btn_lang, btn_lang_event_cb, LV_EVENT_CLICKED, NULL);

    lang_label = lv_label_create(btn_lang);
    lv_label_set_text(lang_label, ui_tr("中文", "EN"));
    lv_obj_set_style_text_font(lang_label, ui_font_cjk(), 0);
    lv_obj_set_style_text_color(lang_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(lang_label);

    // 创建底部信息
    lv_obj_t *info_label = lv_label_create(screen);
    lv_label_set_text(info_label, ui_tr("Electrochemical Controller v1.0  |  Powered by LVGL",
                                        "电化学控制器 v1.0  |  基于 LVGL"));
    lv_obj_set_style_text_color(info_label, lv_color_hex(0x7A8A94), 0);
    lv_obj_set_style_text_font(info_label, ui_font_16(), 0);
    lv_obj_align(info_label, LV_ALIGN_BOTTOM_MID, 0, -8);

    return screen;
}

void ui_main_menu_show(void)
{
    // 显示主菜单时的特定操作
}

void ui_main_menu_destroy(void)
{
    if (screen != NULL) {
        lv_obj_del(screen);
        screen = NULL;
        title_label = NULL;
        btn_dpv = NULL;
        btn_cv = NULL;
        btn_lsv = NULL;
        btn_it = NULL;
        btn_lang = NULL;
        lang_label = NULL;
    }
}
