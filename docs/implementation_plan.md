# ai_chat 实施计划（Qt 6.12.1 MinGW 64）

## 1. 背景与目标

将 `E:\code\ai\chat-demo`（React 18 + TypeScript 单页应用）封装为原生 Qt 桌面应用 `ai_chat`，代码结构参照 `E:\code\qt` 下多个现有 Qt 工程，模型/API 接入设计参考 `E:\code\ai\deepseek-harness` 的 DeepSeek 适配器。

- 目标目录：`E:\code\qt\ai_chat`（当前仅有本计划文档）。
- 协议字段以 chat-demo 为准；工程分层、SSE 翻译、错误分类、超时和重试参考 deepseek-harness。
- 本文件为计划交付物；代码在计划确认后另行实施。

## 2. 已确认决策

- UI：原生 Qt Widgets（C++17），不使用 QWebEngine，不采用 QML。
- 开发套件：Qt 6.12.1 MinGW 64 位，Qt Creator 20.0.2 (Community)。组件已通过 MaintenanceTool 安装：Qt 库位于 `D:\sw\Qt6.12.0\6.12.1\mingw_64`（自带 `qmake.exe`，Qt 6.12.1），编译器为 `D:\sw\Qt6.12.0\Tools\mingw1510_64`（MinGW 15.1.0 64 位）。首次开工前需在 Qt Creator 确认已识别该套件。
- 构建：沿用现有工程的 qmake `.pro` 工程方式，目录与命名规则不变。
- 功能范围：核心对话（流式输出、深度思考开关、多会话、本地持久化、API Key 设置与校验、Markdown 与代码高亮）＋ 联网搜索/链接读取 ＋ 附件上传；不实现语音。
- 暂不实现：语音输入与朗读、数学公式、Mermaid、消息分支与编辑重生成、移动端布局、深色主题、在线自动更新。
- 已补充：历史会话 ZIP 导入导出（与 chat-demo 的 `export_format_version: 3` 兼容，导入仅保留当前分支）；模型提供商配置（DeepSeek 账号、内置目录与自定义 API，协议支持 DeepSeek、anthropic-messages、openai-completions）。
- API Key：接受明文保存到 `QSettings`（INI 格式），设置页明确提示风险；后续可改用 Windows 凭据保护。
- 模型默认 `deepseek-flash`，提供 `deepseek-v4-pro` 选项；API 根地址默认 `https://api.deepseek.com`，可在高级设置中修改。官方实测 `deepseek-v4-pro` 不支持服务端工具（`deepseek_read_url`/`deepseek_web_search`）、`title` 与 `latest_reminder`（请求返回 400），仅 `deepseek-flash` 携带这些扩展，`deepseek-v4-pro` 自动按纯文本多轮对话发送（保留 `thinking` 与 `safety_check`）。
- 联网搜索与附件都纳入第一版。

## 3. 对 E:\code\qt 现有工程的对比结论

已对比：`publish_tool`、`vscode_remote_fixer`、`opencode_proxy_tool`、`deepseek_harness_plugin_updater`、`github_pull_tool`、`esp32_s3_tool`，以及 `QWidgetDemo`。

共同惯例：

- 构建：单 `.pro` 工程，`QT += core gui widgets network`，C++17（`esp32_s3_tool` 仍是 C++11），release 产物输出到 `release/`。
- 目录：`user/inc` 放头文件、`user/src` 放源文件；根目录放工程文件、`resources.qrc`、`*_resource.rc`、`app.manifest`、`icon/`；文档放 `docs/`；打包配置放 `pack/`，发布脚本放 `scripts/`（仅部分工程有）。
- `QWidgetDemo` 是第三方控件合集，采用 `TEMPLATE = subdirs`，目录按示例分类，不适合作为单个应用的模板；其余六个是同一作者的工具类应用，结构高度一致，`ai_chat` 以它们为准。
- 命名：文件名 snake_case；类名 PascalCase；函数名 snake_case，动作「动词_名词」、判断 `check_`、取值 `get_`、槽 `on_`；成员变量 `m_` 前缀；信号使用 snake_case。
- 注释：头文件声明用单行 `///` 或简短说明；`.cpp` 函数与重要定义使用 Doxygen 风格注释块。
- 元信息：`user/inc/app_info.h` 集中定义应用名、版本号、作者、构建日期；`*_resource.rc` 引用它生成 Windows 版本资源；`app.manifest` 默认 `asInvoker`。
- 资源：`resources.qrc` 以 `/icon`、`/docs` 等前缀打包图标与更新说明；窗口图标用 `QIcon(":/icon/app_256.ico")`。
- 样式：`QApplication::setStyle("Fusion")`，浅色界面，QSS 以内联 `setStyleSheet` 为主，没有独立的 `.qss` 文件。
- 文档：`AGENTS.md`、`README.md`、`docs/README.zh_CN.md`；带计划的工程使用 `docs/implementation_plan.md`。
- 测试：现有工具工程没有单元测试，验证以编译和手工操作为主；`ai_chat` 的 SSE 解析与事件翻译较复杂，额外增加独立 `tests/` 工程。

