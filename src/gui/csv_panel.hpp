// Отвечает за выбор вида CSV, состава выгрузки и места сохранения файла. Сообщает пользователю об
// успехе или ошибке записи.

#pragma once
#include "csv_export.hpp"
#include <algorithm>
#include <QComboBox>
#include <QDialog>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>
class CsvChoiceDialog final : public QDialog {
    QComboBox *selection_;

public:
    explicit CsvChoiceDialog(const csv_export::Source &source, lockingvalve::CsvKind kind,
                             QWidget *parent = nullptr)
        : QDialog(parent) {
        setObjectName("csvChoiceDialog");
        setWindowTitle("Состав выгрузки CSV");
        resize(740, 360);
        auto layout = new QVBoxLayout(this);
        auto description = new QLabel(
            kind == lockingvalve::CsvKind::Summary
                ? "В сводке одна строка на критерий. Для МКЭ их четыре, включая перепад по толщине стенки. "
                  "Для архивной модели три. В каждой строке указаны критерий, его единица, предел, факт, "
                  "запас, статус и источник. Также сохраняются время цели и максимумы по всей стенке."
            : kind == lockingvalve::CsvKind::Field
                ? "Температурное поле: строка на каждый активный узел МКЭ или ячейку FVM в каждый "
                  "сохраненный момент. Время – секунды, координаты – метры, температура – °C."
                : "Контрольные точки: строка на точку в каждый сохраненный момент. Время – секунды, заданные "
                  "координаты и положение опорного узла или центра ячейки – метры, температура – °C, "
                  "скорость – °C/мин. Если точки не сохранялись, используются начальные T1–T3.");
        description->setWordWrap(true);
        layout->addWidget(description);
        selection_ = new QComboBox;
        selection_->setObjectName("csvSelection");
        selection_->addItem("Все режимы последнего пакета", QString());
        bool demonstration = false;
        for (const auto &item : source.items) {
            QString name;
            for (const auto &mode : item.request.project.modes) {
                if (mode.id == item.request.mode_id) {
                    name = QString::fromStdString(mode.name);
                }
            }
            selection_->addItem(name + " · " + job_state_label(item.state) + " · " +
                                    QString::fromStdString(item.request.run_id),
                                QString::fromStdString(item.request.run_id));
            demonstration |= item.request.project.demonstration;
        }
        if (kind != lockingvalve::CsvKind::Summary) {
            int index = selection_->findData(QString::fromStdString(source.selected_run));
            if (index >= 0) {
                selection_->setCurrentIndex(index);
            }
        }
        layout->addWidget(new QLabel("Режимы для выгрузки"));
        layout->addWidget(selection_);
        auto note =
            new QLabel("CSV: UTF-8, запятая между столбцами, точка в числах. Пропуск – пустое поле. "
                       "Идентификаторы, версии и признак учебных данных включены в каждую строку. "
                       "Используются сохраненные входы запусков; изменения текущей формы в них не входят.");
        note->setWordWrap(true);
        layout->addWidget(note);
        auto state = new QLabel((source.context.batch_complete
                                     ? QString("Пакет завершен полностью.")
                                     : QString("Пакет неполный. Неуспешный режим сохраняется с пометкой и "
                                               "пустыми температурными значениями.")) +
                                (demonstration ? " Учебные исходные данные." : ""));
        state->setObjectName("csvCompositionStatus");
        state->setWordWrap(true);
        layout->addWidget(state);
        layout->addStretch();
        auto actions = new QHBoxLayout;
        actions->addStretch();
        auto cancel = new QPushButton("Отмена");
        cancel->setObjectName("cancelCsv");
        auto choose = new QPushButton("Выбрать файл");
        choose->setObjectName("chooseCsvFile");
        actions->addWidget(cancel);
        actions->addWidget(choose);
        layout->addLayout(actions);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        connect(choose, &QPushButton::clicked, this, &QDialog::accept);
    }
    std::string selectedRun() const { return selection_->currentData().toString().toStdString(); }
};
class CsvPanel final : public QFrame {
    struct Outcome {
        QString path, error;
        lockingvalve::CsvStats stats;
    };
    bool busy_ = false;
    std::vector<QPushButton *> buttons_;
    QLabel *status_;
    QFutureWatcher<Outcome> *watcher_;
    // Выбор состава выгрузки предшествует выбору пути к файлу.
    void begin(lockingvalve::CsvKind kind) {
        using namespace std;
        if (busy_ || !source) {
            return;
        }
        try {
            auto frozen = source();
            if (frozen.items.empty()) {
                throw runtime_error("Нет расчетов для выгрузки");
            }
            CsvChoiceDialog choice(frozen, kind, this);
            if (choice.exec() != QDialog::Accepted) {
                return;
            }
            auto selected = choice.selectedRun();
            if (!selected.empty()) {
                frozen.items.erase(
                    std::remove_if(frozen.items.begin(), frozen.items.end(),
                                   [&](const auto &item) { return item.request.run_id != selected; }),
                    frozen.items.end());
            }
            auto path = QFileDialog::getSaveFileName(this, "Сохранить CSV", {}, "CSV (*.csv)");
            if (!path.isEmpty()) {
                saveTo(path, kind, std::move(frozen));
            }
        } catch (const exception &error) {
            status_->setText("CSV не сохранен: " + QString::fromUtf8(error.what()));
        }
    }

public:
    std::function<csv_export::Source()> source;
    explicit CsvPanel(QWidget *parent = nullptr) : QFrame(parent) {
        setObjectName("csvPanel");
        auto layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        status_ = new QLabel;
        status_->setObjectName("csvStatus");
        status_->setTextFormat(Qt::PlainText);
        status_->setWordWrap(true);
        layout->addWidget(status_);
        watcher_ = new QFutureWatcher<Outcome>(this);
        connect(watcher_, &QFutureWatcher<Outcome>::finished, this, [this] {
            auto out = watcher_->result();
            busy_ = false;
            for (auto button : buttons_) {
                button->setEnabled(true);
            }
            if (!out.error.isEmpty()) {
                status_->setText("CSV не сохранен: " + out.error);
                return;
            }
            setProperty("csvSavedPath", out.path);
            setProperty("csvRows", qulonglong(out.stats.rows));
            status_->setText(
                "CSV сохранен: " + out.path +
                QString("\nСтрок данных: %1. Пропущенные значения оставлены пустыми.").arg(out.stats.rows));
        });
    }
    void attach(QPushButton *button, lockingvalve::CsvKind kind) {
        buttons_.push_back(button);
        connect(button, &QPushButton::clicked, this, [this, kind] { begin(kind); });
    }
    bool busy() const { return busy_; }
    // Пока идёт запись, повторный запуск выгрузки блокируется.
    void saveTo(const QString &path, lockingvalve::CsvKind kind, csv_export::Source frozen) {
        using namespace std;
        if (busy_) {
            return;
        }
        busy_ = true;
        for (auto button : buttons_) {
            button->setEnabled(false);
        }
        status_->setText("Проверяются результаты и записывается CSV…");
        frozen.context.export_id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
        frozen.context.exported_at_utc =
            QDateTime::currentDateTimeUtc().toString("yyyy-MM-dd'T'HH:mm:ss'Z'").toStdString();
        watcher_->setFuture(QtConcurrent::run([path, kind, frozen = std::move(frozen)] {
            Outcome out;
            out.path = path;
            try {
                out.stats = csv_export::save(path, kind, frozen);
            } catch (const exception &error) {
                out.error = QString::fromUtf8(error.what());
            }
            return out;
        }));
    }
};
