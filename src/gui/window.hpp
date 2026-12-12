#pragma once
#include "lockingvalve/project.hpp"
#include "lockingvalve/fem.hpp"
#include "nir_geometry_view.hpp"
#include "geometry_view.hpp"
#include "boundary_editor.hpp"
#include "criteria_editor.hpp"
#include "run_controller.hpp"
#include "batch_controller.hpp"
#include "mpi_environment.hpp"
#include "thermal_result_view.hpp"
#include "comparison_panel.hpp"
#include "ranking_panel.hpp"
#include "archive_panel.hpp"
#include "csv_panel.hpp"
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QProgressBar>
#include <QUuid>
#include <QElapsedTimer>
#include <QPlainTextEdit>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QFile>
#include <QFileDialog>
#include <QFontDatabase>
#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMainWindow>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QSvgRenderer>
#include <QTableWidget>
#include <QHeaderView>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <map>
using namespace lockingvalve;

namespace ui {
inline QIcon icon(const QString& name,const QString& color="#657286") {
    QFile f(":/icons/"+name+".svg");if(!f.open(QIODevice::ReadOnly))return {};
    auto svg=f.readAll();svg.replace("currentColor",color.toUtf8());
    QSvgRenderer renderer(svg);QPixmap p(32,32);p.fill(Qt::transparent);QPainter painter(&p);renderer.render(&painter);
    return QIcon(p);
}
inline QLabel* label(const QString& text,const char* role="",bool wrap=false){
    auto l=new QLabel(text);l->setProperty("role",role);l->setWordWrap(wrap);return l;
}
inline QVBoxLayout* column(QWidget* w,int margin=24,int gap=16){auto l=new QVBoxLayout(w);l->setContentsMargins(margin,margin,margin,margin);l->setSpacing(gap);return l;}
inline QFrame* card(){auto w=new QFrame;w->setObjectName("card");return w;}
inline QPushButton* button(const QString& text,const QString& glyph={},bool primary=false){
    auto b=new QPushButton(text);b->setCursor(Qt::PointingHandCursor);b->setMinimumHeight(44);
    if(!glyph.isEmpty())b->setIcon(icon(glyph,primary?"#ffffff":"#657286"));
    b->setProperty("primary",primary);return b;
}
inline void fonts(){
    static bool ready=false;if(ready)return;ready=true;
    QFontDatabase::addApplicationFont(":/fonts/Manrope.ttf");
    QFontDatabase::addApplicationFont(":/fonts/IBMPlexMono-Regular.ttf");
}
inline QString style(){return R"(
QMainWindow, QWidget#workspace { background:#f5f7f9; }
QWidget {font-family:Manrope; font-size:15px; color:#263346;}
QLabel {background:transparent;border:0;}
QLabel[role="title"] {font-size:26px;font-weight:800;}
QLabel[role="section"] {font-size:19px;font-weight:700;}
QLabel[role="muted"] {color:#647184;font-size:14px;}
QLabel[role="badge"] {color:#4169df;background:#eff5ff;border:1px solid #e1eaff;border-radius:4px;padding:4px 8px;font-size:14px;}
QLabel[role="error"] {color:#c2413a;font-size:14px;}
QFrame#card, QFrame#comparisonPanel, QFrame#rankingPanel {background:white;border:1px solid #e3e7ed;border-radius:12px;}
QFrame#soft {background:#f8fafc;border:1px solid #e3e7ed;border-radius:7px;}
QFrame#field {background:white;border:1px solid #e3e7ed;border-radius:6px;}
QFrame#field:focus-within {border-color:#4169df;}
QLineEdit {background:white;border:1px solid #e3e7ed;border-radius:6px;padding:9px 12px;selection-background-color:#dce6ff;}
QFrame#field QLineEdit {border:0;background:transparent;padding:9px 12px;font-family:'IBM Plex Mono';font-size:15px;}
QFrame#field QLabel {background:#f8fafc;border-left:1px solid #e3e7ed;border-radius:0;color:#647184;font-size:14px;padding:0 14px;}
QLineEdit:focus {border-color:#4169df;}
QLineEdit:read-only {color:#647184;}
QPushButton {background:white;border:1px solid #e3e7ed;border-radius:6px;padding:8px 13px;font-weight:600;color:#526074;}
QPushButton:hover {background:#f8fafc;border-color:#c1cad9;}
QPushButton[primary="true"] {background:#4169df;color:white;border-color:#4169df;}
QPushButton[primary="true"]:hover {background:#3659c4;}
QPushButton:disabled {background:#f8fafc;color:#aab2bf;border-color:#edf0f4;}
QPushButton[primary="true"]:disabled {background:#a9b9ef;color:white;}
QWidget#sidebar {background:#202a39;}
QWidget#sidebar QLabel {color:#98a5b8;}
QWidget#sidebar QLabel[role="brand"] {color:white;font-size:18px;font-weight:800;}
QWidget#sidebar QPushButton {background:transparent;border:0;color:#98a5b8;text-align:left;padding:12px;border-radius:6px;}
QWidget#sidebar QPushButton:checked {background:#415cc4;color:white;}
QWidget#sidebar QPushButton:hover {background:#2c384b;color:white;}
QFrame#topbar {background:white;border:0;border-bottom:1px solid #e3e7ed;}
QScrollArea {border:0;background:transparent;}
QScrollBar:vertical {width:7px;background:transparent;margin:2px;}
QScrollBar::handle:vertical {background:#d1d8e2;border-radius:3px;min-height:30px;}
QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical {height:0;}
QSpinBox, QDoubleSpinBox {background:white;border:1px solid #e3e7ed;border-radius:6px;padding:8px;min-height:26px;}
QComboBox {background:white;border:1px solid #e3e7ed;border-radius:6px;padding:9px 12px;}
QListWidget {background:#fbfcfe;border:0;outline:0;}
QListWidget::item {padding:15px;border:1px solid #e3e7ed;border-radius:7px;margin:4px;color:#526074;}
QListWidget::item:selected {background:#eff5ff;border-color:#c8daf4;color:#263346;}
QTableWidget {border:0;background:white;gridline-color:#edf0f4;selection-background-color:#eff5ff;}
QHeaderView::section {background:#f8fafc;color:#647184;border:0;padding:12px;font-size:14px;}
QCheckBox {spacing:9px;}
)";}
}

class ProfileChart:public QWidget {
public:
    std::optional<double> start,end,seconds;
    bool nir=false;
    explicit ProfileChart(QWidget* parent=nullptr):QWidget(parent){setMinimumHeight(140);}
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.fillRect(rect(),QColor("#f8fafc"));
        p.setPen(QColor("#647184"));p.drawText(12,20,"Температура пара, °C");p.drawText(width()-60,20,"t, мин");
        QRectF area(28,40,width()-55,height()-65);p.setPen(QColor("#e3e7ed"));p.drawLine(area.bottomLeft(),area.bottomRight());p.drawLine(area.bottomLeft(),area.topLeft());
        if(nir){QPolygonF line;for(int t=0;t<=9000;t+=30)line<<QPointF(area.left()+t/9000.*area.width(),area.bottom()-(nir_steam_temperature(t)-90)/430*area.height());p.setPen(QPen(QColor("#4169df"),2));p.drawPolyline(line);p.drawText(30,height()-8,"0");p.drawText(width()-90,height()-8,"150 мин");return;}
        if(start&&end&&seconds&&*seconds>0&&std::isfinite(*start)&&std::isfinite(*end)){
            double scale=std::max({1.,std::abs(*start),std::abs(*end)}),low=std::min(*start/scale,*end/scale),high=std::max(*start/scale,*end/scale);
            auto y=[&](double t){return high==low?area.center().y():area.bottom()-8-(t/scale-low)/(high-low)*(area.height()-18);};
            p.setPen(QPen(QColor("#4169df"),2));p.drawLine(QPointF(area.left(),y(*start)),QPointF(area.right()-25,y(*end)));
            p.drawLine(QPointF(area.right()-25,y(*end)),QPointF(area.right(),y(*end)));
            p.setPen(QColor("#647184"));p.drawText(int(area.left()+4),int(y(*start)-4),QString::number(*start,'g',5));p.drawText(int(area.right()-58),int(y(*end)-4),QString::number(*end,'g',5));
            p.setPen(QColor("#647184"));p.drawText(30,height()-8,"0");p.drawText(width()-90,height()-8,QString::number(*seconds/60.,'g',5));
        }else{p.setPen(QColor("#647184"));p.drawText(area,Qt::AlignCenter,"Задайте профиль режима");}
    }
};

class Window final:public QMainWindow {
    // Tests may substitute the sequential process to exercise real error/cancel paths.
    std::optional<RunnerOptions> sequentialRunner_;
    Project project_=new_project("Новый проект");
    bool dirty_=false, filling_=false;
    int invalidPage_=0;
    QLineEdit *name_,*material_,*source_;
    QLabel *identity_,*status_,*heading_,*subtitle_,*crumb_,*sideProject_,*badge_,*saveInfo_,*modeCount_,*templateInfo_,*geometryInfo_;
    GeometryView* geometryView_;
    NirGeometryView* nirGeometry_;
    QComboBox* femProfile_;
    QDoubleSpinBox *femFlange_,*femAlphaInitial_;
    QLabel* criteriaStatus_;
    QStackedWidget* pages_;
    QListWidget* modes_;
    int activeMode_=-1;
    BatchController* batch_=nullptr;
    ComparisonPanel* comparison_=nullptr;
    RankingPanel* ranking_=nullptr;
    ArchivePanel* archive_=nullptr;
    CsvPanel* csv_=nullptr;
    Json runEnvironment_;
    ThermalResultView* resultView_=nullptr;
    QComboBox *runMode_,*resultRun_;
    QSpinBox *radialCells_,*axialCells_,*processCount_;
    QDoubleSpinBox *duration_,*step_,*outputInterval_;
    QPushButton *startRun_,*startBatch_,*cancelRun_,*mpiRun_,*automaticCompare_;
    QComboBox* batchMethod_;
    bool automaticPair_=false,secondComparisonRun_=false,closeAfterCancel_=false;
    int comparisonProcesses_=1;
    SolverRequest comparisonRequest_;
    QProgressBar* progress_;
    QLabel* runStatus_;
    QTableWidget* jobs_;
    QElapsedTimer runClock_;
    QCheckBox* included_;
    ProfileChart* chart_;
    std::map<std::string,QLineEdit*> fields_,modeFields_,packageFields_;
    std::map<std::string,QLabel*> errors_;
    std::vector<QPushButton*> nav_;
    std::filesystem::path path_;
    const QStringList titles_={"Модель клапана","Режимы прогрева","Расчёты","Результаты","Сохранение и экспорт"};
    const QStringList subtitles_={"Проект, геометрия и теплофизические свойства","Граничные условия, ограничения и расчётный пакет","Подготовка последовательного и MPI-расчётов","Температурное поле, контрольные точки и сравнение","Исходные данные, результаты и файлы проекта"};
    static std::filesystem::path path(const QString& p){
#ifdef _WIN32
        return std::filesystem::path(p.toStdWString());
#else
        return std::filesystem::path(p.toStdString());
#endif
    }
    void edited(){if(!filling_){dirty_=true;identity_->setText("Есть несохранённые изменения");if(resultView_)resultView_->markPrevious();if(ranking_)ranking_->markPrevious();}}
    QWidget* field(const char* key,const QString& title,const QString& unit,std::map<std::string,QLineEdit*>& map){
        auto box=new QWidget;auto l=ui::column(box,0,7);auto caption=ui::label(title);l->addWidget(caption);
        auto line=new QFrame;line->setObjectName("field");auto row=new QHBoxLayout(line);row->setContentsMargins(0,0,0,0);row->setSpacing(0);
        auto edit=new QLineEdit;edit->setObjectName(key);edit->setAccessibleName(title);edit->setMinimumWidth(45);map[key]=edit;
        row->addWidget(edit,1);row->addWidget(ui::label(unit));line->setMinimumHeight(44);l->addWidget(line);
        auto error=ui::label({},"error",true);error->hide();errors_[key]=error;l->addWidget(error);
        connect(edit,&QLineEdit::textChanged,this,[this]{edited();});return box;
    }
    QLineEdit* textField(QVBoxLayout* l,const char* key,const QString& title){
        l->addWidget(ui::label(title));auto e=new QLineEdit;e->setObjectName(key);e->setAccessibleName(title);l->addWidget(e);
        auto error=ui::label({},"error",true);error->hide();errors_[key]=error;l->addWidget(error);
        connect(e,&QLineEdit::textChanged,this,[this]{edited();});return e;
    }
    template<class F>QPushButton* action(QBoxLayout* layout,const QString& title,const QString& glyph,F callback,bool primary=false){
        auto b=ui::button(title,glyph,primary);layout->addWidget(b);connect(b,&QPushButton::clicked,this,callback);return b;
    }
    void showPage(int i){pages_->setCurrentIndex(i);heading_->setText(i==5?"3D-представление геометрии":titles_[i]);subtitle_->setText(i==5?"Геометрия клапана и параметры исходной модели":subtitles_[i]);crumb_->setText("Проект  /  "+heading_->text());
        if(i==2){if(!commitMode())return;refreshRunModes();}
        for(int k=0;k<pages_->count();++k)pages_->widget(k)->setSizePolicy(QSizePolicy::Preferred,k==i?QSizePolicy::Preferred:QSizePolicy::Ignored);
        pages_->updateGeometry();
        for(int j=0;j<5;++j){bool active=(i==5?3:i)==j;nav_[j]->setChecked(active);nav_[j]->setIcon(ui::icon(QStringList{"box","sliders-horizontal","flask-conical","activity","download"}[j],active?"#ffffff":"#8999af"));}}
    QWidget* page(){auto w=new QWidget;w->setObjectName("workspace");pages_->addWidget(w);return w;}
    void modelPage(){
        auto l=ui::column(page(),28,20);
        auto projectCard=ui::card();auto projectRow=new QHBoxLayout(projectCard);projectRow->setContentsMargins(22,18,22,18);projectRow->setSpacing(12);
        auto projectColumn=new QVBoxLayout;projectColumn->setSpacing(4);name_=new QLineEdit;name_->setObjectName("name");name_->setPlaceholderText("Название проекта");name_->setAccessibleName("Название проекта");
        projectColumn->addWidget(name_);templateInfo_=ui::label({},"muted",true);projectColumn->addWidget(templateInfo_);projectRow->addLayout(projectColumn,1);
        auto nameError=ui::label({},"error",true);nameError->hide();errors_["name"]=nameError;projectColumn->addWidget(nameError);
        connect(name_,&QLineEdit::textChanged,this,[this]{edited();});
        action(projectRow,"Архив FVM","box",[this]{if(leave()){project_=demo_project();path_.clear();fill();edited();}})->setAccessibleName("Демо DN180");
        action(projectRow,"Модель НИР","box",[this]{if(leave()){project_=nir_project();path_.clear();fill();duration_->setValue(150);step_->setValue(10);radialCells_->setValue(16);axialCells_->setValue(24);edited();}},true)->setObjectName("nirTemplate");
        action(projectRow,"Создать проект","plus",[this]{if(leave()){project_=new_project("Новый проект");project_.fem=FemSettings{};path_.clear();fill();dirty_=true;}})->setAccessibleName("Новый");
        action(projectRow,"Открыть проект","folder-open",[this]{open();})->setAccessibleName("Открыть");l->addWidget(projectCard);
        auto columns=new QHBoxLayout;columns->setSpacing(20);l->addLayout(columns);
        auto geo=ui::card();auto gl=ui::column(geo);gl->addWidget(ui::label("Геометрия","section"));
        gl->addWidget(ui::label("Наружный радиус = внутренний радиус + толщина стенки","muted",true));
        auto grid=new QGridLayout;grid->setHorizontalSpacing(16);grid->setVerticalSpacing(22);gl->addLayout(grid);
        struct F{const char* key;const char* title;};
        const F geometry[]={{"inner_radius_mm","Внутренний радиус"},{"wall_mm","Толщина стенки"},{"outer_radius_mm","Наружный радиус"},{"length_mm","Длина корпуса"},{"inlet_mm","Диаметр входа"},{"outlet_mm","Диаметр выхода"},{"stem_mm","Диаметр штока"}};
        for(int i=0;i<7;++i)grid->addWidget(field(geometry[i].key,QString::fromUtf8(geometry[i].title),"мм",fields_),i/2,i%2);
        auto femForm=new QGridLayout;femProfile_=new QComboBox;femProfile_->setObjectName("femProfile");femProfile_->addItem("Кольцевая стенка","cylinder");femProfile_->addItem("С наружным выступом","flange");femForm->addWidget(ui::label("Расчётная геометрия"),0,0);femForm->addWidget(femProfile_,0,1);
        femFlange_=new QDoubleSpinBox;femFlange_->setObjectName("flangeSize");femFlange_->setDecimals(3);femFlange_->setRange(0,1000);femFlange_->setSuffix(" мм");femForm->addWidget(ui::label("Размер выступа"),1,0);femForm->addWidget(femFlange_,1,1);
        femAlphaInitial_=new QDoubleSpinBox;femAlphaInitial_->setObjectName("initialAlpha");femAlphaInitial_->setRange(0,100000);femAlphaInitial_->setDecimals(1);femForm->addWidget(ui::label("α до 1800 с, Вт/(м²·К)"),2,0);femForm->addWidget(femAlphaInitial_,2,1);gl->addLayout(femForm);
        connect(femProfile_,&QComboBox::currentIndexChanged,this,[this]{if(!filling_){edited();nirGeometry_->flange=femProfile_->currentData()=="flange";femFlange_->setEnabled(nirGeometry_->flange);nirGeometry_->update();}});
        for(auto spin:{femFlange_,femAlphaInitial_})connect(spin,&QDoubleSpinBox::valueChanged,this,[this]{if(!filling_){edited();nirGeometry_->update();}});
        gl->addStretch();geo->setMinimumHeight(520);columns->addWidget(geo,6);
        auto right=new QVBoxLayout;columns->addLayout(right,4);auto mat=ui::card();auto ml=ui::column(mat);ml->addWidget(ui::label("Материал и начальное состояние","section"));
        material_=textField(ml,"material.id","Материал");
        ml->addWidget(field("conductivity_w_m_k","Теплопроводность","Вт/(м·К)",fields_));
        ml->addWidget(field("heat_capacity_j_kg_k","Теплоёмкость","Дж/(кг·К)",fields_));
        ml->addWidget(field("density_kg_m3","Плотность","кг/м³",fields_));
        ml->addWidget(field("initial_temperature_c","Начальная температура металла","°C",fields_));
        source_=textField(ml,"material.source","Источник свойств");right->addWidget(mat);
        nirGeometry_=new NirGeometryView;nirGeometry_->setObjectName("nirGeometry");nirGeometry_->dimensions=[this]{auto value=[this](const char* key){auto text=fields_.at(key)->text();text.replace(',','.');return text.toDouble();};return std::array<double,5>{value("inner_radius_mm"),value("outer_radius_mm"),value("length_mm"),femFlange_->value(),0};};right->addWidget(nirGeometry_);for(auto key:{"inner_radius_mm","outer_radius_mm","length_mm"})connect(fields_.at(key),&QLineEdit::textChanged,nirGeometry_,[this]{nirGeometry_->update();});
        auto preview=ui::button("Просмотреть геометрию в 3D","box");preview->setObjectName("openGeometry");connect(preview,&QPushButton::clicked,this,[this]{openGeometry();});right->addWidget(preview);right->addStretch();
        connect(material_,&QLineEdit::textEdited,this,[this]{for(auto k:{"density_kg_m3","heat_capacity_j_kg_k","conductivity_w_m_k"})fields_.at(k)->clear();source_->clear();status_->setText("Материал изменён. Укажите его свойства и источник заново.");});
        auto check=ui::card();auto checkRow=new QHBoxLayout(check);checkRow->setContentsMargins(22,18,22,18);
        status_=ui::label("Заполните параметры модели и проверьте исходные данные.","muted",true);status_->setObjectName("validationStatus");checkRow->addWidget(status_,1);
        action(checkRow,"Проверить данные и продолжить","arrow-right",[this]{if(checkInputs())showPage(1);},true)->setAccessibleName("Проверить");l->addWidget(check);l->addStretch();
    }
    HeatingMode* selectedMode(){int i=activeMode_;return i>=0&&i<int(project_.modes.size())?&project_.modes[i]:nullptr;}
    void modesPage(){
        auto l=ui::column(page(),28,20);auto card=ui::card();auto row=new QHBoxLayout(card);row->setContentsMargins(0,0,0,0);row->setSpacing(0);
        auto listSide=new QWidget;listSide->setMinimumWidth(210);listSide->setMaximumWidth(300);auto left=ui::column(listSide,16,10);
        auto head=new QHBoxLayout;head->addWidget(ui::label("Варианты","section"));head->addStretch();action(head,"+","plus",[this]{if(!commitMode())return;project_.modes.push_back(new_mode("Новый режим"));if(project_.fem){auto& mode=project_.modes.back();mode.boundaries.clear();mode.start_c=nir_steam_temperature(0);mode.end_c=497;mode.ramp_s=9000;mode.transfer=300;}refreshModes(int(project_.modes.size())-1);edited();},true);left->addLayout(head);
        modeCount_=ui::label({},"muted");left->addWidget(modeCount_);modes_=new QListWidget;modes_->setObjectName("modesList");left->addWidget(modes_,1);row->addWidget(listSide);
        auto details=new QWidget;auto d=ui::column(details,24,18);auto modeActions=new QHBoxLayout;
        auto modeName=new QLineEdit;modeName->setObjectName("mode.name");modeFields_["mode.name"]=modeName;modeActions->addWidget(modeName,1);
        action(modeActions,"Дублировать","copy",[this]{if(!commitMode())return;if(auto m=selectedMode()){auto copy=*m;copy.id=new_mode("").id;copy.name+=" (копия)";project_.modes.push_back(copy);refreshModes(int(project_.modes.size())-1);edited();}});
        action(modeActions,"Удалить","trash-2",[this]{int i=modes_->currentRow();if(i>=0&&QMessageBox::question(this,"Удалить режим","Удалить выбранный режим?",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes){project_.modes.erase(project_.modes.begin()+i);refreshModes(0);edited();}});d->addLayout(modeActions);
        auto profile=new QHBoxLayout;auto pc=new QVBoxLayout;pc->addWidget(ui::label("Профиль температуры пара","section"));
        pc->addWidget(field("mode.start_c","Температура пара в начале режима","°C",modeFields_));pc->addWidget(field("mode.end_c","Температура пара после подъёма","°C",modeFields_));pc->addWidget(field("mode.ramp_min","Время линейного подъёма","мин",modeFields_));
        chart_=new ProfileChart;pc->addWidget(chart_);profile->addLayout(pc,1);auto transfer=new QVBoxLayout;transfer->addWidget(ui::label("Внутренний теплообмен","section"));transfer->addWidget(ui::label("Профиль относится к внутренней поверхности.","muted",true));transfer->addWidget(field("mode.transfer","α пара","Вт/(м²·К)",modeFields_));transfer->addWidget(ui::label("Режимы используют общую модель клапана. Для расчёта задайте граничные условия ниже.","muted",true));transfer->addStretch();profile->addLayout(transfer,1);d->addLayout(profile);
        included_=new QCheckBox("Включить в расчётный пакет");d->addWidget(included_);d->addWidget(ui::label("Статус до запуска: «Не рассчитан»","muted"));row->addWidget(details,1);l->addWidget(card);
        auto boundaryButton=ui::button("Границы и временные точки","sliders-horizontal");boundaryButton->setObjectName("editBoundaries");d->addWidget(boundaryButton);
        connect(boundaryButton,&QPushButton::clicked,this,[this]{if(!commitMode())return;if(auto mode=selectedMode()){BoundaryEditor editor(*mode,this);if(editor.exec()==QDialog::Accepted){mode->boundaries=editor.boundaries();edited();}}});
        d->addWidget(ui::label("Для НИР показан закон температуры пара IAPWS-IF97 и заданный поздний α после 1800 с. Наружные поверхности и торцы теплоизолированы. Произвольные границы доступны только для архивной FVM-модели.","muted",true));
        connect(modes_,&QListWidget::currentRowChanged,this,[this](int row){if(!commitMode()){QSignalBlocker block(modes_);modes_->setCurrentRow(activeMode_);return;}activeMode_=row;loadMode();});
        for(auto& [k,e]:modeFields_)connect(e,&QLineEdit::textEdited,this,[this]{commitMode();edited();});
        connect(included_,&QCheckBox::toggled,this,[this]{if(!filling_){commitMode();edited();}});
        auto common=ui::card();auto cl=ui::column(common);cl->addWidget(ui::label("Общие наружные условия пакета","section"));cl->addWidget(ui::label("Одинаковы для всех сравниваемых режимов","muted"));
        auto cr=new QHBoxLayout;cr->addWidget(field("environment_c","Температура окружающей среды","°C",packageFields_));cr->addWidget(field("outer_transfer","α наружный","Вт/(м²·К)",packageFields_));cl->addLayout(cr);l->addWidget(common);
        auto limits=ui::card();auto ll=ui::column(limits);ll->addWidget(ui::label("Общие параметры расчётного пакета","section"));
        auto grid=new QGridLayout;grid->setSpacing(18);
        const char* keys[]={"target_c","tolerance_c","max_duration_min","max_c","max_delta_c","max_rate_c_min"};
        const char* labels[]={"Целевая температура металла","Допуск достижения цели","Предельная длительность","Предельная температура","Максимальный перепад","Максимальная скорость нагрева"};
        const char* units[]={"°C","°C","мин","°C","°C","°C/мин"};
        for(int i=0;i<6;++i)grid->addWidget(field(keys[i],QString::fromUtf8(labels[i]),QString::fromUtf8(units[i]),packageFields_),i/2,i%2);ll->addLayout(grid);
        auto s=textField(ll,"limits.source","Общее примечание к ограничениям");packageFields_["limits.source"]=s;
        auto criteria=ui::button("Область и источники критериев","sliders-horizontal");criteria->setObjectName("editCriteria");ll->addWidget(criteria);criteriaStatus_=ui::label({},"muted",true);ll->addWidget(criteriaStatus_);
        connect(criteria,&QPushButton::clicked,this,[this]{if(!read())return;CriteriaEditor editor(project_.evaluation,project_.settings,this);if(editor.exec()==QDialog::Accepted){project_.evaluation=editor.rules();edited();updateCriteriaStatus();}});l->addWidget(limits);
        auto next=new QHBoxLayout;next->addStretch();action(next,"Перейти к расчётам","arrow-right",[this]{if(read()){commitMode();showPage(2);}},true);l->addLayout(next);l->addStretch();
    }
    void calculationsPage(){
        auto l=ui::column(page(),28,20);auto start=ui::card();auto sl=ui::column(start);sl->addWidget(ui::label("Запуск расчёта","section"));sl->addWidget(ui::label("Учебная осесимметричная модель. Расчётная геометрия и свойства задаются в разделе «Модель клапана».","muted",true));
        auto demo=ui::button("Условия учебного примера","flask-conical");demo->setObjectName("teachingConditions");sl->addWidget(demo,0,Qt::AlignLeft);
        sl->addWidget(ui::label("Кнопка заменяет условия всех режимов демопроекта: теплообмен внутри и снаружи, изолированные торцы. Для собственных данных задайте четыре границы в разделе режимов.","muted",true));
        connect(demo,&QPushButton::clicked,this,[this]{if(!read())return;try{apply_teaching_conditions(project_);refreshModes(activeMode_);edited();runStatus_->setText("Учебные условия заданы. Проверьте их перед запуском.");}catch(const std::exception& e){runStatus_->setText(QString::fromUtf8(e.what()));}});
        auto grid=new QGridLayout;runMode_=new QComboBox;runMode_->setObjectName("runMode");grid->addWidget(ui::label("Режим"),0,0);grid->addWidget(runMode_,0,1,1,3);
        radialCells_=new QSpinBox;radialCells_->setObjectName("radialCells");radialCells_->setRange(1,512);radialCells_->setValue(32);
        axialCells_=new QSpinBox;axialCells_->setObjectName("axialCells");axialCells_->setRange(1,512);axialCells_->setValue(48);
        grid->addWidget(ui::label("Разбиения по радиусу"),1,0);grid->addWidget(radialCells_,1,1);grid->addWidget(ui::label("Разбиения по длине"),1,2);grid->addWidget(axialCells_,1,3);
        auto number=[&](const char* id,double value,double max){auto spin=new QDoubleSpinBox;spin->setObjectName(id);spin->setDecimals(3);spin->setRange(.001,max);spin->setValue(value);return spin;};
        duration_=number("runDuration",90,1440);step_=number("maximumStep",1,3600);outputInterval_=number("outputInterval",60,86400);
        for(auto spin:{radialCells_,axialCells_})connect(spin,&QSpinBox::valueChanged,this,[this]{if(resultView_)resultView_->markPrevious();if(ranking_)ranking_->markPrevious();});
        for(auto spin:{duration_,step_,outputInterval_})connect(spin,&QDoubleSpinBox::valueChanged,this,[this]{if(resultView_)resultView_->markPrevious();if(ranking_)ranking_->markPrevious();});
        grid->addWidget(ui::label("Длительность, мин"),2,0);grid->addWidget(duration_,2,1);grid->addWidget(ui::label("Шаг не более, с"),2,2);grid->addWidget(step_,2,3);grid->addWidget(ui::label("Сохранять поле каждые, с"),3,0);grid->addWidget(outputInterval_,3,1);sl->addLayout(grid);
        processCount_=new QSpinBox;processCount_->setObjectName("processCount");processCount_->setRange(1,QThread::idealThreadCount()>=8?8:4);processCount_->setToolTip("Поддерживаются 1, 2, 4 и при наличии ресурсов 8 процессов");processCount_->setValue(4);grid->addWidget(ui::label("MPI-процессы"),3,2);grid->addWidget(processCount_,3,3);
        sl->addWidget(ui::label("В модели НИР используется неявный Эйлер; шаг делится в узлах графика и в моменты сохранения поля. Архивная FVM-реализация дополнительно ограничивает шаг по устойчивости.","muted",true));
        auto row=new QHBoxLayout;startRun_=action(row,"Последовательный расчёт","play",[this]{startSequential(false);},true);startBatch_=action(row,"Запустить пакет","layers",[this]{startSequential(true,batchMethod_->currentData()=="mpi");});cancelRun_=action(row,"Отменить расчёт","square",[this]{batch_->cancel();cancelRun_->setEnabled(false);runStatus_->setText("Ожидается подтверждение отмены пакета "+batch_->id());});cancelRun_->setEnabled(false);
        row->addStretch();sl->addLayout(row);auto mpiActions=new QHBoxLayout;mpiRun_=action(mpiActions,"MPI-расчёт","flask-conical",[this]{startSequential(false,true);});mpiActions->addStretch();sl->addLayout(mpiActions);l->addWidget(start);
        auto jobs=ui::card();auto jl=ui::column(jobs);auto jobHead=new QHBoxLayout;jobHead->addWidget(ui::label("Ход выполнения","section"));jobHead->addStretch();action(jobHead,"Журнал запуска","file-text",[this]{showRunJournal();});jl->addLayout(jobHead);runStatus_=ui::label("Запуски ещё не выполнялись","muted",true);runStatus_->setObjectName("runStatus");jl->addWidget(runStatus_);progress_=new QProgressBar;progress_->setRange(0,100);progress_->setValue(0);jl->addWidget(progress_);
        jobs_=new QTableWidget(0,6);jobs_->setObjectName("jobsTable");jobs_->setHorizontalHeaderLabels({"РЕЖИМ","СТАТУС","ПРОГРЕСС","ВРЕМЯ ЯДРА","ПРОГРЕВ","ЗАПУСК"});jobs_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);jobs_->horizontalHeader()->setMinimumSectionSize(120);jobs_->verticalHeader()->setDefaultSectionSize(40);jobs_->verticalHeader()->hide();jobs_->setEditTriggers(QAbstractItemView::NoEditTriggers);jobs_->setSelectionBehavior(QAbstractItemView::SelectRows);jobs_->setFixedHeight(170);jl->addWidget(jobs_);jl->addWidget(ui::label("В пакете выполняются все включённые режимы по очереди. После ошибки очередь продолжается; отмена останавливает весь пакет. Общая шкала показывает долю обработанных заданий.","muted",true));l->addWidget(jobs);
        auto pairActions=new QHBoxLayout;batchMethod_=new QComboBox;batchMethod_->setObjectName("batchImplementation");batchMethod_->addItem("Пакет: последовательно","sequential");batchMethod_->addItem("Пакет: MPI","mpi");pairActions->addWidget(batchMethod_);automaticCompare_=action(pairActions,"Рассчитать и сравнить обе версии","activity",[this]{startAutomaticComparison();});automaticCompare_->setObjectName("runComparison");l->addLayout(pairActions);
        comparison_=new ComparisonPanel;l->addWidget(comparison_);l->addStretch();
    }
    void resultsPage(){
        auto l=ui::column(page(),28,20);auto top=ui::card();auto tl=ui::column(top);tl->addWidget(ui::label("Температурное поле и контрольные точки","section"));resultRun_=new QComboBox;resultRun_->setObjectName("resultRun");resultRun_->setPlaceholderText("Нет завершённых расчётов");tl->addWidget(resultRun_);connect(resultRun_,&QComboBox::currentIndexChanged,this,[this](int i){if(i>=0)showBatchResult(size_t(resultRun_->itemData(i).toULongLong()));});resultView_=new ThermalResultView;tl->addWidget(resultView_);l->addWidget(top);
        ranking_=new RankingPanel;l->addWidget(ranking_);auto row=new QHBoxLayout;action(row,"Изменить режимы","sliders-horizontal",[this]{showPage(1);});l->addLayout(row);l->addStretch();
    }
    void exportPage(){
        auto l=ui::column(page(),28,20);auto info=ui::card();auto il=ui::column(info,20,7);saveInfo_=ui::label("Проект ещё не сохранён","section");il->addWidget(saveInfo_);il->addWidget(ui::label("Исходные данные и настройки проекта","muted"));l->addWidget(info);
        auto grid=new QGridLayout;grid->setSpacing(20);
        csv_=new CsvPanel;csv_->source=[this]{return csvSource();};
        const QStringList headings={"Сохранить проект","Скачать проект","Скачать сводку CSV","Скачать температурные ряды CSV"};
        const QStringList body={"Сохраняет модель, свойства и настройки режимов в выбранный файл.","JSON-копия содержит единицы, версию формата и признак демонстрационных данных.","Режимы, максимумы, пределы, запасы, статусы и источники критериев.","Все ячейки: время, координаты и температура. Контрольные точки выгружаются отдельно."};
        const QStringList icons={"save","download","file-spreadsheet","activity"};
        for(int i=0;i<4;++i){auto c=ui::card();auto cl=ui::column(c);auto glyph=new QLabel;glyph->setPixmap(ui::icon(icons[i],"#4169df").pixmap(28,28));cl->addWidget(glyph);cl->addWidget(ui::label(headings[i],"section"));cl->addWidget(ui::label(body[i],"muted",true));
            auto b=ui::button(i==1?"Скачать JSON":headings[i],icons[i],i==0);cl->addWidget(b,0,Qt::AlignLeft);
            if(i==0)b->setAccessibleName("Сохранить");
            if(i<2)connect(b,&QPushButton::clicked,this,[this]{save();});else{b->setObjectName(i==2?"exportSummaryCsv":"exportFieldCsv");csv_->attach(b,i==2?CsvKind::Summary:CsvKind::Field);if(i==3){auto points=ui::button("Скачать контрольные точки CSV","file-spreadsheet");points->setObjectName("exportPointsCsv");csv_->attach(points,CsvKind::ControlPoints);cl->addWidget(points,0,Qt::AlignLeft);}}grid->addWidget(c,i/2,i%2);}
        l->addLayout(grid);l->addWidget(csv_);archive_=new ArchivePanel;archive_->source=[this]{return archiveSource();};l->addWidget(archive_);l->addStretch();
    }
    void geometryPage(){
        auto l=ui::column(page(),28,16);auto tools=new QHBoxLayout;
        action(tools,"К модели","arrow-left",[this]{showPage(0);});tools->addStretch();
        auto section=action(tools,"Разрез","layers",[this](bool on){geometryView_->setSection(on);});section->setCheckable(true);section->setObjectName("geometrySection");
        auto edges=action(tools,"Рёбра","box",[this](bool on){geometryView_->setEdges(on);});edges->setCheckable(true);
        action(tools,"Сбросить вид","rotate-ccw",[this]{geometryView_->resetView();});l->addLayout(tools);
        auto row=new QHBoxLayout;row->setSpacing(16);auto modelData=ui::card();modelData->setMaximumWidth(230);auto dl=ui::column(modelData,18,18);dl->addWidget(ui::label("Исходная модель","section"));geometryInfo_=ui::label({},"",true);dl->addWidget(geometryInfo_);dl->addStretch();dl->addWidget(ui::label("Параметры редактируются в разделе «Модель клапана».","muted",true));row->addWidget(modelData);
        auto scene=ui::card();auto vl=ui::column(scene,0,10);geometryView_=new GeometryView;vl->addWidget(geometryView_,1);auto views=new QHBoxLayout;views->setContentsMargins(12,0,12,12);
        for(int i=0;i<3;++i)action(views,QStringList{"Спереди","Сбоку","Сверху"}[i],{},[this,i]{geometryView_->setView(i);});action(views,"Изометрия","box",[this]{geometryView_->resetView();});vl->addLayout(views);row->addWidget(scene,1);
        auto analysis=ui::card();analysis->setMaximumWidth(220);auto al=ui::column(analysis,18,18);al->addWidget(ui::label("Анализ","section"));al->addWidget(ui::label("Поле расчётной сетки доступно в разделе «Результаты»","muted",true));al->addWidget(ui::label("T max       – °C\n\nT min        – °C\n\nΔT            – °C\n\ndT/dt        – °C/мин"));al->addStretch();al->addWidget(ui::label("Схема показывает форму и пропорции. Конструктивные детали условны; это не CAD-модель.","muted",true));row->addWidget(analysis);l->addLayout(row);l->addStretch();
        l->addWidget(ui::label("Вращение и разрез изменяют только вид. Расчётная область остаётся двумерной осесимметричной.","muted",true));
    }
    void openGeometry(){
        bool valid=true;Geometry g{parse("inner_radius_mm",fields_,valid),parse("outer_radius_mm",fields_,valid),parse("length_mm",fields_,valid),parse("wall_mm",fields_,valid),parse("inlet_mm",fields_,valid),parse("outlet_mm",fields_,valid),parse("stem_mm",fields_,valid)};
        if(!valid||!g.inner_mm||!g.outer_mm||!g.length_mm||*g.inner_mm<=0||*g.outer_mm<=*g.inner_mm||*g.length_mm<=0||g.inlet_mm.value_or(1)<=0||g.outlet_mm.value_or(1)<=0||g.stem_mm.value_or(1)<=0){status_->setText("Для просмотра задайте положительные размеры и наружный радиус больше внутреннего.");return;}
        geometryView_->setGeometryData(g);QString details="ГЕОМЕТРИЯ\n\n";
        for(auto [title,value]:{std::pair{"Внутренний радиус",g.inner_mm},std::pair{"Наружный радиус",g.outer_mm},std::pair{"Длина корпуса",g.length_mm},std::pair{"Диаметр входа",g.inlet_mm},std::pair{"Диаметр выхода",g.outlet_mm},std::pair{"Диаметр штока",g.stem_mm}})details+=QString::fromUtf8(title)+"\n"+(value?QString::number(*value,'g',10)+" мм":"Не задано")+"\n\n";
        details+="МАТЕРИАЛ\n\n"+material_->text();geometryInfo_->setText(details);showPage(5);
    }
    void refreshRunModes(){auto id=runMode_->currentData();QSignalBlocker block(runMode_);runMode_->clear();for(auto& mode:project_.modes)runMode_->addItem(QString::fromStdString(mode.name)+(mode.included?"":" (исключён)"),QString::fromStdString(mode.id));int index=runMode_->findData(id);if(index>=0)runMode_->setCurrentIndex(index);}
    void startSequential(bool all,bool mpi=false){
        if(!read()){showPage(invalidPage_);return;}
        try{std::vector<SolverRequest> requests;auto revision=QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();for(auto& mode:project_.modes){if(all?!mode.included:mode.id!=runMode_->currentData().toString().toStdString())continue;SolverRequest q;q.project=project_;q.mode_id=mode.id;q.run_id=QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();q.input_revision=revision;q.nr=radialCells_->value();q.nz=axialCells_->value();q.duration_s=duration_->value()*60;q.max_step_s=step_->value();q.output_interval_s=outputInterval_->value();requests.push_back(std::move(q));}
            if(mpi&&processCount_->value()!=1&&processCount_->value()!=2&&processCount_->value()!=4&&processCount_->value()!=8)throw std::invalid_argument("Выберите 1, 2, 4 или 8 процессов MPI");
            auto options=mpi?mpi_options(processCount_->value()):sequentialRunner_.value_or(RunnerOptions{});batch_->configure(options);runEnvironment_=execution_environment(options);runClock_.start();batch_->start(requests);resultView_->markPrevious();{QSignalBlocker block(resultRun_);resultRun_->clear();}startRun_->setEnabled(false);startBatch_->setEnabled(false);mpiRun_->setEnabled(false);cancelRun_->setEnabled(true);runStatus_->setText(runMessage("Пакет подготовлен. Входы всех режимов сохранены."));
        }catch(const std::exception& e){runStatus_->setText("Расчёт не запущен: "+QString::fromUtf8(e.what()));}
    }
    QString runMessage(const QString& message)const{return message+"\nПакет: "+batch_->id()+"\nЖурнал: "+batch_->manifestPath();}
    void showRunJournal(){
        if(batch_->items().empty()){runStatus_->setText("Запуски ещё не выполнялись");return;}
        int index=jobs_->currentRow();if(index<0||size_t(index)>=batch_->items().size())index=batch_->currentIndex()<batch_->items().size()?int(batch_->currentIndex()):0;auto& item=batch_->items()[size_t(index)];
        QFile file(item.journalPath);if(!file.open(QIODevice::ReadOnly)){runStatus_->setText("Для выбранного режима журнал процесса ещё не создан. Запуск: "+QString::fromStdString(item.request.run_id));return;}
        QString details;try{auto log=Json::parse(file.readAll().toStdString());details="Запуск: "+QString::fromStdString(log.at("run_id"))+"\nТекущий статус: "+job_state_label(item.state)+"\n\n";
            for(auto& event:log.at("events")){QString label;auto kind=event.at("event").get<std::string>();if(kind=="state"){for(auto s:{JobState::Queued,JobState::Running,JobState::Cancelling,JobState::Completed,JobState::Failed,JobState::Cancelled})if(event.at("state")==job_state_name(s))label=job_state_label(s);}else if(kind=="forced_stop")label="Процесс остановлен принудительно";else if(kind!="solver_event")label=QString::fromStdString(event.at("message"));if(!label.isEmpty())details+=QString::number(event.at("elapsed_ms").get<double>()/1000.,'f',3)+" с  "+label+"\n";}
            if(log.at("error_code")!="")details+="\nКод ошибки: "+QString::fromStdString(log.at("error_code"))+"\n"+QString::fromStdString(log.at("diagnostic"));if(log.at("stderr")!="")details+="\nСообщения решателя:\n"+QString::fromStdString(log.at("stderr"));
        }catch(const std::exception&){details="Журнал повреждён или имеет неизвестный формат";}
        QDialog dialog(this);dialog.setWindowTitle("Журнал запуска");dialog.resize(720,480);auto layout=new QVBoxLayout(&dialog);auto text=new QPlainTextEdit;text->setReadOnly(true);text->setPlainText(details);layout->addWidget(text);auto close=ui::button("Закрыть");layout->addWidget(close);connect(close,&QPushButton::clicked,&dialog,&QDialog::accept);dialog.exec();
    }
    void showBatchResult(size_t index){try{auto& item=batch_->items().at(index);auto result=batch_->loadResult(index);auto& q=item.request;bool current=read()&&encode(project_)==encode(q.project)&&q.nr==size_t(radialCells_->value())&&q.nz==size_t(axialCells_->value())&&q.duration_s==duration_->value()*60&&q.max_step_s==step_->value()&&q.output_interval_s==outputInterval_->value();QString name;for(auto& mode:q.project.modes)if(mode.id==q.mode_id)name=QString::fromStdString(mode.name);resultView_->setResult(result,name,!current,QFileInfo(item.resultPath).absolutePath()+"/control-points.json",&q.project,&q);}catch(const std::exception& e){resultView_->markPrevious();runStatus_->setText("Результат недоступен: "+QString::fromUtf8(e.what()));}}
    void updateBatch(size_t changed){
        ranking_->setBatch(batch_->items(),batch_->running(),batch_->id());
        auto& items=batch_->items();jobs_->setRowCount(int(items.size()));double processed=0;
        for(size_t row=0;row<items.size();++row){auto& item=items[row];bool terminal=item.state==JobState::Completed||item.state==JobState::Failed||item.state==JobState::Cancelled;processed+=terminal?1:item.progress;QString name;for(auto& m:item.request.project.modes)if(m.id==item.request.mode_id)name=QString::fromStdString(m.name);QStringList cells={name,job_state_label(item.state),QString::number(int(item.progress*100))+" %",item.state==JobState::Completed?QString::number(item.compute_s,'f',3)+" с":"–",QString::number(item.request.duration_s/60,'g',6)+" мин",QString::fromStdString(item.request.run_id).left(8)};
            for(int col=0;col<cells.size();++col){auto cell=new QTableWidgetItem(cells[col]);cell->setToolTip(col==5?QString::fromStdString(item.request.run_id):item.message);jobs_->setItem(int(row),col,cell);}
            if(item.state==JobState::Completed&&resultRun_->findData(qulonglong(row))<0){QSignalBlocker block(resultRun_);resultRun_->addItem(name,qulonglong(row));}
        }
        progress_->setValue(items.empty()?0:int(processed/items.size()*100));if(changed<items.size()){auto& item=items[changed];runStatus_->setText(runMessage(job_state_label(item.state)+" · запуск "+QString::fromStdString(item.request.run_id)+(item.message.isEmpty()?QString():"\n"+item.message)));}
    }
    void startAutomaticComparison(){
        if(batch_->running())return;
        try{(void)mpi_options(processCount_->value());}catch(const std::exception& e){runStatus_->setText(QString::fromUtf8(e.what()));return;}
        comparisonProcesses_=processCount_->value();
        startSequential(false);
        if(batch_->running()){comparisonRequest_=batch_->items().front().request;automaticPair_=true;automaticCompare_->setEnabled(false);}
    }
    void finishBatch(){
        startRun_->setEnabled(true);startBatch_->setEnabled(true);mpiRun_->setEnabled(true);cancelRun_->setEnabled(false);automaticCompare_->setEnabled(true);
        for(const auto& item:batch_->items()){auto environment=runEnvironment_;environment["wall_s"]=item.wall_s;comparison_->addCompleted(item,environment);}
        ranking_->setBatch(batch_->items(),false,batch_->id());
        runStatus_->setText(runMessage(batch_state_label(batch_->state())+QString(" · весь пакет: %1 с").arg(runClock_.elapsed()/1000.,0,'f',3)));
        if(closeAfterCancel_){closeAfterCancel_=false;automaticPair_=secondComparisonRun_=false;QTimer::singleShot(0,this,[this]{close();});return;}
        if(automaticPair_){
            automaticPair_=false;
            if(batch_->state()==BatchState::Completed){
                automaticCompare_->setEnabled(false);
                QTimer::singleShot(0,this,[this]{try{
                    auto request=comparisonRequest_;request.run_id=QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
                    auto options=mpi_options(comparisonProcesses_);batch_->configure(options);runEnvironment_=execution_environment(options);runClock_.start();
                    {QSignalBlocker block(resultRun_);resultRun_->clear();}
                    secondComparisonRun_=true;batch_->start({request});startRun_->setEnabled(false);startBatch_->setEnabled(false);mpiRun_->setEnabled(false);cancelRun_->setEnabled(true);showPage(2);
                    runStatus_->setText("Сравнение: выполняется MPI по тому же снимку входов");
                }catch(const std::exception& e){secondComparisonRun_=false;automaticCompare_->setEnabled(true);runStatus_->setText(QString::fromUtf8(e.what()));}});
                return;
            }
        }
        if(resultRun_->count()){resultRun_->setCurrentIndex(0);showBatchResult(size_t(resultRun_->currentData().toULongLong()));showPage(3);}
        if(secondComparisonRun_){secondComparisonRun_=false;if(batch_->state()==BatchState::Completed){showPage(2);comparison_->findChild<QPushButton*>("compareImplementations")->click();}}
    }
    void connectRunner(){
        batch_=new BatchController(this);
        batch_->changed=[this](size_t i){updateBatch(i);};
        batch_->warning=[this](const QString& message){runStatus_->setText(runMessage(message));};
        batch_->finished=[this]{finishBatch();};
    }

    void refreshModes(int select){QSignalBlocker block(modes_);modes_->clear();for(auto& m:project_.modes)modes_->addItem(QString::fromStdString(m.name)+"\nНе рассчитан");activeMode_=project_.modes.empty()?-1:std::clamp(select,0,int(project_.modes.size())-1);modes_->setCurrentRow(activeMode_);modeCount_->setText(QString("%1 в проекте").arg(project_.modes.size()));loadMode();}
    void loadMode(){bool old=filling_;filling_=true;auto m=selectedMode();std::map<std::string,std::optional<double>> values;
        if(m)values={{"mode.start_c",m->start_c},{"mode.end_c",m->end_c},{"mode.ramp_min",m->ramp_s?std::optional<double>(*m->ramp_s/60):std::nullopt},{"mode.transfer",m->transfer}};
        for(auto& [k,e]:modeFields_){QSignalBlocker b(e);e->setEnabled(m!=nullptr);e->setText(k=="mode.name"?(m?QString::fromStdString(m->name):QString()):(values[k]?QString::number(*values[k],'g',15):QString()));}
        {QSignalBlocker b(included_);included_->setChecked(m&&m->included);included_->setEnabled(m!=nullptr);}chart_->nir=project_.fem.has_value();for(auto key:{"mode.start_c","mode.end_c","mode.ramp_min"}){modeFields_.at(key)->setReadOnly(chart_->nir);modeFields_.at(key)->parentWidget()->parentWidget()->setVisible(!chart_->nir);}findChild<QPushButton*>("editBoundaries")->setEnabled(m&&!chart_->nir);findChild<QPushButton*>("editBoundaries")->setToolTip(chart_->nir?"Модель НИР: заданный график IAPWS, теплоизолированные наружные поверхности и торцы":"Редактировать граничные условия");chart_->start=m?m->start_c:std::nullopt;chart_->end=m?m->end_c:std::nullopt;chart_->seconds=m?m->ramp_s:std::nullopt;chart_->update();filling_=old;
    }
    std::optional<double> parse(const std::string& key,const std::map<std::string,QLineEdit*>& map,bool& valid,double scale=1){
        auto text=map.at(key)->text().trimmed();if(text.isEmpty())return {};bool ok=false;auto n=QLocale::c().toDouble(text,&ok)*scale;
        if(!ok||!std::isfinite(n)){if(valid)invalidPage_=&map==&fields_?0:1;valid=false;auto e=errors_.at(key);e->setText("Введите конечное число с десятичной точкой");e->show();return {};}errors_.at(key)->hide();return n;
    }
    bool commitMode(){if(filling_)return true;bool valid=true;if(auto m=selectedMode()){auto candidate=*m;candidate.name=modeFields_.at("mode.name")->text().toStdString();candidate.start_c=parse("mode.start_c",modeFields_,valid);candidate.end_c=parse("mode.end_c",modeFields_,valid);candidate.ramp_s=parse("mode.ramp_min",modeFields_,valid,60);candidate.transfer=parse("mode.transfer",modeFields_,valid);candidate.included=included_->isChecked();if(!valid)return false;*m=std::move(candidate);if(auto item=modes_->item(activeMode_))item->setText(QString::fromStdString(m->name)+"\nНе рассчитан");chart_->start=m->start_c;chart_->end=m->end_c;chart_->seconds=m->ramp_s;chart_->update();}return valid;}
    void updateCriteriaStatus(){auto issues=validate_evaluation(project_.evaluation,project_.settings,true);criteriaStatus_->setText(issues.empty()?"Структура критериев и цели заполнена. Требуется инженерное согласование.":QString("Критерии или цель заполнены не полностью · замечаний: %1").arg(issues.size()));}
    void fill(){if(resultView_)resultView_->markPrevious();if(ranking_)ranking_->markPrevious();filling_=true;
        bool fem=project_.fem.has_value();femProfile_->setEnabled(fem);femFlange_->setEnabled(fem&&project_.fem->profile=="flange");femAlphaInitial_->setEnabled(fem);nirGeometry_->setVisible(fem);findChild<QPushButton*>("openGeometry")->setEnabled(!fem);findChild<QPushButton*>("openGeometry")->setVisible(!fem);
        if(fem){femProfile_->setCurrentIndex(femProfile_->findData(QString::fromStdString(project_.fem->profile)));femFlange_->setValue(project_.fem->flange_mm);femAlphaInitial_->setValue(project_.fem->alpha_initial);nirGeometry_->flange=project_.fem->profile=="flange";nirGeometry_->update();}
        for(auto key:{"inlet_mm","outlet_mm","stem_mm"})fields_.at(key)->parentWidget()->parentWidget()->setVisible(!fem);
        findChild<QPushButton*>("teachingConditions")->setEnabled(!fem);findChild<QPushButton*>("teachingConditions")->setVisible(!fem);
        for(auto key:{"environment_c","outer_transfer","tolerance_c"}){packageFields_.at(key)->setReadOnly(fem);packageFields_.at(key)->setToolTip(fem?"Наружная поверхность и торцы теплоизолированы в модели НИР":"");}
        name_->setText(QString::fromStdString(project_.name));material_->setText(QString::fromStdString(project_.material.id));source_->setText(QString::fromStdString(project_.material.source));
        std::map<std::string,std::optional<double>> v={{"inner_radius_mm",project_.geometry.inner_mm},{"outer_radius_mm",project_.geometry.outer_mm},{"wall_mm",project_.geometry.wall_mm},{"length_mm",project_.geometry.length_mm},{"inlet_mm",project_.geometry.inlet_mm},{"outlet_mm",project_.geometry.outlet_mm},{"stem_mm",project_.geometry.stem_mm},{"density_kg_m3",project_.material.density},{"heat_capacity_j_kg_k",project_.material.heat_capacity},{"conductivity_w_m_k",project_.material.conductivity},{"initial_temperature_c",project_.initial_c}};
        for(auto& [k,e]:fields_)e->setText(v[k]?QString::number(*v[k],'g',15):QString());
        auto& s=project_.settings;std::map<std::string,std::optional<double>> pv={{"environment_c",s.environment_c},{"outer_transfer",s.outer_transfer},{"target_c",s.target_c},{"tolerance_c",s.tolerance_c},{"max_duration_min",s.max_duration_s?std::optional<double>(*s.max_duration_s/60):std::nullopt},{"max_c",s.max_c},{"max_delta_c",s.max_delta_c},{"max_rate_c_min",s.max_rate_c_min}};
        for(auto& [k,e]:packageFields_)e->setText(k=="limits.source"?QString::fromStdString(s.source):(pv[k]?QString::number(*pv[k],'g',15):QString()));
        for(auto& [k,e]:errors_){e->clear();e->hide();}sideProject_->setText("●  "+QString::fromStdString(project_.name));badge_->setText(project_.demonstration?"Демо":"Черновик");templateInfo_->setText("Шаблон: "+QString::fromStdString(project_.template_id)+" · v"+QString::number(project_.template_version)+" · осесимметричная 2D-модель");saveInfo_->setText(path_.empty()?"Проект ещё не сохранён":"Входные данные загружены из файла");identity_->setText("2D · осесимметричная модель");refreshModes(0);updateCriteriaStatus();status_->setText("Проверьте параметры перед продолжением.");filling_=false;dirty_=false;
    }
    bool read(){bool valid=true;for(auto& [k,e]:errors_){e->clear();e->hide();}project_.name=name_->text().toStdString();project_.material.id=material_->text().toStdString();project_.material.source=source_->text().toStdString();
        if(project_.fem){project_.fem->profile=femProfile_->currentData().toString().toStdString();project_.fem->flange_mm=femFlange_->value();project_.fem->alpha_initial=femAlphaInitial_->value();}
        project_.geometry={parse("inner_radius_mm",fields_,valid),parse("outer_radius_mm",fields_,valid),parse("length_mm",fields_,valid),parse("wall_mm",fields_,valid),parse("inlet_mm",fields_,valid),parse("outlet_mm",fields_,valid),parse("stem_mm",fields_,valid)};
        project_.material.density=parse("density_kg_m3",fields_,valid);project_.material.heat_capacity=parse("heat_capacity_j_kg_k",fields_,valid);project_.material.conductivity=parse("conductivity_w_m_k",fields_,valid);project_.initial_c=parse("initial_temperature_c",fields_,valid);
        auto& s=project_.settings;s={parse("environment_c",packageFields_,valid),parse("outer_transfer",packageFields_,valid),parse("target_c",packageFields_,valid),parse("tolerance_c",packageFields_,valid),parse("max_duration_min",packageFields_,valid,60),parse("max_c",packageFields_,valid),parse("max_delta_c",packageFields_,valid),parse("max_rate_c_min",packageFields_,valid),packageFields_.at("limits.source")->text().toStdString()};updateCriteriaStatus();return commitMode()&&valid;
    }
    bool checkInputs(){if(!read()){showPage(invalidPage_);return false;}auto issues=validate(project_);QString message;
        for(auto& e:issues){QString text=QString::fromStdString(e.message);if(text=="Required value is missing")text="Обязательное поле не заполнено";if(text=="Value must be positive")text="Значение должно быть больше нуля";if(text=="Outer radius must exceed inner radius")text="Наружный радиус должен быть больше внутреннего";if(text=="Wall must equal outer radius minus inner radius")text="Толщина не совпадает с разностью радиусов";
            if(text=="Project name is required")text="Укажите название проекта";if(text=="Material identifier is required")text="Укажите материал";if(text=="Property source is required")text="Укажите источник свойств";
            if(errors_.find(e.field)!=errors_.end()){errors_.at(e.field)->setText(text);errors_.at(e.field)->show();}message+=text+"\n";}
        status_->setText(issues.empty()?(project_.fem?"Структура входов корректна. Используется постановка МКЭ из НИР.":"Структура входов корректна. Для расчёта заполните четыре границы режима."):message.trimmed());return issues.empty();
    }
    csv_export::Source csvSource(){
        if(batch_->running())throw std::runtime_error("Дождитесь завершения пакета перед выгрузкой CSV");
        if(batch_->items().empty()||batch_->items().front().request.project.id!=project_.id)throw std::runtime_error("У текущего проекта нет расчётов для выгрузки CSV");
        csv_export::Source source;source.items=batch_->items();source.context.batch_id=batch_->id().toStdString();source.context.batch_state=batch_state_name(batch_->state());source.context.batch_complete=batch_->state()==BatchState::Completed;
        if(resultRun_->currentIndex()>=0){size_t index=size_t(resultRun_->currentData().toULongLong());if(index<source.items.size())source.selected_run=source.items[index].request.run_id;}
        return source;
    }
    project_archive::Source archiveSource(){
        if(batch_->running()||comparison_->busy()||ranking_->busy())throw std::runtime_error("Дождитесь завершения расчёта или сравнения перед сохранением снимка");
        if(!read()){showPage(invalidPage_);throw std::runtime_error("Исправьте нечисловые значения. Ввод остаётся в форме");}
        project_archive::Source source;source.project=project_;source.numerical=project_archive::numerical(radialCells_->value(),axialCells_->value(),duration_->value()*60,step_->value(),outputInterval_->value(),processCount_->value());
        source.batch={{"batch_id",nullptr},{"state","idle"},{"run_ids",Json::array()}};
        source.items=comparison_->archiveRuns();source.environments=comparison_->archiveEnvironments();
        if(!batch_->items().empty()&&batch_->items().front().request.project.id==project_.id){source.batch["batch_id"]=batch_->id().toStdString();source.batch["state"]=batch_state_name(batch_->state());for(const auto& item:batch_->items()){source.batch["run_ids"].push_back(item.request.run_id);source.items.push_back(item);}source.ranking=ranking_->archiveRanking();}
        source.decisions=project_archive::journalForProject(ranking_->archiveDecisions(),project_.id);source.comparison=comparison_->archiveProtocol();
        if(!source.comparison.is_null()&&source.comparison.at("sequential").at("request").at("project").at("project_id")!=project_.id)source.comparison=nullptr;
        return source;
    }
    bool save(){if(!read()){showPage(invalidPage_);status_->setText("Исправьте нечисловые значения. Ввод сохранён в форме.");return false;}auto chosen=QFileDialog::getSaveFileName(this,"Сохранить проект",{},"LockingValve (*.json)");if(chosen.isEmpty())return false;
        try{save_project(project_,path(chosen));path_=path(chosen);dirty_=false;auto text="Сохранено "+QDateTime::currentDateTime().toString("dd.MM.yyyy HH:mm");identity_->setText(text);saveInfo_->setText(text);status_->setText("Исходные данные проекта сохранены.");return true;}catch(const std::exception& e){QMessageBox::critical(this,"Ошибка сохранения",QString::fromUtf8(e.what()));return false;}}
    bool leave(){if(!dirty_)return true;auto answer=QMessageBox::question(this,"Несохранённые изменения","Сохранить изменения перед продолжением?",QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,QMessageBox::Cancel);return answer==QMessageBox::Discard||(answer==QMessageBox::Save&&save());}
    void open(){if(!leave())return;auto chosen=QFileDialog::getOpenFileName(this,"Открыть проект",{},"LockingValve (*.json)");if(chosen.isEmpty())return;try{auto candidate=open_project(path(chosen));project_=std::move(candidate);path_=path(chosen);fill();showPage(0);}catch(const std::exception& e){QMessageBox::critical(this,"Ошибка открытия",QString::fromUtf8(e.what()));}}
    void closeEvent(QCloseEvent* e)override{if(batch_&&batch_->running()){closeAfterCancel_=true;batch_->cancel();e->ignore();return;}if((comparison_&&comparison_->busy())||(ranking_&&ranking_->busy())||(archive_&&archive_->busy())||(csv_&&csv_->busy())){QMessageBox::information(this,"Идёт операция","Дождитесь завершения расчёта, сравнения или сохранения. Расчёт можно отменить в разделе «Расчёты».");e->ignore();return;}if(leave())e->accept();else e->ignore();}
public:
    explicit Window(std::optional<RunnerOptions> sequentialRunner=std::nullopt):sequentialRunner_(std::move(sequentialRunner)){ui::fonts();setStyleSheet(ui::style());setWindowTitle("ТермоКлапан · LockingValve");resize(1280,800);setMinimumSize(820,480);project_.fem=FemSettings{};
        auto root=new QWidget;auto rootRow=new QHBoxLayout(root);rootRow->setContentsMargins(0,0,0,0);rootRow->setSpacing(0);setCentralWidget(root);
        auto side=new QWidget;side->setObjectName("sidebar");side->setFixedWidth(248);auto sl=ui::column(side,12,8);
        sl->addWidget(ui::label("ТермоКлапан.","brand"));sl->addSpacing(6);sideProject_=ui::label("● Новый проект");sideProject_->setWordWrap(true);sl->addWidget(sideProject_);sl->addSpacing(6);
        for(int i=0;i<5;++i){auto b=ui::button(titles_[i]);b->setCheckable(true);b->setMinimumHeight(42);nav_.push_back(b);sl->addWidget(b);connect(b,&QPushButton::clicked,this,[this,i]{showPage(i);});}sl->addStretch();
        identity_=ui::label("Локальная сессия","muted",true);
        auto help=ui::button("Справка и документация","circle-help");sl->addWidget(help);connect(help,&QPushButton::clicked,this,[this]{QMessageBox::information(this,"О приложении","Подготовьте геометрию, свойства с источником и режимы прогрева.\nДемошаблон служит для проверки интерфейса.\nПоследовательный решатель использует учебную кольцевую стенку. Приложение не управляет оборудованием.");});rootRow->addWidget(side);
        auto main=new QWidget;main->setObjectName("workspace");auto mainCol=ui::column(main,0,0);auto top=new QFrame;top->setObjectName("topbar");top->setFixedHeight(52);auto tr=new QHBoxLayout(top);tr->setContentsMargins(28,0,28,0);crumb_=ui::label({},"muted",true);tr->addWidget(crumb_,1);tr->addWidget(identity_);mainCol->addWidget(top);
        auto scroll=new QScrollArea;scroll->setObjectName("workspaceScroll");scroll->setWidgetResizable(true);auto content=new QWidget;content->setObjectName("workspace");auto contentCol=ui::column(content,0,0);
        auto title=new QWidget;auto titleCol=ui::column(title,28,6);titleCol->setContentsMargins(28,28,28,0);auto titleRow=new QHBoxLayout;heading_=ui::label({},"title");titleRow->addWidget(heading_);badge_=ui::label("Черновик","badge");titleRow->addWidget(badge_,0,Qt::AlignVCenter);titleRow->addStretch();titleCol->addLayout(titleRow);subtitle_=ui::label({},"muted",true);titleCol->addWidget(subtitle_);contentCol->addWidget(title);
        pages_=new QStackedWidget;pages_->setObjectName("pages");contentCol->addWidget(pages_);modelPage();modesPage();calculationsPage();resultsPage();exportPage();geometryPage();scroll->setWidget(content);mainCol->addWidget(scroll,1);
        rootRow->addWidget(main,1);connectRunner();fill();showPage(0);
        // Compatibility names retained for existing tests and assistive tools.
        nav_[0]->setObjectName("navModel");nav_[1]->setObjectName("navModes");
    }
};
