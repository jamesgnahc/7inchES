# 🎨 电化学UI框架集成指南

## ✅ 已完成的集成工作

### 1. UI框架文件复制
已将完整的UI框架复制到 `08_lvgl_Porting/main/ui/` 目录：
- ✅ ui_common.c/h - 核心框架
- ✅ ui_main_menu.c/h - 主菜单界面
- ✅ ui_params.c/h - 参数输入界面
- ✅ ui_experiment.c/h - 实验运行界面
- ✅ ui_result.c/h - 结果显示界面

### 2. 编译配置更新
已修改 [CMakeLists.txt](main/CMakeLists.txt)，添加了所有UI源文件到编译列表。

### 3. 主程序集成
已修改 [main.c](main/main.c)：
- 添加了UI框架头文件引用
- 将 `lv_demo_widgets()` 替换为 `ui_init()`
- 保留了demo代码供测试使用（已注释）

## 🚀 编译和运行

### 步骤 1: 进入项目目录
```bash
cd 08_lvgl_Porting
```

### 步骤 2: 激活ESP-IDF环境
**Windows PowerShell**:
```powershell
. $env:IDF_PATH\export.ps1
```

**Windows CMD**:
```cmd
%IDF_PATH%\export.bat
```

**Linux/Mac**:
```bash
. $IDF_PATH/export.sh
```

### 步骤 3: 编译项目
```bash
idf.py build
```

### 步骤 4: 烧录到开发板
```bash
idf.py -p COMx flash monitor
```
*将 `COMx` 替换为你的实际端口号*

## 📊 预期效果

### 启动后应该看到：

#### 串口输出：
```
I (xxx) example: Install RGB LCD panel driver
I (xxx) example: Initializing electrochemical UI framework
I (xxx) ui_common: UI system initialized
I (xxx) ui_main_menu: Main menu created
I (xxx) example: UI framework initialized successfully!
```

#### 屏幕显示：
- 主菜单界面，显示"电化学工作站"标题
- 4个实验类型选择按钮（DPV、CV、LSV、IT）
- 底部信息栏

#### 触摸交互：
- 点击"DPV"按钮 → 进入参数输入界面
- 点击"返回"按钮 → 返回主菜单
- 触摸应该流畅响应

## ⚠️ 可能遇到的问题

### 问题 1: 中文字符显示为方块或乱码

**原因**：LVGL默认字体不支持中文

**解决方案 A - 使用英文界面（临时方案）**：
修改UI框架中的中文文本为英文：
- 在 [ui_main_menu.c](main/ui/ui_main_menu.c) 中将标题改为 "Electrochemical Workstation"
- 将按钮文字改为英文（DPV已经是英文）

**解决方案 B - 添加中文字体（推荐）**：
1. 使用LVGL字体转换工具生成中文字体：https://lvgl.io/tools/fontconverter
2. 需要包含的中文字符：电化学工作站、差分脉冲伏安法、循环伏安法、线性扫描、时间电流、开始、停止、返回、参数设置等
3. 将生成的字体文件添加到项目中
4. 在UI代码中引用新字体

**解决方案 C - 使用图标代替文字**：
使用LVGL的符号字体（LV_SYMBOL）代替部分中文文字。

### 问题 2: 内存不足编译失败

**错误信息**：
```
region `iram0_0_seg' overflowed
region `dram0_0_seg' overflowed
```

**解决方案**：
1. 确保PSRAM已启用（sdkconfig.defaults中已配置）
2. 减少LVGL缓冲区大小
3. 在menuconfig中调整内存分配

### 问题 3: UI界面不显示

**可能原因**：
1. LVGL初始化失败
2. 屏幕驱动未正确初始化

**调试步骤**：
```c
// 在main.c中添加调试代码
ESP_LOGI(TAG, "Before ui_init");
bool result = ui_init();
ESP_LOGI(TAG, "ui_init returned: %d", result);
```

### 问题 4: 触摸不响应

