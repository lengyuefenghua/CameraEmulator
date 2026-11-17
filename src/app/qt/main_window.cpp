#include "app/qt/main_window.hpp"

#include "app/qt/log_panel.hpp"
#include "app/qt/new_camera_dialog.hpp"
#include "app/qt/property_editor.hpp"
#include "core/validation.hpp"
#include "core/config_json.hpp"
#include "infra/logging.hpp"
#include "protocol/genicam_xml_generator.hpp"

#include <QAction>
#include <QActionGroup>
#include <QByteArray>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStatusBar>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <utility>

namespace camera::app {
namespace {

// 相机列表项只保留稳定键；显示文本由主窗口拼装。
constexpr int kKeyRole = Qt::UserRole + 1;

QString log_level_name(spdlog::level::level_enum level) {
    const auto name = spdlog::level::to_string_view(level);
    return QString::fromLatin1(name.data(), static_cast<int>(name.size()));
}

QFrame* make_card(QWidget* parent) {
    auto* card = new QFrame(parent);
    card->setObjectName(QStringLiteral("card"));
    return card;
}

QLabel* field_label(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("fieldLabel"));
    return label;
}

} // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("GigE Vision 相机模拟器"));
    resize(1280, 820);
    buildMenus();
    buildUi();
    subscribeLogs();

    connect(&statusTimer_, &QTimer::timeout, this, &MainWindow::refreshStatus);
    statusTimer_.start(500);

    importLegacy();
    refreshCameras();
    if (!cameras_.empty()) selectCamera(QString::fromStdString(cameras_.front().key));
    camera::infra::Logging::write(spdlog::level::info, "MainWindow", "startup", "camera library loaded");
}

MainWindow::~MainWindow() {
    if (logSubscription_ != 0) camera::infra::Logging::unsubscribe(logSubscription_);
    if (startThread_.joinable()) startThread_.join();
}

