/**
 * @file rs485_comm.h
 * @brief RS485通讯模块 - 电化学工作站上下位机通讯
 */

#ifndef RS485_COMM_H
#define RS485_COMM_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// RS485 硬件配置 (ESP32-S3-Touch-LCD-7) - 与官方示例一致
#define RS485_TX_PIN        16      // GPIO16 = TX
#define RS485_RX_PIN        15      // GPIO15 = RX
#define RS485_BAUD_RATE     19200   // 波特率 - 匹配下位机
#define RS485_UART_NUM      UART_NUM_2

// 协议常量
#define FRAME_SIZE          8           // 固定帧长度
#define START_BYTE_TX       0xAA        // 主机发送起始符
#define START_BYTE_RX       0x55        // 从机应答起始符
#define END_BYTE_1          0xCC        // 结束符1
#define END_BYTE_2          0x33        // 结束符2

// 服务类型1定义 - 主机操作从机命令 (0x0X)
#define CMD_HANDSHAKE       0x01        // 握手
#define CMD_START           0x02        // 开始实验
#define CMD_STOP            0x03        // 停止实验
#define CMD_COLLECT         0x04        // 采集数据
#define CMD_PARAM_INIT      0x05        // 参数初始化

// 服务类型1定义 - 控制电路模块 (0x1X)
#define CMD_AD7683_READ     0x10        // AD7683读数
#define CMD_DAC8501_WRITE   0x11        // DAC8501写数
#define CMD_SENSITIVITY     0x12        // 灵敏度档设置
#define CMD_POTENTIO_MODE   0x13        // 恒电位/恒电流切换
#define CMD_RELAY_CTRL      0x14        // 工作继电器控制

// 服务类型1定义 - 控制外设 (0x2X)
#define CMD_MOTOR_LIFT      0x20        // 升降电机
#define CMD_MOTOR_ROTATE    0x21        // 旋转电机
#define CMD_MOTOR_COMBO     0x22        // 联动控制

// 服务类型1定义 - 电极处理 (0x4X)
#define CMD_COATING         0x40        // 镀膜
#define CMD_CLEAN_ELECTRODE 0x41        // 清洗电极

// 服务类型1定义 - 实验方法 (0x6X, 0x8X)
#define CMD_TRACE_ELEMENT   0x60        // 微量元素测试
#define CMD_LSV             0x80        // 线性扫描伏安法
#define CMD_DPV             0x81        // 差分脉冲伏安法
#define CMD_IT_CURVE        0x82        // i-t曲线法

// DPV参数设置命令 (服务类型1=0x81, 服务类型2如下)
#define DPV_ENRICH_TIME         0x01    // 富集时间数值
#define DPV_ENRICH_TIME_UNIT    0x02    // 富集时间单位 (0x01=ms, 0x02=s)
#define DPV_ENRICH_POTENTIAL    0x03    // 富集电位 (0.1mV)
#define DPV_INIT_POTENTIAL      0x04    // 初始电位 (0.1mV)
#define DPV_END_POTENTIAL       0x05    // 终止电位 (0.1mV)
#define DPV_STEP_POTENTIAL      0x06    // 电位增量 (0.1mV)
#define DPV_PULSE_AMPLITUDE     0x07    // 脉冲幅度 (0.1mV)
#define DPV_PULSE_WIDTH         0x08    // 脉冲宽度数值
#define DPV_PULSE_WIDTH_UNIT    0x09    // 脉冲宽度单位 (0x01=ms, 0x02=s)
#define DPV_PULSE_PERIOD        0x0A    // 脉冲周期数值
#define DPV_PULSE_PERIOD_UNIT   0x0B    // 脉冲周期单位 (0x01=ms, 0x02=s)
#define DPV_SAMPLE_WIDTH        0x0C    // 取样宽度数值
#define DPV_SAMPLE_WIDTH_UNIT   0x0D    // 取样宽度单位 (0x01=ms, 0x02=s)
#define DPV_QUIET_TIME          0x0E    // 静止时间
#define DPV_SENSITIVITY         0x0F    // 灵敏度档位 (0x00~0x07)
#define DPV_PULSE_COUNT         0x10    // 脉冲周期总数
#define DPV_DIRECTION           0x11    // 脉冲增长方向 (0x01=正向, 0x02=反向)
#define DPV_LOOP_COUNT          0x12    // 循环次数

