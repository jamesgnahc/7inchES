/**
 * @file rs485_comm.c
 * @brief RS485通讯模块实现
 */

#include "rs485_comm.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <math.h>

static const char *TAG = "RS485";

// UART配置
#define UART_BUF_SIZE       256
#define DEFAULT_TIMEOUT_MS  500

static bool rs485_initialized = false;

/**
 * @brief 初始化RS485通讯
 */
esp_err_t rs485_init(void)
{
    if (rs485_initialized) {
        return ESP_OK;
    }

    // UART配置
    uart_config_t uart_config = {
        .baud_rate = RS485_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    // 安装UART驱动
    esp_err_t ret = uart_driver_install(RS485_UART_NUM, UART_BUF_SIZE * 2, 0, 0, NULL, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "UART driver install failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = uart_param_config(RS485_UART_NUM, &uart_config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "UART param config failed: %s", esp_err_to_name(ret));
        return ret;
    }

    // 设置引脚 (TX=GPIO16, RX=GPIO15) - 与官方示例一致
    ret = uart_set_pin(RS485_UART_NUM, RS485_TX_PIN, RS485_RX_PIN,
                       UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "UART set pin failed: %s", esp_err_to_name(ret));
        return ret;
    }

    // SP3485EN的DE/RE由硬件自动控制，无需额外GPIO

    rs485_initialized = true;
    ESP_LOGI(TAG, "RS485 initialized: TX=GPIO%d, RX=GPIO%d, Baud=%d",
             RS485_TX_PIN, RS485_RX_PIN, RS485_BAUD_RATE);

    return ESP_OK;
}

/**
 * @brief 构建命令帧
 */
static void build_frame(rs485_frame_t *frame, uint8_t address,
                        uint8_t service1, uint8_t service2, uint16_t data)
{
    frame->start_byte = START_BYTE_TX;
    frame->address = address;
    frame->service1 = service1;
    frame->service2 = service2;
    frame->data_high = (data >> 8) & 0xFF;
    frame->data_low = data & 0xFF;
    frame->end_byte1 = END_BYTE_1;
    frame->end_byte2 = END_BYTE_2;
}

/**
 * @brief 验证应答帧
 */
static bool validate_response(const rs485_frame_t *frame)
{
    // 检查起始符
    if (frame->start_byte != START_BYTE_RX) {
        ESP_LOGW(TAG, "Invalid start byte: 0x%02X", frame->start_byte);
        return false;
    }

    // 检查结束符
    if (frame->end_byte1 != END_BYTE_1 || frame->end_byte2 != END_BYTE_2) {
        ESP_LOGW(TAG, "Invalid end bytes: 0x%02X 0x%02X",
                 frame->end_byte1, frame->end_byte2);
        return false;
    }

    return true;
}

/**
 * @brief 打印帧内容（调试用）
 */
static void print_frame(const char *prefix, const rs485_frame_t *frame)
{
    ESP_LOGI(TAG, "%s: %02X %02X %02X %02X %02X %02X %02X %02X",
             prefix,
             frame->start_byte, frame->address, frame->service1, frame->service2,
             frame->data_high, frame->data_low, frame->end_byte1, frame->end_byte2);
}

/**
 * @brief 发送命令帧并等待应答
 */