void MainWindow::buildMenus() {
    const auto add = [this](QMenu* menu, const QString& text, const QKeySequence& shortcut,
                            auto handler) {
        auto* action = menu->addAction(text);
        if (!shortcut.isEmpty()) action->setShortcut(shortcut);
        connect(action, &QAction::triggered, this, handler);
        return action;
    };

    auto* file = menuBar()->addMenu(QStringLiteral("文件"));
    add(file, QStringLiteral("新建虚拟相机…"), QKeySequence::New, [this] { createCamera(); });
    add(file, QStringLiteral("导入相机配置…"), QKeySequence{}, [this] {
        const auto path = QFileDialog::getOpenFileName(this, QStringLiteral("导入相机配置"));
        if (path.isEmpty()) return;
        QFile fileHandle(path);
        if (!fileHandle.open(QIODevice::ReadOnly)) {
            showError(QStringLiteral("导入失败"), QStringLiteral("无法读取所选文件。"));
            return;
        }
        try {
            auto config = core::config_from_json(fileHandle.readAll().toStdString());
            const auto camerasDir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("cameras"));
            config.id = core::CameraLibrary::new_key(camerasDir.toStdString());
            const auto name = config.name;
            if (!saveConfigChecked(allocateTemplateConfig(config))) {
                camera::infra::Logging::write(spdlog::level::err, "MainWindow", "import",
                                              "path=" + path.toStdString() + " reason=save-rejected");
                return;
            }
            camera::infra::Logging::write(spdlog::level::info, "MainWindow", "import",
                                          "path=" + path.toStdString() + " name=" + name);
            refreshCameras();
        } catch (const std::exception& exception) {
            camera::infra::Logging::write(spdlog::level::err, "MainWindow", "import",
                                          "path=" + path.toStdString() + " reason=" + exception.what());
            showError(QStringLiteral("导入失败"), QString::fromUtf8(exception.what()));
        }
    });
    add(file, QStringLiteral("导出当前相机配置…"), QKeySequence{}, [this] { exportCamera(); });
    file->addSeparator();
    add(file, QStringLiteral("退出"), QKeySequence::Quit, [this] { close(); });

    auto* edit = menuBar()->addMenu(QStringLiteral("编辑"));
    add(edit, QStringLiteral("查找参数"), QKeySequence::Find, [this] {
        if (auto* search = editor_->findChild<QLineEdit*>()) search->setFocus();
    });
    add(edit, QStringLiteral("全部展开"), QKeySequence{}, [this] {
        if (auto* tree = editor_->findChild<QTreeWidget*>()) tree->expandAll();
    });
    add(edit, QStringLiteral("全部折叠"), QKeySequence{}, [this] {
        if (auto* tree = editor_->findChild<QTreeWidget*>()) tree->collapseAll();
    });

    auto* cameraMenu = menuBar()->addMenu(QStringLiteral("相机"));
    add(cameraMenu, QStringLiteral("启动"), QKeySequence(Qt::Key_F5), [this] { startCamera(); });
    add(cameraMenu, QStringLiteral("停止"), QKeySequence(Qt::SHIFT | Qt::Key_F5), [this] { stopCamera(); });
    cameraMenu->addSeparator();
    add(cameraMenu, QStringLiteral("软触发一次"), QKeySequence(Qt::Key_F6), [this] {
        if (!running_) return;
        std::string error;
        if (!engineClient_.backend().write_feature("TriggerSoftware", 1, error)) {
            showError(QStringLiteral("软触发失败"), QString::fromStdString(error));
        }
    });
    cameraMenu->addSeparator();
    add(cameraMenu, QStringLiteral("刷新列表"), QKeySequence::Refresh, [this] { refreshCameras(); });
    add(cameraMenu, QStringLiteral("XML 预览…"), QKeySequence{}, [this] { showXml(); });

    auto* view = menuBar()->addMenu(QStringLiteral("视图"));
    auto* listAction = view->addAction(QStringLiteral("相机列表"));
    listAction->setCheckable(true);
    listAction->setChecked(true);
    connect(listAction, &QAction::toggled, this, [this](bool visible) { leftPanel_->setVisible(visible); });
    auto* editorAction = view->addAction(QStringLiteral("参数编辑器"));
    editorAction->setCheckable(true);
    editorAction->setChecked(true);
    connect(editorAction, &QAction::toggled, this, [this](bool visible) { editor_->setVisible(visible); });
    auto* logAction = view->addAction(QStringLiteral("系统日志"));
    logAction->setCheckable(true);
    logAction->setChecked(true);
    connect(logAction, &QAction::toggled, this, [this](bool visible) { logPanel_->setVisible(visible); });
    view->addSeparator();
    add(view, QStringLiteral("恢复默认布局"), QKeySequence{}, [this, logAction] {
        leftPanel_->setVisible(true);
        editor_->setVisible(true);
        logPanel_->setVisible(true);
        logAction->setChecked(true);
    });

    auto* tools = menuBar()->addMenu(QStringLiteral("工具"));
    add(tools, QStringLiteral("模拟器设置…"), QKeySequence(QStringLiteral("Ctrl+,")), [this] { showSettings(); });
    auto* levelMenu = tools->addMenu(QStringLiteral("日志级别"));
    auto* levelGroup = new QActionGroup(this);
    const std::vector<std::pair<spdlog::level::level_enum, QString>> levels{
        {spdlog::level::trace, QStringLiteral("Trace")}, {spdlog::level::debug, QStringLiteral("Debug")},
        {spdlog::level::info, QStringLiteral("Info")},   {spdlog::level::warn, QStringLiteral("Warn")},
        {spdlog::level::err, QStringLiteral("Error")}};
    for (const auto& [level, text] : levels) {
        auto* action = levelMenu->addAction(text);
        action->setCheckable(true);
        action->setChecked(camera::infra::Logging::level() == level);
        levelGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, level] { saveLogLevel(level); });
    }
    tools->addSeparator();
    add(tools, QStringLiteral("清空日志"), QKeySequence{}, [this] { logPanel_->clear(); });
    add(tools, QStringLiteral("打开数据目录"), QKeySequence{}, [this] {
        QMessageBox::information(this, QStringLiteral("数据目录"),
                                 QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("cameras")));
    });
    add(tools, QStringLiteral("打开日志目录"), QKeySequence{}, [this] {
        QMessageBox::information(this, QStringLiteral("日志目录"),
                                 QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("logs")));
    });

    auto* help = menuBar()->addMenu(QStringLiteral("帮助"));
    add(help, QStringLiteral("快捷键说明"), QKeySequence{}, [this] {
        QMessageBox::information(this, QStringLiteral("快捷键"),
                                 QStringLiteral("F5 启动　Shift+F5 停止　F6 软触发\nCtrl+N 新建　F2 重命名　Del 删除"));
    });
    add(help, QStringLiteral("关于"), QKeySequence{}, [this] {
        QMessageBox::about(this, QStringLiteral("关于"),
                           QStringLiteral("GigE Vision 相机模拟器\n虚拟相机库 + 属性编辑器 + 系统日志"));
    });
}

