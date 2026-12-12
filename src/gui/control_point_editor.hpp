#pragma once
#include "lockingvalve/control_points.hpp"
#include <QDialog>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <cmath>

class ControlPointEditor final:public QDialog {
    const lockingvalve::Json& result_;
    std::vector<lockingvalve::ControlPoint> points_;
    QTableWidget* table_;
    QLabel* error_;
    void append(const lockingvalve::ControlPoint& point){int row=table_->rowCount();table_->insertRow(row);QString values[]={QString::fromStdString(point.name),QString::number(point.r_m*1000,'g',15),QString::number(point.z_m*1000,'g',15)};for(int i=0;i<3;++i)table_->setItem(row,i,new QTableWidgetItem(values[i]));table_->setCurrentCell(row,0);}
    void save(){try{std::vector<lockingvalve::ControlPoint> candidate;for(int row=0;row<table_->rowCount();++row){auto text=[&](int col){auto item=table_->item(row,col);return item?item->text().trimmed():QString();};auto number=[&](int col){bool ok=false;auto input=text(col);input.replace(',','.');double value=QLocale::c().toDouble(input,&ok);if(!ok||!std::isfinite(value))throw std::invalid_argument("Координаты должны быть конечными числами в мм");return value/1000.;};candidate.push_back({text(0).toStdString(),number(1),number(2)});}lockingvalve::validate_points(result_,candidate);points_=std::move(candidate);accept();}catch(const std::exception& e){error_->setText(QString::fromUtf8(e.what()));}}
public:
    const std::vector<lockingvalve::ControlPoint>& points()const{return points_;}
    ControlPointEditor(const lockingvalve::Json& result,const std::vector<lockingvalve::ControlPoint>& points,QWidget* parent=nullptr):QDialog(parent),result_(result),points_(points){
        setWindowTitle("Контрольные точки");resize(720,480);auto layout=new QVBoxLayout(this);auto& mesh=result_.at("mesh");auto note=new QLabel(QString("Координаты в мм: r от %1 до %2, z от %3 до %4. До 16 точек с разными именами.\nБерётся температура ячейки, в которую попала точка, без интерполяции. Центр ячейки указан в результатах.").arg(mesh.at("r_faces_m").front().get<double>()*1000,0,'g',8).arg(mesh.at("r_faces_m").back().get<double>()*1000,0,'g',8).arg(mesh.at("z_faces_m").front().get<double>()*1000,0,'g',8).arg(mesh.at("z_faces_m").back().get<double>()*1000,0,'g',8));if(result.at("model")==lockingvalve::fem_model)note->setText("Координаты в мм, до 16 точек. Температура вычисляется P1-интерполяцией внутри треугольника. Точки в вырезах профиля не допускаются.");note->setWordWrap(true);layout->addWidget(note);
        table_=new QTableWidget(0,3);table_->setObjectName("controlPointTable");table_->setHorizontalHeaderLabels({"Имя","r, мм","z, мм"});table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);layout->addWidget(table_);for(auto& point:points_)append(point);
        auto actions=new QHBoxLayout;auto add=new QPushButton("Добавить точку"),remove=new QPushButton("Удалить точку");add->setObjectName("addPoint");remove->setObjectName("removePoint");actions->addWidget(add);actions->addWidget(remove);actions->addStretch();layout->addLayout(actions);error_=new QLabel;error_->setObjectName("pointError");error_->setWordWrap(true);layout->addWidget(error_);auto buttons=new QHBoxLayout;buttons->addStretch();auto cancel=new QPushButton("Отмена"),ok=new QPushButton("Сохранить точки");ok->setObjectName("savePoints");buttons->addWidget(cancel);buttons->addWidget(ok);layout->addLayout(buttons);
        connect(add,&QPushButton::clicked,this,[this]{if(table_->rowCount()>=16){error_->setText("Можно выбрать не более 16 точек");return;}auto point=lockingvalve::default_points(result_)[1];point.name="T"+std::to_string(table_->rowCount()+1);append(point);});connect(remove,&QPushButton::clicked,this,[this]{if(table_->currentRow()>=0)table_->removeRow(table_->currentRow());});connect(cancel,&QPushButton::clicked,this,&QDialog::reject);connect(ok,&QPushButton::clicked,this,[this]{save();});
    }
};
