#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

#include <exception>
#include <iostream>

#include "app/qt/main_window.hpp"
#include "infra/logging.hpp"

#include <QMainWindow>

int main(int argc, char *argv[]) {
    try {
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
        MainWindow window;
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
