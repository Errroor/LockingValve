// Главное окно приложения. Связывает страницы модели, режимов, расчётов, результатов и сохранения.
// Читает параметры из формы, передаёт задания контроллерам и отмечает результаты как устаревшие
// при изменении входных данных.

#pragma once
#include <QMenu>
#include "lockingvalve/project.hpp"
#include "lockingvalve/heating_limits.hpp"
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
#include <QScrollBar>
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
QLabel[role="muted"] {color:#526074;font-size:14px;}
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
QTableWidget {border:0;background:white;gridline-color:#edf0f4;selection-background-color:#e4edff;selection-color:#182c54;}
QHeaderView::section {background:#f8fafc;color:#647184;border:0;padding:12px;font-size:14px;}
QCheckBox {spacing:9px;}
)";}
}

class ProfileChart:public QWidget {
public:
    std::optional<double> start,end,seconds;
    bool nir=false;
    explicit ProfileChart(QWidget* parent=nullptr):QWidget(parent){setMinimumHeight(195);}
    void paintEvent(QPaintEvent*)override{
        using namespace std;
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.fillRect(rect(),QColor("#f8fafc"));
        p.setPen(QColor("#647184"));p.drawText(12,20,"Температура пара, °C");p.drawText(width()-60,20,"t, мин");
        QRectF area(nir?42:28,40,width()-55,height()-65);p.setPen(QColor("#e3e7ed"));p.drawLine(area.bottomLeft(),area.bottomRight());p.drawLine(area.bottomLeft(),area.topLeft());
        if(nir){
            area.setRight(width()-25);
            for(int temp : {100,300,500}){
                const double y=area.bottom()-(temp-90)/430.*area.height();
                p.setPen(QColor("#cfd8e6"));p.drawLine(QPointF(area.left(),y),QPointF(area.right(),y));
                p.setPen(QColor("#526074"));p.drawText(6,int(y+4),QString::number(temp));
            }
            QPolygonF line;for(int t=0;t<=9000;t+=30)line<<QPointF(area.left()+t/9000.*area.width(),area.bottom()-(nir_steam_temperature(t)-90)/430*area.height());p.setPen(QPen(QColor("#4169df"),2));p.drawPolyline(line);
            for(int minute : {0,30,75,150})
                p.drawText(QRectF(area.left()+minute/150.*area.width()-18,height()-24,36,22),Qt::AlignCenter,QString::number(minute));
            return;}
        if(start&&end&&seconds&&*seconds>0&&isfinite(*start)&&isfinite(*end)){
            double scale=max({1.,abs(*start),abs(*end)}),low=min(*start/scale,*end/scale),high=max(*start/scale,*end/scale);
            auto y=[&](double t){return high==low?area.center().y():area.bottom()-8-(t/scale-low)/(high-low)*(area.height()-18);};
            p.setPen(QPen(QColor("#4169df"),2));p.drawLine(QPointF(area.left(),y(*start)),QPointF(area.right()-25,y(*end)));
            p.drawLine(QPointF(area.right()-25,y(*end)),QPointF(area.right(),y(*end)));
            p.setPen(QColor("#647184"));p.drawText(int(area.left()+4),int(y(*start)-4),QString::number(*start,'g',5));p.drawText(int(area.right()-58),int(y(*end)-4),QString::number(*end,'g',5));
            p.setPen(QColor("#647184"));p.drawText(30,height()-8,"0");p.drawText(width()-90,height()-8,QString::number(*seconds/60.,'g',5));
        }else{p.setPen(QColor("#647184"));p.drawText(area,Qt::AlignCenter,"Задайте профиль режима");}
    }
};

// Вертикальная компоновка исключает скрытые страницы из расчёта размера и зависимости высоты от ширины.
class WorkspacePages final : public QWidget {
    QVBoxLayout* column_=ui::column(this,0,0);
    int current_=-1;
public:
    void addWidget(QWidget* page){page->hide();column_->addWidget(page);}
    int count() const{return column_->count();}
    int currentIndex() const{return current_;}
    QWidget* widget(int i) const{return column_->itemAt(i)->widget();}
    QWidget* currentWidget() const{return current_<0?nullptr:widget(current_);}
    void setCurrentIndex(int i){
        if(i==current_)return;
        if(currentWidget())currentWidget()->hide();
        current_=i;
        currentWidget()->show();
        column_->activate();
    }
};
class Window final:public QMainWindow {
    // В тестах можно подменить последовательный процесс, чтобы проверить обработку ошибок и отмены задания.
    std::optional<RunnerOptions> sequentialRunner_;
    friend class GuiTests;
    static Project blankModel(){
        auto p=new_project("Новый проект");
        p.fem=FemSettings{};
        p.settings.target_c=450;
        p.settings.tolerance_c=0;
        p.settings.max_duration_s=9000;
        p.evaluation.target={"center_wall","first_crossing","Учебная модель НИР"};
        return p;
    }
    Project project_=blankModel();
    bool dirty_=false, filling_=false;
    int invalidPage_=0;
    QLineEdit *name_,*material_,*source_;
    QLabel *identity_,*status_,*heading_,*subtitle_,*crumb_,*badge_,*saveInfo_,*modeCount_,*templateInfo_,*geometryInfo_;
    GeometryView* geometryView_;
    NirGeometryView* nirGeometry_;
    QComboBox* femProfile_;
    QDoubleSpinBox *femFlange_,*femAlphaInitial_;
    WorkspacePages* pages_;
    QListWidget* modes_;
    int activeMode_=-1;
    BatchController *batch_=nullptr,*parallel_=nullptr;
    ComparisonPanel* comparison_=nullptr;
    RankingPanel* ranking_=nullptr;
    ArchivePanel* archive_=nullptr;
    CsvPanel* csv_=nullptr;
    Json runEnvironment_,mpiEnvironment_;
    ThermalResultView* resultView_=nullptr;
    QComboBox *runMode_,*resultRun_;
    QSpinBox *radialCells_,*axialCells_;
    QComboBox* processCount_;
    QDoubleSpinBox *duration_,*step_,*outputInterval_;
    QPushButton *startRun_,*startBatch_,*cancelRun_;
    bool closeAfterCancel_=false,paired_=false,inputsChanged_=false;
    void resetComparison(){
        inputsChanged_=true;
        if(comparison_)comparison_->clear();
    }

    QProgressBar* progress_;
    QLabel* runStatus_;
    QTableWidget* jobs_;
    QElapsedTimer runClock_;
    QCheckBox* included_;
    ProfileChart* chart_;
    BoundaryChart* customChart_;
    std::map<std::string,QLineEdit*> fields_,modeFields_,packageFields_;
    std::map<std::string,QLabel*> errors_;
    std::vector<QPushButton*> nav_;
    std::filesystem::path path_;
    const QStringList titles_={"Модель клапана","Режимы прогрева","Расчеты","Результаты","Сохранение и экспорт"};
    const QStringList subtitles_={"Проект, геометрия и теплофизические свойства","Граничные условия, ограничения и расчетный пакет","Подготовка последовательного и MPI-расчетов","Температурное поле, контрольные точки и сравнение","Исходные данные, результаты и файлы проекта"};
    static std::filesystem::path path(const QString& p){
        using namespace std;
#ifdef _WIN32
        return filesystem::path(p.toStdWString());
#else
        return filesystem::path(p.toStdString());
#endif
    }
    // После правки исходных данных прежние результаты нельзя использовать для подтверждения нового решения.
    void invalidateResults() {
        if (resultView_) resultView_->markPrevious();
        if (ranking_) ranking_->markPrevious();
        resetComparison();
    }

    void edited() {
        if (filling_) return;
        dirty_ = true;
        identity_->setText("Есть несохраненные изменения");
        invalidateResults();
    }

    void trackField(QVBoxLayout* layout, QLineEdit* edit) {
        auto error = ui::label({}, "error", true);
        error->hide();
        errors_[edit->objectName().toStdString()] = error;
        layout->addWidget(error);
        connect(edit, &QLineEdit::textChanged, this, &Window::edited);
    }

    QWidget* field(const char* key,const QString& title,const QString& unit,std::map<std::string,QLineEdit*>& map){
        auto box=new QWidget;auto l=ui::column(box,0,7);auto caption=ui::label(title);l->addWidget(caption);
        auto line=new QFrame;line->setObjectName("field");auto row=new QHBoxLayout(line);row->setContentsMargins(0,0,0,0);row->setSpacing(0);
        auto edit=new QLineEdit;edit->setObjectName(key);edit->setAccessibleName(title);edit->setMinimumWidth(45);map[key]=edit;
        row->addWidget(edit,1);row->addWidget(ui::label(unit));line->setMinimumHeight(44);l->addWidget(line);
        trackField(l, edit);
        return box;
    }
    QLineEdit* textField(QVBoxLayout* l,const char* key,const QString& title){
        l->addWidget(ui::label(title));auto e=new QLineEdit;e->setObjectName(key);e->setAccessibleName(title);l->addWidget(e);
        trackField(l, e);
        return e;
    }
    template<class F>QPushButton* action(QBoxLayout* layout,const QString& title,const QString& glyph,F callback,bool primary=false){
        auto b=ui::button(title,glyph,primary);layout->addWidget(b);connect(b,&QPushButton::clicked,this,callback);return b;
    }
    void showPage(int i){
        if(i==2){
            if(!commitMode()){nav_[2]->setChecked(pages_->currentIndex()==2);return;}
            refreshRunModes();
        }
        pages_->setCurrentIndex(i);heading_->setText(i==5?"3D-представление геометрии":titles_[i]);subtitle_->setText(i==5?"Геометрия клапана и параметры исходной модели":subtitles_[i]);crumb_->setText("Проект  /  "+heading_->text());
        pages_->updateGeometry();
        auto scroll=findChild<QScrollArea*>("workspaceScroll");
        scroll->verticalScrollBar()->setValue(0);
        scroll->horizontalScrollBar()->setValue(0);
        for(int j=0;j<5;++j){bool active=(i==5?0:i)==j;nav_[j]->setChecked(active);nav_[j]->setIcon(ui::icon(QStringList{"box","sliders-horizontal","flask-conical","activity","download"}[j],active?"#ffffff":"#8999af"));}}
    QWidget* page(){auto w=new QWidget;w->setObjectName("workspace");pages_->addWidget(w);return w;}
    void modelPage(){
        using namespace std;
        auto l=ui::column(page(),28,20);
        auto projectCard=ui::card();auto projectHeader=ui::column(projectCard,18,12);auto projectRow=new QHBoxLayout;projectRow->setSpacing(12);
        auto projectColumn=new QVBoxLayout;projectColumn->setSpacing(4);name_=new QLineEdit;name_->setObjectName("name");name_->setPlaceholderText("Название проекта");name_->setAccessibleName("Название проекта");
        projectColumn->addWidget(name_);templateInfo_=ui::label({},"muted",true);templateInfo_->setObjectName("templateInfo");projectColumn->addWidget(templateInfo_);projectHeader->addLayout(projectColumn);projectHeader->addLayout(projectRow);
        trackField(projectColumn, name_);
        auto create=ui::button("Создать проект","plus",true);
        create->setAccessibleName("Новый");
        connect(create,&QPushButton::clicked,this,[this]{
            if(leave()){project_=blankModel();path_.clear();fill();dirty_=true;}
        });
        auto openButton=ui::button("Открыть проект","folder-open");
        openButton->setObjectName("openProject");
        auto menu=new QMenu(openButton);
        auto addTemplate=[this,menu](QString title,QString id,Project (*factory)()){
            auto entry=menu->addAction(title);
            entry->setObjectName(id);
            connect(entry,&QAction::triggered,this,[this,factory]{
                if(!leave())return;
                project_=factory();path_.clear();fill();edited();
            });
        };
        addTemplate("Шаблон НИР","nirTemplate",nir_project);
        addTemplate("Контроль прогрева","controlledTemplate",controlled_project);
        menu->addSeparator();
        auto fromFile=menu->addAction("Загрузить с компьютера…");
        fromFile->setObjectName("openFromFile");
        connect(fromFile,&QAction::triggered,this,[this]{open();});
        openButton->setMenu(menu);
        projectRow->addWidget(openButton);
        projectRow->addWidget(create);

        l->addWidget(projectCard);
        auto columns=new QHBoxLayout;columns->setSpacing(20);l->addLayout(columns);
        auto geo=ui::card();auto gl=ui::column(geo);gl->addWidget(ui::label("Геометрия","section"));
        gl->addWidget(ui::label("Наружный радиус = внутренний радиус + толщина стенки","muted",true));
        auto grid=new QGridLayout;grid->setHorizontalSpacing(16);grid->setVerticalSpacing(22);gl->addLayout(grid);
        struct F{const char* key;const char* title;};
        const F geometry[]={{"inner_radius_mm","Внутренний радиус"},{"wall_mm","Толщина стенки"},{"outer_radius_mm","Наружный радиус"},{"length_mm","Длина корпуса"},{"inlet_mm","Диаметр входа"},{"outlet_mm","Диаметр выхода"},{"stem_mm","Диаметр штока"}};
        for(int i=0;i<7;++i)grid->addWidget(field(geometry[i].key,QString::fromUtf8(geometry[i].title),"мм",fields_),i/2,i%2);
        auto femForm=new QGridLayout;femProfile_=new QComboBox;femProfile_->setObjectName("femProfile");femProfile_->addItem("Кольцевая стенка","cylinder");femProfile_->addItem("С наружным выступом","flange");femForm->addWidget(ui::label("Расчетная геометрия"),0,0);femForm->addWidget(femProfile_,0,1);
        femFlange_=new QDoubleSpinBox;femFlange_->setObjectName("flangeSize");femFlange_->setDecimals(3);femFlange_->setRange(0,1000);femFlange_->setSuffix(" мм");femForm->addWidget(ui::label("Размер выступа"),1,0);femForm->addWidget(femFlange_,1,1);
        femAlphaInitial_=new QDoubleSpinBox;femAlphaInitial_->setObjectName("initialAlpha");femAlphaInitial_->setRange(0,100000);femAlphaInitial_->setDecimals(1);auto alphaLabel=ui::label("α до 1800 с, Вт/(м²·К)");
        alphaLabel->setObjectName("alphaLabel");femForm->addWidget(alphaLabel,2,0);femForm->addWidget(femAlphaInitial_,2,1);gl->addLayout(femForm);
        connect(femProfile_,&QComboBox::currentIndexChanged,this,[this]{if(!filling_){edited();nirGeometry_->flange=femProfile_->currentData()=="flange";femFlange_->setEnabled(nirGeometry_->flange);nirGeometry_->update();}});
        for(auto spin:{femFlange_,femAlphaInitial_})connect(spin,&QDoubleSpinBox::valueChanged,this,[this]{if(!filling_){edited();nirGeometry_->update();}});
        gl->addStretch();geo->setMinimumHeight(520);columns->addWidget(geo,6);
        auto right=new QVBoxLayout;columns->addLayout(right,4);auto mat=ui::card();auto ml=ui::column(mat);ml->addWidget(ui::label("Материал и начальное состояние","section"));
        material_=textField(ml,"material.id","Материал");
        ml->addWidget(field("conductivity_w_m_k","Теплопроводность","Вт/(м·К)",fields_));
        ml->addWidget(field("heat_capacity_j_kg_k","Теплоемкость","Дж/(кг·К)",fields_));
        ml->addWidget(field("density_kg_m3","Плотность","кг/м³",fields_));
        ml->addWidget(field("initial_temperature_c","Начальная температура металла","°C",fields_));
        source_=textField(ml,"material.source","Источник свойств");right->addWidget(mat);
        nirGeometry_=new NirGeometryView;nirGeometry_->setObjectName("nirGeometry");nirGeometry_->dimensions=[this]{auto value=[this](const char* key){auto text=fields_.at(key)->text();text.replace(',','.');return text.toDouble();};return array<double,5>{value("inner_radius_mm"),value("outer_radius_mm"),value("length_mm"),femFlange_->value(),0};};gl->insertWidget(2,nirGeometry_);for(auto key:{"inner_radius_mm","outer_radius_mm","length_mm"})connect(fields_.at(key),&QLineEdit::textChanged,nirGeometry_,[this]{nirGeometry_->update();});
        auto preview=ui::button("Просмотреть геометрию в 3D","box");preview->setObjectName("openGeometry");connect(preview,&QPushButton::clicked,this,[this]{openGeometry();});right->addWidget(preview);right->addStretch();
        connect(material_,&QLineEdit::textEdited,this,[this]{for(auto k:{"density_kg_m3","heat_capacity_j_kg_k","conductivity_w_m_k"})fields_.at(k)->clear();source_->clear();inputMessage("Материал изменен. Укажите его свойства и источник заново.");});
        auto check=ui::card();auto checkRow=new QHBoxLayout(check);checkRow->setContentsMargins(22,18,22,18);
        status_=ui::label({},"muted",true);status_->setStyleSheet("color:#b2122f;");status_->setObjectName("validationStatus");checkRow->addWidget(status_,1);
        action(checkRow,"Проверить данные и продолжить",{},[this]{if(checkInputs())showPage(1);},true)->setAccessibleName("Проверить");l->addWidget(check);l->addStretch(1);
    }
    HeatingMode* selectedMode(){int i=activeMode_;return i>=0&&i<int(project_.modes.size())?&project_.modes[i]:nullptr;}
    QString templateTitle() const {
        QString title;
        if (controlled(project_)) {
            title = "Контроль прогрева";
        } else if (project_.template_id == "nir-p1-fem-v2") {
            title = "Шаблон НИР";
        } else {
            return {};
        }
        return title + QString(" · версия %1").arg(project_.template_version);
    }

    template <class F>
    // Общая кнопка перехода сохраняет единое оформление на соседних страницах.
    void addNextButton(QVBoxLayout *page, const QString &title, const QString &id, F onClick) {
        auto row = new QHBoxLayout;
        row->addStretch();
        action(row, title, {}, onClick, true)->setObjectName(id);
        page->addLayout(row);
        page->addStretch(1);
    }

    void editCriteria() {
        if (!read()) {
            inputMessage("Исправьте ошибки ввода перед настройкой ограничений.");
            return;
        }
        auto &rules = project_.evaluation;
        CriteriaEditor editor(rules, project_.settings, this, controlled(project_));
        if (editor.exec() != QDialog::Accepted) {
            return;
        }
        if (lockingvalve::encode_evaluation(rules) == lockingvalve::encode_evaluation(editor.rules())) {
            return;
        }
        rules = editor.rules();
        edited();
    }

    void modesPage(){
        auto l=ui::column(page(),28,20);auto card=ui::card();auto row=new QHBoxLayout(card);row->setContentsMargins(0,0,0,0);row->setSpacing(0);
        auto listSide=new QWidget;listSide->setMinimumWidth(210);listSide->setMaximumWidth(300);auto left=ui::column(listSide,16,10);
        auto head=new QHBoxLayout;head->addWidget(ui::label("Варианты","section"));head->addStretch();action(head,"+","",[this]{if(!commitMode())return;project_.modes.push_back(new_mode("Новый режим"));if(project_.fem){auto& mode=project_.modes.back();if(controlled(project_)){mode.boundaries=controlled_project().modes[1].boundaries;mode.transfer=1560;}else{mode.boundaries.clear();mode.start_c=nir_steam_temperature(0);mode.end_c=497;mode.ramp_s=9000;mode.transfer=300;}}refreshModes(int(project_.modes.size())-1);edited();},true);left->addLayout(head);
        modeCount_=ui::label({},"muted");left->addWidget(modeCount_);modes_=new QListWidget;modes_->setObjectName("modesList");left->addWidget(modes_,1);row->addWidget(listSide);
        auto details=new QWidget;auto d=ui::column(details,24,18);auto modeActions=new QHBoxLayout;
        auto modeName=new QLineEdit;modeName->setObjectName("mode.name");modeFields_["mode.name"]=modeName;modeActions->addWidget(modeName,1);
        action(modeActions,"Дублировать","copy",[this]{if(!commitMode())return;if(auto m=selectedMode()){auto copy=*m;copy.id=new_mode("").id;copy.name+=" (копия)";project_.modes.push_back(copy);refreshModes(int(project_.modes.size())-1);edited();}});
        action(modeActions,"Удалить","trash-2",[this]{int i=modes_->currentRow();if(i>=0&&QMessageBox::question(this,"Удалить режим","Удалить выбранный режим?",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes){project_.modes.erase(project_.modes.begin()+i);refreshModes(0);edited();}});d->addLayout(modeActions);
        auto profile=new QHBoxLayout;profile->setObjectName("modeProfile");auto pc=new QVBoxLayout;pc->addWidget(ui::label("Профиль температуры пара","section"));
        pc->addWidget(field("mode.start_c","Температура пара в начале режима","°C",modeFields_));pc->addWidget(field("mode.end_c","Температура пара после подъема","°C",modeFields_));pc->addWidget(field("mode.ramp_min","Время линейного подъема","мин",modeFields_));
        chart_=new ProfileChart;pc->addWidget(chart_);
        customChart_=new BoundaryChart;
        customChart_->region="Пар";
        pc->addWidget(customChart_);
        pc->addStretch();
        profile->addLayout(pc,1);auto transfer=new QVBoxLayout;transfer->addWidget(ui::label("Внутренний теплообмен","section"));transfer->addWidget(ui::label("Профиль относится к внутренней поверхности.","muted",true));transfer->addWidget(field("mode.transfer","α пара","Вт/(м²·К)",modeFields_));transfer->addStretch();profile->addLayout(transfer,1);d->addLayout(profile);
        included_=new QCheckBox("Включить в расчетный пакет");d->addWidget(included_);row->addWidget(details,1);l->addWidget(card);
        auto boundaryButton=ui::button("Границы и временные точки","sliders-horizontal");boundaryButton->setObjectName("editBoundaries");d->addWidget(boundaryButton);
        connect(boundaryButton,&QPushButton::clicked,this,[this]{if(!commitMode())return;if(auto mode=selectedMode()){BoundaryEditor editor(*mode,this,project_.fem.has_value(),controlled(project_));
            if(editor.exec()==QDialog::Accepted){
                mode->boundaries=editor.boundaries();
                if(project_.fem){
                    if(mode->boundaries.empty()){mode->start_c=nir_steam_temperature(0);mode->end_c=497;mode->ramp_s=9000;}
                    else{mode->start_c.reset();mode->end_c.reset();mode->ramp_s.reset();}
                }
                loadMode();edited();
            }}});

        connect(modes_,&QListWidget::currentRowChanged,this,[this](int row){if(!commitMode()){QSignalBlocker block(modes_);modes_->setCurrentRow(activeMode_);return;}activeMode_=row;loadMode();});
        for(auto& [k,e]:modeFields_)connect(e,&QLineEdit::textEdited,this,[this]{commitMode();edited();});
        connect(included_,&QCheckBox::toggled,this,[this]{if(!filling_){commitMode();edited();}});
        auto common=ui::card();common->setObjectName("archiveOuter");auto cl=ui::column(common);cl->addWidget(ui::label("Общие наружные условия пакета","section"));cl->addWidget(ui::label("Одинаковы для всех сравниваемых режимов","muted"));
        auto cr=new QHBoxLayout;cr->addWidget(field("environment_c","Температура окружающей среды","°C",packageFields_));cr->addWidget(field("outer_transfer","α наружный","Вт/(м²·К)",packageFields_));cl->addLayout(cr);l->addWidget(common);
        auto limits=ui::card();auto ll=ui::column(limits);ll->addWidget(ui::label("Общие параметры расчетного пакета","section"));
        auto grid=new QGridLayout;grid->setSpacing(18);
        const char* keys[]={"target_c","tolerance_c","max_duration_min","max_c","max_delta_c","max_rate_c_min"};
        const char* labels[]={"Целевая температура металла","Допуск достижения цели","Предельная длительность","Предельная температура","Максимальный размах T по области","Максимальная скорость нагрева"};
        const char* units[]={"°C","°C","мин","°C","°C","°C/мин"};
        for(int i=0;i<6;++i)grid->addWidget(field(keys[i],QString::fromUtf8(labels[i]),QString::fromUtf8(units[i]),packageFields_),i/2,i%2);ll->addLayout(grid);
        auto s=textField(ll,"limits.source","Источник заданных пределов");packageFields_["limits.source"]=s;
        action(ll, "Дополнительные настройки ограничений", {}, [this]{ editCriteria(); })
            ->setObjectName("editCriteria");
        l->addWidget(limits);
        addNextButton(l, "Перейти к расчетам", "toCalculations", [this]{ if (read()) showPage(2); });
    }
    void calculationsPage(){
        using namespace std;
        auto l=ui::column(page(),28,20);auto start=ui::card();auto sl=ui::column(start);auto titleRow=new QHBoxLayout;
        titleRow->addWidget(ui::label("Запуск расчета","section"));titleRow->addStretch();
        auto watch=action(titleRow,"Прогрев клапана","activity",[this]{
            const auto dims=nirGeometry_->dimensions();
            resultView_->valve()->preview(dims[0],dims[1],dims[2],nirGeometry_->flange?dims[3]:0);
            watchCurrent();
            resultView_->openValve();
        });
        watch->setObjectName("showValveLive");sl->addLayout(titleRow);
        auto demo=ui::button("Условия учебного примера","flask-conical");demo->setObjectName("teachingConditions");sl->addWidget(demo,0,Qt::AlignLeft);
        auto demoHint=ui::label("Кнопка заменяет условия всех режимов демопроекта: теплообмен внутри и снаружи, изолированные торцы. Для собственных данных задайте четыре границы в разделе режимов.","muted",true);demoHint->setObjectName("demoHint");sl->addWidget(demoHint);
        connect(demo,&QPushButton::clicked,this,[this]{if(!read())return;try{apply_teaching_conditions(project_);refreshModes(activeMode_);edited();runStatus_->setText("Учебные условия заданы. Проверьте их перед запуском.");}catch(const exception& e){runStatus_->setText(QString::fromUtf8(e.what()));}});
        auto grid=new QGridLayout;runMode_=new QComboBox;runMode_->setObjectName("runMode");grid->addWidget(ui::label("Режим"),0,0);grid->addWidget(runMode_,0,1,1,3);
        connect(runMode_,&QComboBox::currentIndexChanged,modes_,qOverload<int>(&QListWidget::setCurrentRow));
        radialCells_=new QSpinBox;radialCells_->setObjectName("radialCells");radialCells_->setRange(1,512);radialCells_->setValue(32);
        axialCells_=new QSpinBox;axialCells_->setObjectName("axialCells");axialCells_->setRange(1,512);axialCells_->setValue(48);
        grid->addWidget(ui::label("Разбиения по радиусу"),1,0);grid->addWidget(radialCells_,1,1);grid->addWidget(ui::label("Разбиения по длине"),1,2);grid->addWidget(axialCells_,1,3);
        auto number=[&](const char* id,double value,double max){auto spin=new QDoubleSpinBox;spin->setObjectName(id);spin->setDecimals(3);spin->setRange(.001,max);spin->setValue(value);return spin;};
        duration_=number("runDuration",90,1440);step_=number("maximumStep",1,3600);outputInterval_=number("outputInterval",60,86400);
        for(auto spin:{radialCells_,axialCells_})connect(spin,&QSpinBox::valueChanged,this,&Window::invalidateResults);
        for(auto spin:{duration_,step_,outputInterval_})connect(spin,&QDoubleSpinBox::valueChanged,this,&Window::invalidateResults);
        grid->addWidget(ui::label("Длительность, мин"),2,0);grid->addWidget(duration_,2,1);grid->addWidget(ui::label("Шаг не более, с"),2,2);grid->addWidget(step_,2,3);grid->addWidget(ui::label("Сохранять поле каждые, с"),3,0);grid->addWidget(outputInterval_,3,1);sl->addLayout(grid);
        processCount_=new QComboBox;
        processCount_->setObjectName("processCount");
        for(int p:{1,2,4,8})if(p<=4||QThread::idealThreadCount()>=8)processCount_->addItem(QString::number(p),p);
        processCount_->setToolTip("Поддерживаются 1, 2, 4 и при наличии ресурсов 8 процессов");processCount_->setCurrentIndex(2);grid->addWidget(ui::label("MPI-процессы"),3,2);grid->addWidget(processCount_,3,3);
        auto row=new QHBoxLayout;
        row->setObjectName("pairActions");
        startRun_=action(row,"Запустить расчет","play",[this]{startPair(false);},true);
        startRun_->setObjectName("runComparison");
        startBatch_=action(row,"Запустить пакет","layers",[this]{startPair(true);});
        cancelRun_=action(row,"Отменить расчет","square",[this]{cancelPair();});
        cancelRun_->setEnabled(false);
        row->addStretch();sl->addLayout(row);l->addWidget(start);

        auto jobs=ui::card();auto jl=ui::column(jobs);auto jobHead=new QHBoxLayout;jobHead->addWidget(ui::label("Ход выполнения","section"));jobHead->addStretch();action(jobHead,"Журнал запуска","file-text",[this]{showRunJournal();});jl->addLayout(jobHead);runStatus_=ui::label("Запуски еще не выполнялись","muted",true);runStatus_->setObjectName("runStatus");jl->addWidget(runStatus_);progress_=new QProgressBar;progress_->setRange(0,100);progress_->setValue(0);jl->addWidget(progress_);
        jobs_=new QTableWidget(0,6);jobs_->setObjectName("jobsTable");jobs_->setHorizontalHeaderLabels({"РЕЖИМ","СТАТУС","ПРОГРЕСС","ПОСЛЕДОВАТЕЛЬНО","MPI","ЗАПУСК"});jobs_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);jobs_->horizontalHeader()->setMinimumSectionSize(120);jobs_->verticalHeader()->setDefaultSectionSize(40);jobs_->verticalHeader()->hide();jobs_->setEditTriggers(QAbstractItemView::NoEditTriggers);jobs_->setSelectionBehavior(QAbstractItemView::SelectRows);jobs_->setFixedHeight(190);jl->addWidget(jobs_);l->addWidget(jobs);
        connect(processCount_,&QComboBox::currentIndexChanged,this,[this]{resetComparison();});
        comparison_=new ComparisonPanel;l->addWidget(comparison_);
        connect(runMode_,&QComboBox::currentIndexChanged,this,[this]{
            comparison_->selectMode(runMode_->currentData().toString());
        });
        addNextButton(l, "Перейти к результатам", "toResults", [this]{ showPage(3); });
    }
    void resultsPage(){
        auto l=ui::column(page(),28,20);auto top=ui::card();auto tl=ui::column(top);tl->addWidget(ui::label("Температурное поле и контрольные точки","section"));resultRun_=new QComboBox;resultRun_->setObjectName("resultRun");resultRun_->setPlaceholderText("Нет завершенных расчетов");tl->addWidget(resultRun_);connect(resultRun_,&QComboBox::currentIndexChanged,this,[this](int i){if(i>=0)showBatchResult(size_t(resultRun_->itemData(i).toULongLong()));});resultView_=new ThermalResultView;tl->addWidget(resultView_);l->addWidget(top);
        ranking_=new RankingPanel;l->insertWidget(0,ranking_);
        ranking_->selectLeader=[this](size_t row){
            int index=resultRun_->findData(qulonglong(row));
            if(index>=0)resultRun_->setCurrentIndex(index);
        };
        addNextButton(l, "Сохранить результаты", "toExport", [this]{ showPage(4); });
    }
    void exportPage(){
        auto l=ui::column(page(),28,20);auto info=ui::card();auto il=ui::column(info,20,7);saveInfo_=ui::label("Проект еще не сохранен","section");il->addWidget(saveInfo_);il->addWidget(ui::label("Исходные данные и настройки проекта","muted"));l->addWidget(info);
        auto grid=new QGridLayout;grid->setSpacing(20);
        csv_=new CsvPanel;csv_->source=[this]{return csvSource();};
        auto inputs=ui::card();auto left=ui::column(inputs);
        left->addWidget(ui::label("Исходные данные","section"));
        left->addWidget(ui::label("Модель, свойства и условия прогрева в JSON.","muted",true));
        auto saveInputs=ui::button("Сохранить проект","save",true);
        saveInputs->setAccessibleName("Сохранить");
        connect(saveInputs,&QPushButton::clicked,this,[this]{save();});
        left->addWidget(saveInputs);left->addStretch();grid->addWidget(inputs,0,0);
        auto exportCard=ui::card();auto right=ui::column(exportCard);
        right->addWidget(ui::label("Выгрузка результатов","section"));
        archive_=new ArchivePanel;
        archive_->source=[this]{return archiveSource();};
        right->addWidget(archive_);
        auto addCsv=[&](const char* title,const char* id,CsvKind kind){
            auto button=ui::button(title,"file-spreadsheet");
            button->setObjectName(id);csv_->attach(button,kind);right->addWidget(button);
        };
        addCsv("Скачать сводку CSV","exportSummaryCsv",CsvKind::Summary);
        addCsv("Скачать температурные ряды CSV","exportFieldCsv",CsvKind::Field);
        addCsv("Скачать контрольные точки CSV","exportPointsCsv",CsvKind::ControlPoints);
        right->addStretch(1);grid->addWidget(exportCard,0,1);
        l->addLayout(grid);l->addWidget(csv_);l->addStretch(1);
    }
    void geometryPage(){
        auto l=ui::column(page(),28,16);auto tools=new QHBoxLayout;
        action(tools,"К модели",{},[this]{showPage(0);});tools->addStretch();
        auto section=action(tools,"Разрез","layers",[this](bool on){geometryView_->setSection(on);});section->setCheckable(true);section->setObjectName("geometrySection");
        action(tools,"Сбросить вид","rotate-ccw",[this]{geometryView_->resetView();});l->addLayout(tools);
        auto row=new QHBoxLayout;row->setSpacing(16);auto modelData=ui::card();modelData->setMaximumWidth(230);auto dl=ui::column(modelData,18,18);dl->addWidget(ui::label("Исходная модель","section"));geometryInfo_=ui::label({},"",true);dl->addWidget(geometryInfo_);dl->addStretch();row->addWidget(modelData);
        auto scene=ui::card();auto vl=ui::column(scene,0,10);geometryView_=new GeometryView;vl->addWidget(geometryView_,1);auto views=new QHBoxLayout;views->setContentsMargins(6,0,6,12);
        for(int i=0;i<3;++i)action(views,QStringList{"Спереди","Сбоку","Сверху"}[i],{},[this,i]{geometryView_->setView(i);});action(views,"Изометрия","box",[this]{geometryView_->resetView();});vl->addLayout(views);row->addWidget(scene,1);
        l->addLayout(row);l->addStretch(1);
        l->addWidget(ui::label("Мышь — поворот, Shift + мышь — сдвиг, колесо — масштаб. Детали вне стенки условны. Температурное поле доступно в разделе «Результаты».","muted",true));
    }
    void openGeometry(){
        using namespace std;
        bool valid=true;Geometry g{parse("inner_radius_mm",fields_,valid),parse("outer_radius_mm",fields_,valid),parse("length_mm",fields_,valid),parse("wall_mm",fields_,valid),parse("inlet_mm",fields_,valid),parse("outlet_mm",fields_,valid),parse("stem_mm",fields_,valid)};
        if(!valid||!g.inner_mm||!g.outer_mm||!g.length_mm||*g.inner_mm<=0||*g.outer_mm<=*g.inner_mm||*g.length_mm<=0||g.inlet_mm.value_or(1)<=0||g.outlet_mm.value_or(1)<=0||g.stem_mm.value_or(1)<=0){inputMessage("Для просмотра задайте положительные размеры и наружный радиус больше внутреннего.");return;}
        if(project_.fem){
            const bool flange=femProfile_->currentData()=="flange";
            const double lip=flange?femFlange_->value():0;
            if(flange && lip<=0){inputMessage("Укажите положительный размер выступа.");return;}
            geometryView_->setGeometryData(g,true,lip);
            geometryInfo_->setText(QString("Внутренний радиус\n%1 мм\n\nНаружный радиус\n%2 мм\n\nДлина стенки\n%3 мм\n\nВыступ\n%4 мм\n\nМатериал\n%5")
                .arg(*g.inner_mm).arg(*g.outer_mm).arg(*g.length_mm).arg(lip).arg(material_->text()));
            showPage(5);
            return;
        }
        geometryView_->setGeometryData(g);QString details="ГЕОМЕТРИЯ\n\n";
        for(auto [title,value]:{pair{"Внутренний радиус",g.inner_mm},pair{"Наружный радиус",g.outer_mm},pair{"Длина корпуса",g.length_mm},pair{"Диаметр входа",g.inlet_mm},pair{"Диаметр выхода",g.outlet_mm},pair{"Диаметр штока",g.stem_mm}})details+=QString::fromUtf8(title)+"\n"+(value?QString::number(*value,'g',10)+" мм":"Не задано")+"\n\n";
        details+="МАТЕРИАЛ\n\n"+material_->text();geometryInfo_->setText(details);showPage(5);
    }
    void refreshRunModes(){
        QSignalBlocker block(runMode_);
        runMode_->clear();
        for(const auto& mode:project_.modes)
            runMode_->addItem(QString::fromStdString(mode.name)+(mode.included?"":" (исключен из пакета)"),QString::fromStdString(mode.id));
        runMode_->setCurrentIndex(activeMode_);
        if(comparison_)comparison_->selectMode(runMode_->currentData().toString());
    }
    // При отмене пары нужно остановить обе реализации, даже если одна ещё ожидает запуска.
    void cancelPair(){
        batch_->cancel();parallel_->cancel();cancelRun_->setEnabled(false);
    }
    // Один набор параметров используем для последовательного и параллельного запуска.
    void startPair(bool all){
        using namespace std;
        if(paired_)return;
        if(!read()){showPage(invalidPage_);return;}
        try{vector<SolverRequest> requests;auto revision=QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();for(auto& mode:project_.modes){if(all?!mode.included:mode.id!=runMode_->currentData().toString().toStdString())continue;SolverRequest q;q.project=project_;q.mode_id=mode.id;q.run_id=QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();q.input_revision=revision;q.nr=radialCells_->value();q.nz=axialCells_->value();q.duration_s=duration_->value()*60;q.max_step_s=step_->value();q.output_interval_s=outputInterval_->value();requests.push_back(std::move(q));}
            if(requests.empty())throw invalid_argument("Добавьте режим прогрева и включите его в пакет.");
            const auto mpi=mpi_options(processCount_->currentData().toInt());
            const auto sequential=sequentialRunner_.value_or(RunnerOptions{});
            parallel_->configure(mpi);batch_->configure(sequential);
            runEnvironment_=execution_environment(sequential);
            mpiEnvironment_=execution_environment(mpi);
            auto copies=requests;
            for(auto& q:copies)q.run_id=QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
            runClock_.start();
            parallel_->start(copies);
            try{batch_->start(requests);}catch(...){parallel_->cancel();throw;}
            paired_=true;inputsChanged_=false;
            comparison_->clear("Выполняются последовательный и MPI-расчеты…");
            resultView_->valve()->prepare();resultView_->markPrevious();
            {QSignalBlocker block(resultRun_);resultRun_->clear();}
            startRun_->setEnabled(false);startBatch_->setEnabled(false);cancelRun_->setEnabled(true);
            runStatus_->setText("Выполняются последовательный и MPI-расчеты…");
        }catch(const exception& e){runStatus_->setText("Расчет не запущен: "+QString::fromUtf8(e.what()));}
    }
    QString runMessage(const QString& message)const{return message+"\nПакет: "+batch_->id()+"\nЖурнал: "+batch_->manifestPath();}
    void showRunJournal(){
        using namespace std;
        if(batch_->items().empty()){runStatus_->setText("Запуски еще не выполнялись");return;}
        int index=jobs_->currentRow();if(index<0||size_t(index)>=batch_->items().size())index=batch_->currentIndex()<batch_->items().size()?int(batch_->currentIndex()):0;auto& item=batch_->items()[size_t(index)];
        QFile file(item.journalPath);if(!file.open(QIODevice::ReadOnly)){runStatus_->setText("Для выбранного режима журнал процесса еще не создан. Запуск: "+QString::fromStdString(item.request.run_id));return;}
        QString details;try{auto log=Json::parse(file.readAll().toStdString());details="Запуск: "+QString::fromStdString(log.at("run_id"))+"\nТекущий статус: "+job_state_label(item.state)+"\n\n";
            for(auto& event:log.at("events")){QString label;auto kind=event.at("event").get<string>();if(kind=="state"){for(auto s:{JobState::Queued,JobState::Running,JobState::Cancelling,JobState::Completed,JobState::Failed,JobState::Cancelled})if(event.at("state")==job_state_name(s))label=job_state_label(s);}else if(kind=="forced_stop")label="Процесс остановлен принудительно";else if(kind!="solver_event")label=QString::fromStdString(event.at("message"));if(!label.isEmpty())details+=QString::number(event.at("elapsed_ms").get<double>()/1000.,'f',3)+" с  "+label+"\n";}
            if(log.at("error_code")!="")details+="\nКод ошибки: "+QString::fromStdString(log.at("error_code"))+"\n"+QString::fromStdString(log.at("diagnostic"));if(log.at("stderr")!="")details+="\nСообщения решателя:\n"+QString::fromStdString(log.at("stderr"));
        }catch(const exception&){details="Журнал поврежден или имеет неизвестный формат";}
        QDialog dialog(this);dialog.setWindowTitle("Журнал запуска");dialog.resize(720,480);auto layout=new QVBoxLayout(&dialog);auto text=new QPlainTextEdit;text->setReadOnly(true);text->setPlainText(details);layout->addWidget(text);auto close=ui::button("Закрыть");layout->addWidget(close);connect(close,&QPushButton::clicked,&dialog,&QDialog::accept);dialog.exec();
    }
    void showBatchResult(size_t index){
        using namespace std;
        try{auto& item=batch_->items().at(index);auto result=batch_->loadResult(index);auto& q=item.request;bool current=read()&&encode(project_)==encode(q.project)&&q.nr==size_t(radialCells_->value())&&q.nz==size_t(axialCells_->value())&&q.duration_s==duration_->value()*60&&q.max_step_s==step_->value()&&q.output_interval_s==outputInterval_->value();QString name;for(auto& mode:q.project.modes)if(mode.id==q.mode_id)name=QString::fromStdString(mode.name);resultView_->setResult(result,name,!current,QFileInfo(item.resultPath).absolutePath()+"/control-points.json",&q.project,&q);}catch(const exception& e){resultView_->markPrevious();runStatus_->setText("Результат недоступен: "+QString::fromUtf8(e.what()));}}
    void watchCurrent(){
        if(!batch_ || !batch_->running())return;
        const auto i=batch_->currentIndex();
        if(i>=batch_->items().size())return;
        const auto& item=batch_->items()[i];
        if(!item.request.project.fem || item.resultPath.isEmpty())return;
        resultView_->valve()->watch(item.request,QFileInfo(item.resultPath).absolutePath());
    }
    // Обновляем состояние пакета по мере получения сообщений от отдельных заданий.
    void updateBatch(size_t changed){
        if(resultView_->valve()->isVisible())watchCurrent();
        ranking_->setBatch(batch_->items(),true,batch_->id());
        auto& items=batch_->items();jobs_->setRowCount(int(items.size()));double processed=0;
        for(size_t row=0;row<items.size();++row){auto& item=items[row];
            const auto& mpi=parallel_->items().at(row);
            auto fraction=[](const BatchItem& job){
                return job.state==JobState::Completed||job.state==JobState::Failed||job.state==JobState::Cancelled?1.:job.progress;
            };
            const double value=(fraction(item)+fraction(mpi))/2;
            processed+=value;
            QString name;
            for(const auto& m:item.request.project.modes)if(m.id==item.request.mode_id)name=QString::fromStdString(m.name);
            auto status=job_state_label(item.state);
            if(item.state!=mpi.state)status+=" / "+job_state_label(mpi.state);
            QStringList cells={name,status,QString::number(int(value*100))+" %",
                item.state==JobState::Completed?QString::number(item.compute_s,'f',3)+" с":"–",
                mpi.state==JobState::Completed?QString::number(mpi.compute_s,'f',3)+" с":"–",
                QString::fromStdString(item.request.run_id).left(8)};
            for(int col=0;col<cells.size();++col){auto cell=new QTableWidgetItem(cells[col]);cell->setToolTip(col==5?QString::fromStdString(item.request.run_id):item.message);jobs_->setItem(int(row),col,cell);}
            if(item.state==JobState::Completed&&resultRun_->findData(qulonglong(row))<0){QSignalBlocker block(resultRun_);resultRun_->addItem(name,qulonglong(row));}
        }
        progress_->setValue(items.empty()?0:int(processed/items.size()*100));
        if(changed<items.size()){
            const auto& seq=items[changed];
            const auto& mpi=parallel_->items()[changed];
            runStatus_->setText(QString("Последовательно — %1 · MPI — %2").arg(job_state_label(seq.state),job_state_label(mpi.state)));
        }
    }
    void finishBatch(){
        if(!paired_ || batch_->running() || parallel_->running())return;
        paired_=false;
        resultView_->valve()->clear(batch_state_label(batch_->state()));
        startRun_->setEnabled(true);startBatch_->setEnabled(true);cancelRun_->setEnabled(false);
        ranking_->setBatch(batch_->items(),false,batch_->id(),parallel_->items());
        runStatus_->setText(QString("Последовательно — %1 · MPI — %2 · %3 с")
            .arg(batch_state_label(batch_->state()),batch_state_label(parallel_->state())).arg(runClock_.elapsed()/1000.,0,'f',2));
        if(closeAfterCancel_){closeAfterCancel_=false;QTimer::singleShot(0,this,[this]{close();});return;}
        if(resultRun_->count()){
            {QSignalBlocker block(resultRun_);resultRun_->setCurrentIndex(0);}
            showBatchResult(size_t(resultRun_->currentData().toULongLong()));
        }
        if(inputsChanged_){ranking_->markPrevious();comparison_->clear("Входные данные изменены. Повторите расчет.");return;}
        comparison_->showPairs(*batch_,*parallel_,runEnvironment_,mpiEnvironment_,runMode_->currentData().toString());
        if(batch_->state()==BatchState::Completed && parallel_->state()==BatchState::Completed &&
           batch_->items().size()>1){
            showPage(3);
            if(batch_->items().front().request.project.fem)ranking_->evaluateBatch();
        }else{
            findChild<QScrollArea*>("workspaceScroll")->ensureWidgetVisible(comparison_);
        }
    }
    void connectRunner(){
        batch_=new BatchController(this);
        parallel_=new BatchController(this);
        parallel_->changed=[this](size_t i){if(paired_)updateBatch(i);};
        parallel_->finished=[this]{finishBatch();};
        batch_->changed=[this](size_t i){updateBatch(i);};
        batch_->warning=[this](const QString& message){runStatus_->setText(runMessage(message));};
        batch_->finished=[this]{finishBatch();};
    }

    void refreshModes(int select){
        using namespace std;
        QSignalBlocker block(modes_);modes_->clear();for(auto& m:project_.modes)modes_->addItem(QString::fromStdString(m.name));activeMode_=project_.modes.empty()?-1:clamp(select,0,int(project_.modes.size())-1);modes_->setCurrentRow(activeMode_);modeCount_->setText(QString("%1 в проекте").arg(project_.modes.size()));loadMode();}
    void loadMode(){
        using namespace std;
        bool old=filling_;filling_=true;auto m=selectedMode();std::map<string,optional<double>> values;
        if(m)values={{"mode.start_c",m->start_c},{"mode.end_c",m->end_c},{"mode.ramp_min",m->ramp_s?optional<double>(*m->ramp_s/60):nullopt},{"mode.transfer",m->transfer}};
        for(auto& [k,e]:modeFields_){QSignalBlocker b(e);e->setEnabled(m!=nullptr);e->setText(k=="mode.name"?(m?QString::fromStdString(m->name):QString()):(values[k]?QString::number(*values[k],'g',15):QString()));}
        {QSignalBlocker b(included_);included_->setChecked(m&&m->included);included_->setEnabled(m!=nullptr);}chart_->nir=project_.fem.has_value();for(auto key:{"mode.start_c","mode.end_c","mode.ramp_min"}){modeFields_.at(key)->setReadOnly(chart_->nir);modeFields_.at(key)->parentWidget()->parentWidget()->setVisible(!chart_->nir);}
        auto edit=findChild<QPushButton*>("editBoundaries");
        edit->setEnabled(m!=nullptr);
        edit->setText(chart_->nir?"Дополнительные настройки · профиль пара":"Границы и временные точки");
        const bool custom=chart_->nir && m && !m->boundaries.empty();
        chart_->setVisible(!custom);customChart_->setVisible(custom);
        if(custom){
            customChart_->points.clear();
            for(const auto& b:m->boundaries)if(b.region=="inner_wall"){
                customChart_->interpolation=QString::fromStdString(b.interpolation);
                for(const auto& point:b.points)if(point.time_s&&point.temperature_c)
                    customChart_->points.emplace_back(*point.time_s,*point.temperature_c);
            }
            customChart_->update();
        }
        chart_->start=m?m->start_c:nullopt;chart_->end=m?m->end_c:nullopt;chart_->seconds=m?m->ramp_s:nullopt;chart_->update();filling_=old;
    }
    std::optional<double> parse(const std::string& key,const std::map<std::string,QLineEdit*>& map,bool& valid,double scale=1){
        using namespace std;
        auto text=map.at(key)->text().trimmed();if(text.isEmpty())return {};
        text.replace(',','.');
        bool ok=false;auto n=text.toDouble(&ok)*scale;
        if(!ok||!isfinite(n)){if(valid)invalidPage_=&map==&fields_?0:1;valid=false;auto e=errors_.at(key);e->setText("Введите конечное число с точкой или запятой");e->show();return {};}errors_.at(key)->hide();return n;
    }
    bool commitMode(){if(filling_)return true;bool valid=true;if(auto m=selectedMode()){auto candidate=*m;candidate.name=modeFields_.at("mode.name")->text().toStdString();candidate.start_c=parse("mode.start_c",modeFields_,valid);candidate.end_c=parse("mode.end_c",modeFields_,valid);candidate.ramp_s=parse("mode.ramp_min",modeFields_,valid,60);candidate.transfer=parse("mode.transfer",modeFields_,valid);if(project_.fem)for(auto& b:candidate.boundaries)if(b.region=="inner_wall")b.transfer=candidate.transfer;
        candidate.included=included_->isChecked();if(!valid)return false;*m=std::move(candidate);if(auto item=modes_->item(activeMode_))item->setText(QString::fromStdString(m->name));chart_->start=m->start_c;chart_->end=m->end_c;chart_->seconds=m->ramp_s;chart_->update();}return valid;}
    void completeRules(){
        if(!project_.fem)return;
        const auto& s=project_.settings;
        auto& rules=project_.evaluation;
        for(auto& c:rules.criteria){
            auto value=c.quantity=="max_temperature"?s.max_c:
                c.quantity=="temperature_difference"?s.max_delta_c:s.max_rate_c_min;
            if(!value)continue;
            if(c.region=="unspecified")c.region=c.quantity=="heating_rate"?"inner_wall":"whole_model";
            if(c.interval=="unspecified")c.interval="all";
            if(c.equality=="unspecified")c.equality="allow";
            if(c.source.empty())c.source=s.source.empty()?"Задано в параметрах пакета":s.source;
        }
    }
    void inputMessage(const QString& text){
        status_->setText(text);
        status_->setVisible(!text.isEmpty());
    }
    // При заполнении формы из проекта отличаем программную установку значений от правок пользователя.
    void fill(){
        using namespace std;
        invalidateResults();filling_=true;
        bool fem=project_.fem.has_value();
        findChild<QPushButton*>("showValveLive")->setVisible(fem);
        femProfile_->setEnabled(fem);femFlange_->setEnabled(fem&&project_.fem->profile=="flange");femAlphaInitial_->setEnabled(fem && !controlled(project_));
        femAlphaInitial_->setVisible(!controlled(project_));
        findChild<QLabel*>("alphaLabel")->setVisible(!controlled(project_));
        nirGeometry_->setVisible(fem);
        if(fem){
            const bool control=controlled(project_);
            if(auto policy=findChild<QComboBox*>("rankingPolicy"))policy->setCurrentIndex(1);
            duration_->setValue(control?project_.settings.max_duration_s.value_or(21000.)/60.:150);
            step_->setValue(control?15:10);
            outputInterval_->setValue(control?15:10);
            radialCells_->setValue(control?12:16);
            axialCells_->setValue(control?20:24);
            femProfile_->setCurrentIndex(femProfile_->findData(QString::fromStdString(project_.fem->profile)));femFlange_->setValue(project_.fem->flange_mm);femAlphaInitial_->setValue(project_.fem->alpha_initial);nirGeometry_->flange=project_.fem->profile=="flange";nirGeometry_->update();}
        for(auto key:{"inlet_mm","outlet_mm","stem_mm"})fields_.at(key)->parentWidget()->parentWidget()->setVisible(!fem);
        findChild<QPushButton*>("teachingConditions")->setEnabled(!fem);findChild<QPushButton*>("teachingConditions")->setVisible(!fem);
        findChild<QFrame*>("archiveOuter")->setVisible(!fem);
        findChild<QLabel *>("demoHint")->setVisible(!fem);

        packageFields_.at("tolerance_c")
            ->parentWidget()
            ->parentWidget()
            ->setVisible(!fem || controlled(project_));
        for (auto key : {"environment_c", "outer_transfer", "tolerance_c"}) {
            packageFields_.at(key)->setReadOnly(fem);
            packageFields_.at(key)->setToolTip(
                fem ? "Наружная поверхность и торцы теплоизолированы в модели НИР" : "");
        }
        name_->setText(QString::fromStdString(project_.name));
        material_->setText(QString::fromStdString(project_.material.id));
        source_->setText(QString::fromStdString(project_.material.source));
        if (fem) {
            packageFields_.at("tolerance_c")
                ->setToolTip("Цель достигнута при нагреве до целевой температуры за вычетом допуска.");
        }
        std::map<string, optional<double>> v = {
            {"inner_radius_mm", project_.geometry.inner_mm},
            {"outer_radius_mm", project_.geometry.outer_mm},
            {"wall_mm", project_.geometry.wall_mm},
            {"length_mm", project_.geometry.length_mm},
            {"inlet_mm", project_.geometry.inlet_mm},
            {"outlet_mm", project_.geometry.outlet_mm},
            {"stem_mm", project_.geometry.stem_mm},
            {"density_kg_m3", project_.material.density},
            {"heat_capacity_j_kg_k", project_.material.heat_capacity},
            {"conductivity_w_m_k", project_.material.conductivity},
            {"initial_temperature_c", project_.initial_c}};
        for (auto &[k, e] : fields_) {
            e->setText(v[k] ? QString::number(*v[k], 'g', 15) : QString());
        }
        auto &s = project_.settings;
        std::map<string, optional<double>> pv = {
            {"environment_c", s.environment_c},
            {"outer_transfer", s.outer_transfer},
            {"target_c", s.target_c},
            {"tolerance_c", s.tolerance_c},
            {"max_duration_min",
             s.max_duration_s ? optional<double>(*s.max_duration_s / 60) : nullopt},
            {"max_c", s.max_c},
            {"max_delta_c", s.max_delta_c},
            {"max_rate_c_min", s.max_rate_c_min}};
        for (auto &[k, e] : packageFields_) {
            e->setText(k == "limits.source" ? QString::fromStdString(s.source)
                                            : (pv[k] ? QString::number(*pv[k], 'g', 15) : QString()));
        }
        clearErrors();
        badge_->setText(project_.demonstration ? "Демо" : "Черновик");
        templateInfo_->setText(templateTitle());
        saveInfo_->setText(path_.empty() ? "Проект еще не сохранен" : "Входные данные загружены из файла");
        identity_->clear();
        refreshModes(0);
        inputMessage({});
        filling_ = false;
        dirty_ = false;
    }
    void clearErrors() {
        for (auto &entry : errors_) {
            entry.second->clear();
            entry.second->hide();
        }
    }

    bool read() {
        bool valid = true;
        clearErrors();
        project_.name = name_->text().toStdString();
        project_.material.id = material_->text().toStdString();
        project_.material.source = source_->text().toStdString();
        if (project_.fem) {
            project_.fem->profile = femProfile_->currentData().toString().toStdString();
            project_.fem->flange_mm = femFlange_->value();
            project_.fem->alpha_initial = femAlphaInitial_->value();
        }
        project_.geometry = {
            parse("inner_radius_mm", fields_, valid), parse("outer_radius_mm", fields_, valid),
            parse("length_mm", fields_, valid),       parse("wall_mm", fields_, valid),
            parse("inlet_mm", fields_, valid),        parse("outlet_mm", fields_, valid),
            parse("stem_mm", fields_, valid)};
        project_.material.density = parse("density_kg_m3", fields_, valid);
        project_.material.heat_capacity = parse("heat_capacity_j_kg_k", fields_, valid);
        project_.material.conductivity = parse("conductivity_w_m_k", fields_, valid);
        project_.initial_c = parse("initial_temperature_c", fields_, valid);
        auto &s = project_.settings;
        s = {parse("environment_c", packageFields_, valid),
             parse("outer_transfer", packageFields_, valid),
             parse("target_c", packageFields_, valid),
             parse("tolerance_c", packageFields_, valid),
             parse("max_duration_min", packageFields_, valid, 60),
             parse("max_c", packageFields_, valid),
             parse("max_delta_c", packageFields_, valid),
             parse("max_rate_c_min", packageFields_, valid),
             packageFields_.at("limits.source")->text().toStdString()};
        if (valid) {
            completeRules();
        }
        return commitMode() && valid;
    }
    bool checkInputs() {
        if (!read()) {
            showPage(invalidPage_);
            return false;
        }
        auto issues = validate(project_);
        QString message;
        for(auto& e:issues){QString text=QString::fromStdString(e.message);if(text=="Required value is missing")text="Обязательное поле не заполнено";if(text=="Value must be positive")text="Значение должно быть больше нуля";if(text=="Outer radius must exceed inner radius")text="Наружный радиус должен быть больше внутреннего";if(text=="Wall must equal outer radius minus inner radius")text="Толщина не совпадает с разностью радиусов";
            if(text=="Project name is required")text="Укажите название проекта";if(text=="Material identifier is required")text="Укажите материал";if(text=="Property source is required")text="Укажите источник свойств";
            if(errors_.find(e.field)!=errors_.end()){errors_.at(e.field)->setText(text);errors_.at(e.field)->show();}message+=text+"\n";}
        inputMessage(message.trimmed());return issues.empty();
    }
    csv_export::Source csvSource(){
        using namespace std;
        if(paired_)throw runtime_error("Дождитесь завершения пакета перед выгрузкой CSV");
        if(batch_->items().empty()||batch_->items().front().request.project.id!=project_.id)throw runtime_error("У текущего проекта нет расчетов для выгрузки CSV");
        csv_export::Source source;source.items=batch_->items();source.context.batch_id=batch_->id().toStdString();source.context.batch_state=batch_state_name(batch_->state());source.context.batch_complete=batch_->state()==BatchState::Completed;
        if(resultRun_->currentIndex()>=0){size_t index=size_t(resultRun_->currentData().toULongLong());if(index<source.items.size())source.selected_run=source.items[index].request.run_id;}
        return source;
    }
    project_archive::Source archiveSource(){
        using namespace std;
        if(paired_||comparison_->busy()||ranking_->busy())throw runtime_error("Дождитесь завершения расчета или сравнения перед сохранением снимка");
        if(!read()){showPage(invalidPage_);throw runtime_error("Исправьте нечисловые значения. Ввод остается в форме");}
        project_archive::Source source;source.project=project_;source.numerical=project_archive::numerical(radialCells_->value(),axialCells_->value(),duration_->value()*60,step_->value(),outputInterval_->value(),processCount_->currentData().toInt());
        source.batch={{"batch_id",nullptr},{"state","idle"},{"run_ids",Json::array()}};
        source.items=comparison_->archiveRuns();source.environments=comparison_->archiveEnvironments();
        if(!batch_->items().empty()&&batch_->items().front().request.project.id==project_.id){source.batch["batch_id"]=batch_->id().toStdString();source.batch["state"]=batch_state_name(batch_->state());for(const auto& item:batch_->items()){source.batch["run_ids"].push_back(item.request.run_id);source.items.push_back(item);}source.ranking=ranking_->archiveRanking();}
        source.decisions=project_archive::journalForProject(ranking_->archiveDecisions(),project_.id);source.comparison=comparison_->archiveProtocol();
        if(!source.comparison.is_null()&&source.comparison.at("sequential").at("request").at("project").at("project_id")!=project_.id)source.comparison=nullptr;
        return source;
    }
    bool save(){
        using namespace std;
        if(!read()){showPage(invalidPage_);inputMessage("Исправьте нечисловые значения. Ввод сохранен в форме.");return false;}auto chosen=QFileDialog::getSaveFileName(this,"Сохранить проект",{},"LockingValve (*.json)");if(chosen.isEmpty())return false;
        try{save_project(project_,path(chosen));path_=path(chosen);dirty_=false;auto text="Сохранено "+QDateTime::currentDateTime().toString("dd.MM.yyyy HH:mm");identity_->setText(text);saveInfo_->setText(text);inputMessage({});return true;}catch(const exception& e){QMessageBox::critical(this,"Ошибка сохранения",QString::fromUtf8(e.what()));return false;}}
    bool leave(){if(!dirty_)return true;auto answer=QMessageBox::question(this,"Несохраненные изменения","Сохранить изменения перед продолжением?",QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,QMessageBox::Cancel);return answer==QMessageBox::Discard||(answer==QMessageBox::Save&&save());}
    // Одна команда открытия обслуживает и исходные данные, и снимок с результатами.
    void open(){
        using namespace std;
        if(archive_->busy()){
            QMessageBox::information(this,"Открыть проект","Дождитесь окончания операции с файлом.");
            return;
        }
        auto chosen=QFileDialog::getOpenFileName(this,"Открыть проект",{},
            "Проекты LockingValve (*.json *.lvsnapshot);;Все файлы (*)");
        if(chosen.isEmpty())return;
        try{
            // Файл такого размера может быть только снимком. Читаем и проверяем его в фоновом потоке, чтобы окно оставалось доступным.
            constexpr qint64 projectLimit=4*1024*1024;
            if(QFileInfo(chosen).size()>projectLimit){
                archive_->openFrom(chosen);
                return;
            }
            auto data=project_archive::parse(project_archive::read(chosen,projectLimit));
            if(data.is_object() && data.contains("format") && data.at("format")=="lockingvalve-project-snapshot"){
                archive_->openFrom(chosen,true,std::move(data));
                return;
            }
            auto candidate=decode(data);
            if(!leave())return;
            project_=std::move(candidate);path_=path(chosen);fill();showPage(0);
        }catch(const exception& e){QMessageBox::critical(this,"Ошибка открытия",QString::fromUtf8(e.what()));}
    }
    // Перед закрытием проверяем несохранённые изменения и состояние запущенных заданий.
    void closeEvent(QCloseEvent* e)override{if(paired_){closeAfterCancel_=true;cancelPair();e->ignore();return;}if((comparison_&&comparison_->busy())||(ranking_&&ranking_->busy())||(archive_&&archive_->busy())||(csv_&&csv_->busy())){QMessageBox::information(this,"Идет операция","Дождитесь завершения расчета, сравнения или сохранения. Расчет можно отменить в разделе «Расчеты».");e->ignore();return;}if(leave())e->accept();else e->ignore();}
public:
    void resizeEvent(QResizeEvent* event) override {
        QMainWindow::resizeEvent(event);
        auto side=findChild<QWidget*>("sidebar");
        const bool compact=width()<1180;
        side->setFixedWidth(compact?70:252);
        for(auto label:side->findChildren<QLabel*>())label->setVisible(!compact);
        for(auto button:side->findChildren<QPushButton*>())
            button->setText(compact?QString():button->accessibleName());
        const int margin=width()<1000?5:28;
        for(int i=0;i<pages_->count();++i){
            auto page=pages_->widget(i);
            page->layout()->setContentsMargins(margin,28,margin,28);
            if(i!=0 && i!=3)continue;
            for(auto card:page->findChildren<QFrame*>(QString(),Qt::FindDirectChildrenOnly)){
                if(!card->layout() || (card->objectName()!="card" && card!=ranking_))continue;
                const int padding=width()<1000?10:24;
                card->layout()->setContentsMargins(padding,20,padding,20);
            }
        }
        for(auto name:{"modeProfile","pairActions"})
            findChild<QHBoxLayout*>(name)->setDirection(width()<1000?QBoxLayout::TopToBottom:QBoxLayout::LeftToRight);
    }
    explicit Window(std::optional<RunnerOptions> sequentialRunner=std::nullopt):sequentialRunner_(std::move(sequentialRunner)){ui::fonts();setStyleSheet(ui::style());setWindowTitle("ТермоКлапан · LockingValve");resize(1280,800);setMinimumSize(820,480);
        auto root=new QWidget;auto rootRow=new QHBoxLayout(root);rootRow->setContentsMargins(0,0,0,0);rootRow->setSpacing(0);setCentralWidget(root);
        auto side=new QWidget;side->setObjectName("sidebar");side->setFixedWidth(252);auto sl=ui::column(side,12,8);
        sl->addWidget(ui::label("ТермоКлапан.","brand"));sl->addSpacing(6);
        for(int i=0;i<5;++i){auto b=ui::button(titles_[i]);b->setAccessibleName(titles_[i]);b->setToolTip(titles_[i]);b->setCheckable(true);b->setMinimumHeight(42);nav_.push_back(b);sl->addWidget(b);connect(b,&QPushButton::clicked,this,[this,i]{showPage(i);});}sl->addStretch();
        identity_=ui::label({},"muted",true);
        rootRow->addWidget(side);
        auto main=new QWidget;main->setObjectName("workspace");auto mainCol=ui::column(main,0,0);auto top=new QFrame;top->setObjectName("topbar");top->setFixedHeight(52);auto tr=new QHBoxLayout(top);tr->setContentsMargins(28,0,28,0);crumb_=ui::label({},"muted",true);tr->addWidget(crumb_,1);tr->addWidget(identity_);mainCol->addWidget(top);
        auto scroll=new QScrollArea;scroll->setObjectName("workspaceScroll");scroll->setWidgetResizable(true);auto content=new QWidget;content->setObjectName("workspace");auto contentCol=ui::column(content,0,0);
        auto title=new QWidget;auto titleCol=ui::column(title,28,6);titleCol->setContentsMargins(28,28,28,0);auto titleRow=new QHBoxLayout;heading_=ui::label({},"title");titleRow->addWidget(heading_);badge_=ui::label("Черновик","badge");titleRow->addWidget(badge_,0,Qt::AlignVCenter);titleRow->addStretch();titleCol->addLayout(titleRow);subtitle_=ui::label({},"muted",true);titleCol->addWidget(subtitle_);contentCol->addWidget(title);
        pages_=new WorkspacePages;pages_->setObjectName("pages");contentCol->addWidget(pages_);modelPage();modesPage();calculationsPage();resultsPage();exportPage();geometryPage();scroll->setWidget(content);mainCol->addWidget(scroll,1);
        rootRow->addWidget(main,1);connectRunner();fill();showPage(0);
        // Сохраняем прежние имена элементов для совместимости с тестами и средствами доступности.
        nav_[0]->setObjectName("navModel");nav_[1]->setObjectName("navModes");
    }
};