rs485_status_t rs485_send_command(uint8_t address, uint8_t service1, uint8_t service2,
                                   uint16_t data, rs485_frame_t *response, uint32_t timeout_ms)
{
    if (!rs485_initialized) {
        ESP_LOGE(TAG, "RS485 not initialized");
        return RS485_ERR_SEND_FAILED;
    }

    const bool is_collect = (service1 == CMD_COLLECT);

    // 构建发送帧
    rs485_frame_t tx_frame;
    build_frame(&tx_frame, address, service1, service2, data);

    // 打印发送帧（采集命令在数据就绪时再打印）
    if (!is_collect) {
        print_frame("TX", &tx_frame);
    }

    // 清空接收缓冲区
    uart_flush_input(RS485_UART_NUM);

    // 发送数据
    int sent = uart_write_bytes(RS485_UART_NUM, (const char *)&tx_frame, FRAME_SIZE);
    if (sent != FRAME_SIZE) {
        ESP_LOGE(TAG, "Send failed: sent %d bytes", sent);
        return RS485_ERR_SEND_FAILED;
    }

    // 等待发送完成
    uart_wait_tx_done(RS485_UART_NUM, pdMS_TO_TICKS(100));

    // 接收应答
    rs485_frame_t rx_frame;
    memset(&rx_frame, 0, sizeof(rx_frame));

    int received = uart_read_bytes(RS485_UART_NUM, (uint8_t *)&rx_frame, FRAME_SIZE,
                                   pdMS_TO_TICKS(timeout_ms));

    if (received <= 0) {
        ESP_LOGW(TAG, "No response (timeout)");
        return RS485_ERR_TIMEOUT;
    }

    if (received != FRAME_SIZE) {
        ESP_LOGW(TAG, "Incomplete response: %d bytes", received);
        return RS485_ERR_INVALID_RESPONSE;
    }

    // 打印接收帧（采集命令仅在数据就绪时打印）
    if (is_collect) {
        if (rx_frame.service2 == COLLECT_DATA_READY) {
            print_frame("TX", &tx_frame);
            print_frame("RX", &rx_frame);
        }
    } else {
        print_frame("RX", &rx_frame);
    }

    // 验证应答
    if (!validate_response(&rx_frame)) {
        return RS485_ERR_INVALID_RESPONSE;
    }

    // 返回应答帧
    if (response != NULL) {
        memcpy(response, &rx_frame, sizeof(rs485_frame_t));
    }

    return RS485_OK;
}

/**
 * @brief 只发送命令帧，不等待应答
 */
rs485_status_t rs485_send_only(uint8_t address, uint8_t service1, uint8_t service2, uint16_t data)
{
    if (!rs485_initialized) {
        ESP_LOGE(TAG, "RS485 not initialized");
        return RS485_ERR_SEND_FAILED;
    }

    // 构建发送帧
    rs485_frame_t tx_frame;
    build_frame(&tx_frame, address, service1, service2, data);

    // 打印发送帧
    print_frame("TX", &tx_frame);

    // 发送数据
    int sent = uart_write_bytes(RS485_UART_NUM, (const char *)&tx_frame, FRAME_SIZE);
    if (sent != FRAME_SIZE) {
        ESP_LOGE(TAG, "Send failed: sent %d bytes", sent);
        return RS485_ERR_SEND_FAILED;
    }

    // 等待发送完成
    uart_wait_tx_done(RS485_UART_NUM, pdMS_TO_TICKS(100));

    return RS485_OK;
}

/**
 * @brief 握手测试
 */
rs485_status_t rs485_handshake(uint8_t address)
{
    ESP_LOGI(TAG, "Handshake with device %d...", address);

    rs485_frame_t response;
    rs485_status_t status = RS485_ERR_TIMEOUT;

    for (int attempt = 1; attempt <= 3; attempt++) {
        status = rs485_send_command(address, CMD_HANDSHAKE, 0x00, 0x0000,
                                    &response, DEFAULT_TIMEOUT_MS);

        if (status == RS485_OK) {
            // 验证应答的服务类型
            if (response.service1 == CMD_HANDSHAKE) {
                ESP_LOGI(TAG, "Handshake OK! Device %d responded (attempt %d)", response.address, attempt);
                return RS485_OK;
            }

            ESP_LOGW(TAG, "Unexpected service type in response: 0x%02X", response.service1);
            status = RS485_ERR_INVALID_RESPONSE;
            break;
        }

        ESP_LOGW(TAG, "Handshake attempt %d failed: %d", attempt, status);
        vTaskDelay(pdMS_TO_TICKS(80));
    }

    // 尝试扫描地址，帮助定位是否地址不匹配
    ESP_LOGW(TAG, "Handshake failed on addr %d, scanning all addresses...", address);
    for (uint8_t addr = 1; addr <= 16; addr++) {
        if (addr == address) {
            continue;
        }

        rs485_status_t scan_status = rs485_send_command(addr, CMD_HANDSHAKE, 0x00, 0x0000,
                                                        &response, 150);
        if (scan_status == RS485_OK && response.service1 == CMD_HANDSHAKE) {
            ESP_LOGW(TAG, "Device responded at address %d (expected %d). Check DIP/address.", response.address, address);
            break;
        }
    }

    ESP_LOGE(TAG, "Handshake failed: %d", status);
    return status;
}

