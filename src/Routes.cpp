#include "Routes.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <format>
#include <limits>

namespace rb::fusion {
using Json=nlohmann::json;

std::optional<Destination> parseReply(std::string_view text, Id sequence) {
    if (text.empty() || text.size()>16384) return {};
    auto json=Json::parse(text,nullptr,false);
    if (!json.is_object() || json["version"]!=version || !json["sequence"].is_number_unsigned() ||
        json["sequence"].get<std::uint64_t>()!=sequence) return {};
    Destination d;
    d.sequence=sequence;
    if (json["op"]=="destinationCancelled") { d.cancelled=true; return d; }
    if (json["op"]!="destinationPicked" || !json["world"].is_number_unsigned() ||
        json["world"].get<std::uint64_t>()>0xffffffffull) return {};
    d.world=json["world"].get<Id>();
    auto coord=[&](std::string_view key,float& value) {
        if (!json[key].is_number()) return false;
        value=json[key].get<float>();
        return std::abs(value)<1.e8f;
    };
    if (!d.world || !coord("x",d.point.x) || !coord("y",d.point.y)) return {};
    d.knownZ=json.contains("z");
    if (d.knownZ && !coord("z",d.point.z)) return {};
    if (json["name"].is_string()) {
        d.name=json["name"].get<std::string>();
        if (d.name.size()>95 || d.name.find('\0')!=std::string::npos) d.name.clear();
    }
    return d;
}

namespace {
Vec closest(Vec p,Vec a,Vec b) {
    Vec d=b-a,v=p-a;
    float den=d.x*d.x+d.y*d.y;
    float t=den>0 ? std::clamp((v.x*d.x+v.y*d.y)/den,0.f,1.f) : 0.f;
    return a+d*t;
}
float distanceToLeg(Vec p,Vec a,Vec b) {
    return horizontal(p-closest(p,a,b));
}
struct CrossingGuard {
    const std::vector<Vec>& p;
    const Graph& graph;
    std::span<const Id> faces;
    // FO4 LAND samples are 128 units apart. Stay within 1.5 samples of the raw route.
    // Larger offsets additionally require support by connected dry deck triangles.
    static constexpr float step=64.f, limit=192.f;
    struct WaterPoint { std::size_t edge; Vec pos; };
    std::vector<WaterPoint> water;
    std::vector<float> chain;

