/**
 * @file ui_common.h
 * @brief 电化学实验UI公共定义和接口
 *
 * 本文件定义了整个UI系统的通用数据结构、状态机和界面切换接口
 */

#ifndef UI_COMMON_H
#define UI_COMMON_H

#include "lvgl.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ========================================================================
 * 界面枚举定义
 * ======================================================================== */

/**
 * @brief UI界面状态枚举
 */
typedef enum {
    UI_SCREEN_MAIN_MENU = 0,      /**< 主菜单界面 */
    UI_SCREEN_DPV_PARAMS,         /**< DPV参数输入界面 */
    UI_SCREEN_EXPERIMENT_RUN,     /**< 实验运行界面 */
    UI_SCREEN_RESULT_DISPLAY,     /**< 结果显示界面 */
    UI_SCREEN_MAX
} ui_screen_t;

/**
 * @brief 实验类型枚举
 */
typedef enum {
    EXPERIMENT_TYPE_DPV = 0,      /**< 差分脉冲伏安法 */
    EXPERIMENT_TYPE_CV,           /**< 循环伏安法 */
    EXPERIMENT_TYPE_LSV,          /**< 线性扫描伏安法 */
    EXPERIMENT_TYPE_IT,           /**< 时间-电流曲线 */
    EXPERIMENT_TYPE_MAX
} experiment_type_t;

/**
 * @brief 实验状态枚举
 */
typedef enum {
    EXP_STATE_IDLE = 0,           /**< 空闲 */
    EXP_STATE_PARAM_SET,          /**< 参数设置中 */
    EXP_STATE_ENRICHING,          /**< 富集中 */
    EXP_STATE_RUNNING,            /**< 扫描中 */
    EXP_STATE_COMPLETED,          /**< 完成 */
    EXP_STATE_ERROR               /**< 错误 */
} experiment_state_t;

/* ========================================================================
 * 实验参数数据结构
 * ======================================================================== */

/**
 * @brief DPV实验参数结构 (对应通信协议0x81系列)
 *
 * 参数分组：
 * 1. 预处理：富集电位、富集时间、静止时间
 * 2. 扫描窗口：初始电位、终止电位、方向
 * 3. DPV波形：电位增量、脉冲幅度、脉冲宽度、脉冲周期、取样宽度
 * 4. 采集规模：脉冲周期总数、循环次数
 * 5. 灵敏度：档位(0~7)
 */
typedef struct {
    // === 预处理参数 ===
    int16_t enrich_mv;           /**< 富集电位 (mV) - 0x81/0x03 */
    uint16_t enrich_time;        /**< 富集时间数值 - 0x81/0x01 */
    uint8_t enrich_time_unit;    /**< 富集时间单位 (1=ms, 2=s) - 0x81/0x02 */
    uint16_t quiet_time_s;       /**< 静止时间 (秒) - 0x81/0x0E */

    // === 扫描窗口参数 ===
    int16_t start_mv;            /**< 初始电位 (mV) - 0x81/0x04 */
    int16_t end_mv;              /**< 终止电位 (mV) - 0x81/0x05 */
    uint8_t direction;           /**< 方向 (1=正向, 2=反向) - 0x81/0x11 */

    // === DPV波形参数 ===
    uint16_t step_mv;            /**< 电位增量 (mV) - 0x81/0x06 */
    uint16_t pulse_amp_mv;       /**< 脉冲幅度 (mV) - 0x81/0x07 */
    uint16_t pulse_width;        /**< 脉冲宽度数值 - 0x81/0x08 */
    uint8_t pulse_width_unit;    /**< 脉冲宽度单位 (1=ms, 2=s) - 0x81/0x09 */
    uint16_t pulse_period;       /**< 脉冲周期数值 - 0x81/0x0A */
    uint8_t pulse_period_unit;   /**< 脉冲周期单位 (1=ms, 2=s) - 0x81/0x0B */
    uint16_t sample_width;       /**< 取样宽度数值 - 0x81/0x0C */
    uint8_t sample_width_unit;   /**< 取样宽度单位 (1=ms, 2=s) - 0x81/0x0D */

    // === 采集规模参数 ===
    uint16_t pulse_count;        /**< 脉冲周期总数 - 0x81/0x10 */
    uint8_t loop_count;          /**< 循环次数 - 0x81/0x12 */

    // === 灵敏度参数 ===
    uint8_t sensitivity;         /**< 灵敏度档位 (0~7) - 0x81/0x0F */

    // === 计算值 (非协议参数) ===
    uint16_t total_points;       /**< 总采样点数 (自动计算) */
} dpv_params_t;