差异与取舍：这六个工具工程均基于 Qt 5.12.8 MinGW 32 位；`ai_chat` 改用 Qt 6.12.1 MinGW 64 位，但保留上述目录、命名、元信息、资源与文档习惯。Qt 5 到 Qt 6 的 API 变化（如 `QString::split` 的 `Qt::SkipEmptyParts`、`QRegExp` 移除、`QDesktopServices::openUrl` 仍在 `Gui` 模块等）在实现时按 Qt 6 文档处理，不能直接照搬旧代码。

## 4. 目标目录结构

```
ai_chat/
├── ai_chat.pro                  qmake 工程文件
├── ai_chat_resource.rc          exe 图标 + VERSIONINFO + manifest
├── app.manifest                 asInvoker 清单（Qt 6 高 DPI 行为实测后决定是否补充 PerMonitorV2）
├── resources.qrc                图标、文档资源
├── AGENTS.md
├── README.md
├── icon/app_256.ico
├── user/
│   ├── inc/
│   │   ├── app_info.h
│   │   ├── main_window.h
│   │   ├── about_dialog.h
│   │   ├── settings_dialog.h
│   │   ├── app_settings.h
│   │   ├── chat_controller.h
│   │   ├── session_store.h
│   │   ├── attachment_manager.h
│   │   ├── session_list_widget.h
│   │   ├── message_list_widget.h
│   │   ├── message_widget.h
│   │   ├── input_widget.h
│   │   ├── search_panel.h
│   │   └── llm/
│   │       ├── llm_types.h
│   │       ├── llm_error.h
│   │       ├── llm_adapter.h
│   │       ├── deepseek_adapter.h
│   │       ├── sse_parser.h
│   │       ├── deepseek_translator.h
│   │       └── retry_policy.h
│   └── src/                    与 user/inc 对应的 .cpp 实现
├── tests/
│   ├── ai_chat_tests.pro
│   ├── sse_parser_test.cpp
│   └── deepseek_translator_test.cpp
├── docs/
│   ├── implementation_plan.md  本计划文档
│   └── README.zh_CN.md         用户说明与更新记录
├── pack/pack_cfg.evb           打包配置（后续按现有工程方式补齐）
└── scripts/                    构建/打包脚本（后续）
```

## 5. 分层设计

- **UI 层**：`MainWindow` 用 `QSplitter` 分左右两栏；左为 `SessionListWidget`（新建/重命名/删除），右为消息区、`SearchPanel` 与底部 `InputWidget`。
- **控制层**：`ChatController` 负责组装请求、发起流式请求、合并增量、停止生成、错误提示与重试；将 `StreamChunk` 转为会话消息更新并通知界面。
- **会话与设置**：`SessionStore` 管理会话 JSON 与摘要；`AppSettings` 封装 `QSettings`；`AttachmentManager` 负责附件校验、本地保存、上传队列、删除与失效重传。
- **LLM 层**：`LlmAdapter` 抽象接口；`DeepSeekAdapter` 基于 `QNetworkAccessManager`；`SseParser` 增量解析 SSE；`DeepSeekTranslator` 纯状态机把 Anthropic 兼容事件翻译为 `StreamChunk`；`RetryPolicy` 负责退避与可重试判断。

## 6. API 接入设计

### 6.1 参考来源

- chat-demo 协议与功能：`src/services/api/client.ts`、`types.ts`、`parseEvent.ts`、`sse.ts`；`src/services/chat/store.ts`（请求体、tools、title、文件重试）、`reply.ts`（事件合并、历史回放）、`view.ts`（引用与来源）、`src/services/attachments.ts`、`src/services/uploadExts.ts`、`src/utils/resizeUploadImage.ts`、`src/components/search/`。
- deepseek-harness 工程参考：`packages/llm/llm/src/index.ts`（`LlmAdapter`）、`types.ts`（`StreamChunk`）、`error.ts`（错误码）、`retry-policy.ts`；`packages/llm/llm-deepseek/src/adapter.ts`、`sse.ts`、`translate.ts`、`transport.ts`、`files-api.ts`、`messages-api.ts`。

