// Связывает поле, графики и таблицу контрольных точек с одной шкалой времени. При смене кадра
// обновляет также открытое окно прогрева клапана.

#pragma once
#include <limits>
#include "lockingvalve/solver.hpp"
#include "lockingvalve/control_points.hpp"
#include <QTableWidget>
#include <QHeaderView>
#include "metrics_panel.hpp"
#include <QFile>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QLabel>
#include <QComboBox>
#include <QPainter>
#include <QPainterPath>
#include <QSlider>
#include <QVBoxLayout>
#include <algorithm>

#include "valve_window.hpp"

class TemperatureCurves final : public QWidget {
public:
    struct Curve {
        QString name;
        std::vector<lockingvalve::PointSample> samples;
    };
    std::vector<Curve> curves;
    explicit TemperatureCurves(QWidget *parent = nullptr) : QWidget(parent) { setMinimumHeight(200); }
    void setCurves(std::vector<Curve> values) {
        curves = std::move(values);
        setMinimumHeight(220 + int((curves.size() + 3) / 4) * 22);
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        using namespace std;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), QColor("#f8fafc"));
        p.setPen(QColor("#657286"));
        p.drawText(12, 22, "T, °C");
        double lo = numeric_limits<double>::infinity(), hi = -lo, duration = 0;
        for (auto &curve : curves)
            for (auto &sample : curve.samples) {
                duration = max(duration, sample.time_s / 60);
                if (sample.temperature_c) {
                    lo = min(lo, *sample.temperature_c);
                    hi = max(hi, *sample.temperature_c);
                }
            }
        if (!isfinite(lo)) {
            p.drawText(rect(), Qt::AlignCenter,
                       curves.empty() ? "Контрольные точки не выбраны"
                                      : "Нет доступных значений в выбранных точках");
            return;
        }
        if (lo == hi) {
            lo -= 1;
            hi += 1;
        }
        if (duration <= 0)
            duration = 1;
        int legendRows = int((curves.size() + 3) / 4);
        QRectF plot(65, 38, max(30, width() - 105), max(40, height() - 90 - legendRows * 22));
        p.setPen(QColor("#dce3ed"));
        p.drawRect(plot);
        for (size_t k = 0; k < curves.size(); ++k) {
            auto color = QColor::fromHsv(int(k * 137 % 360), 175, 190);
            p.setPen(QPen(color, 2));
            QPainterPath path;
            bool connected = false;
            for (auto &sample : curves[k].samples) {
                if (!sample.temperature_c) {
                    connected = false;
                    continue;
                }
                QPointF mapped(plot.left() + sample.time_s / 60 / duration * plot.width(),
                               plot.bottom() - (*sample.temperature_c - lo) / (hi - lo) * plot.height());
                if (connected)
                    path.lineTo(mapped);
                else
                    path.moveTo(mapped);
                connected = true;
                p.drawEllipse(mapped, 2, 2);
            }
            p.drawPath(path);
            int col = int(k % 4), row = int(k / 4);
            QRect label(65 + col * (width() - 80) / 4, height() - legendRows * 22 + row * 22,
                        (width() - 80) / 4 - 8, 20);
            p.drawText(label, Qt::AlignLeft | Qt::AlignVCenter,
                       p.fontMetrics().elidedText(curves[k].name, Qt::ElideRight, label.width()));
        }
        p.setPen(QColor("#657286"));
        p.drawText(5, int(plot.top() + 7), QString::number(hi, 'f', 1));
        p.drawText(5, int(plot.bottom()), QString::number(lo, 'f', 1));
        p.drawText(int(plot.left()), int(plot.bottom() + 18), "0");
        p.drawText(int(plot.right() - 45), int(plot.bottom() + 18), QString::number(duration, 'g', 5));
        p.drawText(int(plot.center().x() - 25), int(plot.bottom() + 35), "t, мин");
    }
};
class ThermalResultView final : public QWidget {
    lockingvalve::Json result_;
    TemperatureCanvas *canvas_;
    ValveWindow *valve_;
    QPushButton *viewValve_;
    QString modeName_;
    bool previous_ = false;
    // Синхронизируем отдельное окно клапана с выбранным моментом на странице результатов.
    void syncValve() {
        if (!valve_->isVisible() || valve_->watching() || !hasResult() ||
            result_.at("model") != lockingvalve::fem_model)
            return;
        valve_->saved(modeName_, result_, time_->value(), previous_);
    }
    TemperatureCurves *curves_;
    QSlider *time_;
    QLabel *info_;
    MetricsPanel *metricPanel_;
    QLabel *pointStatus_;
    QTableWidget *pointValues_;
    QString description_;
    void savePoints(const QString &path, const std::vector<lockingvalve::ControlPoint> &points) {
        using namespace std;
        if (path.isEmpty())
            return;
        auto bytes = QByteArray::fromStdString(lockingvalve::encode_points(result_, points).dump(2));
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
            throw runtime_error("Не удалось сохранить контрольные точки");
    }
    // По каждой точке строим отдельную кривую на общей оси времени.
    void rebuildCurves(const std::vector<lockingvalve::ControlPoint> &points) {
        using namespace std;
        vector<TemperatureCurves::Curve> curves;
        const int rows = int(points.size());
        pointValues_->setRowCount(rows);
        pointValues_->setMaximumHeight(45 + min(6, rows) * 32);
        pointValues_->setMinimumHeight(45 + min(3, rows) * 32);
        auto mm = [](double meters) { return QString::number(meters * 1000, 'g', 8); };
        for (int row = 0; row < rows; ++row) {
            const auto &point = points[row];
            const auto cell = lockingvalve::locate_point(result_, point);
            const auto name = QString::fromStdString(point.name);
            curves.push_back({name, lockingvalve::point_series(result_, point)});
            QStringList fields{name, mm(point.r_m), mm(point.z_m), mm(cell.r_center_m), mm(cell.z_center_m),
                               {}};
            for (int col = 0; col < fields.size(); ++col) {
                auto item = new QTableWidgetItem(fields[col]);
                item->setToolTip(fields[col]);
                pointValues_->setItem(row, col, item);
            }
        }
        curves_->setCurves(std::move(curves));
        select(time_->value());
    }

