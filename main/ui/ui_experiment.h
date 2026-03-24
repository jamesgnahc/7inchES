/**
 * @file ui_experiment.h
 * @brief 实验运行界面
 *
 * 显示实验进度、倒计时和实时数据曲线
 */

#ifndef UI_EXPERIMENT_H
#define UI_EXPERIMENT_H

#include "ui_common.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 创建实验运行界面
 * @return LVGL屏幕对象
 */
lv_obj_t* ui_experiment_create(void);

/**
 * @brief 显示实验运行界面
 */
void ui_experiment_show(void);

/**
 * @brief 销毁实验运行界面
 */
void ui_experiment_destroy(void);

/**
 * @brief 更新实验进度
 * @param current 当前进度
 * @param total 总进度
 */
void ui_experiment_update_progress(uint16_t current, uint16_t total);

/**
 * @brief 更新倒计时显示
 * @param seconds 剩余秒数
 */
void ui_experiment_update_countdown(uint16_t seconds);

/**
 * @brief 更新状态显示
 * @param state 实验状态
 */
void ui_experiment_update_state(experiment_state_t state);

/**
 * @brief 添加数据点到曲线
 * @param potential_mv 电位 (mV)
 * @param current_ua 电流 (μA)
 */
void ui_experiment_add_point(int16_t potential_mv, float current_ua);

/**
 * @brief 清空曲线数据
 */
void ui_experiment_clear_chart(void);

#ifdef __cplusplus
}
#endif

#endif /* UI_EXPERIMENT_H */
