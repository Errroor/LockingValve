// Показывает инженеру выбранный режим и результаты проверок. Принимает имя инженера и запрашивает
// явное подтверждение выбора.

#pragma once
#include "constraint_panel.hpp"
#include "lockingvalve/decision.hpp"
#include <QDialog>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>

class DecisionDialog final : public QDialog {
    QLineEdit* engineer_;
    QPushButton* confirm_;
    QLabel* error_;
public:
    std::function<void(const QString&)> submit;
    explicit DecisionDialog(const lockingvalve::RankingRow& row, QWidget* parent = nullptr) : QDialog(parent) {
        using namespace std;
        setObjectName("engineerDecisionDialog"); setWindowTitle("Подтверждение выбранного режима"); resize(1000, 760);
        auto layout = new QVBoxLayout(this);
        auto purpose = new QLabel("Запись фиксирует ваш собственный выбор по результатам модели. Она не является эксплуатационным допуском и не отправляет команды оборудованию. Имя вводится пользователем; электронная подпись не создается.");
        purpose->setWordWrap(true); layout->addWidget(purpose);
        auto scroll = new QScrollArea; scroll->setWidgetResizable(true); auto body = new QWidget; auto summaryLayout = new QVBoxLayout(body);
        QString summary = QString::fromStdString(row.mode_name) + "\nЗапуск: " + QString::fromStdString(row.run_id) + "\nВерсия входов: " + QString::fromStdString(row.input_revision);
        summary += "\nМодель: " + QString::fromStdString(row.constraints.model) + "; решатель: " + QString::fromStdString(row.constraints.solver_version);
        auto number = [](optional<double> value) { return value ? QString::number(*value,'g',6) : QString("–"); };
        summary += QString("\nМесто по выбранному правилу: %1. Время цели: %2 с.\nЗапасы: температура %3 °C; размах %4 °C; скорость %5 °C/мин.")
            .arg(row.rank ? QString::number(*row.rank) : "–").arg(number(row.target_time_s))
            .arg(number(row.margins[0])).arg(number(row.margins[1])).arg(number(row.margins[2]));
        if (row.constraints.demonstration) summary.prepend("Учебные исходные данные.\n");
        auto label = new QLabel(summary); label->setObjectName("decisionSummary"); label->setTextFormat(Qt::PlainText); label->setWordWrap(true); summaryLayout->addWidget(label);
        auto checks = new ConstraintPanel; checks->setReport(row.constraints, QString::fromStdString(row.mode_name)); summaryLayout->addWidget(checks); scroll->setWidget(body); layout->addWidget(scroll,1);
        layout->addWidget(new QLabel("Имя инженера")); engineer_ = new QLineEdit; engineer_->setObjectName("decisionEngineer"); engineer_->setMaxLength(128); layout->addWidget(engineer_);
        error_ = new QLabel; error_->setObjectName("decisionError"); error_->setTextFormat(Qt::PlainText); error_->setWordWrap(true); layout->addWidget(error_);
        auto note = new QLabel("При сохранении будут записаны время нажатия «Подтвердить выбор» в UTC и ссылки на проверенные данные. Отмена не создает решение."); note->setWordWrap(true); layout->addWidget(note);
        auto buttons = new QHBoxLayout; buttons->addStretch(); auto cancel = new QPushButton("Отмена"); cancel->setObjectName("cancelDecision"); confirm_ = new QPushButton("Подтвердить выбор"); confirm_->setObjectName("submitDecision"); buttons->addWidget(cancel); buttons->addWidget(confirm_); layout->addLayout(buttons);
        connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
        // Проверяем имя до передачи решения на сохранение.
        connect(confirm_,&QPushButton::clicked,this,[this] {
            try { auto name = engineer_->text().trimmed(); lockingvalve::validate_engineer_name(name.toStdString()); if (submit) submit(name); }
            catch(const exception& error) { showError(QString::fromUtf8(error.what())); }
        });
    }
    // Блокируем повторное подтверждение, пока идёт проверка исходных результатов.
    void setWorking(bool value) { engineer_->setEnabled(!value); confirm_->setEnabled(!value); if (value) error_->setText("Повторно проверяются результаты и ссылки. Можно отменить запись…"); }
    void showError(const QString& message) { setWorking(false); error_->setText(message); }
};
