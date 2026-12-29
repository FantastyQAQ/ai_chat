# qmake project file for ai_chat (Qt 6.12.1 MinGW 64-bit)

QT += core gui widgets network
# QZipReader / QZipWriter 只在 QtCore 私有头中提供，用于历史会话 ZIP 导入导出
QT += core-private

TEMPLATE = app
TARGET = ai_chat
CONFIG += c++17

# 只生成 release Makefile；与 E:\code\qt 下现有工程保持同一构建约定
CONFIG -= debug debug_and_release
CONFIG += release

# clean 时文件不存在属于正常情况，屏蔽 Windows del 的「找不到」错误输出
QMAKE_DEL_FILE = del 2>nul

DESTDIR = $$PWD/release
OBJECTS_DIR = build/release/obj
MOC_DIR = build/release/moc
RCC_DIR = build/release/rcc
UI_DIR = build/release/ui

INCLUDEPATH += $$PWD/user/inc

SOURCES += \
    user/src/main.cpp \
    user/src/main_window.cpp \
    user/src/about_dialog.cpp \
    user/src/update_notes_dialog.cpp \
    user/src/online_update_dialog.cpp \
    user/src/update_manifest.cpp \
    user/src/update_verifier.cpp \
    user/src/update_downloader.cpp \
    user/src/update_applier.cpp \
    user/src/settings_dialog.cpp \
    user/src/app_settings.cpp \
    user/src/chat_controller.cpp \
    user/src/session_store.cpp \
    user/src/attachment_manager.cpp \
    user/src/session_list_widget.cpp \
    user/src/message_list_widget.cpp \
    user/src/message_widget.cpp \
    user/src/message_nav_bar.cpp \
    user/src/input_widget.cpp \
    user/src/search_panel.cpp \
    user/src/markdown_highlighter.cpp \
    user/src/llm/llm_types.cpp \
    user/src/llm/llm_error.cpp \
    user/src/llm/llm_adapter.cpp \
    user/src/llm/deepseek_adapter.cpp \
    user/src/llm/sse_parser.cpp \
    user/src/llm/deepseek_translator.cpp \
    user/src/llm/retry_policy.cpp \
    user/src/llm/openai_stream.cpp \
    user/src/history_archive.cpp \
    user/src/model_provider.cpp \
    user/src/models_settings_page.cpp \
    user/src/data_settings_page.cpp \
    user/src/deepseek_tokenizer.cpp \
    user/src/token_stats_tracker.cpp \
    user/src/token_stats_line.cpp \
    user/src/theme.cpp

HEADERS += \
    user/inc/app_info.h \
    user/inc/main_window.h \
    user/inc/about_dialog.h \
    user/inc/update_notes_dialog.h \
    user/inc/online_update_dialog.h \
    user/inc/update_config.h \
    user/inc/update_manifest.h \
    user/inc/update_verifier.h \
    user/inc/update_downloader.h \
    user/inc/update_applier.h \
    user/inc/settings_dialog.h \
    user/inc/app_settings.h \
    user/inc/chat_controller.h \
    user/inc/session_store.h \
    user/inc/attachment_manager.h \
    user/inc/session_list_widget.h \
    user/inc/message_list_widget.h \
    user/inc/message_widget.h \
    user/inc/message_nav_bar.h \
    user/inc/input_widget.h \
    user/inc/search_panel.h \
    user/inc/markdown_highlighter.h \
    user/inc/llm/llm_types.h \
    user/inc/llm/llm_error.h \
    user/inc/llm/llm_adapter.h \
    user/inc/llm/deepseek_adapter.h \
    user/inc/llm/sse_parser.h \
    user/inc/llm/deepseek_translator.h \
    user/inc/llm/retry_policy.h \
    user/inc/llm/openai_stream.h \
    user/inc/history_archive.h \
    user/inc/model_provider.h \
    user/inc/models_settings_page.h \
    user/inc/data_settings_page.h \
    user/inc/deepseek_tokenizer.h \
    user/inc/token_stats_tracker.h \
    user/inc/token_stats_line.h \
    user/inc/theme.h

RC_FILE = $$PWD/ai_chat_resource.rc
RC_INCLUDEPATH += $$PWD/user/inc

# 应用程序清单：由 .rc 以资源类型 24 编入 exe，声明 requestedExecutionLevel="asInvoker"
DISTFILES += $$PWD/app.manifest

# app_info.h 改动后强制重新生成资源对象，避免 exe 版本号与窗口标题滞后
QMAKE_PRE_LINK += $$QMAKE_RC -i $$PWD/ai_chat_resource.rc -o $(RES_FILE) --include-dir=$$PWD --include-dir=$$PWD/user/inc

RESOURCES += $$PWD/resources.qrc

# Windows CNG（bcrypt）用于在线更新清单的 RSA 验签，无需 OpenSSL
LIBS += -lbcrypt