### 6.2 端点与请求头

- 消息接口：`POST {origin}/anthropic/v1/messages`。
  - `x-api-key: <key>`
  - `anthropic-version: 2023-06-01`
  - `content-type: application/json`
  - `accept: text/event-stream`
  - 请求体含 `image`/`document` 文件块时增加 `anthropic-beta: files-api-2025-04-14`
  - 增加 `user-agent: ai_chat/<version>`
- 文件接口：`POST {origin}/anthropic/v1/files`、`DELETE {origin}/anthropic/v1/files/{file_id}`，头同上（带 `anthropic-beta`）；上传使用 `multipart/form-data`。
- 校验 API Key：`GET {origin}/models`，按 chat-demo 的 `verifyApiKey` 使用 Bearer 鉴权。
- 禁用自动重定向（`QNetworkRequest::RedirectPolicyAttribute` 设为 `QNetworkRequest::ManualRedirectPolicy`），与 harness 的 `redirect: 'error'` 对齐，避免凭据被转发。

### 6.3 请求体

按 chat-demo `store.ts` 组装：

```json
{
  "model": "deepseek-flash",
  "system": "该助手为DeepSeek，由深度求索公司创造。",
  "messages": [],
  "thinking": {"type": "enabled"},
  "safety_check": {"level": "high"},
  "tools": [
    {"type": "deepseek_read_url", "name": "deepseek_read_url"},
    {"type": "deepseek_web_search", "name": "deepseek_web_search"}
  ],
  "stream": true,
  "title": {"enabled": true}
}
```

- `deepseek_read_url` 始终声明；`deepseek_web_search` 仅在“联网搜索”开关开启时声明。
- `title` 仅在会话无标题时携带，从 `message_delta.delta.title` 取自动标题；用户手动重命名后不再覆盖。
- 默认不发送 `max_tokens`（与 chat-demo 一致）；设置页保留可选值，留空不发送，需要时按 harness 默认 `256000` 发送。
- `latest_reminder`：chat-demo 每轮请求都会在对应 `user` 消息前插入一条 `{role:"latest_reminder", content}`，内容为「日期,星期,地区,Web,回复语言」。这是服务端的 Chat Engine 扩展，缺失时模型不知道当前日期。服务端强制校验至少 5 个逗号分隔字段（地区段可留空），本工程使用 `YYYY-MM-DD,星期,,Web,中文`（与 chat-demo 未设置地区时的输出一致）。
- 不实现 location（地区/省市）设置。

### 6.4 SSE 解析与事件翻译

- `SseParser` 增量处理 `readyRead` 字节流：按空行分帧，兼容 `\n` 与 `\r\n`；支持 `event:`、多行 `data:` 和 `:` 注释行；注释与任意数据都重置空闲计时器。
- `DeepSeekTranslator` 处理：`message_start`、`content_block_start`、`content_block_delta`（`text_delta`、`thinking_delta`、`signature_delta`、`citations_delta`、`input_json_delta`）、`content_block_stop`、`message_delta`（`stop_reason`、`usage`、`title`）、`message_stop`；`ping` 与未知事件忽略。
- 服务端工具块：
  - `server_tool_use`：`id`、`name`（`deepseek_web_search` / `deepseek_read_url`）、`input`（`search` / `open_page` / `find_in_page` / `read_link`）、`kind`。
  - `web_search_tool_result`：结果数组含 `web_search_result`（`title`、`url`、`snippet`、`site_name`、`site_icon`、`page_age`）或 `web_search_tool_result_error`。
  - `web_fetch_tool_result`：`web_fetch_result`（`url`、`content.title`、正文、`published_at`）或错误；成功时保留 `signature`。
- 文本引用：`text` 块上的 `citations` 与 `citations_delta`，字段为 `web_search_result_location`（`url`、`title`、`cited_text`）。
- 流在 `message_stop` 前结束记为 `STREAM_CLOSED`；`stop_reason: refusal` 时按协议丢弃已下发的思考与正文块，只保留工具块。
- SSE 规范细节与 chat-demo `sse.ts` 保持一致：换行符支持 `\r\n`、`\r`、`\n`；块末尾的单独 `\r` 需等到下一段数据再判断；只含 `data` 的帧才派发；流结束时未以空行结尾的帧丢弃；`retry`、`id` 字段忽略。

