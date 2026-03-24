/**
 * @file ui_common.c
 * @brief UI公共功能实现
 */

#include "ui_common.h"
#include "ui_main_menu.h"
#include "ui_params.h"
#include "ui_experiment.h"
#include "ui_result.h"
#include "rs485_comm.h"
#include "lvgl_port.h"
#include "ui_fonts.h"
#include <string.h>
#include <stdio.h>

/* ========================================================================
 * 全局变量
 * ======================================================================== */

static ui_context_t g_ui_ctx = {0};

// 实验控制回调
static ui_start_experiment_cb_t g_start_cb = NULL;
static ui_stop_experiment_cb_t g_stop_cb = NULL;

/* ========================================================================
 * 上下文访问
 * ======================================================================== */

ui_context_t* ui_get_context(void)
{
    return &g_ui_ctx;
}

/* ========================================================================
 * UI初始化
 * ======================================================================== */

bool ui_init(void)
{
    // 清空上下文
    memset(&g_ui_ctx, 0, sizeof(ui_context_t));

    // 设置初始状态
    g_ui_ctx.current_screen = UI_SCREEN_MAIN_MENU;
    g_ui_ctx.exp_type = EXPERIMENT_TYPE_DPV;
    g_ui_ctx.exp_state = EXP_STATE_IDLE;
    g_ui_ctx.exp_data.capacity = MAX_DATA_POINTS;

    // 设置DPV默认参数
    ui_params_set_defaults(&g_ui_ctx.dpv_params);
    g_ui_ctx.dpv_params.total_points = ui_calculate_dpv_points(&g_ui_ctx.dpv_params);

    // 设置LSV默认参数
    ui_lsv_params_set_defaults(&g_ui_ctx.lsv_params);
    g_ui_ctx.lsv_params.total_points = ui_calculate_lsv_points(&g_ui_ctx.lsv_params);

    // 设置i-t默认参数
    ui_it_params_set_defaults(&g_ui_ctx.it_params);
    g_ui_ctx.it_params.total_points = ui_calculate_it_points(&g_ui_ctx.it_params);

    // 创建所有界面
    g_ui_ctx.screen_objs[UI_SCREEN_MAIN_MENU] = ui_main_menu_create();
    g_ui_ctx.screen_objs[UI_SCREEN_DPV_PARAMS] = ui_params_create();
    g_ui_ctx.screen_objs[UI_SCREEN_EXPERIMENT_RUN] = ui_experiment_create();
    g_ui_ctx.screen_objs[UI_SCREEN_RESULT_DISPLAY] = ui_result_create();

    // 显示主菜单
    ui_switch_screen(UI_SCREEN_MAIN_MENU);

    return true;
}

/* ========================================================================
 * 界面切换
 * ======================================================================== */

void ui_switch_screen(ui_screen_t screen)
{
    if (screen >= UI_SCREEN_MAX) {
        return;
    }

    g_ui_ctx.current_screen = screen;

    if (lvgl_port_lock(-1)) {
        // 加载并显示目标界面
        if (g_ui_ctx.screen_objs[screen] != NULL) {
            lv_scr_load(g_ui_ctx.screen_objs[screen]);
        }

        // 根据界面类型执行特定操作
        switch (screen) {
            case UI_SCREEN_MAIN_MENU:
                ui_main_menu_show();
                break;
            case UI_SCREEN_DPV_PARAMS:
                ui_params_show(g_ui_ctx.exp_type);
                break;
            case UI_SCREEN_EXPERIMENT_RUN:
                ui_experiment_show();
                break;
            case UI_SCREEN_RESULT_DISPLAY:
                ui_result_show(&g_ui_ctx.exp_data);
                break;
            default:
                break;
        }
        lvgl_port_unlock();
    }
}