void MainWindow::buildUi() {
    auto* splitter = new QSplitter(this);

    leftPanel_ = new QWidget(splitter);
    auto* leftLayout = new QVBoxLayout(leftPanel_);
    leftLayout->setContentsMargins(12, 12, 8, 12);
    auto* header = new QHBoxLayout();
    auto* title = new QLabel(QStringLiteral("虚拟相机"), leftPanel_);
    title->setObjectName(QStringLiteral("sectionTitle"));
    auto* addButton = new QPushButton(QStringLiteral("+"), leftPanel_);
    addButton->setObjectName(QStringLiteral("iconButton"));
    addButton->setFixedSize(28, 26);
    header->addWidget(title);
    header->addStretch(1);
    header->addWidget(addButton);
    leftLayout->addLayout(header);
    cameraList_ = new QListWidget(leftPanel_);
    cameraList_->setContextMenuPolicy(Qt::CustomContextMenu);
    leftLayout->addWidget(cameraList_, 1);
    emptyHint_ = new QLabel(QStringLiteral("还没有虚拟相机\n点击右上角 ＋ 新建"), leftPanel_);
    emptyHint_->setObjectName(QStringLiteral("muted"));
    emptyHint_->setAlignment(Qt::AlignCenter);
    emptyHint_->setVisible(false);
    leftLayout->addWidget(emptyHint_);
    connect(addButton, &QPushButton::clicked, this, [this] { createCamera(); });

    editor_ = new PropertyEditor(splitter);

    rightPanel_ = new QWidget(splitter);
    auto* rightLayout = new QVBoxLayout(rightPanel_);
    rightLayout->setContentsMargins(8, 12, 12, 12);
    rightLayout->setSpacing(10);

    auto* card = make_card(rightPanel_);
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(14, 12, 14, 14);
    cardLayout->setSpacing(8);
    auto* titleRow = new QHBoxLayout();
    nameLabel_ = new QLabel(QStringLiteral("未选择相机"), card);
    nameLabel_->setObjectName(QStringLiteral("sectionTitle"));
    stateChip_ = new QLabel(QStringLiteral("已停止"), card);
    stateChip_->setObjectName(QStringLiteral("chip"));
    badgeLabel_ = new QLabel(card);
    badgeLabel_->setObjectName(QStringLiteral("badge"));
    titleRow->addWidget(nameLabel_);
    titleRow->addWidget(badgeLabel_);
    titleRow->addStretch(1);
    titleRow->addWidget(stateChip_);
    cardLayout->addLayout(titleRow);

    const auto row = [card, cardLayout](const QString& label, QLabel*& target) {
        auto* line = new QHBoxLayout();
        line->addWidget(field_label(label, card), 0);
        target = new QLabel(QStringLiteral("—"), card);
        target->setObjectName(QStringLiteral("muted"));
        line->addWidget(target, 1);
        cardLayout->addLayout(line);
    };
    row(QStringLiteral("适配器"), adapterLabel_);
    row(QStringLiteral("主机端"), hostLabel_);
    row(QStringLiteral("相机端"), cameraAddressLabel_);
    row(QStringLiteral("节拍"), rateLabel_);
    row(QStringLiteral("帧统计"), frameLabel_);

    auto* buttons = new QHBoxLayout();
    startButton_ = new QPushButton(QStringLiteral("启动"), card);
    startButton_->setObjectName(QStringLiteral("primary"));
    stopButton_ = new QPushButton(QStringLiteral("停止"), card);
    stopButton_->setEnabled(false);
    buttons->addWidget(startButton_);
    buttons->addWidget(stopButton_);
    buttons->addStretch(1);
    cardLayout->addLayout(buttons);
    connect(startButton_, &QPushButton::clicked, this, [this] { startCamera(); });
    connect(stopButton_, &QPushButton::clicked, this, [this] { stopCamera(); });
    rightLayout->addWidget(card);

    logPanel_ = new LogPanel(camera::infra::Logging::level(), rightPanel_);
    rightLayout->addWidget(logPanel_, 1);

    splitter->addWidget(leftPanel_);
    splitter->addWidget(editor_);
    splitter->addWidget(rightPanel_);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 3);
    splitter->setStretchFactor(2, 1);
    setCentralWidget(splitter);
    statusBar()->showMessage(QStringLiteral("就绪 · 数据目录 cameras · 启动相机将创建专属 Wintun 适配器"));

    connect(cameraList_, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* item) {
        if (!item) return;
        selectCamera(item->data(kKeyRole).toString());
    });
    connect(cameraList_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem*) {
        if (running_) stopCamera();
        else startCamera();
    });
    // 持久快捷键挂在相机列表上：只在列表获得焦点时生效，避免吞掉属性编辑器里的 F2/Del。
    auto* renameShortcut = new QAction(cameraList_);
    renameShortcut->setShortcut(QKeySequence(Qt::Key_F2));
    renameShortcut->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    cameraList_->addAction(renameShortcut);
    connect(renameShortcut, &QAction::triggered, this, &MainWindow::renameCamera);
    auto* deleteShortcut = new QAction(cameraList_);
    deleteShortcut->setShortcut(QKeySequence::Delete);
    deleteShortcut->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    cameraList_->addAction(deleteShortcut);
    connect(deleteShortcut, &QAction::triggered, this, &MainWindow::deleteCamera);
    connect(cameraList_, &QListWidget::customContextMenuRequested, this, [this](const QPoint& point) {
        auto* item = cameraList_->itemAt(point);
        if (!item) return;
        cameraList_->setCurrentItem(item);
        QMenu menu(this);
        menu.addAction(running_ ? QStringLiteral("停止") : QStringLiteral("启动"), this,
                       running_ ? &MainWindow::stopCamera : &MainWindow::startCamera);
        menu.addSeparator();
        menu.addAction(QStringLiteral("新建虚拟相机…"), this, &MainWindow::createCamera);
        menu.addAction(QStringLiteral("复制相机"), this, &MainWindow::duplicateCamera);
        auto* rename = menu.addAction(QStringLiteral("重命名…"), this, &MainWindow::renameCamera);
        Q_UNUSED(rename);
        menu.addAction(QStringLiteral("删除…"), this, &MainWindow::deleteCamera);
        menu.addSeparator();
        menu.addAction(QStringLiteral("导出配置…"), this, &MainWindow::exportCamera);
        menu.exec(cameraList_->viewport()->mapToGlobal(point));
    });

    connect(editor_, &PropertyEditor::configEdited, this, [this](const core::CameraConfig& edited) {
        if (running_) {
            camera::infra::Logging::write(spdlog::level::warn, "MainWindow", "config-edit",
                                          "运行中拒绝修改相机配置 camera=" + edited.id);
            QTimer::singleShot(0, this, [this] { editor_->setConfig(activeConfig_, true); });
            return;
        }
        const auto validation = core::validate(edited);
        if (!validation.valid()) {
            camera::infra::Logging::write(spdlog::level::warn, "MainWindow", "config-edit",
                                          "camera=" + edited.id + " reason=" + validation.errors.front());
            statusBar()->showMessage(QString::fromStdString(validation.errors.front()), 5000);
            // 延迟恢复已保存值，避免在编辑器控件信号栈内销毁控件。
            QTimer::singleShot(0, this, [this] { editor_->setConfig(activeConfig_, false); });
            return;
        }
        if (!saveConfigChecked(edited)) {
            QTimer::singleShot(0, this, [this] { editor_->setConfig(activeConfig_, false); });
            return;
        }
        if (edited.sensorWidth != activeConfig_.sensorWidth || edited.sensorHeight != activeConfig_.sensorHeight) {
            const auto sensorWidth = edited.sensorWidth != 0 ? edited.sensorWidth : edited.width;
            const auto sensorHeight = edited.sensorHeight != 0 ? edited.sensorHeight : edited.height;
            camera::infra::Logging::write(
                spdlog::level::info, "MainWindow", "sensor-size",
                "传感器尺寸默认值已保存 camera=" + edited.id + " width=" + std::to_string(sensorWidth) +
                    " height=" + std::to_string(sensorHeight));
        } else {
            camera::infra::Logging::write(spdlog::level::info, "MainWindow", "config-edit",
                                          "相机定义或客户端默认值已保存 camera=" + edited.id);
        }
        activeConfig_ = edited;
        refreshCameras(false);
    });
    connect(editor_, &PropertyEditor::featureWriteRequested, this,
            [this](const QString& name, quint32 value) {
                if (!running_) return;
                std::string error;
                if (!engineClient_.backend().write_feature(name.toStdString(), value, error)) {
                    camera::infra::Logging::write(spdlog::level::warn, "MainWindow", "feature-write",
                                                  "feature=" + name.toStdString() + " reason=" + error);
                    // 延迟重建，避免在编辑器控件信号栈内销毁控件。
                    QTimer::singleShot(0, this, [this] {
                        editor_->setConfig(activeConfig_, true);
                        showError(QStringLiteral("参数写入失败"), QStringLiteral("参数被相机拒绝，已恢复原值。"));
                    });
                    return;
                }
                updateSelectionUi();
            });
    connect(editor_, &PropertyEditor::message, this, [this](const QString& text, bool error) {
        camera::infra::Logging::write(error ? spdlog::level::warn : spdlog::level::info, "MainWindow",
                                      "editor", text.toStdString());
        statusBar()->showMessage(text, 4000);
    });
    editor_->setFeatureReader([this](const QString& name, quint32& value) {
        std::uint32_t readValue{};
        if (engineClient_.backend().read_feature(name.toStdString(), readValue)) {
            value = readValue;
            return true;
        }
        const auto nowTs = std::chrono::steady_clock::now();
        if (lastReadFailureFeature_ != name || nowTs - lastReadFailureAt_ > std::chrono::seconds(30)) {
            lastReadFailureFeature_ = name;
            lastReadFailureAt_ = nowTs;
            camera::infra::Logging::write(spdlog::level::warn, "MainWindow", "feature-read",
                                          "camera=" + activeConfig_.id + " feature=" + name.toStdString() +
                                              " reason=unavailable");
        }
        return false;
    });

    updateSelectionUi();
}

