#pragma once
#include "lockingvalve/project.hpp"
#include <QMouseEvent>
#include <QPainter>
#include <QVector3D>
#include <QWheelEvent>
#include <QWidget>
#include <algorithm>
#include <array>
#include <cmath>
#include "lockingvalve/constants.hpp"
#include <tuple>
#include <vector>

// A schematic display mesh. It never supplies a mesh or temperatures to the solver.
class GeometryView final:public QWidget {
    struct Face { std::array<QVector3D,4> points; QColor color; };
    std::vector<Face> faces_;
    QPointF last_,pan_;
    double yaw_=-.65,pitch_=-.25,zoom_=1;
    bool cut_=false,edges_=false;
    QVector3D rotated(QVector3D p)const{
        const double x=p.x()*std::cos(yaw_)+p.z()*std::sin(yaw_);
        const double z=-p.x()*std::sin(yaw_)+p.z()*std::cos(yaw_);
        return {float(x),float(p.y()*std::cos(pitch_)-z*std::sin(pitch_)),float(p.y()*std::sin(pitch_)+z*std::cos(pitch_))};
    }
    void lathe(const std::vector<QPointF>& profile,QColor color,QVector3D offset={},bool alongX=false){
        constexpr int segments=64;
        auto vertex=[&](QPointF point,int i){double angle=2*lockingvalve::pi*i/segments;QVector3D p(float(point.x()*std::cos(angle)),float(point.y()),float(point.x()*std::sin(angle)));if(alongX)p={p.y(),p.x(),p.z()};return p+offset;};
        for(size_t j=1;j<profile.size();++j)for(int i=0;i<segments;++i){
            Face f{{vertex(profile[j-1],i),vertex(profile[j-1],i+1),vertex(profile[j],i+1),vertex(profile[j],i)},color};
            if(cut_){QVector3D center;for(auto p:f.points)center+=p;center/=4;if(center.z()>0)continue;}
            faces_.push_back(std::move(f));
        }
    }
    lockingvalve::Geometry geometry_;
    void rebuild(){
        faces_.clear();if(!geometry_.outer_mm||!geometry_.inner_mm||!geometry_.length_mm)return;
        double scale=std::max({*geometry_.outer_mm,*geometry_.length_mm,geometry_.inlet_mm.value_or(0)/2,geometry_.outlet_mm.value_or(0)/2,geometry_.stem_mm.value_or(0)/2});
        double r=*geometry_.outer_mm/scale,inner=*geometry_.inner_mm/scale,h=*geometry_.length_mm/scale;
        QColor steel("#a9bac8"),dark("#889dab"),innerColor("#8395a5");
        // The body envelope follows the entered radii and length; fittings are illustrative.
        lathe({{r*.55,-h*.45},{r*.85,-h*.4},{r,-h*.2},{r,h*.1},{r*.8,h*.32},{r*.52,h*.45}},steel);
        lathe({{r*.52,h*.45},{r*.65,h*.45},{r*.65,h*.5},{r*.45,h*.5},{r*.45,h*.75},{r*.34,h*.92},{0,h*.92}},steel);
        lathe({{r*.35,h*.9},{r*.47,h*.9},{r*.47,h*.96},{0,h*.96}},dark);
        if(geometry_.stem_mm){double sr=*geometry_.stem_mm/scale/2;lathe({{0,h*.96},{sr,h*.96},{sr,h*1.4},{sr*1.5,h*1.4},{sr*1.5,h*1.44},{0,h*1.44}},dark);}
        for(int side:{-1,1}){
            auto diameter=side<0?geometry_.inlet_mm:geometry_.outlet_mm;if(!diameter)continue;double pr=*diameter/scale/2;
            double a=side*r*.65,b=side*r*1.5,c=side*r*1.57;
            lathe({{pr,a},{pr,b},{pr*1.38,b},{pr*1.38,c},{pr*.83,c},{pr*.83,a}},steel,{0,float(-h*.05),0},true);
        }
        lathe({{inner,h*.45},{inner,-h*.45}},innerColor);
    }
public:
    explicit GeometryView(QWidget* parent=nullptr):QWidget(parent){setObjectName("geometryView");setAccessibleName("Трёхмерная схема геометрии клапана");setMinimumSize(320,430);setMaximumHeight(540);setFocusPolicy(Qt::StrongFocus);}
    void setGeometryData(const lockingvalve::Geometry& g){geometry_=g;rebuild();resetView();}
    void setSection(bool enabled){cut_=enabled;rebuild();update();}
    void setEdges(bool enabled){edges_=enabled;update();}
    void resetView(){yaw_=-.65;pitch_=-.25;zoom_=1;pan_={};update();}
    void setView(int direction){yaw_=direction==1?-lockingvalve::pi/2:0;pitch_=direction==2?-lockingvalve::pi/2:0;pan_={};update();}
    double zoom()const{return zoom_;}
protected:
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.fillRect(rect(),QColor("#f5f7fa"));
        p.setPen(QColor("#e8edf2"));for(int x=-height();x<width()+height();x+=40)p.drawLine(x,0,x+height(),height());for(int y=0;y<height();y+=32)p.drawLine(0,y,width(),y);
        if(faces_.empty()){p.setPen(QColor("#8993a3"));p.drawText(rect(),Qt::AlignCenter,"Укажите размеры модели");return;}
        double minX=10,maxX=-10,minY=10,maxY=-10;
        for(const auto& face:faces_)for(auto point:face.points){auto v=rotated(point);minX=std::min(minX,double(v.x()));maxX=std::max(maxX,double(v.x()));minY=std::min(minY,double(v.y()));maxY=std::max(maxY,double(v.y()));}
        const double s=std::min((width()-80)/std::max(.01,maxX-minX),(height()-90)/std::max(.01,maxY-minY))*.9*zoom_;
        auto project=[&](QVector3D v){return QPointF(width()*.5+pan_.x()+(v.x()-(minX+maxX)/2)*s,height()*.52+pan_.y()-(v.y()-(minY+maxY)/2)*s);};
        struct DrawFace{QPolygonF polygon;float z;QColor color;};std::vector<DrawFace> draw;draw.reserve(faces_.size());
        for(const auto& face:faces_){DrawFace d;d.z=0;std::array<QVector3D,4> vertices;for(int i=0;i<4;++i){vertices[i]=rotated(face.points[i]);d.polygon<<project(vertices[i]);d.z+=vertices[i].z();}
            auto normal=QVector3D::crossProduct(vertices[1]-vertices[0],vertices[2]-vertices[0]).normalized();double light=.67+.33*std::abs(QVector3D::dotProduct(normal,QVector3D(-.35f,.75f,.65f).normalized()));
            d.color=QColor::fromRgbF(face.color.redF()*light,face.color.greenF()*light,face.color.blueF()*light);draw.push_back(std::move(d));}
        std::sort(draw.begin(),draw.end(),[](const auto& a,const auto& b){return a.z<b.z;});
        for(const auto& face:draw){p.setPen(edges_?QPen(QColor("#697f94"),.6):QPen(face.color,.6));p.setBrush(face.color);p.drawPolygon(face.polygon);}
        p.setPen(QColor("#8993a3"));p.drawText(18,25,"ГЕОМЕТРИЯ · БЕЗ ТЕМПЕРАТУРНОГО ПОЛЯ");
        p.drawText(18,height()-18,"ЛКМ – вращение    Shift + ЛКМ – перемещение    Колесо – масштаб");
        auto origin=QPointF(width()-45,60);for(auto [axis,color,name]:{std::tuple{QVector3D(.075f,0,0),QColor("#d68779"),QString("X")},std::tuple{QVector3D(0,.075f,0),QColor("#7aaa99"),QString("Z")},std::tuple{QVector3D(0,0,.075f),QColor("#7b9bb9"),QString("Y")}}){auto a=rotated(axis);auto end=origin+QPointF(a.x()*250,-a.y()*250);p.setPen(color);p.drawLine(origin,end);p.drawText(end+QPointF(2,-2),name);}
    }
    void mousePressEvent(QMouseEvent* e)override{last_=e->position();setCursor(Qt::ClosedHandCursor);}
    void mouseMoveEvent(QMouseEvent* e)override{auto delta=e->position()-last_;last_=e->position();if(e->buttons()&(Qt::LeftButton|Qt::MiddleButton)){if(e->modifiers()&Qt::ShiftModifier||e->buttons()&Qt::MiddleButton)pan_+=delta;else{yaw_+=delta.x()*.008;pitch_=std::clamp(pitch_+delta.y()*.008,-1.5,1.5);}update();}}
    void mouseReleaseEvent(QMouseEvent*)override{unsetCursor();}
    void wheelEvent(QWheelEvent* e)override{zoom_=std::clamp(zoom_*std::pow(1.001,e->angleDelta().y()),.35,3.0);update();e->accept();}
    void mouseDoubleClickEvent(QMouseEvent*)override{resetView();}
};