// i-t参数设置命令 (服务类型1=0x82, 服务类型2如下)
#define IT_INIT_POTENTIAL       0x01    // 初始电位 (0.1mV)
#define IT_SAMPLE_INTERVAL      0x02    // 采样间隔数值
#define IT_SAMPLE_UNIT          0x03    // 采样间隔单位 (0x01=ms, 0x02=s, 0x03=min)
#define IT_RUN_TIME             0x04    // 运行时间数值
#define IT_RUN_UNIT             0x05    // 运行时间单位 (0x01=ms, 0x02=s, 0x03=min)
#define IT_QUIET_TIME           0x06    // 静置时间数值
#define IT_QUIET_UNIT           0x07    // 静置时间单位 (0x01=ms, 0x02=s, 0x03=min)
#define IT_SENSITIVITY          0x08    // 灵敏度档位 (0x00~0x07)

// LSV参数设置命令 (服务类型1=0x80, 服务类型2如下)
#define LSV_INIT_POTENTIAL      0x01    // 初始电位 (0.1mV)
#define LSV_END_POTENTIAL       0x02    // 终止电位 (0.1mV)
#define LSV_SCAN_RATE           0x03    // 扫描速度 (0.1mV/s)
#define LSV_SAMPLE_INTERVAL     0x04    // 采样间隔 (0.1mV)
#define LSV_QUIET_TIME          0x05    // 静置时间 (s)
#define LSV_SENSITIVITY         0x06    // 灵敏度档位 (0x00~0x07)
#define LSV_FILTER_PARAM        0x07    // 滤波参数 (保留)

// 时间单位定义
#define TIME_UNIT_MS            0x01    // 毫秒
#define TIME_UNIT_S             0x02    // 秒
#define TIME_UNIT_MIN           0x03    // 分钟

// 方向定义
#define DIR_POSITIVE            0x01    // 正向
#define DIR_NEGATIVE            0x02    // 反向

// 实验方法类型 (服务类型2, 用于开始命令)
#define METHOD_COATING      0x40
#define METHOD_CLEAN        0x41
#define METHOD_TRACE        0x60
#define METHOD_LSV          0x80

// 通讯帧结构
typedef struct {
    uint8_t start_byte;     // 起始符
    uint8_t address;        // 地址号
    uint8_t service1;       // 服务类型1
    uint8_t service2;       // 服务类型2
    uint8_t data_high;      // 高字节数据
    uint8_t data_low;       // 低字节数据
    uint8_t end_byte1;      // 结束符1 (0xCC)
    uint8_t end_byte2;      // 结束符2 (0x33)
} __attribute__((packed)) rs485_frame_t;

// 通讯状态
typedef enum {
    RS485_OK = 0,
    RS485_ERR_TIMEOUT,
    RS485_ERR_INVALID_RESPONSE,
    RS485_ERR_NO_RESPONSE,
    RS485_ERR_SEND_FAILED,
} rs485_status_t;

// 采集数据状态 (响应帧中的service2字段)
typedef enum {
    COLLECT_DATA_READY = 0x01,      // 有数据可读
    COLLECT_NO_DATA = 0x02,         // 暂无数据 (等待中)
    COLLECT_FINISHED = 0x03,        // 实验结束
} collect_status_t;

/**
 * @brief 初始化RS485通讯
 * @return ESP_OK成功，其他失败
 */
esp_err_t rs485_init(void);

/**
 * @brief 发送命令帧并等待应答
 * @param address 从机地址 (1-16)
 * @param service1 服务类型1
 * @param service2 服务类型2
 * @param data 16位数据
 * @param response 接收到的应答帧（可为NULL）
 * @param timeout_ms 超时时间(ms)
 * @return 通讯状态
 */
rs485_status_t rs485_send_command(uint8_t address, uint8_t service1, uint8_t service2,
                                   uint16_t data, rs485_frame_t *response, uint32_t timeout_ms);

