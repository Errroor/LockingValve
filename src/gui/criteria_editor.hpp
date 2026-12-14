// Позволяет настроить область и интервал проверки каждого ограничения, правило равенства пределу и
// источники данных. Перед применением проверяет ввод.

#pragma once
#include "lockingvalve/project.hpp"
#include <QComboBox>
#include <QDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScreen>
#include <QTabWidget>
#include <QVBoxLayout>
#include <cmath>

class CriteriaEditor final : public QDialog {
    struct Controls {
        QComboBox *region, *interval, *equality;
        QLineEdit *start, *end, *source;
        QLabel *completeness;
    };
    lockingvalve::EvaluationRules draft_;
    lockingvalve::PackageSettings settings_;
    std::vector<Controls> controls_;
    QComboBox *targetRegion_, *targetRule_;
    QLineEdit *targetSource_;
    QLabel *targetCompleteness_, *status_;
    QTabWidget *tabs_;
    const QStringList titles_ = {"Температура металла", "Размах температур", "Скорость нагрева"};
    static QComboBox *choice(const QString &key,
                             std::initializer_list<std::pair<const char *, const char *>> options,
                             const std::string &value) {
        auto c = new QComboBox;
        c->setObjectName(key);
        for (auto [label, data] : options) {
            c->addItem(QString::fromUtf8(label), QString::fromUtf8(data));
        }
        c->setCurrentIndex(c->findData(QString::fromStdString(value)));
        return c;
    }
    static QComboBox *region(const QString &key, const std::string &value) {
        return choice(key,
                      {{"Не выбрана", "unspecified"},
                       {"Вся модель", "whole_model"},
                       {"Внутренняя стенка", "inner_wall"},
                       {"Наружная стенка", "outer_wall"},
                       {"Торец z = 0", "z_min"},
                       {"Торец z = L", "z_max"},
                       {"Середина стенки (цель МКЭ)", "center_wall"}},
                      value);
    }
    static bool readTime(QLineEdit *field, std::optional<double> &value) {
        using namespace std;
        auto text = field->text().trimmed();
        if (text.isEmpty()) {
            value.reset();
            return true;
        }
        bool ok = false;
        value = text.replace(',', '.').toDouble(&ok);
        return ok && isfinite(*value);
    }

    QFormLayout* addTab(const QString& title) {
        auto page = new QWidget;
        auto form = new QFormLayout(page);
        form->setContentsMargins(20, 20, 20, 20);
        form->setSpacing(16);
        auto scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setWidget(page);
        scroll->setFrameShape(QFrame::NoFrame);
        tabs_->addTab(scroll, title);
        return form;
    }

