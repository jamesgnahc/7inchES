/**
 * @file ui_params.c
 * @brief DPV参数输入界面实现 - 分组选项卡布局
 *
 * 参数分组：
 * 1. 预处理：富集电位、富集时间、静止时间
 * 2. 扫描窗口：初始电位、终止电位、方向
 * 3. DPV波形：电位增量、脉冲幅度、脉冲宽度、脉冲周期、取样宽度
 * 4. 采集规模：脉冲周期总数、循环次数
 * 5. 灵敏度：档位(0~7)
 */

#include "ui_params.h"
#include "ui_common.h"
#include "rs485_comm.h"
#include "ui_fonts.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "UI_PARAMS";

/* ========================================================================
 * 私有变量
 * ======================================================================== */

static lv_obj_t *screen = NULL;
static lv_obj_t *title_label = NULL;
static lv_obj_t *tabview = NULL;
static experiment_type_t current_params_type = EXPERIMENT_TYPE_MAX;

// 按钮
static lv_obj_t *btn_container = NULL;
static lv_obj_t *btn_start = NULL;
static lv_obj_t *btn_back = NULL;
static lv_obj_t *btn_test = NULL;
static lv_obj_t *test_label = NULL;

// 数据采集任务
static TaskHandle_t data_collect_task_handle = NULL;
static volatile bool data_collect_running = false;
static TaskHandle_t start_task_handle = NULL;
static volatile bool start_task_running = false;

// 虚拟键盘
static lv_obj_t *keyboard = NULL;
static lv_obj_t *keyboard_hint = NULL;
static lv_obj_t *loop_count_spinbox = NULL;
static int32_t loop_count_last_value = 1;

// 下拉选择器
static lv_obj_t *sens_dropdown = NULL;
static lv_obj_t *dir_dropdown = NULL;
static lv_obj_t *enrich_unit_dropdown = NULL;
static lv_obj_t *pulse_width_unit_dropdown = NULL;
static lv_obj_t *pulse_period_unit_dropdown = NULL;
static lv_obj_t *sample_width_unit_dropdown = NULL;

// i-t 专用控件
static lv_obj_t *it_mode_dropdown = NULL;
static lv_obj_t *it_time_unit_dropdown = NULL;
static lv_obj_t *it_potential_spinbox = NULL;
static lv_obj_t *it_current_spinbox = NULL;
static lv_obj_t *it_sample_unit_label = NULL;
static lv_obj_t *it_run_unit_label = NULL;
static lv_obj_t *it_quiet_unit_label = NULL;

// 校准控件
static lv_obj_t *calib_status_label = NULL;
static lv_obj_t *calib_enable_switch = NULL;

// 校准数据 (mV)
static int16_t calib_set1_mv = 1000;
static int16_t calib_meas1_mv = 1000;
static int16_t calib_set2_mv = -1000;
static int16_t calib_meas2_mv = -1000;
static bool calib_ui_updating = false;

// Spinbox控件数组
typedef struct {
    lv_obj_t *spinbox;
    void *value_ptr;      // 指向实际参数值的指针
    bool is_signed;       // 是否为有符号数
    int32_t min_val;
    int32_t max_val;
    int32_t last_value;   // 用于取消时恢复
} spinbox_binding_t;

#define MAX_SPINBOXES 24
static spinbox_binding_t spinbox_bindings[MAX_SPINBOXES] = {0};
static uint8_t spinbox_count = 0;

/* ========================================================================
 * 私有函数声明
 * ======================================================================== */

static void create_preprocess_tab(lv_obj_t *parent);
static void create_scan_window_tab(lv_obj_t *parent);
static void create_waveform_tab(lv_obj_t *parent);
static void create_acquisition_tab(lv_obj_t *parent);
static void create_sensitivity_tab(lv_obj_t *parent);
static void create_it_mode_tab(lv_obj_t *parent);
static void create_it_timing_tab(lv_obj_t *parent);
static void create_it_sensitivity_tab(lv_obj_t *parent);
static void create_calibration_tab(lv_obj_t *parent);
static void create_lsv_scan_tab(lv_obj_t *parent);
static void create_lsv_timing_tab(lv_obj_t *parent);
static void create_lsv_sensitivity_tab(lv_obj_t *parent);

static void init_param_row_grid(lv_obj_t *row);
static void center_text_in_ctrl_offset(lv_obj_t *obj, lv_part_t part, const lv_font_t *font, int16_t y_offset);
static void center_text_in_ctrl(lv_obj_t *obj, lv_part_t part, const lv_font_t *font);
static void style_param_spinbox(lv_obj_t *spinbox, const lv_font_t *font);
static void style_param_dropdown(lv_obj_t *dropdown, const lv_font_t *font);

static lv_obj_t* create_param_row(lv_obj_t *parent, const char *label_text,
                                   const char *unit, void *value_ptr, bool is_signed,
                                   int32_t min_val, int32_t max_val, int32_t step);
static lv_obj_t* create_time_param_row(lv_obj_t *parent, const char *label_text,
                                       void *value_ptr, lv_obj_t **unit_label_out,
                                       int32_t min_val, int32_t max_val, int32_t step);

static void btn_start_event_cb(lv_event_t *e);
static void btn_back_event_cb(lv_event_t *e);
static void btn_test_event_cb(lv_event_t *e);
static void spinbox_event_cb(lv_event_t *e);
static void keyboard_event_cb(lv_event_t *e);
static void it_mode_event_cb(lv_event_t *e);
static void it_time_unit_event_cb(lv_event_t *e);
static void spinbox_hide_cursor(lv_obj_t *spinbox);
static void keyboard_hint_set_value(lv_obj_t *ta);
static spinbox_binding_t *find_spinbox_binding(lv_obj_t *spinbox);
static void spinbox_trim_leading_zeros(lv_obj_t *spinbox);
static void params_set_keyboard_visible(bool visible);
static void calibration_update_status_label(void);
static void calibration_apply_event_cb(lv_event_t *e);
static void calibration_reset_event_cb(lv_event_t *e);
static void calibration_switch_event_cb(lv_event_t *e);

static void send_all_dpv_params(void);
static void send_all_it_params(void);
static bool send_all_lsv_params(void);
static void data_collect_task(void *arg);
static void start_experiment_task(void *arg);
void ui_params_stop_data_collect(void);
static void reset_params_view(void);
static void build_params_tabs(experiment_type_t exp_type);
static const char* time_unit_to_label(uint8_t unit);
static uint32_t time_unit_to_ms(uint8_t unit);
static int16_t current_uA_to_mv(int16_t current_ua);

/* ========================================================================
 * 样式定义
 * ======================================================================== */

#define COLOR_BG         0xEAF3F9
#define COLOR_PANEL      0xFFFFFF
#define COLOR_BORDER     0xD1E3F0
#define COLOR_ACCENT     0x1E88E5
#define COLOR_GREEN      0x26A69A
#define COLOR_ORANGE     0x00ACC1
#define COLOR_TEXT       0x2B3A42
#define COLOR_TEXT_LIGHT 0x5C6B74

#define PARAM_ROW_W      700
#define PARAM_ROW_H      50
#define PARAM_LABEL_W    180
#define PARAM_SPIN_W     120
#define PARAM_SPIN_H     40
#define PARAM_UNIT_W     85

/* ========================================================================
 * 公共接口实现
 * ======================================================================== */

