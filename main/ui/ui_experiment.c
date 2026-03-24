/**
 * @file ui_experiment.c
 * @brief 实验运行界面实现
 */

#include "ui_experiment.h"
#include "ui_common.h"
#include "ui_params.h"
#include "ui_result.h"
#include "rs485_comm.h"
#include "ui_fonts.h"
#include "esp_log.h"
#include <stdio.h>
#include <math.h>

static const char *TAG = "UI_EXP";

/* ========================================================================
 * 私有变量
 * ======================================================================== */

static lv_obj_t *screen = NULL;
static lv_obj_t *root = NULL;

// 标题和状态
static lv_obj_t *title_label = NULL;
static lv_obj_t *state_label = NULL;
static lv_obj_t *status_badge = NULL;
static lv_obj_t *conn_label = NULL;
static lv_obj_t *countdown_label = NULL;

// 进度条
static lv_obj_t *progress_bar = NULL;
static lv_obj_t *progress_label = NULL;

// 图表
static lv_obj_t *chart_container = NULL;
static lv_obj_t *chart = NULL;
static lv_chart_series_t *series = NULL;
static lv_obj_t *x_axis_line = NULL;
#define MAX_X_LABELS 9
static lv_obj_t *x_labels[MAX_X_LABELS] = {0};
static lv_obj_t *x_ticks[MAX_X_LABELS] = {0};
#define MAX_Y_LABELS 6
static lv_obj_t *y_labels[MAX_Y_LABELS] = {0};
static lv_obj_t *y_ticks[MAX_Y_LABELS] = {0};
static lv_obj_t *x_unit_label = NULL;
static lv_obj_t *y_unit_label = NULL;

// 工具条与按钮
static lv_obj_t *toolbar_chart = NULL;
static lv_obj_t *toolbar_action = NULL;
static lv_obj_t *action_running = NULL;
static lv_obj_t *action_completed = NULL;
static lv_obj_t *action_error = NULL;
static lv_obj_t *btn_stop = NULL;
static lv_obj_t *btn_finish = NULL;
static lv_obj_t *btn_pause = NULL;
static lv_obj_t *btn_mark = NULL;
static lv_obj_t *btn_export = NULL;
static lv_obj_t *btn_analysis = NULL;
static lv_obj_t *btn_retry = NULL;
static lv_obj_t *btn_error_back = NULL;
static bool chart_pan_enabled = true;

// 图表数据缓冲区
#define CHART_POINTS_MAX 200
#define Y_SCALE 10  // 0.1uA resolution for axis labels
static lv_coord_t chart_x_data[CHART_POINTS_MAX];
static lv_coord_t chart_y_data[CHART_POINTS_MAX];
static uint16_t chart_point_count = 0;

// 图表交互状态
static int32_t chart_zoom_x = 256;  // 256 = 1x
static int32_t chart_zoom_y = 256;
static int16_t x_axis_min = 0;
static int16_t x_axis_max = CHART_POINTS_MAX - 1;
static int16_t y_axis_min = -100;
static int16_t y_axis_max = 100;

/* ========================================================================
 * 私有函数声明
 * ======================================================================== */

static void btn_stop_event_cb(lv_event_t *e);
static void btn_finish_event_cb(lv_event_t *e);
static void btn_mark_event_cb(lv_event_t *e);
static void btn_export_event_cb(lv_event_t *e);
static void btn_analysis_event_cb(lv_event_t *e);
static void btn_retry_event_cb(lv_event_t *e);
static void btn_error_back_event_cb(lv_event_t *e);
static void pan_toggle_event_cb(lv_event_t *e);
static void zoom_in_event_cb(lv_event_t *e);
static void zoom_out_event_cb(lv_event_t *e);
static void zoom_reset_event_cb(lv_event_t *e);
static void chart_scroll_event_cb(lv_event_t *e);
static void chart_zoom_apply(lv_obj_t *target, int32_t zoom);
static void chart_update_axis_overlay(void);
static void chart_update_x_labels(void);
static void chart_update_y_labels(void);
static void chart_update_axis_units(void);
static int32_t calc_x_tick_step(int32_t range);
static void chart_get_view_x_range(int32_t *out_min, int32_t *out_max);
static void chart_get_view_y_range(int32_t *out_min, int32_t *out_max);
static void chart_center_on_data(lv_obj_t *target, bool center_x, bool center_y);
static void chart_center_on_value(lv_obj_t *target, int32_t x_value, int32_t y_value);
static void format_y_label(char *buf, size_t size, int32_t value);
static const char* chart_time_unit_label(uint8_t unit);
static lv_obj_t* create_toolbar_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb, void *user_data);

/* ========================================================================
 * 公共接口实现
 * ======================================================================== */

