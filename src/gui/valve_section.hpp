// Рисует продольный разрез клапана. Зеркально отображает расчётную область по обе стороны оси и
// наносит температуры только на стенку.

#pragma once
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>

// Продольный разрез. Температуры показаны только на двух зеркальных копиях сетки в координатах r и z.
inline void drawValveSection(QPainter& p,QRectF area,const QImage& field,
                             double inner,double outer,double length){
    using namespace std;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if(field.isNull()){inner=112.5;outer=159.8;length=189.2;}
    const double scale=min(area.width()/(outer*3.8),area.height()/(length+outer*1.68));
    const double R=outer*scale,r=inner*scale,h=length*scale;
    p.translate(area.center().x(),area.center().y()+.51*R);
    const QColor edge("#516884");
    auto metal=[&](QRectF box,bool vertical=false){
        QLinearGradient g(box.topLeft(),vertical?box.topRight():box.bottomLeft());
        g.setColorAt(0,QColor("#899fb7"));g.setColorAt(.27,QColor("#edf3fa"));
        g.setColorAt(.58,QColor("#c1cede"));g.setColorAt(1,QColor("#8296ad"));
        p.setPen(QPen(edge,1));p.setBrush(g);p.drawRoundedRect(box,2,2);
    };
    auto flange=[&](double y,double w){
        metal({-w,y-.06*R,2*w,.12*R});
        for(double x:{-.88,-.65,.65,.88}){
            metal({w*x-.038*R,y-.105*R,.076*R,.045*R},true);
            metal({w*x-.038*R,y+.06*R,.076*R,.045*R},true);
        }
    };
    const double top=-h/2,bottom=h/2;
    // Входной и выходной патрубки за пределами расчётной стенки оставляем без температурной окраски.
    // Один и тот же контур патрубка рисуем дважды, меняя направление горизонтальной оси.
    for(int side:{-1,1}){
        p.save();p.scale(side,1);
        metal({R*.55,-.17*h,1.04*R,.34*h});
        metal({1.5*R,-.25*h,.105*R,.5*h},true);
        for(double y:{-.21,.21})metal({1.605*R,y*h-.03*R,.05*R,.06*R});
        p.fillRect(QRectF(.56*R,-.105*h,1.045*R,.21*h),QColor("#dcebf7"));
        p.restore();
    }
    p.setPen(QPen(edge,1));p.setBrush(QColor("#deebf6"));
    p.drawRect(QRectF(-r,top,2*r,h));
    metal({-.76*R,bottom,.76*R*2,.19*R});
    flange(bottom+.055*R,.94*R);
    metal({-.54*R,top-.29*R,1.08*R,.25*R},true);
    flange(top-.055*R,.99*R);
    // Привод, стойка и шпиндель.
    for(int side:{-1,1})metal({(side*.36-.046)*R,top-.85*R,.092*R,.57*R},true);
    metal({-.052*R,top-.94*R,.104*R,.94*R+h*.49},true);
    metal({-.24*R,top-.36*R,.48*R,.12*R});
    metal({-.53*R,top-1.11*R,1.06*R,.29*R},true);
    flange(top-.83*R,.57*R);
    metal({-.32*R,top-1.19*R,.64*R,.08*R});
    metal({-.14*R,top-.61*R,.28*R,.1*R});
    QPainterPath disc;
    disc.moveTo(-.17*r,-.16*h);disc.lineTo(.17*r,-.16*h);
    disc.cubicTo(.2*r,-.04*h,.68*r,-.08*h,.72*r,.05*h);
    disc.lineTo(.64*r,.1*h);disc.lineTo(-.64*r,.1*h);disc.lineTo(-.72*r,.05*h);
    disc.cubicTo(-.68*r,-.08*h,-.2*r,-.04*h,-.17*r,-.16*h);
    QLinearGradient steel(-r,0,r,0);steel.setColorAt(0,edge);steel.setColorAt(.4,QColor("#eaf1f7"));steel.setColorAt(1,edge);
    p.setBrush(steel);p.setPen(edge);p.drawPath(disc);
    for(int side:{-1,1}){
        p.save();p.scale(side,1);
        metal({.55*r,.19*h,.45*r,.12*h});
        p.translate(R,bottom);p.rotate(-90);p.scale(1,-1);
        if(field.isNull())metal({0,0,h,R-r});
        else p.drawImage(QRectF(0,0,h,R-r),field);
        p.restore();
    }
    p.restore();
}
