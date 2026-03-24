/**
 * @file ui_params.h
 * @brief 参数输入界面
 *
 * DPV实验参数输入界面，包括电位、脉冲、灵敏度等参数设置
 */

#ifndef UI_PARAMS_H
#define UI_PARAMS_H

#include "ui_common.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 创建参数输入界面
 * @return LVGL屏幕对象
 */
lv_obj_t* ui_params_create(void);

/**
 * @brief 显示参数输入界面
 * @param exp_type 实验类型
 */
void ui_params_show(experiment_type_t exp_type);

/**
 * @brief 销毁参数输入界面
 */
void ui_params_destroy(void);

/**
 * @brief 获取当前设置的参数
 * @param params 输出参数结构
 */
void ui_params_get_values(dpv_params_t *params);

/**
 * @brief 设置参数默认值
 * @param params 参数结构
 */
void ui_params_set_defaults(dpv_params_t *params);

/**
 * @brief 设置i-t参数默认值
 * @param params 参数结构
 */
void ui_it_params_set_defaults(it_params_t *params);

/**
 * @brief 设置LSV参数默认值
 * @param params 参数结构
 */
void ui_lsv_params_set_defaults(lsv_params_t *params);

/**
 * @brief 停止数据采集任务
 * @note 在实验停止时调用
 */
void ui_params_stop_data_collect(void);

#ifdef __cplusplus
}
#endif

#endif /* UI_PARAMS_H */
