/**
 * @file ui_demo.c
 * @brief UI框架使用示例
 *
 * 这个文件演示如何在你的主程序中集成和使用UI框架
 */

#include "ui_common.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "lvgl.h"

static const char *TAG = "UI_DEMO";

/* ========================================================================
 * 模拟实验回调函数 (你需要替换为真实的DPV实验代码)
 * ======================================================================== */

static TaskHandle_t experiment_task_handle = NULL;
static bool experiment_running = false;

/**
 * @brief 模拟DPV实验任务
 */
static void simulated_experiment_task(void *pvParameters)
{
    dpv_params_t *params = (dpv_params_t *)pvParameters;

    ESP_LOGI(TAG, "Experiment started");
    ESP_LOGI(TAG, "Parameters: Start=%d mV, End=%d mV, Step=%d mV",
             params->start_mv, params->end_mv, params->step_mv);

    // 模拟富集阶段
    if (params->enrich_time_s > 0) {
        ui_update_experiment_state(EXP_STATE_ENRICHING);
        for (int i = params->enrich_time_s; i > 0; i--) {
            if (!experiment_running) break;
            ui_update_countdown(i);
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }

    // 模拟扫描阶段
    ui_update_experiment_state(EXP_STATE_RUNNING);
    ui_update_countdown(0);

    int16_t current_mv = params->start_mv;
    int16_t direction = (params->end_mv > params->start_mv) ? 1 : -1;
    uint16_t point_index = 0;

    while (experiment_running) {
        // 检查是否到达终点
        if ((direction > 0 && current_mv > params->end_mv) ||
            (direction < 0 && current_mv < params->end_mv)) {
            break;
        }

        // 模拟测量电流 (这里用一个简单的数学函数模拟峰形)
        float normalized = (float)(current_mv - params->start_mv) /
                          (float)(params->end_mv - params->start_mv);
        float simulated_current = 20.0f * sinf(normalized * 3.14159f) +
                                 (float)(rand() % 100 - 50) / 100.0f;  // 加噪声

        // 添加数据点
        ui_add_data_point(current_mv, simulated_current);

        ESP_LOGI(TAG, "Point %u: %d mV, %.2f uA", point_index, current_mv, simulated_current);

        // 更新电位
        current_mv += direction * params->step_mv;
        point_index++;

        // 模拟测量延时
        vTaskDelay(pdMS_TO_TICKS(params->pulse_period_ms));
    }

    // 实验完成
    if (experiment_running) {
        ui_update_experiment_state(EXP_STATE_COMPLETED);
        ESP_LOGI(TAG, "Experiment completed successfully");
    } else {
        ESP_LOGI(TAG, "Experiment stopped by user");
    }

    experiment_running = false;
    experiment_task_handle = NULL;
    vTaskDelete(NULL);
}

/**
 * @brief 开始实验回调
 */
static bool start_experiment_callback(const dpv_params_t *params)
{
    if (experiment_running) {
        ESP_LOGW(TAG, "Experiment already running");
        return false;
    }

    // 创建实验任务
    experiment_running = true;

    // 复制参数 (因为params可能在栈上)
    static dpv_params_t params_copy;
    params_copy = *params;

    BaseType_t ret = xTaskCreate(
        simulated_experiment_task,
        "experiment_task",
        4096,
        &params_copy,
        5,
        &experiment_task_handle
    );

    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create experiment task");
        experiment_running = false;
        return false;
    }

    ESP_LOGI(TAG, "Experiment task created");
    return true;
}

/**
 * @brief 停止实验回调
 */
static void stop_experiment_callback(void)
{
    if (!experiment_running) {
        return;
    }

    ESP_LOGI(TAG, "Stopping experiment...");
    experiment_running = false;

    // 等待任务结束
    if (experiment_task_handle != NULL) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

/* ========================================================================
 * LVGL任务 (你应该已经有这个了)
 * ======================================================================== */

/**
 * @brief LVGL tick增加任务
 */
static void lv_tick_task(void *arg)
{
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(10));
        lv_tick_inc(10);
    }
}

/**
 * @brief LVGL任务处理器
 */
static void lvgl_task(void *arg)
{
    ESP_LOGI(TAG, "LVGL task started");

    while (1) {
        // 处理LVGL任务
        lv_task_handler();

        // 处理UI更新
        ui_task_handler();

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

/* ========================================================================
 * 主初始化函数
 * ======================================================================== */

/**
 * @brief 初始化UI系统
 *
 * 在你的app_main()中调用这个函数
 * 前提是LVGL和显示驱动已经初始化
 */
void electrochemical_ui_init(void)
{
    ESP_LOGI(TAG, "Initializing Electrochemical UI...");

    // 初始化UI框架
    if (!ui_init()) {
        ESP_LOGE(TAG, "Failed to initialize UI");
        return;
    }

    // 设置实验控制回调
    ui_set_experiment_callbacks(start_experiment_callback, stop_experiment_callback);

    // 创建LVGL tick任务
    xTaskCreate(lv_tick_task, "lv_tick", 2048, NULL, 4, NULL);

    // 创建LVGL处理任务
    xTaskCreate(lvgl_task, "lvgl", 8192, NULL, 5, NULL);

    ESP_LOGI(TAG, "UI initialized successfully");
}

/* ========================================================================
 * 集成示例
 * ======================================================================== */

/**
 * 在你的 app_main() 中这样使用:
 *
 * void app_main(void)
 * {
 *     // 1. 初始化LVGL
 *     lv_init();
 *
 *     // 2. 初始化你的显示驱动 (SPI屏幕等)
 *     lvgl_driver_init();
 *
 *     // 3. 初始化电化学UI
 *     electrochemical_ui_init();
 *
 *     // 4. 初始化RS485通信
 *     // rs485_init();
 *
 *     // 主循环或让FreeRTOS调度器接管
 * }
 */