/**
 * @brief 继电器控制 (只发送，不等待响应)
 */
rs485_status_t rs485_relay_control(uint8_t address, bool enable)
{
    uint16_t data = enable ? 0xFFFF : 0x0000;
    ESP_LOGI(TAG, "Relay control: device %d, %s", address, enable ? "ENABLE" : "DISABLE");

    // 继电器控制命令不需要等待响应
    rs485_status_t status = rs485_send_only(address, CMD_RELAY_CTRL, 0x00, data);

    if (status == RS485_OK) {
        ESP_LOGI(TAG, "Relay command sent!");
    }

    return status;
}

/**
 * @brief 开始实验
 */
rs485_status_t rs485_start_experiment(uint8_t address, uint8_t method)
{
    ESP_LOGI(TAG, "Start experiment: device %d, method 0x%02X", address, method);

    rs485_frame_t response;
    rs485_status_t status = rs485_send_command(address, CMD_START, method, 0x0000,
                                                &response, DEFAULT_TIMEOUT_MS);

    if (status == RS485_OK) {
        uint16_t resp_data = (response.data_high << 8) | response.data_low;
        if (resp_data == 0xFFFF) {
            ESP_LOGI(TAG, "Experiment started successfully!");
        } else if (resp_data == 0x0000) {
            // 下位机DPV命令直接回发原始帧(data=0x0000)，这也是成功响应
            ESP_LOGI(TAG, "Experiment start accepted (device echoed command)");
        } else {
            ESP_LOGW(TAG, "Experiment start: unexpected response data=0x%04X", resp_data);
        }
    }

    return status;
}

/**
 * @brief 停止实验 (只发送，不等待响应)
 */
rs485_status_t rs485_stop_experiment(uint8_t address)
{
    ESP_LOGI(TAG, "Stop experiment: device %d", address);

    // 停止命令不需要等待响应
    rs485_status_t status = rs485_send_only(address, CMD_STOP, 0x00, 0x0000);

    if (status == RS485_OK) {
        ESP_LOGI(TAG, "Stop command sent!");
    }

    return status;
}

/**
 * @brief 采集数据
 */
rs485_status_t rs485_collect_data(uint8_t address, collect_status_t *status_out, uint16_t *data)
{
    rs485_frame_t response;
    rs485_status_t status = rs485_send_command(address, CMD_COLLECT, 0x00, 0x0000,
                                                &response, DEFAULT_TIMEOUT_MS);

    if (status == RS485_OK) {
        if (status_out != NULL) {
            *status_out = (collect_status_t)response.service2;
        }
        if (data != NULL) {
            *data = (response.data_high << 8) | response.data_low;
        }

        // 打印采集状态
        switch (response.service2) {
            case COLLECT_DATA_READY:
                if (data != NULL) {
                    ESP_LOGI(TAG, "Collect data: status=0x%02X data=0x%04X",
                             response.service2, *data);
                    ESP_LOGD(TAG, "Data ready: 0x%04X", *data);
                } else {
                    ESP_LOGI(TAG, "Collect data: status=0x%02X", response.service2);
                    ESP_LOGD(TAG, "Data ready");
                }
                break;
            case COLLECT_NO_DATA:
                ESP_LOGD(TAG, "No data available");
                break;
            case COLLECT_FINISHED:
                ESP_LOGI(TAG, "Experiment finished");
                break;
        }
    }

    return status;
}

/**
 * @brief 设置DAC输出 (只发送，不等待响应)
 */
rs485_status_t rs485_set_dac(uint8_t address, uint16_t dac_value)
{
    ESP_LOGI(TAG, "Set DAC: device %d, value 0x%04X", address, dac_value);

    // DAC写入命令不需要等待响应
    return rs485_send_only(address, CMD_DAC8501_WRITE, 0x00, dac_value);
}

/**
 * @brief 读取ADC值
 */
