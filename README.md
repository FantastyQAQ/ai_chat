# ai_chat

基于 Qt 6.12.1 (MinGW 64-bit) 与 Qt Widgets 的原生 AI 对话桌面应用。协议与交互移植自 `chat-demo`，模型接入与适配层参考 `deepseek-harness`。

## 参考工程

| 工程 | 参考内容 |
|------|----------|
| [`chat-demo`](https://github.com/deepseek-ai/chat-demo) | API 协议字段与请求体组装、SSE 解析、思考/工具事件合并与历史回放、`latest_reminder`、自动标题、引用与来源展示、附件规则与图片缩放、模型提供商目录、`/models` 密钥校验、历史会话 ZIP 导入导出格式（`export_format_version: 3`） |
| [`deepseek-harness`](https://github.com/deepseek-ai/deepseek-harness) | LLM 适配器分层、SSE 状态机、错误分类、重试策略（最多 5 次，500 ms 起，上限 10 s，±10% 抖动）、Files API 上传与 `file_id` 重传、思考块与服务端工具块处理、pi-ai 图片 base64 内联策略（单边 ≤2000 px、总像素 ≤2048×2048、单张 ≤0.75 MiB） |
| [`dsh-live-token-stats`](https://github.com/better-er/dsh-live-token-stats) | 输入框下方实时 Token 统计状态带：DeepSeek V4 BPE 分词估算、DSML 工具调用还原、窗口速度、首字延迟、停顿统计、结算估算/实际偏差与详情面板交互 |
| 同作者既有 Qt 工程 | qmake 工程结构、构建/部署脚本、Fusion 浅色主题，以及在线更新（清单签名验签、下载校验、启动新版本）与更新说明窗口的实现方式 |

## 已实现功能

### 对话与模型

- **多协议接入**：支持 DeepSeek（Anthropic 兼容 `/anthropic/v1/messages`）、`anthropic-messages`、`openai-completions`；`openai-responses` 与 `google-generative-ai` 仅可配置。
- **模型与提供商**：可配置 DeepSeek 账号、内置第三方提供商目录（端点与环境变量回退）以及自定义 API；输入区底部可切换模型；支持 `/models` 校验密钥并拉取模型列表；支持 commandcode.ai 网关 `CommandCode-Session-Id` 请求头。
- **流式对话**：SSE 流式输出、停止生成、深度思考折叠展示、错误分类提示与手动重试；空闲 300 秒超时；未输出内容前对可重试错误自动重试。
- **DeepSeek 扩展**：联网搜索与链接读取（服务端工具步骤时间线、引用角标与来源面板）、思考签名、自动标题、`latest_reminder`；`deepseek-v4-pro` 自动省略不支持的字段。

### 附件与输入

- 支持文件选择、拖拽到输入区、`Ctrl+V` 粘贴图片；单条最多 50 个；图片及 PDF/Office 上限 64 MB，其余 32 MB；图片长边超过 4096 像素自动等比缩小。
- DeepSeek 协议附件走 Files API 上传，`file_id` 失效时自动重新上传重发（最多 2 次，间隔 1 秒、2 秒）。
- 非 DeepSeek 协议（自定义/第三方模型）的图片附件按 pi-ai 策略缩放重编码为 base64 内容块内联发送；文档类附件仍仅 DeepSeek 协议支持。
- 输入区支持多行编辑（`Enter` 发送、`Shift+Enter` 换行，输入法组词时不误发）、草稿附件卡片、深度思考/联网搜索开关与模型选择器。

### 会话与数据

- 多会话新建、重命名、删除与批量选择，会话内搜索面板与消息导航栏；首条回答后自动生成标题。
- 会话以 JSON 保存在本机数据目录；支持历史对话 ZIP 导入/导出（与 chat-demo 格式兼容，导入先完整校验再整体替换，失败回滚）以及数据目录迁移。
- 设置对话框分为通用设置、模型、数据管理三页；API Key 明文保存在本机 INI 配置文件中，请注意本机安全。

### 界面与更新

- Fusion 浅色主题；聊天顶栏与可折叠侧栏；助手回复通栏展示、复制按钮与代码块复制按钮；Markdown 渲染与代码块语法高亮；代码块内长文本与长路径自动换行。
- 浅色 / 深色主题：设置 → 通用设置或顶栏「新建」左侧图标切换，深色主题按现有浅色 GitHub 风格色表映射适配样式表、富文本与自定义绘制，运行期即时生效无需重启。
- 4K 屏非整数缩放适配：启动时采用整数倍率策略，避免文字发虚与彩边毛刺。
- 统计胶囊：输入框下方显示会话统计（轮次/步骤、模型与工具用时、TTFT、输出速度）、Token 用量（总量、缓存命中与分项）以及实时 Token 统计（窗口速度、输出、首字延迟、停顿与估算/实际偏差），点击各自胶囊弹出详情面板。
- 在线更新：清单 RSA-2048 验签 + SHA256 校验、下载并启动新版本、新版本启动后清理旧版 exe；帮助菜单提供「更新说明」窗口。

## 构建

在仓库根目录的纯 cmd 中执行（Qt 与 MinGW 路径按本机安装位置替换）：

```cmd
set PATH=<Qt目录>\bin;<MinGW目录>\bin;%PATH%
qmake ai_chat.pro -spec win32-g++
mingw32-make.exe -j4
```

也可直接运行 `scripts\build.bat`。产物位于 `release\ai_chat.exe`。

## 单元测试

```cmd
cd tests
qmake ai_chat_tests.pro -spec win32-g++
mingw32-make.exe -j4
release\ai_chat_tests.exe
```

也可直接运行 `scripts\build_tests.bat`（构建并执行全部测试）。测试分为 9 个套件：SSE 解析、事件翻译、请求序列化、重试策略、附件规则、历史归档、提供商与网关、数据目录、聊天控制器。

## 目录

- `user/inc`、`user/src`：应用源码（LLM 层在 `user/inc/llm`、`user/src/llm`）
- `tests/`：单元测试（`ai_chat_tests.pro`）
- `docs/`：使用说明与更新记录（`README.zh_CN.md`）、实现方案（`implementation_plan.md`）
- `icon/`、`resources.qrc`：图标（`app_256.png` 为源图）与文档资源
- `scripts/`：`build.bat`、`build_tests.bat`、`deploy.bat`
- `pack/`：打包配置（占位，后续按现有工程方式补齐）

详细使用说明与更新记录见 [docs/README.zh_CN.md](docs/README.zh_CN.md)。
