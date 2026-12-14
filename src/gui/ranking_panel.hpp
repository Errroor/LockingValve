// Показывает рейтинг режимов и причины исключения вариантов. Даёт открыть подробные проверки и
// подтвердить выбор инженера.

#pragma once
#include "lockingvalve/heating_limits.hpp"
#include "batch_controller.hpp"
#include "constraint_panel.hpp"
#include "lockingvalve/ranking.hpp"
#include "ranking_io.hpp"
#include "decision_dialog.hpp"
#include "decision_store.hpp"
#include <QCryptographicHash>
#include <QComboBox>
#include <QDialog>
#include <QDateTime>
#include <QPointer>
#include <QFileDialog>
#include <QFrame>
#include <QGridLayout>
#include <QFutureWatcher>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <algorithm>
#include <QtConcurrent/QtConcurrentRun>

class RankingPanel final : public QFrame {
    struct Outcome { lockingvalve::RankingReport report; QString error; quint64 generation = 0; };
    struct DecisionOutcome { lockingvalve::Json record; QString error; quint64 generation = 0; };
    std::vector<BatchItem> items_;
    QString batchId_;
    bool running_ = false, stale_ = false, busy_ = false;
    quint64 generation_ = 0;
    std::optional<lockingvalve::RankingReport> report_;
    lockingvalve::Json protocol_;
    std::unique_ptr<QTemporaryDir> directory_;
    QComboBox* policy_;
    QPushButton *apply_, *save_, *check_;
    QLabel* status_;
    QTableWidget* table_;
    QPlainTextEdit *details_, *mpiDetails_;
    std::vector<BatchItem> parallel_;
    QFutureWatcher<Outcome>* watcher_;
    DecisionStore decisions_;
    QPushButton *confirm_, *saveDecisions_;
    QLabel* decisionStatus_;
    QFutureWatcher<DecisionOutcome>* decisionWatcher_;
    QPointer<DecisionDialog> decisionDialog_;
    static std::string utcNow() { return QDateTime::currentDateTimeUtc().toString("yyyy-MM-dd'T'HH:mm:ss'Z'").toStdString(); }
    // Наличие строки в таблице ещё не означает, что режим можно подтвердить.
    bool canConfirm() const {
        auto index = selected();
        return !busy_ && !running_ && !stale_ && report_ && report_->ranked && report_->comparable && index &&
            *index < report_->rows.size() && report_->rows[*index].candidate && !property("rankingPath").toString().isEmpty();
    }
    void refreshDecision() {
        using namespace std;
        const auto* current = decisions_.current(); const auto* last = decisions_.last();
        setProperty("decisionCurrent", current != nullptr);
        setProperty("decisionId", current ? QString::fromStdString(current->at("decision_id")) : QString());
        setProperty("decisionJournalPath", QFile::exists(decisions_.path()) ? decisions_.path() : QString());
        QString text;
        if (current) {
            string name = current->at("mode_id");
            for (const auto& row : current->at("ranking_snapshot").at("rows")) if (row.at("run_id") == current->at("run_id")) name = row.at("mode_name");
            text = "Подтвержден режим " + QString::fromStdString(name) + ".\nИнженер: " + QString::fromStdString(current->at("engineer")) +
            " · " + QString::fromStdString(current->at("confirmed_at_utc")) + " (UTC)\nЗапуск: " + QString::fromStdString(current->at("run_id")) + ". Решение относится только к сохраненному снимку.";
        }
        else if (last) text = "Прежнее решение неактуально для текущего сравнения. Оно сохранено в журнале.\nИнженер: " + QString::fromStdString(last->at("engineer")) + " · запуск " + QString::fromStdString(last->at("run_id"));
        else text = "Выбор инженером еще не подтвержден. Автоматический порядок не создает решение.";
        if (!decisions_.error().isEmpty()) text += "\nОшибка записи журнала: " + decisions_.error();
        decisionStatus_->setText(text); saveDecisions_->setEnabled(decisions_.hasRecords());
    }
    void invalidateDecision(const QString& reason) {
        decisions_.invalidate(reason.left(150), utcNow()); refreshDecision();
    }
    void decisionCompleted() {
        using namespace std;
        auto outcome = decisionWatcher_->result(); busy_ = false; buttons();
        if (!decisionDialog_ || !decisionDialog_->isVisible()) return;
        if (outcome.generation != generation_) { decisionDialog_->showError("Данные или сравнение изменились. Отмените форму и повторите проверку."); return; }
        if (!outcome.error.isEmpty()) { decisionDialog_->showError(outcome.error); return; }
        try { decisions_.confirm(outcome.record); refreshDecision(); decisionDialog_->accept(); }
        catch (const exception& error) { refreshDecision(); decisionDialog_->showError(QString::fromUtf8(error.what())); }
    }
    // Перед записью решения связываем выбранную строку с конкретным запуском.
    void confirmSelected() {
        using namespace std;
        if (!canConfirm()) return;
        auto index = *selected(); auto expected = protocol_; auto run = report_->rows[index].run_id; auto openingGeneration = generation_;
        DecisionDialog dialog(report_->rows[index],this); decisionDialog_ = &dialog;
        dialog.submit = [this, expected, run, openingGeneration](const QString& engineer) {
            if (!canConfirm() || generation_ != openingGeneration || protocol_ != expected) { decisionDialog_->showError("Сравнение устарело. Отмените форму и выполните новую проверку."); return; }
            auto items = items_; auto confirmedAt = utcNow(); auto id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString(); auto generation = generation_;
            busy_ = true; decisionDialog_->setWorking(true); buttons();
            decisionWatcher_->setFuture(QtConcurrent::run([items = std::move(items), expected, run, engineer = engineer.toStdString(), confirmedAt, id, generation] {
                DecisionOutcome outcome; outcome.generation = generation;
                try { outcome.record = lockingvalve::make_decision(load_ranking_inputs(items), expected, run, engineer, confirmedAt, id); }
                catch (const exception& error) { outcome.error = QString::fromUtf8(error.what()); }
                return outcome;
            }));
        };
        connect(&dialog,&QDialog::rejected,this,[this] { if (busy_) ++generation_; });
        dialog.exec(); decisionDialog_.clear(); buttons();
    }
    static QString number(std::optional<double> value) { return value ? QString::number(*value, 'g', 8) : QString("–"); }
    static QString human(std::string text) {
        auto result = QString::fromStdString(text);
        result.replace("max_temperature", "температура металла").replace("temperature_difference", "перепад температуры").replace("heating_rate", "скорость нагрева");
        return result;
    }
    void buttons() {
        apply_->setEnabled(!busy_ && !running_ && !stale_ && !items_.empty());
        policy_->setEnabled(!busy_);
        save_->setEnabled(!busy_ && !stale_ && !property("rankingPath").toString().isEmpty());
        confirm_->setEnabled(canConfirm());
    }
    void clearReport(const QString& message) {
        invalidateDecision(message);
        ++generation_; report_.reset(); protocol_ = nullptr; setProperty("rankingPath", QString());
        setProperty("state", "unavailable"); status_->setText(message); render(); buttons();
    }
    std::optional<size_t> selected() const {
        auto item = table_->item(table_->currentRow(), 0);
        if (!item) return {}; return size_t(item->data(Qt::UserRole).toULongLong());
    }
    QString describeRun(const BatchItem& item) const {
        const auto& q=item.request;
        QString text;
        for (auto& mode : q.project.modes) if (mode.id == q.mode_id) {
            text = QString::fromStdString(mode.name) + "\nЗапуск: " + QString::fromStdString(q.run_id) + "\nРевизия входов: " + QString::fromStdString(q.input_revision);
            text += QString("\nПроцессы — %1   ·   %2").arg(item.processes).arg(job_state_label(item.state));
            if(item.state==JobState::Completed)
                text += QString("\nВремя расчета — %1 с\nПолное время — %2 с").arg(item.compute_s,0,'g',5).arg(item.wall_s,0,'g',5);
            else if(!item.message.isEmpty())text+="\n"+item.message;
            text += QString("\nСетка %1×%2; шаг не более %3 с; сохранение каждые %4 с; длительность %5 с.").arg(q.nr).arg(q.nz).arg(q.max_step_s).arg(q.output_interval_s).arg(q.duration_s);
            text += "\nНачальная температура: " + number(q.project.initial_c) + " °C. Материал: " + QString::fromStdString(q.project.material.id);
            text += "\nПлотность " + number(q.project.material.density) + " кг/м³; теплоемкость " + number(q.project.material.heat_capacity) + " Дж/(кг·К); теплопроводность " + number(q.project.material.conductivity) + " Вт/(м·К).";
            text += "\nЦель: " + number(q.project.settings.target_c) + " ± " + number(q.project.settings.tolerance_c) + " °C; предельная длительность " + number(q.project.settings.max_duration_s) + " с.";
            text += "\nИсточник цели: " + QString::fromStdString(q.project.evaluation.target.source);
            text += "\nРадиусы: " + number(q.project.geometry.inner_mm) + "…" + number(q.project.geometry.outer_mm) + " мм; длина: " + number(q.project.geometry.length_mm) + " мм.";
            text += "\nПараметры режима: от " + number(mode.start_c) + " до " + number(mode.end_c) + " °C; нарастание " + number(mode.ramp_s) + " с; теплоотдача " + number(mode.transfer) + " Вт/(м²·К).";
            for (auto& boundary : mode.boundaries) {
                const auto name = boundary.region == "inner_wall" ? "Внутренняя стенка" : boundary.region == "outer_wall" ? "Наружная стенка" : boundary.region == "z_min" ? "Торец z = 0" : "Торец z = L";
                const auto type = boundary.type == "convection" ? "конвекция" : boundary.type == "temperature" ? "заданная температура" : boundary.type == "insulated" ? "теплоизоляция" : "не задано";
                text += "\n" + QString(name) + ": " + type;
                if (boundary.transfer) text += "; теплоотдача " + number(boundary.transfer) + " Вт/(м²·К)";
                if (boundary.type != "insulated") {
                    auto interpolation = boundary.interpolation == "linear" ? "линейно" : boundary.interpolation == "previous" ? "предыдущее значение" : "не задано";
                    auto jumps = boundary.jumps == "reject" ? "запрещены" : boundary.jumps == "right_continuous" ? "значение после перехода" : "не задано";
                    auto after = boundary.after_last == "hold" ? "сохраняется последнее значение" : boundary.after_last == "stop" ? "расчет останавливается" : "не задано";
                    text += "\n    Между точками: " + QString(interpolation) + "; скачки: " + jumps + "; после профиля: " + after;
                }
                for (auto& point : boundary.points) text += "\n    " + number(point.time_s) + " с: " + number(point.temperature_c) + " °C";
                text += "\n    Источник: " + QString::fromStdString(boundary.source);
            }
        }
        if(!item.resultPath.isEmpty())text+="\nФайл результата: "+item.resultPath;
        return text;
    }
    void describeSelected() {
        check_->setEnabled(false);
        confirm_->setEnabled(false);
        details_->clear();
        mpiDetails_->clear();
        auto index=selected();
        if(!index || *index>=items_.size())return;
        const auto& current=items_[*index];
        QString reason;
        if(report_ && *index<report_->rows.size()){
            const auto& row=report_->rows[*index];
            reason="\n\n"+human(row.reason)+"\n"+human(row.order_reason);
            check_->setEnabled(!row.constraints.checks.empty());
        }
        auto display=[&](const BatchItem& item){
            auto view=item.mpi?mpiDetails_:details_;
            view->setPlainText(describeRun(item)+reason);
        };
        display(current);
        for(const auto& item:parallel_){
            if(item.mpi && item.request.mode_id==current.request.mode_id &&
               item.request.input_revision==current.request.input_revision){
                display(item);
                break;
            }
        }
        confirm_->setEnabled(canConfirm());
    }
    void render() {
        using namespace std;
        QSignalBlocker blocker(table_); table_->setRowCount(int(items_.size()));
        vector<size_t> order;
        if (report_ && report_->ranked) order = report_->order;
        for (size_t i = 0; i < items_.size(); ++i) if (std::find(order.begin(), order.end(), i) == order.end()) order.push_back(i);
        for (size_t display = 0; display < order.size(); ++display) {
            size_t i = order[display]; const auto& item = items_[i]; QString name;
            for (auto& mode : item.request.project.modes) if (mode.id == item.request.mode_id) name = QString::fromStdString(mode.name);
            QStringList values = {"–", name, job_state_label(item.state), "–", "–", "–", "–", "Проверка кандидатов еще не выполнена"};
            if (report_ && i < report_->rows.size()) {
                const auto& row = report_->rows[i]; values = {row.rank ? QString::number(*row.rank) : "–", name,
                    row.candidate ? "Кандидат" : "Исключен", number(row.target_time_s), number(row.margins[0]), number(row.margins[1]), number(row.margins[2]),
                    human(row.order_reason.empty() ? row.reason : row.order_reason)};
            }
            for (int col = 0; col < values.size(); ++col) {
                if(col==7 && report_ && i<report_->rows.size() && lockingvalve::controlled(item.request.project)){
                    const auto& row=report_->rows[i];
                    if(row.rank)values[col]=*row.rank==1?"Минимальное время":"Следующий по порядку";
                    else if(row.constraints.has_violations){
                        QStringList reasons;
                        for(const auto& c:row.constraints.checks)if(c.state=="violated")
                            reasons << (c.quantity=="temperature_difference"?"Размах":c.quantity=="wall_gap"?"ΔT стенки":c.quantity=="heating_rate"?"Скорость":"T");
                        values[col]=reasons.join(", ");
                    }
                }
                auto cell = new QTableWidgetItem(values[col]); cell->setToolTip(values[col]);
                if(report_ && report_->rows[i].rank==1){
                    cell->setBackground(QColor("#ddf5eb"));
                    cell->setForeground(QColor("#105844"));
                }else if(report_ && report_->rows[i].constraints.has_violations){
                    cell->setBackground(QColor("#ffe6eb"));
                    cell->setForeground(QColor("#a10f2d"));
                }
                if (report_ && i < report_->rows.size()) {
                    auto& row = report_->rows[i];
                    auto original = col == 3 ? row.target_time_s : col >= 4 && col <= 6 ? row.margins[size_t(col - 4)] : optional<double>();
                    if (original) cell->setToolTip(QString::number(*original, 'g', 17));
                }
                cell->setData(Qt::UserRole, qulonglong(i));
                if (col == 1) cell->setToolTip(name + "\n" + QString::fromStdString(item.request.run_id));
                table_->setItem(int(display), col, cell);
            }
        }
        if (table_->rowCount()) table_->setCurrentCell(0, 0);
        describeSelected();
    }
    void start() {
        using namespace std;
        if (busy_ || running_ || stale_ || items_.empty()) return;
        invalidateDecision("Сравнение выполняется повторно");
        auto items = items_; auto policy = policy_->currentData().toString().toStdString();
        auto generation = ++generation_; report_.reset(); protocol_ = nullptr; setProperty("rankingPath", QString());
        busy_ = true; setProperty("state", "checking"); status_->setText("Проверяются результаты, общие условия, цель и ограничения…"); render(); buttons();
        watcher_->setFuture(QtConcurrent::run([items = std::move(items), policy, generation] {
            Outcome outcome; outcome.generation = generation;
            try {
                outcome.report = lockingvalve::rank_modes(load_ranking_inputs(items), policy);
            } catch (const exception& error) { outcome.error = QString::fromUtf8(error.what()); }
            return outcome;
        }));
    }
    void completed() {
        using namespace std;
        auto outcome = watcher_->result(); busy_ = false;
        if (outcome.generation != generation_) { buttons(); return; }
        if (!outcome.error.isEmpty()) { clearReport("Сравнение недоступно: " + outcome.error); return; }
        report_ = std::move(outcome.report); protocol_ = lockingvalve::encode_ranking(*report_); protocol_["batch_id"] = batchId_.toStdString();
        setProperty("state", QString::fromStdString(report_->state));
        QString message = QString::fromStdString(report_->reason);
        message.replace("Режим инженером не подтвержден", "Решение инженера показано отдельно ниже");
        const bool unique=report_->ranked && report_->leading_run_ids.size()==1 && !report_->order.empty();
        if(unique){
            const auto& best=report_->rows.at(report_->order.front());
            message=QString("Рекомендован %1   ·   До цели %2 мин   ·   Запас скорости %3 °C/мин")
                .arg(QString::fromStdString(best.mode_name)).arg(*best.target_time_s/60.,0,'f',2).arg(number(best.margins[2]));
        }else if(report_->leading_run_ids.size()>1)message="Несколько равноценных режимов на первом месте";
        if (!items_.empty() && items_.front().request.project.demonstration) message.prepend("Учебный пакет. ");
        if (!report_->differences.empty()) {
            message += "\nРазличаются общие условия: ";
            for (auto& key : report_->differences) {
                auto label = key == "mesh" ? "сетка" : key == "time" ? "временные настройки" : key == "input_revision" ? "ревизия входов" : key == "execution" ? "реализация или процессы" :
                    key == "project.geometry" ? "геометрия" : key == "project.material" ? "материал" : key == "project.initial_temperature_c" ? "начальная температура" : key == "project.settings" ? "цель или пределы" : key == "project.evaluation" ? "области и правила критериев" : "идентификаторы или версии";
                message += QString(label) + "; ";
            }
        }
        directory_ = make_unique<QTemporaryDir>(QDir::tempPath() + "/LockingValve-ranking-XXXXXX");
        bool saved = false;
        if (directory_->isValid()) {
            auto path = directory_->filePath("ranking.json"); QSaveFile file(path); auto payload = QByteArray::fromStdString(protocol_.dump(2));
            if (file.open(QIODevice::WriteOnly) && file.write(payload) == payload.size() && file.commit()) {
                directory_->setAutoRemove(false); setProperty("rankingPath", path); saved = true;
            }
        }
        if(!saved)message+="\nНе удалось сохранить протокол сравнения.";
        status_->setText(message); render(); buttons();
        if(unique && selectLeader)selectLeader(report_->order.front());
    }
public:
    explicit RankingPanel(QWidget* parent = nullptr, const QString& decisionStoragePath = {}) : QFrame(parent), decisions_(decisionStoragePath) {
        setObjectName("rankingPanel"); auto layout = new QVBoxLayout(this); layout->setContentsMargins(24, 24, 24, 24);
        auto title = new QLabel("Сравнение рассчитанных режимов"); title->setProperty("role", "section"); layout->addWidget(title);
        policy_ = new QComboBox; policy_->setObjectName("rankingPolicy"); policy_->addItem("Правило порядка не выбрано", "unspecified");
        policy_->addItem("Минимальное время до цели с учетом ограничений", lockingvalve::time_margin_order); layout->addWidget(policy_);
        auto actions = new QHBoxLayout; apply_ = new QPushButton("Проверить и сравнить режимы"); apply_->setObjectName("rankModes");
        save_ = new QPushButton("Сохранить сравнение режимов"); save_->setObjectName("saveRanking"); check_ = new QPushButton("Проверка выбранного режима"); check_->setObjectName("openRankCheck");
        actions->addWidget(apply_); actions->addWidget(save_); actions->addWidget(check_); layout->addLayout(actions);
        status_ = new QLabel("Нет расчетного пакета. Рекомендация отсутствует"); status_->setObjectName("rankingStatus"); status_->setTextFormat(Qt::PlainText); status_->setWordWrap(true); layout->addWidget(status_);
        table_ = new QTableWidget(0, 8); table_->setObjectName("modeRanking"); table_->setHorizontalHeaderLabels({"Место", "Режим", "Статус", "Цель, с", "Запас T, °C", "Запас размаха, °C", "Запас V, °C/мин", "Причина"});
        table_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        table_->horizontalHeader()->setMinimumSectionSize(54);
        table_->horizontalHeader()->setSectionResizeMode(7,QHeaderView::Stretch);
        table_->horizontalHeader()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
        table_->setStyleSheet("QTableWidget::item{padding:3px;}QHeaderView::section{padding:4px;}");
        table_->verticalHeader()->hide();
        table_->verticalHeader()->setDefaultSectionSize(42);
        table_->setSelectionBehavior(QAbstractItemView::SelectRows); table_->setSelectionMode(QAbstractItemView::SingleSelection); table_->setEditTriggers(QAbstractItemView::NoEditTriggers); table_->setMinimumHeight(160); table_->setMaximumHeight(260); layout->addWidget(table_);
        auto more=new QPushButton("Параметры выбранного режима");
        more->setCheckable(true);layout->addWidget(more,0,Qt::AlignLeft);
        auto pair=new QWidget;
        pair->setObjectName("modeParameters");
        auto columns=new QGridLayout(pair);
        columns->setContentsMargins(0,0,0,0);
        columns->setHorizontalSpacing(14);
        auto column=[&](int i,QString title,QString id){
            auto header=new QLabel(title);
            header->setStyleSheet("font-weight:600; color:#234476;");
            auto view=new QPlainTextEdit;
            view->setReadOnly(true);
            view->setObjectName(id);
            view->setAccessibleName(title);
            view->setPlaceholderText("Нет данных для этого запуска");
            view->setMinimumHeight(200);
            view->setMaximumHeight(270);
            columns->addWidget(header,0,i);
            columns->addWidget(view,1,i);
            columns->setColumnStretch(i,1);
            return view;
        };
        details_=column(0,"Последовательный расчет","rankingModeDetails");
        mpiDetails_=column(1,"Параллельный расчет (MPI)","rankingMpiDetails");
        for(auto view:{details_,mpiDetails_}){
            auto other=view==details_?mpiDetails_:details_;
            connect(view->verticalScrollBar(),&QScrollBar::valueChanged,other,[other](int value){
                QSignalBlocker block(other->verticalScrollBar());
                other->verticalScrollBar()->setValue(value);
            });
        }
        pair->hide();
        layout->addWidget(pair);
        connect(more,&QPushButton::toggled,pair,&QWidget::setVisible);
        auto decisionTitle = new QLabel("Решение инженера"); decisionTitle->setProperty("role","section"); layout->addWidget(decisionTitle);
        auto decisionActions = new QHBoxLayout; confirm_ = new QPushButton("Подтвердить выбранный режим"); confirm_->setObjectName("confirmEngineerMode"); saveDecisions_ = new QPushButton("Сохранить журнал решений"); saveDecisions_->setObjectName("saveDecisionJournal"); decisionActions->addWidget(confirm_); decisionActions->addWidget(saveDecisions_); decisionActions->addStretch(); layout->addLayout(decisionActions);
        decisionStatus_ = new QLabel; decisionStatus_->setObjectName("engineerDecisionStatus"); decisionStatus_->setTextFormat(Qt::PlainText); decisionStatus_->setWordWrap(true); layout->addWidget(decisionStatus_);
        decisionWatcher_ = new QFutureWatcher<DecisionOutcome>(this);
        connect(decisionWatcher_,&QFutureWatcher<DecisionOutcome>::finished,this,[this] { decisionCompleted(); });
        connect(confirm_,&QPushButton::clicked,this,[this] { confirmSelected(); });
        connect(saveDecisions_,&QPushButton::clicked,this,[this] {
            if (!decisions_.hasRecords()) return;
            auto path = QFileDialog::getSaveFileName(this,"Сохранить журнал решений",{},"JSON (*.json)"); if (path.isEmpty()) return;
            QSaveFile file(path); auto payload = QByteArray::fromStdString(decisions_.document().dump(2));
            if (!file.open(QIODevice::WriteOnly) || file.write(payload) != payload.size() || !file.commit()) decisionStatus_->setText("Не удалось сохранить копию журнала. Исходный журнал сохранен по прежнему пути.");
        });
        watcher_ = new QFutureWatcher<Outcome>(this);
        connect(apply_, &QPushButton::clicked, this, [this] { start(); });
        connect(policy_, &QComboBox::currentIndexChanged, this, [this] { clearReport("Правило изменено. Повторите проверку и сравнение; рекомендация отсутствует"); });
        connect(table_, &QTableWidget::currentCellChanged, this, [this] { describeSelected(); });
        connect(watcher_, &QFutureWatcher<Outcome>::finished, this, [this] { completed(); });
        connect(check_, &QPushButton::clicked, this, [this] {
            auto i = selected(); if (!report_ || !i || *i >= report_->rows.size()) return;
            auto& row = report_->rows[*i]; QDialog dialog(this); dialog.setWindowTitle("Проверка режима " + QString::fromStdString(row.mode_name)); dialog.resize(1000, 700);
            auto box = new QVBoxLayout(&dialog); auto scroll = new QScrollArea; scroll->setWidgetResizable(true); auto view = new ConstraintPanel; view->setReport(row.constraints, QString::fromStdString(row.mode_name)); scroll->setWidget(view); box->addWidget(scroll);
            auto close = new QPushButton("Закрыть"); box->addWidget(close); connect(close, &QPushButton::clicked, &dialog, &QDialog::accept); dialog.exec();
        });
        connect(save_, &QPushButton::clicked, this, [this] {
            if (protocol_.is_null()) return; auto path = QFileDialog::getSaveFileName(this, "Сохранить сравнение режимов", {}, "JSON (*.json)"); if (path.isEmpty()) return;
            auto payload = QByteArray::fromStdString(protocol_.dump(2)); QSaveFile file(path);
            if (!file.open(QIODevice::WriteOnly) || file.write(payload) != payload.size() || !file.commit()) status_->setText("Не удалось сохранить копию сравнения режимов");
        });
        refreshDecision(); buttons(); check_->setEnabled(false);
    }
    std::function<void(size_t)> selectLeader;
    void evaluateBatch(){start();}
    bool busy() const { return busy_; }
    const lockingvalve::Json& archiveRanking() const { return protocol_; }
    const lockingvalve::Json& archiveDecisions() const { return decisions_.document(); }
    void markPrevious() {
        if (items_.empty()) return; stale_ = true;
        clearReport("Входы изменены. Показан предыдущий пакет; для текущих входов нужен новый расчет. Рекомендация отсутствует");
    }
    void setBatch(const std::vector<BatchItem>& items, bool running, const QString& id, const std::vector<BatchItem>& parallel={}) {
        if(running)parallel_.clear();
        else parallel_=parallel;
        bool changed = batchId_ != id || items_.size() != items.size() || running_ != running;
        if (batchId_ != id) { stale_ = false; batchId_ = id; items_ = items; }
        else if (!running || items_.size() != items.size()) items_ = items;
        else for (size_t i = 0; i < items.size(); ++i) {
            auto& old = items_[i]; const auto& next = items[i];
            if (old.state != next.state || old.message != next.message || old.resultPath != next.resultPath) {
                changed = true; old.state = next.state; old.message = next.message; old.resultPath = next.resultPath;
            }
        }
        running_ = running;
        if (changed) clearReport(stale_ ? "Входы изменены; пакет относится к предыдущему снимку. Рекомендация отсутствует" :
            running_ ? "Пакет выполняется. Порядок и рекомендация пока недоступны" : "Пакет завершен. Проверьте кандидатов и выберите правило порядка");
    }
};
