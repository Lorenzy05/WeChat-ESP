# 暖家 Android App

与 FamilyDeck 桌面终端配对的家庭群聊 App。基于 Kotlin + Gradle 构建，通过 MQTT 直连公共 broker，不需要自建服务器；和固件使用完全相同的消息格式。

| 家庭群聊 | 与终端私聊 |
|---|---|
| <img src="../docs/images/app-group.png" width="320" alt="家庭群聊"> | <img src="../docs/images/app-private.png" width="320" alt="与终端私聊"> |

## 功能

- **家庭群聊 + 终端私聊**：每个账号都有家庭群聊；`ZhengYi` / `ZhengRong` 额外拥有与客厅终端的私聊频道，与固件的三个频道一一对应。
- **四个独立账号**：`zhengyi`、`zhengrong`、`xiangchen`、`weichen` 四个 product flavor 各生成一个独立 APK，一部手机只装一个家人账号，桌面可以同时共存。
- **连接状态**：顶部会话条实时显示终端在线状态和最近活跃时间。
- **本地记录**：消息按频道持久化到本地，最多保留 400 条，重启 App 不丢。
- **暖色界面**：米白底 + 橙色气泡的气泡式聊天界面，设备消息带虚线边框和「设备」标签。
- **client id 去重**：每次进程启动生成随机后缀，同一账号在多台设备上登录不会互相踢下线。

## MQTT 约定

与固件保持一致，负载为 JSON 字符串：

```json
{"msg": "ZhengYi: 到家了"}
```

发送者前缀用 `: ` 分隔，App 会把它解析成昵称气泡。四个话题分别对应家庭群聊和两个私聊频道，默认使用公共演示话题：

| 用途 | 默认 topic |
|---|---|
| 家庭群聊 | `homebuddy/demo/all` |
| 私聊（ZhengYi） | `homebuddy/demo/private-a` |
| 私聊（ZhengRong） | `homebuddy/demo/private-b` |

## 构建

环境要求：JDK 17 或更高、Android SDK 37（`compileSdk = 37`，`minSdk = 24`），Gradle 由 wrapper 自动下载。

```bash
cd Android

# 复制配置模板，填入自己的 SDK 路径和 MQTT 参数
cp local.properties.example local.properties

# 构建单个账号（以 ZhengYi 为例）
./gradlew assembleZhengyiDebug

# 或者一次构建全部四个账号
./gradlew assembleDebug
```

APK 输出位置：

```
app/build/outputs/apk/zhengyi/debug/app-zhengyi-debug.apk
app/build/outputs/apk/zhengrong/debug/app-zhengrong-debug.apk
app/build/outputs/apk/xiangchen/debug/app-xiangchen-debug.apk
app/build/outputs/apk/weichen/debug/app-weichen-debug.apk
```

安装到手机：

```bash
adb install -r app/build/outputs/apk/zhengyi/debug/app-zhengyi-debug.apk
```

`local.properties` 已在 `.gitignore` 中排除。MQTT 参数通过 `buildConfigField` 注入，不写死在源码里；不配置时使用与 `MCU_S3/src/secrets.example.h` 相同的演示话题。

## 工程结构

```
Android/
├─ app/src/main/java/com/example/pockettermchat/
│  ├─ MainActivity.kt        界面、频道切换、输入发送
│  ├─ ChatService.kt         进程级服务，持有 ChatEngine
│  ├─ ChatEngine.kt          MQTT 连接、订阅、发布、重连
│  ├─ ChatChannel.kt         频道目录（群聊 + 私聊）
│  ├─ ChatConfig.kt          BuildConfig 注入的 MQTT 配置
│  ├─ MemberDirectory.kt     成员头像与配色
│  ├─ MessageAdapter.kt      气泡列表渲染
│  ├─ MessageStore.kt        本地消息持久化
│  └─ AvatarClusterView.kt   顶部家庭成员头像组
├─ gradle/libs.versions.toml 依赖版本目录
└─ local.properties.example  MQTT / SDK 配置模板
```

## 与固件的关系

- 话题、消息格式、发送者前缀完全一致，详见根目录 [中文 README](../README.zh-CN.md) / [English README](../README.md)。
- App 过滤自己账号的回显消息（公共 broker 会把发布的消息回推给订阅者），本地发送的消息直接入列表。
- 固件端收到 App 消息后蜂鸣器提示并显示气泡；App 端同理。

## 已知限制

- 没有实现离线消息补发：App 断网期间的消息不会补收（broker 不保留 retained 消息）。
- 未做端到端加密，敏感内容不要走公共 broker；自建 broker 请在 `local.properties` 中替换 `mqtt.host`。
- 仅适配竖屏手机，未做平板/横屏布局。
