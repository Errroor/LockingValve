#pragma once
#include "lockingvalve/project.hpp"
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
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.fillRect(rect(),QColor("#f8fafc"));p.setPen(QColor("#657286"));
        p.drawText(14,22,region+" · T, °C");p.drawText(width()-50,height()-10,"t, с");
        QRectF plot(55,40,width()-85,height()-75);p.setPen(QColor("#d9e0e9"));p.drawLine(plot.bottomLeft(),plot.bottomRight());p.drawLine(plot.bottomLeft(),plot.topLeft());
        if(points.empty()){p.setPen(QColor("#8993a3"));p.drawText(plot,Qt::AlignCenter,"Добавьте временные точки");return;}
        double scaleT=1,scaleX=1;for(auto point:points){scaleT=std::max(scaleT,std::abs(point.y()));scaleX=std::max(scaleX,std::abs(point.x()));}
        double low=points[0].y()/scaleT,high=low;for(auto point:points){low=std::min(low,point.y()/scaleT);high=std::max(high,point.y()/scaleT);}if(high==low){low-=.1;high+=.1;}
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
    static QComboBox* choice(const QString& key,std::initializer_list<std::pair<const char*,const char*>> options,const std::string& value){
        auto combo=new QComboBox;combo->setObjectName(key);for(auto [caption,data]:options)combo->addItem(QString::fromUtf8(caption),QString::fromUtf8(data));combo->setCurrentIndex(combo->findData(QString::fromStdString(value)));return combo;
    }
    void chart(int index){
        auto& c=controls_[index];c.chart->points.clear();c.chart->interpolation=c.interpolation->currentData().toString();
        for(int row=0;row<c.table->rowCount();++row){bool a=false,b=false;auto x=c.table->item(row,0),y=c.table->item(row,1);double t=x?QLocale::c().toDouble(x->text(),&a):0,temp=y?QLocale::c().toDouble(y->text(),&b):0;if(a&&b&&std::isfinite(t)&&std::isfinite(temp)&&t>=0)c.chart->points.emplace_back(t,temp);}
        c.chart->update();
    }
    bool collect(){
        auto candidate=draft_;bool valid=true;
        for(size_t i=0;i<controls_.size();++i){auto& c=controls_[i];auto& b=candidate[i];b.type=c.type->currentData().toString().toStdString();b.interpolation=c.interpolation->currentData().toString().toStdString();b.jumps=c.jumps->currentData().toString().toStdString();b.after_last=c.after->currentData().toString().toStdString();b.source=c.source->text().toStdString();
            auto number=[&](QString text)->std::optional<double>{text=text.trimmed();if(text.isEmpty())return {};bool ok=false;double x=QLocale::c().toDouble(text,&ok);if(!ok||!std::isfinite(x)){if(valid){tabs_->setCurrentIndex(int(i));status_->setText(c.title+": введите конечные числа с десятичной точкой. Ввод оставлен в таблице.");}valid=false;return {};}return x;};
            b.transfer=number(c.transfer->text());b.points.clear();for(int row=0;row<c.table->rowCount();++row){auto x=c.table->item(row,0),y=c.table->item(row,1);b.points.push_back({number(x?x->text():QString()),number(y?y->text():QString())});}
        }
        if(!valid)return false;
        auto issues=lockingvalve::validate_boundaries(candidate,false);if(!issues.empty()){showIssues(issues);return false;}draft_=std::move(candidate);return true;
    }
    void showIssues(const std::vector<lockingvalve::Problem>& issues){
        QString message;for(auto& issue:issues){QString label;for(size_t i=0;i<draft_.size();++i)if(issue.field.rfind("boundaries."+draft_[i].region,0)==0)label=controls_[i].title;
            auto start=issue.field.find('['),end=issue.field.find(']');if(start!=std::string::npos&&end>start)label+=", строка "+QString::number(std::stoi(issue.field.substr(start+1,end-start-1))+1);
            message+=label+": "+QString::fromStdString(issue.message)+"\n";}status_->setText(message.trimmed());
        for(size_t i=0;i<draft_.size();++i)if(issues[0].field.rfind("boundaries."+draft_[i].region,0)==0){tabs_->setCurrentIndex(int(i));break;}
    }