rs485_status_t rs485_read_adc(uint8_t address, uint16_t *adc_value)
{
    rs485_frame_t response;
    rs485_status_t status = rs485_send_command(address, CMD_AD7683_READ, 0x00, 0x0000,
                                                &response, DEFAULT_TIMEOUT_MS);

    if (status == RS485_OK && adc_value != NULL) {
        *adc_value = (response.data_high << 8) | response.data_low;
        ESP_LOGI(TAG, "ADC value: 0x%04X", *adc_value);
    }

    return status;
}

/**
 * @brief 设置灵敏度档位
 */
rs485_status_t rs485_set_sensitivity(uint8_t address, uint8_t level)
{
    if (level > 7) {
        ESP_LOGE(TAG, "Invalid sensitivity level: %d (max 7)", level);
        return RS485_ERR_INVALID_RESPONSE;
    }

    ESP_LOGI(TAG, "Set sensitivity: device %d, level %d", address, level);

    rs485_frame_t response;
    return rs485_send_command(address, CMD_SENSITIVITY, 0x00, level,
                              &response, DEFAULT_TIMEOUT_MS);
}

/**
 * @brief 设置恒电位/恒电流模式 (等待ACK并校验)
 */
rs485_status_t rs485_set_potentiostat_mode(uint8_t address, bool galvanostatic)
{
    uint16_t expected = galvanostatic ? 0xFFFF : 0x0000;
    ESP_LOGI(TAG, "Set potentiostat mode: device %d, %s (0x%04X)",
             address, galvanostatic ? "Current" : "Potential", expected);

    rs485_frame_t response;
    rs485_status_t status = rs485_send_command(address, CMD_POTENTIO_MODE, 0x00, expected,
                                               &response, DEFAULT_TIMEOUT_MS);
    if (status != RS485_OK) {
        return status;
    }

    uint16_t resp_data = (response.data_high << 8) | response.data_low;
    if (response.service1 != CMD_POTENTIO_MODE || resp_data != expected) {
        ESP_LOGW(TAG, "Potentiostat mode ACK mismatch: service1=0x%02X data=0x%04X expected=0x%04X",
                 response.service1, resp_data, expected);
        return RS485_ERR_INVALID_RESPONSE;
    }

    ESP_LOGI(TAG, "Potentiostat mode applied.");
    return RS485_OK;
}

/**
 * @brief 测试信号发送（用于万用表/示波器检测）
 */
void rs485_test_signal(int count, int interval_ms)
{
    if (!rs485_initialized) {
        ESP_LOGE(TAG, "RS485 not initialized");
        return;
    }

    ESP_LOGI(TAG, "=== RS485 Signal Test ===");
    ESP_LOGI(TAG, "TX=GPIO%d, Baud=%d", RS485_TX_PIN, RS485_BAUD_RATE);

    // 先做GPIO翻转测试 - 万用表一定能看到
    ESP_LOGI(TAG, "Step 1: GPIO toggle test (5 times, 500ms each)");
    ESP_LOGI(TAG, "Multimeter should show: 3.3V -> 0V -> 3.3V ...");

    // 临时将TX设为普通GPIO来测试
    gpio_reset_pin(RS485_TX_PIN);
    gpio_set_direction(RS485_TX_PIN, GPIO_MODE_OUTPUT);

    for (int i = 0; i < 5; i++) {
        gpio_set_level(RS485_TX_PIN, 1);
        ESP_LOGI(TAG, "GPIO%d = HIGH (3.3V)", RS485_TX_PIN);
        vTaskDelay(pdMS_TO_TICKS(500));

        gpio_set_level(RS485_TX_PIN, 0);
        ESP_LOGI(TAG, "GPIO%d = LOW (0V)", RS485_TX_PIN);
        vTaskDelay(pdMS_TO_TICKS(500));
    }

    // 恢复为UART TX功能
    ESP_LOGI(TAG, "Step 2: Restore UART and send data...");
    uart_set_pin(RS485_UART_NUM, RS485_TX_PIN, RS485_RX_PIN,
                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);

    ESP_LOGI(TAG, "Sending test pattern...");

    // 发送大量0x00字节，产生持续低电平，万用表应该能看到电压下降
    uint8_t test_buf[64];
    memset(test_buf, 0x00, sizeof(test_buf));  // 全0会产生低电平

    int sent = 0;
    while (count == 0 || sent < count) {
        // 方法1: 发送全0数据块（产生低电平）
        uart_write_bytes(RS485_UART_NUM, (const char *)test_buf, sizeof(test_buf));
        uart_wait_tx_done(RS485_UART_NUM, pdMS_TO_TICKS(100));

        // 方法2: 也发送正常帧
        rs485_send_only(1, CMD_HANDSHAKE, 0x00, 0x0000);
        sent++;

        if (sent % 10 == 0) {
            ESP_LOGI(TAG, "Sent %d rounds... (TX should toggle)", sent);
        }

        vTaskDelay(pdMS_TO_TICKS(interval_ms));
    }

    ESP_LOGI(TAG, "Test complete, sent %d rounds", sent);
}

