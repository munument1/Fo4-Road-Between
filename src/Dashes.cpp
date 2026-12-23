#include "Dashes.h"
#include <algorithm>
#include <cmath>

namespace rb::dashes {
bool matches(std::string_view a, std::string_view b) {
    auto fold=[](char c){return c>='A' && c<='Z'? c+32 : int(c);};
    return !a.empty() && a.size()==b.size() && std::equal(a.begin(),a.end(),b.begin(),
        [&](char c,char d){return fold(c)==fold(d);});
}

bool Transform::parent(double factor,double offsetX,double offsetY,double centerX,double centerY) {
    // ONAM applies about the child world's centre. Compose once on the game task.
    Transform next{scale*factor,(dx-centerX)*factor+centerX+offsetX,(dy-centerY)*factor+centerY+offsetY};
    if (!(next.scale>0 && std::isfinite(next.scale) && std::isfinite(next.dx) && std::isfinite(next.dy)))
        return false;
    *this=next;
    return true;
}
bool Map::valid() const {
    const auto w=bounds.right-bounds.left,h=bounds.top-bounds.bottom;
    return width>0 && height>0 && width<=1e7 && height<=1e7 &&
           w>0 && h>0 && std::isfinite(w) && std::isfinite(h);
}
void Map::project(Vec p,Transform t,double& x,double& y) const {
    x=((p.x*t.scale+t.dx)-bounds.left)*width/(bounds.right-bounds.left);
    y=(bounds.top-(p.y*t.scale+t.dy))*height/(bounds.top-bounds.bottom);
}
Pixel Camera::project(Vec p) const {
    auto coord=[&](int row) {
        const auto* r=matrix.data()+row*4;
        return r[0]*p.x+r[1]*p.y+r[2]*p.z+r[3];
    };
    const auto depth=coord(3);
    if (!(depth>1.)) return {NAN,NAN};
    const double u=(coord(0)/depth+1.)*.5,v=(coord(1)/depth+1.)*.5;
    return {float(width*(left+(right-left)*u)),float(height*(1.-bottom-(top-bottom)*v))};
}
namespace {
// Keep a parametric interval for each axis. Advance phase even over an invisible span.
bool intersect(double origin,double delta,double min,double max,double& first,double& last) {
    if (delta==0) return origin>=min && origin<=max;
    double lo=(min-origin)/delta,hi=(max-origin)/delta;
    if (lo>hi) std::swap(lo,hi);
    first=std::max(first,lo);
    last=std::min(last,hi);
    return last>first;
}
bool valid(Pixel p) {
    return std::abs(p.x)<=1.e8f && std::abs(p.y)<=1.e8f;
}
// A single screen pixel can contain many triangular portals. Feeding those tiny turns
// to an antialiased polyline produces spikes at the joins. Bound the change in screen
// space, including at hairpins. Keep hard breaks and never smooth through a missing point.
void outline(std::span<const Pixel> path,double tolerance,std::vector<Pixel>& output) {
    constexpr std::size_t batch=96;
    struct Range { std::size_t a,b; };
    std::array<Range,batch> stack;
    std::size_t pos=0;
    while (pos<path.size()) {
        output.push_back(path[pos]);
        if (!valid(path[pos])) { ++pos; continue; }
        while (pos+1<path.size() && valid(path[pos+1])) {
            auto end=pos+1;
            while (end-pos<batch && end+1<path.size() && valid(path[end+1])) ++end;
            std::size_t n=0;
            stack[n++]={pos,end};
            while (n) {
                const auto [a,b]=stack[--n];
                const double x=path[a].x,y=path[a].y,dx=path[b].x-x,dy=path[b].y-y;
                const double denom=dx*dx+dy*dy;
                double worst=tolerance*tolerance;
                std::size_t split=0;
                for (auto i=a+1;i<b;++i) {
                    const double u=path[i].x-x,v=path[i].y-y;
                    const double t=denom>0?std::clamp((u*dx+v*dy)/denom,0.,1.):0.;
                    const double ex=u-t*dx,ey=v-t*dy,d=ex*ex+ey*ey;
                    if (d>worst) { worst=d; split=i; }
                }
                if (!split) output.push_back(path[b]);
                else {
                    stack[n++]={split,b};
                    stack[n++]={a,split};
                }
            }
            pos=end;
        }
        ++pos;
    }
}
}
Pixel roadHeading(std::span<const Pixel> path,std::size_t segment,Pixel center,float radius) {
    if (path.size()<2 || segment>=path.size()-1 || !valid(center) || !(radius>0)) return {};
    // Projected NAVM edges may be subpixel and alternate direction at every
    // portal. Measure a short arc on each side of the icon, without looking
    // through a projection break or smoothing the actual route.
    auto sample=[&](bool ahead) {
        Pixel p=center;
        float left=radius;
        auto i=segment+(ahead?1:0);
        for (int count=0;count<128;++count) {
            const auto q=path[i];
            if (!valid(q)) break;
            const float d=std::hypot(q.x-p.x,q.y-p.y);
            if (d>=left) return Pixel{std::lerp(p.x,q.x,left/d),std::lerp(p.y,q.y,left/d)};
            left-=d;
            p=q;
            if (ahead) {if (++i==path.size()) break;}
            else {if (i==0) break;--i;}
        }
        return p;
    };
    const auto a=sample(false),b=sample(true);
    Pixel dir{b.x-a.x,b.y-a.y};
    // At a hairpin use the outgoing direction instead of a vanishing chord.
    if (std::hypot(dir.x,dir.y)<radius*.1f && std::hypot(b.x-center.x,b.y-center.y)>.01f)
        return {b.x-center.x,b.y-center.y};
    return dir;
}
bool Ink::layout(std::span<const Pixel> path,Rect clip,double scale,bool solid) {
    centerline.clear();
    vertices.clear();
    strips.clear();
    if (path.size()<2 || !(scale>=.25 && scale<=12) ||
        !(clip.right>clip.left && clip.bottom>clip.top &&
          clip.right-clip.left<=65536 && clip.bottom-clip.top<=65536)) return false;
    outline(path,std::min(.85,.65*scale),centerline);
    path=centerline;
    const double period=11.*scale, ink=.52*period;
    double phase=0;
    bool join=false;
    for (std::size_t i=1;i<path.size();++i) {
        const auto a=path[i-1],b=path[i];
        if (!valid(a) || !valid(b)) { join=false; phase=0; continue; }
        const double dx=double(b.x)-a.x,dy=double(b.y)-a.y;
        const double length=std::hypot(dx,dy);
        if (length<=1.e-6) continue;
        double lo=0, hi=1;
        const auto offset=phase;
        phase=std::fmod(phase+length,period);
        if (!intersect(a.x,dx,clip.left,clip.right,lo,hi) ||
            !intersect(a.y,dy,clip.top,clip.bottom,lo,hi)) {
            join=false;
            continue;
        }
        const double first=lo*length,last=hi*length;
        auto pixel=[&](double d) -> Pixel {
            if (d<=0) return a;
            if (d>=length) return b;
            return {float(a.x+dx*(d/length)),float(a.y+dy*(d/length))};
        };
        // Work only over the visible part. Do not restart at a corner or at the screen edge.
        const double start=solid?first:first-std::fmod(first+offset,period);
        for (double base=start;base<last;base=solid?last:base+period) {
            auto from=std::max(first,base),to=solid?last:std::min(last,base+ink);
            if (to-from<=1.e-6) continue;
            if (vertices.size()>131070) { strips.clear(); vertices.clear(); return false; }
            const auto p=pixel(from),q=pixel(to);
            if (p.x==q.x && p.y==q.y) continue;
            if (!join || from!=0 || vertices.empty() || vertices.back().x!=p.x || vertices.back().y!=p.y ||
                    strips.back().count>=4096) {
                strips.push_back({vertices.size(),1});
                vertices.push_back(p);
            }
            vertices.push_back(q);
            ++strips.back().count;
            join=to==length && (solid || base+ink>length);
        }
        if (hi<1 || (!solid && phase>=ink)) join=false;
    }
    return true;
}
} // namespace rb::dashes
