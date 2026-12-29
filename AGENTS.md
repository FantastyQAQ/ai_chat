# AGENTS.md

本文件给后续协助开发的人员/工具说明工程约定。

## 工程约定

- Qt 6.12.1 MinGW 64 位；qmake `.pro` 单工程；`QT += core gui widgets network`；C++17。
- 目录：头文件 `user/inc`，源文件 `user/src`（LLM 层在 `user/inc/llm/`、`user/src/llm/` 子目录），测试 `tests/`，文档 `docs/`，构建/部署脚本 `scripts/`。
- 命名：文件名 snake_case；类名 PascalCase；函数 snake_case（动作 `动词_名词`、判断 `check_`、取值 `get_`、槽 `on_`）；成员 `m_` 前缀；信号 snake_case。
- 注释：头文件声明用 `///`；`.cpp` 中函数与重要定义使用 Doxygen 风格注释块。
- 元信息集中在 `user/inc/app_info.h`，`ai_chat_resource.rc` 引用它生成版本资源。
- 样式：Fusion 浅色主题，QSS 以内联 `setStyleSheet` 为主。
- Qt 6 API：使用 `Qt::SkipEmptyParts`、`QRegularExpression` 等，不要照搬 Qt 5 旧代码。

## 关键模块

- `llm/sse_parser`：增量 SSE 分帧（`\r\n` / `\r` / `\n`、多行 data、注释、末尾 `\r` 等待）。
- `llm/deepseek_translator`：Anthropic 兼容事件 → `StreamChunk` 状态机；处理文本/思考/签名/引用、服务端工具块、`title`、`usage`、`refusal`。
- `llm/deepseek_adapter`：请求体组装、历史回放（仅 `read_link` 工具块）、`latest_reminder`、空闲看门狗、重试、错误分类。
- `llm/retry_policy`：最多 5 次、500ms 起、上限 10s、±10% 抖动；仅在无输出时可自动重试。
- `session_store`：`AppDataLocation/sessions/<id>.json`，`QSaveFile` 原子写入。
- `attachment_manager`：扩展名白名单、32/64 MB 限制、50 个上限、purpose 规则、图片长边 4096 缩放、最多 3 个并发上传。
- `llm/openai_stream`：OpenAI Chat Completions 流 → Messages 风格事件，之后复用 `deepseek_translator`；`deepseek_adapter` 按 `ChatRequest.protocol` 选择端点、鉴权头与请求体。
- `model_provider`：接入协议（`protocol` 命名空间）、提供商配置、内置目录（端点与环境变量来自 chat-demo / deepseek-harness 的 pi-ai 目录）；`app_settings` 以 JSON 保存提供商列表与当前选中模型。
- `chat_controller`：流式合并、停止、错误、`file_id` 失效自动重传（最多 2 次，1s/2s）；附件上传与联网工具仅 DeepSeek 协议使用，非 DeepSeek 协议的图片附件以 base64 内容块内联随请求发送（参考 deepseek-harness pi-ai）。
- `history_archive`：历史会话 ZIP 导入导出，格式为 chat-demo 的 `export_format_version: 3`；基于 QtCore 私有头 `QZipReader` / `QZipWriter`（工程需 `core-private`）；导入先完整校验，再整体替换本地会话与附件，失败回滚。
- `theme`：浅色 / 深色主题；`Theme::adapt` 将现有浅色 GitHub 风格 QSS/HTML 色值映射为深色色值，事件过滤器自动适配新建控件与后续 `setStyleSheet` 并保存浅色原始样式，`Theme::set_dark` 在原进程内即时切换调色板、全部控件样式并发出 `ThemeNotifier::changed` 通知自绘图标/富文本刷新；主题设置保存在 `theme/dark`。
- `deepseek_tokenizer` / `token_stats_tracker` / `token_stats_line`：输入框下方统计胶囊：实时 Token 统计（移植自 dsh-live-token-stats，内置 DeepSeek V4 BPE 词表 `resources/deepseek_v4_tokenizer.bin`、增量切分、DSML 还原、窗口速率/首字延迟/停顿/结算偏差）、会话统计 `sessionStats` 与 Token 用量 `tokenUsage`（对照 deepseek-harness ui-chat / token-meter，计时随消息 `stats` 字段持久化到会话 JSON），由 `ChatController` 的 `token_stats_updated` 信号以 10 Hz 驱动。
- UI：`main_window`、`session_list_widget`、`message_list_widget`、`message_widget`、`input_widget`（含模型选择器）、`search_panel`、`markdown_highlighter`；设置对话框 `settings_dialog` 分为通用设置、`models_settings_page`（模型）与 `data_settings_page`（数据管理）三页。
- 在线更新与更新说明：`online_update_dialog`（检查清单与签名、下载、校验、启动新版本）、`update_manifest` / `update_verifier`（RSA-2048 验签 + SHA256）、`update_downloader`、`update_applier`、`update_config`；`update_notes_dialog` 读取资源里的 `docs/README.zh_CN.md` 更新记录。

## 构建

使用纯 cmd（不要用 Git Bash 运行 qmake，避免 `QMAKE_DEL_FILE` 生成 `rm -f`），命令见 `README.md`；也可运行 `scripts\build.bat`、`scripts\build_tests.bat`、`scripts\deploy.bat`。

## 测试

`tests/ai_chat_tests.pro` 由 `tests/test_main.cpp` 汇总运行：`sse_parser_test.cpp`、`deepseek_translator_test.cpp`、`request_serialization_test.cpp`、`retry_policy_test.cpp`、`attachment_rules_test.cpp`、`history_archive_test.cpp`、`provider_test.cpp`（含本地回环 QTcpServer 流式状态机测试）、`data_dir_test.cpp`、`chat_controller_test.cpp`（套件 key `controller`）。

## 待验证风险

- 扩展模式（`safety_check.level=high`）下 `document` 文件块已实测可用（2026-12-28）；`deepseek-v4-pro` 输入模态仅 `text`（`/models` 元数据），不支持图片输入，仅支持文本与 document 附件。
- `deepseek-flash` / `deepseek-v4-pro` 与服务端工具协议可能随 API 更新变化；`deepseek-v4-pro` 不支持服务端工具、`title` 与 `latest_reminder`。