/* ========================================================================
 * Echo 测试模式 - 完全参考官方 02_RS485_Test 示例
 * ======================================================================== */

#define ECHO_BUF_SIZE 1024

static TaskHandle_t echo_task_handle = NULL;
static volatile bool echo_running = false;

/**
 * @brief Echo任务 - 接收数据并回发
 */
static void echo_task(void *arg)
{
    ESP_LOGI(TAG, "========================================");
    ESP_LOGI(TAG, "=== RS485 Echo Test Started ===");
    ESP_LOGI(TAG, "TX=GPIO%d, RX=GPIO%d, Baud=%d", RS485_TX_PIN, RS485_RX_PIN, RS485_BAUD_RATE);
    ESP_LOGI(TAG, "Send data via serial, will echo back");
    ESP_LOGI(TAG, "========================================");

    // 分配接收缓冲区
    uint8_t *data = (uint8_t *)malloc(ECHO_BUF_SIZE);
    if (data == NULL) {
        ESP_LOGE(TAG, "Failed to allocate echo buffer");
        echo_running = false;
        vTaskDelete(NULL);
        return;
    }

    while (echo_running) {
        // 读取数据 (20ms超时)
        int len = uart_read_bytes(RS485_UART_NUM, data, ECHO_BUF_SIZE - 1, 20 / portTICK_PERIOD_MS);

        // 如果收到数据，回发
        if (len > 0) {
            uart_write_bytes(RS485_UART_NUM, (const char *)data, len);
            uart_wait_tx_done(RS485_UART_NUM, pdMS_TO_TICKS(100));

            data[len] = '\0';
            ESP_LOGI(TAG, "Echo %d bytes: %s", len, (char *)data);

            // 同时打印十六进制
            char hex_str[256] = {0};
            int hex_pos = 0;
            for (int i = 0; i < len && hex_pos < 250; i++) {
                hex_pos += snprintf(hex_str + hex_pos, 256 - hex_pos, "%02X ", data[i]);
            }
            ESP_LOGI(TAG, "HEX: %s", hex_str);
        }
    }

    free(data);
    ESP_LOGI(TAG, "Echo task stopped");
    echo_task_handle = NULL;
    vTaskDelete(NULL);
}

/**
 * @brief 启动Echo测试模式
 */
void rs485_start_echo_test(void)
{
    if (echo_running) {
        ESP_LOGW(TAG, "Echo test already running");
        return;
    }

    if (!rs485_initialized) {
        ESP_LOGE(TAG, "RS485 not initialized, initializing now...");
        if (rs485_init() != ESP_OK) {
            ESP_LOGE(TAG, "RS485 init failed!");
            return;
        }
    }

    echo_running = true;
    xTaskCreate(echo_task, "rs485_echo", 4096, NULL, 10, &echo_task_handle);
}

/**
 * @brief 停止Echo测试模式
 */
void rs485_stop_echo_test(void)
{
    if (!echo_running) {
        ESP_LOGW(TAG, "Echo test not running");
        return;
    }

    ESP_LOGI(TAG, "Stopping echo test...");
    echo_running = false;

    // 等待任务结束
    vTaskDelay(pdMS_TO_TICKS(100));
}

/**
 * @brief 检查Echo测试是否正在运行
 */
bool rs485_is_echo_running(void)
{
    return echo_running;
}

/* ========================================================================
 * DPV参数设置函数
 * ======================================================================== */

// DAC校准参数 (基于Pico脚本实测值)
#define DAC_ZERO_CODE   31983.0f    // 0V对应的DAC代码
#define DAC_SLOPE       9.421f      // mV到DAC代码的斜率

