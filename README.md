# E-Ink Reader (ESP32-S3 + 6" 300 PPI ED060KD1)

基于 **ESP32-S3 (EPDiy V7 改版驱动板)** 与 **6.0 英寸 300 PPI 并口墨水屏 (`ED060KD1-S1`)** 打造的 DIY 便携式电子书阅读器，包含完整嵌入式固件、点阵字库转换脚本与参数化 3D 打印外壳模型。

## 核心功能

- **TXT 电子书分页阅读与智能消残影**：支持 UTF-8 中文自动换行排版、上下翻页、页码与进度百分比显示；采用 `MODE_GL16` 快刷与每 6 页自动 `MODE_GC16` 全刷消残影的混合刷新策略。
- **自动书签与断点续读**：翻页、退出阅读及休眠前自动保存当前字节偏移量至 TF 卡 `/bookmarks/*.bm`，下次打开自动续读。
- **Wi-Fi 热点无线传书**：ESP32-S3 自建 SoftAP 热点（`EInkReader_AP`）并运行轻量 HTTP Web 服务器（`http://192.168.4.1`），支持手机/电脑浏览器无线上传 `.txt` 电子书与 `.bin` 点阵字库并自动分类入库。
- **书架与本地文件管理**：基于 `SD_MMC 1-bit` 高速访问 TF 卡，支持图形化书架浏览、`/books` 与 `/fonts` 目录切换、文件大小查看、删除文件（联动清理书签 + 当前字体防误删保护）。
- **自定义点阵中文字库与动态切换**：提供 `tools/make_font.py` 将 TTF 字体转换为自研 `.bin` 点阵字库，支持机身实时切换字体、配置持久化与多级字体缺失回退兜底。
- **低功耗电源管理与电量监测**：支持手动长按休眠与 5 分钟无操作自动深度休眠（休眠前自动保存书签、关升压、卸 SD 卡，唤醒跳过冗余清屏）；基于 `GPIO3` 分压采样、16 次去极值滤波、RTC 掉电记忆与充电爬坡迟滞算法实现稳定电量显示。
- **多任务实体按键交互**：基于 FreeRTOS 独立后台扫描任务 + 事件队列，支持按键消抖与短/长按事件区分，刷屏期间不丢键。

---

## 硬件清单（BOM）

| 部件 | 规格 / 型号 | 说明 |
| --- | --- | --- |
| 主控驱动板 | **EPDiy V7 改版驱动板** (`For 34P`，闲鱼“记得带马扎”) | ESP32-S3-N16R8（16 MB Flash / 8 MB OPI PSRAM），内置锂电充放电管理、硬件 VCOM 电位器、独立 UART0 |
| 墨水屏 | **E Ink ED060KD1-S1** | 6.0 英寸，1448 × 1072，300 PPI，8-bit 34 Pin 并口，无触摸 |
| 排线与转接 | `ED060KD1` 34P 线序重排转接板（闲鱼“记得带马扎”）+ 5 cm 34P 同向 FFC | 不可直插裸屏，需经转接板 |
| 存储 | 32 GB MicroSD (TF) 卡 | FAT32，`SD_MMC 1-bit` 模式 |
| 电池 | **605080** 聚合物锂电池 | `3.7 V / 3000 mAh`（`81.87 × 49.77 × 5.82 mm`，自带保护板，MX1.25 2P 插头） |
| 侧边按键 | 轻触微动开关 × 3 | 计划外接至右侧边（确认 / 上翻 / 下翻） |
| 外壳与紧固件 | 3D 打印外壳（SLA/PLA）+ M3 / M2 沉头螺丝 | 详见 `case/V42/` |

---

## 硬件引脚映射（实测验证）