void ui_rebuild_screens(void)
{
    if (!lvgl_port_lock(-1)) {
        return;
    }

    lv_obj_t *old_screens[UI_SCREEN_MAX] = {0};
    for (int i = 0; i < UI_SCREEN_MAX; i++) {
        old_screens[i] = g_ui_ctx.screen_objs[i];
    }

    // Create new screens first to avoid deleting the active screen too early
    g_ui_ctx.screen_objs[UI_SCREEN_MAIN_MENU] = ui_main_menu_create();
    g_ui_ctx.screen_objs[UI_SCREEN_DPV_PARAMS] = ui_params_create();
    g_ui_ctx.screen_objs[UI_SCREEN_EXPERIMENT_RUN] = ui_experiment_create();
    g_ui_ctx.screen_objs[UI_SCREEN_RESULT_DISPLAY] = ui_result_create();

    // Load current screen from the new set
    lv_obj_t *new_scr = g_ui_ctx.screen_objs[g_ui_ctx.current_screen];
    if (new_scr != NULL) {
        lv_scr_load(new_scr);
    }

    // Refresh screen-specific content
    switch (g_ui_ctx.current_screen) {
        case UI_SCREEN_MAIN_MENU:
            ui_main_menu_show();
            break;
        case UI_SCREEN_DPV_PARAMS:
            ui_params_show(g_ui_ctx.exp_type);
            break;
        case UI_SCREEN_EXPERIMENT_RUN:
            ui_experiment_show();
            break;
        case UI_SCREEN_RESULT_DISPLAY:
            ui_result_show(&g_ui_ctx.exp_data);
            break;
        default:
            break;
    }

    // Delete old screens after switch
    for (int i = 0; i < UI_SCREEN_MAX; i++) {
        if (old_screens[i] != NULL && old_screens[i] != new_scr) {
            lv_obj_del(old_screens[i]);
        }
    }

    lvgl_port_unlock();
}

/* ========================================================================
 * UI任务处理
 * ======================================================================== */

void ui_task_handler(void)
{
    // 定期更新UI状态
    if (g_ui_ctx.need_refresh) {
        g_ui_ctx.need_refresh = false;

        // 根据当前界面更新显示
        switch (g_ui_ctx.current_screen) {
            case UI_SCREEN_EXPERIMENT_RUN:
                if (lvgl_port_lock(-1)) {
                    // 更新实验进度
                    uint16_t total_points = 0;
                    if (g_ui_ctx.exp_type == EXPERIMENT_TYPE_IT) {
                        total_points = g_ui_ctx.it_params.total_points;
                    } else if (g_ui_ctx.exp_type == EXPERIMENT_TYPE_LSV) {
                        total_points = g_ui_ctx.lsv_params.total_points;
                    } else {
                        total_points = g_ui_ctx.dpv_params.total_points;
                    }
                    ui_experiment_update_progress(
                        g_ui_ctx.exp_data.count,
                        total_points
                    );
                    lvgl_port_unlock();
                }
                break;
            default:
                break;
        }
    }
}

/* ========================================================================
 * 回调设置
 * ======================================================================== */

void ui_set_experiment_callbacks(ui_start_experiment_cb_t start_cb,
                                  ui_stop_experiment_cb_t stop_cb)
{
    g_start_cb = start_cb;
    g_stop_cb = stop_cb;
}

/* ========================================================================
 * 数据更新接口
 * ======================================================================== */

static void ui_add_data_point_internal(int16_t potential_mv, float current_ua,
                                       bool raw_valid, uint16_t raw_adc, float signal_mV)
{
    experiment_data_t *data = &g_ui_ctx.exp_data;

    if (data->count >= data->capacity) {
        return; // 缓冲区已满
    }

    // 添加数据点
    data->points[data->count].potential_mv = potential_mv;
    data->points[data->count].current_ua = current_ua;
    data->points[data->count].raw_adc = raw_adc;
    data->points[data->count].signal_mV = signal_mV;
    data->points[data->count].raw_valid = raw_valid;
    data->count++;

    // 更新统计信息
    if (data->count == 1) {
        data->max_current = current_ua;
        data->min_current = current_ua;
        data->peak_potential = potential_mv;
    } else {
        if (current_ua > data->max_current) {
            data->max_current = current_ua;
            data->peak_potential = potential_mv;
        }
        if (current_ua < data->min_current) {
            data->min_current = current_ua;
        }
    }

    // 如果在实验运行界面，更新曲线
    if (g_ui_ctx.current_screen == UI_SCREEN_EXPERIMENT_RUN) {
        if (lvgl_port_lock(-1)) {
            ui_experiment_add_point(potential_mv, current_ua);
            lvgl_port_unlock();
        }
    }

    g_ui_ctx.need_refresh = true;
}

void ui_add_data_point(int16_t potential_mv, float current_ua)
{
    ui_add_data_point_internal(potential_mv, current_ua, false, 0, 0.0f);
}

void ui_add_data_point_debug(int16_t potential_mv, float current_ua, uint16_t raw_adc, float signal_mV)
{
    ui_add_data_point_internal(potential_mv, current_ua, true, raw_adc, signal_mV);
}

