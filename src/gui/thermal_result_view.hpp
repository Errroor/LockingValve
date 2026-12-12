#pragma once
#include <limits>
#include "lockingvalve/solver.hpp"
#include "control_point_editor.hpp"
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

class TemperatureCanvas final:public QWidget {
    QImage image_;
    double inner_=0,outer_=1,length_=1,min_=0,max_=0;
public:
    explicit TemperatureCanvas(QWidget* parent=nullptr):QWidget(parent){setMinimumHeight(230);}
    void setFrame(const lockingvalve::Json& result,size_t frame,std::optional<std::pair<double,double>> range={}){
        if(result.at("model")==lockingvalve::fem_model){
            const auto& mesh=result.at("mesh");const auto& points=mesh.at("nodes_m");const auto& values=result.at("frames")[frame].at("temperature_c");
            min_=std::numeric_limits<double>::infinity();max_=-min_;for(const auto& v:values)if(v.is_number()){min_=std::min(min_,v.get<double>());max_=std::max(max_,v.get<double>());}
            if(range){min_=range->first;max_=range->second;}setProperty("scaleMinimum",min_);setProperty("scaleMaximum",max_);
            inner_=mesh.at("r_centers_m").front();outer_=mesh.at("r_centers_m").back();length_=mesh.at("z_centers_m").back();
            image_=QImage(1000,700,QImage::Format_RGB32);image_.fill(QColor("#f8fafc"));QPainter painter(&image_);painter.setPen(Qt::NoPen);
            for(const auto& triangle:mesh.at("triangles")){QPolygonF polygon;double temperature=0;for(size_t k=0;k<3;++k){size_t id=triangle[k];const auto& p=points[id];polygon<<QPointF(p[1].get<double>()/length_*image_.width(),(outer_-p[0].get<double>())/(outer_-inner_)*image_.height());temperature+=values[id].get<double>()/3;}
                double scale=max_==min_?.5:std::clamp((temperature-min_)/(max_-min_),0.,1.);painter.setBrush(QColor::fromHsvF(float((1-scale)*.66),.72f,.94f));painter.drawPolygon(polygon);
            }painter.end();update();return;
        }
        auto& mesh=result.at("mesh");size_t nr=mesh.at("radial_cells"),nz=mesh.at("axial_cells");auto temperatures=result.at("frames")[frame].at("temperature_c").get<std::vector<double>>();auto limits=std::minmax_element(temperatures.begin(),temperatures.end());min_=*limits.first;max_=*limits.second;
        if(range){min_=range->first;max_=range->second;}setProperty("scaleMinimum",min_);setProperty("scaleMaximum",max_);
        inner_=mesh.at("r_faces_m").front();outer_=mesh.at("r_faces_m").back();length_=mesh.at("z_faces_m").back();image_=QImage(int(nz),int(nr),QImage::Format_RGB32);
        for(size_t i=0;i<nr;++i){auto row=reinterpret_cast<QRgb*>(image_.scanLine(int(nr-1-i)));for(size_t z=0;z<nz;++z){double scale=max_==min_?.5:std::clamp((temperatures[i*nz+z]-min_)/(max_-min_),0.,1.);row[z]=QColor::fromHsvF(float((1-scale)*.66),.72f,.94f).rgb();}}update();
    }
protected:
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.fillRect(rect(),QColor("#f8fafc"));if(image_.isNull()){p.setPen(QColor("#8993a3"));p.drawText(rect(),Qt::AlignCenter,"Температурное поле появится после расчёта");return;}
        QRectF box(65,30,width()-190,height()-85);double ratio=length_/(outer_-inner_);double w=std::min(box.width(),box.height()*ratio),h=w/ratio;QRectF field(box.center().x()-w/2,box.center().y()-h/2,w,h);p.drawImage(field,image_);p.setPen(QColor("#657286"));p.drawRect(field);
        p.setPen(QColor("#657286"));p.drawText(12,24,"r, мм");p.drawText(int(field.left()-55),int(field.top()+6),QString::number(outer_*1000,'g',5));p.drawText(int(field.left()-55),int(field.bottom()),QString::number(inner_*1000,'g',5));p.drawText(int(field.left()),int(field.bottom()+22),"0");p.drawText(int(field.right()-30),int(field.bottom()+22),QString::number(length_*1000,'g',5));p.drawText(int(field.center().x()),height()-10,"z, мм");
        int x=width()-80,y=38,barHeight=std::max(40,height()-95);for(int k=0;k<barHeight;++k){p.setPen(QColor::fromHsvF(min_==max_?.33f:float(double(k)/barHeight*.66),.72f,.94f));p.drawLine(x,y+k,x+14,y+k);}p.setPen(QColor("#657286"));p.drawText(x-10,22,"T, °C");p.drawText(x+22,y+8,QString::number(max_,'f',1));p.drawText(x+22,y+barHeight,QString::number(min_,'f',1));
    }
};
class TemperatureCurves final:public QWidget {
public:
    struct Curve {QString name;std::vector<lockingvalve::PointSample> samples;};
    std::vector<Curve> curves;
    explicit TemperatureCurves(QWidget* parent=nullptr):QWidget(parent){setMinimumHeight(200);}
    void setCurves(std::vector<Curve> values){curves=std::move(values);setMinimumHeight(220+int((curves.size()+3)/4)*22);update();}
protected:
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.fillRect(rect(),QColor("#f8fafc"));p.setPen(QColor("#657286"));p.drawText(12,22,"T, °C");double lo=std::numeric_limits<double>::infinity(),hi=-lo,duration=0;for(auto& curve:curves)for(auto& sample:curve.samples){duration=std::max(duration,sample.time_s/60);if(sample.temperature_c){lo=std::min(lo,*sample.temperature_c);hi=std::max(hi,*sample.temperature_c);}}if(!std::isfinite(lo)){p.drawText(rect(),Qt::AlignCenter,curves.empty()?"Контрольные точки не выбраны":"Нет доступных значений в выбранных точках");return;}if(lo==hi){lo-=1;hi+=1;}if(duration<=0)duration=1;int legendRows=int((curves.size()+3)/4);QRectF plot(65,38,std::max(30,width()-105),std::max(40,height()-90-legendRows*22));p.setPen(QColor("#dce3ed"));p.drawRect(plot);
        for(size_t k=0;k<curves.size();++k){auto color=QColor::fromHsv(int(k*137%360),175,190);p.setPen(QPen(color,2));QPainterPath path;bool connected=false;for(auto& sample:curves[k].samples){if(!sample.temperature_c){connected=false;continue;}QPointF mapped(plot.left()+sample.time_s/60/duration*plot.width(),plot.bottom()-(*sample.temperature_c-lo)/(hi-lo)*plot.height());if(connected)path.lineTo(mapped);else path.moveTo(mapped);connected=true;p.drawEllipse(mapped,2,2);}p.drawPath(path);int col=int(k%4),row=int(k/4);QRect label(65+col*(width()-80)/4,height()-legendRows*22+row*22,(width()-80)/4-8,20);p.drawText(label,Qt::AlignLeft|Qt::AlignVCenter,p.fontMetrics().elidedText(curves[k].name,Qt::ElideRight,label.width()));}
        p.setPen(QColor("#657286"));p.drawText(5,int(plot.top()+7),QString::number(hi,'f',1));p.drawText(5,int(plot.bottom()),QString::number(lo,'f',1));p.drawText(int(plot.left()),int(plot.bottom()+18),"0");p.drawText(int(plot.right()-45),int(plot.bottom()+18),QString::number(duration,'g',5));p.drawText(int(plot.center().x()-25),int(plot.bottom()+35),"t, мин");
    }
};
class ThermalResultView final:public QWidget {
    lockingvalve::Json result_;
    TemperatureCanvas* canvas_;
    TemperatureCurves* curves_;
    QSlider* time_;
    QComboBox* scale_;
    QLabel* range_;
    double globalMinimum_=0,globalMaximum_=0;
    QLabel *info_,*points_;
    MetricsPanel* metricPanel_;
    QLabel* pointStatus_;
    QTableWidget* pointValues_;
    QPushButton* editPoints_;
    std::vector<lockingvalve::ControlPoint> controlPoints_;
    QString pointsPath_;
    QString description_;
    void savePoints(const std::vector<lockingvalve::ControlPoint>& points){if(pointsPath_.isEmpty())return;auto bytes=QByteArray::fromStdString(lockingvalve::encode_points(result_,points).dump(2));QSaveFile file(pointsPath_);if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit())throw std::runtime_error("Не удалось сохранить контрольные точки");}
    void rebuildCurves(){std::vector<TemperatureCurves::Curve> curves;for(auto& point:controlPoints_)curves.push_back({QString::fromStdString(point.name),lockingvalve::point_series(result_,point)});curves_->setCurves(std::move(curves));pointValues_->setRowCount(int(controlPoints_.size()));pointValues_->setMaximumHeight(45+std::min(6,int(controlPoints_.size()))*32);pointValues_->setMinimumHeight(45+std::min(3,int(controlPoints_.size()))*32);select(time_->value());}
    void editPoints(){if(result_.is_null())return;ControlPointEditor editor(result_,controlPoints_,this);if(editor.exec()!=QDialog::Accepted)return;try{savePoints(editor.points());controlPoints_=editor.points();pointStatus_->setText(pointsPath_.isEmpty()?"Точки изменены в текущем просмотре.":"Точки сохранены для этого запуска.");rebuildCurves();}catch(const std::exception& e){pointStatus_->setText(QString::fromUtf8(e.what())+". Прежние точки сохранены.");}}
    void select(int index){if(result_.is_null())return;canvas_->setFrame(result_,size_t(index),scale_->currentIndex()==0?std::optional(std::pair{globalMinimum_,globalMaximum_}):std::nullopt);metricPanel_->select(index);
        range_->setText(scale_->currentIndex()==0?"Цветовой диапазон фиксирован для всего выбранного запуска. Диапазоны разных запусков могут отличаться.":"Цветовой диапазон пересчитывается для выбранного момента. Сверяйте численные значения легенды.");
        for(size_t row=0;row<controlPoints_.size();++row){auto& point=controlPoints_[row];auto cell=lockingvalve::locate_point(result_,point);auto value=lockingvalve::point_temperature(result_,size_t(index),point);QString entries[]={QString::fromStdString(point.name),QString::number(point.r_m*1000,'g',8),QString::number(point.z_m*1000,'g',8),QString::number(cell.r_center_m*1000,'g',8),QString::number(cell.z_center_m*1000,'g',8),value?QString::number(*value,'f',3):QString("–")};for(int col=0;col<6;++col){auto item=new QTableWidgetItem(entries[col]);item->setToolTip(entries[col]);pointValues_->setItem(int(row),col,item);}}
    }
