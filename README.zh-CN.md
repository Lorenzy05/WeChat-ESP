# 暖家 FamilyDeck

[English](README.md) · **中文**

一套给家庭用的桌面聊天终端：ESP32-S3 + 2.8 寸 SPI 屏 + 红外遥控 T9 输入，消息通过 MQTT 在家庭成员之间收发；配套 Android App 让家人随时在手机上加入同一个家庭群聊。硬件是一块 2 层 KiCad 载板，屏幕、开发板、红外、蜂鸣器和电源接口全部做成 2.54 mm 排母直插。

<p align="center">
  <img src="docs/images/pcb-iso-top.png" width="760" alt="FamilyDeck v1.1 等轴测渲染">
</p>

| | |
|---|---|
| 主控 | ESP32-S3 开发板（4D Systems Gen4 R8N16） |
| 主屏 | 2.8" ILI9341，240 × 320，SPI |
| 副屏 | 0.96" SSD1306，128 × 64，I2C |
| 输入 | 红外遥控（T9）+ 4 个物理按键（固件保留，v1.1 底板未装） |
| 通信 | WiFi + MQTT（家庭群聊 + 两个私聊频道） |
| 电源 | 4S 18650 → 5 V 降压 → 5Vin，INA3221 监测 |
| 底板 | FamilyDeck v1.1，60 × 126 mm，2 层，全排母直插 |

## 界面预览

| Android · 家庭群聊 | Android · 与终端私聊 |
|---|---|
| <img src="docs/images/app-group.png" width="340" alt="家庭群聊"> | <img src="docs/images/app-private.png" width="340" alt="与终端私聊"> |

| 底板正面 | 底板背面 |
|---|---|
| <img src="docs/images/pcb-top.png" width="360" alt="FamilyDeck 正面"> | <img src="docs/images/pcb-bottom.png" width="360" alt="FamilyDeck 背面"> |

## 功能

- **三个频道**：家庭群聊和两个一对一私聊，MENU 键循环切换，频道标题与未读数分别显示在两块屏上。
- **手机 App 同步**：Android 端与固件共用同一套 topic 和消息格式，手机发的消息直接出现在终端屏幕上，反之亦然。
- **离线消息**：发送失败的消息写入 LittleFS（最多 64 条），MQTT 恢复后按顺序补发，界面标记「已排队」。
- **T9 输入**：红外数字键 2–9 选字母组，1–4 选字母，0 空格，1 打符号，C 清空，BACKSPACE 退格，PLAY 发送。
- **状态副屏**：WiFi 信号格、MQTT 在线状态、电池百分比、未读信封。
- **低功耗锁屏**：POWER 键进入锁屏，PIN `4-5-1-2` 解锁；15 分钟无操作自动休眠，SPI 屏关背光，仅 OLED 保持状态。
- **电池监测**：INA3221 的 CH2 接 4S 电池组，按 3.3–4.2 V/节折算百分比。
- **低电量启动**：分阶段上电流程把启动电流峰值压到 5 V 轨能承受的范围，整机启动时间小于 10 秒。
- **提示音**：收到消息、解锁、休眠均有蜂鸣器反馈。

## 硬件与接线

| 信号 | GPIO |
|---|---|
| TFT MOSI / MISO / SCK / CS / DC / RST | 11 / 12 / 13 / 10 / 9 / 8 |
| 按键 B1–B4（固件保留） | 1 / 2 / 4 / 5 |
| 红外接收 | 14 |
| I2C SDA / SCL（OLED + INA3221） | 15 / 16 |
| 蜂鸣器 | 17 |
| 3.3 V 供电（TFT / OLED / INA3221） | 开发板 3V3 ×2 并联 |

- TFT 背光在模块内部常亮，未做 PWM 调光。
- TFT 的触摸引脚只引到扩展排母 J6，没有接 MCU，当前固件不使用触摸。
- 4S 电池组经 5 V 降压后接开发板 5Vin；J9/J10 是备用 5 V 输入，与开发板 5V 轨并联，二者不要同时供电。
- 3.3 V 轨由开发板的**两个 3V3 引脚并联**供电。底板上 J3-1 / J3-2 都接到 +3V3 网络，插上开发板后两针自动并联；务必确认两根针都接触良好。

完整的排母位号、逐脚定义、开发板安装方向、打样参数和低电量供电建议见 **[FamilyDeck/README_装配说明.md](FamilyDeck/README_装配说明.md)**。

## 仓库结构

```
WeChat-ESP/
├─ MCU_S3/                  ESP32-S3 固件（PlatformIO + Arduino）
│  ├─ src/                  应用源码
│  ├─ test/                 各模块硬件自检程序
│  ├─ tools/                中文字库生成脚本
│  └─ Test Results/         实测串口日志（已脱敏）
├─ Android/                 Android 手机 App（Kotlin + Gradle）
│  └─ app/src/main/java/com/example/pockettermchat/
├─ FamilyDeck/              KiCad 10 底板工程（v1.1）
│  ├─ 3D Model/             模块 STEP 模型
│  ├─ gerbers/              Gerber + Excellon 钻孔
│  ├─ scripts/              建板、布线、铺铜、渲染脚本
│  ├─ 零件图/               模块尺寸与引脚图
│  └─ temporary/            过程渲染（不入库）
├─ docs/images/             README 使用的成品渲染图与 App 截图
└─ Development_Documents/   项目说明与设计文档
```

