#pragma once

#include <spdlog/spdlog.h>

#include <QWidget>

class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;

namespace camera::app {

// 系统日志面板：只读缓冲、级别过滤、暂停滚动、清空与溢出截断提示。
// 内容与写盘日志同源，订阅由主窗口负责接线。
class LogPanel final : public QWidget {
    Q_OBJECT
public:
    explicit LogPanel(spdlog::level::level_enum level, QWidget* parent = nullptr);

    void append(spdlog::level::level_enum level, const QString& text);
    void clear();
    [[nodiscard]] spdlog::level::level_enum level() const;

signals:
    void levelChanged(spdlog::level::level_enum level);

private:
    QComboBox* level_{};
    QPushButton* pause_{};
    QPushButton* clear_{};
    QLabel* truncated_{};
    QListWidget* list_{};
};

} // namespace camera::app