/**
 * @brief 只发送命令帧，不等待应答（用于继电器、DAC等控制命令）
 * @param address 从机地址 (1-16)
 * @param service1 服务类型1
 * @param service2 服务类型2
 * @param data 16位数据
 * @return 通讯状态
 */
rs485_status_t rs485_send_only(uint8_t address, uint8_t service1, uint8_t service2, uint16_t data);

/**
 * @brief 握手测试
 * @param address 从机地址
 * @return 通讯状态
 */
rs485_status_t rs485_handshake(uint8_t address);

/**
 * @brief 继电器控制
 * @param address 从机地址
 * @param enable true=就绪(0xFFFF), false=停止(0x0000)
 * @return 通讯状态
 */
rs485_status_t rs485_relay_control(uint8_t address, bool enable);

/**
 * @brief 开始实验
 * @param address 从机地址
 * @param method 实验方法 (METHOD_COATING, METHOD_LSV等)
 * @return 通讯状态
 */
rs485_status_t rs485_start_experiment(uint8_t address, uint8_t method);

/**
 * @brief 停止实验
 * @param address 从机地址
 * @return 通讯状态
 */
rs485_status_t rs485_stop_experiment(uint8_t address);

/**
 * @brief 采集数据
 * @param address 从机地址
 * @param status 返回采集状态
 * @param data 返回采集到的数据
 * @return 通讯状态
 */
rs485_status_t rs485_collect_data(uint8_t address, collect_status_t *status, uint16_t *data);

/**
 * @brief 设置DAC输出电压
 * @param address 从机地址
 * @param dac_value DAC值 (0x0000=+3.3V, 0x8000=0V, 0xFFFF=-3.3V)
 * @return 通讯状态
 */
rs485_status_t rs485_set_dac(uint8_t address, uint16_t dac_value);

/**
 * @brief 读取ADC值
 * @param address 从机地址
 * @param adc_value 返回ADC值
 * @return 通讯状态
 */
rs485_status_t rs485_read_adc(uint8_t address, uint16_t *adc_value);

/**
 * @brief 设置灵敏度档位
 * @param address 从机地址
 * @param level 档位 (0-7)
 * @return 通讯状态
 */
rs485_status_t rs485_set_sensitivity(uint8_t address, uint8_t level);

/**
 * @brief 设置恒电位/恒电流模式 (等待ACK并校验)
 * @param address 从机地址
 * @param galvanostatic true=恒电流(0xFFFF), false=恒电位(0x0000)
 * @return 通讯状态
 */
rs485_status_t rs485_set_potentiostat_mode(uint8_t address, bool galvanostatic);

/**
 * @brief 设置DPV参数 (等待ACK确认)
 * @param address 从机地址
 * @param param_id 参数ID (DPV_ENRICH_TIME等)
 * @param value 参数值
 * @return 通讯状态
 */
rs485_status_t rs485_set_dpv_param(uint8_t address, uint8_t param_id, uint16_t value);

/**
 * @brief 初始化DPV实验模式
 * @param address 从机地址
 * @return 通讯状态
 * @note 必须在设置DPV参数前调用
 */
rs485_status_t rs485_init_dpv(uint8_t address);

/**
 * @brief 设置i-t参数 (等待ACK确认)
 * @param address 从机地址
 * @param param_id 参数ID (IT_INIT_POTENTIAL等)
 * @param value 参数值
 * @return 通讯状态
 */
rs485_status_t rs485_set_it_param(uint8_t address, uint8_t param_id, uint16_t value);

/**
 * @brief 初始化i-t实验模式
 * @param address 从机地址
 * @return 通讯状态
 * @note 必须在设置i-t参数前调用
 */
rs485_status_t rs485_init_it(uint8_t address);

/**
 * @brief 设置LSV参数 (等待ACK确认)
 * @param address 从机地址
 * @param param_id 参数ID (LSV_INIT_POTENTIAL等)
 * @param value 参数值
 * @return 通讯状态
 */
rs485_status_t rs485_set_lsv_param(uint8_t address, uint8_t param_id, uint16_t value);

/**
 * @brief 初始化LSV实验模式
 * @param address 从机地址
 * @return 通讯状态
 * @note 必须在设置LSV参数前调用
 */