### 6.5 错误、超时与重试

- 错误码按 harness 映射：401/403 或鉴权类型 → `AUTH`；402 或配额文本 → `QUOTA`；429 → `RATE_LIMIT`；上下文超限文本 → `CONTEXT_WINDOW_EXCEEDED`；400/413 → `INVALID_REQUEST`；5xx 或 `api_error`/`overloaded_error` → `SERVER`；其他 → `HTTP_<status>`；另含 `TIMEOUT`、`TRANSPORT`、`ABORTED`、`MALFORMED_RESPONSE`、`STREAM_CLOSED`、`CONTENT_REFUSED`、`EMPTY_RESPONSE`。
- 空闲看门狗：`QTimer`，默认 300 秒，任何响应数据或注释到达时重置；超时后 abort 并报 `TIMEOUT`。
- 重试策略参考 harness：最多 5 次，初始 500 ms，上限 10 秒，±10% 抖动；仅对重试安全的错误且尚未输出内容时自动重试；已输出内容后出错改为手动“重试”按钮，避免重复内容。
- 用户点击“停止”调用 `QNetworkReply::abort()`，映射为 `ABORTED`，保留已生成部分内容并恢复输入状态。
- 界面将错误码映射为中文提示，并附带 `request-id`（如响应头或错误信息中存在）。

### 6.6 历史消息回放

- 助手消息保留文本、思考（含 `signature`）、工具块与引用，用于本地展示和后续请求。
- 只有「提问后紧跟可用回答」的轮次才进入上下文：回答状态为 `done` 或 `stopped`、`stop_reason` 不是 `refusal`、且正文非空；报错或没有回答的轮次不回传。
- 回放请求时按 chat-demo `reply.ts` 的 `toAssistantParam` 规则（历史轮次）：
  - 思考块及其签名**不回传**（只有「续写」场景才保留本轮思考，第一版不做续写）。
  - 文本块只回传 `text`，去掉 `citations`；相邻文本块直接拼接，被思考或工具块隔开的文本之间用空行连接。
  - 只回传 `kind == read_link` 的 `server_tool_use` 及其对应的 `web_fetch_tool_result`，且结果必须成功并带有非空 `signature`；缺少有效签名时，调用与结果都不回传。
  - 搜索类工具块（`search` / `deep_search` / `image_search` 等）与 `web_search_tool_result` 不回传。
- 用户消息回放：无附件时 `content` 直接是字符串；有附件时为块数组，**文件块在前、文本块在后**。历史提问既无文字、附件又都没有 `serverId` 时，该轮连同回答一起省略。`file_id` 失效由 `AttachmentManager` 在发送前/重试时补齐。
- 每轮前按上文规则插入 `latest_reminder`，内容与上一轮相同时不重复插入。

### 6.7 联网搜索

- 输入区提供“联网搜索”开关，状态持久化；开启时请求追加 `deepseek_web_search`，`deepseek_read_url` 始终存在。
- 助手消息内显示工具步骤时间线：搜索查询、打开/阅读链接及状态（进行中/完成/失败）；来源卡片展示站点名称、日期、标题、摘要；点击引用角标 `[citation:N]` 或来源卡片用系统浏览器打开链接。
- `SearchPanel` 以右侧或底部抽屉形式展示当前回答的来源列表；切换来源入口时替换内容。
- 第一版不解析/展示 `web_fetch_result` 的整页正文，仅展示标题、链接与状态；保留块结构供回放签名使用。

### 6.8 附件

