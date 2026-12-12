#pragma once
#include "lockingvalve/constraint_check.hpp"
#include <QHeaderView>
#include <QColor>
#include <QLabel>
#include <QSaveFile>
#include <QTableWidget>
#include <QVBoxLayout>

class ConstraintPanel final : public QWidget {
    QLabel *status_, *details_, *saved_;
    QTableWidget* table_;
    static QString quantity(const std::string& value) {
        if (value == "max_temperature") return "Температура металла";
        if (value == "temperature_difference") return "Перепад температуры";
        if (value == "heating_rate") return "Скорость нагрева";
        return QString::fromStdString(value);
    }
    static QString region(const std::string& value) {
        if (value == "whole_model") return "Вся стенка";
        if (value == "inner_wall") return "Внутренний слой";
        if (value == "outer_wall") return "Наружный слой";
        if (value == "z_min") return "Слой у z = 0";
        if (value == "z_max") return "Слой у z = L";
        return "Не выбрана";
    }
    static QString number(std::optional<double> value) {
        return value ? QString::number(*value, 'f', 3) : QString("–");
    }
public:
    explicit ConstraintPanel(QWidget* parent = nullptr) : QWidget(parent) {
        setObjectName("constraintPanel");
        auto layout = new QVBoxLayout(this); layout->setContentsMargins(0, 12, 0, 0);
        auto heading = new QLabel("Проверка заданных ограничений"); layout->addWidget(heading);
        status_ = new QLabel("Проверка не завершена: нет результата");
        status_->setObjectName("constraintStatus"); status_->setTextFormat(Qt::PlainText);
        status_->setWordWrap(true); layout->addWidget(status_);
        table_ = new QTableWidget(0, 8); table_->setObjectName("constraintChecks");
        table_->setHorizontalHeaderLabels({"Критерий", "Статус", "Факт", "Предел", "Превышение", "Единица", "Область", "Время факта, с"});
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table_->setMinimumHeight(145); table_->setMaximumHeight(240); layout->addWidget(table_);
        details_ = new QLabel; details_->setObjectName("constraintDetails");
        details_->setTextFormat(Qt::PlainText); details_->setWordWrap(true); layout->addWidget(details_);
        auto note = new QLabel("Проверяются сохранённые моменты, без интерполяции. Для скорости обе отметки разности должны входить в заданный интервал. Граничные области – слои центров ячеек. Таблица округлена до трёх знаков; исходное число видно при наведении. Сравнение выполняется без округления. Выполнение этих ограничений не означает достижения цели прогрева или подтверждения режима инженером.");
        note->setWordWrap(true); layout->addWidget(note);
        saved_ = new QLabel; saved_->setObjectName("constraintsSaved");
        saved_->setTextFormat(Qt::PlainText); saved_->setWordWrap(true); layout->addWidget(saved_);
    }
    void setResult(const lockingvalve::SolverRequest* request, const lockingvalve::Json& result, const QString& path = {}) {
        auto report = lockingvalve::check_constraints(request, result);
        QString name;
        if(request)for(auto& mode:request->project.modes)if(mode.id==request->mode_id)name=QString::fromStdString(mode.name);
        setReport(report,name,path);
    }
    void setReport(const lockingvalve::ConstraintReport& report,const QString& name={},const QString& path={}) {
        QString message=QString::fromStdString(report.reason);
        if(report.state=="incomplete"&&report.has_violations)message+=". Найдены также нарушения.";
        if(!report.run_id.empty())message=name+" · запуск "+QString::fromStdString(report.run_id)+"\n"+message;
        status_->setText(message); setProperty("state", QString::fromStdString(report.state));
        setProperty("allEvaluated", report.all_evaluated); setProperty("hasViolations", report.has_violations);
        table_->setRowCount(int(report.checks.size())); QString details;
        for (size_t row = 0; row < report.checks.size(); ++row) {
            auto& check = report.checks[row];
            auto state = check.state == "passed" ? "Выполнен" : check.state == "violated" ? "Нарушен" : "Не оценён";
            QStringList values = {quantity(check.quantity), state, number(check.fact), number(check.limit), number(check.excess),
                check.unit == "degC/min" ? "°C/мин" : check.unit == "degC" ? "°C" : QString::fromStdString(check.unit),
                region(check.region), number(check.time_s)};
            for (int col = 0; col < values.size(); ++col) {
                auto item = new QTableWidgetItem(values[col]); item->setToolTip(values[col]);
                const std::optional<double> original = col == 2 ? check.fact : col == 3 ? check.limit : col == 4 ? check.excess : col == 7 ? check.time_s : std::nullopt;
                if (original) item->setToolTip(QString::number(*original, 'g', 17));
                if (col == 1) item->setForeground(QColor(check.state == "violated" ? "#b33f3f" : check.state == "passed" ? "#287755" : "#657286"));
                table_->setItem(int(row), col, item);
            }
            auto equality = check.equality == "allow" ? "равенство допустимо" : check.equality == "violation" ? "равенство считается нарушением" : "правило равенства не задано";
            details += quantity(check.quantity) + ": " + QString::fromStdString(check.reason) + ".\n";
            details += "Область: " + region(check.region) + "; интервал: " + number(check.start_s) + "…" + number(check.end_s) + " с; " + equality + ". ";
            details += "Источник: " + (check.source.empty() ? QString("не указан") : QString::fromStdString(check.source)) + ".";
            if (check.first_violation_s) details += " Первое нарушение: " + number(check.first_violation_s) + " с.";
            if (row + 1 < report.checks.size()) details += "\n\n";
        }
        details_->setText(details); setProperty("constraintsPath", QString()); saved_->clear();
        if (!path.isEmpty()) {
            auto bytes = QByteArray::fromStdString(lockingvalve::encode_constraint_report(report).dump(2));
            QSaveFile file(path);
            if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit()) {
                setProperty("constraintsPath", path); saved_->setText("Проверка сохранена вместе со снимком этого запуска.");
            } else saved_->setText("Не удалось записать проверку. Результаты доступны в текущем просмотре.");
        }
    }
};