// 电压校准(NVS)参数
#define VOLT_CAL_NAMESPACE "volt_cal"
#define VOLT_CAL_KEY       "v1"
#define VOLT_CAL_MAGIC     0x5643414CUL  // 'VCAL'
#define VOLT_CAL_VERSION   1

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;
    float gain;
    float offset_mv;
    uint8_t enabled;
    uint8_t pad[3];
} voltage_cal_blob_t;

static rs485_voltage_calibration_t g_voltage_cal = {
    .gain = 1.0f,
    .offset_mv = 0.0f,
    .enabled = false
};

/**
 * @brief 电压转换为DAC代码 (基于硬件校准)
 *
 * 公式: code = DAC_ZERO_CODE - (voltage_mv * DAC_SLOPE)
 * 这是基于实测校准的转换，用于设置实际电位
 */
uint16_t voltage_to_dac_code(int16_t voltage_mv)
{
    float corrected_mv = (float)voltage_mv;
    if (g_voltage_cal.enabled && g_voltage_cal.gain > 0.0001f) {
        corrected_mv = (corrected_mv - g_voltage_cal.offset_mv) / g_voltage_cal.gain;
    }

    // 限制范围 (±3.3V)
    if (corrected_mv > 3300.0f) corrected_mv = 3300.0f;
    if (corrected_mv < -3300.0f) corrected_mv = -3300.0f;

    float val = corrected_mv * DAC_SLOPE;
    int32_t code = (int32_t)(DAC_ZERO_CODE - val + 0.5f);  // 四舍五入

    if (code < 0) code = 0;
    if (code > 0xFFFF) code = 0xFFFF;

    return (uint16_t)code;
}

/**
 * @brief 相对电压差转换为DAC增量代码 (mV -> DAC delta)
 */
uint16_t delta_mv_to_dac_code(int16_t delta_mv)
{
    float slope = DAC_SLOPE;
    if (g_voltage_cal.enabled && g_voltage_cal.gain > 0.0001f) {
        slope = DAC_SLOPE / g_voltage_cal.gain;
    }

    float val = fabsf((float)delta_mv) * slope;
    uint32_t code = (uint32_t)(val + 0.5f);
    if (code > 0xFFFF) code = 0xFFFF;
    return (uint16_t)code;
}

bool rs485_compute_voltage_calibration(float set1_mv, float meas1_mv,
                                        float set2_mv, float meas2_mv,
                                        float *gain_out, float *offset_out)
{
    float denom = set1_mv - set2_mv;
    if (fabsf(denom) < 1.0f) {
        return false;
    }

    float gain = (meas1_mv - meas2_mv) / denom;
    if (gain_out != NULL) {
        *gain_out = gain;
    }
    if (offset_out != NULL) {
        *offset_out = meas1_mv - gain * set1_mv;
    }
    return true;
}

void rs485_set_voltage_calibration(float gain, float offset_mv, bool enabled)
{
    if (!isfinite(gain) || fabsf(gain) < 0.0001f) {
        ESP_LOGW(TAG, "Invalid calibration gain %.6f, reset to default", gain);
        g_voltage_cal.gain = 1.0f;
        g_voltage_cal.offset_mv = 0.0f;
        g_voltage_cal.enabled = false;
        return;
    }

    if (!isfinite(offset_mv)) {
        offset_mv = 0.0f;
    }

    // 保护：异常校准参数会把电位输出拉到满量程，直接禁用校准
    if (gain < 0.5f || gain > 1.5f || fabsf(offset_mv) > 500.0f) {
        ESP_LOGW(TAG, "Calibration out of range (gain=%.6f, offset=%.2fmV), disabled", gain, offset_mv);
        g_voltage_cal.gain = 1.0f;
        g_voltage_cal.offset_mv = 0.0f;
        g_voltage_cal.enabled = false;
        return;
    }

    g_voltage_cal.gain = gain;
    g_voltage_cal.offset_mv = offset_mv;
    g_voltage_cal.enabled = enabled;
}

void rs485_get_voltage_calibration(rs485_voltage_calibration_t *out)
{
    if (out != NULL) {
        *out = g_voltage_cal;
    }
}