| 功能 | ESP32-S3 GPIO | 说明 |
| --- | --- | --- |
| 墨水屏升压使能 | `GPIO46` | 高电平开启升压，刷屏结束后关闭省电 |
| 墨水屏 8-bit 数据/控制 | `D0~D7` 等 | 由 `epdiy2` 的 `epd_board_v7` 驱动（`ED060KD1` 仅用 8-bit） |
| TF 卡 (`SD_MMC 1-bit`) | `CLK=GPIO2`, `CMD=GPIO38`, `DAT0=GPIO1`, `CS=GPIO0` | `SD_MMC.setPins(2, 38, 1); SD_MMC.begin("/sdcard", true)` |
| 板载 3 键（电阻分压） | `GPIO19` (ADC2) | Idle `~3122 mV`；`01` `~2295 mV`；`02` `~1654 mV`；`03` `~822 mV`（支持低电平唤醒） |
| 电池电压检测 | `GPIO3` (ADC1_CH2) | `680 kΩ / 150 kΩ` 分压，还原倍率 `830 / 150 ≈ 5.5333` |
| 预留外接侧键（空闲 D8~D15） | `GPIO9`, `GPIO11`, `GPIO13` + `GND` | 8-bit 屏未使用 `D8~D15`，支持 `INPUT_PULLUP` 与 RTC 唤醒 |

---

## 开发环境与编译配置

- **IDE**：Arduino IDE
- **ESP32 核心库**：`esp32 by Espressif Systems` **`2.0.17`**（`epdiy2` 不兼容 3.x，请固定 2.0.17）
- **墨水屏驱动库**：`epdiy2`（EPDiy V7 适配版）
- **板卡配置**：
  - Board：`4D Systems gen4-ESP32 16MB Modules (ESP32-S3R8n16)`
  - Flash Size：`16MB`，Flash Mode：`QIO 80MHz`
  - PSRAM：`OPI PSRAM`
  - USB CDC On Boot：`Enabled`

### 生成自定义点阵字库

本仓库不包含大体积字库文件，可使用 `tools/make_font.py` 将任意开源 TTF 字体（如霞鹜文楷 `LXGWWenKai`）转换为 `.bin` 点阵字库，放入 TF 卡 `/fonts/` 目录（默认回退路径为 `/fonts/kaiti_36.bin`）：

```bash
python tools/make_font.py
```

---

## 仓库目录结构

```text
Elink-Reader/
├── EInkReader/            # ESP32-S3 阅读器固件源码
│   ├── EInkReader.ino     # 启动入口、字体兜底加载与主循环
│   ├── hal_display.*      # ED060KD1 显示驱动、全刷/快刷/休眠封装
│   ├── hal_button.*       # FreeRTOS 后台按键扫描与事件队列
│   ├── hal_storage.*      # SD_MMC 文件遍历与读写封装
│   ├── hal_power.*        # GPIO3 电量滤波/防回跳算法与深度休眠唤醒
│   ├── core_font.*        # 点阵字库解析、UTF-8 渲染与配置持久化
│   ├── core_txt.*         # TXT 流式分页与排版引擎
│   ├── core_bookmark.*    # 自动书签读写
│   ├── core_wifi.*        # SoftAP 热点与 HTTP 传书服务器
│   └── ui_app.*           # 主页、书架、阅读、Wi-Fi、文件管理 UI 状态机
├── tools/
│   └── make_font.py       # TTF -> .bin 点阵字库生成工具
└── case/
    ├── build_v3_case.py   # 参数化外壳基础生成脚本 (manifold3d)
    ├── build_v42.py       # V4.2 侧键外壳生成与自动干涉验证脚本
    ├── render_v42.py      # 装配图与剖面图渲染脚本
    └── V42/               # V4.2 STL 模型、装配说明与验证报告
```

---

## 致谢

- 墨水屏底层驱动基于开源项目 [vroland/epdiy](https://github.com/vroland/epdiy)。
- 硬件驱动板（EPDiy V7 改版 `For 34P`）及 `ED060KD1` 线序重排转接板来自闲鱼卖家 **“记得带马扎”**，感谢提供的硬件方案与调试支持。
- 中文字体测试使用了开源字体 [LXGW WenKai (霞鹜文楷)](https://github.com/lxgw/LxgwWenKai)。