/**
 * @brief i-t 实验参数结构 (对应通信协议0x82系列)
 */
typedef struct {
    uint8_t mode;                /**< 模式: 0=恒电位, 1=恒电流 */
    int16_t setpoint_mv;         /**< 恒电位设定值 (mV) */
    int16_t setpoint_ua;         /**< 恒电流设定值 (uA) */

    uint16_t sample_interval;    /**< 采样间隔数值 */
    uint16_t run_time;           /**< 运行时间数值 */
    uint16_t quiet_time;         /**< 静置时间数值 */
    uint8_t time_unit;           /**< 时间单位 (0x01=ms, 0x02=s, 0x03=min) */

    uint8_t sensitivity;         /**< 灵敏度档位 (0~7) */
    uint16_t total_points;       /**< 总采样点数 (自动计算) */
} it_params_t;

/**
 * @brief LSV 实验参数结构 (对应通信协议0x80系列)
 */
typedef struct {
    int16_t start_mv;            /**< 初始电位 (mV) - 0x80/0x01 */
    int16_t end_mv;              /**< 终止电位 (mV) - 0x80/0x02 */
    uint16_t scan_rate_mv_s;     /**< 扫描速度 (mV/s) - 0x80/0x03 */
    uint16_t sample_interval_mv; /**< 采样间隔 (mV) - 0x80/0x04 */
    uint16_t quiet_time_s;       /**< 静置时间 (s) - 0x80/0x05 */
    uint8_t sensitivity;         /**< 灵敏度档位 (0~7) - 0x80/0x06 */
    uint16_t filter_param;       /**< 滤波参数 (保留) - 0x80/0x07 */
    uint16_t total_points;       /**< 总采样点数 (自动计算) */
} lsv_params_t;

/**
 * @brief 实验数据点结构
 */
typedef struct {
    int16_t potential_mv;        /**< 电位 (mV) */
    float current_ua;            /**< 电流 (μA) */
    uint16_t raw_adc;            /**< ADC原始值 (16位) */
    float signal_mV;             /**< 信号电压 (mV) */
    bool raw_valid;              /**< 原始采样是否有效 */
} data_point_t;

/**
 * @brief 实验数据缓冲区
 */
#define MAX_DATA_POINTS 1000

typedef struct {
    data_point_t points[MAX_DATA_POINTS];  /**< 数据点数组 */
    uint16_t count;                        /**< 当前数据点数量 */
    uint16_t capacity;                     /**< 缓冲区容量 */

    // 统计信息
    float max_current;                     /**< 最大电流值 */
    float min_current;                     /**< 最小电流值 */
    int16_t peak_potential;                /**< 峰值电位 */
} experiment_data_t;

/* ========================================================================
 * UI上下文结构
 * ======================================================================== */

/**
 * @brief UI全局上下文
 */