- 支持方式：文件选择按钮、拖拽到输入区、剪贴板粘贴图片。
- 扩展名白名单：移植 `src/services/uploadExts.ts` 的 `ACCEPT_FILE_EXTS` 全量清单（图片、PDF、Office、文本/代码、电子书等；不含 heic/heif）。
- 限制：单会话草稿最多 50 个文件；`user_data` 上限 32 MB，其余（图片及需要版面解析的文档）上限 64 MB；同时最多 3 个上传任务。
- `purpose` 规则：图片不传 `purpose`；`pdf`、`doc`、`docx`、`ppt`、`pptx` 传 `rich_layout_recognition`；其余非图片传 `user_data`；multipart 中 `purpose` 字段排在 `file` 之前。
- 图片处理：读取原图尺寸，长边超过 4096 像素时按比例缩小；JPEG/WebP 优先保持原格式，其余用 PNG；上传副本的文件名后缀与实际编码一致。
- 上传流程：选中/粘贴即入队上传；返回 `FileObject.id` 保存为 `serverId`；失败显示原因与重试按钮；移除草稿附件时取消上传，已上传的尽力调用 `DELETE /files/{file_id}` 释放配额。
- 请求嵌入：用户消息中包含 `{type:"image", source:{type:"file", file_id}}` 或 `{type:"document", source:{type:"file", file_id}}`，文本单独成 `text` 块；无原件的旧附件不进入请求。
- 本地持久化：附件原件保存到 `QStandardPaths::AppDataLocation/attachments/<id>/<原文件名>`，会话 JSON 记录 id、name、size、mime、isImage、serverId、localPath；历史附件在发送前若缺 `serverId` 自动补传。
- `file_id` 失效处理：服务端返回文件类错误时，清空对应附件的 `serverId`，用本地原件重新上传并重发；报错里点名了 `file_id` 就只重置这些，没点名则重置本次请求用到的全部附件；最多重试 2 次，退避 1 秒、2 秒；仍失败则展示原始错误。
- **实测结论（2026-12-28）**：扩展模式下 `document` 文件块可用，真实上传 txt 后 `deepseek-flash` 与 `deepseek-v4-pro` 均能读取内容；chat-demo 类型注释中「扩展模式不支持 document，返回 400」的说法与实测不符。`/models` 元数据标明 `deepseek-v4-pro` 的输入模态只有 `text`，不支持图片输入，应用对 v4-pro 拦截图片附件并保留 document 文件块。

## 7. 界面与交互

- 主窗口：左会话列表、右聊天区；底部输入区；窗口标题使用 `APP_FULL_TITLE`，图标 `:/icon/app_256.ico`。
- 会话列表：新建、重命名、删除、按更新时间排序；首条消息后可自动生成标题。
- 输入区：多行 `QTextEdit`，`Enter` 发送、`Shift+Enter` 换行（与 chat-demo 一致；输入法正在组词时 `Enter` 不发送）；发送中按钮变为“停止”；附件卡片行显示缩略图/文件卡、大小、上传状态、重试与删除；提供“深度思考”“联网搜索”开关。
- 消息展示：用户消息显示文本与附件；助手消息由 `MessageWidget` 组合展示：可折叠思考块、工具步骤时间线、正文 `QTextBrowser`（Markdown 渲染）、引用角标与来源列表、错误条与重试按钮。
- Markdown：使用 `QTextDocument::setMarkdown` 或等价导入，支持标题、列表、引用、链接、表格、代码块；代码块等宽字体并做基础语法高亮（`QSyntaxHighlighter`，先覆盖常用语言或通用高亮）。
- 流式渲染：`QTimer` 约 50 ms 合并刷新，避免每个 delta 触发重绘；自动滚动仅在用户位于底部附近时进行。
- 设置对话框：通用设置（思考默认值、联网搜索默认值、可选 `max_tokens`、数据目录入口）、模型页（提供商卡片与 API 密钥，可“获取可用模型”调用 `/models` 校验并拉取模型列表）、数据管理页；显示“API Key 明文保存在本机配置文件”的提示。
- 关于对话框：显示 `app_info.h` 元信息。
- 主题：第一版沿用 Fusion 浅色主题，QSS 集中管理；深色主题后续。

## 8. 持久化

- `AppSettings`：`QSettings` INI 格式，组织名 `lch`、应用名 `ai_chat`；键包括 `api/key`、`api/base_url`、`model`、`thinking`、`search`、`max_tokens`、`sider/collapsed`、`window/geometry` 等。
- `SessionStore`：`QStandardPaths::AppDataLocation/sessions/<id>.json`，用 `QJsonDocument` 手工序列化；写入使用 `QSaveFile` 原子替换；启动加载摘要列表与最近会话，按需读取完整消息。
- 会话 JSON 保存消息块、思考 `signature`、引用、工具块与用量；不保存 API Key。
- 附件原件保存在 `AppDataLocation/attachments`，不放进会话 JSON。

## 9. 实施步骤

