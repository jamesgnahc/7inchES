# 电化学工作站 UI 框架文档

## 📋 概述

这是一个基于 LVGL v8 的电化学工作站用户界面框架，专为 ESP32-S3 + SPI 屏幕设计。支持 DPV（差分脉冲伏安法）等电化学实验的参数设置、实时曲线显示和结果分析。

## 🏗️ 架构设计

### 界面层次结构

```
主菜单 (Main Menu)
    ↓ 选择实验类型
参数设置 (Parameters Input)
    ↓ 设置完成，点击开始
实验运行 (Experiment Running)
    - 显示进度、倒计时
    - 实时曲线绘制
    ↓ 实验完成
结果显示 (Results)
    - 完整曲线
    - 峰值分析
    - 数据导出
```

### 文件结构

```
main/ui/
├── ui_common.h/c           # 公共定义、上下文管理、工具函数
├── ui_main_menu.h/c        # 主菜单界面
├── ui_params.h/c           # 参数输入界面
├── ui_experiment.h/c       # 实验运行界面
├── ui_result.h/c           # 结果显示界面
├── ui_demo.c               # 使用示例和集成代码
└── README_UI.md            # 本文档
```

## 🚀 快速开始

### 1. 前置条件

确保你的项目已经配置好:
- ✅ LVGL v8 库
- ✅ SPI 屏幕驱动
- ✅ FreeRTOS

### 2. 集成步骤

#### 步骤 1: 添加文件到 CMakeLists.txt

编辑 `main/CMakeLists.txt`:

```cmake
idf_component_register(
    SRCS
        "hello_world_main.c"
        "ui/ui_common.c"
        "ui/ui_main_menu.c"
        "ui/ui_params.c"
        "ui/ui_experiment.c"
        "ui/ui_result.c"
        "ui/ui_demo.c"
    INCLUDE_DIRS
        "."
        "ui"
    REQUIRES
        lvgl
        driver
)
```

#### 步骤 2: 在 app_main() 中初始化

```c
#include "ui/ui_common.h"
#include "ui/ui_demo.c"  // 包含初始化函数

void app_main(void)
{
    // 1. 初始化 LVGL
    lv_init();

    // 2. 初始化显示驱动
    lvgl_driver_init();  // 你的LVGL驱动初始化函数

    // 3. 初始化电化学UI
    electrochemical_ui_init();

    // 4. 其他初始化 (RS485等)
    // ...
}
```

#### 步骤 3: 连接真实的实验控制代码

在 `ui_demo.c` 中，将模拟的实验函数替换为真实的 DPV 实验代码:

```c
static bool start_experiment_callback(const dpv_params_t *params)
{
    // 替换为真实的实验启动代码
    // 例如: dpv_experiment_start(params);
    return true;
}

static void stop_experiment_callback(void)
{
    // 替换为真实的实验停止代码
    // 例如: dpv_experiment_stop();
}
```

### 3. 在实验代码中更新UI

在你的 DPV 实验主循环中调用 UI 更新函数:

```c
void dpv_experiment_loop(void)
{
    // 富集阶段
    ui_update_experiment_state(EXP_STATE_ENRICHING);
    for (int i = enrich_time; i > 0; i--) {
        ui_update_countdown(i);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    // 扫描阶段
    ui_update_experiment_state(EXP_STATE_RUNNING);
    ui_update_countdown(0);

    for (int i = 0; i < total_points; i++) {
        // 测量数据
        float current = measure_current();
        int16_t potential = calculate_potential(i);

        // 更新UI
        ui_add_data_point(potential, current);

        vTaskDelay(pdMS_TO_TICKS(pulse_period_ms));
    }

    // 完成
    ui_update_experiment_state(EXP_STATE_COMPLETED);
}
```

## 📚 API 参考

### 初始化函数

```c
bool ui_init(void);
```
初始化 UI 系统，创建所有界面。

### 界面切换

```c
void ui_switch_screen(ui_screen_t screen);
```
切换到指定界面。

**参数:**
- `UI_SCREEN_MAIN_MENU` - 主菜单
- `UI_SCREEN_DPV_PARAMS` - 参数输入
- `UI_SCREEN_EXPERIMENT_RUN` - 实验运行
- `UI_SCREEN_RESULT_DISPLAY` - 结果显示

### 实验控制回调

```c
void ui_set_experiment_callbacks(
    ui_start_experiment_cb_t start_cb,
    ui_stop_experiment_cb_t stop_cb
);
```
设置实验开始和停止的回调函数。

### 数据更新接口

#### 添加数据点
```c
void ui_add_data_point(int16_t potential_mv, float current_ua);
void ui_add_data_point_debug(int16_t potential_mv, float current_ua, uint16_t raw_adc, float signal_mV);
```
添加一个新的数据点到实验数据中，并更新曲线显示。

**参数:**
- `potential_mv` - 电位 (毫伏)
- `current_ua` - 电流 (微安)
- `raw_adc` - ADC原始值 (16位, 调试)
- `signal_mV` - 信号电压 (mV, 调试)

#### 更新实验状态
```c
void ui_update_experiment_state(experiment_state_t state);
```
更新实验状态显示。

**状态值:**
- `EXP_STATE_IDLE` - 空闲
- `EXP_STATE_ENRICHING` - 富集中
- `EXP_STATE_RUNNING` - 扫描中
- `EXP_STATE_COMPLETED` - 已完成
- `EXP_STATE_ERROR` - 错误