typedef struct {
    // 当前状态
    ui_screen_t current_screen;             /**< 当前显示的界面 */
    experiment_type_t exp_type;             /**< 当前实验类型 */
    experiment_state_t exp_state;           /**< 实验状态 */

    // 实验参数和数据
    dpv_params_t dpv_params;                /**< DPV参数 */
    lsv_params_t lsv_params;                /**< LSV参数 */
    it_params_t it_params;                  /**< i-t参数 */
    experiment_data_t exp_data;             /**< 实验数据 */

    // LVGL界面对象 (各界面会填充这些指针)
    lv_obj_t *screen_objs[UI_SCREEN_MAX];   /**< 各界面的根对象 */

    // 状态标志
    bool is_running;                        /**< 实验是否正在运行 */
    bool need_refresh;                      /**< 是否需要刷新显示 */

    // 倒计时
    uint16_t countdown_sec;                 /**< 倒计时秒数 */
} ui_context_t;

/* ========================================================================
 * 全局UI上下文访问
 * ======================================================================== */

/**
 * @brief 获取UI上下文
 * @return UI上下文指针
 */
ui_context_t* ui_get_context(void);

/* ========================================================================
 * UI初始化和界面切换
 * ======================================================================== */

/**
 * @brief 初始化UI系统
 * @return true 成功, false 失败
 */
bool ui_init(void);

/**
 * @brief 切换到指定界面
 * @param screen 目标界面
 */
void ui_switch_screen(ui_screen_t screen);

/**
 * @brief 重建所有界面（用于语言/字体切换）
 */
void ui_rebuild_screens(void);

/**
 * @brief UI任务处理函数 (定期调用以更新UI)
 * @note 应在LVGL任务中定期调用
 */
void ui_task_handler(void);

/* ========================================================================
 * 实验控制回调函数类型定义
 * ======================================================================== */

/**
 * @brief 开始实验的回调函数类型
 * @param params 实验参数
 * @return true 成功, false 失败
 */
typedef bool (*ui_start_experiment_cb_t)(const dpv_params_t *params);

/**
 * @brief 停止实验的回调函数类型
 */
typedef void (*ui_stop_experiment_cb_t)(void);

/**
 * @brief 设置实验控制回调
 * @param start_cb 开始实验的回调
 * @param stop_cb 停止实验的回调
 */
void ui_set_experiment_callbacks(ui_start_experiment_cb_t start_cb,
                                  ui_stop_experiment_cb_t stop_cb);

/* ========================================================================
 * 数据更新接口 (由实验模块调用)
 * ======================================================================== */

/**
 * @brief 添加新的数据点
 * @param potential_mv 电位 (mV)
 * @param current_ua 电流 (μA)
 */
void ui_add_data_point(int16_t potential_mv, float current_ua);
void ui_add_data_point_debug(int16_t potential_mv, float current_ua, uint16_t raw_adc, float signal_mV);

/**
 * @brief 更新实验状态
 * @param state 新的实验状态
 */
void ui_update_experiment_state(experiment_state_t state);

/**
 * @brief 更新倒计时
 * @param seconds 剩余秒数
 */
void ui_update_countdown(uint16_t seconds);

/**
 * @brief 清空实验数据
 */
void ui_clear_experiment_data(void);

/**
 * @brief 计算i-t总采样点数
 * @param params i-t参数
 * @return 采样点数
 */
uint16_t ui_calculate_it_points(const it_params_t *params);

/* ========================================================================
 * 工具函数
 * ======================================================================== */

/**
 * @brief 获取实验类型的名称字符串
 * @param type 实验类型
 * @return 名称字符串
 */
const char* ui_get_experiment_name(experiment_type_t type);

/**
 * @brief 获取实验状态的名称字符串
 * @param state 实验状态
 * @return 名称字符串
 */
const char* ui_get_state_name(experiment_state_t state);

/**
 * @brief 计算DPV实验的总点数
 * @param params DPV参数
 * @return 总采样点数
 */
uint16_t ui_calculate_dpv_points(const dpv_params_t *params);

/**
 * @brief 计算LSV实验的总点数
 * @param params LSV参数
 * @return 总采样点数
 */
uint16_t ui_calculate_lsv_points(const lsv_params_t *params);

#ifdef __cplusplus
}
#endif

#endif /* UI_COMMON_H */
