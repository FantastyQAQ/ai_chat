# ai_chat

基于 Qt 6.12.1 (MinGW 64-bit) 与 Qt Widgets 的原生 AI 对话桌面应用。

- 流式对话、深度思考开关、多会话与本地持久化
- 联网搜索与链接读取（工具步骤时间线、引用与来源面板）
- 附件上传：文件选择、拖拽、剪贴板粘贴图片
- Markdown 渲染与代码块基础语法高亮
- API Key 校验（`/models`）

## 构建

在纯 cmd 中执行：

```cmd
set PATH=D:\sw\Qt6.12.0\6.12.1\mingw_64\bin;D:\sw\Qt6.12.0\Tools\mingw1510_64\bin;C:\Windows\System32;C:\Windows
cd /d E:\code\qt\ai_chat
D:\sw\Qt6.12.0\6.12.1\mingw_64\bin\qmake.exe ai_chat.pro -spec win32-g++
mingw32-make.exe -j4
```

产物位于 `release\ai_chat.exe`。

## 单元测试

```cmd
cd /d E:\code\qt\ai_chat\tests
D:\sw\Qt6.12.0\6.12.1\mingw_64\bin\qmake.exe ai_chat_tests.pro -spec win32-g++
mingw32-make.exe -j4
release\ai_chat_tests.exe
```

也可直接运行 `scripts\build_tests.bat`（构建并执行全部测试）。

## 目录

- `user/inc`、`user/src`：应用源码（LLM 层在 `user/inc/llm`、`user/src/llm`）
- `tests/`：单元测试（`test_main.cpp` 汇总 SSE 解析、事件翻译、请求序列化、重试策略、附件规则）
- `docs/`：实施计划与用户说明
- `icon/`、`resources.qrc`：图标（`app_256.png` 为源图）与文档资源
- `scripts/`：`build.bat`、`build_tests.bat`、`deploy.bat`
- `pack/`：打包配置（占位，后续按现有工程方式补齐）

详细说明见 [docs/README.zh_CN.md](docs/README.zh_CN.md)。