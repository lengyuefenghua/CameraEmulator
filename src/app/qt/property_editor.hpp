#pragma once

#include "core/camera_model.hpp"
#include "core/register_map.hpp"

#include <QWidget>

#include <functional>
#include <memory>
#include <vector>

class QCheckBox;
class QLineEdit;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

namespace camera::app {

// 相机参数编辑器：分「模拟器定义」与「客户端参数」两区，按类型生成控件。
class PropertyEditor final : public QWidget {
    Q_OBJECT
public:
    explicit PropertyEditor(QWidget* parent = nullptr);

    void setConfig(const camera::core::CameraConfig& config, bool running);
    void setFeatureReader(std::function<bool(const QString&, quint32&)> reader);
    [[nodiscard]] const camera::core::CameraConfig& config() const noexcept { return config_; }

signals:
    void featureWriteRequested(const QString& name, quint32 value);
    void configEdited(const camera::core::CameraConfig& config);
    void message(const QString& text, bool error);

private:
    enum class LiveKind { Spin, Combo, Check, Label };
    struct LiveRow {
        camera::core::FeatureSpec feature;
        QWidget* widget{};
        LiveKind kind{LiveKind::Spin};
    };

    camera::core::CameraConfig config_;
    std::unique_ptr<camera::core::RegisterMap> map_;
    bool running_{};
    QTreeWidget* tree_{};
    QLineEdit* search_{};
    QTimer* syncTimer_{};
    QCheckBox* cacheCheck_{};
    std::vector<LiveRow> liveRows_;
    std::function<bool(const QString&, quint32&)> reader_;

    void rebuild();
    void syncFromCamera();
    bool applyFeature(const camera::core::FeatureSpec& feature, std::uint32_t value);
    void addFeatureRow(QTreeWidgetItem* group, const camera::core::FeatureSpec& feature);
    void add_text_row(QTreeWidgetItem* group, const QString& label, const QString& value,
                      bool enabled, std::function<void(const QString&)> apply);
};

} // namespace camera::app