public:
    explicit BoundaryEditor(const lockingvalve::HeatingMode& mode,QWidget* parent=nullptr):QDialog(parent),draft_(mode.boundaries){
        setObjectName("boundaryEditor");setWindowTitle("Границы и временные точки · "+QString::fromStdString(mode.name));resize(880,830);setMinimumSize(760,700);
        auto layout=new QVBoxLayout(this);layout->setContentsMargins(24,24,24,24);layout->setSpacing(14);
        auto intro=new QLabel("Условия задаются отдельно для каждой границы. Пустые значения сохраняются как черновик.\nВыбор в этом окне не подтверждает физическую постановку модели.");intro->setWordWrap(true);layout->addWidget(intro);
        auto all=lockingvalve::new_boundaries();for(auto& boundary:all)for(auto& saved:draft_)if(saved.region==boundary.region)boundary=saved;draft_=std::move(all);
        tabs_=new QTabWidget;tabs_->setObjectName("boundaryTabs");layout->addWidget(tabs_,1);
        const QStringList titles={"Внутренняя стенка","Наружная стенка","Торец z = 0","Торец z = L"};
        for(int i=0;i<4;++i){auto& boundary=draft_[i];auto key="boundary."+QString::fromStdString(boundary.region)+".";Controls c;c.title=titles[i];auto page=new QWidget;auto column=new QVBoxLayout(page);column->setContentsMargins(16,16,16,16);column->setSpacing(12);
            auto grid=new QGridLayout;auto add=[&](int row,int col,const QString& label,QWidget* widget){auto group=new QVBoxLayout;group->addWidget(new QLabel(label));group->addWidget(widget);grid->addLayout(group,row,col);};
            c.type=choice(key+"type",{{"Не задано","unspecified"},{"Конвекция","convection"},{"Заданная температура стенки","temperature"},{"Теплоизоляция","insulated"}},boundary.type);add(0,0,"Тип условия",c.type);
            c.transfer=new QLineEdit;c.transfer->setObjectName(key+"transfer");c.transfer->setText(boundary.transfer?QString::number(*boundary.transfer,'g',15):QString());add(0,1,"α, Вт/(м²·К), для конвекции",c.transfer);
            c.interpolation=choice(key+"interpolation",{{"Не выбрана","unspecified"},{"Линейная","linear"},{"Ступенчатая, предыдущее значение","previous"}},boundary.interpolation);add(1,0,"Между временными точками",c.interpolation);
            c.jumps=choice(key+"jumps",{{"Не задано","unspecified"},{"Скачки недопустимы","reject"},{"Значение в точке после скачка","right_continuous"}},boundary.jumps);add(1,1,"Обработка скачков",c.jumps);
            c.after=choice(key+"after_last",{{"Не задано","unspecified"},{"Сохранять последнее значение","hold"},{"Завершить профиль","stop"}},boundary.after_last);add(2,0,"После последней точки",c.after);
            c.source=new QLineEdit(QString::fromStdString(boundary.source));c.source->setObjectName(key+"source");add(2,1,"Источник условия",c.source);column->addLayout(grid);
            auto note=new QLabel("Время – с; температура – °C. Для конвекции это температура среды, для заданной температуры – температура стенки. Для теплоизоляции профиль не заполняется.");note->setWordWrap(true);column->addWidget(note);
            c.table=new QTableWidget(int(boundary.points.size()),2);c.table->setObjectName(key+"points");c.table->setHorizontalHeaderLabels({"Время, с","Температура, °C"});c.table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);c.table->setMinimumHeight(140);c.table->setMaximumHeight(190);c.table->setSelectionBehavior(QAbstractItemView::SelectRows);
            for(int row=0;row<int(boundary.points.size());++row){auto& point=boundary.points[row];c.table->setItem(row,0,new QTableWidgetItem(point.time_s?QString::number(*point.time_s,'g',15):QString()));c.table->setItem(row,1,new QTableWidgetItem(point.temperature_c?QString::number(*point.temperature_c,'g',15):QString()));}column->addWidget(c.table);
            auto actions=new QHBoxLayout;auto plus=new QPushButton("Добавить точку");plus->setObjectName(key+"add");actions->addWidget(plus);connect(plus,&QPushButton::clicked,this,[table=c.table]{int row=table->rowCount();table->insertRow(row);table->setCurrentCell(row,0);});
            auto remove=new QPushButton("Удалить точку");actions->addWidget(remove);connect(remove,&QPushButton::clicked,this,[this,i,table=c.table]{if(table->currentRow()>=0){table->removeRow(table->currentRow());chart(i);}});actions->addStretch();column->addLayout(actions);
            c.chart=new BoundaryChart;c.chart->region=c.title;column->addWidget(c.chart);column->addStretch();controls_.push_back(c);auto scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setWidget(page);scroll->setFrameShape(QFrame::NoFrame);tabs_->addTab(scroll,titles[i]);
            connect(c.table,&QTableWidget::cellChanged,this,[this,i]{chart(i);});connect(c.interpolation,&QComboBox::currentIndexChanged,this,[this,i]{chart(i);});chart(i);
        }
        status_=new QLabel("Неполное описание не получает статус готового задания.");status_->setObjectName("boundaryStatus");status_->setWordWrap(true);auto messages=new QScrollArea;messages->setWidgetResizable(true);messages->setWidget(status_);messages->setMinimumHeight(55);messages->setMaximumHeight(110);layout->addWidget(messages);
        auto buttons=new QHBoxLayout;auto check=new QPushButton("Проверить полноту");check->setObjectName("checkBoundaries");buttons->addWidget(check);connect(check,&QPushButton::clicked,this,[this]{if(!collect())return;auto issues=lockingvalve::validate_boundaries(draft_,true);if(issues.empty())status_->setText("Структура условий заполнена. Постановка #18 ещё не утверждена; запуск недоступен.");else showIssues(issues);});buttons->addStretch();
        auto cancel=new QPushButton("Отмена");buttons->addWidget(cancel);connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
        auto save=new QPushButton("Сохранить черновик");save->setObjectName("saveBoundaries");save->setProperty("primary",true);buttons->addWidget(save);connect(save,&QPushButton::clicked,this,[this]{if(collect())accept();});layout->addLayout(buttons);
    }
    const std::vector<lockingvalve::BoundaryCondition>& boundaries()const{return draft_;}
};
