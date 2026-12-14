// Рисует интерактивную схему геометрии клапана по введённым размерам. Позволяет рассмотреть форму
// с разных сторон до запуска расчёта.

#pragma once
#include "lockingvalve/project.hpp"
#include <QMouseEvent>
#include <QPainter>
#include <QMatrix4x4>
#include <QVector3D>
#include <QWheelEvent>
#include <QWidget>
#include <algorithm>
#include <array>
#include <cmath>
#include "lockingvalve/constants.hpp"
#include "valve_surface.hpp"
#include <vector>

// Эта сетка нужна только для иллюстрации формы клапана. Решатель строит расчётную сетку отдельно.
class GeometryView final:public QWidget {
    struct Face { std::array<QVector3D,4> points; QColor color; bool wall=false; };
    std::vector<Face> faces_;
    QPointF last_,pan_;
    double yaw_=-.48,pitch_=.29,zoom_=1;
    bool cut_=false;
    // Вращением профиля вокруг оси получаем поверхность для отображения корпуса.
    void lathe(const std::vector<QPointF>& profile,QColor color,QVector3D offset={},bool alongX=false,bool wall=false,int segments=64){
        using namespace std;
        auto vertex=[&](QPointF point,int i){double angle=2*lockingvalve::pi*i/segments;QVector3D p(float(point.x()*cos(angle)),float(point.y()),float(point.x()*sin(angle)));if(alongX)p={p.y(),p.x(),p.z()};return p+offset;};
        for(size_t j=1;j<profile.size();++j)for(int i=0;i<segments;++i){
            Face f{{vertex(profile[j-1],i),vertex(profile[j-1],i+1),vertex(profile[j],i+1),vertex(profile[j],i)},color,wall};
            if(cut_ && (!fem_ || wall || alongX)){QVector3D center;for(auto p:f.points)center+=p;center/=4;if(center.z()>0)continue;}
            faces_.push_back(std::move(f));
        }
    }
    lockingvalve::Geometry geometry_;
    bool fem_=false;
    double lip_=0;
    QImage field_;