void MainWindow::subscribeLogs() {
    logSubscription_ = camera::infra::Logging::subscribe(
        [this](spdlog::level::level_enum level, const std::string& line) {
            const auto text = QString::fromStdString(line);
            QMetaObject::invokeMethod(
                this, [this, level, text] { appendLog(level, text); }, Qt::QueuedConnection);
        });
}

void MainWindow::appendLog(spdlog::level::level_enum level, const QString& text) {
    logPanel_->append(level, text);
}

void MainWindow::importLegacy() {
    const auto camerasDir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("cameras"));
    const auto legacyDir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("virtual-cameras"));
    const auto result = core::CameraLibrary::import_legacy(camerasDir.toStdString(), legacyDir.toStdString());
    for (const auto& detail : result.skippedDetails) {
        camera::infra::Logging::write(spdlog::level::warn, "MainWindow", "import-legacy", detail);
    }
    if (result.imported != 0 || result.skipped != 0) {
        camera::infra::Logging::write(spdlog::level::info, "MainWindow", "import-legacy",
                                      "imported=" + std::to_string(result.imported) +
                                          " skipped=" + std::to_string(result.skipped));
    }
}

void MainWindow::refreshCameras(bool resetEditor) {
    const auto camerasDir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("cameras"));
    cameras_ = core::CameraLibrary::scan(camerasDir.toStdString());
    const auto previous = selectedKey_;
    {
        // 重建列表时屏蔽选中信号，避免编辑器在用户编辑过程中被重置。
        const QSignalBlocker blocker(cameraList_);
        cameraList_->clear();
        for (const auto& camera : cameras_) {
            auto* item = new QListWidgetItem(cameraList_);
            const auto sensor = camera.config.sensorType == core::SensorType::Line ? QStringLiteral("线阵")
                                                                                  : QStringLiteral("面阵");
            const auto color = camera.config.pixelFormat == core::PixelFormat::Mono8 ? QStringLiteral("黑白")
                                                                                      : QStringLiteral("彩色");
            const auto state = running_ && QString::fromStdString(camera.key) == selectedKey_
                                   ? QStringLiteral("● 运行中")
                                   : (camera.usable ? QStringLiteral("● 已停止") : QStringLiteral("● 配置损坏"));
            item->setText(QStringLiteral("%1    [%2][%3]  %4")
                              .arg(QString::fromStdString(camera.config.name), sensor, color, state));
            item->setData(kKeyRole, QString::fromStdString(camera.key));
            item->setToolTip(QString::fromStdString(camera.error));
        }
        for (int row = 0; row < cameraList_->count(); ++row) {
            if (cameraList_->item(row)->data(kKeyRole).toString() == previous) {
                cameraList_->setCurrentRow(row);
                break;
            }
        }
    }
    if (resetEditor && !previous.isEmpty()) selectCamera(previous);
    emptyHint_->setVisible(cameras_.empty());
    updateSelectionUi();
}