    // Считываем правила проверки отдельно от числовых пределов проекта.
    bool collect(bool requireComplete) {
        auto candidate = draft_;
        for (size_t i = 0; i < controls_.size(); ++i) {
            const auto &c = controls_[i];
            auto &d = candidate.criteria[i];
            d.region = c.region->currentData().toString().toStdString();
            d.interval = c.interval->currentData().toString().toStdString();
            d.equality = c.equality->currentData().toString().toStdString();
            d.source = c.source->text().toStdString();
            if (d.interval == "range") {
                if (!readTime(c.start, d.start_s) || !readTime(c.end, d.end_s)) {
                    tabs_->setCurrentIndex(int(i));
                    status_->setText("Укажите время числом в секундах.");
                    return false;
                }
            } else {
                d.start_s.reset();
                d.end_s.reset();
            }
        }
        candidate.target = {targetRegion_->currentData().toString().toStdString(),
                            targetRule_->currentData().toString().toStdString(),
                            targetSource_->text().toStdString()};
        auto issues = lockingvalve::validate_evaluation(candidate, settings_, requireComplete);
        if (requireComplete) completeness(issues);
        if (!issues.empty()) {
            showIssues(issues);
            return false;
        }
        draft_ = std::move(candidate);
        return true;
    }
    void showIssues(const std::vector<lockingvalve::Problem> &issues) {
        QString message;
        for (auto &issue : issues) {
            QString name = "Цель";
            for (int i = 0; i < 3; ++i) {
                if (issue.field.rfind("criteria." + draft_.criteria[i].quantity, 0) == 0) {
                    name = titles_[i];
                }
            }
            message += name + ": " + QString::fromStdString(issue.message) + "\n";
        }
        status_->setText(message.trimmed());
    }
    // Проверка полноты помогает найти пропуски до начала расчёта.
    void completeness(const std::vector<lockingvalve::Problem> &issues) {
        for (int i = 0; i < 3; ++i) {
            bool missing = false;
            for (auto &issue : issues) {
                missing |= (issue.field.rfind("criteria." + draft_.criteria[i].quantity, 0) == 0);
            }
            controls_[i].completeness->setText(missing ? "Критерий заполнен не полностью"
                                                       : "Критерий заполнен");
        }
        bool missing = false;
        for (auto &issue : issues) {
            missing |= (issue.field.rfind("target", 0) == 0);
        }
        targetCompleteness_->setText(missing ? "Описание цели неполное" : "Описание цели заполнено");
    }

public:
    CriteriaEditor(const lockingvalve::EvaluationRules &rules, const lockingvalve::PackageSettings &settings,
                   QWidget *parent = nullptr, bool controlled = false)
        : QDialog(parent), settings_(settings) {
            using namespace std;
        draft_ = lockingvalve::new_evaluation();
        for (auto &c : draft_.criteria) {
            for (auto &old : rules.criteria) {
                if (c.quantity == old.quantity) {
                    c = old;
                }
            }
        }
        draft_.target = rules.target;
        setObjectName("criteriaEditor");
        setWindowTitle("Область и источники критериев");
        setMinimumSize(530, 380);
        resize(QSize(820, 690).boundedTo(screen()->availableSize() - QSize(40, 70)));
        auto layout = new QVBoxLayout(this);
        layout->setContentsMargins(24, 24, 24, 24);
        layout->setSpacing(14);
        const bool fem = draft_.target.region == "center_wall";
        QString hint = "Пределы задаются в основной форме. Границы интервала должны совпадать с сохранёнными "
                       "моментами расчёта.";
        if (fem) {
            hint += " Перепад по толщине стенки проверяется автоматически за весь прогрев.";
        }
        if (controlled) {
            hint += " Скорость проверяется на внутренней стенке за весь прогрев.";
        }
        auto intro = new QLabel(hint);
        intro->setWordWrap(true);
        layout->addWidget(intro);
        tabs_ = new QTabWidget;
        layout->addWidget(tabs_, 1);
        for (int i = 0; i < 3; ++i) {
            auto &criterion = draft_.criteria[i];
            auto key = "criterion." + QString::fromStdString(criterion.quantity) + ".";
            auto form = addTab(titles_[i]);
            Controls c{};
            auto limit = i == 0 ? settings.max_c : i == 1 ? settings.max_delta_c : settings.max_rate_c_min;
            form->addRow("Предел", new QLabel((limit ? QString::number(*limit, 'g', 12) : "Не задан") +
                                              (i == 2 ? " °C/мин" : " °C")));
            c.region = region(key + "region", criterion.region);
            c.region->removeItem(c.region->findData("center_wall"));
            form->addRow("Область проверки", c.region);
            c.interval = choice(
                key + "interval",
                {{"Не выбран", "unspecified"}, {"Весь прогрев", "all"}, {"Заданный интервал", "range"}},
                criterion.interval);
            form->addRow("Временной интервал", c.interval);
            c.start =
                new QLineEdit(criterion.start_s ? QString::number(*criterion.start_s, 'g', 15) : QString());
            c.start->setObjectName(key + "start_s");
            form->addRow("Начало, с", c.start);
            c.end = new QLineEdit(criterion.end_s ? QString::number(*criterion.end_s, 'g', 15) : QString());
            c.end->setObjectName(key + "end_s");
            form->addRow("Конец, с", c.end);
            if (controlled && criterion.quantity == "heating_rate") {
                c.region->setCurrentIndex(c.region->findData("inner_wall"));
                c.interval->setCurrentIndex(c.interval->findData("all"));
                c.region->setEnabled(false);
                c.interval->setEnabled(false);
            }
            auto updateTimes = [interval = c.interval, start = c.start, end = c.end] {
                const bool range = interval->currentData() == "range";
                start->setEnabled(range);
                end->setEnabled(range);
            };
            connect(c.interval, &QComboBox::currentIndexChanged, this, updateTimes);
            updateTimes();
            c.equality = choice(key + "equality",
                                {{"Не задано", "unspecified"},
                                 {"Равенство допустимо", "allow"},
                                 {"Равенство считается нарушением", "violation"}},
                                criterion.equality);
            form->addRow("При равенстве пределу", c.equality);
            c.source = new QLineEdit(QString::fromStdString(criterion.source));
            c.source->setObjectName(key + "source");
            form->addRow("Источник предела", c.source);
            c.completeness = new QLabel;
            c.completeness->setObjectName(key + "completeness");
            form->addRow(c.completeness);
            controls_.push_back(c);
        }
        auto form = addTab("Цель прогрева");
        auto number = [](optional<double> n) {
            return n ? QString::number(*n, 'g', 12) : QString("Не задано");
        };
        form->addRow("Целевая температура", new QLabel(number(settings.target_c) + " °C"));
        form->addRow("Допуск", new QLabel(number(settings.tolerance_c) + " °C"));
        form->addRow("Предельная длительность", new QLabel(number(settings.max_duration_s) + " с"));
        targetRegion_ = region("target.region", draft_.target.region);
        form->addRow("Область цели", targetRegion_);
        targetRule_ = choice("target.rule",
                             {{"Не задано", "unspecified"},
                              {"Минимальная температура в пределах допуска цели", "minimum_within_tolerance"},
                              {"Средняя температура в пределах допуска цели", "mean_within_tolerance"},
                              {"Первое пересечение температуры середины стенки (МКЭ)", "first_crossing"}},
                             draft_.target.rule);
        form->addRow("Правило достижения", targetRule_);
        if (fem) {
            targetRegion_->setEnabled(false);
            targetRule_->setEnabled(false);
            targetRule_->setToolTip("Цель модели НИР: первое пересечение температуры середины стенки");
        } else {
            targetRegion_->removeItem(targetRegion_->findData("center_wall"));
            targetRule_->removeItem(targetRule_->findData("first_crossing"));
        }
        targetSource_ = new QLineEdit(QString::fromStdString(draft_.target.source));
        targetSource_->setObjectName("target.source");
        form->addRow("Источник цели", targetSource_);
        targetCompleteness_ = new QLabel;
        form->addRow(targetCompleteness_);
        status_ = new QLabel("Проверка полноты не является положительной инженерной оценкой.");
        status_->setObjectName("criteriaStatus");
        status_->setWordWrap(true);
        auto messages = new QScrollArea;
        messages->setWidgetResizable(true);
        messages->setWidget(status_);
        messages->setMinimumHeight(55);
        messages->setMaximumHeight(100);
        layout->addWidget(messages);
        auto row = new QHBoxLayout;
        auto check = new QPushButton("Проверить полноту");
        check->setObjectName("checkCriteria");
        row->addWidget(check);
        connect(check, &QPushButton::clicked, this, [this] {
            if (collect(true)) {
                status_->setText("Все поля заполнены. Проверьте обоснование пределов перед расчётом.");
            }
        });
        row->addStretch();
        auto cancel = new QPushButton("Отмена");
        row->addWidget(cancel);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        auto save = new QPushButton(fem ? "Применить" : "Сохранить черновик");
        save->setObjectName("saveCriteria");
        save->setProperty("primary", true);
        row->addWidget(save);
        connect(save, &QPushButton::clicked, this, [this, fem] {
            if (collect(fem)) {
                accept();
            }
        });
        layout->addLayout(row);
        completeness(lockingvalve::validate_evaluation(draft_, settings_, true));
    }
    const lockingvalve::EvaluationRules &rules() const { return draft_; }
};