1. **计划文档**：创建 `docs/` 并写入本文件。
2. **工程骨架**：在 Qt Creator 确认 `Qt 6.12.1 MinGW 64-bit` 套件可用；创建 `ai_chat.pro`、`app_info.h`、`.rc`、`app.manifest`、`resources.qrc`、`icon/app_256.ico`、`main.cpp`、`main_window`，先编译出空窗口。
3. **LLM 层**：实现 `LlmError`、`StreamChunk`/`LlmAdapter`、`SseParser`、`DeepSeekTranslator`、`RetryPolicy`、`DeepSeekAdapter` 与 `tests/` 单元测试。
4. **数据层**：实现 `AppSettings`、`Session`/`SessionStore`、原子保存与加载。
5. **附件层**：实现 `AttachmentManager`、扩展名校验、图片缩放、multipart 上传、删除、队列与 `file_id` 补传。
6. **控制层与核心 UI**：实现 `ChatController`、会话列表、输入区、消息展示、思考折叠、停止/重试、设置对话框与 API Key 校验。
7. **联网搜索 UI**：实现工具时间线、引用角标、来源面板与来源卡片、联网搜索开关；补齐 Markdown 与代码高亮样式。
8. **收尾与打包**：补 `README.md`、`AGENTS.md`、`docs/README.zh_CN.md`、打包配置；Release 构建并用 `windeployqt` 收集运行库，按现有工程方式打包。

## 10. 验证

### 10.1 构建

在纯 cmd（不要用 Git Bash 跑 qmake，避免 `QMAKE_DEL_FILE` 生成 `rm -f`）执行：

```cmd
set PATH=D:\sw\Qt6.12.0\6.12.1\mingw_64\bin;D:\sw\Qt6.12.0\Tools\mingw1510_64\bin;C:\Windows\System32;C:\Windows
cd /d E:\code\qt\ai_chat
D:\sw\Qt6.12.0\6.12.1\mingw_64\bin\qmake.exe ai_chat.pro -spec win32-g++
mingw32-make.exe -j4
```

若 Qt Creator 套件绑定的不是 `mingw1510_64`，以套件实际编译器目录为准。产物为 `release/ai_chat.exe`。

### 10.2 单元测试

- `SseParser`：分帧、CRLF、多行 data、注释、跨包拆分、未知字段。
- `DeepSeekTranslator`：文本/思考/签名/引用增量、三类服务端工具块、`message_delta` 的 `title` 与 `usage`、`refusal` 清理、流提前结束。
- 请求序列化：历史只回放 `read_link` 工具块、思考签名保留、附件块与 `anthropic-beta` 头条件。
- 附件校验：扩展名、32/64 MB 上限、50 个数量上限、purpose 映射、图片长边缩放规则。
- `RetryPolicy`：可重试错误集合、退避上限与抖动。

### 10.3 手工验收

- 正确 Key：设置页校验通过；发送后流式逐字显示；思考块可折叠；`message_stop` 正常收尾。
- 错误 Key、断网、429/5xx：显示对应中文错误，不崩溃；重试按钮可用。
- 流式过程中点击停止：保留部分内容，输入区恢复。
- 联网搜索：查询/阅读链接步骤状态正确；正文引用角标可点击；来源面板展示站点、标题、摘要；关闭搜索开关后不再发送搜索工具。
- 附件：图片缩放与预览、PDF/Office/文本上传、拖拽与粘贴、超限/不支持格式提示、上传失败重试、删除附件、`file_id` 失效自动补传。
- `latest_reminder`：请求体中每轮前有一条 `latest_reminder`；模型能回答「今天是几号」。
- 会话：新建、重命名、删除、自动标题；关闭重启后历史、思考、工具块、引用与附件元数据保留。
- 真实 API 冒烟测试需要用户提供 API Key 并确认后再发起请求。

## 11. 风险与待确认

1. Qt 6.12.1 MinGW 64 位已安装（`D:\sw\Qt6.12.0\6.12.1\mingw_64`），开工前需确认 Qt Creator 已自动识别该套件；若没有，手动添加 qmake 路径 `D:\sw\Qt6.12.0\6.12.1\mingw_64\bin\qmake.exe`。
2. 扩展模式下 `document` 块已用真实 Key 验证可用（2026-12-28），无需改为本地提取文本；`deepseek-v4-pro` 输入模态仅 `text`，图片输入不支持。
3. `deepseek-flash` / `deepseek-v4-pro` 与服务端工具协议可能随 API 更新变化；实现中用真实请求确认模型 ID 与字段兼容性。
4. 第一版不实现 location 设置、语音、数学公式、Mermaid、消息分支与续写、自动更新；如需可另开阶段。历史 ZIP 导入导出已实现，导入时只保留当前分支，非当前分支、原工具调用 ID、附件非图片原件不会还原。
5. API Key 明文保存在 `QSettings` INI 文件，属于已确认接受的折中。
6. 原生 Markdown 渲染能力有限，复杂 HTML/公式/Mermaid 无法与浏览器版完全一致；第一版保证常用 Markdown 与代码块可用。
