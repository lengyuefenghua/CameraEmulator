#pragma once

#include "core/camera_library.hpp"
#include "core/camera_model.hpp"
#include "app/qt/engine_client.hpp"

#include <QMainWindow>
#include <QTimer>

#include <spdlog/spdlog.h>

#include <chrono>

#include <cstdint>
#include <thread>
#include <vector>

class QAction;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QSplitter;
class QWidget;

namespace camera::app {

class PropertyEditor;
class LogPanel;

class MainWindow final : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

private:
    EngineClient engineClient_;
    std::thread startThread_;
    bool starting_{};
    bool running_{};
    std::vector<core::LibraryCamera> cameras_;
    QString selectedKey_;
    core::CameraConfig activeConfig_;
    std::uint64_t lastFrameCount_{};
    std::uint64_t logSubscription_{};

    QListWidget* cameraList_{};
    PropertyEditor* editor_{};
    QWidget* rightPanel_{};
    QWidget* leftPanel_{};
    QLabel* nameLabel_{};
    QLabel* badgeLabel_{};
    QLabel* stateChip_{};
    QLabel* adapterLabel_{};
    QLabel* hostLabel_{};
    QLabel* cameraAddressLabel_{};
    QLabel* rateLabel_{};
    QLabel* frameLabel_{};
    QPushButton* startButton_{};
    QPushButton* stopButton_{};
    QLabel* emptyHint_{};
    LogPanel* logPanel_{};
    QString lastReadFailureFeature_;
    std::chrono::steady_clock::time_point lastReadFailureAt_{};
    QTimer statusTimer_;

    void buildMenus();
    void buildUi();
    void subscribeLogs();
    void importLegacy();
    void refreshCameras(bool resetEditor = true);
    void selectCamera(const QString& key);
    void startCamera();
    void stopCamera();
    void createCamera();
    void duplicateCamera();
    void renameCamera();
    void deleteCamera();
    void exportCamera();
    void showXml();
    void showSettings();
    void refreshStatus();
    void updateSelectionUi();
    void updateStateChip(const QString& text, const QString& style);
    void saveConfig(const core::CameraConfig& config, bool rebuildList);
    [[nodiscard]] bool saveConfigChecked(const core::CameraConfig& config);
    void saveLogLevel(spdlog::level::level_enum level);
    void showError(const QString& title, const QString& text);
    void appendLog(spdlog::level::level_enum level, const QString& text);
    core::CameraConfig allocateTemplateConfig(const core::CameraConfig& base);
    [[nodiscard]] const core::LibraryCamera* selectedCamera() const;
};

} // namespace camera::app
