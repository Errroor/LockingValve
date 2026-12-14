// Управляет отдельным окном прогрева клапана. Показывает поступающие во время расчёта кадры и
// позволяет воспроизводить сохранённые результаты.

#pragma once
#include "temperature_canvas.hpp"
#include "lockingvalve/fem.hpp"
#include <QComboBox>
#include <QFile>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QTimer>
#include <QScreen>
#include <QScrollArea>
#include <QVBoxLayout>

inline double wallLimit(double outer){return lockingvalve::wall_limit(outer);}
inline bool wallExceeded(double inner,double outer){
    return lockingvalve::WallSection{inner,outer}.exceeded();
}

class ValveWindow final:public QWidget {
    TemperatureCanvas* canvas_=new TemperatureCanvas;
    QSlider* timeline_=new QSlider(Qt::Horizontal);
    QPushButton* play_=new QPushButton("Воспроизвести");
    QLabel* status_=new QLabel;
    QLabel *probe_=new QLabel,*delta_=new QLabel,*history_=new QLabel;
    QLabel* reading_=new QLabel;
    QString law_;
    lockingvalve::PackageSettings limits_;
    bool controlled_=false,allowRate_=true;
    int peakIndex_=0;
    std::vector<double> exposure_;
    std::optional<lockingvalve::BoundaryCondition> steam_;
    bool knownSteam_=false;
    int earlyEnd_=0;
    QTimer playback_,poll_;
    QString directory_,mode_;
    std::string run_;
    lockingvalve::Json live_;
    double lastTime_=-1,duration_=0;
    bool waiting_=false;
    void pause(){playback_.stop();play_->setText("Воспроизвести");}
    double steamTemperature(double t)const{
        return steam_?lockingvalve::profile_temperature(*steam_,t):lockingvalve::nir_steam_temperature(t);
    }
    // При проверке перепада сравниваем поверхности на одной высоте клапана.
    void showSections(const lockingvalve::Json& result,size_t index){
        using namespace std;
        const auto r=lockingvalve::review_wall(result,index,limits_);
        const auto& z=result.at("mesh").at("z_centers_m");
        const auto& gap=r.gap;
        const bool alarm=any_of(r.red.begin(),r.red.end(),[](bool on){return on;});
        const bool fast=r.rate && (allowRate_?r.rate->margin()<0:r.rate->margin()<=0);
        if(alarm){
            delta_->setProperty("alarm",true);
            delta_->setStyleSheet("background:#bd1030;color:white;padding:7px;font-weight:700;");
            delta_->setText(QString("АВАРИЙНЫЙ ПЕРЕПАД   ΔT %1 °C   ·   Предел %2 °C   ·   z = %3 мм")
                .arg(gap.value,0,'f',2).arg(gap.limit,0,'f',2).arg(z[gap.index].get<double>()*1000,0,'f',1));
        }
        QString text=law_;
        reading_->setProperty("speedAlarm",fast);
        if(!r.inRange)text+="  ·  Предел ΔT вне диапазона";
        if(alarm)text+="  ·  Нарушение ΔT";
        if(r.rate){
            text+=QString("\nЗа минуту %1 / %2 °C при z = %3 мм")
                .arg(r.rate->value,0,'f',3).arg(r.rate->limit,0,'f',3).arg(z[r.rate->index].get<double>()*1000,0,'f',2);
            if(fast)text=QString("Нарушение скорости   %1 °C/мин   ·   Предел %2 °C/мин   ·   z = %3 мм")
                .arg(r.rate->value,0,'f',3).arg(r.rate->limit,0,'f',3).arg(z[r.rate->index].get<double>()*1000,0,'f',1)
                +(alarm?"   ·   Нарушение ΔT":"");
        }
        if(!exposure_.empty() && !history_->isHidden())
            text+=QString("\nВремя превышения ΔT к этому кадру ≈ %1 с").arg(exposure_.at(index));
        reading_->setText(text.trimmed());
        reading_->setStyleSheet(fast?"color:#804000;background:#fff0cd;font-weight:600;padding:7px;":alarm || !r.inRange ?
            "color:#a5162d;background:#fff0ef;padding:5px;" : "color:#203e6e;padding:5px;");
        reading_->show();
    }
    void showProbe(const lockingvalve::Json& mesh,const lockingvalve::Json& frame){
        using namespace std;
        const auto& values=frame.at("temperature_c");
        const size_t z=mesh.at("probe_axial_index"),nz=mesh.at("axial_cells");
        const auto [inner,outer]=lockingvalve::wall_section(values,nz,z);
        const double limit=wallLimit(outer);
        const bool alarm=wallExceeded(inner,outer);
        const auto steam=knownSteam_?QString::number(steamTemperature(frame.at("time_s")),'f',1)+" °C":QString("—");
        probe_->setText(QString(controlled_?"Среда  %1      Внутр. стенка  %2 °C      Наруж. стенка  %3 °C":"Пар  %1      Внутр. стенка  %2 °C      Наруж. стенка  %3 °C")
            .arg(steam).arg(inner,0,'f',1).arg(outer,0,'f',1));
        delta_->setText(QString("ΔT стенки  %1 °C     ").arg(abs(inner-outer),0,'f',2)
            +(limit<=0?QString("Предел вне диапазона"):
              QString("Предел при нагреве  %1 °C").arg(limit,0,'f',2)
              +(alarm?"     Превышение":inner<outer?"     Обратный перепад":"")));
        if(delta_->property("alarm").isNull() || delta_->property("alarm").toBool()!=alarm){
            delta_->setProperty("alarm",alarm);
            delta_->setStyleSheet(alarm?"background:#ffe5e9;color:#b2122f;padding:6px;font-weight:600;":
                "background:#eaf1fa;color:#234374;padding:6px;font-weight:600;");
        }
        probe_->show();delta_->show();
    }
    void startPlayback(){
        using namespace std;
        play_->setText("Пауза");
        const int slowMs=5400;
        playback_.start(timeline_->value()<earlyEnd_?clamp(slowMs/earlyEnd_,55,1200):55);
    }
    void unsubscribe(){
        poll_.stop();
        if(directory_.isEmpty())return;
        QFile::remove(directory_+"/watch.flag");
        QFile::remove(directory_+"/preview.json");
        directory_.clear();run_.clear();live_=nullptr;
    }
    // При работающем решателе считываем очередное доступное поле для предварительного просмотра.
    void readFrame(){
        using namespace std;
        QFile file(directory_+"/preview.json");
        if(!file.open(QIODevice::ReadOnly) || file.size()>48*1024*1024)return;
        auto raw=file.readAll();file.close();
        try{
            auto frame=lockingvalve::Json::parse(raw.toStdString());
            if(frame.at("run_id")!=run_)return;
            double t=frame.at("time_s");
            if(!isfinite(t)||t<=lastTime_)return;
            auto& values=frame.at("temperature_c");
            const auto& active=live_.at("mesh").at("active");
            if(!values.is_array()||values.size()!=active.size())return;
            for(size_t i=0;i<values.size();++i){
                if(!active[i].get<bool>())values[i]=nullptr;
                else if(!values[i].is_number()||!isfinite(values[i].get<double>()))return;
            }
            live_["frames"][0]=std::move(frame);
            canvas_->setFrame(live_,0);
            showProbe(live_.at("mesh"),live_.at("frames")[0]);
            showSections(live_,0);
            lastTime_=t;
            QSignalBlocker block(timeline_);
            timeline_->setRange(0,1000);
            timeline_->setValue(qRound(1000*t/duration_));
            status_->setText(mode_+QString("   ·   Идет расчет   ·   %1 из %2 с   ·   шкала кадра").arg(t).arg(duration_));
            canvas_->setProperty("liveTime",t);
        }catch(const exception&){ /* Пропускаем нечитаемый кадр предварительного просмотра. Он не должен попасть в результаты. */ }
    }
protected:
    void hideEvent(QHideEvent* e)override{pause();unsubscribe();QWidget::hideEvent(e);}
public:
    explicit ValveWindow(QWidget* owner):QWidget(owner,Qt::Window){
        setWindowTitle("Прогрев стопорного клапана");
        setStyleSheet("QWidget#valveWindow{background:white;}QSlider::groove:horizontal{height:6px;border-radius:3px;background:#dbe4f3;}"
                      "QSlider::sub-page:horizontal{background:#4169df;border-radius:3px;}QSlider::handle:horizontal{background:#4169df;width:16px;margin:-5px 0;border-radius:8px;}");
        setObjectName("valveWindow");setMinimumSize(520,410);
        resize(QSize(840,760).boundedTo(screen()->availableSize()-QSize(40,70)));
        auto outer=new QVBoxLayout(this);
        outer->setContentsMargins(0,0,0,0);
        auto scroll=new QScrollArea;
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        auto content=new QWidget;
        content->setObjectName("valveContent");
        content->setStyleSheet("QWidget#valveContent{background:white;}");
        auto layout=new QVBoxLayout(content);
        layout->setSpacing(7);layout->setContentsMargins(18,14,18,14);
        layout->setSizeConstraint(QLayout::SetMinimumSize);
        scroll->setWidget(content);
        outer->addWidget(scroll);
        auto head=new QHBoxLayout;auto title=new QLabel("Прогрев клапана");
        title->setStyleSheet("font-size:20px;font-weight:700;color:#202a39;");
        auto view=new QComboBox;view->setObjectName("valveView");
        view->addItems({"Клапан в разрезе","Поле в сечении r–z","3D-модель клапана"});
        head->addWidget(title);head->addStretch();head->addWidget(view);
        layout->addLayout(head);
        reading_->setObjectName("wallReading");reading_->setWordWrap(true);
        status_->setObjectName("valveStatus");status_->setWordWrap(true);layout->addWidget(status_);
        probe_->setObjectName("valveProbe");delta_->setObjectName("wallDelta");
        probe_->setStyleSheet("font-size:16px;font-weight:600;color:#1c375c;");
        delta_->setToolTip("При нагреве сравниваем Tвн − Tнар с минимумом из 110 − 0,2 × Tнар и ограничения 50 / 30 / 20 °C.");
        for(auto label:{probe_,delta_,history_}){label->setWordWrap(true);layout->addWidget(label);}
        history_->setObjectName("wallHistory");layout->addWidget(reading_);
        canvas_->setObjectName("valveCanvas");canvas_->setMinimumHeight(155);layout->addWidget(canvas_,1);
        auto scene=canvas_->addValveScene();
        auto tools=new QWidget;
        auto row=new QHBoxLayout(tools);
        row->setContentsMargins(0,0,0,0);
        auto cut=new QPushButton("Разрез");
        cut->setObjectName("valveCut");
        cut->setCheckable(true);
        cut->setStyleSheet("QPushButton:checked{background:#e5edff;color:#254bb5;border:1px solid #90abec;}");
        auto reset=new QPushButton("Сбросить вид");
        reset->setObjectName("valveReset");
        row->addWidget(cut);row->addWidget(reset);
        auto hint=new QLabel("Мышь — поворот, колесо — масштаб");
        hint->setWordWrap(true);hint->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        row->addWidget(hint,1);
        layout->addWidget(tools);
        connect(cut,&QPushButton::toggled,scene,&GeometryView::setSection);
        connect(reset,&QPushButton::clicked,scene,&GeometryView::resetView);
        connect(view,&QComboBox::currentIndexChanged,this,[this,tools](int i){
            canvas_->setView(i);
            tools->setVisible(i==2);
        });
        view->setCurrentIndex(2);
        cut->setChecked(true);
        auto control=new QHBoxLayout;play_->setObjectName("valvePlay");play_->setMinimumHeight(38);
        play_->setProperty("primary",true);control->addWidget(play_);
        timeline_->setObjectName("valveTime");control->addWidget(timeline_,1);layout->addLayout(control);
        connect(play_,&QPushButton::clicked,this,[this]{
            if(playback_.isActive()){pause();return;}
            if(timeline_->value()>=(timeline_->maximum()))timeline_->setValue(0);
            startPlayback();
        });
        connect(timeline_,&QSlider::sliderPressed,this,[this]{pause();});
        connect(&playback_,&QTimer::timeout,this,[this]{
            timeline_->setValue(timeline_->value()+1);
            if(timeline_->value()==earlyEnd_)playback_.setInterval(55);
            if(timeline_->value()>=(timeline_->maximum()))pause();
        });
        connect(&poll_,&QTimer::timeout,this,[this]{readFrame();});
        clear("Запустите расчет. Здесь появятся рассчитанные температурные поля.");
    }
    void preview(double inner,double base,double length,double lip){
        canvas_->preview(inner,base,length,lip);
    }
    bool watching()const{return waiting_ || !directory_.isEmpty();}
    void prepare(){
        clear("Ожидание запуска решателя…");
        waiting_=true;
    }
    void configure(const lockingvalve::SolverRequest* q,const lockingvalve::Json* result=nullptr){
        using namespace std;
        steam_.reset();knownSteam_=q!=nullptr;
        history_->hide();reading_->hide();
        limits_=q?q->project.settings:lockingvalve::PackageSettings{};law_.clear();controlled_=false;exposure_.clear();peakIndex_=0;allowRate_=true;
        if(q)for(const auto& rule:q->project.evaluation.criteria)
            if(rule.quantity=="heating_rate")allowRate_=rule.equality!="violation";
        if(q && lockingvalve::controlled(q->project)){
            controlled_=true;

            for(const auto& m:q->project.modes)if(m.id==q->mode_id)
                law_=QString("α режима = %1 Вт/(м²·К)").arg(*m.transfer);
        }
        if(q){
            for(const auto& mode:q->project.modes)if(mode.id==q->mode_id)
                for(const auto& b:mode.boundaries)if(b.region=="inner_wall")steam_=b;
        }
        if(!result)return;
        const auto& frames=result->at("frames");
        double least=0,exposure=0,previous=0;
        earlyEnd_=0;
        int first=-1;
        for(size_t i=0;i<frames.size();++i){
            const auto r=lockingvalve::review_wall(*result,i,limits_);
            const double t=frames[i].at("time_s");
            if(t<=180)earlyEnd_=int(i);
            if(any_of(r.red.begin(),r.red.end(),[](bool on){return on;})){
                if(first<0)first=int(i);
                exposure+=t-previous;
                if(r.gap.margin()<least){least=r.gap.margin();peakIndex_=int(i);}
            }
            exposure_.push_back(exposure);
            previous=t;
        }
        // Момент измерения в контрольной точке может находиться между двумя сохранёнными кадрами поля.
        double onset=first<0?-1.:frames[first].at("time_s").get<double>();
        if(result->contains("nir_history"))for(const auto& row:result->at("nir_history")){
            const double t=row.at("time_s");
            if(onset>=0 && t>=onset)break;
            if(wallExceeded(row.at("inner_c"),row.at("outer_c"))){onset=t;break;}
        }
        if(onset>=0){
            auto message=QString("За запуск превышен ΔT   ·   Впервые на %1 с").arg(onset);
            if(first>=0)message+=QString("   ·   Пик на %1 с").arg(frames[peakIndex_].at("time_s").get<double>());
            else message+="   ·   Между сохраненными кадрами";
            history_->setText(message);
            history_->setStyleSheet("color:#a5162d;background:#ffedef;padding:5px;font-weight:600;");
            history_->show();
        }
    }
    QSlider* slider()const{return timeline_;}
    void clear(const QString& message){
        waiting_=false;pause();unsubscribe();lastTime_=-1;canvas_->reset();canvas_->setProperty("liveTime",-1.);
        QSignalBlocker block(timeline_);timeline_->setValue(0);
        reading_->hide();exposure_.clear();
        probe_->hide();delta_->hide();history_->hide();
        play_->setEnabled(false);timeline_->setEnabled(false);status_->setText(message);
    }
    void watch(const lockingvalve::SolverRequest& q,const QString& dir){
        using namespace std;
        if(run_==q.run_id)return;
        clear("Ожидание первого поля МКЭ…");
        for(const auto& m:q.project.modes)if(m.id==q.mode_id)mode_=QString::fromStdString(m.name);
        status_->setText(mode_+"   ·   Ожидание поля МКЭ…");
        directory_=dir;run_=q.run_id;duration_=q.duration_s;
        try{
            configure(&q);
            live_["model"]=lockingvalve::fem_model;
            live_["mesh"]=lockingvalve::make_fem_mesh(q);
            const auto& g=q.project.geometry;
            const auto& fem=*q.project.fem;
            preview(*g.inner_mm,*g.outer_mm,*g.length_mm,fem.profile=="flange"?fem.flange_mm:0);
            QFile flag(dir+"/watch.flag");
            if(!flag.open(QIODevice::WriteOnly))throw runtime_error("Preview unavailable");
            flag.close();poll_.start(120);
        }catch(const exception&){status_->setText("Предпросмотр недоступен. Дождитесь окончания расчета.");}
    }
    // Для завершённого расчёта доступны сохранённые слои, поэтому можно перемещаться по времени.
    void saved(const QString& name,const lockingvalve::Json& result,int index,bool previous){
        const auto& frames=result.at("frames");
        const auto& frame=frames.at(index);
        QSignalBlocker block(timeline_);
        timeline_->setRange(0,int(frames.size())-1);timeline_->setValue(index);timeline_->setEnabled(true);play_->setEnabled(true);
        canvas_->setFrame(result,index);
        showProbe(result.at("mesh"),frame);
        showSections(result,size_t(index));
        status_->setText(name+QString("   ·   %1 с   ·   Кадр %2 из %3").arg(frame.at("time_s").get<double>()).arg(index+1).arg(frames.size())
            +"   ·   Шкала кадра"
            +(previous?"   ·   Входные данные изменены":""));
    }
};
