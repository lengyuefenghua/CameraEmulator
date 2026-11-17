#include "app/qt/property_editor.hpp"


#include "core/config_json.hpp"
#include "core/register_addresses.hpp"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QAbstractItemView>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

#include <algorithm>
#include <map>

namespace camera::app {
namespace {




QString feature_label(const std::string& name) {
    static const std::map<std::string, QString> labels{
        {"Width", QStringLiteral("宽 / 每行像素")},
        {"Height", QStringLiteral("高 / 行数")},
        {"OffsetX", QStringLiteral("偏移 X")},
        {"OffsetY", QStringLiteral("偏移 Y")},
        {"BinningHorizontal", QStringLiteral("水平像素合并")},
        {"BinningVertical", QStringLiteral("垂直像素合并")},
        {"PixelFormat", QStringLiteral("像素格式")},
        {"PayloadSize", QStringLiteral("单帧字节数")},
        {"ReverseX", QStringLiteral("水平翻转")},
        {"ReverseY", QStringLiteral("垂直翻转")},
        {"TestPattern", QStringLiteral("内置图案")},
        {"TestPatternColorMode", QStringLiteral("图案彩色")},
        {"ExposureTime", QStringLiteral("曝光时间")},
        {"ExposureAuto", QStringLiteral("自动曝光")},
        {"Gain", QStringLiteral("增益")},
        {"GainAuto", QStringLiteral("自动增益")},
        {"BlackLevel", QStringLiteral("黑电平")},
        {"Gamma", QStringLiteral("Gamma")},
        {"BalanceWhiteAuto", QStringLiteral("自动白平衡")},
        {"BalanceRatioSelector", QStringLiteral("白平衡通道")},
        {"BalanceRatio", QStringLiteral("白平衡比例")},
        {"AcquisitionMode", QStringLiteral("采集模式")},
        {"AcquisitionFrameRate", QStringLiteral("帧率")},
        {"AcquisitionLineRate", QStringLiteral("行频")},
        {"AcquisitionStart", QStringLiteral("开始采集")},
        {"AcquisitionStop", QStringLiteral("停止采集")},
        {"TriggerSelector", QStringLiteral("触发选择")},
        {"TriggerMode", QStringLiteral("触发模式")},
        {"TriggerSource", QStringLiteral("触发源")},
        {"TriggerActivation", QStringLiteral("触发极性")},
        {"TriggerSoftware", QStringLiteral("软触发")},
        {"GevHeartbeatTimeout", QStringLiteral("心跳超时")},
        {"GevSCPHostPort", QStringLiteral("GVSP 端口")},
        {"GevSCPSPacketSize", QStringLiteral("包大小")},
        {"GevSCPD", QStringLiteral("包间隔")},
        {"GevSCDA", QStringLiteral("目的地址")},
        {"GevCCP", QStringLiteral("控制权")},
        {"UserSetSelector", QStringLiteral("参数集")},
        {"UserSetDefault", QStringLiteral("默认参数集")},
        {"UserSetSave", QStringLiteral("保存参数集")},
        {"UserSetLoad", QStringLiteral("加载参数集")},
        {"TimestampControlLatch", QStringLiteral("锁存时间戳")},
    };
    const auto it = labels.find(name);
    return it == labels.end() ? QString::fromStdString(name) : it->second;
}

QString feature_unit(const std::string& name) {
    if (name == "ExposureTime") return QStringLiteral(" us");
    if (name == "Gain") return QStringLiteral(" dB");
    if (name == "AcquisitionFrameRate") return QStringLiteral(" fps");
    if (name == "AcquisitionLineRate") return QStringLiteral(" Hz");
    if (name == "GevHeartbeatTimeout") return QStringLiteral(" ms");
    if (name == "Width" || name == "Height") return QStringLiteral(" px");
    return {};
}

bool is_image_format(const std::string& name) {
    return name == "Width" || name == "Height" || name == "OffsetX" || name == "OffsetY" ||
           name == "BinningHorizontal" || name == "BinningVertical" || name == "PixelFormat" ||
           name == "PayloadSize" || name == "ReverseX" || name == "ReverseY" ||
           name == "TestPattern" || name == "TestPatternColorMode";
}

// 定义分区手工呈现的字段，避免与通用特征循环重复。
bool is_definition_field(const std::string& name) {
    return name == "DeviceVendorName" || name == "DeviceModelName" || name == "DeviceVersion" ||
           name == "DeviceManufacturerInfo" || name == "DeviceID" || name == "UserDefinedName" ||
           name == "SensorWidth" || name == "SensorHeight" || name == "TestPatternColorMode";
}

// 旧档案可能只写 imagePath 而不写 imageSource，这类配置同样按本地图源处理。
bool is_local_source(const camera::core::CameraConfig& config) {
    return config.imageSource == "file" || (config.imageSource.empty() && !config.imagePath.empty());
}

} // namespace

PropertyEditor::PropertyEditor(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    auto* toolbar = new QHBoxLayout();
    auto* title = new QLabel(QStringLiteral("相机参数（模拟器定义）"), this);
    title->setObjectName(QStringLiteral("sectionTitle"));
    auto* expand = new QPushButton(QStringLiteral("全部展开"), this);
    auto* collapse = new QPushButton(QStringLiteral("全部折叠"), this);
    search_ = new QLineEdit(this);
    search_->setPlaceholderText(QStringLiteral("搜索参数"));
    search_->setClearButtonEnabled(true);
    toolbar->addWidget(title);
    toolbar->addStretch(1);
    toolbar->addWidget(expand);
    toolbar->addWidget(collapse);
    toolbar->addWidget(search_);
    layout->addLayout(toolbar);

    tree_ = new QTreeWidget(this);
    tree_->setColumnCount(2);
    tree_->setHeaderLabels({QStringLiteral("参数"), QStringLiteral("值")});
    tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree_->header()->setSectionResizeMode(1, QHeaderView::Fixed);
    tree_->header()->resizeSection(1, 320);
    tree_->setRootIsDecorated(true);
    tree_->setUniformRowHeights(false);
    layout->addWidget(tree_, 1);

    connect(expand, &QPushButton::clicked, tree_, &QTreeWidget::expandAll);
    connect(collapse, &QPushButton::clicked, tree_, &QTreeWidget::collapseAll);
    connect(search_, &QLineEdit::textChanged, this, [this](const QString& text) {
        for (int group = 0; group < tree_->topLevelItemCount(); ++group) {
            auto* partition = tree_->topLevelItem(group);
            bool anyVisible = false;
            for (int sub = 0; sub < partition->childCount(); ++sub) {
                auto* subgroup = partition->child(sub);
                bool subgroupVisible = false;
                for (int row = 0; row < subgroup->childCount(); ++row) {
                    auto* item = subgroup->child(row);
                    const auto match = text.isEmpty() || item->text(0).contains(text, Qt::CaseInsensitive);
                    item->setHidden(!match);
                    if (match) {
                        subgroupVisible = true;
                        subgroup->setExpanded(true);
                    }
                }
                subgroup->setHidden(!subgroupVisible);
                anyVisible = anyVisible || subgroupVisible;
            }
            partition->setHidden(!anyVisible);
            if (!text.isEmpty()) partition->setExpanded(true);
        }
    });

    syncTimer_ = new QTimer(this);
    syncTimer_->setInterval(500);
    connect(syncTimer_, &QTimer::timeout, this, &PropertyEditor::syncFromCamera);
}

void PropertyEditor::setFeatureReader(std::function<bool(const QString&, quint32&)> reader) {
    reader_ = std::move(reader);
}

void PropertyEditor::setConfig(const core::CameraConfig& config, bool running) {
    config_ = config;
    running_ = running;
    map_ = std::make_unique<core::RegisterMap>(config_);
    rebuild();
    // 回读只在运行中需要，停止时不必空转定时器。
    if (running_) syncTimer_->start();
    else syncTimer_->stop();
}

void PropertyEditor::add_text_row(QTreeWidgetItem* group, const QString& label,
                                  const QString& value, bool enabled,
                                  std::function<void(const QString&)> apply) {
    auto* item = new QTreeWidgetItem(group);
    item->setText(0, label);
    auto* edit = new QLineEdit(tree_);
    edit->setText(value);
    edit->setMinimumHeight(26);
    edit->setEnabled(enabled);
    if (!enabled) edit->setToolTip(QStringLiteral("需停止后修改"));
    connect(edit, &QLineEdit::editingFinished, this, [edit, apply] {
        apply(edit->text());
        edit->setText(edit->text().trimmed());
    });
    tree_->setItemWidget(item, 1, edit);
}

void PropertyEditor::rebuild() {
    tree_->clear();
    liveRows_.clear();

    auto* definition = new QTreeWidgetItem(tree_);
    definition->setText(0, QStringLiteral("模拟器定义（客户端只读或不可见）"));
    definition->setFirstColumnSpanned(true);
    QFont partitionFont = definition->font(0);
    partitionFont.setBold(true);
    definition->setFont(0, partitionFont);
    auto* client = new QTreeWidgetItem(tree_);
    client->setText(0, QStringLiteral("客户端参数（模拟器默认值）"));
    client->setFirstColumnSpanned(true);
    client->setFont(0, partitionFont);

    const auto add_group = [this](QTreeWidgetItem* parent, const QString& title) {
        auto* group = new QTreeWidgetItem(parent);
        group->setText(0, title);
        QFont font = group->font(0);
        font.setBold(true);
        group->setFont(0, font);
        return group;
    };

    // ---- 模拟器定义 ----
    auto* device = add_group(definition, QStringLiteral("设备信息"));
    add_text_row(device, QStringLiteral("显示名称"), QString::fromStdString(config_.name), !running_,
                 [this](const QString& text) {
                     auto next = config_;
                     next.name = text.trimmed().toStdString();
                     if (next.name == config_.name) return;
                     config_ = next;
                     emit configEdited(config_);
                 });
    const auto add_device_row = [this, device](const QString& label, const std::string& value,
                                               void (*apply)(camera::core::CameraConfig&, const std::string&)) {
        add_text_row(device, label, QString::fromStdString(value), !running_,
                     [this, apply](const QString& text) {
                         auto next = config_;
                         apply(next, text.trimmed().toStdString());
                         if (core::config_to_json(next) == core::config_to_json(config_)) return;
                         config_ = next;
                         emit configEdited(config_);
                     });
    };
    add_device_row(QStringLiteral("厂商"), config_.vendor, [](core::CameraConfig& c, const std::string& v) { c.vendor = v; });
    add_device_row(QStringLiteral("型号"), config_.model, [](core::CameraConfig& c, const std::string& v) { c.model = v; });
    add_device_row(QStringLiteral("设备 ID"), config_.serial, [](core::CameraConfig& c, const std::string& v) { c.serial = v; });
    add_device_row(QStringLiteral("固件版本"), config_.version, [](core::CameraConfig& c, const std::string& v) { c.version = v; });
    add_device_row(QStringLiteral("厂商信息"), config_.manufacturerInfo,
                   [](core::CameraConfig& c, const std::string& v) { c.manufacturerInfo = v; });

    auto* sensor = add_group(definition, QStringLiteral("传感器"));
    const auto add_readonly_row = [this](QTreeWidgetItem* group, const QString& label, const QString& value) {
        auto* item = new QTreeWidgetItem(group);
        item->setText(0, label);
        auto* text = new QLabel(value, tree_);
        text->setObjectName(QStringLiteral("muted"));
        tree_->setItemWidget(item, 1, text);
    };
    const auto lineScan = config_.sensorType == core::SensorType::Line;
    add_readonly_row(sensor, QStringLiteral("传感器类型"),
                     lineScan ? QStringLiteral("线阵 · 创建时定型") : QStringLiteral("面阵 · 创建时定型"));
    add_readonly_row(sensor, QStringLiteral("颜色模式"),
                     config_.pixelFormat == core::PixelFormat::Mono8 ? QStringLiteral("黑白 · 创建时定型")
                                                                      : QStringLiteral("彩色 · 创建时定型"));
    const auto sensorWidth = lineScan ? 1u : (config_.sensorWidth != 0 ? config_.sensorWidth : config_.width);
    const auto sensorHeight = lineScan ? config_.width
                                       : (config_.sensorHeight != 0 ? config_.sensorHeight : config_.height);
    if (lineScan) {
        add_readonly_row(sensor, QStringLiteral("传感器宽度"), QString::number(sensorWidth));
        add_readonly_row(sensor, QStringLiteral("传感器长度（每行像素）"), QString::number(sensorHeight));
    } else {
        const auto editable = !running_ && !is_local_source(config_);
        const auto add_sensor_size_row = [this, sensor, editable](const QString& label, std::uint32_t value,
                                                                  bool width) {
            auto* item = new QTreeWidgetItem(sensor);
            item->setText(0, label);
            auto* spin = new QSpinBox(tree_);
            spin->setRange(1, static_cast<int>(core::kMaxImageDimension));
            spin->setValue(static_cast<int>(value));
            spin->setSuffix(QStringLiteral(" px"));
            spin->setMinimumHeight(26);
            spin->setEnabled(editable);
            connect(spin, &QSpinBox::valueChanged, this, [this, width](int changed) {
                auto next = config_;
                const auto dimension = static_cast<std::uint32_t>(changed);
                auto offsetX = map_->read_u32(core::addresses::kOffsetX).value_or(0);
                auto offsetY = map_->read_u32(core::addresses::kOffsetY).value_or(0);
                if (width) {
                    next.sensorWidth = dimension;
                    next.width = std::min(next.width, dimension);
                    offsetX = std::min(offsetX, dimension - next.width);
                } else {
                    next.sensorHeight = dimension;
                    next.height = std::min(next.height, dimension);
                    offsetY = std::min(offsetY, dimension - next.height);
                }
                next.clientParameterDefaults["OffsetX"] = offsetX;
                next.clientParameterDefaults["OffsetY"] = offsetY;
                config_ = next;
                map_ = std::make_unique<core::RegisterMap>(config_);
                emit configEdited(config_);
            });
            tree_->setItemWidget(item, 1, spin);
        };
        add_sensor_size_row(QStringLiteral("传感器宽度"), sensorWidth, true);
        add_sensor_size_row(QStringLiteral("传感器长度"), sensorHeight, false);
    }

    auto* network = add_group(definition, QStringLiteral("网络与端口"));
    const auto add_config_row = [this, network](const QString& label, const QString& value,
                                                void (*apply)(camera::core::CameraConfig&, const QString&)) {
        add_text_row(network, label, value, !running_, [this, apply](const QString& text) {
            auto next = config_;
            apply(next, text.trimmed());
            if (core::config_to_json(next) == core::config_to_json(config_)) return;
            config_ = next;
            map_ = std::make_unique<core::RegisterMap>(config_);
            emit configEdited(config_);
        });
    };
    add_config_row(QStringLiteral("相机 IP"), QString::fromStdString(config_.ip.to_string()),
                   [](core::CameraConfig& c, const QString& text) {
                       try { c.ip = core::Ipv4Address::parse(text.toStdString()); } catch (...) {}
                   });
    add_config_row(QStringLiteral("子网掩码"), QString::fromStdString(config_.subnetMask.to_string()),
                   [](core::CameraConfig& c, const QString& text) {
                       try { c.subnetMask = core::Ipv4Address::parse(text.toStdString()); } catch (...) {}
                   });
    add_config_row(QStringLiteral("网关"), QString::fromStdString(config_.gateway.to_string()),
                   [](core::CameraConfig& c, const QString& text) {
                       try { c.gateway = core::Ipv4Address::parse(text.toStdString()); } catch (...) {}
                   });
    add_config_row(QStringLiteral("HTTP 端口"), QString::number(config_.httpPort),
                   [](core::CameraConfig& c, const QString& text) {
                       const auto port = text.toUInt();
                       if (port > 0 && port <= 65535) c.httpPort = static_cast<std::uint16_t>(port);
                   });
    add_config_row(QStringLiteral("GVSP 端口"), QString::number(config_.gvspPort),
                   [](core::CameraConfig& c, const QString& text) {
                       const auto port = text.toUInt();
                       if (port > 0 && port <= 65535) c.gvspPort = static_cast<std::uint16_t>(port);
                   });

    auto* source = add_group(definition, QStringLiteral("图像源"));
    {
        auto* item = new QTreeWidgetItem(source);
        item->setText(0, QStringLiteral("来源"));
        auto* combo = new QComboBox(tree_);
        combo->addItem(QStringLiteral("内置图案"), QStringLiteral("builtin"));
        combo->addItem(QStringLiteral("本地文件/目录"), QStringLiteral("file"));
        combo->setCurrentIndex(config_.imageSource == "file" ? 1 : 0);
        combo->setMinimumHeight(26);
        combo->setEnabled(!running_);
        if (running_) combo->setToolTip(QStringLiteral("需停止后修改"));
        connect(combo, &QComboBox::currentIndexChanged, this, [this, combo] {
            auto next = config_;
            next.imageSource = combo->currentData().toString().toStdString();
            config_ = next;
            map_ = std::make_unique<core::RegisterMap>(config_);
            // 缓存模式只对本地文件/目录有意义，切换来源时就地更新可用性。
            if (cacheCheck_) {
                const auto localSource = is_local_source(next);
                cacheCheck_->setEnabled(!running_ && localSource);
                cacheCheck_->setToolTip(localSource ? QString() : QStringLiteral("需选择本地文件/目录后修改"));
            }
            emit configEdited(config_);
        });
        tree_->setItemWidget(item, 1, combo);
    }
    {
        auto* item = new QTreeWidgetItem(source);
        item->setText(0, QStringLiteral("图案彩色"));
        auto* check = new QCheckBox(QStringLiteral("仅影响模拟器生成的内置图案帧"), tree_);
        check->setMinimumHeight(26);
        check->setChecked(config_.builtinColor);
        check->setEnabled(!running_);
        if (running_) check->setToolTip(QStringLiteral("需停止后修改"));
        connect(check, &QCheckBox::toggled, this, [this](bool checked) {
            auto next = config_;
            next.builtinColor = checked;
            config_ = next;
            map_ = std::make_unique<core::RegisterMap>(config_);
            emit configEdited(config_);
        });
        tree_->setItemWidget(item, 1, check);
    }
    {
        auto* item = new QTreeWidgetItem(source);
        item->setText(0, QStringLiteral("文件/目录"));
        auto* row = new QWidget(tree_);
        auto* line = new QHBoxLayout(row);
        line->setContentsMargins(0, 0, 0, 0);
        auto* path = new QLineEdit(QString::fromStdString(config_.imagePath), row);
        path->setReadOnly(true);
        path->setMinimumHeight(26);
        path->setEnabled(!running_);
        auto* browse = new QPushButton(QStringLiteral("选择…"), row);
        browse->setMinimumHeight(26);
        browse->setEnabled(!running_);
        if (running_) {
            path->setToolTip(QStringLiteral("需停止后修改"));
            browse->setToolTip(QStringLiteral("需停止后修改"));
        }
        connect(browse, &QPushButton::clicked, this, [this, path] {
            const auto selected = QFileDialog::getOpenFileName(this, QStringLiteral("选择图像源"));
            if (selected.isEmpty()) return;
            auto next = config_;
            next.imageSource = "file";
            next.imagePath = selected.toStdString();
            config_ = next;
            map_ = std::make_unique<core::RegisterMap>(config_);
            path->setText(selected);
            emit configEdited(config_);
        });
        line->addWidget(path, 1);
        line->addWidget(browse);
        row->setMinimumHeight(26);
        tree_->setItemWidget(item, 1, row);
    }
    {
        auto* item = new QTreeWidgetItem(source);
        item->setText(0, QStringLiteral("缓存模式"));
        auto* check = new QCheckBox(QStringLiteral("启动时载入内存（不勾=逐帧读盘）"), tree_);
        check->setMinimumHeight(26);
        cacheCheck_ = check;
        check->setChecked(config_.imageCache);
        const auto localSource = is_local_source(config_);
        check->setEnabled(!running_ && localSource);
        if (running_ || !localSource) check->setToolTip(QStringLiteral("需停止并选择本地文件/目录后修改"));
        connect(check, &QCheckBox::toggled, this, [this, check](bool checked) {
            if (running_ || !is_local_source(config_)) {
                // 控件被禁用时正常不会到这里，保留防护避免程序化触发写入。
                const QSignalBlocker blocker(check);
                check->setChecked(config_.imageCache);
                return;
            }
            auto next = config_;
            next.imageCache = checked;
            config_ = next;
            emit configEdited(config_);
        });
        tree_->setItemWidget(item, 1, check);
    }

    // ---- 客户端参数 ----
    auto* imageFormat = add_group(client, QStringLiteral("图像格式"));
    auto* acquisition = add_group(client, QStringLiteral("采集控制"));
    auto* trigger = add_group(client, QStringLiteral("触发"));
    auto* transport = add_group(client, QStringLiteral("传输"));
    auto* userset = add_group(client, QStringLiteral("参数集"));

    for (const auto& feature : map_->features()) {
        if (is_definition_field(feature.name)) continue;
        QTreeWidgetItem* group = acquisition;
        if (feature.name.rfind("Trigger", 0) == 0) group = trigger;
        else if (feature.name.rfind("UserSet", 0) == 0) group = userset;
        else if (feature.name.rfind("Gev", 0) == 0) group = transport;
        else if (is_image_format(feature.name)) group = imageFormat;
        addFeatureRow(group, feature);
    }

    for (int index = 0; index < tree_->topLevelItemCount(); ++index) {
        auto* partition = tree_->topLevelItem(index);
        for (int sub = 0; sub < partition->childCount(); ++sub) {
            auto* subgroup = partition->child(sub);
            if (subgroup->childCount() == 0) subgroup->setHidden(true);
        }
    }
    tree_->expandAll();
}

void PropertyEditor::addFeatureRow(QTreeWidgetItem* group, const core::FeatureSpec& feature) {
    auto* item = new QTreeWidgetItem(group);
    item->setText(0, feature_label(feature.name));
    item->setToolTip(0, QString::fromStdString(feature.name));

    if (feature.kind == core::FeatureKind::Command) {
        auto* button = new QPushButton(QStringLiteral("执行"), tree_);
        button->setMinimumHeight(26);
        const auto userSetCommand = feature.name == "UserSetSave" || feature.name == "UserSetLoad";
        button->setEnabled(!running_ && !userSetCommand && feature.access != core::RegisterAccess::ReadOnly);
        connect(button, &QPushButton::clicked, this, [this, feature] {
            applyFeature(feature, feature.commandValue == 0 ? 1u : feature.commandValue);
        });
        tree_->setItemWidget(item, 1, button);
        return;
    }
    if (feature.access == core::RegisterAccess::ReadOnly) {
        auto* label = new QLabel(QString::number(feature.initialValue), tree_);
        label->setObjectName(QStringLiteral("muted"));
        tree_->setItemWidget(item, 1, label);
        liveRows_.push_back({feature, label, LiveKind::Label});
        return;
    }
    if (feature.kind == core::FeatureKind::Enumeration) {
        auto* combo = new QComboBox(tree_);
        combo->setEnabled(!running_);
        for (const auto& entry : feature.enumEntries) {
            combo->addItem(QString::fromStdString(entry.name), entry.value);
        }
        combo->setCurrentIndex(std::max(0, combo->findData(feature.initialValue)));
        connect(combo, &QComboBox::currentIndexChanged, this, [this, combo, feature] {
            applyFeature(feature, combo->currentData().toUInt());
        });
        tree_->setItemWidget(item, 1, combo);
        liveRows_.push_back({feature, combo, LiveKind::Combo});
        return;
    }
    if (feature.kind == core::FeatureKind::Boolean) {
        auto* check = new QCheckBox(tree_);
        check->setMinimumHeight(26);
        check->setEnabled(!running_);
        check->setChecked(feature.initialValue != 0);
        connect(check, &QCheckBox::toggled, this, [this, feature](bool checked) {
            applyFeature(feature, checked ? 1u : 0u);
        });
        tree_->setItemWidget(item, 1, check);
        liveRows_.push_back({feature, check, LiveKind::Check});
        return;
    }
    auto* spin = new QSpinBox(tree_);
    spin->setMinimumHeight(26);
    spin->setEnabled(!running_);
    const auto maximum = static_cast<int>(std::min<std::uint32_t>(feature.maximum, 1000000u));
    const auto minimum = std::min(static_cast<int>(feature.minimum), maximum);
    spin->setRange(minimum, maximum);
    spin->setSingleStep(static_cast<int>(feature.increment == 0 ? 1u : feature.increment));
    spin->setValue(static_cast<int>(feature.initialValue));
    connect(spin, &QSpinBox::valueChanged, this, [this, spin, feature] {
        applyFeature(feature, static_cast<std::uint32_t>(spin->value()));
    });
    const auto unit = feature_unit(feature.name).trimmed();
    if (unit.isEmpty()) {
        tree_->setItemWidget(item, 1, spin);
    } else {
        // 单位放在输入框外侧，避免占用可编辑区域。
        auto* holder = new QWidget(tree_);
        auto* line = new QHBoxLayout(holder);
        line->setContentsMargins(0, 0, 0, 0);
        line->setSpacing(6);
        auto* unitLabel = new QLabel(unit, holder);
        unitLabel->setObjectName(QStringLiteral("muted"));
        unitLabel->setFixedWidth(28);
        unitLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        line->addWidget(spin, 1);
        line->addWidget(unitLabel);
        holder->setMinimumHeight(26);
        tree_->setItemWidget(item, 1, holder);
    }
    liveRows_.push_back({feature, spin, LiveKind::Spin});
}

void PropertyEditor::syncFromCamera() {
    if (!running_ || !reader_) return;
    for (const auto& row : liveRows_) {
        auto* widget = row.widget;
        if (!widget || widget->hasFocus()) continue;
        if (row.kind == LiveKind::Combo) {
            auto* combo = static_cast<QComboBox*>(widget);
            if (combo->view() && combo->view()->isVisible()) continue;
        }
        std::uint32_t value{};
        if (!reader_(QString::fromStdString(row.feature.name), value)) continue;
        // 回显只更新界面，不触发写入。
        const QSignalBlocker blocker(widget);
        switch (row.kind) {
        case LiveKind::Spin:
            static_cast<QSpinBox*>(widget)->setValue(static_cast<int>(value));
            break;
        case LiveKind::Combo: {
            auto* combo = static_cast<QComboBox*>(widget);
            const auto index = combo->findData(value);
            if (index >= 0) combo->setCurrentIndex(index);
            break;
        }
        case LiveKind::Check:
            static_cast<QCheckBox*>(widget)->setChecked(value != 0);
            break;
        case LiveKind::Label:
            static_cast<QLabel*>(widget)->setText(QString::number(value));
            break;
        }
    }
}

bool PropertyEditor::applyFeature(const core::FeatureSpec& feature, std::uint32_t value) {
    if (running_) {
        emit featureWriteRequested(QString::fromStdString(feature.name), value);
        return true;
    }
    const auto before = core::config_to_json(map_->config());
    if (!map_->write_u32(feature.address, value)) {
        emit message(QStringLiteral("参数写入被拒绝：%1").arg(feature_label(feature.name)), true);
        return false;
    }
    auto next = map_->config();
    if (core::config_to_json(next) == before) next.clientParameterDefaults[feature.name] = value;
    config_ = std::move(next);
    map_ = std::make_unique<core::RegisterMap>(config_);
    emit configEdited(config_);
    return true;
}

} // namespace camera::app