**可能原因**：
- 触摸驱动初始化失败
- LVGL输入设备未正确配置

**验证**：
先恢复lv_demo_widgets()测试触摸是否正常工作。

## 🔧 快速测试方案

### 方案 1: 测试基础LVGL（验证硬件）
在 [main.c](main/main.c:16) 中注释掉UI初始化，恢复demo：
```c
if (lvgl_port_lock(-1)) {
    // ui_init();  // 注释掉UI
    lv_demo_widgets();  // 使用demo测试
    lvgl_port_unlock();
}
```

### 方案 2: 混合测试（验证UI兼容性）
保持UI初始化，观察是否有错误日志。

## 📝 下一步开发建议

### 1. 实现实验控制回调
在 [main.c](main/main.c) 中添加实验控制函数：
```c
// 开始实验回调
static bool start_experiment_callback(const dpv_params_t *params) {
    ESP_LOGI(TAG, "Start experiment called");
    ESP_LOGI(TAG, "Enrich: %d mV for %d s", params->enrich_mv, params->enrich_time_s);
    ESP_LOGI(TAG, "Scan: %d to %d mV, step %d mV",
             params->start_mv, params->end_mv, params->step_mv);

    // TODO: 发送RS485命令到下位机

    return true;
}

// 停止实验回调
static void stop_experiment_callback(void) {
    ESP_LOGI(TAG, "Stop experiment called");
    // TODO: 发送停止命令
}

// 在ui_init()之后注册回调
void app_main() {
    // ... 初始化代码 ...

    if (lvgl_port_lock(-1)) {
        if (ui_init()) {
            // 注册实验控制回调
            ui_set_experiment_callbacks(start_experiment_callback,
                                       stop_experiment_callback);
            ESP_LOGI(TAG, "UI framework initialized successfully!");
        }
        lvgl_port_unlock();
    }
}
```

### 2. 实现RS485通信
参考主项目中的通信协议文档：
- [backup/reference_code/communication.txt](../backup/reference_code/communication.txt)
- [backup/reference_code/DPV_exp.py](../backup/reference_code/DPV_exp.py)

### 3. 数据更新测试
在实验运行时调用UI更新接口：
```c
// 模拟实验数据
void simulate_experiment_data(void) {
    ui_update_experiment_state(EXP_STATE_RUNNING);

    for (int i = 0; i < 100; i++) {
        int16_t potential = -500 + i * 10;  // -500mV 到 500mV
        float current = sin(i * 0.1) * 100;  // 模拟电流

        ui_add_data_point(potential, current);
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    ui_update_experiment_state(EXP_STATE_COMPLETED);
}
```

## 📚 参考文档

- **UI框架使用说明**: [main/ui/README_UI.md](main/ui/README_UI.md)
- **原项目文档**: [../README.md](../README.md)
- **LVGL文档**: https://docs.lvgl.io/
- **ESP-IDF文档**: https://docs.espressif.com/projects/esp-idf/

## 🎯 当前状态总结

| 项目 | 状态 | 说明 |
|------|------|------|
| UI框架集成 | ✅ 完成 | 所有文件已复制并配置 |
| 编译配置 | ✅ 完成 | CMakeLists.txt已更新 |
| 主程序集成 | ✅ 完成 | main.c已修改 |
| 硬件驱动 | ✅ 可用 | 使用08_lvgl_Porting的现成驱动 |
| 中文字体 | ⚠️ 待处理 | 需要添加中文字体支持 |
| 实验控制 | ⏳ 待实现 | 需要实现RS485通信和回调 |

## 💡 提示

1. **先测试硬件**：确保lv_demo_widgets()可以正常运行
2. **逐步验证**：UI框架初始化成功后，再实现实验控制
3. **调试日志**：使用ESP_LOGI查看初始化和运行状态
4. **分步开发**：先让UI显示出来，再处理中文字体，最后实现完整功能

---

**如有问题，请检查串口输出的错误信息！**

Good luck! 🚀