#### 更新倒计时
```c
void ui_update_countdown(uint16_t seconds);
```
更新倒计时显示（用于富集阶段）。

#### 清空数据
```c
void ui_clear_experiment_data(void);
```
清空当前的实验数据。

### 获取上下文

```c
ui_context_t* ui_get_context(void);
```
获取 UI 全局上下文，可以访问当前参数和数据。

## 🎨 界面说明

### 1. 主菜单界面

显示可选的实验方法:
- 差分脉冲伏安法 (DPV)
- 循环伏安法 (CV)
- 线性扫描伏安法 (LSV)
- 时间-电流曲线 (i-t)

### 2. 参数输入界面

DPV 参数设置:
- **起始电位** (mV): 扫描起点
- **终止电位** (mV): 扫描终点
- **电位步进** (mV): 每步电位增量
- **富集电位** (mV): 富集阶段的电位
- **富集时间** (s): 富集持续时间
- **脉冲幅度** (mV): 脉冲电位幅度
- **灵敏度**: 电流测量灵敏度档位

### 3. 实验运行界面

实时显示:
- ✅ 实验状态 (富集中/扫描中)
- ✅ 倒计时 (富集阶段)
- ✅ 进度条 (当前点数/总点数)
- ✅ 实时电流-电位曲线
- ✅ 停止按钮

### 4. 结果显示界面

显示:
- 📊 完整的电流-电位曲线
- 📈 峰值电流和对应电位
- 📋 数据统计信息
- 💾 导出功能 (串口输出 CSV 格式)
- 🔄 开始新实验或返回主菜单

## 🎯 数据结构

### DPV 参数结构

```c
typedef struct {
    int16_t enrich_mv;           // 富集电位 (mV)
    uint16_t enrich_time_s;      // 富集时间 (秒)
    int16_t start_mv;            // 起始电位 (mV)
    int16_t end_mv;              // 终止电位 (mV)
    uint16_t step_mv;            // 电位步进 (mV)
    uint16_t pulse_amp_mv;       // 脉冲幅度 (mV)
    uint16_t pulse_width_ms;     // 脉冲宽度 (ms)
    uint16_t pulse_period_ms;    // 脉冲周期 (ms)
    uint16_t sample_width_ms;    // 采样宽度 (ms)
    uint8_t sensitivity;         // 灵敏度档位 (0-7)
    uint16_t total_points;       // 总采样点数
} dpv_params_t;
```

### 数据点结构

```c
typedef struct {
    int16_t potential_mv;        // 电位 (mV)
    float current_ua;            // 电流 (μA)
    uint16_t raw_adc;            // ADC原始值 (16位)
    float signal_mV;             // 信号电压 (mV)
    bool raw_valid;              // 原始采样是否有效
} data_point_t;
```

## 🔧 自定义和扩展

### 修改颜色主题

在各个界面的 `.c` 文件中修改颜色值:

```c
// 示例: 主菜单背景色
lv_obj_set_style_bg_color(screen, lv_color_hex(0x1E1E1E), 0);

// 按钮颜色
lv_obj_set_style_bg_color(btn_start, lv_color_hex(0x007ACC), 0);
```

### 添加新的实验类型

1. 在 `ui_common.h` 中添加枚举值:
```c
typedef enum {
    EXPERIMENT_TYPE_DPV = 0,
    EXPERIMENT_TYPE_CV,
    EXPERIMENT_TYPE_YOUR_NEW_TYPE,  // 新增
    EXPERIMENT_TYPE_MAX
} experiment_type_t;
```

2. 在 `ui_main_menu.c` 中添加按钮

3. 创建对应的参数设置界面

### 调整图表显示

在 `ui_experiment.c` 中修改图表设置:

```c
// 修改点数
lv_chart_set_point_count(chart, 300);

// 修改Y轴范围
lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, -200, 200);

// 修改线条粗细
lv_obj_set_style_line_width(chart, 3, LV_PART_ITEMS);
```

## 📊 性能优化建议

1. **减少刷新频率**: 如果数据点很密集，可以降低 UI 更新频率
2. **图表采样**: 超过 200 个点时可以抽样显示
3. **内存管理**: 根据你的RAM大小调整 `MAX_DATA_POINTS`
4. **任务优先级**: LVGL 任务优先级建议为 5，实验任务为 6

## 🐛 常见问题

### Q: 界面显示不正常?
A: 检查 LVGL 配置和屏幕分辨率设置。确保 `lv_conf.h` 中的配置正确。

### Q: 曲线不更新?
A: 确保在实验任务中调用了 `ui_add_data_point()` 并且 LVGL 任务在运行。

### Q: 中文显示乱码?
A: LVGL 默认字体不支持中文。需要添加中文字体文件并配置。可以参考替代方案：使用拼音或英文标签。

### Q: 内存不足?
A: 减少 `MAX_DATA_POINTS` 或使用外部 PSRAM。

## 📝 TODO 列表

- [ ] 添加中文字体支持
- [ ] SD 卡数据保存功能
- [ ] 多条曲线对比显示
- [ ] 触摸校准功能
- [ ] 峰值自动检测和标注
- [ ] 参数预设模板

## 📞 技术支持

如有问题，请参考:
- LVGL 官方文档: https://docs.lvgl.io/
- ESP-IDF 文档: https://docs.espressif.com/

---

**版本**: v1.0
**作者**: Claude & User
**日期**: 2026-01-27
