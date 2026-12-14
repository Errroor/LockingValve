// Преобразует температуры выбранного момента в цветное поле. Рисует шкалу в градусах Цельсия и
// выделяет участки превышения допустимого перепада.

#pragma once
#include "valve_section.hpp"
#include "geometry_view.hpp"
#include <QHBoxLayout>
#include "lockingvalve/solver.hpp"
#include "lockingvalve/heating_limits.hpp"
#include <QWidget>
#include <algorithm>
#include <limits>

class TemperatureCanvas final:public QWidget {
    QImage image_;
    double probe_=0;
    static QRgb heatColor(double level){
        using namespace std;
        static const auto palette=[]{
            array<QRgb,1001> colors{};
            const pair<int,QColor> stops[]={{0,"#253a99"},{60,"#188de1"},{170,"#14c5ca"},
                {380,"#65dab0"},{660,"#ffe062"},{1000,"#f49b18"}};
            for(size_t i=1;i<std::size(stops);++i){
                auto [a,c]=stops[i-1];auto [b,d]=stops[i];
                for(int j=a;j<=b;++j){
                    auto blend=[&](int x,int y){return x+(y-x)*(j-a)/(b-a);};
                    colors[j]=qRgb(blend(c.red(),d.red()),blend(c.green(),d.green()),blend(c.blue(),d.blue()));
                }
            }
            return colors;
        }();
        return palette[qRound(clamp(level,0.,1.)*1000)];
    }
    // В центрах пикселей используем линейные функции формы P1. Области без треугольников остаются прозрачными.
    // Внутри треугольника восстанавливаем поле по значениям в трёх вершинах.
    void drawTriangle(QPointF a,QPointF b,QPointF c,double ta,double tb,double tc,const std::vector<double>& threshold){
        const QPointF u=b-a,v=c-a;
        const double det=u.x()*v.y()-u.y()*v.x();
        if(det==0)return;
        const auto bounds=QPolygonF{a,b,c}.boundingRect().toAlignedRect().intersected(image_.rect());
        for(int y=bounds.top();y<=bounds.bottom();++y){
            auto row=reinterpret_cast<QRgb*>(image_.scanLine(y));
            for(int x=bounds.left();x<=bounds.right();++x){
                const double dx=x+.5-a.x(),dy=y+.5-a.y();
                const double w=(dx*v.y()-dy*v.x())/det,h=(dy*u.x()-dx*u.y())/det;
                if(w < -1e-9 || h < -1e-9 || w+h>1+1e-9)continue;
                const double t=ta+w*(tb-ta)+h*(tc-ta);
                row[x]=t>threshold[x]?qRgb(209,12,43):heatColor(max_==min_?0.:(t-min_)/(max_-min_));
            }
        }
    }
    bool valve_=false;
    GeometryView* scene_=nullptr;
    double inner_=0,base_=0,outer_=0,length_=0,min_=0,max_=0;
    void refresh(){
        if(scene_){
            layout()->setContentsMargins(0,0,image_.isNull()?0:96,0);
            if(base_>inner_ && inner_>0 && length_>0)
                scene_->setField(inner_*1000,base_*1000,length_*1000,(outer_-base_)*1000,image_);
            else scene_->setGeometryData({});
        }
        update();
    }
public:
    explicit TemperatureCanvas(QWidget* parent=nullptr):QWidget(parent){setMinimumHeight(230);}
    GeometryView* addValveScene(){
        scene_=new GeometryView;
        scene_->setObjectName("valve3D");
        scene_->setMinimumSize(120,110);
        scene_->setMaximumHeight(QWIDGETSIZE_MAX);
        auto box=new QHBoxLayout(this);
        box->addWidget(scene_);
        refresh();
        return scene_;
    }
    void setView(int index){
        scene_->setVisible(index==2);
        valve_=index==0;
        update();
    }
    void preview(double inner,double base,double length,double lip){
        if(!image_.isNull())return;
        inner_=inner/1000;base_=base/1000;outer_=(base+lip)/1000;length_=length/1000;
        refresh();
    }
    void reset(){image_=QImage();probe_=0;refresh();}
    // Для сохранённого слоя используем сетку того же запуска.
    void setFrame(const lockingvalve::Json& result,size_t frame){
        using namespace std;
        if(result.at("model")==lockingvalve::fem_model){
            const auto& mesh=result.at("mesh");const auto& points=mesh.at("nodes_m");const auto& values=result.at("frames")[frame].at("temperature_c");
            min_=numeric_limits<double>::infinity();max_=-min_;for(const auto& v:values)if(v.is_number()){min_=min(min_,v.get<double>());max_=max(max_,v.get<double>());}
            setProperty("scaleMinimum",min_);setProperty("scaleMaximum",max_);
            base_=mesh.at("base_outer_m");inner_=mesh.at("r_centers_m").front();outer_=mesh.at("r_centers_m").back();length_=mesh.at("z_centers_m").back();
            probe_=mesh.at("z_centers_m").at(mesh.at("probe_axial_index").get<size_t>()).get<double>()/length_;
            image_=QImage(800,480,QImage::Format_ARGB32_Premultiplied);
            image_.fill(Qt::transparent);
            // Подсвечиваем только сечения с превышением предела. В каждом таком сечении сравниваем
            // температуру поля МКЭ с температурой наружной поверхности этого же сечения.
            const auto& z=mesh.at("z_centers_m");
            vector<double> threshold(image_.width(),numeric_limits<double>::infinity());
            for(size_t j=0;j<z.size();++j){
                const auto wall=lockingvalve::wall_section(values,z.size(),j);
                if(!wall.exceeded())continue;
                auto boundary=[&](size_t k){
                    return qRound(.5*(z[k-1].get<double>()+z[k].get<double>())/length_*image_.width());
                };
                const int left=j?boundary(j):0;
                const int right=j+1<z.size()?boundary(j+1):image_.width();
                std::fill(threshold.begin()+left,threshold.begin()+right,wall.outer+lockingvalve::wall_limit(wall.outer));
            }
            auto pixel=[&](size_t id){
                const auto& p=points[id];
                return QPointF(p[1].get<double>()/length_*image_.width(),
                               (outer_-p[0].get<double>())/(outer_-inner_)*image_.height());
            };
            for(const auto& triangle:mesh.at("triangles")){
                size_t a=triangle[0],b=triangle[1],c=triangle[2];
                drawTriangle(pixel(a),pixel(b),pixel(c),values[a],values[b],values[c],threshold);
            }
            refresh();return;
        }
        auto& mesh=result.at("mesh");size_t nr=mesh.at("radial_cells"),nz=mesh.at("axial_cells");auto temperatures=result.at("frames")[frame].at("temperature_c").get<vector<double>>();auto limits=minmax_element(temperatures.begin(),temperatures.end());min_=*limits.first;max_=*limits.second;
        setProperty("scaleMinimum",min_);setProperty("scaleMaximum",max_);
        inner_=mesh.at("r_faces_m").front();outer_=mesh.at("r_faces_m").back();length_=mesh.at("z_faces_m").back();image_=QImage(int(nz),int(nr),QImage::Format_RGB32);
        for(size_t i=0;i<nr;++i){auto row=reinterpret_cast<QRgb*>(image_.scanLine(int(nr-1-i)));for(size_t z=0;z<nz;++z){double scale=max_==min_?.5:clamp((temperatures[i*nz+z]-min_)/(max_-min_),0.,1.);row[z]=heatColor(max_==min_?0.:scale);}}update();
    }
protected:
    void paintEvent(QPaintEvent*)override{
        using namespace std;
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.fillRect(rect(),QColor("#f8fafc"));if(scene_ && !scene_->isHidden()){
            if(image_.isNull())return;
        }else if(valve_){
            drawValveSection(p,rect().adjusted(12,10,image_.isNull()?-12:-98,-10),image_,inner_,outer_,length_);
            if(image_.isNull())return;
        }else{
        if(image_.isNull()){p.setPen(QColor("#8993a3"));p.drawText(rect(),Qt::AlignCenter,"Температурное поле появится после расчета");return;}
        QRectF box(65,30,width()-190,height()-85);double ratio=length_/(outer_-inner_);double w=min(box.width(),box.height()*ratio),h=w/ratio;QRectF field(box.center().x()-w/2,box.center().y()-h/2,w,h);p.drawImage(field,image_);p.setPen(QColor("#657286"));p.drawRect(field);
        p.setPen(QColor("#657286"));p.drawText(12,24,"r, мм");p.drawText(int(field.left()-55),int(field.top()+6),QString::number(outer_*1000,'g',5));p.drawText(int(field.left()-55),int(field.bottom()),QString::number(inner_*1000,'g',5));p.drawText(int(field.left()),int(field.bottom()+22),"0");p.drawText(int(field.right()-30),int(field.bottom()+22),QString::number(length_*1000,'g',5));p.drawText(int(field.center().x()),height()-10,"z, мм");
        }
        int x=width()-80,y=38,barHeight=max(40,height()-95);for(int k=0;k<barHeight;++k){p.setPen(QColor::fromRgb(heatColor(min_==max_?0.:1.-double(k)/(barHeight-1))));p.drawLine(x,y+k,x+14,y+k);}p.setPen(QColor("#657286"));p.drawText(x-10,22,"T, °C");p.drawText(x+22,y+8,QString::number(max_,'f',1));p.drawText(x+22,y+barHeight,QString::number(min_,'f',1));
        if(barHeight>=160 && max_>min_)for(int k=1;k<4;++k)
            p.drawText(x+22,y+k*barHeight/4+5,QString::number(max_-(max_-min_)*k/4,'f',1));
    }
};