bool rs485_load_voltage_calibration(void)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(VOLT_CAL_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return false;
    }

    voltage_cal_blob_t blob = {0};
    size_t len = sizeof(blob);
    err = nvs_get_blob(handle, VOLT_CAL_KEY, &blob, &len);
    nvs_close(handle);

    if (err != ESP_OK || len != sizeof(blob) || blob.magic != VOLT_CAL_MAGIC || blob.version != VOLT_CAL_VERSION) {
        return false;
    }

    rs485_set_voltage_calibration(blob.gain, blob.offset_mv, blob.enabled != 0);
    ESP_LOGI(TAG, "Voltage calibration loaded: gain=%.6f, offset=%.2fmV, enabled=%d",
             g_voltage_cal.gain, g_voltage_cal.offset_mv, g_voltage_cal.enabled ? 1 : 0);
    return true;
}

bool rs485_save_voltage_calibration(void)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(VOLT_CAL_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "NVS open failed: %s", esp_err_to_name(err));
        return false;
    }

    voltage_cal_blob_t blob = {
        .magic = VOLT_CAL_MAGIC,
        .version = VOLT_CAL_VERSION,
        .reserved = 0,
        .gain = g_voltage_cal.gain,
        .offset_mv = g_voltage_cal.offset_mv,
        .enabled = g_voltage_cal.enabled ? 1 : 0,
        .pad = {0, 0, 0}
    };

    err = nvs_set_blob(handle, VOLT_CAL_KEY, &blob, sizeof(blob));
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "NVS save failed: %s", esp_err_to_name(err));
        return false;
    }

    ESP_LOGI(TAG, "Voltage calibration saved: gain=%.6f, offset=%.2fmV, enabled=%d",
             g_voltage_cal.gain, g_voltage_cal.offset_mv, g_voltage_cal.enabled ? 1 : 0);
    return true;
}

/**
 * @brief 相对电压差转换为协议值
 *
 * 用于电位增量、脉冲幅度等相对值 (单位0.1mV，始终为正)
 */
uint16_t delta_mv_to_protocol(int16_t delta_mv)
{
    int32_t val_01mv = (int32_t)fabsf((float)delta_mv) * 10;
    if (val_01mv > 0x7FFF) {
        val_01mv = 0x7FFF;
    }
    return (uint16_t)val_01mv;
}

/**
 * @brief 电压值转换为协议数据 (mV -> 0.1mV编码)
 *
 * 协议规定: 电位单位为0.1mV，编码为"符号位+幅值"
 * 正电压: 0x0000 + (mV * 10)
 * 负电压: 0x8000 + (|mV| * 10)
 *
 * 例如:
 *   +100mV -> 1000 (0x03E8)
 *   -100mV -> 0x8000 + 1000 = 0x83E8
 *   -10mV  -> 0x8000 + 100  = 0x8064
 *   0V -> 0 (0x0000)
 */
uint16_t voltage_to_protocol(int16_t voltage_mv)
{
    int32_t value_01mv = (int32_t)voltage_mv * 10;
    if (value_01mv >= 0) {
        if (value_01mv > 0x7FFF) {
            value_01mv = 0x7FFF;
        }
        return (uint16_t)value_01mv;
    }

    value_01mv = -value_01mv;
    if (value_01mv > 0x7FFF) {
        value_01mv = 0x7FFF;
    }
    return (uint16_t)(0x8000 | (uint16_t)value_01mv);
}

/**
 * @brief 协议数据转换为电压值 (0.1mV编码 -> mV)
 */
int16_t protocol_to_voltage(uint16_t protocol_value)
{
    bool negative = (protocol_value & 0x8000) != 0;
    int16_t magnitude_01mv = (int16_t)(protocol_value & 0x7FFF);
    int16_t mv = magnitude_01mv / 10;
    return negative ? (int16_t)(-mv) : mv;
}

/**
 * @brief 初始化DPV实验模式
 *
 * 发送 0x05 / 0x81 初始化命令，必须在设置参数前调用
 */
