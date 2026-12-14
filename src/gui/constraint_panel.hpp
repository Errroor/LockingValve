// Выводит таблицу проверок выбранного режима и минимальный запас по перепаду температуры стенки.
// Отрицательный запас означает превышение предела.

#pragma once
#include "lockingvalve/constraint_check.hpp"
#include <QHeaderView>
#include <QColor>
#include <QLabel>
#include <QSaveFile>
#include <QTableWidget>
#include <QVBoxLayout>

class ConstraintPanel final : public QWidget {
    QLabel *status_, *details_, *saved_, *wallMargin_;
    QTableWidget *table_;
    static QString quantity(const std::string &value) {
        if (value == "max_temperature") {
            return "Температура металла";
        }
        if (value == "temperature_difference") {
            return "Размах Tmax − Tmin";
        }
        if (value == "wall_gap") {
            return "Перепад по толщине";
        }
        if (value == "heating_rate") {
            return "Скорость нагрева";
        }
        return QString::fromStdString(value);
    }
    static QString region(const std::string &value) {
        if (value == "whole_model") {
            return "Вся стенка";
        }
        if (value == "inner_wall") {
            return "Внутренний слой";
        }
        if (value == "outer_wall") {
            return "Наружный слой";
        }
        if (value == "z_min") {
            return "Слой у z = 0";
        }
        if (value == "z_max") {
            return "Слой у z = L";
        }
        return "Не выбрана";
    }
    static QString number(std::optional<double> value) {
        return value ? QString::number(*value, 'f', 3) : QString("–");
    }

public:
    QLabel *summary() const { return status_; }
    explicit ConstraintPanel(QWidget *parent = nullptr) : QWidget(parent) {
        setObjectName("constraintPanel");
        auto layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 12, 0, 0);
        status_ = new QLabel("Проверка не завершена: нет результата");
        status_->setObjectName("constraintStatus");
        status_->setTextFormat(Qt::PlainText);
        status_->setWordWrap(true);
        layout->addWidget(status_);
        status_->hide();
        table_ = new QTableWidget(0, 8);
        table_->setObjectName("constraintChecks");
        table_->setHorizontalHeaderLabels(
            {"Критерий", "Статус", "Факт", "Предел", "Превышение", "Единица", "Область", "Время факта, с"});
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        table_->horizontalHeader()->setStretchLastSection(true);
        table_->setMinimumHeight(145);
        table_->setMaximumHeight(240);
        layout->addWidget(table_);
        wallMargin_ = new QLabel;
        wallMargin_->setObjectName("wallMargin");
        wallMargin_->setWordWrap(true);
        layout->addWidget(wallMargin_);
        wallMargin_->hide();
        details_ = new QLabel;
        details_->setObjectName("constraintDetails");
        details_->setTextFormat(Qt::PlainText);
        details_->setWordWrap(true);
        details_->setParent(this);
        details_->hide();
        saved_ = new QLabel;
        saved_->setObjectName("constraintsSaved");
        saved_->setTextFormat(Qt::PlainText);
        saved_->setWordWrap(true);
        saved_->setParent(this);
        saved_->hide();
    }
    void setResult(const lockingvalve::SolverRequest *request, const lockingvalve::Json &result,
                   const QString &path = {}) {
        auto report = lockingvalve::check_constraints(request, result);
        QString name;
        if (request) {
            for (auto &mode : request->project.modes) {
                if (mode.id == request->mode_id) {
                    name = QString::fromStdString(mode.name);
                }
            }
        }
        setReport(report, name, path);
    }
    // Для каждого критерия показываем фактическое значение и предел в одинаковых единицах.
    void setReport(const lockingvalve::ConstraintReport &report, const QString &name = {},
                   const QString &path = {}) {
        using namespace std;
        QString message = QString::fromStdString(report.reason);
        if (report.state == "incomplete" && report.has_violations) {
            message += ". Найдены также нарушения.";
        }
        if (!report.run_id.empty()) {
            message = name + " · запуск " + QString::fromStdString(report.run_id) + "\n" + message;
        }
        status_->setText(message);
        setProperty("state", QString::fromStdString(report.state));
        setProperty("allEvaluated", report.all_evaluated);
        setProperty("hasViolations", report.has_violations);
        wallMargin_->hide();
        wallMargin_->clear();
        table_->setRowCount(int(report.checks.size()));
        QString details;
        for (size_t row = 0; row < report.checks.size(); ++row) {
            auto &check = report.checks[row];
            if (check.quantity == "wall_gap" && check.margin) {
                wallMargin_->setText("Минимальный запас по перепаду стенки, °C  " + number(check.margin));
                wallMargin_->setToolTip(
                    "Предел минус фактический перепад. Отрицательный запас означает превышение.");
                wallMargin_->show();
            }
            auto state = check.state == "passed"     ? "Выполнен"
                         : check.state == "violated" ? "Нарушен"
                                                     : "Не оценен";
            QStringList values = {quantity(check.quantity),
                                  state,
                                  number(check.fact),
                                  number(check.limit),
                                  number(check.excess),
                                  check.unit == "degC/min" ? "°C/мин"
                                  : check.unit == "degC"   ? "°C"
                                                           : QString::fromStdString(check.unit),
                                  region(check.region),
                                  number(check.time_s)};
            for (int col = 0; col < values.size(); ++col) {
                auto item = new QTableWidgetItem(values[col]);
                item->setToolTip(values[col]);
                const optional<double> original = col == 2   ? check.fact
                                                       : col == 3 ? check.limit
                                                       : col == 4 ? check.excess
                                                       : col == 7 ? check.time_s
                                                                  : nullopt;
                if (original) {
                    item->setToolTip(QString::number(*original, 'g', 17));
                }
                if (col == 1) {
                    item->setForeground(QColor(check.state == "violated" ? "#b33f3f"
                                               : check.state == "passed" ? "#287755"
                                                                         : "#657286"));
                }
                table_->setItem(int(row), col, item);
            }
            auto equality = check.equality == "allow"       ? "равенство допустимо"
                            : check.equality == "violation" ? "равенство считается нарушением"
                                                            : "правило равенства не задано";
            details += quantity(check.quantity) + ": " + QString::fromStdString(check.reason) + ".\n";
            details += "Область: " + region(check.region) + "; интервал: " + number(check.start_s) + "…" +
                       number(check.end_s) + " с; " + equality + ". ";
            details += "Источник: " +
                       (check.source.empty() ? QString("не указан") : QString::fromStdString(check.source)) +
                       ".";
            if (check.first_violation_s) {
                details += " Первое нарушение: " + number(check.first_violation_s) + " с.";
            }
            if (row + 1 < report.checks.size()) {
                details += "\n\n";
            }
        }
        details_->setText(details);
        setProperty("constraintsPath", QString());
        saved_->clear();
        if (!path.isEmpty()) {
            auto bytes = QByteArray::fromStdString(lockingvalve::encode_constraint_report(report).dump(2));
            QSaveFile file(path);
            if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit()) {
                setProperty("constraintsPath", path);
                saved_->hide();
                saved_->setText("Проверка сохранена вместе со снимком этого запуска.");
            } else {
                layout()->addWidget(saved_);
                saved_->show();
                saved_->setText("Не удалось записать проверку. Результаты доступны в текущем просмотре.");
            }
        }
    }
};