固件模块划分：

| 文件 | 职责 |
|---|---|
| `main.cpp` | 系统调度、频道状态、T9 输入、锁屏、启动流程 |
| `config.h` | 引脚映射、电池参数、启动电流预算 |
| `wifi_manager.*` | 非阻塞连接、10/20/40/60 s 退避重连、TX 功率管理 |
| `mqtt_client.*` | PubSubClient 封装，订阅三个频道，5 s 重连 |
| `spi_display.*` | ILI9341 聊天界面、气泡布局、中文字库渲染 |
| `I2C_display.*` | SSD1306 状态页与锁屏页 |
| `message_store.*` | LittleFS 消息记录、发送标记、压缩 |
| `battery_meter.*` | INA3221 初始化、电压/电流/百分比 |
| `IRremote_Control.*` | NEC 红外解码与按键映射 |
| `button.*` | 4 路按键扫描与消抖 |

## 构建与烧录（固件）

需要 [PlatformIO Core](https://platformio.org/install/cli) 和一台能访问串口的电脑。

```bash
cd MCU_S3
cp src/secrets.example.h src/secrets.h   # 填入自己的 WiFi / MQTT 配置
pio run                                   # 编译
pio run -t upload                         # 烧录固件
pio run -t uploadfs                       # 首次烧录或文件系统损坏时写入 LittleFS
pio device monitor -b 115200              # 查看启动日志
```

`secrets.h` 已被 `.gitignore` 排除，不会进入版本库。TFT_eSPI 的驱动、引脚和 SPI 频率固定在 `platformio.ini` 的 `build_flags` 里，不需要修改库文件。

## 构建 App（Android）

需要 JDK 17+、Android SDK 37。四个账号 flavor 各生成一个独立 APK：

```bash
cd Android
cp local.properties.example local.properties   # 填 SDK 路径，按需填 MQTT 参数
./gradlew assembleDebug                        # 或者只构建一个账号：assembleZhengyiDebug
adb install -r app/build/outputs/apk/zhengyi/debug/app-zhengyi-debug.apk
```

Flavor 与账号对应关系：`zhengyi`（ZhengYi）、`zhengrong`（ZhengRong）、`xiangchen`（XiangChen）、`weichen`（WeiChen）。其中 ZhengYi / ZhengRong 额外拥有与客厅终端的私聊频道。

MQTT 参数通过 `local.properties` → `BuildConfig` 注入，不写死在源码里；不配置时使用公共演示话题。详见 **[Android/README.md](Android/README.md)**。

## MQTT 消息格式

MQTT 负载格式为：

```json
{"msg": "ZhengYi: 到家了"}
```

发送者前缀用 `: ` 分隔。同一组 topic 上的任何客户端（手机 App、脚本、终端）按这个格式发布即可互相收发。默认演示话题：

| 用途 | topic |
|---|---|
| 家庭群聊 | `homebuddy/demo/all` |
| 私聊（ZhengYi） | `homebuddy/demo/private-a` |
| 私聊（ZhengRong） | `homebuddy/demo/private-b` |

演示 broker 是公共的 `broker.emqx.io:1883`，任何人都能订阅，请勿发送隐私内容。自用时把固件 `secrets.h` 和 App `local.properties` 中的 broker / topic 改成自己的。

## 供电与低电量启动

4S 电池电量偏低时，启动瞬间的 WiFi 射频校准、TFT 初始化和 flash 访问会在 5 V / 3.3 V 轨上叠加一个电流尖峰，以前表现为进度条走到 15–18% 反复重启、插上 USB 就能过。

根因最终定位在 3.3 V 供电路径：整条 3.3 V 轨原先只经过开发板的**一个 3V3 引脚**外接，低电量时该引脚的接触电阻加上杜邦线压降，直接把 3.3 V 拉到 brownout 阈值以下。**把开发板的两个 3V3 引脚并联供电后，接触电阻和线阻减半，低电量重启彻底消失。**

固件侧的分阶段启动继续保留，作为第二道保险：

1. 先以 80 MHz 运行，降低 CPU 电流；
2. TFT 与文件系统初始化后等待 1.5 s，让 5 V / 3.3 V 轨恢复；
3. WiFi 只给 5 s 阻塞连接窗口，连不上也继续把界面点亮；
4. NTP 延迟到连接稳定后再请求；
5. 链路稳定 20 s 后把 TX 功率从 8.5 dBm 恢复到 11 dBm；30 s 仍无链路也会恢复，保证通信距离。

串口会打印复位原因、启动阶段耗时和 WiFi 启动期间的最低电池电压，便于判断是电源余量还是固件问题。硬件侧的电容与走线建议见装配说明第 8 节。

构建结果：RAM 24.0%（78,480 / 327,680 B），Flash 23.7%（1,554,369 / 6,553,600 B）。

## 已知限制

- 触摸功能未接入 MCU，仅把触摸引脚引到 J6。
- 没有外壳的 3D 打印文件。
- App 不支持离线补发，公共 broker 不保留离线消息。
- 未做端到端加密，敏感内容请改用自建 broker。

## 许可证

个人项目，未附带开源许可证。如需复用代码或硬件设计，请先联系仓库作者。
