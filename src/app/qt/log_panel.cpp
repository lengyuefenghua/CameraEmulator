#include "app/qt/log_panel.hpp"



#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>

namespace camera::app {
namespace {
constexpr int kLogLimit = 2000;

QString level_name(spdlog::level::level_enum level) {
    const auto name = spdlog::level::to_string_view(level);
    return QString::fromLatin1(name.data(), static_cast<int>(name.size()));
}

int level_rank(spdlog::level::level_enum level) {
    switch (level) {
    case spdlog::level::trace: return 0;
    case spdlog::level::debug: return 1;
    case spdlog::level::info: return 2;
    case spdlog::level::warn: return 3;
    case spdlog::level::err: return 4;
    default: return 5;
    }
}
} // namespace

LogPanel::LogPanel(spdlog::level::level_enum initialLevel, QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    auto* header = new QHBoxLayout();
    auto* title = new QLabel(QStringLiteral("系统日志"), this);
    title->setObjectName(QStringLiteral("sectionTitle"));
    level_ = new QComboBox(this);
    for (const auto value : {spdlog::level::trace, spdlog::level::debug, spdlog::level::info,
                             spdlog::level::warn, spdlog::level::err}) {
        level_->addItem(level_name(value), static_cast<int>(value));
    }
    level_->setCurrentIndex(std::max(0, level_->findData(static_cast<int>(initialLevel))));
    pause_ = new QPushButton(QStringLiteral("暂停滚动"), this);
    pause_->setCheckable(true);
    clear_ = new QPushButton(QStringLiteral("清空"), this);
    header->addWidget(title);
    header->addStretch(1);
    header->addWidget(level_);
    header->addWidget(pause_);
    header->addWidget(clear_);
    layout->addLayout(header);

    truncated_ = new QLabel(QStringLiteral("日志已截断，仅显示最近 2000 条"), this);
    truncated_->setObjectName(QStringLiteral("truncated"));
    truncated_->setVisible(false);
    layout->addWidget(truncated_);

    list_ = new QListWidget(this);
    layout->addWidget(list_, 1);

    connect(clear_, &QPushButton::clicked, this, &LogPanel::clear);
    connect(level_, &QComboBox::currentIndexChanged, this, [this] {
        const auto minimum = level_->currentData().toInt();
        for (int row = 0; row < list_->count(); ++row) {
            auto* item = list_->item(row);
            item->setHidden(item->data(Qt::UserRole).toInt() < minimum);
        }
        emit levelChanged(this->level());
    });
}

void LogPanel::append(spdlog::level::level_enum value, const QString& text) {
    if (level_rank(value) < static_cast<int>(this->level())) return;
    auto* item = new QListWidgetItem(QStringLiteral("%1  %2").arg(level_name(value).toUpper(), text), list_);
    item->setData(Qt::UserRole, level_rank(value));
    // 暂停只停自动滚动，仍继续接收日志，避免丢失暂停期间的关键事件。
    if (!pause_->isChecked()) list_->scrollToBottom();
    bool trimmed = false;
    while (list_->count() > kLogLimit) {
        delete list_->takeItem(0);
        trimmed = true;
    }
    if (trimmed) truncated_->setVisible(true);
}

void LogPanel::clear() {
    list_->clear();
    truncated_->setVisible(false);
}

spdlog::level::level_enum LogPanel::level() const {
    return static_cast<spdlog::level::level_enum>(level_->currentData().toInt());
}

} // namespace camera::app
