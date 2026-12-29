QT += core gui widgets network testlib core-private

TEMPLATE = app
TARGET = ai_chat_tests
CONFIG += console testcase c++17
CONFIG -= app_bundle

# 与主工程一致：只生成 release
CONFIG -= debug debug_and_release
CONFIG += release
QMAKE_DEL_FILE = del 2>nul

DESTDIR = release
OBJECTS_DIR = build/obj
MOC_DIR = build/moc
RCC_DIR = build/rcc

INCLUDEPATH += ../user/inc

SOURCES += \
    test_main.cpp \
    sse_parser_test.cpp \
    deepseek_translator_test.cpp \
    request_serialization_test.cpp \
    retry_policy_test.cpp \
    attachment_rules_test.cpp \
    history_archive_test.cpp \
    provider_test.cpp \
    data_dir_test.cpp \
    chat_controller_test.cpp \
    token_stats_test.cpp \
    ../user/src/deepseek_tokenizer.cpp \
    ../user/src/token_stats_tracker.cpp \
    ../user/src/token_stats_line.cpp \
    ../user/src/theme.cpp \
    ../user/src/app_settings.cpp \
    ../user/src/attachment_manager.cpp \
    ../user/src/history_archive.cpp \
    ../user/src/model_provider.cpp \
    ../user/src/session_store.cpp \
    ../user/src/chat_controller.cpp \
    ../user/src/llm/llm_adapter.cpp \
    ../user/src/llm/llm_error.cpp \
    ../user/src/llm/llm_types.cpp \
    ../user/src/llm/sse_parser.cpp \
    ../user/src/llm/deepseek_translator.cpp \
    ../user/src/llm/deepseek_adapter.cpp \
    ../user/src/llm/openai_stream.cpp \
    ../user/src/llm/retry_policy.cpp

HEADERS += \
    ../user/inc/app_settings.h \
    ../user/inc/attachment_manager.h \
    ../user/inc/chat_controller.h \
    ../user/inc/llm/llm_adapter.h \
    ../user/inc/llm/deepseek_adapter.h \
    ../user/inc/deepseek_tokenizer.h \
    ../user/inc/token_stats_tracker.h \
    ../user/inc/token_stats_line.h \
    ../user/inc/theme.h

RESOURCES += ../resources.qrc