    // За единицу длины принят радиус корпуса. Температуры из расчёта МКЭ показываем только на стенке.
    void buildValve(){
        using namespace std;
        const double radius=*geometry_.outer_mm;
        const double r=*geometry_.inner_mm/radius,h=.5 * *geometry_.length_mm/radius;
        const double outer=1+lip_/radius,band=.30*h;
        const QColor body("#638bd2"),steel("#b1c5db"),rim("#d1deeb"),dark("#68829d");
        vector<QPointF> wall={{r,-h},{1,-h}};
        if(lip_>0)wall.insert(wall.end(),{{1,-band},{outer,-band},{outer,band},{1,band}});
        wall.insert(wall.end(),{{1,h},{r,h},{r,-h}});
        lathe(wall,body,{},false,true,96);
        if(cut_){
            for(float side:{-1.f,1.f}){
                auto cap=[&](double a,double b,double y){
                    const float x1=side*float(a),x2=side*float(b),z=float(y);
                    faces_.push_back({{QVector3D(x1,-z,0),QVector3D(x2,-z,0),
                                       QVector3D(x2,z,0),QVector3D(x1,z,0)},body,true});
                };
                cap(r,1,h);
                if(lip_>0)cap(1,outer,band);
            }
        }
        // Крышка, нижняя заглушка, шпиндель, затвор, седло и привод.
        lathe({{0,-h-.24},{.62,-h-.24},{.91,-h-.13},{1.07,-h-.13},{1.07,-h},{0,-h}},steel);
        lathe({{0,h},{1.07,h},{1.07,h+.13},{.72,h+.13},{.51,h+.35},{.32,h+.35},
               {.32,h+.42},{0,h+.42}},steel);
        lathe({{0,0},{.072,0},{.072,h+1.04},{0,h+1.04}},rim);
        lathe({{0,.23*h},{.16*r,.23*h},{.22*r,.10*h},{.66*r,0},{.71*r,-.09*h},
               {.62*r,-.17*h},{0,-.17*h}},rim);
        lathe({{.54*r,-.34*h},{.54*r,-.27*h},{r,-.27*h},{r,-.34*h},{.54*r,-.34*h}},dark);
        lathe({{0,h+.96},{.65,h+.96},{.65,h+1.04},{.58,h+1.04},{.58,h+1.32},
               {.52,h+1.38},{.30,h+1.38},{.30,h+1.44},{0,h+1.44}},steel);
        lathe({{.58,h+1.08},{.59,h+1.08},{.59,h+1.14},{.58,h+1.14}},dark);
        for(int side:{-1,1}){
            lathe({{.06,h+.24},{.06,h+.96}},dark,{side*.46f,0,0});
            const double a=side*.94,b=side*(outer+.70),c=b+side*.14;
            lathe({{.235,a},{.32,a},{.32,b},{.46,b},{.46,c},{.235,c}},steel,{},true);
            lathe({{.235,a},{.235,c}},dark,{},true);
            if(cut_){
                for(float sign:{-1.f,1.f}){
                    auto strip=[&](double start,double end,float width){
                        const float x1=float(start),x2=float(end),y1=sign*.235f,y2=sign*width;
                        faces_.push_back({{QVector3D(x1,y1,0),QVector3D(x2,y1,0),
                                           QVector3D(x2,y2,0),QVector3D(x1,y2,0)},rim});
                    };
                    strip(a,b,.32f);strip(b,c,.46f);
                }
            }
            for(int i=0;i<12;++i){
                const double angle=lockingvalve::pi*(i+.5)/6;
                const float x=float(cos(angle)),z=float(sin(angle));
                const double y=side*(h+.13);
                lathe({{.065,y},{.065,y+side*.075},{0,y+side*.075}},dark,
                      {.93f*x,0,.93f*z},false,false,6);
                if(i%2==0)lathe({{.045,c},{.045,c+side*.055},{0,c+side*.055}},dark,
                                 {0,.375f*x,.375f*z},true,false,6);
            }
        }
    }
    void rebuild(){
        faces_.clear();if(!geometry_.outer_mm||!geometry_.inner_mm||!geometry_.length_mm)return;
        if(fem_){buildValve();return;}
        double scale=*geometry_.outer_mm;
        double r=*geometry_.outer_mm/scale,inner=*geometry_.inner_mm/scale,h=*geometry_.length_mm/scale;
        QColor steel("#a9bac8"),dark("#889dab"),innerColor("#8395a5");
        // Форма корпуса определяется заданными радиусами и длиной. Присоединительные детали показаны условно.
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
    explicit GeometryView(QWidget* parent=nullptr):QWidget(parent){setObjectName("geometryView");setAccessibleName("Трехмерная схема геометрии клапана");setMinimumSize(320,430);setMaximumHeight(540);setFocusPolicy(Qt::StrongFocus);}
    void setGeometryData(const lockingvalve::Geometry& g,bool fem=false,double lip=0){
        fem_=fem;geometry_=g;lip_=lip;field_={};rebuild();resetView();
    }
    // Цвет расчётного участка обновляется при выборе другого момента времени.
    void setField(double inner,double base,double length,double lip,const QImage& field){
        if(!fem_ || geometry_.inner_mm!=inner || geometry_.outer_mm!=base ||
           geometry_.length_mm!=length || lip_!=lip){
            fem_=true;lip_=lip;
            geometry_.inner_mm=inner;geometry_.outer_mm=base;geometry_.length_mm=length;
            rebuild();
        }
        field_=field;update();
    }
    void setSection(bool enabled){cut_=enabled;rebuild();update();}
    void resetView(){yaw_=-.48;pitch_=.29;zoom_=1;pan_={};update();}
    void setView(int direction){yaw_=direction==1?-lockingvalve::pi/2:0;pitch_=direction==2?lockingvalve::pi/2:0;pan_={};update();}
    double zoom()const{return zoom_;}
protected:
    void paintEvent(QPaintEvent*)override{
        using namespace std;
        QPainter p(this);
        p.fillRect(rect(),QColor("#f8fafc"));
        if(faces_.empty()){
            p.setPen(QColor("#657286"));
            p.drawText(rect(),Qt::AlignCenter,"Проверьте размеры модели");
            return;
        }
        if(width()<2 || height()<2)return;
        // Каждую вершину проецируем один раз. Масштаб и вид разреза не меняют температурное поле.
        const float span=float(*geometry_.length_mm / *geometry_.outer_mm);
        const float inner=float(*geometry_.inner_mm / *geometry_.outer_mm);
        const float outer=float(1+lip_ / *geometry_.outer_mm);
        const float scale=float(zoom_*min(width()/(2*outer+2.05),
            height()/(fem_?span+2.26:2.1*span+1.25)));
        // Для небольших изображений повышаем разрешение отрисовки. На экранах с высокой плотностью пикселей ограничиваем размер буферов.
        const float dpr=min(2.f,sqrt(2400000.f/(float(width())*height())));
        ValveSurface surface(size()*dpr);
        const QVector3D center(width()*.5f+float(pan_.x()),height()*.5f+float(pan_.y()),0);
        const QVector3D light=QVector3D(-.45f,.78f,.51f).normalized();
        QMatrix4x4 camera;
        camera.rotate(float(pitch_*180/lockingvalve::pi),1,0,0);
        camera.rotate(float(yaw_*180/lockingvalve::pi),0,1,0);
        for(const auto& face:faces_){
            array<ValveSurface::Vertex,4> vertices;
            const bool hot=face.wall && !field_.isNull();
            for(size_t i=0;i<4;++i){
                auto point=face.points[i];
                if(hot){
                    const float radius=hypot(point.x(),point.z());
                    float u=(.5f+point.y()/span)*field_.width();
                    float v=(outer-radius)/(outer-inner)*field_.height();
                    // Берём температуру со стороны металла выступа, чтобы в выборку не попал прозрачный вырез.
                    if(lip_>0){
                        if(radius<=1.000001f)v=max(v,ceil((outer-1)/(outer-inner)*field_.height())+.5f);
                        if(radius>=.999999f && abs(point.y())<.2f*span)
                            u=clamp(u,.35f*field_.width()+.5f,.65f*field_.width()-.5f);
                    }
                    vertices[i].u=u;vertices[i].v=v;
                }
                point.setY(point.y()-(fem_?.6f:.47f*span));
                auto projected=camera.map(point);
                projected.setY(-projected.y());
                vertices[i].p=(center+scale*projected)*dpr;
            }
            auto normal=QVector3D::normal(vertices[1].p-vertices[0].p,vertices[3].p-vertices[0].p);
            if(normal.z()<0)normal=-normal;
            normal.setY(-normal.y());
            const float diffuse=max(0.f,QVector3D::dotProduct(normal,light));
            const float shine=pow(max(0.f,QVector3D::dotProduct(normal,QVector3D(-.32f,.25f,.91f))),16.f);
            auto channel=[&](int value){return min(255,int(value*(.58f+.49f*diffuse)+55*shine));};
            const QRgb metal=qRgb(channel(face.color.red()),channel(face.color.green()),channel(face.color.blue()));
            const auto* texture=hot?&field_:nullptr;
            surface.triangle(vertices[0],vertices[1],vertices[3],metal,texture);
            surface.triangle(vertices[2],vertices[3],vertices[1],metal,texture);
        }
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(rect(),surface.image);
    }
    void mousePressEvent(QMouseEvent* e)override{last_=e->position();setCursor(Qt::ClosedHandCursor);}
    void mouseMoveEvent(QMouseEvent* e)override{
        using namespace std;
        auto delta=e->position()-last_;last_=e->position();if(e->buttons()&(Qt::LeftButton|Qt::MiddleButton)){if(e->modifiers()&Qt::ShiftModifier||e->buttons()&Qt::MiddleButton)pan_+=delta;else{yaw_+=delta.x()*.008;pitch_=clamp(pitch_+delta.y()*.008,-1.5,1.5);}update();}}
    void mouseReleaseEvent(QMouseEvent*)override{unsetCursor();}
    void wheelEvent(QWheelEvent* e)override{
        using namespace std;
        zoom_=clamp(zoom_*pow(1.001,e->angleDelta().y()),.35,3.0);update();e->accept();}
    void mouseDoubleClickEvent(QMouseEvent*)override{resetView();}
};
