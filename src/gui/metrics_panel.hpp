// Показывает показатели прогрева для выбранного результата и обновляет их при перемещении по шкале
// времени.

#pragma once
#include "lockingvalve/metrics.hpp"
#include "constraint_panel.hpp"
#include <QPushButton>
#include <QComboBox>
#include <QFileInfo>
#include <QLabel>
#include <QSaveFile>
#include <QVBoxLayout>
#include <algorithm>

class MetricsPanel final:public QWidget {
    lockingvalve::MetricsAnalysis analysis_;
    QComboBox* region_;
    QLabel *values_,*target_,*status_,*method_;
    int frame_=0;
    ConstraintPanel* constraints_;
public:
    explicit MetricsPanel(QWidget* parent=nullptr):QWidget(parent){setObjectName("metricsPanel");auto layout=new QVBoxLayout(this);layout->setContentsMargins(0,0,0,0);auto toggle=new QPushButton("Показатели и проверка ограничений");
        toggle->setObjectName("toggleMetrics");toggle->setCheckable(true);
        layout->addWidget(toggle,0,Qt::AlignLeft);
        auto body=new QWidget;layout->addWidget(body);body->hide();
        connect(toggle,&QPushButton::toggled,body,&QWidget::setVisible);
        layout=new QVBoxLayout(body);layout->setContentsMargins(0,0,0,0);
        region_=new QComboBox;region_->setObjectName("metricRegion");region_->addItems({"Показатели: вся кольцевая стенка","Показатели: слой у внутренней стенки","Показатели: слой у наружной стенки","Показатели: слой у торца z = 0","Показатели: слой у торца z = L"});region_->setEnabled(false);layout->addWidget(region_);values_=new QLabel;values_->setObjectName("thermalMetrics");values_->setWordWrap(true);layout->addWidget(values_);auto method=new QLabel("T min, T max и ΔT относятся к центрам ячеек выбранной области. ΔT = T max − T min, это разность температур. max dT/dt – наибольшая знаковая скорость ячейки между соседними сохраненными моментами; при t = 0 не определена. Последний интервал учитывается по его фактической длине. Поле выше показывает всю модель.");method_=method;method->setWordWrap(true);layout->addWidget(method);target_=new QLabel;target_->setObjectName("targetMetrics");target_->setWordWrap(true);layout->addWidget(target_);status_=new QLabel;status_->setObjectName("metricsStatus");status_->setWordWrap(true);layout->addWidget(status_);constraints_=new ConstraintPanel;auto summary=constraints_->summary();
        connect(toggle,&QPushButton::toggled,summary,&QWidget::setVisible);
        static_cast<QVBoxLayout*>(this->layout())->addWidget(constraints_);connect(region_,&QComboBox::currentIndexChanged,this,[this]{select(frame_);});}
    // При перемещении ползунка показываем показатели выбранного временного слоя.
    void select(int index){if(analysis_.regions[0].frames.empty())return;frame_=index;auto& frame=analysis_.regions[size_t(region_->currentIndex())].frames.at(size_t(index));auto rate=frame.maximum_rate_c_min?QString::number(*frame.maximum_rate_c_min,'f',3):QString("–");values_->setText(region_->currentText()+QString("\nМомент: %1 мин (%2 с)     T max: %3 °C     T min: %4 °C     ΔT: %5 °C     max dT/dt: %6 °C/мин").arg(frame.time_s/60,0,'f',2).arg(frame.time_s,0,'g',10).arg(frame.maximum_c,0,'f',2).arg(frame.minimum_c,0,'f',2).arg(frame.difference_c,0,'f',2).arg(rate));}
    void setResult(const lockingvalve::Json& result,const lockingvalve::Project* inputs,const QString& reportPath,const lockingvalve::SolverRequest* request=nullptr){
        using namespace std;
        if(result.at("model")==lockingvalve::fem_model)method_->setText("T min, T max и пространственный ΔT вычисляются по физическим узлам выбранной области. Скорость: разность за 60 с по сохраненным полям с интерполяцией начала окна. Перепад по толщине и максимальная скорость контрольной точки из полной истории показаны отдельно ниже.");else method_->setText("Показатели по центрам ячеек, скорость по соседним сохраненным полям.");auto analysis=lockingvalve::analyze_metrics(result);lockingvalve::TargetDefinition definition;lockingvalve::PackageSettings settings;if(inputs){definition=inputs->evaluation.target;settings=inputs->settings;}auto goal=lockingvalve::evaluate_target(analysis,definition,settings);auto protocol=lockingvalve::encode_metrics(result,analysis,definition,settings);analysis_=std::move(analysis);frame_=0;region_->setEnabled(true);QString label;
        if(goal.state=="undefined")label="Время цели: не определено. "+QString::fromStdString(goal.reason)+". Заполните цель и ее область в разделе режимов, затем выполните новый расчет.";
        else if(result.at("model")!=lockingvalve::fem_model){auto& targetJson=protocol.at("target");auto regionIndex=find_if(analysis_.regions.begin(),analysis_.regions.end(),[&](auto& item){return item.region==definition.region;})-analysis_.regions.begin();label=QString("Цель: %1 ± %2 °C · %3 · %4\n").arg(*settings.target_c,0,'g',8).arg(*settings.tolerance_c,0,'g',8).arg(region_->itemText(int(regionIndex))).arg(definition.rule=="minimum_within_tolerance"?"минимальная температура":"средняя, с весами объема/площади");label+=goal.time_s?QString("Первый сохраненный момент цели: %1 с (%2 мин).").arg(*goal.time_s,0,'g',10).arg(*goal.time_s/60,0,'f',2):QString("Цель не обнаружена на сохраненных моментах до %1 с.").arg(goal.observed_until_s,0,'g',10);label+=QString(" Предельная длительность: %1 с. Без интерполяции и выдержки; между отсчетами цель могла быть пропущена. Источник: ").arg(targetJson.at("max_duration_s").get<double>(),0,'g',10)+QString::fromStdString(definition.source);}
        if(result.at("model")==lockingvalve::fem_model){const auto& summary=result.at("nir_summary");label=QString("Цель середины стенки: %1 °C. Время: %2\nВ контрольном сечении максимальный перепад по толщине %3 °C. Максимальная скорость внутренней поверхности в этом сечении за 60 с %4 °C/мин.").arg(summary.at("target_center_C").get<double>()).arg(goal.time_s ? QString::number(*goal.time_s,'f',2)+" с" :
            (goal.state=="undefined" ? QString::fromStdString(goal.reason) :
             QString("цель не достигнута за %1 с").arg(goal.observed_until_s))).arg(summary.at("peak_wall_delta_C").get<double>(),0,'f',3).arg(summary.at("max_inner_rate_C_min").is_null()?QString("не определена"):QString::number(summary.at("max_inner_rate_C_min").get<double>(),'f',3));}
        target_->setText(label);status_->clear();setProperty("metricsPath",QString());if(!reportPath.isEmpty()){auto bytes=QByteArray::fromStdString(protocol.dump(2));QSaveFile file(reportPath);if(file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size()&&file.commit()){status_->setText("Показатели сохранены для этого запуска.");setProperty("metricsPath",reportPath);}else status_->setText("Не удалось записать показатели. Значения показаны в текущем просмотре.");}constraints_->setResult(request,result,reportPath.isEmpty()?QString():QFileInfo(reportPath).absolutePath()+"/constraints.json");select(0);
    }
};
