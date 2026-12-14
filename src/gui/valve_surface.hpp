// Создаёт объёмное изображение клапана по двумерному полю. Для каждого пикселя выбирает ближайшую
// видимую поверхность.

#pragma once
#include <QImage>
#include <QVector3D>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// В ортографической проекции оставляем ближайший к наблюдателю участок поверхности, в том числе на стыках патрубков с корпусом.
// Координаты (u, v) указывают на то же поле в осевом и радиальном направлениях, что и на плоском изображении.
class ValveSurface {
    std::vector<float> depth_;
public:
    QImage image;
    explicit ValveSurface(QSize size)
        :depth_(size_t(size.width())*size.height(),-1e30f),image(size,QImage::Format_RGB32){
        image.fill(QColor("#f8fafc"));
    }
    // Координаты u и v задают положение вершины на изображении температурного поля.
    struct Vertex { QVector3D p; float u=0,v=0; };
    void triangle(Vertex a,Vertex b,Vertex c,QRgb metal,const QImage* field){
        using namespace std;
        const auto ab=b.p-a.p,ac=c.p-a.p;
        const float det=ab.x()*ac.y()-ab.y()*ac.x();
        // Треугольник с почти нулевой площадью на экране пропускаем, чтобы избежать деления на ноль.
        if(abs(det)<1e-5f)return;
        const int x0=max(0,int(min({a.p.x(),b.p.x(),c.p.x()})));
        const int y0=max(0,int(min({a.p.y(),b.p.y(),c.p.y()})));
        const int x1=min(image.width()-1,int(max({a.p.x(),b.p.x(),c.p.x()})));
        const int y1=min(image.height()-1,int(max({a.p.y(),b.p.y(),c.p.y()})));
        for(int y=y0;y<=y1;++y){
            auto row=reinterpret_cast<QRgb*>(image.scanLine(y));
            for(int x=x0;x<=x1;++x){
                const float dx=x+.5f-a.p.x(),dy=y+.5f-a.p.y();
                const float s=(dx*ac.y()-dy*ac.x())/det,t=(dy*ab.x()-dx*ab.y())/det;
                if(s< -1e-5f || t< -1e-5f || s+t>1.00001f)continue;
                const float z=a.p.z()+s*ab.z()+t*ac.z();
                auto& depth=depth_[size_t(y)*image.width()+x];
                if(z<=depth)continue;
                QRgb color=metal;
                if(field){
                    const int u=clamp(int(a.u+s*(b.u-a.u)+t*(c.u-a.u)),0,field->width()-1);
                    const int v=clamp(int(a.v+s*(b.v-a.v)+t*(c.v-a.v)),0,field->height()-1);
                    color=field->pixel(u,v);
                    if(!qAlpha(color))continue;
                }
                depth=z;
                row[x]=color;
            }
        }
    }
};