public:
    bool hasResult()const{return !result_.is_null();}
    void markPrevious(){if(hasResult())info_->setText(description_+"\nПоказан предыдущий результат. Для текущих входов нужен новый расчёт.");}
    explicit ThermalResultView(QWidget* parent=nullptr):QWidget(parent){auto layout=new QVBoxLayout(this);layout->setContentsMargins(0,0,0,0);layout->setSpacing(14);info_=new QLabel("Расчёты ещё не выполнялись");info_->setObjectName("thermalIdentity");info_->setWordWrap(true);layout->addWidget(info_);scale_=new QComboBox;scale_->setObjectName("temperatureScale");scale_->addItems({"Цвета: диапазон всего запуска","Цвета: диапазон выбранного момента"});scale_->setEnabled(false);layout->addWidget(scale_);range_=new QLabel;range_->setWordWrap(true);layout->addWidget(range_);canvas_=new TemperatureCanvas;canvas_->setObjectName("temperatureField");layout->addWidget(canvas_);time_=new QSlider(Qt::Horizontal);time_->setObjectName("resultTime");time_->setEnabled(false);layout->addWidget(time_);metricPanel_=new MetricsPanel;layout->addWidget(metricPanel_);curves_=new TemperatureCurves;layout->addWidget(curves_);points_=new QLabel;points_->setWordWrap(true);layout->addWidget(points_);pointStatus_=new QLabel;pointStatus_->setObjectName("pointStatus");pointStatus_->setWordWrap(true);layout->addWidget(pointStatus_);editPoints_=new QPushButton("Изменить точки");editPoints_->setObjectName("editPoints");editPoints_->setEnabled(false);layout->addWidget(editPoints_);pointValues_=new QTableWidget(0,6);pointValues_->setObjectName("pointValues");pointValues_->setHorizontalHeaderLabels({"Имя","r, мм","z, мм","r ячейки, мм","z ячейки, мм","T, °C"});pointValues_->setEditTriggers(QAbstractItemView::NoEditTriggers);pointValues_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);layout->addWidget(pointValues_);connect(editPoints_,&QPushButton::clicked,this,[this]{editPoints();});connect(time_,&QSlider::valueChanged,this,[this](int i){select(i);});connect(scale_,&QComboBox::currentIndexChanged,this,[this]{select(time_->value());});}
    void setArchivedPoints(const lockingvalve::Json& points){if(!points.is_null()){controlPoints_=lockingvalve::decode_points(result_,points);rebuildCurves();select(time_->value());}editPoints_->setEnabled(false);pointStatus_->setText("Точки сохранённого снимка. Просмотр без изменения файла.");}
    void setResult(const lockingvalve::Json& result,const QString& name,bool stale,const QString& pointsPath={},const lockingvalve::Project* inputs=nullptr,const lockingvalve::SolverRequest* request=nullptr){
        auto& incomingMesh=result.at("mesh");size_t nr=incomingMesh.at("radial_cells"),nz=incomingMesh.at("axial_cells");if(!nr||!nz||nr>1000000/nz||result.at("units")!=lockingvalve::Json({{"coordinate","m"},{"time","s"},{"temperature","degC"}})||!result.at("frames").is_array()||result.at("frames").size()<2)throw std::invalid_argument("Invalid field dimensions or units");double minimum=std::numeric_limits<double>::infinity(),maximum=-minimum,previous=-1;for(auto& frame:result.at("frames")){double seconds=frame.at("time_s");if(!std::isfinite(seconds)||seconds<0||seconds<=previous)throw std::invalid_argument("Invalid field time axis");previous=seconds;auto& values=frame.at("temperature_c");if(!values.is_array()||values.size()!=nr*nz)throw std::invalid_argument("Incomplete temperature field");for(size_t node=0;node<values.size();++node){const auto& value=values[node];if(result.at("model")==lockingvalve::fem_model&&!incomingMesh.at("active")[node].get<bool>()&&value.is_null())continue;if(!value.is_number())throw std::invalid_argument("Missing temperature is not zero");double t=value;if(!std::isfinite(t))throw std::invalid_argument("Non-finite temperature");minimum=std::min(minimum,t);maximum=std::max(maximum,t);}}
        pointValues_->setHorizontalHeaderLabels(result.at("model")==lockingvalve::fem_model?QStringList{"Имя","r, мм","z, мм","r опорного узла, мм","z опорного узла, мм","T, °C"}:QStringList{"Имя","r, мм","z, мм","r ячейки, мм","z ячейки, мм","T, °C"});
        auto defaults=lockingvalve::default_points(result);metricPanel_->setResult(result,inputs,pointsPath.isEmpty()?QString():QFileInfo(pointsPath).absolutePath()+"/metrics.json",request);result_=result;globalMinimum_=minimum;globalMaximum_=maximum;scale_->setEnabled(true);pointsPath_=pointsPath;controlPoints_.clear();
        try{if(!pointsPath_.isEmpty()&&QFile::exists(pointsPath_)){QFile file(pointsPath_);if(!file.open(QIODevice::ReadOnly)||file.size()>1024*1024)throw std::runtime_error("Не удалось прочитать файл точек");controlPoints_=lockingvalve::decode_points(result_,lockingvalve::Json::parse(file.readAll().toStdString()));pointStatus_->setText("Загружены точки этого запуска.");}else{controlPoints_=std::move(defaults);savePoints(controlPoints_);pointStatus_->setText(result.at("model")==lockingvalve::fem_model?"Точки внутренней поверхности, середины толщины и наружной поверхности при z ≈ L/2.":"Начальные точки T1, T2, T3 выбраны в центрах ячеек при z ≈ L/2. Их можно изменить.");}}catch(const std::exception& e){pointStatus_->setText("Ошибка точек: "+QString::fromUtf8(e.what())+". Проверьте список через «Изменить точки».");}
        auto method=result_.at("format")=="lockingvalve-mpi-result"?QString("MPI · процессов: %1").arg(result_.at("execution").at("processes").get<int>()):QString("последовательный расчёт");
        description_=name+" · кольцевая стенка · "+method+"\nЗапуск: "+QString::fromStdString(result_.at("run_id"))+QString(" · сетка %1×%2 · ").arg(nr).arg(nz)+QString::fromStdString(result_.at("model"))+"\n"+(result_.at("demonstration").get<bool>()?"Учебные исходные данные. ":"")+"Поле связано со снимком входов. Соответствие реальному клапану не подтверждено.";
        if(result.at("model")==lockingvalve::fem_model){description_=name+" · МКЭ P1 · "+method+QString(" · физических узлов: %1").arg(result.at("nir_summary").at("nodes").get<size_t>())+"\nУчебная модель. Проверка не является разрешением на эксплуатацию оборудования.";info_->setToolTip("Запуск: "+QString::fromStdString(result.at("run_id"))+"\nВерсия: "+QString::fromStdString(result.at("solver_version")));}
        info_->setText(description_);if(stale)markPrevious();
        points_->setText(result.at("model")==lockingvalve::fem_model?"Метод: линейная P1-интерполяция внутри физического треугольника. Вырезы области не имеют температуры. Цвет каждого треугольника показывает среднюю узловую температуру. В таблице приведён опорный узел.":"Метод: температура ячейки, в которую попала точка, без интерполяции. На внутренней грани выбирается ячейка с большим r или z; на внешней границе – последняя. В таблице указаны заданные координаты и центр ячейки. Пропуски не соединяются линией. Скорость оценивается между сохранёнными моментами.");editPoints_->setEnabled(true);{QSignalBlocker block(time_);time_->setEnabled(true);time_->setRange(0,int(result_.at("frames").size())-1);time_->setValue(time_->maximum());}rebuildCurves();
    }
};