const core::LibraryCamera* MainWindow::selectedCamera() const {
    const auto key = selectedKey_.toStdString();
    const auto it = std::find_if(cameras_.begin(), cameras_.end(),
                                 [&key](const auto& camera) { return camera.key == key; });
    return it == cameras_.end() ? nullptr : &*it;
}

void MainWindow::selectCamera(const QString& key) {
    if (key.isEmpty()) return;
    // 运行中只允许保持当前相机：切换会让状态卡与实际运行的相机不一致。
    if (running_ && !selectedKey_.isEmpty() && key != selectedKey_) {
        statusBar()->showMessage(QStringLiteral("请先停止当前相机再切换"), 4000);
        for (int row = 0; row < cameraList_->count(); ++row) {
            if (cameraList_->item(row)->data(kKeyRole).toString() == selectedKey_) {
                const QSignalBlocker blocker(cameraList_);
                cameraList_->setCurrentRow(row);
                break;
            }
        }
        return;
    }
    selectedKey_ = key;
    const auto* camera = selectedCamera();
    if (!camera) return;
    activeConfig_ = camera->config;
    if (!running_) {
        // 编辑用配置从磁盘读回，保证与服务端一致。
        editor_->setConfig(activeConfig_, false);
    }
    if (!camera->usable) {
        camera::infra::Logging::write(spdlog::level::warn, "MainWindow", "select",
                                      "camera=" + camera->key + " reason=" + camera->error);
        statusBar()->showMessage(
            QStringLiteral("配置损坏：%1").arg(QString::fromStdString(camera->error)), 8000);
    }
    updateSelectionUi();
    camera::infra::Logging::write(spdlog::level::info, "MainWindow", "select",
                                  "camera=" + camera->key + " name=" + activeConfig_.name);
}

