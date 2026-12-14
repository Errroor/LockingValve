// Рисует расчётное сечение учебной модели МКЭ по заданным радиусам и длине. Для второго профиля
// показывает наружный выступ.

#pragma once
#include <QWidget>
#include <QPainter>
#include <functional>

class NirGeometryView final:public QWidget {
public:
    std::function<std::array<double,5>()> dimensions;
    bool flange=false;
    explicit NirGeometryView(QWidget* parent=nullptr):QWidget(parent){setMinimumHeight(190);}
    // Размеры модели переводим в экранные координаты только для отрисовки.
    void paintEvent(QPaintEvent*)override{
        using namespace std;
        QPainter p(this);p.fillRect(rect(),QColor("#f8fafc"));p.setPen(QColor("#526074"));
        if(!dimensions)return;auto v=dimensions();double ri=v[0],ro=v[1],h=v[2],lip=flange?v[3]:0;
        if(!(ri>0&&ro>ri&&h>0&&lip>=0)){p.drawText(rect(),Qt::AlignCenter,"Задайте корректные размеры");return;}
        double scale=min((width()-80)/h,(height()-65)/(ro+lip-ri));
        auto point=[&](double z,double r){return QPointF(45+z*scale,height()-35-(r-ri)*scale);};
        QPolygonF shape;shape<<point(0,ri)<<point(h,ri)<<point(h,ro);
        if(flange)shape<<point(.65*h,ro)<<point(.65*h,ro+lip)<<point(.35*h,ro+lip)<<point(.35*h,ro);
        shape<<point(0,ro);p.setBrush(QColor("#e5edff"));p.setPen(QPen(QColor("#4169df"),2));p.drawPolygon(shape);
        p.setPen(QColor("#526074"));p.drawText(4,height()-34,QString::number(ri));p.drawText(4,42,QString::number(ro+lip));p.drawText(int(45+h*scale-20),height()-10,QString::number(h));
    }
};