rs485_status_t rs485_init_lsv(uint8_t address);

/**
 * @brief 电压转换为DAC代码 (基于硬件校准)
 * @param voltage_mv 电压值 (mV), 范围 -3000 ~ +3000
 * @return 16位DAC代码
 * @note 使用校准参数: DAC_ZERO_CODE=31983, DAC_SLOPE=9.421
 */
uint16_t voltage_to_dac_code(int16_t voltage_mv);

/**
 * @brief 相对电压差转换为DAC增量代码 (mV -> DAC delta)
 * @param delta_mv 电压差值 (mV), 可正可负
 * @return 16位DAC增量代码 (始终为正)
 * @note 使用当前校准参数计算有效斜率
 */
uint16_t delta_mv_to_dac_code(int16_t delta_mv);

/**
 * @brief 相对电压差转换为协议值
 * @param delta_mv 电压差值 (mV)
 * @return 16位协议值 (0.1mV单位, 始终为正)
 */
uint16_t delta_mv_to_protocol(int16_t delta_mv);

/**
 * @brief 电压值转换为协议数据 (mV -> 0.1mV编码)
 * @param voltage_mv 电压值 (mV)
 * @return 16位协议编码值
 * @note 协议编码采用"符号位+幅值"格式:
 *       正电压: 0x0000 + (mV * 10)
 *       负电压: 0x8000 + (|mV| * 10)
 *       例如: -0.01V = -10mV -> 0x8000 + 100 = 0x8064
 */
uint16_t voltage_to_protocol(int16_t voltage_mv);

/**
 * @brief 协议数据转换为电压值 (0.1mV编码 -> mV)
 * @param protocol_value 16位协议编码值
 * @return 电压值 (mV)
 */
int16_t protocol_to_voltage(uint16_t protocol_value);

/**
 * @brief 电压校准参数
 */
typedef struct {
    float gain;        /**< 线性增益 a */
    float offset_mv;   /**< 线性偏置 b (mV) */
    bool enabled;      /**< 是否启用校准 */
} rs485_voltage_calibration_t;

/**
 * @brief 计算两点线性校准 (Vout = a * Vset + b)
 * @param set1_mv 设定点1 (mV)
 * @param meas1_mv 实测点1 (mV)
 * @param set2_mv 设定点2 (mV)
 * @param meas2_mv 实测点2 (mV)
 * @param gain_out 输出增益a
 * @param offset_out 输出偏置b (mV)
 * @return true 成功, false 参数无效
 */
bool rs485_compute_voltage_calibration(float set1_mv, float meas1_mv,
                                        float set2_mv, float meas2_mv,
                                        float *gain_out, float *offset_out);

/**
 * @brief 设置电压校准参数
 * @param gain 线性增益a
 * @param offset_mv 线性偏置b (mV)
 * @param enabled 是否启用
 */
void rs485_set_voltage_calibration(float gain, float offset_mv, bool enabled);

/**
 * @brief 获取当前电压校准参数
 * @param out 输出结构体指针
 */
void rs485_get_voltage_calibration(rs485_voltage_calibration_t *out);

/**
 * @brief 从NVS加载电压校准参数
 * @return true 已加载, false 未找到或失败
 */
bool rs485_load_voltage_calibration(void);

/**
 * @brief 保存当前电压校准参数到NVS
 * @return true 成功, false 失败
 */
bool rs485_save_voltage_calibration(void);

/**
 * @brief 测试信号发送（用于万用表/示波器检测）
 * @param count 发送次数 (0=无限循环，需手动停止)
 * @param interval_ms 发送间隔(ms)
 */
void rs485_test_signal(int count, int interval_ms);

/**
 * @brief 启动Echo测试模式（接收数据并回发）
 * @note 此函数会创建一个任务持续运行echo测试
 */
void rs485_start_echo_test(void);

/**
 * @brief 停止Echo测试模式
 */
void rs485_stop_echo_test(void);

/**
 * @brief 检查Echo测试是否正在运行
 * @return true=正在运行, false=未运行
 */
bool rs485_is_echo_running(void);

#ifdef __cplusplus
}
#endif

#endif // RS485_COMM_H