lv_obj_t* ui_params_create(void)
{
    // 重置spinbox计数
    spinbox_count = 0;

    // 创建屏幕
    screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(screen, lv_color_hex(COLOR_BG), 0);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    // 创建标题
    title_label = lv_label_create(screen);
    lv_label_set_text(title_label, ui_tr("DPV Parameters", "DPV 参数"));
    lv_obj_set_style_text_font(title_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(title_label, lv_color_hex(COLOR_ACCENT), 0);
    lv_obj_align(title_label, LV_ALIGN_TOP_MID, 0, 8);

    // 选项卡视图在 ui_params_show 中根据实验类型动态创建

    // 创建按钮容器
    btn_container = lv_obj_create(screen);
    lv_obj_set_size(btn_container, 780, 55);
    lv_obj_align(btn_container, LV_ALIGN_BOTTOM_MID, 0, -5);
    lv_obj_set_style_bg_opa(btn_container, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(btn_container, 0, 0);
    lv_obj_set_flex_flow(btn_container, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn_container, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    // 返回按钮
    btn_back = lv_btn_create(btn_container);
    lv_obj_set_size(btn_back, 200, 48);
    lv_obj_set_style_bg_color(btn_back, lv_color_hex(0xB0BEC5), 0);
    lv_obj_set_style_bg_grad_color(btn_back, lv_color_hex(0xB0BEC5), 0);
    lv_obj_set_style_bg_grad_dir(btn_back, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_radius(btn_back, 8, 0);
    lv_obj_add_event_cb(btn_back, btn_back_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *back_label = lv_label_create(btn_back);
    lv_label_set_text(back_label, ui_tr("Back", "返回"));
    lv_obj_set_style_text_font(back_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(back_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(back_label);

    // RS485测试按钮
    btn_test = lv_btn_create(btn_container);
    lv_obj_set_size(btn_test, 200, 48);
    lv_obj_set_style_bg_color(btn_test, lv_color_hex(COLOR_ORANGE), 0);
    lv_obj_set_style_bg_grad_color(btn_test, lv_color_hex(COLOR_ORANGE), 0);
    lv_obj_set_style_bg_grad_dir(btn_test, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_radius(btn_test, 8, 0);
    lv_obj_add_event_cb(btn_test, btn_test_event_cb, LV_EVENT_CLICKED, NULL);

    test_label = lv_label_create(btn_test);
    lv_label_set_text(test_label, ui_tr("RS485 Test", "RS485 测试"));
    lv_obj_set_style_text_font(test_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(test_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(test_label);
    // 隐藏RS485测试按钮（保留功能代码，便于后续快速恢复）
    lv_obj_add_flag(btn_test, LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_IGNORE_LAYOUT);

    // 开始按钮
    btn_start = lv_btn_create(btn_container);
    lv_obj_set_size(btn_start, 200, 48);
    lv_obj_set_style_bg_color(btn_start, lv_color_hex(COLOR_ACCENT), 0);
    lv_obj_set_style_bg_grad_color(btn_start, lv_color_hex(COLOR_ACCENT), 0);
    lv_obj_set_style_bg_grad_dir(btn_start, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_radius(btn_start, 8, 0);
    lv_obj_add_event_cb(btn_start, btn_start_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *start_label = lv_label_create(btn_start);
    lv_label_set_text(start_label, ui_tr("Start", "开始"));
    lv_obj_set_style_text_font(start_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(start_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(start_label);

    // 创建虚拟数字键盘 (初始隐藏)
    keyboard = lv_keyboard_create(screen);
    lv_obj_set_size(keyboard, 780, 200);
    lv_obj_align(keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_keyboard_set_mode(keyboard, LV_KEYBOARD_MODE_NUMBER);
    lv_obj_add_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(keyboard, lv_color_hex(COLOR_PANEL), 0);
    lv_obj_add_event_cb(keyboard, keyboard_event_cb, LV_EVENT_ALL, NULL);

    // 键盘提示条（显示当前数值）
    keyboard_hint = lv_label_create(screen);
    lv_label_set_text(keyboard_hint, "");
    lv_obj_set_style_text_font(keyboard_hint, ui_font_16(), 0);
    lv_obj_set_style_text_color(keyboard_hint, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_align(keyboard_hint, LV_ALIGN_BOTTOM_MID, 0, -210);
    lv_obj_add_flag(keyboard_hint, LV_OBJ_FLAG_HIDDEN);

    return screen;
}

/* ========================================================================
 * 行布局辅助
 * ======================================================================== */

static void init_param_row_grid(lv_obj_t *row)
{
    static const lv_coord_t col_dsc[] = {
        PARAM_LABEL_W,
        PARAM_SPIN_W,
        PARAM_UNIT_W,
        LV_GRID_TEMPLATE_LAST
    };
    static const lv_coord_t row_dsc[] = { PARAM_ROW_H, LV_GRID_TEMPLATE_LAST };

    lv_obj_set_size(row, PARAM_ROW_W, PARAM_ROW_H);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_style_pad_column(row, 8, 0);
    lv_obj_set_layout(row, LV_LAYOUT_GRID);
    lv_obj_set_grid_dsc_array(row, col_dsc, row_dsc);
}

static void reset_params_view(void)
{
    if (tabview != NULL) {
        lv_obj_del(tabview);
        tabview = NULL;
    }

    spinbox_count = 0;
    loop_count_spinbox = NULL;

    sens_dropdown = NULL;
    dir_dropdown = NULL;
    enrich_unit_dropdown = NULL;
    pulse_width_unit_dropdown = NULL;
    pulse_period_unit_dropdown = NULL;
    sample_width_unit_dropdown = NULL;

    it_mode_dropdown = NULL;
    it_time_unit_dropdown = NULL;
    it_potential_spinbox = NULL;
    it_current_spinbox = NULL;
    it_sample_unit_label = NULL;
    it_run_unit_label = NULL;
    it_quiet_unit_label = NULL;
    calib_status_label = NULL;
    calib_enable_switch = NULL;
}

static void build_params_tabs(experiment_type_t exp_type)
{
    reset_params_view();

    // 创建选项卡视图
    tabview = lv_tabview_create(screen, LV_DIR_TOP, 36);
    lv_obj_set_size(tabview, 780, 365);
    lv_obj_align(tabview, LV_ALIGN_TOP_MID, 0, 38);
    lv_obj_set_style_bg_color(tabview, lv_color_hex(COLOR_PANEL), 0);
    lv_obj_set_style_border_width(tabview, 1, 0);
    lv_obj_set_style_border_color(tabview, lv_color_hex(COLOR_BORDER), 0);

    // 设置选项卡按钮样式
    lv_obj_t *tab_btns = lv_tabview_get_tab_btns(tabview);
    lv_obj_set_style_bg_color(tab_btns, lv_color_hex(COLOR_PANEL), 0);
    lv_obj_set_style_text_font(tab_btns, ui_font_16(), 0);
    lv_obj_set_style_text_color(tab_btns, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_style_text_color(tab_btns, lv_color_hex(COLOR_ACCENT), LV_PART_ITEMS | LV_STATE_CHECKED);

    if (exp_type == EXPERIMENT_TYPE_IT) {
        lv_obj_t *tab1 = lv_tabview_add_tab(tabview, ui_tr("Mode", "模式"));
        lv_obj_t *tab2 = lv_tabview_add_tab(tabview, ui_tr("Timing", "时间"));
        lv_obj_t *tab3 = lv_tabview_add_tab(tabview, ui_tr("Range", "量程"));
        lv_obj_t *tab4 = lv_tabview_add_tab(tabview, ui_tr("Calib", "校准"));

        lv_obj_clear_flag(tab1, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(tab2, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(tab3, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(tab4, LV_OBJ_FLAG_SCROLLABLE);

        create_it_mode_tab(tab1);
        create_it_timing_tab(tab2);
        create_it_sensitivity_tab(tab3);
        create_calibration_tab(tab4);
    } else if (exp_type == EXPERIMENT_TYPE_LSV) {
        lv_obj_t *tab1 = lv_tabview_add_tab(tabview, ui_tr("Scan", "扫描"));
        lv_obj_t *tab2 = lv_tabview_add_tab(tabview, ui_tr("Timing", "时间"));
        lv_obj_t *tab3 = lv_tabview_add_tab(tabview, ui_tr("Range", "量程"));
        lv_obj_t *tab4 = lv_tabview_add_tab(tabview, ui_tr("Calib", "校准"));

        lv_obj_clear_flag(tab1, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(tab2, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(tab3, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(tab4, LV_OBJ_FLAG_SCROLLABLE);

        create_lsv_scan_tab(tab1);
        create_lsv_timing_tab(tab2);
        create_lsv_sensitivity_tab(tab3);
        create_calibration_tab(tab4);
    } else {
        lv_obj_t *tab1 = lv_tabview_add_tab(tabview, ui_tr("Preprocess", "预处理"));
        lv_obj_t *tab2 = lv_tabview_add_tab(tabview, ui_tr("Scan", "扫描"));
        lv_obj_t *tab3 = lv_tabview_add_tab(tabview, ui_tr("Waveform", "波形"));
        lv_obj_t *tab4 = lv_tabview_add_tab(tabview, ui_tr("Acquire", "采集"));
        lv_obj_t *tab5 = lv_tabview_add_tab(tabview, ui_tr("Range", "量程"));
        lv_obj_t *tab6 = lv_tabview_add_tab(tabview, ui_tr("Calib", "校准"));

        lv_obj_clear_flag(tab1, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(tab2, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(tab3, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(tab4, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(tab5, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(tab6, LV_OBJ_FLAG_SCROLLABLE);

        create_preprocess_tab(tab1);
        create_scan_window_tab(tab2);
        create_waveform_tab(tab3);
        create_acquisition_tab(tab4);
        create_sensitivity_tab(tab5);
        create_calibration_tab(tab6);
    }

    current_params_type = exp_type;
}

void ui_params_show(experiment_type_t exp_type)
{
    // 根据实验类型更新标题
    const char *title = ui_get_experiment_name(exp_type);
    if (title_label != NULL) {
        char buf[64];
        snprintf(buf, sizeof(buf), ui_tr("%s Parameters", "%s 参数"), title);
        lv_label_set_text(title_label, buf);
    }

    if (tabview == NULL || current_params_type != exp_type) {
        build_params_tabs(exp_type);
    }

    // 更新所有spinbox显示值
    ui_context_t *ctx = ui_get_context();

    for (int i = 0; i < spinbox_count; i++) {
        if (spinbox_bindings[i].spinbox != NULL && spinbox_bindings[i].value_ptr != NULL) {
            int32_t value;
            if (spinbox_bindings[i].is_signed) {
                value = *((int16_t*)spinbox_bindings[i].value_ptr);
            } else {
                value = *((uint16_t*)spinbox_bindings[i].value_ptr);
            }
            lv_spinbox_set_value(spinbox_bindings[i].spinbox, value);
            spinbox_trim_leading_zeros(spinbox_bindings[i].spinbox);
        }
    }

    if (exp_type == EXPERIMENT_TYPE_IT) {
        it_params_t *params = &ctx->it_params;

        if (sens_dropdown != NULL) {
            lv_dropdown_set_selected(sens_dropdown, params->sensitivity);
        }
        if (it_mode_dropdown != NULL) {
            lv_dropdown_set_selected(it_mode_dropdown, params->mode == 0 ? 0 : 1);
            it_mode_event_cb(NULL);
        }
        if (it_time_unit_dropdown != NULL) {
            uint8_t sel = 1;
            if (params->time_unit == TIME_UNIT_MS) sel = 0;
            else if (params->time_unit == TIME_UNIT_S) sel = 1;
            else if (params->time_unit == TIME_UNIT_MIN) sel = 2;
            lv_dropdown_set_selected(it_time_unit_dropdown, sel);
            it_time_unit_event_cb(NULL);
        }
    } else if (exp_type == EXPERIMENT_TYPE_LSV) {
        lsv_params_t *params = &ctx->lsv_params;

        if (sens_dropdown != NULL) {
            lv_dropdown_set_selected(sens_dropdown, params->sensitivity);
        }
    } else {
        dpv_params_t *params = &ctx->dpv_params;

        // 更新下拉选择器
        if (sens_dropdown != NULL) {
            lv_dropdown_set_selected(sens_dropdown, params->sensitivity);
        }
        if (dir_dropdown != NULL) {
            // UI: 0=Negative, 1=Positive; Protocol: 1=Positive, 2=Negative
            lv_dropdown_set_selected(dir_dropdown, params->direction == DIR_POSITIVE ? 1 : 0);
        }
        if (enrich_unit_dropdown != NULL) {
            lv_dropdown_set_selected(enrich_unit_dropdown, params->enrich_time_unit == TIME_UNIT_S ? 1 : 0);
        }
        if (pulse_width_unit_dropdown != NULL) {
            lv_dropdown_set_selected(pulse_width_unit_dropdown, params->pulse_width_unit == TIME_UNIT_S ? 1 : 0);
        }
        if (pulse_period_unit_dropdown != NULL) {
            lv_dropdown_set_selected(pulse_period_unit_dropdown, params->pulse_period_unit == TIME_UNIT_S ? 1 : 0);
        }
        if (sample_width_unit_dropdown != NULL) {
            lv_dropdown_set_selected(sample_width_unit_dropdown, params->sample_width_unit == TIME_UNIT_S ? 1 : 0);
        }
    }

    calibration_update_status_label();
}

void ui_params_destroy(void)
{
    if (screen != NULL) {
        lv_obj_del(screen);
        screen = NULL;
        title_label = NULL;
        tabview = NULL;
        current_params_type = EXPERIMENT_TYPE_MAX;
        btn_container = NULL;
        btn_start = NULL;
        btn_back = NULL;
        btn_test = NULL;
        test_label = NULL;
        keyboard = NULL;
        keyboard_hint = NULL;
        sens_dropdown = NULL;
        dir_dropdown = NULL;
        enrich_unit_dropdown = NULL;
        pulse_width_unit_dropdown = NULL;
        pulse_period_unit_dropdown = NULL;
        sample_width_unit_dropdown = NULL;
        it_mode_dropdown = NULL;
        it_time_unit_dropdown = NULL;
        it_potential_spinbox = NULL;
        it_current_spinbox = NULL;
        it_sample_unit_label = NULL;
        it_run_unit_label = NULL;
        it_quiet_unit_label = NULL;
        calib_status_label = NULL;
        calib_enable_switch = NULL;
        spinbox_count = 0;
    }
}

void ui_params_get_values(dpv_params_t *params)
{
    ui_context_t *ctx = ui_get_context();

    // 从spinbox读取值
    for (int i = 0; i < spinbox_count; i++) {
        if (spinbox_bindings[i].spinbox != NULL && spinbox_bindings[i].value_ptr != NULL) {
            int32_t value = lv_spinbox_get_value(spinbox_bindings[i].spinbox);
            if (spinbox_bindings[i].is_signed) {
                *((int16_t*)spinbox_bindings[i].value_ptr) = (int16_t)value;
            } else {
                *((uint16_t*)spinbox_bindings[i].value_ptr) = (uint16_t)value;
            }
        }
    }

    if (ctx->exp_type == EXPERIMENT_TYPE_IT) {
        // 读取模式
        if (it_mode_dropdown != NULL) {
            ctx->it_params.mode = (lv_dropdown_get_selected(it_mode_dropdown) == 1) ? 1 : 0;
        }

        // 读取时间单位
        if (it_time_unit_dropdown != NULL) {
            uint8_t sel = lv_dropdown_get_selected(it_time_unit_dropdown);
            ctx->it_params.time_unit = (sel == 0) ? TIME_UNIT_MS : (sel == 1 ? TIME_UNIT_S : TIME_UNIT_MIN);
        }

        // 读取灵敏度
        if (sens_dropdown != NULL) {
            ctx->it_params.sensitivity = lv_dropdown_get_selected(sens_dropdown);
        }

        // 计算总点数
        ctx->it_params.total_points = ui_calculate_it_points(&ctx->it_params);
        return;
    }

    if (ctx->exp_type == EXPERIMENT_TYPE_LSV) {
        if (sens_dropdown != NULL) {
            ctx->lsv_params.sensitivity = lv_dropdown_get_selected(sens_dropdown);
        }

        ctx->lsv_params.total_points = ui_calculate_lsv_points(&ctx->lsv_params);
        return;
    }

    // 读取灵敏度
    if (sens_dropdown != NULL) {
        ctx->dpv_params.sensitivity = lv_dropdown_get_selected(sens_dropdown);
    }

    // 读取方向 (UI: 0=Negative, 1=Positive -> Protocol: 2=Negative, 1=Positive)
    if (dir_dropdown != NULL) {
        uint8_t sel = lv_dropdown_get_selected(dir_dropdown);
        ctx->dpv_params.direction = (sel == 1) ? DIR_POSITIVE : DIR_NEGATIVE;
    }

    // 读取时间单位
    if (enrich_unit_dropdown != NULL) {
        ctx->dpv_params.enrich_time_unit = (lv_dropdown_get_selected(enrich_unit_dropdown) == 1) ? TIME_UNIT_S : TIME_UNIT_MS;
    }
    if (pulse_width_unit_dropdown != NULL) {
        ctx->dpv_params.pulse_width_unit = (lv_dropdown_get_selected(pulse_width_unit_dropdown) == 1) ? TIME_UNIT_S : TIME_UNIT_MS;
    }
    if (pulse_period_unit_dropdown != NULL) {
        ctx->dpv_params.pulse_period_unit = (lv_dropdown_get_selected(pulse_period_unit_dropdown) == 1) ? TIME_UNIT_S : TIME_UNIT_MS;
    }
    if (sample_width_unit_dropdown != NULL) {
        ctx->dpv_params.sample_width_unit = (lv_dropdown_get_selected(sample_width_unit_dropdown) == 1) ? TIME_UNIT_S : TIME_UNIT_MS;
    }

    // 计算总点数
    ctx->dpv_params.total_points = ui_calculate_dpv_points(&ctx->dpv_params);

    // 复制到输出
    if (params != NULL) {
        *params = ctx->dpv_params;
    }
}

void ui_params_set_defaults(dpv_params_t *params)
{
    // === 预处理参数 ===
    params->enrich_mv = 100;            // 富集电位 100mV
    params->enrich_time = 10;           // 富集时间 10秒
    params->enrich_time_unit = TIME_UNIT_S;
    params->quiet_time_s = 0;           // 静止时间 0秒(默认不单独静置)

    // === 扫描窗口参数 ===
    params->start_mv = -200;            // 初始电位 -200mV
    params->end_mv = 200;               // 终止电位 +200mV
    params->direction = DIR_POSITIVE;   // 正向扫描

    // === DPV波形参数 ===
    params->step_mv = 10;                // 电位增量 5mV
    params->pulse_amp_mv = 50;          // 脉冲幅度 50mV
    params->pulse_width = 50;           // 脉冲宽度 50ms
    params->pulse_width_unit = TIME_UNIT_MS;
    params->pulse_period = 200;         // 脉冲周期 200ms
    params->pulse_period_unit = TIME_UNIT_MS;
    params->sample_width = 20;          // 取样宽度 20ms
    params->sample_width_unit = TIME_UNIT_MS;

    // === 采集规模参数 ===
    params->pulse_count = 200;          // 脉冲周期总数
    params->loop_count = 1;             // 循环次数

    // === 灵敏度参数 ===
    params->sensitivity = 4;            // 100uA档

    // === 计算值 ===
    params->total_points = 0;           // 启动时计算
}

void ui_lsv_params_set_defaults(lsv_params_t *params)
{
    if (params == NULL) {
        return;
    }

    params->start_mv = -500;           // 初始电位 (mV)
    params->end_mv = 500;              // 终止电位 (mV)
    params->scan_rate_mv_s = 50;       // 扫描速度 (mV/s)
    params->sample_interval_mv = 1;    // 采样间隔 (mV)
    params->quiet_time_s = 0;          // 静置时间 (s)
    params->sensitivity = 4;           // 100uA档
    params->filter_param = 0;          // 滤波参数 (保留)
    params->total_points = 0;          // 启动时计算
}

void ui_it_params_set_defaults(it_params_t *params)
{
    if (params == NULL) {
        return;
    }

    params->mode = 0;                  // 默认恒电位
    params->setpoint_mv = 0;           // 0 mV
    params->setpoint_ua = 100;         // 100 uA

    params->sample_interval = 1;       // 1 s
    params->run_time = 60;             // 60 s
    params->quiet_time = 0;            // 0 s
    params->time_unit = TIME_UNIT_S;   // 秒

    params->sensitivity = 4;           // 100uA档
    params->total_points = 0;          // 启动时计算
}

/* ========================================================================
 * 选项卡内容创建
 * ======================================================================== */

/**
 * @brief 创建预处理选项卡内容
 * 参数：富集电位、富集时间(+单位)、静止时间
 */
static void create_preprocess_tab(lv_obj_t *parent)
{
    ui_context_t *ctx = ui_get_context();
    dpv_params_t *params = &ctx->dpv_params;

    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(parent, 15, 0);
    lv_obj_set_style_pad_row(parent, 12, 0);

    // 富集电位
    create_param_row(parent, ui_tr("Enrich Potential", "富集电位"), "mV", &params->enrich_mv, true, -3300, 3300, 10);

    // 富集时间 + 单位
    lv_obj_t *row = lv_obj_create(parent);
    init_param_row_grid(row);

    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, ui_tr("Enrich Time", "富集时间"));
    lv_obj_set_style_text_color(label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_style_text_font(label, ui_font_16(), 0);
    lv_obj_set_width(label, PARAM_LABEL_W);
    lv_obj_set_grid_cell(label, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    lv_obj_t *spinbox = lv_spinbox_create(row);
    lv_spinbox_set_range(spinbox, 0, 9999);
    lv_spinbox_set_value(spinbox, params->enrich_time);
    lv_spinbox_set_step(spinbox, 1);
    lv_spinbox_set_digit_format(spinbox, 4, 0);
    lv_obj_set_width(spinbox, PARAM_SPIN_W);
    lv_obj_set_height(spinbox, PARAM_SPIN_H);
    style_param_spinbox(spinbox, ui_font_number_20());
    lv_obj_set_style_border_width(spinbox, 1, 0);
    lv_obj_set_style_border_color(spinbox, lv_color_hex(COLOR_BORDER), 0);
    lv_obj_clear_flag(spinbox, LV_OBJ_FLAG_SCROLLABLE);
    lv_textarea_set_one_line(spinbox, true);
    lv_textarea_set_align(spinbox, LV_TEXT_ALIGN_RIGHT);
    spinbox_hide_cursor(spinbox);
    spinbox_trim_leading_zeros(spinbox);
    lv_obj_add_event_cb(spinbox, spinbox_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_set_grid_cell(spinbox, LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    // 绑定spinbox
    if (spinbox_count < MAX_SPINBOXES) {
        spinbox_bindings[spinbox_count].spinbox = spinbox;
        spinbox_bindings[spinbox_count].value_ptr = &params->enrich_time;
        spinbox_bindings[spinbox_count].is_signed = false;
        spinbox_bindings[spinbox_count].min_val = 0;
        spinbox_bindings[spinbox_count].max_val = 9999;
        spinbox_bindings[spinbox_count].last_value = params->enrich_time;
        spinbox_count++;
    }

    // 时间单位下拉框
    enrich_unit_dropdown = lv_dropdown_create(row);
    lv_dropdown_set_options(enrich_unit_dropdown, "ms\ns");
    lv_dropdown_set_selected(enrich_unit_dropdown, params->enrich_time_unit == TIME_UNIT_S ? 1 : 0);
    lv_obj_set_width(enrich_unit_dropdown, PARAM_UNIT_W);
    lv_obj_set_height(enrich_unit_dropdown, PARAM_SPIN_H);
    style_param_dropdown(enrich_unit_dropdown, &lv_font_montserrat_16);
    center_text_in_ctrl_offset(enrich_unit_dropdown, LV_PART_MAIN, &lv_font_montserrat_16, -1);
    lv_obj_set_grid_cell(enrich_unit_dropdown, LV_GRID_ALIGN_START, 2, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    // 静止时间
    create_param_row(parent, ui_tr("Quiet Time", "静止时间"), "s", &params->quiet_time_s, false, 0, 600, 1);
}

/**
 * @brief 创建扫描窗口选项卡内容
 * 参数：初始电位、终止电位、方向
 */
static void create_scan_window_tab(lv_obj_t *parent)
{
    ui_context_t *ctx = ui_get_context();
    dpv_params_t *params = &ctx->dpv_params;

    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(parent, 15, 0);
    lv_obj_set_style_pad_row(parent, 12, 0);

    // 初始电位
    create_param_row(parent, ui_tr("Initial Potential", "初始电位"), "mV", &params->start_mv, true, -3300, 3300, 10);

    // 终止电位
    create_param_row(parent, ui_tr("End Potential", "终止电位"), "mV", &params->end_mv, true, -3300, 3300, 10);

    // 方向
    lv_obj_t *row = lv_obj_create(parent);
    init_param_row_grid(row);

    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, ui_tr("Scan Direction", "扫描方向"));
    lv_obj_set_style_text_color(label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_style_text_font(label, ui_font_16(), 0);
    lv_obj_set_width(label, PARAM_LABEL_W);
    lv_obj_set_grid_cell(label, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    dir_dropdown = lv_dropdown_create(row);
    lv_dropdown_set_options(dir_dropdown, ui_tr("Negative\nPositive", "负向\n正向"));
    lv_dropdown_set_selected(dir_dropdown, params->direction == DIR_POSITIVE ? 1 : 0);
    lv_obj_set_width(dir_dropdown, PARAM_SPIN_W);
    lv_obj_set_height(dir_dropdown, PARAM_SPIN_H);
    style_param_dropdown(dir_dropdown, ui_font_16());
    lv_obj_set_grid_cell(dir_dropdown, LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);
}

/**
 * @brief 创建DPV波形选项卡内容
 * 参数：电位增量、脉冲幅度、脉冲宽度、脉冲周期、取样宽度
 */
static void create_waveform_tab(lv_obj_t *parent)
{
    ui_context_t *ctx = ui_get_context();
    dpv_params_t *params = &ctx->dpv_params;

    // 使用滚动容器，因为参数较多
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(parent, 15, 0);
    lv_obj_set_style_pad_row(parent, 12, 0);
    lv_obj_add_flag(parent, LV_OBJ_FLAG_SCROLLABLE);

    // 电位增量
    create_param_row(parent, ui_tr("Step Potential", "电位增量"), "mV", &params->step_mv, false, 1, 100, 1);

    // 脉冲幅度
    create_param_row(parent, ui_tr("Pulse Amplitude", "脉冲幅度"), "mV", &params->pulse_amp_mv, false, 10, 500, 5);

    // 脉冲宽度 + 单位
    lv_obj_t *row1 = lv_obj_create(parent);
    init_param_row_grid(row1);

    lv_obj_t *lbl1 = lv_label_create(row1);
    lv_label_set_text(lbl1, ui_tr("Pulse Width", "脉冲宽度"));
    lv_obj_set_style_text_color(lbl1, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_style_text_font(lbl1, ui_font_16(), 0);
    lv_obj_set_width(lbl1, PARAM_LABEL_W);
    lv_obj_set_grid_cell(lbl1, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    lv_obj_t *sb1 = lv_spinbox_create(row1);
    lv_spinbox_set_range(sb1, 1, 9999);
    lv_spinbox_set_value(sb1, params->pulse_width);
    lv_spinbox_set_digit_format(sb1, 4, 0);
    lv_obj_set_width(sb1, PARAM_SPIN_W);
    lv_obj_set_height(sb1, PARAM_SPIN_H);
    style_param_spinbox(sb1, ui_font_number_20());
    lv_obj_set_style_border_width(sb1, 1, 0);
    lv_obj_set_style_border_color(sb1, lv_color_hex(COLOR_BORDER), 0);
    lv_obj_clear_flag(sb1, LV_OBJ_FLAG_SCROLLABLE);
    lv_textarea_set_one_line(sb1, true);
    lv_textarea_set_align(sb1, LV_TEXT_ALIGN_RIGHT);
    spinbox_hide_cursor(sb1);
    spinbox_trim_leading_zeros(sb1);
    lv_obj_add_event_cb(sb1, spinbox_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_set_grid_cell(sb1, LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    if (spinbox_count < MAX_SPINBOXES) {
        spinbox_bindings[spinbox_count].spinbox = sb1;
        spinbox_bindings[spinbox_count].value_ptr = &params->pulse_width;
        spinbox_bindings[spinbox_count].is_signed = false;
        spinbox_bindings[spinbox_count].min_val = 1;
        spinbox_bindings[spinbox_count].max_val = 9999;
        spinbox_bindings[spinbox_count].last_value = params->pulse_width;
        spinbox_count++;
    }

    pulse_width_unit_dropdown = lv_dropdown_create(row1);
    lv_dropdown_set_options(pulse_width_unit_dropdown, "ms\ns");
    lv_dropdown_set_selected(pulse_width_unit_dropdown, params->pulse_width_unit == TIME_UNIT_S ? 1 : 0);
    lv_obj_set_width(pulse_width_unit_dropdown, PARAM_UNIT_W);
    lv_obj_set_height(pulse_width_unit_dropdown, PARAM_SPIN_H);
    style_param_dropdown(pulse_width_unit_dropdown, &lv_font_montserrat_16);
    center_text_in_ctrl_offset(pulse_width_unit_dropdown, LV_PART_MAIN, &lv_font_montserrat_16, -1);
    lv_obj_set_grid_cell(pulse_width_unit_dropdown, LV_GRID_ALIGN_START, 2, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    // 脉冲周期 + 单位
    lv_obj_t *row2 = lv_obj_create(parent);
    init_param_row_grid(row2);

    lv_obj_t *lbl2 = lv_label_create(row2);
    lv_label_set_text(lbl2, ui_tr("Pulse Period", "脉冲周期"));
    lv_obj_set_style_text_color(lbl2, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_style_text_font(lbl2, ui_font_16(), 0);
    lv_obj_set_width(lbl2, PARAM_LABEL_W);
    lv_obj_set_grid_cell(lbl2, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    lv_obj_t *sb2 = lv_spinbox_create(row2);
    lv_spinbox_set_range(sb2, 1, 9999);
    lv_spinbox_set_value(sb2, params->pulse_period);
    lv_spinbox_set_digit_format(sb2, 4, 0);
    lv_obj_set_width(sb2, PARAM_SPIN_W);
    lv_obj_set_height(sb2, PARAM_SPIN_H);
    style_param_spinbox(sb2, ui_font_number_20());
    lv_obj_set_style_border_width(sb2, 1, 0);
    lv_obj_set_style_border_color(sb2, lv_color_hex(COLOR_BORDER), 0);
    lv_obj_clear_flag(sb2, LV_OBJ_FLAG_SCROLLABLE);
    lv_textarea_set_one_line(sb2, true);
    lv_textarea_set_align(sb2, LV_TEXT_ALIGN_RIGHT);
    spinbox_hide_cursor(sb2);
    spinbox_trim_leading_zeros(sb2);
    lv_obj_add_event_cb(sb2, spinbox_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_set_grid_cell(sb2, LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    if (spinbox_count < MAX_SPINBOXES) {
        spinbox_bindings[spinbox_count].spinbox = sb2;
        spinbox_bindings[spinbox_count].value_ptr = &params->pulse_period;
        spinbox_bindings[spinbox_count].is_signed = false;
        spinbox_bindings[spinbox_count].min_val = 1;
        spinbox_bindings[spinbox_count].max_val = 9999;
        spinbox_bindings[spinbox_count].last_value = params->pulse_period;
        spinbox_count++;
    }

    pulse_period_unit_dropdown = lv_dropdown_create(row2);
    lv_dropdown_set_options(pulse_period_unit_dropdown, "ms\ns");
    lv_dropdown_set_selected(pulse_period_unit_dropdown, params->pulse_period_unit == TIME_UNIT_S ? 1 : 0);
    lv_obj_set_width(pulse_period_unit_dropdown, PARAM_UNIT_W);
    lv_obj_set_height(pulse_period_unit_dropdown, PARAM_SPIN_H);
    style_param_dropdown(pulse_period_unit_dropdown, &lv_font_montserrat_16);
    center_text_in_ctrl_offset(pulse_period_unit_dropdown, LV_PART_MAIN, &lv_font_montserrat_16, -1);
    lv_obj_set_grid_cell(pulse_period_unit_dropdown, LV_GRID_ALIGN_START, 2, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    // 取样宽度 + 单位
    lv_obj_t *row3 = lv_obj_create(parent);
    init_param_row_grid(row3);

    lv_obj_t *lbl3 = lv_label_create(row3);
    lv_label_set_text(lbl3, ui_tr("Sample Width", "取样宽度"));
    lv_obj_set_style_text_color(lbl3, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_style_text_font(lbl3, ui_font_16(), 0);
    lv_obj_set_width(lbl3, PARAM_LABEL_W);
    lv_obj_set_grid_cell(lbl3, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    lv_obj_t *sb3 = lv_spinbox_create(row3);
    lv_spinbox_set_range(sb3, 1, 9999);
    lv_spinbox_set_value(sb3, params->sample_width);
    lv_spinbox_set_digit_format(sb3, 4, 0);
    lv_obj_set_width(sb3, PARAM_SPIN_W);
    lv_obj_set_height(sb3, PARAM_SPIN_H);
    style_param_spinbox(sb3, ui_font_number_20());
    lv_obj_set_style_border_width(sb3, 1, 0);
    lv_obj_set_style_border_color(sb3, lv_color_hex(COLOR_BORDER), 0);
    lv_obj_clear_flag(sb3, LV_OBJ_FLAG_SCROLLABLE);
    lv_textarea_set_one_line(sb3, true);
    lv_textarea_set_align(sb3, LV_TEXT_ALIGN_RIGHT);
    spinbox_hide_cursor(sb3);
    spinbox_trim_leading_zeros(sb3);
    lv_obj_add_event_cb(sb3, spinbox_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_set_grid_cell(sb3, LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    if (spinbox_count < MAX_SPINBOXES) {
        spinbox_bindings[spinbox_count].spinbox = sb3;
        spinbox_bindings[spinbox_count].value_ptr = &params->sample_width;
        spinbox_bindings[spinbox_count].is_signed = false;
        spinbox_bindings[spinbox_count].min_val = 1;
        spinbox_bindings[spinbox_count].max_val = 9999;
        spinbox_bindings[spinbox_count].last_value = params->sample_width;
        spinbox_count++;
    }

    sample_width_unit_dropdown = lv_dropdown_create(row3);
    lv_dropdown_set_options(sample_width_unit_dropdown, "ms\ns");
    lv_dropdown_set_selected(sample_width_unit_dropdown, params->sample_width_unit == TIME_UNIT_S ? 1 : 0);
    lv_obj_set_width(sample_width_unit_dropdown, PARAM_UNIT_W);
    lv_obj_set_height(sample_width_unit_dropdown, PARAM_SPIN_H);
    style_param_dropdown(sample_width_unit_dropdown, &lv_font_montserrat_16);
    center_text_in_ctrl_offset(sample_width_unit_dropdown, LV_PART_MAIN, &lv_font_montserrat_16, -1);
    lv_obj_set_grid_cell(sample_width_unit_dropdown, LV_GRID_ALIGN_START, 2, 1, LV_GRID_ALIGN_CENTER, 0, 1);
}

/**
 * @brief 创建采集规模选项卡内容
 * 参数：脉冲周期总数、循环次数
 */
static void create_acquisition_tab(lv_obj_t *parent)
{
    ui_context_t *ctx = ui_get_context();
    dpv_params_t *params = &ctx->dpv_params;

    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(parent, 15, 0);
    lv_obj_set_style_pad_row(parent, 12, 0);

    // 脉冲周期总数
    create_param_row(parent, ui_tr("Pulse Count", "脉冲总数"), "", &params->pulse_count, false, 1, 9999, 10);

    // 循环次数
    lv_obj_t *row = lv_obj_create(parent);
    init_param_row_grid(row);

    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, ui_tr("Loop Count", "循环次数"));
    lv_obj_set_style_text_color(label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_style_text_font(label, ui_font_16(), 0);
    lv_obj_set_width(label, PARAM_LABEL_W);
    lv_obj_set_grid_cell(label, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    lv_obj_t *spinbox = lv_spinbox_create(row);
    lv_spinbox_set_range(spinbox, 1, 99);
    lv_spinbox_set_value(spinbox, params->loop_count);
    lv_spinbox_set_step(spinbox, 1);
    lv_spinbox_set_digit_format(spinbox, 2, 0);
    lv_obj_set_width(spinbox, PARAM_SPIN_W);
    lv_obj_set_height(spinbox, PARAM_SPIN_H);
    style_param_spinbox(spinbox, ui_font_number_20());
    lv_obj_set_style_border_width(spinbox, 1, 0);
    lv_obj_set_style_border_color(spinbox, lv_color_hex(COLOR_BORDER), 0);
    lv_obj_clear_flag(spinbox, LV_OBJ_FLAG_SCROLLABLE);
    lv_textarea_set_one_line(spinbox, true);
    lv_textarea_set_align(spinbox, LV_TEXT_ALIGN_RIGHT);
    spinbox_hide_cursor(spinbox);
    spinbox_trim_leading_zeros(spinbox);
    lv_obj_add_event_cb(spinbox, spinbox_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_set_grid_cell(spinbox, LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    // 循环次数是uint8_t，需要特殊处理
    // 这里直接用params->loop_count的地址，但因为是uint8_t，我们在读取时需要特殊处理
    // 暂时不加入bindings，手动处理
    loop_count_spinbox = spinbox;
    loop_count_last_value = params->loop_count;
}

/**
 * @brief 创建灵敏度选项卡内容
 * 参数：灵敏度档位(0~7)
 */
static void create_sensitivity_tab(lv_obj_t *parent)
{
    ui_context_t *ctx = ui_get_context();
    dpv_params_t *params = &ctx->dpv_params;

    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(parent, 15, 0);
    lv_obj_set_style_pad_row(parent, 12, 0);

    // 灵敏度选择
    lv_obj_t *row = lv_obj_create(parent);
    init_param_row_grid(row);

    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, ui_tr("Sensitivity Level", "灵敏度档位"));
    lv_obj_set_style_text_color(label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_style_text_font(label, ui_font_16(), 0);
    lv_obj_set_width(label, PARAM_LABEL_W);
    lv_obj_set_grid_cell(label, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    sens_dropdown = lv_dropdown_create(row);
    lv_dropdown_set_options(sens_dropdown,
        "0: 50mA\n1: 5mA\n2: 1mA\n3: 500uA\n4: 100uA\n5: 50uA\n6: 25uA\n7: 10uA");
    lv_dropdown_set_selected(sens_dropdown, params->sensitivity);
    lv_obj_set_width(sens_dropdown, PARAM_SPIN_W);
    lv_obj_set_height(sens_dropdown, PARAM_SPIN_H);
    style_param_dropdown(sens_dropdown, ui_font_16());
    lv_obj_set_grid_cell(sens_dropdown, LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);
}

/**
 * @brief 创建i-t模式选项卡内容
 */
static void create_it_mode_tab(lv_obj_t *parent)
{
    ui_context_t *ctx = ui_get_context();
    it_params_t *params = &ctx->it_params;

    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(parent, 15, 0);
    lv_obj_set_style_pad_row(parent, 12, 0);

    // 模式选择
    lv_obj_t *row = lv_obj_create(parent);
    init_param_row_grid(row);

    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, ui_tr("Control Mode", "控制模式"));
    lv_obj_set_style_text_color(label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_style_text_font(label, ui_font_16(), 0);
    lv_obj_set_width(label, PARAM_LABEL_W);
    lv_obj_set_grid_cell(label, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    it_mode_dropdown = lv_dropdown_create(row);
    lv_dropdown_set_options(it_mode_dropdown, ui_tr("Potentio\nGalvano", "恒电位\n恒电流"));
    lv_dropdown_set_selected(it_mode_dropdown, params->mode == 0 ? 0 : 1);
    lv_obj_set_width(it_mode_dropdown, PARAM_SPIN_W);
    lv_obj_set_height(it_mode_dropdown, PARAM_SPIN_H);
    style_param_dropdown(it_mode_dropdown, ui_font_16());
    lv_obj_set_grid_cell(it_mode_dropdown, LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);
    lv_obj_add_event_cb(it_mode_dropdown, it_mode_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    // 占位单位列
    lv_obj_t *unit_label = lv_label_create(row);
    lv_label_set_text(unit_label, "");
    lv_obj_set_style_text_color(unit_label, lv_color_hex(COLOR_TEXT_LIGHT), 0);
    lv_obj_set_style_text_font(unit_label, ui_font_16(), 0);
    lv_obj_set_width(unit_label, PARAM_UNIT_W);
    lv_obj_set_grid_cell(unit_label, LV_GRID_ALIGN_START, 2, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    // 恒电位设定
    it_potential_spinbox = create_param_row(parent, ui_tr("Set Potential", "设定电位"), "mV",
                                            &params->setpoint_mv, true, -3300, 3300, 10);

    // 恒电流设定
    it_current_spinbox = create_param_row(parent, ui_tr("Set Current", "设定电流"), "uA",
                                          &params->setpoint_ua, true, -330, 330, 1);

    it_mode_event_cb(NULL);
}

/**
 * @brief 创建i-t时间选项卡内容
 */
static void create_it_timing_tab(lv_obj_t *parent)
{
    ui_context_t *ctx = ui_get_context();
    it_params_t *params = &ctx->it_params;

    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(parent, 15, 0);
    lv_obj_set_style_pad_row(parent, 12, 0);

    // 时间单位选择
    lv_obj_t *row = lv_obj_create(parent);
    init_param_row_grid(row);

    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, ui_tr("Time Unit", "时间单位"));
    lv_obj_set_style_text_color(label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_style_text_font(label, ui_font_16(), 0);
    lv_obj_set_width(label, PARAM_LABEL_W);
    lv_obj_set_grid_cell(label, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    it_time_unit_dropdown = lv_dropdown_create(row);
    lv_dropdown_set_options(it_time_unit_dropdown, "ms\ns\nmin");
    uint8_t sel = 1;
    if (params->time_unit == TIME_UNIT_MS) sel = 0;
    else if (params->time_unit == TIME_UNIT_S) sel = 1;
    else if (params->time_unit == TIME_UNIT_MIN) sel = 2;
    lv_dropdown_set_selected(it_time_unit_dropdown, sel);
    lv_obj_set_width(it_time_unit_dropdown, PARAM_SPIN_W);
    lv_obj_set_height(it_time_unit_dropdown, PARAM_SPIN_H);
    style_param_dropdown(it_time_unit_dropdown, &lv_font_montserrat_16);
    center_text_in_ctrl_offset(it_time_unit_dropdown, LV_PART_MAIN, &lv_font_montserrat_16, -1);
    lv_obj_set_grid_cell(it_time_unit_dropdown, LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);
    lv_obj_add_event_cb(it_time_unit_dropdown, it_time_unit_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t *unit_placeholder = lv_label_create(row);
    lv_label_set_text(unit_placeholder, "");
    lv_obj_set_style_text_color(unit_placeholder, lv_color_hex(COLOR_TEXT_LIGHT), 0);
    lv_obj_set_style_text_font(unit_placeholder, ui_font_16(), 0);
    lv_obj_set_width(unit_placeholder, PARAM_UNIT_W);
    lv_obj_set_grid_cell(unit_placeholder, LV_GRID_ALIGN_START, 2, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    // 采样间隔
    create_time_param_row(parent, ui_tr("Sample Interval", "采样间隔"), &params->sample_interval,
                          &it_sample_unit_label, 1, 32767, 1);

    // 运行时间
    create_time_param_row(parent, ui_tr("Run Time", "运行时间"), &params->run_time,
                          &it_run_unit_label, 1, 32767, 1);

    // 静置时间
    create_time_param_row(parent, ui_tr("Quiet Time", "静止时间"), &params->quiet_time,
                          &it_quiet_unit_label, 0, 32767, 1);

    it_time_unit_event_cb(NULL);
}

/**
 * @brief 创建i-t灵敏度选项卡内容
 */
static void create_it_sensitivity_tab(lv_obj_t *parent)
{
    ui_context_t *ctx = ui_get_context();
    it_params_t *params = &ctx->it_params;

    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(parent, 15, 0);
    lv_obj_set_style_pad_row(parent, 12, 0);

    lv_obj_t *row = lv_obj_create(parent);
    init_param_row_grid(row);

    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, ui_tr("Sensitivity Level", "灵敏度档位"));
    lv_obj_set_style_text_color(label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_style_text_font(label, ui_font_16(), 0);
    lv_obj_set_width(label, PARAM_LABEL_W);
    lv_obj_set_grid_cell(label, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    sens_dropdown = lv_dropdown_create(row);
    lv_dropdown_set_options(sens_dropdown,
        "0: 50mA\n1: 5mA\n2: 1mA\n3: 500uA\n4: 100uA\n5: 50uA\n6: 25uA\n7: 10uA");
    lv_dropdown_set_selected(sens_dropdown, params->sensitivity);
    lv_obj_set_width(sens_dropdown, PARAM_SPIN_W);
    lv_obj_set_height(sens_dropdown, PARAM_SPIN_H);
    style_param_dropdown(sens_dropdown, ui_font_16());
    lv_obj_set_grid_cell(sens_dropdown, LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);
}

/**
 * @brief 创建两点线性校准选项卡内容
 */
static void create_calibration_tab(lv_obj_t *parent)
{
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(parent, 15, 0);
    lv_obj_set_style_pad_row(parent, 10, 0);
    lv_obj_add_flag(parent, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *info = lv_label_create(parent);
    lv_label_set_text(info, ui_tr(
        "Two-point calibration (Vout = a * Vset + b)\n"
        "Enter setpoint and measured output in mV.",
        "两点校准 (Vout = a * Vset + b)\n"
        "请输入设定值与实测值 (mV)."));
    lv_obj_set_style_text_color(info, lv_color_hex(0x666666), 0);
    lv_obj_set_style_text_font(info, ui_font_16(), 0);
    lv_obj_set_style_text_line_space(info, 4, 0);

    lv_obj_t *label_a = lv_label_create(parent);
    lv_label_set_text(label_a, ui_tr("Point A", "点 A"));
    lv_obj_set_style_text_color(label_a, lv_color_hex(COLOR_ACCENT), 0);
    lv_obj_set_style_text_font(label_a, ui_font_16(), 0);

    create_param_row(parent, ui_tr("Set A", "设定 A"), "mV", &calib_set1_mv, true, -3300, 3300, 1);
    create_param_row(parent, ui_tr("Measured A", "实测 A"), "mV", &calib_meas1_mv, true, -3300, 3300, 1);

    lv_obj_t *label_b = lv_label_create(parent);
    lv_label_set_text(label_b, ui_tr("Point B", "点 B"));
    lv_obj_set_style_text_color(label_b, lv_color_hex(COLOR_ACCENT), 0);
    lv_obj_set_style_text_font(label_b, ui_font_16(), 0);

    create_param_row(parent, ui_tr("Set B", "设定 B"), "mV", &calib_set2_mv, true, -3300, 3300, 1);
    create_param_row(parent, ui_tr("Measured B", "实测 B"), "mV", &calib_meas2_mv, true, -3300, 3300, 1);

    lv_obj_t *row = lv_obj_create(parent);
    init_param_row_grid(row);

    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, ui_tr("Enable Calibration", "启用校准"));
    lv_obj_set_style_text_color(label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_style_text_font(label, ui_font_16(), 0);
    lv_obj_set_width(label, PARAM_LABEL_W);
    lv_obj_set_grid_cell(label, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    calib_enable_switch = lv_switch_create(row);
    lv_obj_set_size(calib_enable_switch, 60, 28);
    lv_obj_set_grid_cell(calib_enable_switch, LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);
    lv_obj_add_event_cb(calib_enable_switch, calibration_switch_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t *unit_placeholder = lv_label_create(row);
    lv_label_set_text(unit_placeholder, "");
    lv_obj_set_style_text_color(unit_placeholder, lv_color_hex(COLOR_TEXT_LIGHT), 0);
    lv_obj_set_style_text_font(unit_placeholder, ui_font_16(), 0);
    lv_obj_set_width(unit_placeholder, PARAM_UNIT_W);
    lv_obj_set_grid_cell(unit_placeholder, LV_GRID_ALIGN_START, 2, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    lv_obj_t *btn_row = lv_obj_create(parent);
    lv_obj_set_size(btn_row, PARAM_ROW_W, 50);
    lv_obj_set_style_bg_opa(btn_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(btn_row, 0, 0);
    lv_obj_set_style_pad_all(btn_row, 0, 0);
    lv_obj_set_flex_flow(btn_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn_row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *btn_apply = lv_btn_create(btn_row);
    lv_obj_set_size(btn_apply, 240, 44);
    lv_obj_set_style_bg_color(btn_apply, lv_color_hex(COLOR_ACCENT), 0);
    lv_obj_set_style_bg_grad_color(btn_apply, lv_color_hex(COLOR_ACCENT), 0);
    lv_obj_set_style_radius(btn_apply, 8, 0);
    lv_obj_add_event_cb(btn_apply, calibration_apply_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *apply_label = lv_label_create(btn_apply);
    lv_label_set_text(apply_label, ui_tr("Compute & Save", "计算并保存"));
    lv_obj_set_style_text_font(apply_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(apply_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(apply_label);

    lv_obj_t *btn_reset = lv_btn_create(btn_row);
    lv_obj_set_size(btn_reset, 200, 44);
    lv_obj_set_style_bg_color(btn_reset, lv_color_hex(0xB0BEC5), 0);
    lv_obj_set_style_bg_grad_color(btn_reset, lv_color_hex(0xB0BEC5), 0);
    lv_obj_set_style_radius(btn_reset, 8, 0);
    lv_obj_add_event_cb(btn_reset, calibration_reset_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *reset_label = lv_label_create(btn_reset);
    lv_label_set_text(reset_label, ui_tr("Reset", "重置"));
    lv_obj_set_style_text_font(reset_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(reset_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(reset_label);

    calib_status_label = lv_label_create(parent);
    lv_label_set_text(calib_status_label, ui_tr("Current: gain=1.0000, offset=0.0mV, disabled",
                                               "当前: 增益=1.0000, 偏置=0.0mV, 未启用"));
    lv_obj_set_style_text_color(calib_status_label, lv_color_hex(0x666666), 0);
    lv_obj_set_style_text_font(calib_status_label, ui_font_16(), 0);

    calibration_update_status_label();
}

/**
 * @brief 创建LSV扫描选项卡内容
 */
static void create_lsv_scan_tab(lv_obj_t *parent)
{
    ui_context_t *ctx = ui_get_context();
    lsv_params_t *params = &ctx->lsv_params;

    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(parent, 15, 0);
    lv_obj_set_style_pad_row(parent, 12, 0);

    // 初始电位
    create_param_row(parent, ui_tr("Initial Potential", "初始电位"), "mV", &params->start_mv, true, -3300, 3300, 10);

    // 终止电位
    create_param_row(parent, ui_tr("End Potential", "终止电位"), "mV", &params->end_mv, true, -3300, 3300, 10);

    // 扫描速度
    create_param_row(parent, ui_tr("Scan Rate", "Scan Rate"), "mV/s",
                     &params->scan_rate_mv_s, false, 1, 3000, 1);

    // 采样间隔
    create_param_row(parent, ui_tr("Sample Interval", "采样间隔"), "mV",
                     &params->sample_interval_mv, false, 1, 1000, 1);
}

/**
 * @brief 创建LSV时间选项卡内容
 */
static void create_lsv_timing_tab(lv_obj_t *parent)
{
    ui_context_t *ctx = ui_get_context();
    lsv_params_t *params = &ctx->lsv_params;

    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(parent, 15, 0);
    lv_obj_set_style_pad_row(parent, 12, 0);

    // 静置时间
    create_param_row(parent, ui_tr("Quiet Time", "静置时间"), "s", &params->quiet_time_s, false, 0, 600, 1);

}

/**
 * @brief 创建LSV灵敏度选项卡内容
 */
static void create_lsv_sensitivity_tab(lv_obj_t *parent)
{
    ui_context_t *ctx = ui_get_context();
    lsv_params_t *params = &ctx->lsv_params;

    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(parent, 15, 0);
    lv_obj_set_style_pad_row(parent, 12, 0);

    lv_obj_t *row = lv_obj_create(parent);
    init_param_row_grid(row);

    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, ui_tr("Sensitivity Level", "灵敏度档位"));
    lv_obj_set_style_text_color(label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_style_text_font(label, ui_font_16(), 0);
    lv_obj_set_width(label, PARAM_LABEL_W);
    lv_obj_set_grid_cell(label, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    sens_dropdown = lv_dropdown_create(row);
    lv_dropdown_set_options(sens_dropdown,
        "0: 50mA\n1: 5mA\n2: 1mA\n3: 500uA\n4: 100uA\n5: 50uA\n6: 25uA\n7: 10uA");
    lv_dropdown_set_selected(sens_dropdown, params->sensitivity);
    lv_obj_set_width(sens_dropdown, PARAM_SPIN_W);
    lv_obj_set_height(sens_dropdown, PARAM_SPIN_H);
    style_param_dropdown(sens_dropdown, ui_font_16());
    lv_obj_set_grid_cell(sens_dropdown, LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);
}

/* ========================================================================
 * 辅助函数
 * ======================================================================== */

static void center_text_in_ctrl_offset(lv_obj_t *obj, lv_part_t part, const lv_font_t *font, int16_t y_offset)
{
    if (obj == NULL || font == NULL) {
        return;
    }

    lv_coord_t height = lv_obj_get_height(obj);
    if (height <= 0) {
        return;
    }

    lv_coord_t font_h = lv_font_get_line_height(font);
    lv_coord_t total = height - font_h;
    if (total < 0) {
        total = 0;
    }

    lv_coord_t pad_top = (total / 2) + y_offset;
    if (pad_top < 0) {
        pad_top = 0;
    } else if (pad_top > total) {
        pad_top = total;
    }

    lv_coord_t pad_bottom = total - pad_top;
    lv_obj_set_style_pad_top(obj, pad_top, part);
    lv_obj_set_style_pad_bottom(obj, pad_bottom, part);
}

static void center_text_in_ctrl(lv_obj_t *obj, lv_part_t part, const lv_font_t *font)
{
    center_text_in_ctrl_offset(obj, part, font, 0);
}

static void style_param_spinbox(lv_obj_t *spinbox, const lv_font_t *font)
{
    if (spinbox == NULL || font == NULL) {
        return;
    }

    lv_obj_set_style_text_font(spinbox, font, LV_PART_MAIN);
    lv_obj_set_style_text_align(spinbox, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    center_text_in_ctrl(spinbox, LV_PART_MAIN, font);
}

static void style_param_dropdown(lv_obj_t *dropdown, const lv_font_t *font)
{
    if (dropdown == NULL || font == NULL) {
        return;
    }

    lv_obj_set_style_text_font(dropdown, font, LV_PART_MAIN);
    lv_obj_set_style_text_font(dropdown, font, LV_PART_ITEMS);
    lv_obj_set_style_text_align(dropdown, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
    lv_obj_set_style_pad_right(dropdown, 10, LV_PART_MAIN);
    center_text_in_ctrl(dropdown, LV_PART_MAIN, font);

    lv_obj_set_style_text_font(dropdown, &lv_font_montserrat_16, LV_PART_INDICATOR);
    center_text_in_ctrl(dropdown, LV_PART_INDICATOR, &lv_font_montserrat_16);

    lv_obj_t *list = lv_dropdown_get_list(dropdown);
    if (list != NULL) {
        lv_obj_set_style_text_font(list, font, LV_PART_MAIN);
        lv_obj_set_style_text_font(list, font, LV_PART_SELECTED);
    lv_obj_set_style_text_line_space(list, 4, LV_PART_MAIN);
    lv_obj_set_style_text_line_space(list, 4, LV_PART_SELECTED);
    lv_obj_set_style_pad_top(list, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(list, 4, LV_PART_MAIN);

    lv_obj_t *label = lv_obj_get_child(list, 0);
    if (label != NULL) {
        lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
        lv_obj_set_style_text_line_space(label, 4, LV_PART_MAIN);
    }
    }
}

static lv_obj_t* create_param_row(lv_obj_t *parent, const char *label_text,
                                   const char *unit, void *value_ptr, bool is_signed,
                                   int32_t min_val, int32_t max_val, int32_t step)
{
    lv_obj_t *row = lv_obj_create(parent);
    init_param_row_grid(row);

    // 标签
    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, label_text);
    lv_obj_set_style_text_color(label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_style_text_font(label, ui_font_16(), 0);
    lv_obj_set_width(label, PARAM_LABEL_W);
    lv_obj_set_grid_cell(label, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    // Spinbox
    lv_obj_t *spinbox = lv_spinbox_create(row);
    lv_spinbox_set_range(spinbox, min_val, max_val);

    int32_t current_val;
    if (is_signed) {
        current_val = *((int16_t*)value_ptr);
    } else {
        current_val = *((uint16_t*)value_ptr);
    }
    lv_spinbox_set_value(spinbox, current_val);
    lv_spinbox_set_step(spinbox, step);
    lv_spinbox_set_digit_format(spinbox, 5, 0);
    lv_obj_set_width(spinbox, PARAM_SPIN_W);
    lv_obj_set_height(spinbox, PARAM_SPIN_H);
    style_param_spinbox(spinbox, ui_font_number_20());
    lv_obj_set_style_border_width(spinbox, 1, 0);
    lv_obj_set_style_border_color(spinbox, lv_color_hex(COLOR_BORDER), 0);
    lv_obj_clear_flag(spinbox, LV_OBJ_FLAG_SCROLLABLE);
    lv_textarea_set_one_line(spinbox, true);
    lv_textarea_set_align(spinbox, LV_TEXT_ALIGN_RIGHT);
    spinbox_hide_cursor(spinbox);
    spinbox_trim_leading_zeros(spinbox);
    lv_obj_add_event_cb(spinbox, spinbox_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_set_grid_cell(spinbox, LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    // 绑定spinbox
    if (spinbox_count < MAX_SPINBOXES) {
        spinbox_bindings[spinbox_count].spinbox = spinbox;
        spinbox_bindings[spinbox_count].value_ptr = value_ptr;
        spinbox_bindings[spinbox_count].is_signed = is_signed;
        spinbox_bindings[spinbox_count].min_val = min_val;
        spinbox_bindings[spinbox_count].max_val = max_val;
        spinbox_bindings[spinbox_count].last_value = current_val;
        spinbox_count++;
    }

    // 单位标签
    lv_obj_t *unit_label = lv_label_create(row);
    lv_label_set_text(unit_label, unit);
    lv_obj_set_style_text_color(unit_label, lv_color_hex(COLOR_TEXT_LIGHT), 0);
    lv_obj_set_style_text_font(unit_label, ui_font_16(), 0);
    lv_obj_set_width(unit_label, PARAM_UNIT_W);
    lv_obj_set_grid_cell(unit_label, LV_GRID_ALIGN_START, 2, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    return spinbox;
}

static lv_obj_t* create_time_param_row(lv_obj_t *parent, const char *label_text,
                                       void *value_ptr, lv_obj_t **unit_label_out,
                                       int32_t min_val, int32_t max_val, int32_t step)
{
    lv_obj_t *row = lv_obj_create(parent);
    init_param_row_grid(row);

    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, label_text);
    lv_obj_set_style_text_color(label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_style_text_font(label, ui_font_16(), 0);
    lv_obj_set_width(label, PARAM_LABEL_W);
    lv_obj_set_grid_cell(label, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    lv_obj_t *spinbox = lv_spinbox_create(row);
    lv_spinbox_set_range(spinbox, min_val, max_val);

    int32_t current_val = *((uint16_t*)value_ptr);
    lv_spinbox_set_value(spinbox, current_val);
    lv_spinbox_set_step(spinbox, step);
    lv_spinbox_set_digit_format(spinbox, 5, 0);
    lv_obj_set_width(spinbox, PARAM_SPIN_W);
    lv_obj_set_height(spinbox, PARAM_SPIN_H);
    style_param_spinbox(spinbox, ui_font_number_20());
    lv_obj_set_style_border_width(spinbox, 1, 0);
    lv_obj_set_style_border_color(spinbox, lv_color_hex(COLOR_BORDER), 0);
    lv_obj_clear_flag(spinbox, LV_OBJ_FLAG_SCROLLABLE);
    lv_textarea_set_one_line(spinbox, true);
    lv_textarea_set_align(spinbox, LV_TEXT_ALIGN_RIGHT);
    spinbox_hide_cursor(spinbox);
    spinbox_trim_leading_zeros(spinbox);
    lv_obj_add_event_cb(spinbox, spinbox_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_set_grid_cell(spinbox, LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    if (spinbox_count < MAX_SPINBOXES) {
        spinbox_bindings[spinbox_count].spinbox = spinbox;
        spinbox_bindings[spinbox_count].value_ptr = value_ptr;
        spinbox_bindings[spinbox_count].is_signed = false;
        spinbox_bindings[spinbox_count].min_val = min_val;
        spinbox_bindings[spinbox_count].max_val = max_val;
        spinbox_bindings[spinbox_count].last_value = current_val;
        spinbox_count++;
    }

    lv_obj_t *unit_label = lv_label_create(row);
    lv_label_set_text(unit_label, "s");
    lv_obj_set_style_text_color(unit_label, lv_color_hex(COLOR_TEXT_LIGHT), 0);
    lv_obj_set_style_text_font(unit_label, ui_font_16(), 0);
    lv_obj_set_width(unit_label, PARAM_UNIT_W);
    lv_obj_set_grid_cell(unit_label, LV_GRID_ALIGN_START, 2, 1, LV_GRID_ALIGN_CENTER, 0, 1);

    if (unit_label_out != NULL) {
        *unit_label_out = unit_label;
    }

    return spinbox;
}

static void calibration_update_status_label(void)
{
    if (calib_status_label == NULL) {
        return;
    }

    rs485_voltage_calibration_t cal;
    rs485_get_voltage_calibration(&cal);

    char buf[128];
    snprintf(buf, sizeof(buf), ui_tr("Current: gain=%.4f, offset=%.1fmV, %s",
                                     "当前: 增益=%.4f, 偏置=%.1fmV, %s"),
             cal.gain, cal.offset_mv, cal.enabled ? ui_tr("ENABLED", "启用") : ui_tr("disabled", "未启用"));
    lv_label_set_text(calib_status_label, buf);

    if (calib_enable_switch != NULL) {
        calib_ui_updating = true;
        if (cal.enabled) {
            lv_obj_add_state(calib_enable_switch, LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(calib_enable_switch, LV_STATE_CHECKED);
        }
        calib_ui_updating = false;
    }
}

/* ========================================================================
 * 事件回调
 * ======================================================================== */

static void btn_start_event_cb(lv_event_t *e)
{
    if (start_task_running) {
        ESP_LOGW(TAG, "Start already in progress, ignoring.");
        return;
    }

    // 读取所有参数
    ui_params_get_values(NULL);

    // 清空之前的数据
    ui_clear_experiment_data();

    start_task_running = true;
    BaseType_t ret = xTaskCreate(start_experiment_task, "start_dpv", 6144, NULL, 5, &start_task_handle);
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create start task");
        start_task_running = false;
        start_task_handle = NULL;
    }
}

static void start_experiment_task(void *arg)
{
    (void)arg;

    ui_context_t *ctx = ui_get_context();
    rs485_status_t status = RS485_OK;

    // Ensure any previous data collection is fully stopped before starting
    ui_params_stop_data_collect();
    data_collect_running = false;

    if (data_collect_task_handle != NULL) {
        uint32_t wait_ms = 0;
        while (data_collect_task_handle != NULL && wait_ms < 500) {
            vTaskDelay(pdMS_TO_TICKS(20));
            wait_ms += 20;
        }
    }

    // Ensure echo test is not running before starting any experiment
    if (rs485_is_echo_running()) {
        ESP_LOGW(TAG, "RS485 echo test is running, stopping before experiment start");
        rs485_stop_echo_test();
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    if (ctx->exp_type == EXPERIMENT_TYPE_IT) {
        it_params_t *it_params = &ctx->it_params;
        it_params->total_points = ui_calculate_it_points(it_params);

        ESP_LOGI(TAG, "========================================");
        ESP_LOGI(TAG, "=== Starting i-t Experiment ===");
        ESP_LOGI(TAG, "========================================");

        // 握手
        ESP_LOGI(TAG, "Step 1: Handshake with device...");
        status = rs485_handshake(1);
        if (status != RS485_OK) {
            ESP_LOGE(TAG, "Handshake FAILED! status=%d", status);
            goto cleanup;
        }
        vTaskDelay(pdMS_TO_TICKS(50));

        // 强制停止
        rs485_stop_experiment(1);
        vTaskDelay(pdMS_TO_TICKS(300));
        // 确保工作继电器接通，否则前端会漂移并导致采样饱和
        rs485_status_t relay_status = rs485_relay_control(1, true);
        if (relay_status != RS485_OK) {
            ESP_LOGW(TAG, "Relay ON failed before i-t start: %d", relay_status);
        }
        vTaskDelay(pdMS_TO_TICKS(100));

        // 下发i-t参数
        ESP_LOGI(TAG, "Step 2: Sending i-t parameters...");
        send_all_it_params();
        vTaskDelay(pdMS_TO_TICKS(100));

        // 启动实验
        ESP_LOGI(TAG, "Step 3: Starting i-t run (0x02/0x82)...");
        status = rs485_start_experiment(1, CMD_IT_CURVE);
        if (status != RS485_OK) {
            ESP_LOGW(TAG, "Start command response: %d (continuing anyway)", status);
        }
        // 某些固件在Start后会恢复默认量程，这里强制重发一次灵敏度
        rs485_status_t sens_apply = rs485_set_sensitivity(1, it_params->sensitivity);
        if (sens_apply != RS485_OK) {
            ESP_LOGW(TAG, "Post-start sensitivity apply failed: %d", sens_apply);
        }
        vTaskDelay(pdMS_TO_TICKS(20));
        // 某些固件在Start后会覆盖i-t设定电位，这里重发一次设定电位
        int16_t set_mv = (it_params->mode == 0) ? it_params->setpoint_mv : current_uA_to_mv(it_params->setpoint_ua);
        uint16_t set_code = voltage_to_dac_code(set_mv);
        rs485_status_t set_apply = rs485_set_it_param(1, IT_INIT_POTENTIAL, set_code);
        ESP_LOGI(TAG, "Post-start setpoint resend: %dmV -> DAC 0x%04X (status=%d)", set_mv, set_code, set_apply);
        vTaskDelay(pdMS_TO_TICKS(20));

        // 切换到实验界面
        ui_switch_screen(UI_SCREEN_EXPERIMENT_RUN);
        ui_update_experiment_state(EXP_STATE_RUNNING);

        // 启动数据采集任务
        data_collect_running = true;
        xTaskCreate(data_collect_task, "data_collect", 4096, NULL, 5, &data_collect_task_handle);

        goto cleanup;
    }

    if (ctx->exp_type == EXPERIMENT_TYPE_LSV) {
        lsv_params_t *lsv_params = &ctx->lsv_params;
        lsv_params->total_points = ui_calculate_lsv_points(lsv_params);

        ESP_LOGI(TAG, "========================================");
        ESP_LOGI(TAG, "=== Starting LSV Experiment ===");
        ESP_LOGI(TAG, "========================================");

        ESP_LOGI(TAG, ">>> Params: start=%dmV, end=%dmV, scan=%dmV/s, interval=%dmV, quiet=%ds",
                 lsv_params->start_mv, lsv_params->end_mv,
                 lsv_params->scan_rate_mv_s, lsv_params->sample_interval_mv,
                 lsv_params->quiet_time_s);
        ESP_LOGI(TAG, ">>> Params: sens=%d, total_points=%d",
                 lsv_params->sensitivity, lsv_params->total_points);

        // 握手
        ESP_LOGI(TAG, "Step 1: Handshake with device...");
        status = rs485_handshake(1);
        if (status != RS485_OK) {
            ESP_LOGE(TAG, "Handshake FAILED! status=%d", status);
            goto cleanup;
        }
        vTaskDelay(pdMS_TO_TICKS(50));

        // 强制停止
        rs485_stop_experiment(1);
        vTaskDelay(pdMS_TO_TICKS(300));
        // 确保工作继电器接通，否则前端会漂移并导致采样饱和
        status = rs485_relay_control(1, true);
        if (status != RS485_OK) {
            ESP_LOGW(TAG, "Relay ON failed before LSV start: %d", status);
        }
        vTaskDelay(pdMS_TO_TICKS(100));

        // 下发LSV参数
        ESP_LOGI(TAG, "Step 2: Sending LSV parameters...");
        bool lsv_ok = send_all_lsv_params();
        vTaskDelay(pdMS_TO_TICKS(100));

        if (!lsv_ok) {
            ESP_LOGE(TAG, "LSV parameter setup failed, aborting.");
            ui_update_experiment_state(EXP_STATE_ERROR);
            goto cleanup;
        }

        // 启动实验
        ESP_LOGI(TAG, "Step 3: Starting LSV scan (0x02/0x80)...");
        status = rs485_start_experiment(1, CMD_LSV);
        if (status != RS485_OK) {
            ESP_LOGE(TAG, "Start command failed: %d", status);
            ui_update_experiment_state(EXP_STATE_ERROR);
            goto cleanup;
        }
        // 某些固件在Start后会恢复默认量程，这里强制重发一次灵敏度
        status = rs485_set_sensitivity(1, lsv_params->sensitivity);
        if (status != RS485_OK) {
            ESP_LOGW(TAG, "Post-start sensitivity apply failed: %d", status);
        }
        vTaskDelay(pdMS_TO_TICKS(20));

        // 切换到实验界面
        ui_switch_screen(UI_SCREEN_EXPERIMENT_RUN);
        ui_update_experiment_state(EXP_STATE_RUNNING);

        // 启动数据采集任务
        data_collect_running = true;
        xTaskCreate(data_collect_task, "data_collect", 4096, NULL, 5, &data_collect_task_handle);

        goto cleanup;
    }

    dpv_params_t *params = &ctx->dpv_params;

    ESP_LOGI(TAG, "========================================");
    ESP_LOGI(TAG, "=== Starting DPV Experiment ===");
    ESP_LOGI(TAG, "========================================");

    // 打印关键参数确认值是否正确读取
    ESP_LOGI(TAG, ">>> Params: enrich=%d%s, quiet=%ds, start=%dmV, end=%dmV, step=%dmV",
             params->enrich_time,
             (params->enrich_time_unit == TIME_UNIT_S) ? "s" : "ms",
             params->quiet_time_s, params->start_mv, params->end_mv, params->step_mv);
    ESP_LOGI(TAG, ">>> Params: sens=%d, direction=%d, total_points=%d",
             params->sensitivity, params->direction, params->total_points);

    // === 1. 握手 ===
    ESP_LOGI(TAG, "Step 1: Handshake with device...");
    status = rs485_handshake(1);
    if (status != RS485_OK) {
        ESP_LOGE(TAG, "Handshake FAILED! status=%d", status);
        goto cleanup;
    }
    ESP_LOGI(TAG, "Handshake SUCCESS!");
    vTaskDelay(pdMS_TO_TICKS(50));

    // === 1.5. 强制停止并等待下位机回到空闲状态 ===
    ESP_LOGI(TAG, "Step 1.5: Forcing STOP to clear device state...");
    rs485_stop_experiment(1);
    vTaskDelay(pdMS_TO_TICKS(300));
    // 确保工作继电器接通，否则前端会漂移并导致采样饱和
    status = rs485_relay_control(1, true);
    if (status != RS485_OK) {
        ESP_LOGW(TAG, "Relay ON failed before DPV start: %d", status);
    }
    vTaskDelay(pdMS_TO_TICKS(100));

    // === 2. 发送所有DPV参数 (含初始化) ===
    ESP_LOGI(TAG, "Step 2: Sending DPV parameters...");

    // 诊断日志：显示DAC转换的详细信息
    ESP_LOGI(TAG, "=== DAC Conversion Diagnostics ===");
    uint16_t start_dac = voltage_to_dac_code(params->start_mv);
    uint16_t end_dac = voltage_to_dac_code(params->end_mv);
    uint16_t step_dac = delta_mv_to_dac_code(params->step_mv);
    uint16_t amp_dac = delta_mv_to_dac_code(params->pulse_amp_mv);
    ESP_LOGI(TAG, "Start: %dmV -> DAC 0x%04X (%d)", params->start_mv, start_dac, start_dac);
    ESP_LOGI(TAG, "End:   %dmV -> DAC 0x%04X (%d)", params->end_mv, end_dac, end_dac);
    ESP_LOGI(TAG, "Step: %dmV -> DAC_delta %d", params->step_mv, step_dac);
    ESP_LOGI(TAG, "Amplitude: %dmV -> DAC_delta %d", params->pulse_amp_mv, amp_dac);
    ESP_LOGI(TAG, "Total points: %d (means %d steps)", params->total_points, params->total_points - 1);
    ESP_LOGI(TAG, "Direction: %d (%s)", params->direction, params->direction == 0x01 ? "Positive" : "Negative");

    // 计算预期的最终DAC值
    int total_steps = params->total_points - 1;
    int dac_delta_total = total_steps * step_dac;
    int final_dac = (params->direction == 0x01) ? (start_dac - dac_delta_total) : (start_dac + dac_delta_total);
    ESP_LOGI(TAG, "Predicted final DAC: 0x%04X, target end: %dmV",
             final_dac, params->end_mv);

    // 检查幅度和步长的关系
    if (amp_dac < step_dac) {
        ESP_LOGW(TAG, "WARNING: Amplitude (%d) < Step (%d) - this will cause underflow in STM32!",
                 amp_dac, step_dac);
    }
    ESP_LOGI(TAG, "STM32 will calculate: RisingAmp=%d, FallingAmp=%d", amp_dac, amp_dac - step_dac);
    ESP_LOGI(TAG, "==================================");

    send_all_dpv_params();
    vTaskDelay(pdMS_TO_TICKS(100));

    // 预热：短暂启动一次实验，然后停止，再开关继电器
    {
        const uint32_t preflight_run_ms = 200;
        const uint32_t preflight_settle_ms = 200;

        ESP_LOGI(TAG, "--- Preflight Short Run ---");
        rs485_status_t pre_status = rs485_start_experiment(1, CMD_DPV);
        if (pre_status != RS485_OK) {
            ESP_LOGW(TAG, "Preflight start response: %d (continuing anyway)", pre_status);
        }
        vTaskDelay(pdMS_TO_TICKS(preflight_run_ms));
        rs485_stop_experiment(1);
        vTaskDelay(pdMS_TO_TICKS(preflight_settle_ms));

        ESP_LOGI(TAG, "--- Preflight Relay Toggle ---");
        rs485_relay_control(1, false);
        vTaskDelay(pdMS_TO_TICKS(100));
        rs485_relay_control(1, true);
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    // 预热后重新初始化并下发参数，确保静置/富集在正式实验中生效
    ESP_LOGI(TAG, "--- Re-init After Preflight ---");
    send_all_dpv_params();
    vTaskDelay(pdMS_TO_TICKS(100));

    // 启动前再同步一次扫描窗口关键参数，避免首次仍使用旧起始电位
    {
        const uint8_t addr = 1;
        const uint32_t pre_start_delay_ms = 20;
        const uint32_t pre_start_settle_ms = 200;

        ESP_LOGI(TAG, "--- Safety Resend Before Start ---");
        uint16_t start_code = voltage_to_dac_code(params->start_mv);
        uint16_t end_code = voltage_to_dac_code(params->end_mv);
        uint16_t step_code = delta_mv_to_dac_code(params->step_mv);

        ESP_LOGI(TAG, "Initial Potential (pre-start): %dmV -> DAC 0x%04X", params->start_mv, start_code);
        rs485_set_dpv_param(addr, DPV_INIT_POTENTIAL, start_code);
        vTaskDelay(pdMS_TO_TICKS(pre_start_delay_ms));

        ESP_LOGI(TAG, "End Potential (pre-start): %dmV -> DAC 0x%04X", params->end_mv, end_code);
        rs485_set_dpv_param(addr, DPV_END_POTENTIAL, end_code);
        vTaskDelay(pdMS_TO_TICKS(pre_start_delay_ms));

        ESP_LOGI(TAG, "Step Potential (pre-start): %dmV -> DAC_delta %d (0x%04X)",
                 params->step_mv, step_code, step_code);
        rs485_set_dpv_param(addr, DPV_STEP_POTENTIAL, step_code);
        vTaskDelay(pdMS_TO_TICKS(pre_start_delay_ms));

        ESP_LOGI(TAG, "Direction (pre-start): %d (%s)", params->direction,
                 params->direction == DIR_POSITIVE ? "Positive" : "Negative");
        rs485_set_dpv_param(addr, DPV_DIRECTION, params->direction);
        vTaskDelay(pdMS_TO_TICKS(pre_start_delay_ms));

        vTaskDelay(pdMS_TO_TICKS(pre_start_settle_ms));
    }

    // === 3. 发送开始命令 ===
    ESP_LOGI(TAG, "Step 3: Starting DPV scan (0x02/0x81)...");
    status = rs485_start_experiment(1, CMD_DPV);
    if (status != RS485_OK) {
        ESP_LOGW(TAG, "Start command response: %d (continuing anyway)", status);
    } else {
        ESP_LOGI(TAG, "DPV scan started!");
    }
    // 某些固件在Start后会恢复默认量程，这里强制重发一次灵敏度
    status = rs485_set_sensitivity(1, params->sensitivity);
    if (status != RS485_OK) {
        ESP_LOGW(TAG, "Post-start sensitivity apply failed: %d", status);
    }
    vTaskDelay(pdMS_TO_TICKS(20));

    // === 4. 如果有富集时间，显示倒计时 ===
    uint16_t enrich_sec = 0;
    if (params->enrich_time_unit == TIME_UNIT_S) {
        uint32_t total_sec = (uint32_t)params->enrich_time + params->quiet_time_s + 1;
        if (total_sec > 0xFFFF) {
            ESP_LOGW(TAG, "Enrich+Quiet time overflow: %lu s, clamping to 65535", total_sec);
            total_sec = 0xFFFF;
        }
        enrich_sec = (uint16_t)total_sec;
    }

    if (enrich_sec > 0 && params->enrich_time_unit == TIME_UNIT_S) {
        ESP_LOGI(TAG, "Enrichment phase (enrich+quiet): %d seconds", enrich_sec);
        ui_update_experiment_state(EXP_STATE_ENRICHING);

        // 切换到实验界面显示倒计时
        ui_switch_screen(UI_SCREEN_EXPERIMENT_RUN);

        for (int i = enrich_sec; i > 0 && data_collect_running == false; i--) {
            ESP_LOGI(TAG, "Enriching... %d s remaining", i);
            ui_update_countdown(i);
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
        ui_update_countdown(0);
        ESP_LOGI(TAG, "Enrichment complete, scanning...");
    } else {
        // 直接切换到实验界面
        ui_switch_screen(UI_SCREEN_EXPERIMENT_RUN);
    }

    ESP_LOGI(TAG, "========================================");
    ESP_LOGI(TAG, "=== DPV Experiment Running ===");
    ESP_LOGI(TAG, "========================================");

    // === 5. 启动数据采集任务 ===
    ESP_LOGI(TAG, "Step 4: Starting data collection task...");
    ui_update_experiment_state(EXP_STATE_RUNNING);
    data_collect_running = true;
    xTaskCreate(data_collect_task, "data_collect", 4096, NULL, 5, &data_collect_task_handle);

cleanup:
    start_task_running = false;
    start_task_handle = NULL;
    vTaskDelete(NULL);
}

static void btn_back_event_cb(lv_event_t *e)
{
    ui_switch_screen(UI_SCREEN_MAIN_MENU);
}

static void btn_test_event_cb(lv_event_t *e)
{
    if (rs485_is_echo_running()) {
        ESP_LOGI(TAG, "Stopping RS485 Echo test...");
        rs485_stop_echo_test();

        if (test_label != NULL) {
            lv_label_set_text(test_label, ui_tr("RS485 Test", "RS485 测试"));
        }
        if (btn_test != NULL) {
            lv_obj_set_style_bg_color(btn_test, lv_color_hex(COLOR_ORANGE), 0);
            lv_obj_set_style_bg_grad_color(btn_test, lv_color_hex(COLOR_ORANGE), 0);
        }
    } else {
        ESP_LOGI(TAG, "Starting RS485 Echo test...");
        rs485_start_echo_test();

        if (test_label != NULL) {
            lv_label_set_text(test_label, ui_tr("Stop Test", "停止测试"));
        }
        if (btn_test != NULL) {
            lv_obj_set_style_bg_color(btn_test, lv_color_hex(0xEF5350), 0);
            lv_obj_set_style_bg_grad_color(btn_test, lv_color_hex(0xEF5350), 0);
        }
    }
}

static void spinbox_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t *spinbox = lv_event_get_target(e);

    if (code == LV_EVENT_CLICKED) {
        if (keyboard != NULL) {
            lv_obj_set_style_border_color(spinbox, lv_color_hex(COLOR_ACCENT), 0);
            lv_obj_set_style_border_width(spinbox, 2, 0);

            lv_keyboard_set_textarea(keyboard, spinbox);
            spinbox_binding_t *binding = find_spinbox_binding(spinbox);
            if (binding != NULL) {
                binding->last_value = lv_spinbox_get_value(spinbox);
            } else if (spinbox == loop_count_spinbox) {
                loop_count_last_value = lv_spinbox_get_value(spinbox);
            }
            lv_textarea_set_text(spinbox, "");
            keyboard_hint_set_value(spinbox);
            params_set_keyboard_visible(true);
        }
    }
}

static void keyboard_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t *kb = lv_event_get_target(e);

    if (code == LV_EVENT_READY || code == LV_EVENT_CANCEL) {
        lv_obj_t *ta = lv_keyboard_get_textarea(kb);
        if (ta != NULL) {
            // 如果是确认键，解析文本并更新spinbox值
            if (code == LV_EVENT_READY) {
                const char *text = lv_textarea_get_text(ta);
                if (text != NULL && text[0] != '\0') {
                    // 解析数字（支持负数）
                    int32_t val = atoi(text);

                    // 查找对应的绑定，检查范围
                    for (int i = 0; i < spinbox_count; i++) {
                        if (spinbox_bindings[i].spinbox == ta) {
                            // 限制范围
                            if (val < spinbox_bindings[i].min_val) {
                                val = spinbox_bindings[i].min_val;
                            }
                            if (val > spinbox_bindings[i].max_val) {
                                val = spinbox_bindings[i].max_val;
                            }
                            // 设置spinbox值
                            lv_spinbox_set_value(ta, val);
                            spinbox_trim_leading_zeros(ta);
                            ESP_LOGI(TAG, "Spinbox value updated: %ld", val);
                            break;
                        }
                    }
                } else {
                    spinbox_binding_t *binding = find_spinbox_binding(ta);
                    if (binding != NULL) {
                        lv_spinbox_set_value(ta, binding->last_value);
                        spinbox_trim_leading_zeros(ta);
                    } else if (ta == loop_count_spinbox) {
                        lv_spinbox_set_value(ta, loop_count_last_value);
                        spinbox_trim_leading_zeros(ta);
                    }
                }
            }
            if (code == LV_EVENT_CANCEL) {
                spinbox_binding_t *binding = find_spinbox_binding(ta);
                if (binding != NULL) {
                    lv_spinbox_set_value(ta, binding->last_value);
                    spinbox_trim_leading_zeros(ta);
                } else if (ta == loop_count_spinbox) {
                    lv_spinbox_set_value(ta, loop_count_last_value);
                    spinbox_trim_leading_zeros(ta);
                }
            }

            lv_obj_set_style_border_color(ta, lv_color_hex(COLOR_BORDER), 0);
            lv_obj_set_style_border_width(ta, 1, 0);
        }

        lv_keyboard_set_textarea(kb, NULL);
        params_set_keyboard_visible(false);
    } else if (code == LV_EVENT_VALUE_CHANGED) {
        lv_obj_t *ta = lv_keyboard_get_textarea(kb);
        if (ta != NULL) {
            keyboard_hint_set_value(ta);
        }
    }
}

static void it_mode_event_cb(lv_event_t *e)
{
    LV_UNUSED(e);

    if (it_mode_dropdown == NULL) {
        return;
    }

    uint8_t sel = lv_dropdown_get_selected(it_mode_dropdown);
    bool is_current = (sel == 1);

    if (it_potential_spinbox != NULL) {
        lv_obj_t *row = lv_obj_get_parent(it_potential_spinbox);
        if (row != NULL) {
            if (is_current) lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
            else lv_obj_clear_flag(row, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (it_current_spinbox != NULL) {
        lv_obj_t *row = lv_obj_get_parent(it_current_spinbox);
        if (row != NULL) {
            if (is_current) lv_obj_clear_flag(row, LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void it_time_unit_event_cb(lv_event_t *e)
{
    LV_UNUSED(e);

    if (it_time_unit_dropdown == NULL) {
        return;
    }

    uint8_t sel = lv_dropdown_get_selected(it_time_unit_dropdown);
    uint8_t unit = (sel == 0) ? TIME_UNIT_MS : (sel == 1 ? TIME_UNIT_S : TIME_UNIT_MIN);
    const char *label = time_unit_to_label(unit);

    if (it_sample_unit_label != NULL) {
        lv_label_set_text(it_sample_unit_label, label);
    }
    if (it_run_unit_label != NULL) {
        lv_label_set_text(it_run_unit_label, label);
    }
    if (it_quiet_unit_label != NULL) {
        lv_label_set_text(it_quiet_unit_label, label);
    }
}

static void calibration_apply_event_cb(lv_event_t *e)
{
    LV_UNUSED(e);

    // 同步spinbox数值到变量
    ui_params_get_values(NULL);

    float gain = 0.0f;
    float offset = 0.0f;
    bool ok = rs485_compute_voltage_calibration((float)calib_set1_mv, (float)calib_meas1_mv,
                                                (float)calib_set2_mv, (float)calib_meas2_mv,
                                                &gain, &offset);
    if (!ok || !isfinite(gain) || gain <= 0.01f) {
        if (calib_status_label != NULL) {
            lv_label_set_text(calib_status_label, ui_tr("Invalid points: setpoints must differ and gain > 0",
                                                       "点位无效: 设定值需不同且增益>0"));
        }
        ESP_LOGW(TAG, "Calibration invalid: set1=%d meas1=%d set2=%d meas2=%d",
                 calib_set1_mv, calib_meas1_mv, calib_set2_mv, calib_meas2_mv);
        return;
    }

    rs485_set_voltage_calibration(gain, offset, true);
    rs485_save_voltage_calibration();
    calibration_update_status_label();
}

static void calibration_reset_event_cb(lv_event_t *e)
{
    LV_UNUSED(e);

    rs485_set_voltage_calibration(1.0f, 0.0f, false);
    rs485_save_voltage_calibration();
    calibration_update_status_label();
}

static void calibration_switch_event_cb(lv_event_t *e)
{
    if (calib_ui_updating) {
        return;
    }

    lv_obj_t *sw = lv_event_get_target(e);
    bool enabled = lv_obj_has_state(sw, LV_STATE_CHECKED);

    rs485_voltage_calibration_t cal;
    rs485_get_voltage_calibration(&cal);
    rs485_set_voltage_calibration(cal.gain, cal.offset_mv, enabled);
    rs485_save_voltage_calibration();
    calibration_update_status_label();
}

static void spinbox_hide_cursor(lv_obj_t *spinbox)
{
    lv_part_t part = LV_PART_CURSOR;

    lv_obj_set_style_bg_opa(spinbox, LV_OPA_TRANSP, part);
    lv_obj_set_style_border_opa(spinbox, LV_OPA_TRANSP, part);
    lv_obj_set_style_border_width(spinbox, 0, part);
    lv_obj_set_style_pad_all(spinbox, 0, part);

    lv_obj_set_style_bg_opa(spinbox, LV_OPA_TRANSP, part | LV_STATE_FOCUSED);
    lv_obj_set_style_border_opa(spinbox, LV_OPA_TRANSP, part | LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(spinbox, 0, part | LV_STATE_FOCUSED);
    lv_obj_set_style_pad_all(spinbox, 0, part | LV_STATE_FOCUSED);

    lv_obj_set_style_bg_opa(spinbox, LV_OPA_TRANSP, part | LV_STATE_EDITED);
    lv_obj_set_style_border_opa(spinbox, LV_OPA_TRANSP, part | LV_STATE_EDITED);
    lv_obj_set_style_border_width(spinbox, 0, part | LV_STATE_EDITED);
    lv_obj_set_style_pad_all(spinbox, 0, part | LV_STATE_EDITED);

    lv_obj_set_style_bg_opa(spinbox, LV_OPA_TRANSP, part | LV_STATE_FOCUSED | LV_STATE_EDITED);
    lv_obj_set_style_border_opa(spinbox, LV_OPA_TRANSP, part | LV_STATE_FOCUSED | LV_STATE_EDITED);
    lv_obj_set_style_border_width(spinbox, 0, part | LV_STATE_FOCUSED | LV_STATE_EDITED);
    lv_obj_set_style_pad_all(spinbox, 0, part | LV_STATE_FOCUSED | LV_STATE_EDITED);

    lv_obj_set_style_text_color(spinbox, lv_color_hex(COLOR_TEXT), part);
    lv_obj_set_style_text_color(spinbox, lv_color_hex(COLOR_TEXT), part | LV_STATE_FOCUSED);
    lv_obj_set_style_text_color(spinbox, lv_color_hex(COLOR_TEXT), part | LV_STATE_EDITED);
    lv_obj_set_style_text_color(spinbox, lv_color_hex(COLOR_TEXT), part | LV_STATE_FOCUSED | LV_STATE_EDITED);
}

static void keyboard_hint_set_value(lv_obj_t *ta)
{
    if (keyboard_hint == NULL || ta == NULL) {
        return;
    }

    const char *text = lv_textarea_get_text(ta);
    if (text == NULL || text[0] == '\0') {
        lv_label_set_text(keyboard_hint, ui_tr("Current: --", "当前: --"));
        return;
    }

    char buf[64];
    snprintf(buf, sizeof(buf), ui_tr("Current: %s", "当前: %s"), text);
    lv_label_set_text(keyboard_hint, buf);
}

static spinbox_binding_t *find_spinbox_binding(lv_obj_t *spinbox)
{
    for (int i = 0; i < spinbox_count; i++) {
        if (spinbox_bindings[i].spinbox == spinbox) {
            return &spinbox_bindings[i];
        }
    }
    return NULL;
}

static void spinbox_trim_leading_zeros(lv_obj_t *spinbox)
{
    if (spinbox == NULL) {
        return;
    }

    const char *text = lv_textarea_get_text(spinbox);
    if (text == NULL || text[0] == '\0') {
        return;
    }

    bool has_sign = (text[0] == '-' || text[0] == '+');
    char sign = has_sign ? text[0] : 0;
    const char *p = text + (has_sign ? 1 : 0);

    while (*p == '0') {
        p++;
    }

    if (*p == '\0') {
        lv_textarea_set_text(spinbox, "0");
        return;
    }

    char buf[32];
    if (sign == '-') {
        buf[0] = '-';
        snprintf(buf + 1, sizeof(buf) - 1, "%s", p);
    } else {
        snprintf(buf, sizeof(buf), "%s", p);
    }
    lv_textarea_set_text(spinbox, buf);
}

static void params_set_keyboard_visible(bool visible)
{
    if (keyboard == NULL) {
        return;
    }

    if (visible) {
        lv_obj_clear_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_parent(keyboard, lv_layer_top());
        lv_obj_align(keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_move_foreground(keyboard);

        if (keyboard_hint != NULL) {
            lv_obj_clear_flag(keyboard_hint, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_parent(keyboard_hint, lv_layer_top());
            lv_obj_align_to(keyboard_hint, keyboard, LV_ALIGN_OUT_TOP_MID, 0, -6);
            lv_obj_move_foreground(keyboard_hint);
        }

        if (btn_container != NULL) {
            lv_obj_add_flag(btn_container, LV_OBJ_FLAG_HIDDEN);
        }
    } else {
        lv_obj_add_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
        if (screen != NULL) {
            lv_obj_set_parent(keyboard, screen);
            lv_obj_align(keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
        }

        if (keyboard_hint != NULL) {
            lv_obj_add_flag(keyboard_hint, LV_OBJ_FLAG_HIDDEN);
            if (screen != NULL) {
                lv_obj_set_parent(keyboard_hint, screen);
                lv_obj_align(keyboard_hint, LV_ALIGN_BOTTOM_MID, 0, -210);
            }
        }

        if (btn_container != NULL) {
            lv_obj_clear_flag(btn_container, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static const char* time_unit_to_label(uint8_t unit)
{
    switch (unit) {
        case TIME_UNIT_MS: return "ms";
        case TIME_UNIT_S: return "s";
        case TIME_UNIT_MIN: return "min";
        default: return "s";
    }
}

static uint32_t time_unit_to_ms(uint8_t unit)
{
    switch (unit) {
        case TIME_UNIT_MS: return 1;
        case TIME_UNIT_S: return 1000;
        case TIME_UNIT_MIN: return 60000;
        default: return 1000;
    }
}

static int16_t current_uA_to_mv(int16_t current_ua)
{
    // 恒电流通过10K电阻转换为电压: V(mV) = I(uA) * 10
    int32_t mv = (int32_t)current_ua * 10;
    if (mv > 3300) mv = 3300;
    if (mv < -3300) mv = -3300;
    return (int16_t)mv;
}

/* ========================================================================
 * 发送DPV参数到下位机
 * ======================================================================== */

static void send_all_dpv_params(void)
{
    ui_context_t *ctx = ui_get_context();
    dpv_params_t *params = &ctx->dpv_params;

    const uint8_t addr = 1;  // 从机地址
    const uint32_t delay_ms = 20;  // 命令间隔 (与Pico脚本一致)
    const uint32_t settle_ms = 100; // 初始化后额外等待，避免首次参数不生效

    // === 1. 初始化DPV模式 (必须先发送 0x05/0x81) ===
    ESP_LOGI(TAG, "--- Init DPV Mode ---");
    rs485_status_t status = rs485_init_dpv(addr);
    if (status != RS485_OK) {
        ESP_LOGE(TAG, "DPV init failed! Aborting.");
        return;
    }
    vTaskDelay(pdMS_TO_TICKS(delay_ms));
    vTaskDelay(pdMS_TO_TICKS(settle_ms));

    // === 2. 计算总点数 ===
    uint16_t total_points = ui_calculate_dpv_points(params);
    params->total_points = total_points;
    ESP_LOGI(TAG, "Calculated total points: %d", total_points);

    // === 3. 发送参数 (使用DAC代码转换，与Pico脚本一致) ===
    ESP_LOGI(TAG, "--- Preprocess Parameters ---");

    // 富集时间 (将静置时间合并到富集时间)
    uint32_t enrich_effective = params->enrich_time;
    if (params->enrich_time_unit == TIME_UNIT_S) {
        enrich_effective += params->quiet_time_s + 1;
    } else if (params->enrich_time_unit == TIME_UNIT_MS) {
        enrich_effective += (uint32_t)params->quiet_time_s * 1000U + 1000U;
    }
    if (enrich_effective > 0xFFFF) {
        ESP_LOGW(TAG, "Enrich+Quiet time overflow: %lu, clamping to 65535", enrich_effective);
        enrich_effective = 0xFFFF;
    }
    ESP_LOGI(TAG, "Enrich Time: %d (unit=%d), Quiet: %ds -> Send Enrich: %lu",
             params->enrich_time, params->enrich_time_unit, params->quiet_time_s, enrich_effective);
    rs485_set_dpv_param(addr, DPV_ENRICH_TIME, (uint16_t)enrich_effective);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));
    rs485_set_dpv_param(addr, DPV_ENRICH_TIME_UNIT, params->enrich_time_unit);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 富集电位 (下位机直接使用DAC代码，不是协议编码)
    uint16_t enrich_code = voltage_to_dac_code(params->enrich_mv);
    ESP_LOGI(TAG, "Enrich Potential: %dmV -> DAC 0x%04X", params->enrich_mv, enrich_code);
    rs485_set_dpv_param(addr, DPV_ENRICH_POTENTIAL, enrich_code);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    ESP_LOGI(TAG, "--- Scan Window Parameters ---");

    // 初始电位 (下位机直接使用DAC代码，不是协议编码)
    uint16_t start_code = voltage_to_dac_code(params->start_mv);
    ESP_LOGI(TAG, "Initial Potential: %dmV -> DAC 0x%04X", params->start_mv, start_code);
    rs485_set_dpv_param(addr, DPV_INIT_POTENTIAL, start_code);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 终止电位 (下位机直接使用DAC代码，不是协议编码)
    uint16_t end_code = voltage_to_dac_code(params->end_mv);
    ESP_LOGI(TAG, "End Potential: %dmV -> DAC 0x%04X", params->end_mv, end_code);
    rs485_set_dpv_param(addr, DPV_END_POTENTIAL, end_code);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    ESP_LOGI(TAG, "--- Waveform Parameters ---");

    // 电位增量 (下位机需要DAC增量，使用当前校准斜率)
    uint16_t step_code = delta_mv_to_dac_code(params->step_mv);
    ESP_LOGI(TAG, "Step Potential: %dmV -> DAC_delta %d (0x%04X)", params->step_mv, step_code, step_code);
    rs485_set_dpv_param(addr, DPV_STEP_POTENTIAL, step_code);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 脉冲幅度 (下位机需要DAC增量，使用当前校准斜率)
    uint16_t amp_code = delta_mv_to_dac_code(params->pulse_amp_mv);
    ESP_LOGI(TAG, "Pulse Amplitude: %dmV -> DAC_delta %d (0x%04X)", params->pulse_amp_mv, amp_code, amp_code);
    rs485_set_dpv_param(addr, DPV_PULSE_AMPLITUDE, amp_code);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 脉冲宽度 (ms)
    ESP_LOGI(TAG, "Pulse Width: %d ms", params->pulse_width);
    rs485_set_dpv_param(addr, DPV_PULSE_WIDTH, params->pulse_width);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));
    rs485_set_dpv_param(addr, DPV_PULSE_WIDTH_UNIT, TIME_UNIT_MS);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 脉冲周期 (ms)
    ESP_LOGI(TAG, "Pulse Period: %d ms", params->pulse_period);
    rs485_set_dpv_param(addr, DPV_PULSE_PERIOD, params->pulse_period);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));
    rs485_set_dpv_param(addr, DPV_PULSE_PERIOD_UNIT, TIME_UNIT_MS);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 取样宽度 (ms)
    ESP_LOGI(TAG, "Sample Width: %d ms", params->sample_width);
    rs485_set_dpv_param(addr, DPV_SAMPLE_WIDTH, params->sample_width);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));
    rs485_set_dpv_param(addr, DPV_SAMPLE_WIDTH_UNIT, TIME_UNIT_MS);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 静止时间（合并到富集时间后不单独下发）
    ESP_LOGI(TAG, "Quiet Time: %ds (merged into enrich, send 0)", params->quiet_time_s);
    rs485_set_dpv_param(addr, DPV_QUIET_TIME, 0);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 灵敏度档位
    ESP_LOGI(TAG, "Sensitivity Level: %d", params->sensitivity);
    rs485_set_dpv_param(addr, DPV_SENSITIVITY, params->sensitivity);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));
    // 同步发送通用灵敏度命令，确保模拟前端量程切换生效
    rs485_status_t sens_status = rs485_set_sensitivity(addr, params->sensitivity);
    if (sens_status != RS485_OK) {
        ESP_LOGW(TAG, "Direct sensitivity command failed: %d", sens_status);
    }
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 方向
    ESP_LOGI(TAG, "Direction: %d (%s)", params->direction,
             params->direction == DIR_POSITIVE ? "Positive" : "Negative");
    rs485_set_dpv_param(addr, DPV_DIRECTION, params->direction);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 安全重发：扫描窗口关键参数，避免首次起始电位仍用旧值
    ESP_LOGI(TAG, "--- Safety Resend Scan Window ---");
    start_code = voltage_to_dac_code(params->start_mv);
    ESP_LOGI(TAG, "Initial Potential (resend): %dmV -> DAC 0x%04X", params->start_mv, start_code);
    rs485_set_dpv_param(addr, DPV_INIT_POTENTIAL, start_code);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    end_code = voltage_to_dac_code(params->end_mv);
    ESP_LOGI(TAG, "End Potential (resend): %dmV -> DAC 0x%04X", params->end_mv, end_code);
    rs485_set_dpv_param(addr, DPV_END_POTENTIAL, end_code);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    step_code = delta_mv_to_dac_code(params->step_mv);
    ESP_LOGI(TAG, "Step Potential (resend): %dmV -> DAC_delta %d (0x%04X)", params->step_mv, step_code, step_code);
    rs485_set_dpv_param(addr, DPV_STEP_POTENTIAL, step_code);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    ESP_LOGI(TAG, "Direction (resend): %d (%s)", params->direction,
             params->direction == DIR_POSITIVE ? "Positive" : "Negative");
    rs485_set_dpv_param(addr, DPV_DIRECTION, params->direction);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 脉冲周期总数 (对应Pico脚本的 0x10 参数)
    ESP_LOGI(TAG, "Pulse Count (N): %d", total_points);
    rs485_set_dpv_param(addr, DPV_PULSE_COUNT, total_points);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 安全重发：在发送N之后再次下发起止电位，避免N触发内部重算导致回到旧值
    ESP_LOGI(TAG, "--- Safety Resend Start/End After N ---");
    start_code = voltage_to_dac_code(params->start_mv);
    ESP_LOGI(TAG, "Initial Potential (resend after N): %dmV -> DAC 0x%04X", params->start_mv, start_code);
    rs485_set_dpv_param(addr, DPV_INIT_POTENTIAL, start_code);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    end_code = voltage_to_dac_code(params->end_mv);
    ESP_LOGI(TAG, "End Potential (resend after N): %dmV -> DAC 0x%04X", params->end_mv, end_code);
    rs485_set_dpv_param(addr, DPV_END_POTENTIAL, end_code);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 循环次数
    ESP_LOGI(TAG, "Loop Count: %d", params->loop_count);
    rs485_set_dpv_param(addr, DPV_LOOP_COUNT, params->loop_count);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    ESP_LOGI(TAG, "=== All DPV parameters sent! ===");
}

/* ========================================================================
 * 发送i-t参数到下位机
 * ======================================================================== */

static void send_all_it_params(void)
{
    ui_context_t *ctx = ui_get_context();
    it_params_t *params = &ctx->it_params;
    rs485_voltage_calibration_t cal = {0};
    rs485_get_voltage_calibration(&cal);

    const uint8_t addr = 1;
    const uint32_t delay_ms = 20;
    const uint32_t settle_ms = 100;

    ESP_LOGI(TAG, "--- Init i-t Mode ---");
    ESP_LOGI(TAG, "Voltage cal: enabled=%d, gain=%.6f, offset=%.2fmV",
             cal.enabled ? 1 : 0, cal.gain, cal.offset_mv);
    rs485_status_t status = rs485_init_it(addr);
    if (status != RS485_OK) {
        ESP_LOGE(TAG, "i-t init failed! Aborting.");
        return;
    }
    vTaskDelay(pdMS_TO_TICKS(delay_ms));
    vTaskDelay(pdMS_TO_TICKS(settle_ms));

    // 恒电位/恒电流模式切换
    uint16_t mode_code = (params->mode == 0) ? 0x0000 : 0xFFFF;
    ESP_LOGI(TAG, "Potentiostat Mode: %s", params->mode == 0 ? "Potential" : "Current");
    status = rs485_set_potentiostat_mode(addr, params->mode != 0);
    if (status != RS485_OK) {
        ESP_LOGE(TAG, "Set potentiostat mode failed: %d (code=0x%04X)", status, mode_code);
        return;
    }
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 设定值：恒电位直接用mV，恒电流转换为等效电压
    int16_t set_mv = (params->mode == 0) ? params->setpoint_mv : current_uA_to_mv(params->setpoint_ua);
    // i-t初始电位按下位机DAC码口径发送
    uint16_t set_code_protocol = voltage_to_protocol(set_mv);
    uint16_t set_code_dac = voltage_to_dac_code(set_mv);
    uint16_t set_code = set_code_dac;
    ESP_LOGI(TAG, "Setpoint: %d %s -> %dmV -> DAC 0x%04X (protocol ref 0x%04X)",
             (params->mode == 0) ? params->setpoint_mv : params->setpoint_ua,
             (params->mode == 0) ? "mV" : "uA",
             set_mv, set_code, set_code_protocol);
    rs485_set_it_param(addr, IT_INIT_POTENTIAL, set_code);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 采样间隔
    ESP_LOGI(TAG, "Sample Interval: %u (%s)", params->sample_interval, time_unit_to_label(params->time_unit));
    rs485_set_it_param(addr, IT_SAMPLE_INTERVAL, params->sample_interval);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));
    rs485_set_it_param(addr, IT_SAMPLE_UNIT, params->time_unit);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 运行时间
    ESP_LOGI(TAG, "Run Time: %u (%s)", params->run_time, time_unit_to_label(params->time_unit));
    rs485_set_it_param(addr, IT_RUN_TIME, params->run_time);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));
    rs485_set_it_param(addr, IT_RUN_UNIT, params->time_unit);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 静置时间
    ESP_LOGI(TAG, "Quiet Time: %u (%s)", params->quiet_time, time_unit_to_label(params->time_unit));
    rs485_set_it_param(addr, IT_QUIET_TIME, params->quiet_time);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));
    rs485_set_it_param(addr, IT_QUIET_UNIT, params->time_unit);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 灵敏度
    ESP_LOGI(TAG, "Sensitivity Level: %d", params->sensitivity);
    rs485_set_it_param(addr, IT_SENSITIVITY, params->sensitivity);
    vTaskDelay(pdMS_TO_TICKS(delay_ms));
    // 同步发送通用灵敏度命令，确保模拟前端量程切换生效
    rs485_status_t sens_status = rs485_set_sensitivity(addr, params->sensitivity);
    if (sens_status != RS485_OK) {
        ESP_LOGW(TAG, "Direct sensitivity command failed: %d", sens_status);
    }
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    ESP_LOGI(TAG, "=== All i-t parameters sent! ===");
}

/* ========================================================================
 * 发送LSV参数到下位机
 * ======================================================================== */

static bool send_all_lsv_params(void)
{
    ui_context_t *ctx = ui_get_context();
    lsv_params_t *params = &ctx->lsv_params;

    const uint8_t addr = 1;
    const uint32_t delay_ms = 20;
    const uint32_t settle_ms = 100;
    bool ok = true;

    ESP_LOGI(TAG, "--- Init LSV Mode ---");
    rs485_status_t status = rs485_init_lsv(addr);
    if (status != RS485_OK) {
        ESP_LOGW(TAG, "LSV init failed (%d). Continue sending params anyway.", status);
    } else {
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
        vTaskDelay(pdMS_TO_TICKS(settle_ms));
    }

    params->total_points = ui_calculate_lsv_points(params);
    ESP_LOGI(TAG, "Calculated total points: %d", params->total_points);

    // 初始电位 (0.1mV 编码)
    uint16_t start_code = voltage_to_protocol(params->start_mv);
    ESP_LOGI(TAG, "Initial Potential: %dmV -> 0x%04X", params->start_mv, start_code);
    status = rs485_set_lsv_param(addr, LSV_INIT_POTENTIAL, start_code);
    if (status != RS485_OK) ok = false;
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 终止电位 (0.1mV 编码)
    uint16_t end_code = voltage_to_protocol(params->end_mv);
    ESP_LOGI(TAG, "End Potential: %dmV -> 0x%04X", params->end_mv, end_code);
    status = rs485_set_lsv_param(addr, LSV_END_POTENTIAL, end_code);
    if (status != RS485_OK) ok = false;
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 扫描速度 (0.1mV/s)
    uint16_t scan_rate_code = delta_mv_to_protocol((int16_t)params->scan_rate_mv_s);
    ESP_LOGI(TAG, "Scan Rate: %dmV/s -> 0x%04X", params->scan_rate_mv_s, scan_rate_code);
    status = rs485_set_lsv_param(addr, LSV_SCAN_RATE, scan_rate_code);
    if (status != RS485_OK) ok = false;
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 采样间隔 (0.1mV)
    uint16_t sample_interval_code = delta_mv_to_protocol((int16_t)params->sample_interval_mv);
    ESP_LOGI(TAG, "Sample Interval: %dmV -> 0x%04X", params->sample_interval_mv, sample_interval_code);
    status = rs485_set_lsv_param(addr, LSV_SAMPLE_INTERVAL, sample_interval_code);
    if (status != RS485_OK) ok = false;
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 静置时间 (s)
    ESP_LOGI(TAG, "Quiet Time: %ds", params->quiet_time_s);
    status = rs485_set_lsv_param(addr, LSV_QUIET_TIME, params->quiet_time_s);
    if (status != RS485_OK) ok = false;
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 灵敏度
    ESP_LOGI(TAG, "Sensitivity Level: %d", params->sensitivity);
    status = rs485_set_lsv_param(addr, LSV_SENSITIVITY, params->sensitivity);
    if (status != RS485_OK) ok = false;
    vTaskDelay(pdMS_TO_TICKS(delay_ms));
    // 同步发送通用灵敏度命令，确保模拟前端量程切换生效
    status = rs485_set_sensitivity(addr, params->sensitivity);
    if (status != RS485_OK) {
        ok = false;
        ESP_LOGW(TAG, "Direct sensitivity command failed: %d", status);
    }
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    // 滤波参数 (保留)
    ESP_LOGI(TAG, "Filter Param: %d", params->filter_param);
    status = rs485_set_lsv_param(addr, LSV_FILTER_PARAM, params->filter_param);
    if (status != RS485_OK) ok = false;
    vTaskDelay(pdMS_TO_TICKS(delay_ms));

    ESP_LOGI(TAG, "=== All LSV parameters sent! ===");
    return ok;
}

/* ========================================================================
 * 数据采集任务
 * ======================================================================== */

// 灵敏度档位对应的反馈电阻 (与Pico脚本一致)
static const uint32_t SENS_TO_RF_OHM[] = {
    100,     // 0: 50mA
    1000,    // 1: 5mA
    5000,    // 2: 1mA
    10000,   // 3: 500uA
    50000,   // 4: 100uA
    100000,  // 5: 50uA
    200000,  // 6: 25uA
    200000   // 7: 10uA
};

/**
 * @brief 将ADC原始值转换为信号电压 (mV)
 * @param raw_u16 16位ADC原始值
 * @return 信号电压 (mV)
 */
static int32_t raw_adc_diff_from_0x8000(uint16_t raw_u16)
{
    return (int32_t)raw_u16 - 0x8000;
}

/**
 * @brief 按公式将ADC原始值转换为信号电压 (mV)
 *        signal(V) = 1.65 - ((raw - 0x8000) / 65536) * 3.3
 * @return 信号电压 (mV)
 */
static float raw_to_signal_mV_formula(uint16_t raw_u16)
{
    int32_t raw_diff = raw_adc_diff_from_0x8000(raw_u16);
    float signal_v = 1.65f - ((float)raw_diff / 65536.0f) * 3.3f;
    return signal_v * 1000.0f;
}

/**
 * @brief 将信号电压转换为电流值 (uA)
 * @param signal_mV 信号电压 (mV)
 * @param sensitivity 灵敏度档位 (0-7)
 * @return 电流值 (uA)
 */
static float signal_mV_to_current_uA(float signal_mV, uint8_t sensitivity)
{
    uint32_t Rf = SENS_TO_RF_OHM[sensitivity & 0x07];
    // I = 5*4* V / R, 转换为uA: 4 * signal_mV * 1000 / Rf
    return (20.0f * signal_mV * 1000.0f) / (float)Rf;
}

/**
 * @brief 数据采集任务 - 持续轮询下位机获取测量数据
 */
static void data_collect_task(void *arg)
{
    ESP_LOGI(TAG, "========================================");
    ESP_LOGI(TAG, "=== Data Collection Task Started ===");
    ESP_LOGI(TAG, "========================================");

    ui_context_t *ctx = ui_get_context();
    bool is_it = (ctx->exp_type == EXPERIMENT_TYPE_IT);
    bool is_lsv = (ctx->exp_type == EXPERIMENT_TYPE_LSV);
    bool is_dpv = (ctx->exp_type == EXPERIMENT_TYPE_DPV);
    uint16_t point_index = 0;

    dpv_params_t *params = &ctx->dpv_params;
    it_params_t *it_params = &ctx->it_params;
    lsv_params_t *lsv_params = &ctx->lsv_params;

    int16_t current_potential = 0;
    int16_t step = 0;
    if (!is_it) {
        if (is_lsv) {
            current_potential = lsv_params->start_mv;
            int16_t interval_mv = (int16_t)lsv_params->sample_interval_mv;
            step = (lsv_params->end_mv >= lsv_params->start_mv) ? interval_mv : (int16_t)(-interval_mv);
        } else {
            current_potential = params->start_mv;
            step = (params->direction == DIR_POSITIVE) ? params->step_mv : -params->step_mv;
        }
    }

    uint32_t poll_interval_ms = 20;
    if (is_it) {
        uint32_t unit_ms = time_unit_to_ms(it_params->time_unit);
        uint32_t interval_ms = (uint32_t)it_params->sample_interval * unit_ms;
        if (interval_ms == 0) interval_ms = 1;
        poll_interval_ms = (interval_ms < 20) ? interval_ms : 20;
    } else if (is_lsv) {
        uint32_t step_time_ms = 0;
        if (lsv_params->scan_rate_mv_s > 0 && lsv_params->sample_interval_mv > 0) {
            step_time_ms = ((uint32_t)lsv_params->sample_interval_mv * 1000U) / lsv_params->scan_rate_mv_s;
        }
        if (step_time_ms == 0) step_time_ms = 1;
        poll_interval_ms = (step_time_ms < 20) ? step_time_ms : 20;
    }

    uint8_t sens = is_it ? it_params->sensitivity : (is_lsv ? lsv_params->sensitivity : params->sensitivity);
    ESP_LOGI(TAG, "Poll interval: %lu ms, Sensitivity: %d", poll_interval_ms, sens);
    ESP_LOGI(TAG, "Rf = %lu Ohm", SENS_TO_RF_OHM[sens & 0x07]);
    ESP_LOGI(TAG, "Current scale: 1mV -> %.3fuA", 4000.0f / (float)SENS_TO_RF_OHM[sens & 0x07]);
    ESP_LOGI(TAG, "Collect decode: raw_diff = raw - 0x8000, I = 4*(1.65 - raw_diff/65536*3.3)/R");

    // One-shot ADC read for debugging (CMD_AD7683_READ)
    uint16_t adc_raw = 0;
    rs485_status_t adc_status = rs485_read_adc(1, &adc_raw);
    if (adc_status == RS485_OK) {
        int32_t raw_diff = raw_adc_diff_from_0x8000(adc_raw);
        float signal_mV = raw_to_signal_mV_formula(adc_raw);
        float current_ua = signal_mV_to_current_uA(signal_mV, sens);
        ESP_LOGI(TAG,
                 "AD7683 raw=0x%04X, raw-0x8000=%ld, signal=%.2fmV, I=%.4fuA",
                 adc_raw, (long)raw_diff, signal_mV, current_ua);
    } else {
        ESP_LOGW(TAG, "AD7683 read failed: %d", adc_status);
    }

    uint16_t total_points = is_it ? it_params->total_points :
                           (is_lsv ? lsv_params->total_points : params->total_points);

    if (is_it) {
        int16_t set_mv_diag = (it_params->mode == 0) ? it_params->setpoint_mv : current_uA_to_mv(it_params->setpoint_ua);
        printf("\n--- IT Diagnostic Export (CSV) ---\n");
        printf("Idx,Time(%s),Setpoint(mV),CollectRaw,CollectRawDiff,CollectSignal(mV),AD7683Raw,AD7683RawDiff,AD7683Signal(mV),I_collect(uA),I_ad7683(uA)\n",
               time_unit_to_label(it_params->time_unit));
        printf("meta,,,,,,,,,,mode=%s,setpoint_mv=%d,sensitivity=%u,rf_ohm=%lu\n",
               it_params->mode == 0 ? "Potential" : "Current",
               set_mv_diag, it_params->sensitivity, SENS_TO_RF_OHM[sens & 0x07]);
    } else if (is_dpv) {
        printf("\n--- DPV Diagnostic Export (CSV) ---\n");
        printf("Idx,Potential(mV),CollectRaw,CollectRawDiff,CollectSignal(mV),AD7683Raw,AD7683RawDiff,AD7683Signal(mV),I_collect(uA),I_ad7683(uA)\n");
        printf("meta,,,,,,,,,,start_mv=%d,end_mv=%d,step_mv=%d,amp_mv=%d,sensitivity=%u,rf_ohm=%lu\n",
               params->start_mv, params->end_mv, params->step_mv, params->pulse_amp_mv,
               params->sensitivity, SENS_TO_RF_OHM[sens & 0x07]);
    }

    while (data_collect_running && point_index < total_points) {
        collect_status_t status;
        uint16_t raw_data = 0;

        // 轮询采集数据 (发送 0x04/0x00 命令)
        rs485_status_t result = rs485_collect_data(1, &status, &raw_data);

        if (result == RS485_OK) {
            if (status == COLLECT_DATA_READY) {
                // 采集换算：统一按raw减0x8000后套公式
                uint16_t raw_for_calc = raw_data;
                float signal_mV = raw_to_signal_mV_formula(raw_for_calc);
                float current_ua = signal_mV_to_current_uA(signal_mV, sens);

                if (is_it) {
                    int32_t t_val = (int32_t)point_index * (int32_t)it_params->sample_interval;
                    if (t_val > 32767) t_val = 32767;
                    if (t_val < 0) t_val = 0;

                    // 诊断导出：同一时刻同时采样0x04和0x10，便于核对下位机数据语义
                    uint16_t ad_raw = 0;
                    rs485_status_t ad_status = rs485_read_adc(1, &ad_raw);
                    int32_t collect_diff = raw_adc_diff_from_0x8000(raw_data);
                    int32_t ad_diff = (ad_status == RS485_OK) ? raw_adc_diff_from_0x8000(ad_raw) : 0;
                    float collect_sig = raw_to_signal_mV_formula(raw_data);
                    float ad_sig = (ad_status == RS485_OK) ? raw_to_signal_mV_formula(ad_raw) : NAN;
                    float i_collect = signal_mV_to_current_uA(collect_sig, sens);
                    float i_ad = (ad_status == RS485_OK) ? signal_mV_to_current_uA(ad_sig, sens) : NAN;
                    int16_t set_mv_diag = (it_params->mode == 0) ? it_params->setpoint_mv : current_uA_to_mv(it_params->setpoint_ua);

                    printf("%u,%d,%d,0x%04X,%ld,%.3f,0x%04X,%ld,%.3f,%.4f,%.4f\n",
                           (unsigned)point_index, (int)t_val, set_mv_diag, raw_data,
                           (long)collect_diff, collect_sig,
                           ad_status == RS485_OK ? ad_raw : 0xFFFF,
                           (long)ad_diff, ad_sig, i_collect, i_ad);

                    ESP_LOGI(TAG, "Point %d: t=%d%s, I=%.4fuA (raw=0x%04X, sig=%.2fmV)",
                             point_index, (int)t_val, time_unit_to_label(it_params->time_unit),
                             current_ua, raw_for_calc, signal_mV);
                    ui_add_data_point_debug((int16_t)t_val, current_ua, raw_for_calc, signal_mV);
                    point_index++;
                } else {
                    if (is_dpv) {
                        uint16_t ad_raw = 0;
                        rs485_status_t ad_status = rs485_read_adc(1, &ad_raw);
                        int32_t collect_diff = raw_adc_diff_from_0x8000(raw_data);
                        int32_t ad_diff = (ad_status == RS485_OK) ? raw_adc_diff_from_0x8000(ad_raw) : 0;
                        float collect_sig = raw_to_signal_mV_formula(raw_data);
                        float ad_sig = (ad_status == RS485_OK) ? raw_to_signal_mV_formula(ad_raw) : NAN;
                        float i_collect = signal_mV_to_current_uA(collect_sig, sens);
                        float i_ad = (ad_status == RS485_OK) ? signal_mV_to_current_uA(ad_sig, sens) : NAN;

                        printf("%u,%d,0x%04X,%ld,%.3f,0x%04X,%ld,%.3f,%.4f,%.4f\n",
                               (unsigned)point_index, current_potential, raw_data,
                               (long)collect_diff, collect_sig,
                               ad_status == RS485_OK ? ad_raw : 0xFFFF,
                               (long)ad_diff, ad_sig, i_collect, i_ad);
                    }

                    ESP_LOGI(TAG, "Point %d: E=%dmV, I=%.4fuA (raw=0x%04X, sig=%.2fmV)",
                             point_index, current_potential, current_ua, raw_for_calc, signal_mV);

                    // 添加数据点到UI
                    ui_add_data_point_debug(current_potential, current_ua, raw_for_calc, signal_mV);

                    // 更新电位
                    current_potential += step;
                    point_index++;
                }

            } else if (status == COLLECT_FINISHED) {
                ESP_LOGI(TAG, "Experiment finished by device!");
                ui_update_experiment_state(EXP_STATE_COMPLETED);
                break;

            } else if (status == COLLECT_NO_DATA) {
                // 没有新数据，继续等待
                // 不打印日志避免刷屏
            }
        } else {
            ESP_LOGW(TAG, "Collect data failed: %d", result);
        }

        // 等待下一次轮询 (20ms)
        vTaskDelay(pdMS_TO_TICKS(poll_interval_ms));
    }

    // 任务结束
    if (point_index >= total_points) {
        if (is_it) {
            printf("--- End IT Diagnostic Export ---\n\n");
        }
        ESP_LOGI(TAG, "========================================");
        ESP_LOGI(TAG, "Data collection complete: %d points", point_index);
        if (!is_it) {
            ESP_LOGI(TAG, "Voltage range covered (calculated):");
            if (is_lsv) {
                ESP_LOGI(TAG, "  Start: %dmV", lsv_params->start_mv);
                ESP_LOGI(TAG, "  End:   %dmV (calculated)", current_potential - step);
                ESP_LOGI(TAG, "  Expected end: %dmV", lsv_params->end_mv);
            } else {
                ESP_LOGI(TAG, "  Start: %dmV", params->start_mv);
                ESP_LOGI(TAG, "  End:   %dmV (calculated)", current_potential - step);
                ESP_LOGI(TAG, "  Expected end: %dmV", params->end_mv);
                ESP_LOGI(TAG, "Note: The voltages above are ESP32 calculations.");
                ESP_LOGI(TAG, "The actual DAC output is controlled by STM32.");
            }
        }
        ESP_LOGI(TAG, "========================================");
        ui_update_experiment_state(EXP_STATE_COMPLETED);
    }

    ESP_LOGI(TAG, "Data collection task stopped");
    data_collect_running = false;
    data_collect_task_handle = NULL;
    vTaskDelete(NULL);
}

/**
 * @brief 停止数据采集任务
 */
void ui_params_stop_data_collect(void)
{
    if (data_collect_running || data_collect_task_handle != NULL) {
        ESP_LOGI(TAG, "Stopping data collection task...");
        data_collect_running = false;

        uint32_t wait_ms = 0;
        while (data_collect_task_handle != NULL && wait_ms < 500) {
            vTaskDelay(pdMS_TO_TICKS(20));
            wait_ms += 20;
        }
    }
}


