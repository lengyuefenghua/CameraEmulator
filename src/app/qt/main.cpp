#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStyleFactory>

#include <exception>
#include <iostream>

#include "app/qt/main_window.hpp"
#include "infra/logging.hpp"

#include <QMainWindow>

#include <cstdio>
#include <string>
#ifdef _WIN32
#include <crtdbg.h>
#include <windows.h>
#endif

namespace {

// Qt 自身警告/断言统一写入日志与 stderr：调试期间不再弹模态框，便于自动化与事后排查。
void qt_message_handler(QtMsgType type, const QMessageLogContext& context, const QString& message) {
    spdlog::level::level_enum level = spdlog::level::info;
    switch (type) {
    case QtDebugMsg: level = spdlog::level::debug; break;
    case QtInfoMsg: level = spdlog::level::info; break;
    case QtWarningMsg: level = spdlog::level::warn; break;
    case QtCriticalMsg: level = spdlog::level::err; break;
    case QtFatalMsg: level = spdlog::level::critical; break;
    }
    std::string text = message.toStdString();
    if (context.file) {
        text += " (" + std::string(context.file) + ":" + std::to_string(context.line) + ")";
    }
    std::fprintf(stderr, "qt: %s\n", text.c_str());
    camera::infra::Logging::write(level, "Qt", "message", text);
    if (type == QtFatalMsg) std::fflush(stderr);
}

} // namespace

int main(int argc, char *argv[]) {
    try {
#ifdef _WIN32
        // 阻止 CRT/Qt 断言弹出模态对话框，统一交给日志与 stderr。
        _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
        _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
        _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
        _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
        _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
#endif
        qInstallMessageHandler(qt_message_handler);
        QApplication app(argc, argv);
        app.setOrganizationName(QStringLiteral("CameraEmulator"));
        app.setApplicationName(QStringLiteral("CameraEmulator"));
        const auto applicationDirectory = QCoreApplication::applicationDirPath();
        const auto logDirectory = QDir(applicationDirectory).filePath(QStringLiteral("logs"));
        auto level =
#ifdef _DEBUG
            spdlog::level::trace;
#else
            spdlog::level::err;
#endif
        QFile settings(QDir(applicationDirectory).filePath(QStringLiteral("camera-emulator.json")));
        if (settings.open(QIODevice::ReadOnly)) {
            const auto document = QJsonDocument::fromJson(settings.readAll());
            if (document.isObject()) {
                const auto value = document.object().value(QStringLiteral("logLevel")).toString().toStdString();
                const auto parsed = spdlog::level::from_str(value);
                if (parsed != spdlog::level::off) level = parsed;
            }
        } else if (settings.exists()) {
            std::clog << "ERROR Main logging-config 无法读取 EXE 同级配置："
                      << settings.fileName().toStdString() << '\n';
        }
        try {
            camera::infra::Logging::initialize(logDirectory.toStdString(), level);
            camera::infra::Logging::write(spdlog::level::info, "Main", "startup", "camera_emulator started");
        } catch (const std::exception& exception) {
            std::clog << "ERROR Main logging-init " << exception.what() << '\n';
        }
        camera::app::MainWindow window;
        window.show();
        const int result = app.exec();
        camera::infra::Logging::write(spdlog::level::info, "Main", "shutdown", "camera_emulator exited");
        camera::infra::Logging::shutdown();
        return result;
    } catch (const std::exception& exception) {
        camera::infra::Logging::write(spdlog::level::critical, "Main", "unhandled-exception", exception.what());
        std::clog << "FATAL Main unhandled-exception " << exception.what() << '\n';
        camera::infra::Logging::shutdown();
        return 1;
    } catch (...) {
        camera::infra::Logging::write(spdlog::level::critical, "Main", "unhandled-exception", "unknown C++ exception");
        std::clog << "FATAL Main unhandled-exception unknown C++ exception\n";
        camera::infra::Logging::shutdown();
        return 1;
    }
}