rs485_status_t rs485_init_dpv(uint8_t address)
{
    ESP_LOGI(TAG, "Init DPV mode: device %d", address);

    rs485_frame_t response;
    rs485_status_t status = rs485_send_command(address, CMD_PARAM_INIT, CMD_DPV, 0x0000,
                                                &response, DEFAULT_TIMEOUT_MS);

    if (status == RS485_OK) {
        ESP_LOGI(TAG, "DPV mode initialized!");
    } else {
        ESP_LOGE(TAG, "DPV init failed: %d", status);
    }

    return status;
}

/**
 * @brief 设置DPV参数 (等待ACK确认)
 *
 * DPV参数使用服务类型1=0x81，服务类型2为参数ID
 * 必须等待应答确认参数已设置
 */
rs485_status_t rs485_set_dpv_param(uint8_t address, uint8_t param_id, uint16_t value)
{
    ESP_LOGI(TAG, "Set DPV param: addr=%d, param=0x%02X, value=0x%04X (%d)",
             address, param_id, value, value);

    // 发送并等待ACK确认
    rs485_frame_t response;
    rs485_status_t status = rs485_send_command(address, CMD_DPV, param_id, value,
                                                &response, DEFAULT_TIMEOUT_MS);

    if (status != RS485_OK) {
        ESP_LOGW(TAG, "DPV param 0x%02X set failed: %d", param_id, status);
    }

    return status;
}

/**
 * @brief 初始化i-t实验模式
 *
 * 发送 0x05 / 0x82 初始化命令，必须在设置参数前调用
 */
rs485_status_t rs485_init_it(uint8_t address)
{
    ESP_LOGI(TAG, "Init i-t mode: device %d", address);

    rs485_frame_t response;
    rs485_status_t status = rs485_send_command(address, CMD_PARAM_INIT, CMD_IT_CURVE, 0x0000,
                                                &response, DEFAULT_TIMEOUT_MS);

    if (status == RS485_OK) {
        ESP_LOGI(TAG, "i-t mode initialized!");
    } else {
        ESP_LOGE(TAG, "i-t init failed: %d", status);
    }

    return status;
}

/**
 * @brief 设置i-t参数 (等待ACK确认)
 *
 * i-t参数使用服务类型1=0x82，服务类型2为参数ID
 */
rs485_status_t rs485_set_it_param(uint8_t address, uint8_t param_id, uint16_t value)
{
    ESP_LOGI(TAG, "Set i-t param: addr=%d, param=0x%02X, value=0x%04X (%d)",
             address, param_id, value, value);

    rs485_frame_t response;
    rs485_status_t status = rs485_send_command(address, CMD_IT_CURVE, param_id, value,
                                                &response, DEFAULT_TIMEOUT_MS);

    if (status != RS485_OK) {
        ESP_LOGW(TAG, "i-t param 0x%02X set failed: %d", param_id, status);
    }

    return status;
}

/**
 * @brief 初始化LSV实验模式
 *
 * 发送 0x05 / 0x80 初始化命令，必须在设置参数前调用
 */
rs485_status_t rs485_init_lsv(uint8_t address)
{
    ESP_LOGI(TAG, "Init LSV mode: device %d", address);

    rs485_frame_t response;
    rs485_status_t status = rs485_send_command(address, CMD_PARAM_INIT, CMD_LSV, 0x0000,
                                                &response, DEFAULT_TIMEOUT_MS);

    if (status == RS485_OK) {
        ESP_LOGI(TAG, "LSV mode initialized!");
    } else {
        ESP_LOGE(TAG, "LSV init failed: %d", status);
    }

    return status;
}

/**
 * @brief 设置LSV参数 (等待ACK确认)
 *
 * LSV参数使用服务类型1=0x80，服务类型2为参数ID
 */
rs485_status_t rs485_set_lsv_param(uint8_t address, uint8_t param_id, uint16_t value)
{
    ESP_LOGI(TAG, "Set LSV param: addr=%d, param=0x%02X, value=0x%04X (%d)",
             address, param_id, value, value);

    rs485_frame_t response;
    rs485_status_t status = rs485_send_command(address, CMD_LSV, param_id, value,
                                                &response, DEFAULT_TIMEOUT_MS);

    if (status != RS485_OK) {
        ESP_LOGW(TAG, "LSV param 0x%02X set failed: %d", param_id, status);
    }

    return status;
}
