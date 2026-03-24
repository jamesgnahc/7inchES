/**
 * @file ui_result.h
 * @brief 结果显示界面
 *
 * 显示完整的实验结果曲线和峰值分析
 */

#ifndef UI_RESULT_H
#define UI_RESULT_H

#include "ui_common.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 创建结果显示界面
 * @return LVGL屏幕对象
 */
lv_obj_t* ui_result_create(void);

/**
 * @brief 显示结果界面
 * @param data 实验数据
 */
void ui_result_show(const experiment_data_t *data);

/**
 * @brief 销毁结果界面
 */
void ui_result_destroy(void);

/**
 * @brief 导出数据 (保存到文件或通过串口输出)
 */
void ui_result_export_data(void);

#ifdef __cplusplus
}
#endif

#endif /* UI_RESULT_H */
