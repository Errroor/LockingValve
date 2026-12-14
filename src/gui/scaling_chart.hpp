// Строит графики ускорения и эффективности по измеренным временам для разного числа процессов MPI.

#pragma once
#include <QWidget>
#include <QPainter>
#include <map>

class ScalingChart final:public QWidget {
public:
    // Ключ задаёт число процессов, значение показывает измеренное ускорение.
    std::map<int,double> speedups;
    explicit ScalingChart(QWidget* parent=nullptr):QWidget(parent){setMinimumHeight(190);}
    void paintEvent(QPaintEvent*)override{
        using namespace std;
        QPainter p(this);p.fillRect(rect(),Qt::white);p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QColor("#526074"));
        if(speedups.empty()){p.drawText(rect(),Qt::AlignCenter,"Графики S и E появятся после сравнения реальных запусков");return;}
        for(int chart=0;chart<2;++chart){
            QRectF box(chart*width()/2.+45,35,width()/2.-95,height()-75);
            p.setPen(QColor("#cbd5e1"));p.drawRect(box);
            p.setPen(QColor("#526074"));p.drawText(int(box.left()),22,chart==0?"Ускорение S = T1 / Tp":"Эффективность E = S / p");
            double maximum=1;for(auto [processes,speedup]:speedups)maximum=max(maximum,chart==0?speedup:speedup/processes);
            int maxProcesses=max(2,speedups.rbegin()->first);QPolygonF line;
            for(auto [processes,speedup]:speedups){double value=chart==0?speedup:speedup/processes;QPointF point(box.left()+(processes-1.)/(maxProcesses-1)*box.width(),box.bottom()-value/maximum*box.height());line<<point;
                p.setPen(QColor("#526074"));p.drawText(QRectF(point.x()-33,point.y()<box.top()+20?point.y()+4:point.y()-24,66,21),Qt::AlignCenter,QString::number(value,'g',3));p.drawText(int(point.x()-4),int(box.bottom()+19),QString::number(processes));}
            p.setPen(QPen(QColor(chart==0?"#4169df":"#16847a"),2));p.drawPolyline(line);for(const auto& point:line)p.drawEllipse(point,3,3);
            p.setPen(QColor("#526074"));p.drawText(int(box.left()-25),int(box.bottom()),"0");p.drawText(int(box.left()-30),int(box.top()+6),QString::number(maximum,'g',3));p.drawText(int(box.center().x()),height()-7,"p");
        }
    }
};