void ui_update_experiment_state(experiment_state_t state)
{
    g_ui_ctx.exp_state = state;

    if (g_ui_ctx.current_screen == UI_SCREEN_EXPERIMENT_RUN) {
        if (lvgl_port_lock(-1)) {
            ui_experiment_update_state(state);
            lvgl_port_unlock();
        }
    }

    g_ui_ctx.need_refresh = true;
}

void ui_update_countdown(uint16_t seconds)
{
    g_ui_ctx.countdown_sec = seconds;

    if (g_ui_ctx.current_screen == UI_SCREEN_EXPERIMENT_RUN) {
        if (lvgl_port_lock(-1)) {
            ui_experiment_update_countdown(seconds);
            lvgl_port_unlock();
        }
    }

    g_ui_ctx.need_refresh = true;
}

void ui_clear_experiment_data(void)
{
    memset(&g_ui_ctx.exp_data, 0, sizeof(experiment_data_t));
    g_ui_ctx.exp_data.capacity = MAX_DATA_POINTS;

    if (g_ui_ctx.current_screen == UI_SCREEN_EXPERIMENT_RUN) {
        if (lvgl_port_lock(-1)) {
            ui_experiment_clear_chart();
            lvgl_port_unlock();
        }
    }
}

/* ========================================================================
 * 工具函数
 * ======================================================================== */

const char* ui_get_experiment_name(experiment_type_t type)
{
    switch (type) {
        case EXPERIMENT_TYPE_DPV: return ui_tr("DPV", "DPV");
        case EXPERIMENT_TYPE_CV:  return ui_tr("CV", "CV");
        case EXPERIMENT_TYPE_LSV: return ui_tr("LSV", "LSV");
        case EXPERIMENT_TYPE_IT:  return ui_tr("i-t", "i-t");
        default: return ui_tr("Unknown", "未知");
    }
}

const char* ui_get_state_name(experiment_state_t state)
{
    switch (state) {
        case EXP_STATE_IDLE:       return ui_tr("Idle", "空闲");
        case EXP_STATE_PARAM_SET:  return ui_tr("Setup", "设置中");
        case EXP_STATE_ENRICHING:  return ui_tr("Enriching", "富集中");
        case EXP_STATE_RUNNING:    return ui_tr("Running", "运行中");
        case EXP_STATE_COMPLETED:  return ui_tr("Completed", "完成");
        case EXP_STATE_ERROR:      return ui_tr("Error", "错误");
        default: return ui_tr("Unknown", "未知");
    }
}

uint16_t ui_calculate_dpv_points(const dpv_params_t *params)
{
    if (params->step_mv == 0) {
        return 0;
    }

    int16_t range = params->end_mv - params->start_mv;
    if (range < 0) {
        range = -range;
    }

    return (range / params->step_mv) + 1;
}

uint16_t ui_calculate_it_points(const it_params_t *params)
{
    if (params == NULL || params->sample_interval == 0) {
        return 0;
    }

    uint32_t unit_ms = 1;
    switch (params->time_unit) {
        case TIME_UNIT_MS: unit_ms = 1; break;
        case TIME_UNIT_S: unit_ms = 1000; break;
        case TIME_UNIT_MIN: unit_ms = 60000; break;
        default: unit_ms = 1000; break;
    }

    uint32_t interval_ms = (uint32_t)params->sample_interval * unit_ms;
    uint32_t run_ms = (uint32_t)params->run_time * unit_ms;
    if (interval_ms == 0) {
        return 0;
    }

    uint32_t points = run_ms / interval_ms + 1;
    if (points > MAX_DATA_POINTS) {
        points = MAX_DATA_POINTS;
    }
    if (points > 0xFFFF) {
        points = 0xFFFF;
    }

    return (uint16_t)points;
}

uint16_t ui_calculate_lsv_points(const lsv_params_t *params)
{
    if (params == NULL || params->sample_interval_mv == 0) {
        return 0;
    }

    int32_t range = params->end_mv - params->start_mv;
    if (range < 0) {
        range = -range;
    }

    uint32_t points = (uint32_t)range / params->sample_interval_mv + 1;
    if (points > MAX_DATA_POINTS) {
        points = MAX_DATA_POINTS;
    }
    if (points > 0xFFFF) {
        points = 0xFFFF;
    }

    return (uint16_t)points;
}