void MainWindow::updateSelectionUi() {
    const auto* camera = selectedCamera();
    if (!camera) {
        nameLabel_->setText(QStringLiteral("未选择相机"));
        badgeLabel_->setText({});
        badgeLabel_->setVisible(false);
        updateStateChip(QStringLiteral("已停止"), QStringLiteral("chipStopped"));
        adapterLabel_->setText(QStringLiteral("—"));
        hostLabel_->setText(QStringLiteral("—"));
        cameraAddressLabel_->setText(QStringLiteral("—"));
        rateLabel_->setText(QStringLiteral("—"));
        frameLabel_->setText(QStringLiteral("—"));
        startButton_->setEnabled(false);
        stopButton_->setEnabled(false);
        return;
    }
    const auto lineScan = activeConfig_.sensorType == core::SensorType::Line;
    nameLabel_->setText(QString::fromStdString(activeConfig_.name));
    badgeLabel_->setText(QStringLiteral("  %1  %2")
                             .arg(lineScan ? QStringLiteral("线阵") : QStringLiteral("面阵"),
                                  activeConfig_.pixelFormat == core::PixelFormat::Mono8 ? QStringLiteral("黑白")
                                                                                        : QStringLiteral("彩色")));
    badgeLabel_->setVisible(true);
    startButton_->setEnabled(!running_ && camera->usable);
    stopButton_->setEnabled(running_);
    rateLabel_->setText(lineScan ? QStringLiteral("行频 %1 Hz").arg(activeConfig_.frameRate)
                                 : QStringLiteral("帧率 %1 fps").arg(activeConfig_.frameRate));
    if (!running_) {
        updateStateChip(camera->usable ? QStringLiteral("已停止") : QStringLiteral("配置损坏"),
                        camera->usable ? QStringLiteral("chipStopped") : QStringLiteral("chipError"));
        adapterLabel_->setText(QStringLiteral("—"));
        hostLabel_->setText(QStringLiteral("—"));
        cameraAddressLabel_->setText(QString::fromStdString(activeConfig_.ip.to_string()));
    }
}

void MainWindow::updateStateChip(const QString& text, const QString& style) {
    Q_UNUSED(style);
    stateChip_->setText(text);
}

bool MainWindow::saveConfigChecked(const core::CameraConfig& config) {
    const auto camerasDir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("cameras"));
    std::string error;
    if (!core::CameraLibrary::save(camerasDir.toStdString(), config, error)) {
        camera::infra::Logging::write(spdlog::level::err, "MainWindow", "save-config",
                                      "camera=" + config.id + " reason=" + error);
        showError(QStringLiteral("保存失败"), QString::fromStdString(error));
        return false;
    }
    return true;
}

void MainWindow::saveConfig(const core::CameraConfig& config, bool rebuildList) {
    if (!saveConfigChecked(config)) return;
    activeConfig_ = config;
    camera::infra::Logging::write(spdlog::level::info, "MainWindow", "save-config",
                                  "camera=" + config.id + " name=" + config.name);
    if (rebuildList) refreshCameras();
}

core::CameraConfig MainWindow::allocateTemplateConfig(const core::CameraConfig& base) {
    const auto camerasDir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("cameras"));
    auto config = base;
    config.id = core::CameraLibrary::new_key(camerasDir.toStdString());
    const auto serial = QStringLiteral("VC%1").arg(QString::fromStdString(config.id).mid(4).rightJustified(6, QLatin1Char('0')));
    config.serial = serial.toStdString();
    config.version = "1.0.0";
    config.subnetMask = core::Ipv4Address::parse("255.255.255.0");
    config.gateway = core::Ipv4Address::parse("0.0.0.0");
    config.packetSize = 1400;
    config.heartbeatTimeoutMs = 3000;
    config.imageCache = true;
    // 子网第三段与 GVSP 端口按现有相机顺延，避免复制或新建后地址冲突。
    int nextSubnet = 30;
    int nextPort = 18101;
    for (const auto& camera : cameras_) {
        nextSubnet = std::max(nextSubnet, static_cast<int>(camera.config.ip.c) + 1);
        nextPort = std::max(nextPort, static_cast<int>(camera.config.gvspPort) + 10);
    }
    nextSubnet = std::min(nextSubnet, 250);
    nextPort = std::min(nextPort, 65000);
    config.ip = core::Ipv4Address{198, 18, static_cast<std::uint8_t>(nextSubnet), 2};
    config.gvspPort = static_cast<std::uint16_t>(nextPort);
    config.httpPort = 80;
    return config;
}

void MainWindow::refreshStatus() {
    if (starting_ || !running_) return;
    const auto status = engineClient_.backend().status();
    const auto peer = engineClient_.backend().peer_status();
    if (status.state == core::RuntimeState::Running) {
        updateStateChip(QStringLiteral("采集中"), QStringLiteral("chipRunning"));
    } else if (peer.running) {
        updateStateChip(QStringLiteral("运行中"), QStringLiteral("chipRunning"));
    } else if (!peer.error.empty()) {
        updateStateChip(QStringLiteral("错误"), QStringLiteral("chipError"));
    } else {
        updateStateChip(QStringLiteral("已停止"), QStringLiteral("chipStopped"));
    }
    adapterLabel_->setText(peer.running ? QString::fromStdString(peer.adapterName) : QStringLiteral("—"));
    hostLabel_->setText(peer.running ? QString::fromStdString(peer.hostAddress.to_string()) : QStringLiteral("—"));
    cameraAddressLabel_->setText(QString::fromStdString(activeConfig_.ip.to_string()));
    const auto deltaFrames = status.frameCount - lastFrameCount_;
    lastFrameCount_ = status.frameCount;
    frameLabel_->setText(QStringLiteral("%1 fps · 总帧 %2 · 丢帧 %3")
                             .arg(deltaFrames * 2)
                             .arg(status.frameCount)
                             .arg(status.droppedFrames));
}

