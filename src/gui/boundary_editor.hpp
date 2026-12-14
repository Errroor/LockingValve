// Открывает форму настройки теплообмена. Позволяет выбрать профиль пара, изменить временные точки
// и проверить условия на каждой границе.

#pragma once
#include <QStandardItemModel>
#include "lockingvalve/fem.hpp"
#include <QSignalBlocker>
#include <QScreen>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

class BoundaryChart final:public QWidget {
public:
    QString region,interpolation;
    std::vector<QPointF> points;
    explicit BoundaryChart(QWidget* parent=nullptr):QWidget(parent){setMinimumHeight(165);setMaximumHeight(190);}
protected:
    void paintEvent(QPaintEvent*)override{
        using namespace std;
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.fillRect(rect(),QColor("#f8fafc"));p.setPen(QColor("#657286"));
        p.drawText(14,22,region+" · T, °C");p.drawText(width()-50,height()-10,"t, с");
        QRectF plot(55,40,width()-85,height()-75);p.setPen(QColor("#d9e0e9"));p.drawLine(plot.bottomLeft(),plot.bottomRight());p.drawLine(plot.bottomLeft(),plot.topLeft());
        if(points.empty()){p.setPen(QColor("#8993a3"));p.drawText(plot,Qt::AlignCenter,"Добавьте временные точки");return;}
        double scaleT=1,scaleX=1;for(auto point:points){scaleT=max(scaleT,abs(point.y()));scaleX=max(scaleX,abs(point.x()));}
        double low=points[0].y()/scaleT,high=low;for(auto point:points){low=min(low,point.y()/scaleT);high=max(high,point.y()/scaleT);}if(high==low){low-=.1;high+=.1;}
        auto pos=[&](QPointF point){return QPointF(plot.left()+point.x()/scaleX*plot.width(),plot.bottom()-(point.y()/scaleT-low)/(high-low)*plot.height());};
        p.setPen(QColor("#8993a3"));p.drawText(5,45,QString::number(high*scaleT,'g',4));p.drawText(5,int(plot.bottom()),QString::number(low*scaleT,'g',4));p.drawText(int(plot.left()),height()-10,"0");p.drawText(int(plot.right()-30),height()-10,QString::number(scaleX,'g',4));
        p.setPen(QPen(QColor("#4169df"),2));bool ordered=true;for(size_t i=1;i<points.size();++i)ordered&=points[i].x()>points[i-1].x();
        if(ordered)for(size_t i=1;i<points.size();++i){auto a=pos(points[i-1]),b=pos(points[i]);if(interpolation=="linear")p.drawLine(a,b);else if(interpolation=="previous"){p.drawLine(a,QPointF(b.x(),a.y()));p.drawLine(QPointF(b.x(),a.y()),b);}}
        p.setBrush(QColor("#4169df"));for(auto point:points)p.drawEllipse(pos(point),3,3);
    }
};