lv_obj_t* ui_experiment_create(void)
{
    // 创建屏幕
    screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0xEAF3F9), 0);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);  // 禁用屏幕滚动，保持按钮固定

    // 根容器 - 采用Flex Column布局
    root = lv_obj_create(screen);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(root, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_clear_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_all(root, 8, 0);
    lv_obj_set_style_pad_row(root, 6, 0);

    lv_coord_t vres = lv_disp_get_ver_res(NULL);
    lv_coord_t top_h = (vres >= 600) ? 56 : (vres >= 480 ? 50 : 44);
    lv_coord_t chart_tb_h = (vres >= 600) ? 52 : (vres >= 480 ? 48 : 44);
    lv_coord_t action_h = (vres >= 600) ? 64 : (vres >= 480 ? 58 : 52);
    lv_coord_t action_btn_h = (action_h > 16) ? (action_h - 12) : action_h;

    // 顶部状态栏
    lv_obj_t *top_bar = lv_obj_create(root);
    lv_obj_set_size(top_bar, LV_PCT(100), top_h);
    lv_obj_set_style_bg_color(top_bar, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_color(top_bar, lv_color_hex(0xD1E3F0), 0);
    lv_obj_set_style_border_width(top_bar, 1, 0);
    lv_obj_set_style_radius(top_bar, 8, 0);
    lv_obj_set_style_pad_all(top_bar, 6, 0);
    lv_obj_set_style_pad_row(top_bar, 4, 0);
    lv_obj_set_flex_flow(top_bar, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(top_bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    lv_obj_t *top_row = lv_obj_create(top_bar);
    lv_obj_set_size(top_row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(top_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(top_row, 0, 0);
    lv_obj_set_flex_flow(top_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    title_label = lv_label_create(top_row);
    lv_label_set_text(title_label, ui_tr("DPV Experiment", "DPV 实验"));
    lv_obj_set_style_text_font(title_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(title_label, lv_color_hex(0x1E88E5), 0);

    status_badge = lv_obj_create(top_row);
    lv_obj_set_style_bg_color(status_badge, lv_color_hex(0x26A69A), 0);
    lv_obj_set_style_radius(status_badge, 12, 0);
    lv_obj_set_style_pad_hor(status_badge, 10, 0);
    lv_obj_set_style_pad_ver(status_badge, 2, 0);
    lv_obj_set_style_border_width(status_badge, 0, 0);
    lv_obj_set_flex_flow(status_badge, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(status_badge, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    state_label = lv_label_create(status_badge);
    lv_label_set_text(state_label, ui_tr("Running", "运行中"));
    lv_obj_set_style_text_font(state_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(state_label, lv_color_hex(0xFFFFFF), 0);

    lv_obj_t *top_right = lv_obj_create(top_row);
    lv_obj_set_style_bg_opa(top_right, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(top_right, 0, 0);
    lv_obj_set_flex_flow(top_right, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(top_right, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    conn_label = lv_label_create(top_right);
    lv_label_set_text(conn_label, ui_tr(LV_SYMBOL_WIFI " Connected", LV_SYMBOL_WIFI " 已连接"));
    lv_obj_set_style_text_font(conn_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(conn_label, lv_color_hex(0x26A69A), 0);

    // 进度条
    progress_bar = lv_bar_create(top_bar);
    lv_obj_set_size(progress_bar, LV_PCT(100), 6);
    lv_bar_set_value(progress_bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(progress_bar, lv_color_hex(0xDDEAF4), 0);
    lv_obj_set_style_bg_color(progress_bar, lv_color_hex(0x1E88E5), LV_PART_INDICATOR);
    lv_obj_set_style_radius(progress_bar, 3, 0);

    // 主图容器
    chart_container = lv_obj_create(root);
    lv_obj_set_size(chart_container, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_grow(chart_container, 1);
    lv_obj_set_style_bg_color(chart_container, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_color(chart_container, lv_color_hex(0xD1E3F0), 0);
    lv_obj_set_style_border_width(chart_container, 1, 0);
    lv_obj_set_style_radius(chart_container, 8, 0);
    lv_obj_set_style_pad_all(chart_container, 6, 0);
    lv_obj_clear_flag(chart_container, LV_OBJ_FLAG_SCROLLABLE);

    // 创建图表 - 填满容器
    chart = lv_chart_create(chart_container);
    lv_obj_set_size(chart, LV_PCT(100), LV_PCT(100));
    lv_chart_set_type(chart, LV_CHART_TYPE_SCATTER);
    lv_chart_set_point_count(chart, CHART_POINTS_MAX);
    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_X, 0, CHART_POINTS_MAX - 1);
    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, -100, 100);
    lv_chart_set_div_line_count(chart, 5, 8);
    lv_chart_set_axis_tick(chart, LV_CHART_AXIS_PRIMARY_X, 6, 3, 5, 2, false, 16);
    lv_chart_set_axis_tick(chart, LV_CHART_AXIS_PRIMARY_Y, 6, 3, 6, 2, false, 16);
    lv_chart_set_zoom_x(chart, chart_zoom_x);
    lv_chart_set_zoom_y(chart, chart_zoom_y);
    lv_obj_add_flag(chart, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(chart, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(chart, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_event_cb(chart, chart_scroll_event_cb, LV_EVENT_SCROLL, NULL);
    lv_obj_add_event_cb(chart, chart_scroll_event_cb, LV_EVENT_SCROLL_END, NULL);

    // 设置图表样式
    lv_obj_set_style_bg_color(chart, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_color(chart, lv_color_hex(0xD1E3F0), 0);
    lv_obj_set_style_border_width(chart, 1, 0);
    lv_obj_set_style_line_width(chart, 2, LV_PART_ITEMS);
    lv_obj_set_style_size(chart, 0, LV_PART_INDICATOR);  // 隐藏点
    lv_obj_set_style_text_color(chart, lv_color_hex(0x37474F), LV_PART_TICKS);
    lv_obj_set_style_text_font(chart, ui_font_16(), LV_PART_TICKS);
    lv_obj_set_style_line_opa(chart, LV_OPA_TRANSP, LV_PART_TICKS);
    lv_obj_set_style_text_opa(chart, LV_OPA_TRANSP, LV_PART_TICKS);
    lv_obj_set_style_pad_left(chart, 80, 0);
    lv_obj_set_style_pad_bottom(chart, 28, 0);
    lv_obj_set_style_pad_top(chart, 6, 0);
    lv_obj_set_style_pad_right(chart, 10, 0);

    // 创建数据系列
    series = lv_chart_add_series(chart, lv_color_hex(0x1E88E5), LV_CHART_AXIS_PRIMARY_Y);
    lv_chart_set_ext_x_array(chart, series, chart_x_data);
    lv_chart_set_ext_y_array(chart, series, chart_y_data);

    // 自定义X轴线与标签
    x_axis_line = lv_line_create(root);
    lv_obj_set_style_line_width(x_axis_line, 2, 0);
    lv_obj_set_style_line_color(x_axis_line, lv_color_hex(0x607D8B), 0);
    lv_obj_add_flag(x_axis_line, LV_OBJ_FLAG_IGNORE_LAYOUT);

    for (int i = 0; i < MAX_X_LABELS; i++) {
        x_ticks[i] = lv_line_create(root);
        lv_obj_set_style_line_width(x_ticks[i], 1, 0);
        lv_obj_set_style_line_color(x_ticks[i], lv_color_hex(0x4CAF50), 0);
        lv_obj_add_flag(x_ticks[i], LV_OBJ_FLAG_IGNORE_LAYOUT);

        x_labels[i] = lv_label_create(root);
        lv_obj_set_style_text_font(x_labels[i], ui_font_16(), 0);
        lv_obj_set_style_text_color(x_labels[i], lv_color_hex(0x4CAF50), 0);
        lv_obj_set_style_text_font(x_labels[i], ui_font_16(), 0);
        lv_obj_set_width(x_labels[i], 60);
        lv_obj_set_style_text_align(x_labels[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_add_flag(x_labels[i], LV_OBJ_FLAG_IGNORE_LAYOUT);
    }

    for (int i = 0; i < MAX_Y_LABELS; i++) {
        y_ticks[i] = lv_line_create(root);
        lv_obj_set_style_line_width(y_ticks[i], 1, 0);
        lv_obj_set_style_line_color(y_ticks[i], lv_color_hex(0x90A4AE), 0);
        lv_obj_add_flag(y_ticks[i], LV_OBJ_FLAG_IGNORE_LAYOUT);

        y_labels[i] = lv_label_create(root);
        lv_obj_set_style_text_font(y_labels[i], ui_font_16(), 0);
        lv_obj_set_style_text_color(y_labels[i], lv_color_hex(0x37474F), 0);
        lv_obj_set_width(y_labels[i], 64);
        lv_obj_set_style_text_align(y_labels[i], LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_add_flag(y_labels[i], LV_OBJ_FLAG_IGNORE_LAYOUT);
    }

    x_unit_label = lv_label_create(root);
    lv_label_set_text(x_unit_label, "mV");
    lv_obj_set_style_text_font(x_unit_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(x_unit_label, lv_color_hex(0x4CAF50), 0);
    lv_obj_add_flag(x_unit_label, LV_OBJ_FLAG_IGNORE_LAYOUT);

    y_unit_label = lv_label_create(root);
    lv_label_set_text(y_unit_label, "uA");
    lv_obj_set_style_text_font(y_unit_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(y_unit_label, lv_color_hex(0x37474F), 0);
    lv_obj_add_flag(y_unit_label, LV_OBJ_FLAG_IGNORE_LAYOUT);

    // 图形工具条
    toolbar_chart = lv_obj_create(root);
    lv_obj_set_size(toolbar_chart, LV_PCT(100), chart_tb_h);
    lv_obj_set_style_bg_color(toolbar_chart, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_color(toolbar_chart, lv_color_hex(0xD1E3F0), 0);
    lv_obj_set_style_border_width(toolbar_chart, 1, 0);
    lv_obj_set_style_radius(toolbar_chart, 8, 0);
    lv_obj_set_style_pad_all(toolbar_chart, 6, 0);
    lv_obj_set_style_pad_column(toolbar_chart, 6, 0);
    lv_obj_set_flex_flow(toolbar_chart, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(toolbar_chart, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *btn_pan = create_toolbar_button(toolbar_chart, "Pan", pan_toggle_event_cb, chart);
    lv_obj_add_state(btn_pan, LV_STATE_CHECKED);
    (void)create_toolbar_button(toolbar_chart, "Zoom +", zoom_in_event_cb, chart);
    (void)create_toolbar_button(toolbar_chart, "Zoom -", zoom_out_event_cb, chart);
    (void)create_toolbar_button(toolbar_chart, "1:1", zoom_reset_event_cb, chart);

    // 操作工具条
    toolbar_action = lv_obj_create(root);
    lv_obj_set_size(toolbar_action, LV_PCT(100), action_h);
    lv_obj_set_style_bg_color(toolbar_action, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_color(toolbar_action, lv_color_hex(0xD1E3F0), 0);
    lv_obj_set_style_border_width(toolbar_action, 1, 0);
    lv_obj_set_style_radius(toolbar_action, 8, 0);
    lv_obj_set_style_pad_all(toolbar_action, 6, 0);
    lv_obj_set_style_pad_column(toolbar_action, 6, 0);
    lv_obj_set_flex_flow(toolbar_action, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(toolbar_action, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    action_running = lv_obj_create(toolbar_action);
    lv_obj_set_size(action_running, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_grow(action_running, 1);
    lv_obj_set_style_bg_opa(action_running, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(action_running, 0, 0);
    lv_obj_set_flex_flow(action_running, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(action_running, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(action_running, 6, 0);

    btn_pause = lv_btn_create(action_running);
    lv_obj_set_height(btn_pause, action_btn_h);
    lv_obj_set_flex_grow(btn_pause, 1);
    lv_obj_set_style_bg_color(btn_pause, lv_color_hex(0xB0BEC5), 0);
    lv_obj_set_style_radius(btn_pause, 8, 0);
    lv_obj_add_state(btn_pause, LV_STATE_DISABLED);
    lv_obj_t *pause_label = lv_label_create(btn_pause);
    lv_label_set_text(pause_label, ui_tr("Pause", "暂停"));
    lv_obj_set_style_text_font(pause_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(pause_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(pause_label);

    btn_stop = lv_btn_create(action_running);
    lv_obj_set_height(btn_stop, action_btn_h);
    lv_obj_set_flex_grow(btn_stop, 1);
    lv_obj_set_style_bg_color(btn_stop, lv_color_hex(0xEF5350), 0);
    lv_obj_set_style_bg_grad_color(btn_stop, lv_color_hex(0xEF5350), 0);
    lv_obj_set_style_bg_grad_dir(btn_stop, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_radius(btn_stop, 8, 0);
    lv_obj_add_event_cb(btn_stop, btn_stop_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *stop_label = lv_label_create(btn_stop);
    lv_label_set_text(stop_label, ui_tr("Stop", "停止"));
    lv_obj_set_style_text_font(stop_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(stop_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(stop_label);

    btn_mark = lv_btn_create(action_running);
    lv_obj_set_height(btn_mark, action_btn_h);
    lv_obj_set_flex_grow(btn_mark, 1);
    lv_obj_set_style_bg_color(btn_mark, lv_color_hex(0x00ACC1), 0);
    lv_obj_set_style_radius(btn_mark, 8, 0);
    lv_obj_add_event_cb(btn_mark, btn_mark_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *mark_label = lv_label_create(btn_mark);
    lv_label_set_text(mark_label, ui_tr("Mark", "标记"));
    lv_obj_set_style_text_font(mark_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(mark_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(mark_label);

    lv_obj_t *run_info = lv_obj_create(action_running);
    lv_obj_set_style_bg_opa(run_info, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(run_info, 0, 0);
    lv_obj_set_flex_flow(run_info, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(run_info, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_width(run_info, 120);

    countdown_label = lv_label_create(run_info);
    lv_label_set_text(countdown_label, "");
    lv_obj_set_style_text_font(countdown_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(countdown_label, lv_color_hex(0x5C6B74), 0);

    progress_label = lv_label_create(run_info);
    lv_label_set_text(progress_label, "0 / 0");
    lv_obj_set_style_text_font(progress_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(progress_label, lv_color_hex(0x2B3A42), 0);

    action_completed = lv_obj_create(toolbar_action);
    lv_obj_set_size(action_completed, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_grow(action_completed, 1);
    lv_obj_set_style_bg_opa(action_completed, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(action_completed, 0, 0);
    lv_obj_set_flex_flow(action_completed, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(action_completed, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(action_completed, 6, 0);
    lv_obj_add_flag(action_completed, LV_OBJ_FLAG_HIDDEN);

    btn_finish = lv_btn_create(action_completed);
    lv_obj_set_height(btn_finish, action_btn_h);
    lv_obj_set_flex_grow(btn_finish, 1);
    lv_obj_set_style_bg_color(btn_finish, lv_color_hex(0x1E88E5), 0);
    lv_obj_set_style_bg_grad_color(btn_finish, lv_color_hex(0x1E88E5), 0);
    lv_obj_set_style_bg_grad_dir(btn_finish, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_radius(btn_finish, 8, 0);
    lv_obj_add_event_cb(btn_finish, btn_finish_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *finish_label = lv_label_create(btn_finish);
    lv_label_set_text(finish_label, ui_tr("View Results", "查看结果"));
    lv_obj_set_style_text_font(finish_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(finish_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(finish_label);

    btn_export = lv_btn_create(action_completed);
    lv_obj_set_height(btn_export, action_btn_h);
    lv_obj_set_flex_grow(btn_export, 1);
    lv_obj_set_style_bg_color(btn_export, lv_color_hex(0x00ACC1), 0);
    lv_obj_set_style_bg_grad_color(btn_export, lv_color_hex(0x00ACC1), 0);
    lv_obj_set_style_bg_grad_dir(btn_export, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_radius(btn_export, 8, 0);
    lv_obj_add_event_cb(btn_export, btn_export_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *export_label = lv_label_create(btn_export);
    lv_label_set_text(export_label, ui_tr("Export", "导出"));
    lv_obj_set_style_text_font(export_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(export_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(export_label);

    btn_analysis = lv_btn_create(action_completed);
    lv_obj_set_height(btn_analysis, action_btn_h);
    lv_obj_set_flex_grow(btn_analysis, 1);
    lv_obj_set_style_bg_color(btn_analysis, lv_color_hex(0x7A8A94), 0);
    lv_obj_set_style_radius(btn_analysis, 8, 0);
    lv_obj_add_event_cb(btn_analysis, btn_analysis_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *analysis_label = lv_label_create(btn_analysis);
    lv_label_set_text(analysis_label, ui_tr("Analysis", "分析"));
    lv_obj_set_style_text_font(analysis_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(analysis_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(analysis_label);

    action_error = lv_obj_create(toolbar_action);
    lv_obj_set_size(action_error, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_grow(action_error, 1);
    lv_obj_set_style_bg_opa(action_error, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(action_error, 0, 0);
    lv_obj_set_flex_flow(action_error, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(action_error, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(action_error, 6, 0);
    lv_obj_add_flag(action_error, LV_OBJ_FLAG_HIDDEN);

    btn_retry = lv_btn_create(action_error);
    lv_obj_set_height(btn_retry, action_btn_h);
    lv_obj_set_flex_grow(btn_retry, 1);
    lv_obj_set_style_bg_color(btn_retry, lv_color_hex(0xEF5350), 0);
    lv_obj_set_style_radius(btn_retry, 8, 0);
    lv_obj_add_event_cb(btn_retry, btn_retry_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *retry_label = lv_label_create(btn_retry);
    lv_label_set_text(retry_label, ui_tr("Retry", "重试"));
    lv_obj_set_style_text_font(retry_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(retry_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(retry_label);

    btn_error_back = lv_btn_create(action_error);
    lv_obj_set_height(btn_error_back, action_btn_h);
    lv_obj_set_flex_grow(btn_error_back, 1);
    lv_obj_set_style_bg_color(btn_error_back, lv_color_hex(0xB0BEC5), 0);
    lv_obj_set_style_radius(btn_error_back, 8, 0);
    lv_obj_add_event_cb(btn_error_back, btn_error_back_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *back_label = lv_label_create(btn_error_back);
    lv_label_set_text(back_label, ui_tr("Back", "返回"));
    lv_obj_set_style_text_font(back_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(back_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(back_label);

    return screen;
}

void ui_experiment_show(void)
{
    chart_pan_enabled = true;
    ui_context_t *ctx = ui_get_context();
    if (title_label != NULL && ctx != NULL) {
        char buf[32];
        snprintf(buf, sizeof(buf), ui_tr("%s Experiment", "%s 实验"), ui_get_experiment_name(ctx->exp_type));
        lv_label_set_text(title_label, buf);
    }
    if (chart != NULL) {
        lv_obj_add_flag(chart, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(chart, LV_DIR_ALL);
        lv_obj_set_scrollbar_mode(chart, LV_SCROLLBAR_MODE_AUTO);
        chart_zoom_x = 256;
        chart_zoom_y = 256;
        lv_chart_set_zoom_x(chart, chart_zoom_x);
        lv_chart_set_zoom_y(chart, chart_zoom_y);
        lv_obj_scroll_to_x(chart, 0, LV_ANIM_OFF);
        lv_obj_scroll_to_y(chart, 0, LV_ANIM_OFF);
    }

    // 重置图表
    chart_point_count = 0;
    if (series != NULL) {
        for (int i = 0; i < CHART_POINTS_MAX; i++) {
            chart_y_data[i] = LV_CHART_POINT_NONE;
            chart_x_data[i] = 0;
        }
        lv_chart_set_ext_x_array(chart, series, chart_x_data);
        lv_chart_set_ext_y_array(chart, series, chart_y_data);
    }

    // 设置X轴范围
    if (ctx->exp_type == EXPERIMENT_TYPE_IT) {
        it_params_t *it_params = &ctx->it_params;
        int16_t x_min = 0;
        int16_t x_max = (it_params->run_time == 0) ? 1 : (int16_t)it_params->run_time;
        if (chart != NULL) {
            lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_X, x_min, x_max);
        }
        x_axis_min = x_min;
        x_axis_max = x_max;
        if (x_unit_label != NULL) {
            lv_label_set_text(x_unit_label, chart_time_unit_label(it_params->time_unit));
        }
    } else {
        // DPV: 真实电位范围 (mV)
        int16_t x_min = ctx->dpv_params.start_mv;
        int16_t x_max = ctx->dpv_params.end_mv;
        if (x_min > x_max) {
            int16_t tmp = x_min;
            x_min = x_max;
            x_max = tmp;
        }
        if (x_min == x_max) {
            x_min -= 1;
            x_max += 1;
        }
        if (chart != NULL) {
            lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_X, x_min, x_max);
        }
        x_axis_min = x_min;
        x_axis_max = x_max;
        if (x_unit_label != NULL) {
            lv_label_set_text(x_unit_label, "mV");
        }
    }

    for (int i = 0; i < CHART_POINTS_MAX; i++) {
        chart_x_data[i] = x_axis_min;
    }
    chart_update_axis_overlay();
    chart_update_x_labels();
    chart_update_y_labels();

    // 重置进度
    lv_bar_set_value(progress_bar, 0, LV_ANIM_OFF);
    lv_label_set_text(progress_label, "0 / 0");

    // 更新状态
    ui_experiment_update_state(EXP_STATE_RUNNING);
}

void ui_experiment_destroy(void)
{
    if (screen != NULL) {
        lv_obj_del(screen);
        screen = NULL;
        root = NULL;
        title_label = NULL;
        state_label = NULL;
        status_badge = NULL;
        conn_label = NULL;
        countdown_label = NULL;
        progress_bar = NULL;
        progress_label = NULL;
        chart_container = NULL;
        chart = NULL;
        series = NULL;
        x_axis_line = NULL;
        x_unit_label = NULL;
        y_unit_label = NULL;
        toolbar_chart = NULL;
        toolbar_action = NULL;
        action_running = NULL;
        action_completed = NULL;
        action_error = NULL;
        btn_stop = NULL;
        btn_finish = NULL;
        btn_pause = NULL;
        btn_mark = NULL;
        btn_export = NULL;
        btn_analysis = NULL;
        btn_retry = NULL;
        btn_error_back = NULL;
        for (int i = 0; i < MAX_X_LABELS; i++) {
            x_labels[i] = NULL;
            x_ticks[i] = NULL;
        }
        for (int i = 0; i < MAX_Y_LABELS; i++) {
            y_labels[i] = NULL;
            y_ticks[i] = NULL;
        }
    }
}

void ui_experiment_update_progress(uint16_t current, uint16_t total)
{
    if (progress_bar == NULL || progress_label == NULL) {
        return;
    }

    if (total == 0) {
        lv_bar_set_value(progress_bar, 0, LV_ANIM_OFF);
        lv_label_set_text(progress_label, "0 / 0");
        return;
    }

    // 更新进度条
    uint8_t percent = (current * 100) / total;
    lv_bar_set_value(progress_bar, percent, LV_ANIM_ON);

    // 更新文字
    char buf[32];
    snprintf(buf, sizeof(buf), "%u / %u", current, total);
    lv_label_set_text(progress_label, buf);
}

void ui_experiment_update_countdown(uint16_t seconds)
{
    if (countdown_label == NULL) {
        return;
    }

    if (seconds == 0) {
        lv_label_set_text(countdown_label, "");
        return;
    }

    char buf[32];
    uint16_t min = seconds / 60;
    uint16_t sec = seconds % 60;

    if (min > 0) {
        snprintf(buf, sizeof(buf), "Time: %u:%02u", min, sec);
    } else {
        snprintf(buf, sizeof(buf), "Time: %us", sec);
    }

    lv_label_set_text(countdown_label, buf);
}

void ui_experiment_update_state(experiment_state_t state)
{
    if (state_label == NULL) {
        return;
    }

    const char *state_str = ui_get_state_name(state);
    lv_label_set_text(state_label, state_str);

    // 根据状态改变颜色与操作栏
    uint32_t color;
    switch (state) {
        case EXP_STATE_RUNNING:
        case EXP_STATE_ENRICHING:
            color = 0x26A69A;  // 绿色
            if (action_running) lv_obj_clear_flag(action_running, LV_OBJ_FLAG_HIDDEN);
            if (action_completed) lv_obj_add_flag(action_completed, LV_OBJ_FLAG_HIDDEN);
            if (action_error) lv_obj_add_flag(action_error, LV_OBJ_FLAG_HIDDEN);
            break;
        case EXP_STATE_COMPLETED:
            color = 0x1E88E5;  // 蓝色
            if (action_running) lv_obj_add_flag(action_running, LV_OBJ_FLAG_HIDDEN);
            if (action_completed) lv_obj_clear_flag(action_completed, LV_OBJ_FLAG_HIDDEN);
            if (action_error) lv_obj_add_flag(action_error, LV_OBJ_FLAG_HIDDEN);
            break;
        case EXP_STATE_ERROR:
            color = 0xE53935;  // 红色
            if (action_running) lv_obj_add_flag(action_running, LV_OBJ_FLAG_HIDDEN);
            if (action_completed) lv_obj_add_flag(action_completed, LV_OBJ_FLAG_HIDDEN);
            if (action_error) lv_obj_clear_flag(action_error, LV_OBJ_FLAG_HIDDEN);
            break;
        default:
            color = 0x7A8A94;  // 中性
            if (action_running) lv_obj_add_flag(action_running, LV_OBJ_FLAG_HIDDEN);
            if (action_completed) lv_obj_add_flag(action_completed, LV_OBJ_FLAG_HIDDEN);
            if (action_error) lv_obj_add_flag(action_error, LV_OBJ_FLAG_HIDDEN);
            break;
    }
    if (status_badge) {
        lv_obj_set_style_bg_color(status_badge, lv_color_hex(color), 0);
    }
}

void ui_experiment_add_point(int16_t potential_mv, float current_ua)
{
    if (chart == NULL || series == NULL) {
        return;
    }

    if (chart_point_count >= CHART_POINTS_MAX) {
        return;  // 图表已满
    }

    ui_context_t *ctx = ui_get_context();

    // 添加数据点 (使用真实单位：mV 与 uA)
    int32_t y_value = (int32_t)lrintf(current_ua * (float)Y_SCALE);
    chart_x_data[chart_point_count] = potential_mv;
    chart_y_data[chart_point_count] = (lv_coord_t)y_value;
    chart_point_count++;

    lv_chart_set_ext_x_array(chart, series, chart_x_data);
    lv_chart_set_ext_y_array(chart, series, chart_y_data);
    lv_chart_refresh(chart);

    // 动态调整Y轴范围 (基于真实电流值)
    if (ctx != NULL && ctx->exp_data.count > 0) {
        float y_min = ctx->exp_data.min_current;
        float y_max = ctx->exp_data.max_current;
        if (y_min > y_max) {
            float tmp = y_min;
            y_min = y_max;
            y_max = tmp;
        }
        float span = y_max - y_min;
        if (span < 0.2f) span = 0.2f;
        float pad = span * 0.1f;
        if (pad < 0.2f) pad = 0.2f;
        y_min -= pad;
        y_max += pad;

        int32_t y_min_scaled = (int32_t)lrintf(y_min * (float)Y_SCALE);
        int32_t y_max_scaled = (int32_t)lrintf(y_max * (float)Y_SCALE);
        if (y_min_scaled == y_max_scaled) {
            y_min_scaled -= 1;
            y_max_scaled += 1;
        }

        lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, (lv_coord_t)y_min_scaled, (lv_coord_t)y_max_scaled);
        y_axis_min = (int16_t)y_min_scaled;
        y_axis_max = (int16_t)y_max_scaled;
        chart_update_axis_overlay();
        chart_update_y_labels();
    }
}

void ui_experiment_clear_chart(void)
{
    chart_point_count = 0;

    if (chart != NULL && series != NULL) {
        for (int i = 0; i < CHART_POINTS_MAX; i++) {
            chart_y_data[i] = LV_CHART_POINT_NONE;
            chart_x_data[i] = x_axis_min;
        }
        lv_chart_set_ext_x_array(chart, series, chart_x_data);
        lv_chart_set_ext_y_array(chart, series, chart_y_data);
        lv_chart_refresh(chart);
    }
}

static void chart_zoom_apply(lv_obj_t *target, int32_t zoom)
{
    if (target == NULL) {
        return;
    }

    if (zoom < 64) zoom = 64;
    if (zoom > 1024) zoom = 1024;

    chart_zoom_x = zoom;
    chart_zoom_y = zoom;
    lv_chart_set_zoom_x(target, chart_zoom_x);
    lv_chart_set_zoom_y(target, chart_zoom_y);

    chart_center_on_data(target, true, true);
    chart_update_x_labels();
    chart_update_y_labels();
}

static void zoom_in_event_cb(lv_event_t *e)
{
    lv_obj_t *target = (lv_obj_t *)lv_event_get_user_data(e);
    chart_zoom_apply(target, chart_zoom_x + 64);
}

static void zoom_out_event_cb(lv_event_t *e)
{
    lv_obj_t *target = (lv_obj_t *)lv_event_get_user_data(e);
    chart_zoom_apply(target, chart_zoom_x - 64);
}

static void zoom_reset_event_cb(lv_event_t *e)
{
    lv_obj_t *target = (lv_obj_t *)lv_event_get_user_data(e);
    chart_zoom_apply(target, 256);
}

static void chart_scroll_event_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    chart_update_x_labels();
    chart_update_y_labels();
}

static void chart_update_axis_overlay(void)
{
    if (x_axis_line != NULL) {
        lv_obj_add_flag(x_axis_line, LV_OBJ_FLAG_HIDDEN);
    }
    chart_update_axis_units();
}

static void chart_update_x_labels(void)
{
    if (chart == NULL) {
        return;
    }

    lv_obj_update_layout(chart);

    lv_area_t area;
    lv_obj_get_content_coords(chart, &area);
    int32_t view_min = x_axis_min;
    int32_t view_max = x_axis_max;
    chart_get_view_x_range(&view_min, &view_max);
    int32_t range = (int32_t)view_max - (int32_t)view_min;
    if (range == 0) {
        range = 1;
    }

    int32_t step = calc_x_tick_step(range);
    int32_t count = (step > 0) ? (range / step + 1) : 3;
    if (count < 3) count = 3;
    if (count > MAX_X_LABELS) count = MAX_X_LABELS;

    for (int i = 0; i < MAX_X_LABELS; i++) {
        if (x_labels[i] == NULL) {
            continue;
        }
        if (i >= count) {
            lv_obj_add_flag(x_labels[i], LV_OBJ_FLAG_HIDDEN);
            if (x_ticks[i]) lv_obj_add_flag(x_ticks[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_clear_flag(x_labels[i], LV_OBJ_FLAG_HIDDEN);
        if (x_ticks[i]) lv_obj_clear_flag(x_ticks[i], LV_OBJ_FLAG_HIDDEN);

        int32_t value;
        if (step >= range) {
            value = (count > 1) ? (int32_t)view_min + (range * i) / (count - 1) : view_min;
        } else {
            value = (count > 1) ? (int32_t)view_min + (int32_t)i * step : view_min;
            if (i == count - 1) value = view_max;
        }

        char buf[16];
        snprintf(buf, sizeof(buf), "%ld", value);
        lv_label_set_text(x_labels[i], buf);

        int32_t pos = value - view_min;
        lv_coord_t x = area.x1 + (lv_coord_t)((pos * (area.x2 - area.x1)) / range);
        lv_obj_set_pos(x_labels[i], x - 30, area.y2 + 6);

        if (x_ticks[i]) {
            static lv_point_t tick_points[2];
            tick_points[0].x = x;
            tick_points[0].y = area.y2 - 4;
            tick_points[1].x = x;
            tick_points[1].y = area.y2 + 4;
            lv_line_set_points(x_ticks[i], tick_points, 2);
        }
    }

    chart_update_axis_units();
}

static void chart_update_y_labels(void)
{
    if (chart == NULL) {
        return;
    }

    lv_obj_update_layout(chart);

    lv_area_t area;
    lv_obj_get_content_coords(chart, &area);
    int32_t view_min = y_axis_min;
    int32_t view_max = y_axis_max;
    chart_get_view_y_range(&view_min, &view_max);
    int32_t range = (int32_t)view_max - (int32_t)view_min;
    if (range == 0) {
        range = 1;
    }

    int32_t count = MAX_Y_LABELS;
    if (count < 2) count = 2;

    for (int i = 0; i < MAX_Y_LABELS; i++) {
        if (y_labels[i] == NULL) {
            continue;
        }
        if (i >= count) {
            lv_obj_add_flag(y_labels[i], LV_OBJ_FLAG_HIDDEN);
            if (y_ticks[i]) lv_obj_add_flag(y_ticks[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_clear_flag(y_labels[i], LV_OBJ_FLAG_HIDDEN);
        if (y_ticks[i]) lv_obj_clear_flag(y_ticks[i], LV_OBJ_FLAG_HIDDEN);

        int32_t value = (int32_t)view_max - (range * i) / (count - 1);
        char buf[24];
        format_y_label(buf, sizeof(buf), value);
        lv_label_set_text(y_labels[i], buf);

        lv_coord_t y = area.y1 + (lv_coord_t)((area.y2 - area.y1) * i / (count - 1));
        lv_coord_t label_w = lv_obj_get_width(y_labels[i]);
        lv_coord_t x = area.x1 - label_w - 6;
        if (x < 4) x = 4;
        lv_obj_set_pos(y_labels[i], x, y - 8);

        if (y_ticks[i]) {
            static lv_point_t tick_points[2];
            tick_points[0].x = area.x1 - 4;
            tick_points[0].y = y;
            tick_points[1].x = area.x1;
            tick_points[1].y = y;
            lv_line_set_points(y_ticks[i], tick_points, 2);
        }
    }

    chart_update_axis_units();
}

static void chart_update_axis_units(void)
{
    if (chart == NULL) {
        return;
    }

    lv_area_t area;
    lv_obj_get_content_coords(chart, &area);

    if (x_unit_label != NULL) {
        lv_coord_t w = lv_obj_get_width(x_unit_label);
        lv_coord_t x = area.x2 - w;
        lv_coord_t y = area.y2 + 18;
        lv_obj_set_pos(x_unit_label, x, y);
    }

    if (y_unit_label != NULL) {
        lv_coord_t w = lv_obj_get_width(y_unit_label);
        lv_coord_t x = area.x1 - w - 6;
        if (x < 4) x = 4;
        lv_coord_t y = area.y1 - 18;
        if (y < 4) y = 4;
        lv_obj_set_pos(y_unit_label, x, y);
    }
}

static void format_y_label(char *buf, size_t size, int32_t value)
{
    if (buf == NULL || size == 0) {
        return;
    }

    if (Y_SCALE <= 1) {
        snprintf(buf, size, "%ld", (long)value);
        return;
    }

    int32_t abs_val = (value < 0) ? -value : value;
    int32_t whole = abs_val / Y_SCALE;
    int32_t frac = abs_val % Y_SCALE;

    if (value < 0) {
        snprintf(buf, size, "-%ld.%ld", (long)whole, (long)frac);
    } else {
        snprintf(buf, size, "%ld.%ld", (long)whole, (long)frac);
    }
}

static const char* chart_time_unit_label(uint8_t unit)
{
    switch (unit) {
        case TIME_UNIT_MS: return "ms";
        case TIME_UNIT_S: return "s";
        case TIME_UNIT_MIN: return "min";
        default: return "s";
    }
}

static int32_t calc_x_tick_step(int32_t range)
{
    if (range <= 0) {
        return 1;
    }

    int32_t target = range / (MAX_X_LABELS - 1);
    if (target < 1) target = 1;

    int32_t pow10 = 1;
    while (pow10 * 10 <= target) {
        pow10 *= 10;
    }

    int32_t step = pow10;
    if (target > pow10 * 5) step = pow10 * 10;
    else if (target > pow10 * 2) step = pow10 * 5;
    else if (target > pow10) step = pow10 * 2;

    while ((range / step + 1) > MAX_X_LABELS) {
        step *= 2;
    }

    return step;
}

static void chart_get_view_x_range(int32_t *out_min, int32_t *out_max)
{
    if (out_min == NULL || out_max == NULL) {
        return;
    }
    int32_t total = x_axis_max - x_axis_min;
    if (total <= 0) {
        *out_min = x_axis_min;
        *out_max = x_axis_max;
        return;
    }

    uint16_t zoom_x = lv_chart_get_zoom_x(chart);
    if (zoom_x < 256) zoom_x = 256;
    int32_t visible = (int32_t)((int64_t)total * 256 / zoom_x);
    if (visible < 1) visible = 1;
    if (visible > total) visible = total;

    lv_coord_t content_w = lv_obj_get_content_width(chart);
    lv_coord_t scaled_w = (lv_coord_t)(((int32_t)content_w * zoom_x) >> 8);
    lv_coord_t scroll_max = (scaled_w > content_w) ? (scaled_w - content_w) : 0;
    lv_coord_t scroll_x = lv_obj_get_scroll_x(chart);
    float ratio = (scroll_max > 0) ? ((float)scroll_x / (float)scroll_max) : 0.5f;
    if (ratio < 0.0f) ratio = 0.0f;
    if (ratio > 1.0f) ratio = 1.0f;

    int32_t view_min = x_axis_min + (int32_t)((total - visible) * ratio + 0.5f);
    int32_t view_max = view_min + visible;
    if (view_max > x_axis_max) {
        view_max = x_axis_max;
        view_min = view_max - visible;
    }
    if (view_min < x_axis_min) {
        view_min = x_axis_min;
        view_max = view_min + visible;
    }

    *out_min = view_min;
    *out_max = view_max;
}

static void chart_get_view_y_range(int32_t *out_min, int32_t *out_max)
{
    if (out_min == NULL || out_max == NULL) {
        return;
    }
    int32_t total = y_axis_max - y_axis_min;
    if (total <= 0) {
        *out_min = y_axis_min;
        *out_max = y_axis_max;
        return;
    }

    uint16_t zoom_y = lv_chart_get_zoom_y(chart);
    if (zoom_y < 256) zoom_y = 256;
    int32_t visible = (int32_t)((int64_t)total * 256 / zoom_y);
    if (visible < 1) visible = 1;
    if (visible > total) visible = total;

    lv_coord_t content_h = lv_obj_get_content_height(chart);
    lv_coord_t scaled_h = (lv_coord_t)(((int32_t)content_h * zoom_y) >> 8);
    lv_coord_t scroll_max = (scaled_h > content_h) ? (scaled_h - content_h) : 0;
    lv_coord_t scroll_y = lv_obj_get_scroll_y(chart);
    float ratio = (scroll_max > 0) ? ((float)scroll_y / (float)scroll_max) : 0.5f;
    if (ratio < 0.0f) ratio = 0.0f;
    if (ratio > 1.0f) ratio = 1.0f;

    int32_t view_max = y_axis_max - (int32_t)((total - visible) * ratio + 0.5f);
    int32_t view_min = view_max - visible;
    if (view_min < y_axis_min) {
        view_min = y_axis_min;
        view_max = view_min + visible;
    }
    if (view_max > y_axis_max) {
        view_max = y_axis_max;
        view_min = view_max - visible;
    }

    *out_min = view_min;
    *out_max = view_max;
}

static void chart_center_on_data(lv_obj_t *target, bool center_x, bool center_y)
{
    if (target == NULL) {
        return;
    }

    ui_context_t *ctx = ui_get_context();
    const experiment_data_t *data = ctx ? &ctx->exp_data : NULL;
    int32_t data_x_min = x_axis_min;
    int32_t data_x_max = x_axis_max;

    if (data && data->count > 0) {
        data_x_min = data->points[0].potential_mv;
        data_x_max = data->points[0].potential_mv;
        for (uint16_t i = 1; i < data->count; i++) {
            int16_t v = data->points[i].potential_mv;
            if (v < data_x_min) data_x_min = v;
            if (v > data_x_max) data_x_max = v;
        }
    }

    int32_t data_mid_x = (data_x_min + data_x_max) / 2;
    int32_t data_mid_y = (y_axis_min + y_axis_max) / 2;

    if (center_x || center_y) {
        chart_center_on_value(target, center_x ? data_mid_x : (x_axis_min + x_axis_max) / 2,
                              center_y ? data_mid_y : (y_axis_min + y_axis_max) / 2);
    }
}

static void chart_center_on_value(lv_obj_t *target, int32_t x_value, int32_t y_value)
{
    if (target == NULL) {
        return;
    }

    lv_obj_update_layout(target);

    lv_coord_t content_w = lv_obj_get_content_width(target);
    lv_coord_t content_h = lv_obj_get_content_height(target);

    if (content_w > 0) {
        int32_t total_x = x_axis_max - x_axis_min;
        if (total_x > 0) {
            uint16_t zoom_x = lv_chart_get_zoom_x(target);
            if (zoom_x < 256) zoom_x = 256;
            lv_coord_t scaled_w = (lv_coord_t)(((int32_t)content_w * zoom_x) >> 8);
            lv_coord_t scroll_max_x = (scaled_w > content_w) ? (scaled_w - content_w) : 0;

            float ratio = (float)(x_value - x_axis_min) / (float)total_x;
            if (ratio < 0.0f) ratio = 0.0f;
            if (ratio > 1.0f) ratio = 1.0f;

            lv_coord_t desired = (lv_coord_t)(ratio * scaled_w);
            lv_coord_t scroll_x = desired - content_w / 2;
            if (scroll_x < 0) scroll_x = 0;
            if (scroll_x > scroll_max_x) scroll_x = scroll_max_x;
            lv_obj_scroll_to_x(target, scroll_x, LV_ANIM_OFF);
        }
    }

    if (content_h > 0) {
        int32_t total_y = y_axis_max - y_axis_min;
        if (total_y > 0) {
            uint16_t zoom_y = lv_chart_get_zoom_y(target);
            if (zoom_y < 256) zoom_y = 256;
            lv_coord_t scaled_h = (lv_coord_t)(((int32_t)content_h * zoom_y) >> 8);
            lv_coord_t scroll_max_y = (scaled_h > content_h) ? (scaled_h - content_h) : 0;

            float ratio = (float)(y_value - y_axis_min) / (float)total_y;
            if (ratio < 0.0f) ratio = 0.0f;
            if (ratio > 1.0f) ratio = 1.0f;

            lv_coord_t desired = (lv_coord_t)((1.0f - ratio) * scaled_h);
            lv_coord_t scroll_y = desired - content_h / 2;
            if (scroll_y < 0) scroll_y = 0;
            if (scroll_y > scroll_max_y) scroll_y = scroll_max_y;
            lv_obj_scroll_to_y(target, scroll_y, LV_ANIM_OFF);
        }
    }
}

static lv_obj_t* create_toolbar_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb, void *user_data)
{
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_flex_grow(btn, 1);
    lv_obj_set_height(btn, LV_PCT(100));
    lv_obj_set_style_radius(btn, 6, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0xF5F8FA), 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(0xD1E3F0), 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_text_color(btn, lv_color_hex(0x2B3A42), 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0xE3F2FD), LV_STATE_CHECKED);
    lv_obj_set_style_border_color(btn, lv_color_hex(0x1E88E5), LV_STATE_CHECKED);
    if (cb != NULL) {
        lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, user_data);
    }

    lv_obj_t *label = lv_label_create(btn);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, ui_font_16(), 0);
    lv_obj_center(label);

    return btn;
}


/* ========================================================================
 * 私有函数实现
 * ======================================================================== */

static void pan_toggle_event_cb(lv_event_t *e)
{
    lv_obj_t *target = (lv_obj_t *)lv_event_get_user_data(e);
    if (target == NULL) {
        return;
    }

    chart_pan_enabled = !chart_pan_enabled;
    if (chart_pan_enabled) {
        lv_obj_add_flag(target, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(target, LV_DIR_ALL);
        lv_obj_set_scrollbar_mode(target, LV_SCROLLBAR_MODE_AUTO);
        lv_obj_add_state(lv_event_get_target(e), LV_STATE_CHECKED);
    } else {
        lv_obj_clear_flag(target, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scrollbar_mode(target, LV_SCROLLBAR_MODE_OFF);
        lv_obj_clear_state(lv_event_get_target(e), LV_STATE_CHECKED);
    }
}

static void btn_mark_event_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    ESP_LOGI(TAG, "Mark pressed at point %u", chart_point_count);
}

static void btn_export_event_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    ui_result_export_data();
}

static void btn_analysis_event_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    // 占位：暂时跳转到结果界面
    ui_switch_screen(UI_SCREEN_RESULT_DISPLAY);
}

static void btn_retry_event_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    ui_switch_screen(UI_SCREEN_DPV_PARAMS);
}

static void btn_error_back_event_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    ui_switch_screen(UI_SCREEN_MAIN_MENU);
}

static void btn_stop_event_cb(lv_event_t *e)
{
    ESP_LOGI(TAG, "========================================");
    ESP_LOGI(TAG, "=== Stopping Experiment ===");
    ESP_LOGI(TAG, "========================================");

    // 1. 停止数据采集任务
    ESP_LOGI(TAG, "Stopping data collection task...");
    ui_params_stop_data_collect();

    // 2. 发送停止命令
    ESP_LOGI(TAG, "Sending STOP command...");
    rs485_stop_experiment(1);

    // 3. 关闭继电器 - 断开电化学电路
    ESP_LOGI(TAG, "Turning OFF relay (disconnect circuit)...");
    rs485_relay_control(1, false);

    ESP_LOGI(TAG, "Experiment stopped, relay OFF");

    // 更新状态
    ui_update_experiment_state(EXP_STATE_IDLE);

    // 返回参数界面
    ui_switch_screen(UI_SCREEN_DPV_PARAMS);
}

static void btn_finish_event_cb(lv_event_t *e)
{
    // 切换到结果显示界面
    ui_switch_screen(UI_SCREEN_RESULT_DISPLAY);
}