void MainWindow::startCamera() {
    if (starting_ || running_) return;
    const auto* camera = selectedCamera();
    if (!camera) {
        showError(QStringLiteral("启动相机"), QStringLiteral("请先选择一台虚拟相机。"));
        return;
    }
    if (!camera->usable) {
        showError(QStringLiteral("配置不可启动"), QString::fromStdString(camera->error));
        return;
    }
    starting_ = true;
    updateStateChip(QStringLiteral("启动中…"), QStringLiteral("chipStarting"));
    startButton_->setEnabled(false);
    const auto config = activeConfig_;
    if (startThread_.joinable()) startThread_.join();
    // Wintun 创建与地址就绪可能耗时数百毫秒，放到后台线程，避免阻塞界面。
    startThread_ = std::thread([this, config] {
        std::string error;
        const bool started = engineClient_.backend().switch_and_start(config, error);
        QMetaObject::invokeMethod(
            this,
            [this, started, error, config] {
                starting_ = false;
                if (!started) {
                    camera::infra::Logging::write(spdlog::level::err, "MainWindow", "start",
                                                  "camera=" + config.id + " reason=" + error);
                    updateStateChip(QStringLiteral("启动失败"), QStringLiteral("chipError"));
                    startButton_->setEnabled(true);
                    showError(QStringLiteral("启动失败"), QString::fromStdString(error));
                    return;
                }
                running_ = true;
                activeConfig_ = config;
                editor_->setConfig(config, true);
                updateSelectionUi();
                updateStateChip(QStringLiteral("运行中"), QStringLiteral("chipRunning"));
                startButton_->setEnabled(false);
                stopButton_->setEnabled(true);
                camera::infra::Logging::write(spdlog::level::info, "MainWindow", "start",
                                              "camera=" + config.id + " name=" + config.name);
                refreshCameras();
                refreshStatus();
            },
            Qt::QueuedConnection);
    });
}

void MainWindow::stopCamera() {
    if (starting_ || !running_) return;
    engineClient_.backend().stop_acquisition();
    engineClient_.backend().stop();
    running_ = false;
    lastFrameCount_ = 0;
    camera::infra::Logging::write(spdlog::level::info, "MainWindow", "stop", "camera=" + activeConfig_.id);
    editor_->setConfig(activeConfig_, false);
    updateSelectionUi();
    refreshCameras();
    updateStateChip(QStringLiteral("已停止"), QStringLiteral("chipStopped"));
    adapterLabel_->setText(QStringLiteral("—"));
    hostLabel_->setText(QStringLiteral("—"));
    startButton_->setEnabled(true);
    stopButton_->setEnabled(false);
}

void MainWindow::createCamera() {
    if (running_) {
        showError(QStringLiteral("新建相机"), QStringLiteral("请先停止当前相机。"));
        return;
    }
    NewCameraDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) return;
    auto config = allocateTemplateConfig(dialog.build());
    if (!saveConfigChecked(config)) return;
    camera::infra::Logging::write(spdlog::level::info, "MainWindow", "create",
                                  "camera=" + config.id + " name=" + config.name);
    refreshCameras();
    selectedKey_ = QString::fromStdString(config.id);
    for (int row = 0; row < cameraList_->count(); ++row) {
        if (cameraList_->item(row)->data(kKeyRole).toString() == selectedKey_) {
            cameraList_->setCurrentRow(row);
            break;
        }
    }
    selectCamera(selectedKey_);
}

void MainWindow::duplicateCamera() {
    const auto* camera = selectedCamera();
    if (!camera) return;
    auto copy = camera->config;
    const auto sourceKey = camera->key;
    // 显示名受 16 字节限制，副本后缀要截断后再校验。
    copy.name = core::truncate_utf8(camera->config.name + " 副本", 16);
    copy = allocateTemplateConfig(copy);
    if (!saveConfigChecked(copy)) return;
    camera::infra::Logging::write(spdlog::level::info, "MainWindow", "duplicate",
                                  "source=" + sourceKey + " copy=" + copy.id);
    refreshCameras();
    selectedKey_ = QString::fromStdString(copy.id);
    for (int row = 0; row < cameraList_->count(); ++row) {
        if (cameraList_->item(row)->data(kKeyRole).toString() == selectedKey_) {
            cameraList_->setCurrentRow(row);
            break;
        }
    }
    selectCamera(selectedKey_);
}

void MainWindow::renameCamera() {
    const auto* camera = selectedCamera();
    if (!camera) return;
    bool ok{};
    const auto text = QInputDialog::getText(this, QStringLiteral("重命名"), QStringLiteral("显示名称"),
                                            QLineEdit::Normal, QString::fromStdString(camera->config.name), &ok);
    if (!ok || text.trimmed().isEmpty()) return;
    auto next = camera->config;
    next.name = text.trimmed().toStdString();
    const auto validation = core::validate(next);
    if (!validation.valid()) {
        showError(QStringLiteral("重命名失败"), QString::fromStdString(validation.errors.front()));
        return;
    }
    if (!saveConfigChecked(next)) return;
    activeConfig_ = next;
    refreshCameras(false);
    camera::infra::Logging::write(spdlog::level::info, "MainWindow", "rename",
                                  "camera=" + next.id + " name=" + next.name);
    editor_->setConfig(next, running_);
}

