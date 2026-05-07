# NIX-I-Cell 辉光管时钟

<div align="center">

![License](https://img.shields.io/badge/license-MIT-blue.svg)
![ESP-IDF](https://img.shields.io/badge/ESP--IDF-v5.5.3-green.svg)
![Platform](https://img.shields.io/badge/platform-ESP32--S3-orange.svg)

一个基于 ESP32-S3 的智能辉光管时钟项目，支持 WiFi 配网、NTP 时间同步和 PWM 亮度调节。

[硬件设计](https://oshwhub.com/seya/project_caktinif) • [功能特性](#功能特性) • [快速开始](#快速开始) • [项目结构](#项目结构)

</div>

---

## 📋 目录

- [功能特性](#功能特性)
- [硬件规格](#硬件规格)
- [软件架构](#软件架构)
- [快速开始](#快速开始)
- [项目结构](#项目结构)
- [配置说明](#配置说明)
- [使用指南](#使用指南)
- [开发调试](#开发调试)
- [许可证](#许可证)

---

## ✨ 功能特性

### 核心功能
- 🕐 **辉光管显示**：4 位辉光管显示时分（HH:MM 格式）
- 📡 **WiFi 配网**：首次使用通过 AP 热点配网，凭证保存到 NVS
- ⏰ **NTP 时间同步**：自动连接 WiFi 并通过 NTP 同步时间（可配置同步间隔）
- 💡 **PWM 亮度调节**：通过 LEDC PWM 控制辉光管亮度（0-100%）
- ⚡ **高压电源控制**：170V 高压电源的软件开关控制
- 💾 **NVS 存储**：WiFi 凭证持久化存储

### 技术亮点
- **模块化设计**：驱动层、任务层分离，代码结构清晰
- **FreeRTOS 多任务**：时钟任务、NTP 同步任务、配网任务独立运行
- **低功耗设计**：WiFi 同步完成后自动断开，降低功耗
- **SPI 驱动**：通过 74HCT595 移位寄存器级联控制辉光管
- **Web 配网界面**：内置 HTTP 服务器和 DNS 服务器，配网体验友好

---

## 🔧 硬件规格

### 主控芯片
- **MCU**: ESP32-S3-N8R8（8MB Flash + 8MB PSRAM）
- **CPU**: 双核 Xtensa LX7，160MHz
- **WiFi**: 802.11 b/g/n 2.4GHz

### 外设接口
| 功能 | 引脚 | 说明 |
|------|------|------|
| SPI MOSI (DS) | GPIO 4 | 74HCT595 串行数据输入 |
| SPI SCLK (SHCP) | GPIO 5 | 74HCT595 移位时钟 |
| SPI CS (STCP) | GPIO 6 | 74HCT595 锁存时钟 |
| PWM (OE#) | GPIO 7 | 辉光管亮度控制（低电平有效）|
| HV Control | GPIO 15 | 170V 高压电源开关 |

### 辉光管驱动
- **移位寄存器**: 2 × 74HCT595 级联
- **辉光管数量**: 4 位（时十位、时个位、分十位、分个位）
- **编码方式**: BCD 码（0-9），0x0F 为熄灭
- **高压电源**: 170V DC

### 硬件设计
完整的硬件原理图和 PCB 设计请访问：
**[立创开源广场 - NIX-I-Cell](https://oshwhub.com/seya/project_caktinif)**

---

## 🏗️ 软件架构

### 系统架构图
```
┌─────────────────────────────────────────────────────────┐
│                      app_main.c                         │
│              (主程序入口 & 启动流程控制)                   │
└────────────┬────────────────────────────────────────────┘
             │
             ├─► provision_task ──► WiFi 配网 & 连接管理
             │        │
             │        ├─► wifi_driver ──► WiFi STA/AP 驱动
             │        └─► nvs_task ──────► NVS 凭证存储
             │
             ├─► ntp_task ──────────► NTP 时间同步
             │        │
             │        └─► clock_task ───► 时钟逻辑 & 时间更新
             │                 │
             │                 └─► display_task ──► 显示控制
             │                          │
             ├─► nixie_driver ──────────┴─► 辉光管 SPI 驱动
             │
             └─► hv_driver ─────────────► 高压电源控制
```

### 模块说明

#### 1. **配网模块** (`provision_task.c`)
- 首次启动检测 NVS 中是否有 WiFi 凭证
- 无凭证时启动 AP 热点（SSID: `NIX-I-Clock-Setup`）
- 提供 Web 配网界面（Captive Portal）
- 用户提交凭证后验证连接并保存到 NVS
- 配网成功后自动重启

#### 2. **WiFi 驱动** (`wifi_driver.c`)
- 支持 STA 和 AP 两种模式
- 异步事件回调机制
- 阻塞式连接接口（带超时）
- 连接失败原因诊断（密码错误、SSID 不存在等）

#### 3. **NTP 同步** (`ntp_task.c`)
- 后台任务周期性同步时间（默认 24 小时）
- 连接 WiFi → SNTP 同步 → 更新时钟 → 断开 WiFi
- 支持手动触发同步 (`ntp_task_sync_now()`)
- 时区设置：CST-8（北京时间）

#### 4. **时钟任务** (`clock_task.c`)
- 维护当前时间（时、分、秒）
- 每秒更新一次显示
- 接收 NTP 同步的时间校准

#### 5. **显示任务** (`display_task.c`)
- 将时间转换为 BCD 码
- 调用 `nixie_driver` 更新辉光管显示

#### 6. **辉光管驱动** (`nixie_driver.c`)
- SPI 接口驱动 74HCT595 移位寄存器
- 4 位辉光管的 BCD 码控制
- LEDC PWM 控制亮度（0-100%）

#### 7. **高压驱动** (`hv_driver.c`)
- GPIO 控制 170V 高压电源开关
- FreeRTOS 队列实现异步控制

#### 8. **NVS 存储** (`nvs_task.c`)
- WiFi SSID 和密码的持久化存储
- 自动处理 NVS 分区初始化和错误恢复

---

## 🚀 快速开始

### 环境准备

1. **安装 ESP-IDF v5.5.3**
   ```bash
   # 克隆 ESP-IDF 仓库
   git clone -b v5.5.3 --recursive https://github.com/espressif/esp-idf.git
   cd esp-idf
   ./install.sh esp32s3
   . ./export.sh
   ```

2. **克隆本项目**
   ```bash
   git clone https://github.com/yourusername/NIX-I-Cell.git
   cd NIX-I-Cell/NIX-I-ESP32
   ```

### 编译与烧录

1. **配置项目**（可选）
   ```bash
   idf.py menuconfig
   ```
   主要配置项：
   - Flash size: 8MB
   - PSRAM: Octal 80MHz
   - CPU frequency: 160MHz

2. **编译固件**
   ```bash
   idf.py build
   ```

3. **烧录到设备**
   ```bash
   idf.py -p /dev/ttyUSB0 flash
   ```

4. **查看日志**
   ```bash
   idf.py -p /dev/ttyUSB0 monitor
   ```

### 首次配网

1. 设备首次启动后会创建 WiFi 热点：`NIX-I-Clock-Setup`
2. 使用手机或电脑连接该热点
3. 浏览器会自动弹出配网页面（或手动访问 `192.168.4.1`）
4. 输入您的 WiFi SSID 和密码，点击提交
5. 设备验证连接成功后会自动重启
6. 重启后自动连接 WiFi 并同步时间

---

## 📁 项目结构

```
NIX-I-Cell/
├── LICENSE                      # 开源许可证
├── README.md                    # 本文档
└── NIX-I-ESP32/                 # ESP32-S3 固件工程
    ├── CMakeLists.txt           # 顶层 CMake 配置
    ├── sdkconfig                # ESP-IDF 配置文件
    ├── partitions.csv           # Flash 分区表
    ├── main/                    # 主程序源码
    │   ├── app_main.c           # 程序入口
    │   ├── clock_task.c/h       # 时钟任务
    │   ├── display_task.c/h     # 显示任务
    │   ├── nixie_driver.c/h     # 辉光管驱动
    │   ├── hv_driver.c/h        # 高压电源驱动
    │   ├── wifi_driver.c/h      # WiFi 驱动
    │   ├── provision_task.c/h   # 配网任务
    │   ├── ntp_task.c/h         # NTP 同步任务
    │   ├── nvs_task.c/h         # NVS 存储任务
    │   └── CMakeLists.txt       # 主程序 CMake 配置
    ├── build/                   # 编译输出目录
    └── .devcontainer/           # VSCode 开发容器配置
```

---

## ⚙️ 配置说明

### Flash 分区表 (`partitions.csv`)
```csv
# Name,      Type, SubType, Offset,   Size
nvs,         data, nvs,     0x9000,   0xC000,    # 48KB NVS 存储
phy_init,    data, phy,     0x15000,  0x1000,    # 4KB PHY 初始化数据
factory,     app,  factory, 0x20000,  0x7E0000,  # ~8MB 应用程序
```

### NTP 服务器配置
默认使用腾讯 NTP 服务器：`ntp.tencent.com`

可在 `ntp_task.c` 中修改为其他服务器：
```c
esp_sntp_config_t sntp_cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("ntp.aliyun.com");
```

### 时区设置
默认时区：`CST-8`（北京时间）

可在 `ntp_task.c` 中修改：
```c
setenv("TZ", "CST-8", 1);  // 东八区
tzset();
```

### 同步间隔
默认 24 小时同步一次，可在 `app_main.c` 中修改：
```c
ntp_task_init(24 * 60);  // 单位：分钟
```

---

## 📖 使用指南

### API 接口

#### 辉光管控制
```c
// 初始化辉光管驱动
nixie_driver_init();

// 设置显示内容（时十位、时个位、分十位、分个位）
nixie_set_digits(1, 2, 3, 4);  // 显示 12:34

// 设置亮度（0-100%）
nixie_set_brightness(80);

// 熄灭某一位（传入 0x0F）
nixie_set_digits(0x0F, 2, 3, 4);  // 时十位熄灭
```

#### 高压电源控制
```c
// 初始化高压驱动
hv_driver_init();

// 开启 170V 高压
hv_driver_set_power(true);

// 关闭高压
hv_driver_set_power(false);
```

#### WiFi 配网
```c
// 初始化配网模块
provision_init();

// 尝试使用 NVS 凭证连接（阻塞 10 秒）
if (!provision_try_connect_nvs(10000)) {
    // 连接失败，启动 AP 配网
    provision_start_ap_block("NIX-I-Clock-Setup", 0);
}

// 断开 WiFi 省电
provision_disconnect();
```

#### NTP 时间同步
```c
// 初始化 NTP 任务（24 小时同步一次）
ntp_task_init(24 * 60);

// 手动触发同步
ntp_task_sync_now();
```

### 清除 WiFi 凭证

如需重新配网，可在 `app_main.c` 中取消注释以下代码：
```c
{
    ESP_LOGW(TAG, "!!! Clearing credentials from NVS !!!");
    nvs_flash_erase();
    nvs_flash_init();
    ESP_LOGW(TAG, "NVS cleared. Restarting...");
    vTaskDelay(pdMS_TO_TICKS(10000));
    esp_restart();
}
```

---

## 🐛 开发调试

### 测试代码

项目中包含多个测试代码片段（已注释），可用于调试各模块：

#### 1. WiFi 连接测试
```c
// 在 app_main.c 中取消注释 "WiFi 连接测试代码" 部分
// 测试 WiFi 连接、断开、SNTP 同步
```

#### 2. 高压模块测试
```c
// 在 app_main.c 中取消注释 "高压模块测试代码" 部分
// 每 3 秒切换一次高压电源状态
```

#### 3. 辉光管测试
```c
// 在 app_main.c 中取消注释 "辉光管逐管测试代码" 部分
// 循环显示 0-9，测试每一位辉光管
```

### 日志级别

各模块使用 emoji 标识日志：
- 🏠 `NIX-I Clock` - 主程序
- 💡 `nixie_driver` - 辉光管驱动
- 🔌 `hv_driver` - 高压驱动
- 📡 `wifi_driver` - WiFi 驱动
- 🌐 `provision_task` - 配网任务
- ⏰ `ntp_task` - NTP 同步
- 👀 `clock_task` - 时钟任务

### 常见问题

**Q: 辉光管不亮？**
- 检查高压电源是否开启（`hv_driver_set_power(true)`）
- 检查 SPI 接线是否正确
- 检查亮度设置（`nixie_set_brightness(100)`）

**Q: WiFi 连接失败？**
- 检查 SSID 和密码是否正确
- 确认路由器支持 2.4GHz WiFi
- 查看日志中的错误原因（密码错误/SSID 不存在）

**Q: NTP 同步失败？**
- 确认 WiFi 已连接
- 检查网络是否可访问外网
- 尝试更换 NTP 服务器

**Q: 时间不准确？**
- 检查时区设置是否正确（`TZ=CST-8`）
- 手动触发 NTP 同步（`ntp_task_sync_now()`）

---

## 📄 许可证

本项目采用 MIT 许可证开源，详见 [LICENSE](LICENSE) 文件。

硬件设计遵循立创开源广场的开源协议。

---

## 🙏 致谢

- [ESP-IDF](https://github.com/espressif/esp-idf) - Espressif IoT Development Framework
- [立创开源广场](https://oshwhub.com/) - 硬件设计平台

---

## 📧 联系方式

- 硬件设计：[立创开源广场 - NIX-I-Cell](https://oshwhub.com/seya/project_caktinif)
- 问题反馈：请在 GitHub Issues 中提交

---

<div align="center">

**⭐ 如果这个项目对你有帮助，请给个 Star！⭐**

Made with ❤️ by Seya

</div>
