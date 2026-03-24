/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */

#include "waveshare_rgb_lcd_port.h"
#include "ui/ui_common.h"
#include "comm/rs485_comm.h"
#include "nvs_flash.h"

void app_main()
{
    waveshare_esp32_s3_rgb_lcd_init(); // Initialize the Waveshare ESP32-S3 RGB LCD 
    // wavesahre_rgb_lcd_bl_on();  //Turn on the screen backlight 
    // wavesahre_rgb_lcd_bl_off(); //Turn off the screen backlight 

    // 初始化NVS（用于保存校准参数）
    esp_err_t nvs_ret = nvs_flash_init();
    if (nvs_ret == ESP_ERR_NVS_NO_FREE_PAGES || nvs_ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_ret = nvs_flash_init();
    }
    if (nvs_ret != ESP_OK) {
        ESP_LOGW(TAG, "NVS init failed: %s", esp_err_to_name(nvs_ret));
    }
    
    // 初始化RS485通讯
    ESP_LOGI(TAG, "========================================");
    ESP_LOGI(TAG, "Initializing RS485 communication");
    ESP_LOGI(TAG, "TX=GPIO16, RX=GPIO15, Baud=19200");
    ESP_LOGI(TAG, "========================================");

    if (rs485_init() == ESP_OK) {
        ESP_LOGI(TAG, "RS485 initialized successfully!");
        ESP_LOGI(TAG, "Use 'RS485 Test' button to start echo test");
    } else {
        ESP_LOGE(TAG, "RS485 initialization failed!");
    }

    // 读取电压校准参数
    if (nvs_ret == ESP_OK) {
        rs485_load_voltage_calibration();
    }

    ESP_LOGI(TAG, "Initializing electrochemical UI framework");
    // Lock the mutex due to the LVGL APIs are not thread-safe
    if (lvgl_port_lock(-1)) {
        // Initialize the electrochemical workstation UI
        if (ui_init()) {
            ESP_LOGI(TAG, "UI framework initialized successfully!");
        } else {
            ESP_LOGE(TAG, "Failed to initialize UI framework");
        }

        // Uncomment to test LVGL demos:
        // lv_demo_widgets();
        // lv_demo_stress();
        // lv_demo_benchmark();
        // lv_demo_music();

        // Release the mutex
        lvgl_port_unlock();
    }
}