void MainWindow::deleteCamera() {
    const auto* camera = selectedCamera();
    if (!camera) return;
    // stopCamera 会重建相机列表，先复制出删除所需的键，避免悬空指针。
    const auto key = camera->key;
    const auto name = camera->config.name;
    const auto answer = QMessageBox::question(this, QStringLiteral("删除相机"),
                                              QStringLiteral("确定删除「%1」？").arg(QString::fromStdString(name)));
    if (answer != QMessageBox::Yes) return;
    if (running_) stopCamera();
    const auto camerasDir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("cameras"));
    std::string error;
    if (!core::CameraLibrary::remove(camerasDir.toStdString(), key, error)) {
        camera::infra::Logging::write(spdlog::level::err, "MainWindow", "delete",
                                      "camera=" + key + " reason=" + error);
        showError(QStringLiteral("删除失败"), QString::fromStdString(error));
        return;
    }
    camera::infra::Logging::write(spdlog::level::info, "MainWindow", "delete", "camera=" + key);
    selectedKey_.clear();
    refreshCameras();
    if (!cameras_.empty()) selectCamera(QString::fromStdString(cameras_.front().key));
    else updateSelectionUi();
}

void MainWindow::exportCamera() {
    const auto* camera = selectedCamera();
    if (!camera) return;
    const auto path = QFileDialog::getSaveFileName(this, QStringLiteral("导出相机配置"),
                                                   QString::fromStdString(camera->config.name) + QStringLiteral(".json"),
                                                   QStringLiteral("JSON (*.json)"));
    if (path.isEmpty()) return;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) ||
        file.write(QByteArray::fromStdString(core::config_to_json(camera->config))) < 0 || !file.commit()) {
        camera::infra::Logging::write(spdlog::level::err, "MainWindow", "export", "path=" + path.toStdString());
        showError(QStringLiteral("导出失败"), QStringLiteral("无法写入所选文件。"));
        return;
    }
    camera::infra::Logging::write(spdlog::level::info, "MainWindow", "export",
                                  "camera=" + camera->key + " path=" + path.toStdString());
}

void MainWindow::showXml() {
    std::string xml;
    if (running_) {
        xml = engineClient_.backend().xml_preview();
    } else if (const auto* camera = selectedCamera()) {
        core::RegisterMap map(camera->config);
        xml = protocol::GenicamXmlGenerator::generate(map);
    }
    if (xml.empty()) {
        showError(QStringLiteral("XML 预览"), QStringLiteral("请先选择一台虚拟相机。"));
        return;
    }
    auto* dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(QStringLiteral("GenICam XML 预览"));
    dialog->resize(880, 620);
    auto* layout = new QVBoxLayout(dialog);
    auto* view = new QPlainTextEdit(dialog);
    view->setReadOnly(true);
    view->setPlainText(QString::fromStdString(xml));
    layout->addWidget(view);
    dialog->show();
}

void MainWindow::showSettings() {
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("模拟器设置"));
    auto* form = new QFormLayout(&dialog);
    auto* level = new QComboBox(&dialog);
    for (const auto value : {spdlog::level::trace, spdlog::level::debug, spdlog::level::info,
                             spdlog::level::warn, spdlog::level::err}) {
        level->addItem(log_level_name(value), static_cast<int>(value));
    }
    level->setCurrentIndex(std::max(0, level->findData(static_cast<int>(camera::infra::Logging::level()))));
    auto* directory = new QLabel(QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("cameras")),
                                 &dialog);
    form->addRow(QStringLiteral("日志级别"), level);
    form->addRow(QStringLiteral("数据目录"), directory);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok, &dialog);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(level, &QComboBox::currentIndexChanged, &dialog, [this, level] {
        saveLogLevel(static_cast<spdlog::level::level_enum>(level->currentData().toInt()));
    });
    dialog.exec();
}

void MainWindow::saveLogLevel(spdlog::level::level_enum level) {
    const auto path = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("camera-emulator.json"));
    QSaveFile file(path);
    QJsonObject document;
    document.insert(QStringLiteral("logLevel"), log_level_name(level));
    if (!file.open(QIODevice::WriteOnly) ||
        file.write(QJsonDocument(document).toJson(QJsonDocument::Indented)) < 0 || !file.commit()) {
        camera::infra::Logging::write(spdlog::level::err, "MainWindow", "log-level", "path=" + path.toStdString());
        return;
    }
    camera::infra::Logging::set_level(level);
    camera::infra::Logging::write(spdlog::level::info, "MainWindow", "log-level",
                                  "level=" + log_level_name(level).toStdString());
}

void MainWindow::showError(const QString& title, const QString& text) {
    QMessageBox::warning(this, title, text);
}

} // namespace camera::app
