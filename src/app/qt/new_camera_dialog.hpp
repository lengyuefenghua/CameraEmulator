#pragma once

#include "core/camera_model.hpp"

#include <QDialog>

class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;

namespace camera::app {

// 新建虚拟相机：传感器类型与颜色模式必须显式选择，创建后不可更改。
class NewCameraDialog final : public QDialog {
    Q_OBJECT
public:
    explicit NewCameraDialog(QWidget* parent = nullptr);
    [[nodiscard]] camera::core::CameraConfig build() const;

private:
    QRadioButton* area_{};
    QRadioButton* line_{};
    QRadioButton* mono_{};
    QRadioButton* color_{};
    QLineEdit* name_{};
    QLabel* preview_{};
    QPushButton* create_{};
    void refresh();
};

} // namespace camera::app
