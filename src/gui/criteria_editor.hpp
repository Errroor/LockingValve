#pragma once
#include "lockingvalve/project.hpp"
#include <QComboBox>
#include <QDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>
#include <cmath>

class CriteriaEditor final:public QDialog {
    struct Controls{QComboBox *region,*interval,*equality;QLineEdit *start,*end,*source;QLabel* completeness;};
    lockingvalve::EvaluationRules draft_;
    lockingvalve::PackageSettings settings_;
    std::vector<Controls> controls_;
    QComboBox *targetRegion_,*targetRule_;
    QLineEdit* targetSource_;
    QLabel *targetCompleteness_,*status_;
    QTabWidget* tabs_;
    const QStringList titles_={"Температура металла","Перепад температуры","Скорость нагрева"};
    static QComboBox* choice(const QString& key,std::initializer_list<std::pair<const char*,const char*>> options,const std::string& value){auto c=new QComboBox;c->setObjectName(key);for(auto [label,data]:options)c->addItem(QString::fromUtf8(label),QString::fromUtf8(data));c->setCurrentIndex(c->findData(QString::fromStdString(value)));return c;}
    static QComboBox* region(const QString& key,const std::string& value){return choice(key,{{"Не выбрана","unspecified"},{"Вся модель","whole_model"},{"Внутренняя стенка","inner_wall"},{"Наружная стенка","outer_wall"},{"Торец z = 0","z_min"},{"Торец z = L","z_max"},{"Середина стенки (цель МКЭ)","center_wall"}},value);}
    bool collect(){
        auto candidate=draft_;bool valid=true;
        for(size_t i=0;i<controls_.size();++i){auto& c=controls_[i];auto& d=candidate.criteria[i];d.region=c.region->currentData().toString().toStdString();d.interval=c.interval->currentData().toString().toStdString();d.equality=c.equality->currentData().toString().toStdString();d.source=c.source->text().toStdString();
            auto number=[&](QLineEdit* field)->std::optional<double>{auto text=field->text().trimmed();if(text.isEmpty())return {};bool ok=false;double value=QLocale::c().toDouble(text,&ok);if(!ok||!std::isfinite(value)){if(valid){tabs_->setCurrentIndex(int(i));status_->setText("Время задаётся конечным числом в секундах. Ввод оставлен в форме.");}valid=false;return {};}return value;};d.start_s=number(c.start);d.end_s=number(c.end);
        }
        candidate.target={targetRegion_->currentData().toString().toStdString(),targetRule_->currentData().toString().toStdString(),targetSource_->text().toStdString()};if(!valid)return false;
        auto issues=lockingvalve::validate_evaluation(candidate,settings_,false);if(!issues.empty()){showIssues(issues);return false;}draft_=std::move(candidate);return true;
    }
    void showIssues(const std::vector<lockingvalve::Problem>& issues){
        QString message;for(auto& issue:issues){QString name="Цель";for(int i=0;i<3;++i)if((issue.field.rfind("criteria."+draft_.criteria[i].quantity,0)==0))name=titles_[i];message+=name+": "+QString::fromStdString(issue.message)+"\n";}status_->setText(message.trimmed());
    }
    void completeness(){auto issues=lockingvalve::validate_evaluation(draft_,settings_,true);for(int i=0;i<3;++i){bool missing=false;for(auto& issue:issues)missing|=(issue.field.rfind("criteria."+draft_.criteria[i].quantity,0)==0);controls_[i].completeness->setText(missing?"Критерий заполнен не полностью":"Критерий заполнен");}bool missing=false;for(auto& issue:issues)missing|=(issue.field.rfind("target",0)==0);targetCompleteness_->setText(missing?"Описание цели неполное":"Описание цели заполнено");}
public:
    CriteriaEditor(const lockingvalve::EvaluationRules& rules,const lockingvalve::PackageSettings& settings,QWidget* parent=nullptr):QDialog(parent),settings_(settings){
        draft_=lockingvalve::new_evaluation();for(auto& c:draft_.criteria)for(auto& old:rules.criteria)if(c.quantity==old.quantity)c=old;draft_.target=rules.target;
        setObjectName("criteriaEditor");setWindowTitle("Область и источники критериев");resize(820,690);setMinimumSize(700,580);auto layout=new QVBoxLayout(this);layout->setContentsMargins(24,24,24,24);layout->setSpacing(14);
        auto intro=new QLabel("Значения пределов и цели редактируются в основной форме. Здесь задаются источники и правила их применения. Неполный набор сохраняется как черновик. Границы интервала проверки должны совпадать с сохранёнными моментами расчёта. Для скорости проверяются разности с обеими отметками внутри интервала.");intro->setWordWrap(true);layout->addWidget(intro);tabs_=new QTabWidget;layout->addWidget(tabs_,1);
        for(int i=0;i<3;++i){auto& criterion=draft_.criteria[i];auto key="criterion."+QString::fromStdString(criterion.quantity)+".";auto page=new QWidget;auto form=new QFormLayout(page);form->setContentsMargins(20,20,20,20);form->setSpacing(16);Controls c;
            auto limit=i==0?settings.max_c:i==1?settings.max_delta_c:settings.max_rate_c_min;form->addRow("Предел",new QLabel((limit?QString::number(*limit,'g',12):"Не задан")+(i==2?" °C/мин":" °C")));
            c.region=region(key+"region",criterion.region);form->addRow("Область проверки",c.region);
            c.interval=choice(key+"interval",{{"Не выбран","unspecified"},{"Весь прогрев","all"},{"Заданный интервал","range"}},criterion.interval);form->addRow("Временной интервал",c.interval);
            c.start=new QLineEdit(criterion.start_s?QString::number(*criterion.start_s,'g',15):QString());c.start->setObjectName(key+"start_s");form->addRow("Начало, с",c.start);
            c.end=new QLineEdit(criterion.end_s?QString::number(*criterion.end_s,'g',15):QString());c.end->setObjectName(key+"end_s");form->addRow("Конец, с",c.end);
            c.equality=choice(key+"equality",{{"Не задано","unspecified"},{"Равенство допустимо","allow"},{"Равенство считается нарушением","violation"}},criterion.equality);form->addRow("При равенстве пределу",c.equality);
            c.source=new QLineEdit(QString::fromStdString(criterion.source));c.source->setObjectName(key+"source");form->addRow("Источник предела",c.source);c.completeness=new QLabel;c.completeness->setObjectName(key+"completeness");form->addRow(c.completeness);controls_.push_back(c);
            auto scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setWidget(page);scroll->setFrameShape(QFrame::NoFrame);tabs_->addTab(scroll,titles_[i]);
        }
        auto goal=new QWidget;auto form=new QFormLayout(goal);form->setContentsMargins(20,20,20,20);form->setSpacing(16);
        auto number=[](std::optional<double> n){return n?QString::number(*n,'g',12):QString("Не задано");};form->addRow("Целевая температура",new QLabel(number(settings.target_c)+" °C"));form->addRow("Допуск",new QLabel(number(settings.tolerance_c)+" °C"));form->addRow("Предельная длительность",new QLabel(number(settings.max_duration_s)+" с"));
        targetRegion_=region("target.region",draft_.target.region);form->addRow("Область цели",targetRegion_);targetRule_=choice("target.rule",{{"Не задано","unspecified"},{"Минимальная температура в пределах допуска цели","minimum_within_tolerance"},{"Средняя температура в пределах допуска цели","mean_within_tolerance"},{"Первое пересечение температуры середины стенки (МКЭ)","first_crossing"}},draft_.target.rule);form->addRow("Правило достижения",targetRule_);if(draft_.target.region=="center_wall"){targetRegion_->setEnabled(false);targetRule_->setEnabled(false);targetRule_->setToolTip("Цель модели НИР: первое пересечение температуры середины стенки");}
        targetSource_=new QLineEdit(QString::fromStdString(draft_.target.source));targetSource_->setObjectName("target.source");form->addRow("Источник цели",targetSource_);targetCompleteness_=new QLabel;form->addRow(targetCompleteness_);auto scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setWidget(goal);scroll->setFrameShape(QFrame::NoFrame);tabs_->addTab(scroll,"Цель прогрева");
        status_=new QLabel("Проверка полноты не является положительной инженерной оценкой.");status_->setObjectName("criteriaStatus");status_->setWordWrap(true);auto messages=new QScrollArea;messages->setWidgetResizable(true);messages->setWidget(status_);messages->setMinimumHeight(55);messages->setMaximumHeight(100);layout->addWidget(messages);
        auto row=new QHBoxLayout;auto check=new QPushButton("Проверить полноту");check->setObjectName("checkCriteria");row->addWidget(check);connect(check,&QPushButton::clicked,this,[this]{if(!collect())return;completeness();auto issues=lockingvalve::validate_evaluation(draft_,settings_,true);if(issues.empty())status_->setText("Структура заполнена. Предметные правила и пределы требуют инженерного согласования.");else showIssues(issues);});row->addStretch();
        auto cancel=new QPushButton("Отмена");row->addWidget(cancel);connect(cancel,&QPushButton::clicked,this,&QDialog::reject);auto save=new QPushButton("Сохранить черновик");save->setObjectName("saveCriteria");save->setProperty("primary",true);row->addWidget(save);connect(save,&QPushButton::clicked,this,[this]{if(collect())accept();});layout->addLayout(row);completeness();
    }
    const lockingvalve::EvaluationRules& rules()const{return draft_;}
};
