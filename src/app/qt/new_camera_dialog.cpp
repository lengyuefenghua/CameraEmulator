#include "app/qt/new_camera_dialog.hpp"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

namespace camera::app {
namespace {
QString geometry_text(bool lineScan) {
    return lineScan ? QStringLiteral("每行 2048 × 256 行 · 行频 20000 Hz") : QStringLiteral("640 × 480 · 10 fps");
}
} // namespace

NewCameraDialog::NewCameraDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("新建虚拟相机"));
    setModal(true);
    auto* layout = new QVBoxLayout(this);
    layout->setSpacing(12);

    auto* typeGroup = new QGroupBox(QStringLiteral("传感器类型（必选）"), this);
    auto* typeLayout = new QHBoxLayout(typeGroup);
    area_ = new QRadioButton(QStringLiteral("面阵"), typeGroup);
    line_ = new QRadioButton(QStringLiteral("线阵"), typeGroup);
    typeLayout->addWidget(area_);
    typeLayout->addWidget(line_);
    typeLayout->addStretch(1);

    auto* colorGroup = new QGroupBox(QStringLiteral("颜色模式（必选）"), this);
    auto* colorLayout = new QHBoxLayout(colorGroup);
    mono_ = new QRadioButton(QStringLiteral("黑白"), colorGroup);
    color_ = new QRadioButton(QStringLiteral("彩色"), colorGroup);
    colorLayout->addWidget(mono_);
    colorLayout->addWidget(color_);
    colorLayout->addStretch(1);

    auto* form = new QFormLayout();
    name_ = new QLineEdit(this);
    name_->setPlaceholderText(QStringLiteral("例如：面阵黑白-01"));
    form->addRow(QStringLiteral("显示名称"), name_);

    preview_ = new QLabel(this);
    preview_->setObjectName(QStringLiteral("muted"));
    preview_->setWordWrap(true);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    create_ = buttons->addButton(QStringLiteral("创建"), QDialogButtonBox::AcceptRole);
    create_->setObjectName(QStringLiteral("primary"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    layout->addWidget(typeGroup);
    layout->addWidget(colorGroup);
    layout->addLayout(form);
    layout->addWidget(preview_);
    layout->addWidget(buttons);

    connect(area_, &QRadioButton::toggled, this, [this] { refresh(); });
    connect(line_, &QRadioButton::toggled, this, [this] { refresh(); });
    connect(mono_, &QRadioButton::toggled, this, [this] { refresh(); });
    connect(color_, &QRadioButton::toggled, this, [this] { refresh(); });
    connect(name_, &QLineEdit::textChanged, this, [this] { refresh(); });
    refresh();
}

void NewCameraDialog::refresh() {
    const auto typeChosen = area_->isChecked() || line_->isChecked();
    const auto colorChosen = mono_->isChecked() || color_->isChecked();
    const auto nameChosen = !name_->text().trimmed().isEmpty();
    create_->setEnabled(typeChosen && colorChosen && nameChosen);

    const auto lineScan = line_->isChecked();
    const auto pixelFormat = color_->isChecked() ? QStringLiteral("RGB8") : QStringLiteral("Mono8");
    preview_->setText(QStringLiteral("默认参数：%1 · %2 · 图像源 内置灰度网格\n厂商/厂商信息 VirtualCamera · 型号 vc-%3")
                          .arg(geometry_text(lineScan), pixelFormat)
                          .arg(lineScan ? 2048 : 640));
}

core::CameraConfig NewCameraDialog::build() const {
    core::CameraConfig config;
    const auto lineScan = line_->isChecked();
    config.name = name_->text().trimmed().toStdString();
    config.sensorType = lineScan ? core::SensorType::Line : core::SensorType::Area;
    config.vendor = "VirtualCamera";
    config.manufacturerInfo = "VirtualCamera";
    config.version = "1.0.0";
    config.width = lineScan ? 2048u : 640u;
    config.height = lineScan ? 256u : 480u;
    config.sensorWidth = lineScan ? 1u : 0u;
    config.sensorHeight = lineScan ? config.width : 0u;
    config.frameRate = lineScan ? 20000u : 10u;
    config.pixelFormat = color_->isChecked() ? core::PixelFormat::RGB8 : core::PixelFormat::Mono8;
    config.model = "vc-" + std::to_string(config.width);
    config.httpPort = 80;
    config.imageSource = "builtin";
    config.builtinPattern = "gradient";
    config.builtinColor = color_->isChecked();
    return config;
}

} // namespace camera::app