    CrossingGuard(const std::vector<Vec>& path,const Graph& source,std::span<const Id> ids) :
        p(path),graph(source),faces(ids),chain(path.size()) {
        for (std::size_t i=0;i+1<p.size();++i) {
            auto d=p[i+1]-p[i];
            float length=horizontal(d);
            chain[i+1]=chain[i]+length;
            int count=std::max(1,static_cast<int>(std::ceil(length/step)));
            for (int k=0;k<count;++k) {
                auto pos=p[i]+d*((k+.5f)/count);
                if (graph.overWater(pos)) water.push_back({i,pos});
            }
        }
    }
    bool safe(std::size_t a,std::size_t b,bool useDeck=false) const {
        if (a+1>=b) return true;
        const bool hasFaces=faces.size()==p.size();
        useDeck=useDeck && hasFaces;
        const auto maxError=useDeck?640.f:limit;
        // Check BOTH ways. A shortcut must follow any bridge in the path, and must not
        // create a new crossing where the original path goes around a river or a lake.
        for (const auto& w:water) {
            if (w.edge>=b) break;
            if (w.edge<a) continue;
            auto position=closest(w.pos,p[a],p[b]);
            float error=horizontal(w.pos-position);
            if (error>maxError) return false;
            if (error>limit) {
                position.z=w.pos.z;
                if (!graph.nearDeck(position,faces[w.edge])) return false;
            }
        }
        Vec d=p[b]-p[a];
        int count=std::max(1,static_cast<int>(std::ceil(horizontal(d)/step)));
        for (int k=1;k<count;++k) {
            auto pos=p[a]+d*(float(k)/count);
            if (!graph.overWater(pos)) continue;
            float best=std::numeric_limits<float>::max();
            std::size_t index=a;
            for (auto j=a;j<b;++j) {
                auto candidate=closest(pos,p[j],p[j+1]);
                auto error=horizontal(pos-candidate);
                if (error<best) { best=error; index=j; pos.z=candidate.z; }
                if (best<=Graph::deckGap) break;
            }
            // Even small shortcuts can miss a narrow deck. Check the connected surface at the
            // closest route height, including when the bend fits the normal LAND tolerance.
            if (best>maxError || (hasFaces && best>Graph::deckGap && !graph.nearDeck(pos,faces[index]))) return false;
        }
        return true;
    }
    float deviation(std::size_t a,std::size_t b,std::size_t* peak=nullptr) const {
        float maxError=0;
        for (auto k=a+1;k<b;++k) {
            float e=distanceToLeg(p[k],p[a],p[b]);
            if (e>maxError) { maxError=e; if (peak) *peak=k; }
        }
        return maxError;
    }
    void subdivide(std::size_t a,std::size_t b,std::vector<std::size_t>& out,int depth=0) const {
        if (out.size()>512) return;
        if (safe(a,b)) { out.push_back(b); return; }
        std::size_t peak=(a+b)/2;
        if (depth<16) deviation(a,b,&peak);
        subdivide(a,peak,out,depth+1);
        subdivide(peak,b,out,depth+1);
    }
    void repair(std::size_t a,std::size_t b,std::vector<std::size_t>& out,bool useDeck=false) const {
        if (safe(a,b,useDeck)) { out.push_back(b); return; }
        std::vector<std::size_t> knots{a};
        const float stride=std::max(110.f,(chain[b]-chain[a])/96);
        for (auto i=a+1;i<b;++i)
            if (chain[i]-chain[knots.back()]>=stride) knots.push_back(i);
        knots.push_back(b);
        // Cheapest chain of safe legs. Short arrows disappear when zoomed out, so prefer
        // an earlier bend with a longer approach over two pins right on the river banks.
        std::vector<float> score(knots.size(),std::numeric_limits<float>::infinity());
        std::vector<std::size_t> from(knots.size());
        score[0]=0;
        for (std::size_t j=1;j<knots.size();++j) for (std::size_t i=0;i<j;++i) {
            if (score[i]+1>=score[j]) continue;
            auto u=knots[i],v=knots[j];
            float len=horizontal(p[u]-p[v]);
            float shortfall=std::max(0.f,1.f-len/4400.f);
            float cost=score[i]+1+14*shortfall*shortfall;
            if (cost>=score[j] || !safe(u,v,useDeck)) continue;
            float bend=deviation(u,v)/2600.f;
            cost+=.42f*bend*bend;
            if (cost<score[j]) { score[j]=cost; from[j]=i; }
        }
        if (!std::isfinite(score.back())) { subdivide(a,b,out); return; }
        auto start=out.size();
        for (auto i=knots.size()-1;i!=0;i=from[i]) out.push_back(knots[i]);
        std::reverse(out.begin()+start,out.end());
    }
    bool constrain(std::vector<std::size_t>& ix,Id cap) const {
        std::vector<std::size_t> fixed{0};
        const bool deck=faces.size()==p.size();
        for (std::size_t j=1;j<ix.size();++j) {
            const auto size=fixed.size();
            repair(ix[j-1],ix[j],fixed);
            if (fixed.size()>512 || fixed.back()!=ix[j]) return false;
            if (deck && fixed.size()>size+2) {
                bool tiny=false;
                for (auto k=size;k<fixed.size();++k)
                    if (horizontal(p[fixed[k]]-p[fixed[k-1]])<2400.f) { tiny=true; break; }
                if (tiny) {
                    std::vector<std::size_t> alternative;
                    repair(ix[j-1],ix[j],alternative,true);
                    if (!alternative.empty() && alternative.back()==ix[j] && alternative.size()<fixed.size()-size) {
                        fixed.resize(size);
                        fixed.insert(fixed.end(),alternative.begin(),alternative.end());
                    }
                }
            }
        }
        // A wide bridge may have a zig-zag strip of preferred faces. If one leg is too
        // short to draw, merge only when the adjoining dry faces support the wider stroke.
        while (fixed.size()>2) {
            std::size_t remove=0;
            float least=std::numeric_limits<float>::max();
            for (std::size_t k=1;k+1<fixed.size();++k) {
                auto a=fixed[k-1],b=fixed[k+1];
                if (fixed.size()<=cap+1ull && (!deck || std::min(horizontal(p[fixed[k]]-p[a]),
                        horizontal(p[b]-p[fixed[k]]))>=4400.f)) continue;
                auto error=deviation(a,b);
                if (error>=least || (fixed.size()<=cap+1ull && error>1800.f)) continue;
                if (safe(a,b,deck)) { least=error; remove=k; }
            }
            if (!remove) {
                if (fixed.size()>cap+1ull) return false;
                break;
            }
            fixed.erase(fixed.begin()+remove);
        }
        ix=std::move(fixed);
        return true;
    }
};
}
std::vector<Vec> simplify(const std::vector<Vec>& path,const Options& opt,const Graph* graph,
                          std::span<const Id> pathFaces) {
    if (path.size()<2 || !opt.maxArrows) return {};
    // Split at the most significant bend first. Never spend an arrow on a very short leg:
    // Fusion Map culls it at ordinary zoom and adds a separate destination pin for each leg.
    std::vector<std::size_t> ix{0,path.size()-1};
    while (ix.size()<=std::clamp<Id>(opt.maxArrows,1,32)) {
        float best=opt.tolerance;
        std::size_t which=0,index=0;
        for (std::size_t k=1;k<ix.size();++k) {
            auto a=path[ix[k-1]],b=path[ix[k]],d=b-a;
            float den=d.x*d.x+d.y*d.y;
            for (std::size_t i=ix[k-1]+1;i<ix[k];++i) {
                auto v=path[i]-a;
                if (horizontal(v)<opt.minLeg || horizontal(path[i]-b)<opt.minLeg) continue;
                float t=den>0 ? std::clamp((v.x*d.x+v.y*d.y)/den,0.f,1.f) : 0;
                float error=horizontal(v-d*t);
                if (error>best) { best=error; which=k; index=i; }
            }
        }
        if (!which) break;
        ix.insert(ix.begin()+which,index);
    }
    if (graph && graph->stats.waterCells &&
            !CrossingGuard(path,*graph,pathFaces).constrain(ix,std::clamp<Id>(opt.maxArrows,1,32)))
        return {};
    std::vector<Vec> arrows;
    for (auto i:ix) arrows.push_back(path[i]);
    return arrows;
}
namespace {
std::string idFor(Id index) { return std::format("RoadsBetweenFO4.preview.{:02}",index); }
Json point(Id world,Vec p) { return {{"world",world},{"x",p.x},{"y",p.y}}; }
}
bool Bridge::send(const std::string& json, Reply fn) const {
    Message m{type,version,json.data(),static_cast<Id>(json.size()),0,fn};
    return dispatch_(m) && m.accepted==1;
}
bool Bridge::pick(Id seq,Reply reply,const lang::Text& strings) const {
    return reply && send(Json{{"op","pickDestination"},{"version",version},{"sequence",seq},
        {"title",strings.get("map.title","Route preview")},{"label",strings.get("map.label","Roads Between")}}.dump(),reply);
}
bool Bridge::withdraw(Id seq) const {
    return send(Json{{"op","pickClose"},{"version",version},{"sequence",seq}}.dump());
}
bool Bridge::clear() {
    Id retained=0;
    for (Id i=0;i<count_;++i) {
        if (!send(Json{{"op","routeClear"},{"version",version},{"id",idFor(i)}}.dump())) retained=i+1;
    }
    count_=retained;
    return count_==0;
}
bool Bridge::draw(Id world,const std::vector<Vec>& points,const std::string& name,const lang::Text& strings) {
    if (!world || points.size()<2 || points.size()>33 || !clear()) return false;
    for (Id i=0;i+1<points.size();++i) {
        const bool last=i+2==points.size();
        const auto label=last ? (!name.empty() && name.size()<=95 ? name : strings.get("map.destination","Destination")) :
            std::format("{} {}/{}",strings.get("map.turn","Turn"),i+1,points.size()-1);
        Json route{{"op","route"},{"version",version},{"id",idFor(i)},{"label",strings.get("map.label","Roads Between")},
            {"from",point(world,points[i])},{"to",point(world,points[i+1])},{"toLabel",label}};
        if (!send(route.dump(-1,' ',false,Json::error_handler_t::replace))) {
            clear();
            return false;
        }
        ++count_;
    }
    return true;
}
} // namespace rb::fusion

