/**
 * @file ui_result.c
 * @brief 结果显示界面实现
 */

#include "ui_result.h"
#include "ui_common.h"
#include "rs485_comm.h"
#include "ui_fonts.h"
#include <stdio.h>
#include <math.h>

/* ========================================================================
 * 私有变量
 * ======================================================================== */

static lv_obj_t *screen = NULL;

// 标题
static lv_obj_t *title_label = NULL;

// 统计信息显示
static lv_obj_t *info_panel = NULL;
static lv_obj_t *info_text = NULL;

// 图表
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

// 图表交互状态
static int32_t chart_zoom_x = 256;  // 256 = 1x
static int32_t chart_zoom_y = 256;
static int16_t x_axis_min = 0;
static int16_t x_axis_max = MAX_DATA_POINTS - 1;
static int16_t y_axis_min = -100;
static int16_t y_axis_max = 100;

#define Y_SCALE 10  // 0.1uA resolution for axis labels
static lv_coord_t chart_x_data[MAX_DATA_POINTS];
static lv_coord_t chart_y_data[MAX_DATA_POINTS];

// 按钮
static lv_obj_t *btn_export = NULL;
static lv_obj_t *btn_new = NULL;
static lv_obj_t *btn_back = NULL;

/* ========================================================================
 * 私有函数声明
 * ======================================================================== */

static void btn_export_event_cb(lv_event_t *e);
static void btn_new_event_cb(lv_event_t *e);
static void btn_back_event_cb(lv_event_t *e);
static void update_info_panel(const experiment_data_t *data);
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
static void chart_center_on_data(lv_obj_t *target, const experiment_data_t *data);
static void chart_center_on_value(lv_obj_t *target, int32_t x_value, int32_t y_value);
static void format_y_label(char *buf, size_t size, int32_t value);
static const char* result_time_unit_label(uint8_t unit);

/* ========================================================================
 * 公共接口实现
 * ======================================================================== */