class BoundaryEditor final:public QDialog {
    struct Controls {QString title;QComboBox *type,*interpolation,*jumps,*after;QLineEdit *transfer,*source;QTableWidget* table;BoundaryChart* chart;};
    std::vector<Controls> controls_;
    std::vector<lockingvalve::BoundaryCondition> draft_;
    QTabWidget* tabs_;
    QLabel* status_;
    QComboBox* preset_=nullptr;
    QWidget* tableActions_=nullptr;
    QLabel* note_=nullptr;
    bool builtin()const{return preset_ && preset_->currentIndex()==0;}
    // Встроенный профиль НИР определяется формулой, поэтому редактирование его точек отключено.
    void applyPreset(int index){
        using namespace std;
        auto& c=controls_.front();
        const bool nir=index==0;
        c.table->setEditTriggers(nir?QAbstractItemView::NoEditTriggers:QAbstractItemView::AllEditTriggers);
        c.source->parentWidget()->setEnabled(!nir);
        for(auto combo:{c.interpolation,c.jumps,c.after})combo->setEnabled(!nir);
        tableActions_->setVisible(!nir);
        note_->setText(nir?"Узловые значения графика НИР. До 1800 с температура насыщения вычисляется по IAPWS-IF97.":"Время отсчитывается от 0 с. В таблице задается температура пара в °C. Примеры можно редактировать.");
        if(index==3)return;
        QSignalBlocker block(c.table);
        QSignalBlocker b1(c.interpolation),b2(c.jumps),b3(c.after);
        c.interpolation->setCurrentIndex(c.interpolation->findData("linear"));
        c.jumps->setCurrentIndex(c.jumps->findData("reject"));
        c.after->setCurrentIndex(c.after->findData("hold"));
        c.source->setText(nir?"Отчет НИР · график пара, IAPWS-IF97":
            (index==1?"Учебный пример · равномерный нагрев":"Учебный пример · выдержка при 300 °C"));
        vector<QPointF> points;
        if(nir){
            for(int t:{0,900,1800,2700,4500,6300,9000})
                points.emplace_back(t,lockingvalve::nir_steam_temperature(t));
        }else if(index==1)points={{0,120},{9000,497}};
        else points={{0,120},{3600,300},{5400,300},{9000,497}};
        c.table->setRowCount(int(points.size()));
        for(int i=0;i<int(points.size());++i){
            c.table->setItem(i,0,new QTableWidgetItem(QString::number(points[i].x())));
            c.table->setItem(i,1,new QTableWidgetItem(QString::number(points[i].y(),'f',2)));
        }
        chart(0);
        if(nir){
            c.chart->points.clear();
            for(int t=0;t<=9000;t+=60)c.chart->points.emplace_back(t,lockingvalve::nir_steam_temperature(t));
        }
    }
    void custom(){
        if(!preset_)return;
        if(preset_->currentIndex()==3 && !controls_.front().source->text().startsWith("Учебный пример ·"))return;
        QSignalBlocker block(preset_);
        preset_->setCurrentIndex(3);
        auto source=controls_.front().source;
        if(source->text().startsWith("Учебный пример ·"))source->setText("Задано пользователем");
    }
    static QComboBox* choice(const QString& key,std::initializer_list<std::pair<const char*,const char*>> options,const std::string& value){
        auto combo=new QComboBox;combo->setObjectName(key);for(auto [caption,data]:options)combo->addItem(QString::fromUtf8(caption),QString::fromUtf8(data));combo->setCurrentIndex(combo->findData(QString::fromStdString(value)));return combo;
    }
    void chart(int index){
        using namespace std;
        auto& c=controls_[index];c.chart->points.clear();c.chart->interpolation=c.interpolation->currentData().toString();
        for(int row=0;row<c.table->rowCount();++row){bool a=false,b=false;auto x=c.table->item(row,0),y=c.table->item(row,1);double t=x?x->text().replace(',','.').toDouble(&a):0,temp=y?y->text().replace(',','.').toDouble(&b):0;if(a&&b&&isfinite(t)&&isfinite(temp)&&t>=0)c.chart->points.emplace_back(t,temp);}
        c.chart->update();
    }
    // Перед проверкой переносим значения из элементов формы в описание границы.
    bool collect(){
        using namespace std;
        if(builtin())return true;
        auto candidate=draft_;bool valid=true;
        for(size_t i=0;i<controls_.size();++i){auto& c=controls_[i];auto& b=candidate[i];b.type=c.type->currentData().toString().toStdString();b.interpolation=c.interpolation->currentData().toString().toStdString();b.jumps=c.jumps->currentData().toString().toStdString();b.after_last=c.after->currentData().toString().toStdString();b.source=c.source->text().toStdString();
            auto number=[&](QString text)->optional<double>{text=text.trimmed();if(text.isEmpty())return {};bool ok=false;double x=text.replace(',','.').toDouble(&ok);if(!ok||!isfinite(x)){if(valid){tabs_->setCurrentIndex(int(i));status_->setText(c.title+": введите конечные числа с десятичной точкой. Ввод оставлен в таблице.");}valid=false;return {};}return x;};
            b.transfer=number(c.transfer->text());b.points.clear();for(int row=0;row<c.table->rowCount();++row){auto x=c.table->item(row,0),y=c.table->item(row,1);b.points.push_back({number(x?x->text():QString()),number(y?y->text():QString())});}
        }
        if(!valid)return false;
        auto issues=lockingvalve::validate_boundaries(candidate,false);if(!issues.empty()){showIssues(issues);return false;}draft_=std::move(candidate);return true;
    }
    void showIssues(const std::vector<lockingvalve::Problem>& issues){
        using namespace std;
        QString message;for(auto& issue:issues){QString label;for(size_t i=0;i<draft_.size();++i)if(issue.field.rfind("boundaries."+draft_[i].region,0)==0)label=tabs_->tabText(int(i));
            auto start=issue.field.find('['),end=issue.field.find(']');if(start!=string::npos&&end>start)label+=", строка "+QString::number(stoi(issue.field.substr(start+1,end-start-1))+1);
            message+=label+": "+QString::fromStdString(issue.message)+"\n";}status_->setText(message.trimmed());
        for(size_t i=0;i<draft_.size();++i)if(issues[0].field.rfind("boundaries."+draft_[i].region,0)==0){tabs_->setCurrentIndex(int(i));if(i<controls_.size() && issues[0].field.find(".source")!=string::npos)findChild<QPushButton*>("boundary."+QString::fromStdString(draft_[i].region)+".advanced")->setChecked(true);break;}
    }
public:
    explicit BoundaryEditor(const lockingvalve::HeatingMode& mode,QWidget* parent=nullptr,bool fem=false,bool controlled=false):QDialog(parent),draft_(mode.boundaries){
        setObjectName("boundaryEditor");setWindowTitle("Границы и временные точки · "+QString::fromStdString(mode.name));setMinimumSize(680,420);resize(QSize(850,760).boundedTo(screen()->availableSize()-QSize(40,64)));
        auto layout=new QVBoxLayout(this);layout->setContentsMargins(24,24,24,24);layout->setSpacing(14);
        auto all=lockingvalve::new_boundaries();for(auto& boundary:all)for(auto& saved:draft_)if(saved.region==boundary.region)boundary=saved;draft_=std::move(all);
        if(fem){
            preset_=new QComboBox;
            preset_->setObjectName("steamPreset");
            preset_->setAccessibleName("Шаблон температуры пара");
            preset_->addItems({"НИР · температура пара по IAPWS-IF97 и графику","Равномерный нагрев · 120 → 497 °C","Нагрев с выдержкой · 300 °C в течение 30 мин","Свой профиль"});
            preset_->setCurrentIndex(mode.boundaries.empty()?0:3);
            if(controlled){
                if(auto model=qobject_cast<QStandardItemModel*>(preset_->model()))model->item(0)->setEnabled(false);
            }
            layout->addWidget(preset_);
            auto& inner=draft_.front();
            inner.type="convection";
            inner.transfer=mode.transfer;
            for(size_t i=1;i<draft_.size();++i){
                draft_[i].type="insulated";
                draft_[i].source="Теплоизоляция по НИР";
            }
        }
        tabs_=new QTabWidget;tabs_->setObjectName("boundaryTabs");layout->addWidget(tabs_,1);
        const QStringList titles={"Внутренняя стенка","Наружная стенка","Торец z = 0","Торец z = L"};
        tabs_->setTabBarAutoHide(true);
        for(int i=0;i<(fem?1:4);++i){
            auto& boundary=draft_[i];auto key="boundary."+QString::fromStdString(boundary.region)+".";Controls c;c.title=titles[i];auto page=new QWidget;auto column=new QVBoxLayout(page);column->setContentsMargins(16,16,16,16);column->setSpacing(12);
            auto grid=new QGridLayout;auto add=[&](int row,int col,const QString& label,QWidget* widget){auto group=new QVBoxLayout;group->addWidget(new QLabel(label));group->addWidget(widget);grid->addLayout(group,row,col);};
            c.type=choice(key+"type",{{"Не задано","unspecified"},{"Конвекция","convection"},{"Заданная температура стенки","temperature"},{"Теплоизоляция","insulated"}},boundary.type);add(0,0,"Тип условия",c.type);
            c.transfer=new QLineEdit;c.transfer->setObjectName(key+"transfer");c.transfer->setText(boundary.transfer?QString::number(*boundary.transfer,'g',15):QString());add(0,1,controlled?"α режима, Вт/(м²·К)":fem?"α после 1800 с, Вт/(м²·К)":"α, Вт/(м²·К), для конвекции",c.transfer);
            if(fem){c.type->setEnabled(false);c.transfer->setReadOnly(true);}
            c.interpolation=choice(key+"interpolation",{{"Не выбрана","unspecified"},{"Линейная","linear"},{"Ступенчатая, предыдущее значение","previous"}},boundary.interpolation);add(1,0,"Между временными точками",c.interpolation);
            c.jumps=choice(key+"jumps",{{"Не задано","unspecified"},{"Скачки недопустимы","reject"},{"Значение в точке после скачка","right_continuous"}},boundary.jumps);add(1,1,"Обработка скачков",c.jumps);
            c.after=choice(key+"after_last",{{"Не задано","unspecified"},{"Сохранять последнее значение","hold"},{"Завершить профиль","stop"}},boundary.after_last);add(2,0,"После последней точки",c.after);
            auto more=new QPushButton("Дополнительные настройки");
            more->setObjectName(key+"advanced");more->setCheckable(true);
            grid->addWidget(more,2,1,Qt::AlignBottom);
            column->addLayout(grid);
            auto sources=new QComboBox;sources->setEditable(true);
            sources->addItems({"Задано пользователем","Учебный пример","Данные эксперимента"});
            sources->setEditText(QString::fromStdString(boundary.source));
            sources->setMinimumHeight(36);
            c.source=sources->lineEdit();c.source->setObjectName(key+"source");
            sources->setAccessibleName("Источник данных");
            auto sourceLabel=new QLabel("Источник данных");sourceLabel->setBuddy(sources);
            column->addWidget(sourceLabel);column->addWidget(sources);
            sourceLabel->hide();sources->hide();
            connect(more,&QPushButton::toggled,sourceLabel,&QWidget::setVisible);
            connect(more,&QPushButton::toggled,sources,&QWidget::setVisible);
            auto note=new QLabel("Время – с; температура – °C. Для конвекции это температура среды, для заданной температуры – температура стенки. Для теплоизоляции профиль не заполняется.");note->setWordWrap(true);column->addWidget(note);
            c.table=new QTableWidget(int(boundary.points.size()),2);c.table->setObjectName(key+"points");c.table->setHorizontalHeaderLabels({"Время, с","Температура, °C"});c.table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);c.table->setMinimumHeight(140);c.table->setMaximumHeight(190);c.table->setSelectionBehavior(QAbstractItemView::SelectRows);
            for(int row=0;row<int(boundary.points.size());++row){auto& point=boundary.points[row];c.table->setItem(row,0,new QTableWidgetItem(point.time_s?QString::number(*point.time_s,'g',15):QString()));c.table->setItem(row,1,new QTableWidgetItem(point.temperature_c?QString::number(*point.temperature_c,'g',15):QString()));}column->addWidget(c.table);
            auto actions=new QHBoxLayout;auto plus=new QPushButton("Добавить точку");plus->setObjectName(key+"add");actions->addWidget(plus);connect(plus,&QPushButton::clicked,this,[table=c.table]{int row=table->rowCount();table->insertRow(row);table->setCurrentCell(row,0);});
            auto remove=new QPushButton("Удалить точку");actions->addWidget(remove);connect(remove,&QPushButton::clicked,this,[this,i,table=c.table]{if(table->currentRow()>=0){table->removeRow(table->currentRow());chart(i);}});actions->addStretch();auto buttonsRow=new QWidget;
            actions->setContentsMargins(0,0,0,0);buttonsRow->setLayout(actions);column->addWidget(buttonsRow);
            if(!i){tableActions_=buttonsRow;note_=note;}
            c.chart=new BoundaryChart;c.chart->region=c.title;column->addWidget(c.chart);column->addStretch();controls_.push_back(c);auto scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setWidget(page);scroll->setFrameShape(QFrame::NoFrame);tabs_->addTab(scroll,titles[i]);
            connect(c.table,&QTableWidget::cellChanged,this,[this,i]{chart(i);});connect(c.interpolation,&QComboBox::currentIndexChanged,this,[this,i]{chart(i);});chart(i);
        }
        if(fem){
            auto& c=controls_.front();
            applyPreset(preset_->currentIndex());
            connect(preset_,&QComboBox::currentIndexChanged,this,[this](int index){
                if(index==3){
                    controls_.front().source->setText("Задано пользователем");
                    chart(0);
                }
                applyPreset(index);
                status_->setText(index==0?"Действует точный график НИР.":"Коэффициент теплоотдачи берется из выбранного режима.");
            });
            connect(c.table,&QTableWidget::cellChanged,this,[this]{custom();});
            connect(c.table->model(),&QAbstractItemModel::rowsRemoved,this,[this]{if(!controls_[0].table->signalsBlocked())custom();});
            for(auto combo:{c.interpolation,c.jumps,c.after})
                connect(combo,&QComboBox::currentIndexChanged,this,[this]{custom();});
        }
        status_=new QLabel(fem?"Изменения вступят в силу после применения профиля.":"Неполное описание не получает статус готового задания.");status_->setObjectName("boundaryStatus");status_->setWordWrap(true);auto messages=new QScrollArea;messages->setWidgetResizable(true);messages->setWidget(status_);messages->setMinimumHeight(55);messages->setMaximumHeight(110);layout->addWidget(messages);
        auto buttons=new QHBoxLayout;auto check=new QPushButton("Проверить полноту");check->setObjectName("checkBoundaries");buttons->addWidget(check);connect(check,&QPushButton::clicked,this,[this]{if(!collect())return;if(builtin()){status_->setText("Встроенный график НИР готов к расчету.");return;}auto issues=lockingvalve::validate_boundaries(draft_,true);if(issues.empty())status_->setText("Структура условий заполнена. Проверьте длительность профиля перед запуском.");else showIssues(issues);});buttons->addStretch();
        auto cancel=new QPushButton("Отмена");buttons->addWidget(cancel);connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
        auto save=new QPushButton("Сохранить черновик");if(fem)save->setText("Применить профиль");save->setObjectName("saveBoundaries");save->setProperty("primary",true);buttons->addWidget(save);connect(save,&QPushButton::clicked,this,[this,fem]{
            if(!collect())return;
            if(builtin()){draft_.clear();accept();return;}
            if(fem){
                auto issues=lockingvalve::validate_boundaries(draft_,true);
                if(!issues.empty()){showIssues(issues);return;}
            }
            accept();
        });layout->addLayout(buttons);
    }
    const std::vector<lockingvalve::BoundaryCondition>& boundaries()const{return draft_;}
};