    void select(int index) {
        if (result_.is_null())
            return;
        canvas_->setFrame(result_, size_t(index));
        metricPanel_->select(index);
        syncValve();
        for (int row = 0; row < pointValues_->rowCount(); ++row) {
            const auto value = curves_->curves.at(row).samples.at(index).temperature_c;
            auto item = pointValues_->item(row, 5);
            item->setText(value ? QString::number(*value, 'f', 3) : QString("–"));
            item->setToolTip(item->text());
        }
    }

public:
    bool hasResult() const { return !result_.is_null(); }
    ValveWindow *valve() const { return valve_; }
    void openValve() {
        valve_->show();
        valve_->raise();
        valve_->activateWindow();
        syncValve();
    }
    // Изменение проекта делает предыдущие результаты непригодными для нового выбора.
    void markPrevious() {
        previous_ = true;
        viewValve_->setText("Открыть прогрев · прежние данные");
        syncValve();
        if (hasResult())
            info_->setText(description_ +
                           "\nПоказан предыдущий результат. Для текущих входов нужен новый расчет.");
    }
    explicit ThermalResultView(QWidget *parent = nullptr) : QWidget(parent) {
        auto layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(14);
        info_ = new QLabel("Расчеты еще не выполнялись");
        info_->setObjectName("thermalIdentity");
        info_->setWordWrap(true);
        info_->setParent(this);
        info_->hide();
        valve_ = new ValveWindow(this);
        viewValve_ = new QPushButton("Открыть прогрев клапана");
        viewValve_->setObjectName("showValveResult");
        viewValve_->hide();
        layout->addWidget(viewValve_, 0, Qt::AlignLeft);
        connect(viewValve_, &QPushButton::clicked, this, [this] { openValve(); });
        canvas_ = new TemperatureCanvas;
        canvas_->setObjectName("temperatureField");
        layout->addWidget(canvas_);
        time_ = new QSlider(Qt::Horizontal);
        time_->setObjectName("resultTime");
        connect(valve_->slider(), &QSlider::valueChanged, this, [this](int i) {
            if (!valve_->watching())
                time_->setValue(i);
        });
        time_->setEnabled(false);
        layout->addWidget(time_);
        metricPanel_ = new MetricsPanel;
        layout->addWidget(metricPanel_);
        curves_ = new TemperatureCurves;
        curves_->setObjectName("temperatureCurves");
        layout->addWidget(curves_);
        pointStatus_ = new QLabel;
        pointStatus_->setObjectName("pointStatus");
        pointStatus_->setWordWrap(true);
        layout->addWidget(pointStatus_);
        pointValues_ = new QTableWidget(0, 6);
        pointValues_->setObjectName("pointValues");
        pointValues_->setHorizontalHeaderLabels(
            {"Имя", "r, мм", "z, мм", "r ячейки, мм", "z ячейки, мм", "T, °C"});
        pointValues_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        pointValues_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        layout->addWidget(pointValues_);
        connect(time_, &QSlider::valueChanged, this, [this](int i) { select(i); });
    }
    void setArchivedPoints(const lockingvalve::Json &points) {
        if (!points.is_null()) {
            rebuildCurves(lockingvalve::decode_points(result_, points));
        }
        pointStatus_->setText("Точки сохраненного снимка. Просмотр без изменения файла.");
    }
    void setResult(const lockingvalve::Json &result, const QString &name, bool stale,
                   const QString &pointsPath = {}, const lockingvalve::Project *inputs = nullptr,
                   const lockingvalve::SolverRequest *request = nullptr) {
        using namespace std;
        const bool fem = result.at("model") == lockingvalve::fem_model;
        auto &incomingMesh = result.at("mesh");
        size_t nr = incomingMesh.at("radial_cells"), nz = incomingMesh.at("axial_cells");
        if (!nr || !nz || nr > 1000000 / nz ||
            result.at("units") !=
                lockingvalve::Json({{"coordinate", "m"}, {"time", "s"}, {"temperature", "degC"}}) ||
            !result.at("frames").is_array() || result.at("frames").size() < 2)
            throw invalid_argument("Invalid field dimensions or units");
        double previous = -1;
        for (auto &frame : result.at("frames")) {
            double seconds = frame.at("time_s");
            if (!isfinite(seconds) || seconds < 0 || seconds <= previous)
                throw invalid_argument("Invalid field time axis");
            previous = seconds;
            auto &values = frame.at("temperature_c");
            if (!values.is_array() || values.size() != nr * nz)
                throw invalid_argument("Incomplete temperature field");
            for (size_t node = 0; node < values.size(); ++node) {
                const auto &value = values[node];
                if (fem && !incomingMesh.at("active")[node].get<bool>() && value.is_null())
                    continue;
                if (!value.is_number())
                    throw invalid_argument("Missing temperature is not zero");
                double t = value;
                if (!isfinite(t))
                    throw invalid_argument("Non-finite temperature");
            }
        }
        pointValues_->setHorizontalHeaderLabels(
            fem ? QStringList{"Имя", "r, мм", "z, мм", "r опорного узла, мм", "z опорного узла, мм", "T, °C"}
                : QStringList{"Имя", "r, мм", "z, мм", "r ячейки, мм", "z ячейки, мм", "T, °C"});
        auto defaults = lockingvalve::default_points(result);
        metricPanel_->setResult(result, inputs,
                                pointsPath.isEmpty() ? QString()
                                                     : QFileInfo(pointsPath).absolutePath() + "/metrics.json",
                                request);
        result_ = result;
        vector<lockingvalve::ControlPoint> points;
        pointStatus_->clear();
        try {
            if (!pointsPath.isEmpty() && QFile::exists(pointsPath)) {
                QFile file(pointsPath);
                if (!file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024)
                    throw runtime_error("Не удалось прочитать файл точек");
                points = lockingvalve::decode_points(result_,
                                                     lockingvalve::Json::parse(file.readAll().toStdString()));
            } else {
                points = std::move(defaults);
                savePoints(pointsPath, points);
            }
        } catch (const exception &e) {
            pointStatus_->setText("Ошибка точек: " + QString::fromUtf8(e.what()));
        }
        auto method =
            result_.at("format") == "lockingvalve-mpi-result"
                ? QString("MPI · процессов: %1").arg(result_.at("execution").at("processes").get<int>())
                : QString("последовательный расчет");
        if (!fem)
            description_ = name + " · кольцевая стенка · " + method +
                           "\nЗапуск: " + QString::fromStdString(result_.at("run_id")) +
                           QString(" · сетка %1×%2 · ").arg(nr).arg(nz) +
                           QString::fromStdString(result_.at("model")) + "\n" +
                           (result_.at("demonstration").get<bool>() ? "Учебные исходные данные. " : "") +
                           "Поле связано со снимком входов. Соответствие реальному клапану не подтверждено.";
        else {
            description_ =
                name + " · МКЭ P1 · " + method +
                QString(" · физических узлов: %1").arg(result.at("nir_summary").at("nodes").get<size_t>()) +
                "\nУчебная модель. Проверка не является разрешением на эксплуатацию оборудования.";
            info_->setToolTip("Запуск: " + QString::fromStdString(result.at("run_id")) +
                              "\nВерсия: " + QString::fromStdString(result.at("solver_version")));
        }
        modeName_ = name;
        previous_ = stale;
        viewValve_->setText(stale ? "Открыть прогрев · прежние данные" : "Открыть прогрев клапана");
        if (result.contains("heat_transfer"))
            description_ += QString("\nКоэффициент теплоотдачи · α = %1 Вт/(м²·К)")
                                .arg(result.at("heat_transfer").at("alpha_w_m2_k").get<double>());
        viewValve_->setVisible(fem);
        if (!valve_->watching()) {
            valve_->clear("Выберите расчет МКЭ.");
            if (!fem)
                valve_->hide();
            else
                valve_->configure(request, &result);
        }
        info_->setText(description_);
        if (stale)
            info_->setText(description_ +
                           "\nПоказан предыдущий результат. Для текущих входов нужен новый расчет.");
        {
            QSignalBlocker block(time_);
            time_->setEnabled(true);
            time_->setRange(0, int(result_.at("frames").size()) - 1);
            time_->setValue(time_->maximum());
        }
        rebuildCurves(points);
    }
};