lv_obj_t* ui_result_create(void)
{
    // 创建屏幕
    screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0xEAF3F9), 0);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);  // 禁用屏幕滚动，保持按钮固定

    // 标题 - 800x600优化
    title_label = lv_label_create(screen);
    lv_label_set_text(title_label, ui_tr("Experiment Results", "实验结果"));
    lv_obj_set_style_text_font(title_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(title_label, lv_color_hex(0x1E88E5), 0);
    lv_obj_align(title_label, LV_ALIGN_TOP_MID, 0, 12);

    // 信息面板 - 充分利用宽度
    info_panel = lv_obj_create(screen);
    lv_obj_set_size(info_panel, 760, 70);
    lv_obj_align(info_panel, LV_ALIGN_TOP_MID, 0, 50);
    lv_obj_set_style_bg_color(info_panel, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_color(info_panel, lv_color_hex(0xD1E3F0), 0);
    lv_obj_set_style_border_width(info_panel, 1, 0);
    lv_obj_set_style_pad_all(info_panel, 12, 0);
    lv_obj_set_style_radius(info_panel, 8, 0);

    info_text = lv_label_create(info_panel);
    lv_label_set_text(info_text, ui_tr("Points: 0  |  Peak I: 0.00 uA @ 0 mV  |  Range: 0.00 ~ 0.00 uA",
                                      "点数: 0  |  峰值电流: 0.00 uA @ 0 mV  |  范围: 0.00 ~ 0.00 uA"));
    lv_obj_set_style_text_color(info_text, lv_color_hex(0x2B3A42), 0);
    lv_obj_set_style_text_font(info_text, ui_font_16(), 0);
    lv_label_set_long_mode(info_text, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(info_text, 735);

    // 创建图表 - 预留底部空间显示X轴刻度
    chart = lv_chart_create(screen);
    lv_obj_set_size(chart, 760, 340);
    lv_obj_align(chart, LV_ALIGN_TOP_MID, 0, 120);
    lv_chart_set_type(chart, LV_CHART_TYPE_SCATTER);
    lv_chart_set_point_count(chart, MAX_DATA_POINTS);
    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_X, 0, MAX_DATA_POINTS - 1);
    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, -100, 100);
    lv_chart_set_div_line_count(chart, 5, 8);
    lv_chart_set_axis_tick(chart, LV_CHART_AXIS_PRIMARY_X, 6, 3, 6, 2, false, 48);
    lv_chart_set_axis_tick(chart, LV_CHART_AXIS_PRIMARY_Y, 6, 3, 6, 2, false, 48);
    lv_chart_set_zoom_x(chart, chart_zoom_x);
    lv_chart_set_zoom_y(chart, chart_zoom_y);
    lv_obj_add_flag(chart, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(chart, LV_DIR_ALL);
    lv_obj_set_scrollbar_mode(chart, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_event_cb(chart, chart_scroll_event_cb, LV_EVENT_SCROLL, NULL);
    lv_obj_add_event_cb(chart, chart_scroll_event_cb, LV_EVENT_SCROLL_END, NULL);

    // 设置图表样式
    lv_obj_set_style_bg_color(chart, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_color(chart, lv_color_hex(0xD1E3F0), 0);
    lv_obj_set_style_border_width(chart, 1, 0);
    lv_obj_set_style_line_width(chart, 2, LV_PART_ITEMS);
    lv_obj_set_style_size(chart, 3, LV_PART_INDICATOR);  // 显示数据点
    lv_obj_set_style_text_color(chart, lv_color_hex(0x5C6B74), LV_PART_TICKS);
    lv_obj_set_style_text_font(chart, ui_font_16(), LV_PART_TICKS);
    lv_obj_set_style_line_opa(chart, LV_OPA_TRANSP, LV_PART_TICKS);
    lv_obj_set_style_text_opa(chart, LV_OPA_TRANSP, LV_PART_TICKS);
    lv_obj_set_style_pad_left(chart, 50, 0);
    lv_obj_set_style_pad_bottom(chart, 34, 0);
    lv_obj_set_style_pad_top(chart, 6, 0);
    lv_obj_set_style_pad_right(chart, 6, 0);

    // 创建数据系列
    series = lv_chart_add_series(chart, lv_color_hex(0x1E88E5), LV_CHART_AXIS_PRIMARY_Y);
    lv_chart_set_ext_x_array(chart, series, chart_x_data);
    lv_chart_set_ext_y_array(chart, series, chart_y_data);

    // 自定义X轴线与标签
    x_axis_line = lv_line_create(screen);
    lv_obj_set_style_line_width(x_axis_line, 2, 0);
    lv_obj_set_style_line_color(x_axis_line, lv_color_hex(0x90A4AE), 0);
    lv_obj_add_flag(x_axis_line, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(x_axis_line, LV_OBJ_FLAG_IGNORE_LAYOUT);

    for (int i = 0; i < MAX_X_LABELS; i++) {
        x_ticks[i] = lv_line_create(screen);
        lv_obj_set_style_line_width(x_ticks[i], 1, 0);
        lv_obj_set_style_line_color(x_ticks[i], lv_color_hex(0x90A4AE), 0);
        lv_obj_add_flag(x_ticks[i], LV_OBJ_FLAG_IGNORE_LAYOUT);

        x_labels[i] = lv_label_create(screen);
        lv_obj_set_style_text_font(x_labels[i], ui_font_16(), 0);
        lv_obj_set_style_text_color(x_labels[i], lv_color_hex(0x5C6B74), 0);
        lv_obj_set_width(x_labels[i], 60);
        lv_obj_set_style_text_align(x_labels[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_add_flag(x_labels[i], LV_OBJ_FLAG_IGNORE_LAYOUT);
    }

    for (int i = 0; i < MAX_Y_LABELS; i++) {
        y_ticks[i] = lv_line_create(screen);
        lv_obj_set_style_line_width(y_ticks[i], 1, 0);
        lv_obj_set_style_line_color(y_ticks[i], lv_color_hex(0x90A4AE), 0);
        lv_obj_add_flag(y_ticks[i], LV_OBJ_FLAG_IGNORE_LAYOUT);

        y_labels[i] = lv_label_create(screen);
        lv_obj_set_style_text_font(y_labels[i], ui_font_16(), 0);
        lv_obj_set_style_text_color(y_labels[i], lv_color_hex(0x5C6B74), 0);
        lv_obj_set_width(y_labels[i], 64);
        lv_obj_set_style_text_align(y_labels[i], LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_add_flag(y_labels[i], LV_OBJ_FLAG_IGNORE_LAYOUT);
    }

    x_unit_label = lv_label_create(screen);
    lv_label_set_text(x_unit_label, "mV");
    lv_obj_set_style_text_font(x_unit_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(x_unit_label, lv_color_hex(0x4CAF50), 0);
    lv_obj_add_flag(x_unit_label, LV_OBJ_FLAG_IGNORE_LAYOUT);

    y_unit_label = lv_label_create(screen);
    lv_label_set_text(y_unit_label, "uA");
    lv_obj_set_style_text_font(y_unit_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(y_unit_label, lv_color_hex(0x5C6B74), 0);
    lv_obj_add_flag(y_unit_label, LV_OBJ_FLAG_IGNORE_LAYOUT);

    // 缩放控制条
    lv_obj_t *zoom_bar = lv_obj_create(screen);
    lv_obj_set_size(zoom_bar, 210, 36);
    lv_obj_set_style_bg_color(zoom_bar, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_color(zoom_bar, lv_color_hex(0xD1E3F0), 0);
    lv_obj_set_style_border_width(zoom_bar, 1, 0);
    lv_obj_set_style_radius(zoom_bar, 6, 0);
    lv_obj_set_style_pad_all(zoom_bar, 4, 0);
    lv_obj_set_flex_flow(zoom_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(zoom_bar, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_align_to(zoom_bar, chart, LV_ALIGN_OUT_TOP_RIGHT, 0, -6);

    lv_obj_t *btn_zoom_in = lv_btn_create(zoom_bar);
    lv_obj_set_size(btn_zoom_in, 60, 28);
    lv_obj_add_event_cb(btn_zoom_in, zoom_in_event_cb, LV_EVENT_CLICKED, chart);
    lv_obj_t *lbl_in = lv_label_create(btn_zoom_in);
    lv_label_set_text(lbl_in, "+");
    lv_obj_center(lbl_in);

    lv_obj_t *btn_zoom_out = lv_btn_create(zoom_bar);
    lv_obj_set_size(btn_zoom_out, 60, 28);
    lv_obj_add_event_cb(btn_zoom_out, zoom_out_event_cb, LV_EVENT_CLICKED, chart);
    lv_obj_t *lbl_out = lv_label_create(btn_zoom_out);
    lv_label_set_text(lbl_out, "-");
    lv_obj_center(lbl_out);

    lv_obj_t *btn_zoom_reset = lv_btn_create(zoom_bar);
    lv_obj_set_size(btn_zoom_reset, 60, 28);
    lv_obj_add_event_cb(btn_zoom_reset, zoom_reset_event_cb, LV_EVENT_CLICKED, chart);
    lv_obj_t *lbl_reset = lv_label_create(btn_zoom_reset);
    lv_label_set_text(lbl_reset, "1:1");
    lv_obj_center(lbl_reset);

    // 按钮容器 - 800x600优化
    lv_obj_t *btn_container = lv_obj_create(screen);
    lv_obj_set_size(btn_container, 760, 60);
    lv_obj_align(btn_container, LV_ALIGN_BOTTOM_MID, 0, -8);
    lv_obj_set_style_bg_opa(btn_container, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(btn_container, 0, 0);
    lv_obj_set_flex_flow(btn_container, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn_container, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    // 导出按钮 - 大按钮加渐变
    btn_export = lv_btn_create(btn_container);
    lv_obj_set_size(btn_export, 230, 52);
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

    // 新实验按钮 - 大按钮加渐变
    btn_new = lv_btn_create(btn_container);
    lv_obj_set_size(btn_new, 230, 52);
    lv_obj_set_style_bg_color(btn_new, lv_color_hex(0x1E88E5), 0);
    lv_obj_set_style_bg_grad_color(btn_new, lv_color_hex(0x1E88E5), 0);
    lv_obj_set_style_bg_grad_dir(btn_new, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_radius(btn_new, 8, 0);
    lv_obj_add_event_cb(btn_new, btn_new_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *new_label = lv_label_create(btn_new);
    lv_label_set_text(new_label, ui_tr("New Exp", "新实验"));
    lv_obj_set_style_text_font(new_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(new_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(new_label);

    // 返回按钮 - 大按钮加渐变
    btn_back = lv_btn_create(btn_container);
    lv_obj_set_size(btn_back, 230, 52);
    lv_obj_set_style_bg_color(btn_back, lv_color_hex(0xB0BEC5), 0);
    lv_obj_set_style_bg_grad_color(btn_back, lv_color_hex(0xB0BEC5), 0);
    lv_obj_set_style_bg_grad_dir(btn_back, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_radius(btn_back, 8, 0);
    lv_obj_add_event_cb(btn_back, btn_back_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *back_label = lv_label_create(btn_back);
    lv_label_set_text(back_label, ui_tr("Main Menu", "主菜单"));
    lv_obj_set_style_text_font(back_label, ui_font_16(), 0);
    lv_obj_set_style_text_color(back_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(back_label);

    return screen;
}

void ui_result_show(const experiment_data_t *data)
{
    if (data == NULL || chart == NULL || series == NULL) {
        return;
    }

    ui_context_t *ctx = ui_get_context();

    // 更新信息面板
    update_info_panel(data);

    // 绘制完整曲线
    if (data->count > 0) {
        uint16_t count = data->count;
        if (count > MAX_DATA_POINTS) {
            count = MAX_DATA_POINTS;
        }

        lv_chart_set_point_count(chart, count);

        // 设置X轴范围为真实范围
        int16_t x_min = data->points[0].potential_mv;
        int16_t x_max = data->points[0].potential_mv;
        for (uint16_t i = 1; i < count; i++) {
            int16_t v = data->points[i].potential_mv;
            if (v < x_min) x_min = v;
            if (v > x_max) x_max = v;
        }
        if (x_min == x_max) {
            x_min -= 1;
            x_max += 1;
        }
        lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_X, x_min, x_max);
        x_axis_min = x_min;
        x_axis_max = x_max;
        if (x_unit_label != NULL) {
            if (ctx && ctx->exp_type == EXPERIMENT_TYPE_IT) {
                uint8_t unit = ctx->it_params.time_unit;
                lv_label_set_text(x_unit_label, result_time_unit_label(unit));
            } else {
                lv_label_set_text(x_unit_label, "mV");
            }
        }

        // 设置Y轴范围 (真实uA)
        float y_min = data->min_current;
        float y_max = data->max_current;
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

        // 填充数据 (真实X/Y)
        for (uint16_t i = 0; i < count; i++) {
            chart_x_data[i] = data->points[i].potential_mv;
            chart_y_data[i] = (lv_coord_t)lrintf(data->points[i].current_ua * (float)Y_SCALE);
        }

        lv_chart_set_ext_x_array(chart, series, chart_x_data);
        lv_chart_set_ext_y_array(chart, series, chart_y_data);
        lv_chart_refresh(chart);

        chart_center_on_data(chart, data);
        chart_update_axis_overlay();
        chart_update_x_labels();
        chart_update_y_labels();
    }
}

void ui_result_destroy(void)
{
    if (screen != NULL) {
        lv_obj_del(screen);
        screen = NULL;
        title_label = NULL;
        info_panel = NULL;
        info_text = NULL;
        chart = NULL;
        series = NULL;
        x_axis_line = NULL;
        x_unit_label = NULL;
        y_unit_label = NULL;
        btn_export = NULL;
        btn_new = NULL;
        btn_back = NULL;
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

void ui_result_export_data(void)
{
    ui_context_t *ctx = ui_get_context();
    const experiment_data_t *data = &ctx->exp_data;

    if (data->count == 0) {
        printf("No data to export\n");
        return;
    }

    // 通过串口输出数据 (CSV格式)
    printf("\n========== Experiment Data ==========\n");
    printf("Experiment: %s\n", ui_get_experiment_name(ctx->exp_type));
    uint16_t planned_points = 0;
    if (ctx->exp_type == EXPERIMENT_TYPE_IT) {
        planned_points = ctx->it_params.total_points;
    } else if (ctx->exp_type == EXPERIMENT_TYPE_LSV) {
        planned_points = ctx->lsv_params.total_points;
    } else {
        planned_points = ctx->dpv_params.total_points;
    }
    printf("Planned Points: %u\n", planned_points);
    printf("Total Points: %u\n", data->count);

    printf("\n--- Experiment Conditions ---\n");
    if (ctx->exp_type == EXPERIMENT_TYPE_DPV) {
        const dpv_params_t *p = &ctx->dpv_params;
        printf("Enrich: %d mV, %u %s, Quiet: %u s\n",
               p->enrich_mv, p->enrich_time, result_time_unit_label(p->enrich_time_unit), p->quiet_time_s);
        printf("Scan: start=%d mV, end=%d mV, direction=%s\n",
               p->start_mv, p->end_mv, p->direction == DIR_POSITIVE ? "Positive" : "Negative");
        printf("Waveform: step=%u mV, amp=%u mV, width=%u %s, period=%u %s, sample=%u %s\n",
               p->step_mv,
               p->pulse_amp_mv,
               p->pulse_width, result_time_unit_label(p->pulse_width_unit),
               p->pulse_period, result_time_unit_label(p->pulse_period_unit),
               p->sample_width, result_time_unit_label(p->sample_width_unit));
        printf("Scale: sensitivity=%u, loops=%u, points=%u\n",
               p->sensitivity, p->loop_count, p->total_points);
    } else if (ctx->exp_type == EXPERIMENT_TYPE_LSV) {
        const lsv_params_t *p = &ctx->lsv_params;
        printf("Scan: start=%d mV, end=%d mV, rate=%u mV/s, interval=%u mV\n",
               p->start_mv, p->end_mv, p->scan_rate_mv_s, p->sample_interval_mv);
        printf("Quiet: %u s, sensitivity=%u, filter=%u, points=%u\n",
               p->quiet_time_s, p->sensitivity, p->filter_param, p->total_points);
    } else if (ctx->exp_type == EXPERIMENT_TYPE_IT) {
        const it_params_t *p = &ctx->it_params;
        const char *unit = result_time_unit_label(p->time_unit);
        printf("Mode: %s\n", p->mode == 0 ? "Potential" : "Current");
        if (p->mode == 0) {
            printf("Setpoint: %d mV\n", p->setpoint_mv);
        } else {
            printf("Setpoint: %d uA\n", p->setpoint_ua);
        }
        printf("Timing: sample=%u %s, run=%u %s, quiet=%u %s\n",
               p->sample_interval, unit, p->run_time, unit, p->quiet_time, unit);
        printf("Scale: sensitivity=%u, points=%u\n", p->sensitivity, p->total_points);
    } else {
        printf("Parameters: N/A\n");
    }

    if (ctx->exp_type == EXPERIMENT_TYPE_IT) {
        const char *unit = (ctx->it_params.time_unit == TIME_UNIT_MS) ? "ms" :
                           (ctx->it_params.time_unit == TIME_UNIT_MIN) ? "min" : "s";
        printf("Peak Current: %.4f uA @ %d %s\n",
               data->max_current, data->peak_potential, unit);
    } else {
        printf("Peak Current: %.4f uA @ %d mV\n",
               data->max_current, data->peak_potential);
    }
    printf("Min Current: %.4f uA\n", data->min_current);
    printf("\n--- Data (CSV Format) ---\n");
    if (ctx->exp_type == EXPERIMENT_TYPE_IT) {
        const char *unit = (ctx->it_params.time_unit == TIME_UNIT_MS) ? "ms" :
                           (ctx->it_params.time_unit == TIME_UNIT_MIN) ? "min" : "s";
        printf("Time(%s),Current(uA),RawADC,Signal(mV)\n", unit);
    } else {
        printf("Potential(mV),Current(uA),RawADC,Signal(mV)\n");
    }

    for (uint16_t i = 0; i < data->count; i++) {
        const data_point_t *pt = &data->points[i];
        if (pt->raw_valid) {
            printf("%d,%.4f,0x%04X,%.3f\n",
                   pt->potential_mv,
                   pt->current_ua,
                   pt->raw_adc,
                   pt->signal_mV);
        } else {
            printf("%d,%.4f,NA,NA\n",
                   pt->potential_mv,
                   pt->current_ua);
        }
    }

    printf("=========================================\n\n");

    // TODO: 也可以保存到SD卡或Flash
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

    ui_context_t *ctx = ui_get_context();
    chart_center_on_data(target, ctx ? &ctx->exp_data : NULL);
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

static void chart_center_on_data(lv_obj_t *target, const experiment_data_t *data)
{
    if (target == NULL) {
        return;
    }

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
    chart_center_on_value(target, data_mid_x, data_mid_y);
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

static const char* result_time_unit_label(uint8_t unit)
{
    switch (unit) {
        case TIME_UNIT_MS: return "ms";
        case TIME_UNIT_S: return "s";
        case TIME_UNIT_MIN: return "min";
        default: return "s";
    }
}

/* ========================================================================
 * 私有函数实现
 * ======================================================================== */

static void update_info_panel(const experiment_data_t *data)
{
    if (info_text == NULL || data == NULL) {
        return;
    }

    char buf[128];
    ui_context_t *ctx = ui_get_context();
    if (ctx && ctx->exp_type == EXPERIMENT_TYPE_IT) {
        const char *unit = result_time_unit_label(ctx->it_params.time_unit);
        snprintf(buf, sizeof(buf),
                 ui_tr("Points: %u  |  Peak I: %.2f uA @ %d %s  |  Range: %.2f ~ %.2f uA",
                       "点数: %u  |  峰值电流: %.2f uA @ %d %s  |  范围: %.2f ~ %.2f uA"),
                 data->count,
                 data->max_current,
                 data->peak_potential,
                 unit,
                 data->min_current,
                 data->max_current);
    } else {
        snprintf(buf, sizeof(buf),
                 ui_tr("Points: %u  |  Peak I: %.2f uA @ %d mV  |  Range: %.2f ~ %.2f uA",
                       "点数: %u  |  峰值电流: %.2f uA @ %d mV  |  范围: %.2f ~ %.2f uA"),
                 data->count,
                 data->max_current,
                 data->peak_potential,
                 data->min_current,
                 data->max_current);
    }

    lv_label_set_text(info_text, buf);
}

static void btn_export_event_cb(lv_event_t *e)
{
    // 导出数据
    ui_result_export_data();

    // 可以显示一个提示框
    // TODO: 添加消息框提示"数据已导出到串口"
}

static void btn_new_event_cb(lv_event_t *e)
{
    // 清空数据
    ui_clear_experiment_data();

    // 返回参数设置界面
    ui_switch_screen(UI_SCREEN_DPV_PARAMS);
}

static void btn_back_event_cb(lv_event_t *e)
{
    // 返回主菜单
    ui_switch_screen(UI_SCREEN_MAIN_MENU);
}
