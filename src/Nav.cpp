#include "Nav.h"
#include "Residents.h"
#include <Windows.h>
#include <zlib.h>

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstring>
#include <format>
#include <limits>
#include <numeric>
#include <queue>
#include <span>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace rb {
float length(Vec a) { return std::sqrt(a.x*a.x + a.y*a.y + a.z*a.z); }
float horizontal(Vec a) { return std::sqrt(a.x*a.x + a.y*a.y); }

namespace {
using Bytes = std::span<const unsigned char>;
using U16 = std::uint16_t;
using I16 = std::int16_t;
using U64 = std::uint64_t;
constexpr Id none = 0xffffffffu;
constexpr Id dead = 0x20, zipped = 0x40000;
constexpr Id tag(const char (&s)[5]) { return s[0] | s[1]<<8 | s[2]<<16 | s[3]<<24; }
void check(bool condition, const char* what) {
    if (!condition) throw std::runtime_error(what);
}
void tick(const Cancel& stop) {
    if (stop && stop()) throw std::runtime_error("cancelled");
}
template<class T = Id> T read(Bytes b, std::size_t off) {
    check(off <= b.size() && sizeof(T) <= b.size()-off, "truncated value");
    T value;
    std::memcpy(&value, b.data()+off, sizeof(T));
    return value;
}
std::string lower(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c += 'a'-'A';
    return s;
}
std::string filename(const File& f) {
    auto name = f.path.filename().u8string();
    return {reinterpret_cast<const char*>(name.data()), name.size()};
}
class Mapping {
    struct Handle {
        HANDLE h{};
        ~Handle() { if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    } file, map;
public:
    Bytes bytes;
    U64 stamp{};
    Mapping(const Mapping&) = delete;
    explicit Mapping(const std::filesystem::path& path) {
        file.h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                             nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        check(file.h != INVALID_HANDLE_VALUE, "cannot open plugin in Data");
        LARGE_INTEGER size{};
        FILETIME time{};
        check(GetFileSizeEx(file.h, &size) && size.QuadPart >= 24 &&
              GetFileTime(file.h, nullptr, nullptr, &time), "cannot stat plugin");
        stamp = static_cast<U64>(time.dwHighDateTime) << 32 | time.dwLowDateTime;
        map.h = CreateFileMappingW(file.h, nullptr, PAGE_READONLY, 0, 0, nullptr);
        check(map.h != nullptr, "mapping failed");
        auto* ptr = static_cast<const unsigned char*>(MapViewOfFile(map.h, FILE_MAP_READ, 0, 0, 0));
        check(ptr != nullptr, "mapping view failed");
        bytes = {ptr, static_cast<std::size_t>(size.QuadPart)};
    }
    ~Mapping() { if (!bytes.empty()) UnmapViewOfFile(bytes.data()); }
};
template<class Callback> void fields(Bytes data, Callback callback) {
    std::optional<Id> extended;
    while (!data.empty()) {
        const Id key = read(data,0);
        auto n = extended.value_or(read<U16>(data,4));
        extended.reset();
        data = data.subspan(6);
        check(n <= data.size(), "truncated subrecord");
        if (key == tag("XXXX")) {
            check(n == 4, "invalid XXXX");
            extended = read(data,0);
        } else callback(key, data.first(n));
        data = data.subspan(n);
    }
    check(!extended, "dangling XXXX");
}
Bytes body(Bytes b, std::size_t off, std::vector<unsigned char>& storage) {
    const auto size = read(b,off+4), flags = read(b,off+8);
    check(b.size()-off >= 24 && size <= b.size()-off-24, "invalid record bounds");
    auto p = b.subspan(off+24,size);
    if (!(flags & zipped)) return p;
    uLongf count = read(p,0);
    check(count && count <= 128u*1024*1024, "compressed record too large");
    storage.resize(count);
    check(uncompress(storage.data(), &count, p.data()+4, size-4) == Z_OK && count == storage.size(),
          "invalid compressed record");
    return storage;
}
struct Source {
    File file;
    std::size_t size{};
    U64 stamp{};
    std::vector<Id> slots;
    Id resolve(Id local) const {
        if (!local || (local>>24) >= slots.size()) return 0;
        const Id prefix = slots[local>>24];
        if (prefix == none || ((prefix>>24)==0xFE && (local & 0x00fff000))) return 0;
        return prefix | (local & 0x00ffffff);
    }
};
struct Entry {
    std::size_t offset;
    Id file, id, world, kind, flags, cell;
};
struct Water {
    float level{-1.e20f};
    std::unordered_map<U64,float> cells;
    static U64 key(int x, int y) { return (U64(Id(x))<<32) | Id(y); }
    float at(Vec p) const {
        auto it = cells.find(key(static_cast<int>(std::floor(p.x/4096.f)),static_cast<int>(std::floor(p.y/4096.f))));
        return it == cells.end() ? level : it->second;
    }
};
} // namespace


// Only the current exterior's persistent markers may be selected on a ride.
// A default XLKR may point into CELL (e.g. the Railroad HQ or the Institute).
// Never infer an interior's map position from a nearby exterior NAVM triangle.
struct Marker {
    Vec pos{};
    Id link{};
    bool invalid{};
};
struct ReferenceChange {
    Id ref{}, world{};
    std::optional<Marker> marker;
};
namespace {
std::optional<Marker> markerRecord(Bytes bytes,const Source& src) {
    Marker point;
    bool marker=false,position=false;
    fields(bytes,[&](Id key,Bytes field){
        if(key==tag("XMRK"))marker=true;
        if(key==tag("DATA") && field.size()==24){
            point.pos=read<Vec>(field,0);
            position=length(point.pos)<1.e8f;
        }
        if(key!=tag("XLKR"))return;
        if(field.empty() || field.size()%8){point.invalid=true;return;}
        for(std::size_t offset=0;offset<field.size();offset+=8){
            if(read(field,offset)!=0)continue; // keyword links do not replace the default arrival
            const Id ref=src.resolve(read(field,offset+4));
            if(!ref || (point.link && point.link!=ref))point.invalid=true;
            point.link=ref;
        }
    });
    return marker && position?std::optional{point}:std::nullopt;
}
}
struct Catalog::Data {
    std::vector<Source> sources;
    std::unordered_map<Id,Entry> winners;
    std::unordered_map<Id,float> nvmi;
    std::unordered_map<Id,Site> triggers;
    std::unordered_map<Id,Id> exteriorRefs;
    std::unordered_map<Id,Marker> markers;
    Addons addons;
    std::unordered_map<Id,std::vector<Resident>> locals;
    Log logger;
    void say(const std::string& s) const { if (logger) logger(s); }
};

namespace {
// A reference is evidence only. No placed actor or package is ever moved,
// enabled, cloned as a reference, or asked to start its original quest.
std::string editorID(Bytes value) {
    const auto end=std::find(value.begin(),value.end(),0);
    return end-value.begin()<=256?lower(std::string(value.begin(),end)):std::string{};
}
void populationRecord(residents::Index& patch,Id kind,Id id,Id flags,Id world,
        const Source& src,Bytes mapped,std::size_t offset,std::vector<unsigned char>& scratch) {
    using namespace residents;
    // A deletion, an unresolvable dependency or a malformed override must also
    // replace the older candidate. Do not lose a valid NAVM to a bad NPC record.
    try {
        const bool removed=(flags&(dead|0x800u|0x1000u))!=0;
        if (kind==tag("ACHR")) {
            auto& out=patch.refs[id];
            out={};
            if (removed || (flags&0x200) || !world) return; // starts dead
            Placement ref{world};
            ref.persistent=(flags&0x400)!=0;
            bool placed=false,skip=false;
            fields(body(mapped,offset,scratch),[&](Id key,Bytes d) {
                if (key==tag("NAME") && d.size()==4 && !ref.actor) ref.actor=src.resolve(read(d,0));
                else if (key==tag("DATA") && d.size()==24 && !placed) {
                    ref.point=read<Vec>(d,0);
                    placed=length(ref.point)<1.e7f;
                } else if (key!=tag("XLCM") || d.size()!=4 || read(d,0)>2) skip=true;
                // Reject EDID, XESP, VMAD, XLKR, ownership, scripted zones, ragdolls
                // and unknown reference data rather than guessing their semantics.
            });
            if (!skip && placed && ref.actor) out=ref;
        } else if (kind==tag("NPC_")) {
            auto& out=patch.bases[id];
            out={};
            if (removed) return;
            Base npc;
            bool ok=true,traits=false;
            Id directed{};
            fields(body(mapped,offset,scratch),[&](Id key,Bytes d) {
                if (key==tag("EDID")) npc.editor=editorID(d);
                else if (key==tag("ACBS")) {
                    if (traits || d.size()<16) {ok=false;return;}
                    npc.flags=read(d,0);
                    npc.mask=read<U16>(d,14);
                    npc.level=std::max(1,int(read<U16>(d,npc.flags&0x80?8:6)));
                    traits=true;
                } else if (key==tag("VMAD")) ok=false;
                else if (key==tag("AIDT")) npc.aggression=read<unsigned char>(d,0);
                else if (key==tag("SNAM") && read<std::int8_t>(d,4)>=0) {
                    const Id faction=src.resolve(read(d,0));
                    if (!faction || npc.factions.size()>=64) ok=false;
                    else npc.factions.push_back(faction);
                } else if (key==tag("TPLT")) {
                    npc.parent=src.resolve(read(d,0));
                    if (!npc.parent) ok=false;
                } else if (key==tag("TPTA")) {
                    // Different per-component templates can override the list's
                    // disposition, stats or scripts. Only follow a single source.
                    if (d.size()!=52) ok=false;
                    else for (int i=0;i<13;++i) {
                        const auto raw=read(d,i*4);
                        if (!raw) continue;
                        const auto target=src.resolve(raw);
                        if (!target || (directed && directed!=target)) ok=false;
                        directed=target;
                    }
                }
            });
            npc.valid=ok && traits && !npc.editor.empty() && (!directed || directed==npc.parent) &&
                (!npc.mask || npc.parent) && !(npc.flags&0xA0004826u); // preset, unique, essential, protected, summoned, ghost, invulnerable
            out=std::move(npc);
        } else if (kind==tag("LVLN")) {
            auto& out=patch.lists[id];
            out={};
            if (removed) return;
            List list;
            bool ok=true;
            int count=-1;
            fields(body(mapped,offset,scratch),[&](Id key,Bytes d) {
                if (key==tag("EDID")) list.editor=editorID(d);
                else if (key==tag("LLCT")) count=read<unsigned char>(d,0);
                else if (key==tag("LVLO") && d.size()==12 && list.entries.size()<255) {
                    const auto level=read<U16>(d,0);
                    const auto target=src.resolve(read(d,4));
                    if (target && read<U16>(d,8)==1) list.entries.push_back({target,std::max(1,int(level))});
                    else ok=false;
                } else if (key==tag("LVLD") || key==tag("LVLM")) {
                    if (read<unsigned char>(d,0)!=0) ok=false;
                } else if (key!=tag("OBND") && key!=tag("LVLF")) ok=false;
            });
            if (ok && count==int(list.entries.size()) && count>0 && !list.editor.empty()) out=std::move(list);
        } else if (kind==tag("FACT")) {
            auto& out=patch.factions[id];
            out.clear();
            if (removed) return;
            std::string editor;
            fields(body(mapped,offset,scratch),[&](Id key,Bytes d) {
                if (key==tag("EDID")) editor=editorID(d);
            });
            out=std::move(editor);
        } else if (kind==tag("QUST")) {
            auto& out=patch.quests[id];
            out.clear();
            if (removed) return;
            fields(body(mapped,offset,scratch),[&](Id key,Bytes d) {
                if (key==tag("ALFR") || key==tag("ALUA") || key==tag("ALCO")) {
                    if (auto target=src.resolve(read(d,0))) out.push_back(target);
                }
            });
        }
    } catch (const std::runtime_error&) {
        // Each candidate was cleared before decoding the winning record.
    }
}
// Do not start Story Manager events ourselves. Restrict discovery to ordinary
// RETriggerScript bases, including their uses in other worldspaces. Checkpoints,
// enable-parent gates, scripted ambushes, and secondary relays are not destinations.
std::optional<Site> siteRecord(Bytes bytes,const Source& src,Id id,Id world) {
    Site s{id,0,world};
    bool skip=false,position=false;
    fields(bytes,[&](Id key,Bytes field) {
        if (key==tag("NAME")) s.base=src.resolve(read(field,0));
        if (key==tag("DATA") && field.size()==24) {
            s.center=read<Vec>(field,0);
            position=true;
            if (std::abs(read<float>(field,12))>.01f || std::abs(read<float>(field,16))>.01f) skip=true;
            s.yaw=read<float>(field,20);
        }
        if (key==tag("XPRM") && field.size()>=32 && read(field,28)==1) s.half=read<Vec>(field,0);
        if (key==tag("XESP") || key==tag("XTEL")) skip=true;
        if (key==tag("VMAD")) {
            auto script=lower(std::string(field.begin(),field.end()));
            for (const auto* prop:{"offuntilplayerbeentodiamondcity","eventnum","triggeronload","encountertype"})
                if (script.contains(prop)) skip=true;
        }
    });
    if (!position || skip || !std::isfinite(s.yaw) || !(length(s.center)<1.e7f && length(s.half)<16384.f &&
        s.half.x>0 && s.half.y>0 && s.half.z>0)) return {};
    switch (s.base) {
        case 0x2e503:case 0x2e504:case 0x2e505:case 0x2dfe5:return s;
        default:return {};
    }
}
}

Catalog::Catalog(std::vector<File> active, Log log, Cancel stop) : data(std::make_shared<Data>()) {
    data->logger = std::move(log);
    std::unordered_map<std::string,Id> names;
    std::unordered_map<Id,std::string> used;
    for (const auto& f : active) {
        const auto name = lower(filename(f));
        check((f.prefix>>24) != 0xff && !(f.prefix & ((f.prefix>>24)==0xfe ? 0xfffu : 0xffffffu)), "invalid FormID prefix");
        check(names.emplace(name,f.prefix).second && used.emplace(f.prefix,name).second, "duplicate active plugin or index");
    }
    auto addon=[&](const char* name)->Id {
        const auto it=names.find(name);
        return it!=names.end() && it->second<0xFE000000u?it->second:0;
    };
    data->addons={addon("dlccoast.esm"),addon("dlcnukaworld.esm"),addon("dlcrobot.esm")};
    residents::Index indexData;
    std::vector<unsigned char> scratch;
    for (auto& file : active) {
        tick(stop);
        const auto name = filename(file);
        const Id index = static_cast<Id>(data->sources.size());
        Source src{std::move(file),0,0,{}};
        std::vector<Entry> changes;
        std::vector<std::pair<Id,float>> evidence;
        std::vector<Site> siteChanges;
        std::vector<ReferenceChange> refs;
        residents::Index areaChanges;
        try {
            Mapping m(src.file.path);
            src.size = m.bytes.size();
            src.stamp = m.stamp;
            const auto b = m.bytes;
            check(read(b,0)==tag("TES4"), "missing TES4");
            fields(body(b,0,scratch), [&](Id t, Bytes d) {
                if (t != tag("MAST")) return;
                const auto pos = std::find(d.begin(), d.end(), 0);
                const auto master = lower(std::string(d.begin(),pos));
                auto it = names.find(master);
                Id slot = it == names.end() ? none : it->second;
                if (src.slots.size() < src.file.masters.size()) {
                    auto compiled = src.file.masters[src.slots.size()];
                    if (compiled != none && used.contains(compiled)) {
                        check(slot == none || slot == compiled, "master order mismatch");
                        slot = compiled;
                    }
                }
                check(slot != none, "master missing from active list");
                src.slots.push_back(slot);
            });
            check(src.slots.size()<255, "master table too large");
            src.slots.push_back(src.file.prefix);
            std::size_t count = 0;
            auto walk = [&](auto&& self, std::size_t start, std::size_t end, Id world, Id cell, int depth, bool interior=false) -> void {
                check(depth <= 12, "GRUP recursion limit");
                for (auto i = start; i < end; ) {
                    if ((++count & 0x7fffu) == 0) tick(stop);
                    check(end-i >= 24, "short record header");
                    const Id kind=read(b,i), size=read(b,i+4), flags=read(b,i+8), raw=read(b,i+12);
                    if (kind == tag("GRUP")) {
                        check(size>=24 && size<=end-i, "invalid GRUP size");
                        if(interior || (raw==0 && flags==tag("CELL"))){
                            // Only track overrides moved into CELL. Do not add interior navmeshes.
                            if(raw!=10)self(self,i+24,i+size,0,0,depth+1,true);
                        } else if (raw == 0) {
                            if (flags==tag("WRLD") || flags==tag("NAVI") || flags==tag("NAVM") ||
                                flags==tag("NPC_") || flags==tag("LVLN") || flags==tag("FACT") || flags==tag("QUST"))
                                self(self,i+24,i+size,0,0,depth+1);
                        } else if (raw == 1) {
                            if (const auto w = src.resolve(flags)) self(self,i+24,i+size,w,0,depth+1);
                        } else if (world && raw!=10) {
                            // Exterior NAVM and CELL are in block/subblock or temporary groups.
                            self(self,i+24,i+size,world,(raw==6 || raw==9)?src.resolve(flags):cell,depth+1);
                        }
                        i += size;
                        continue;
                    }
                    check(size<=end-i-24, "record crosses parent group");
                    if(interior) {
                        if(kind==tag("REFR")) {
                            const auto id=src.resolve(raw);
                            if(id && data->exteriorRefs.contains(id))refs.push_back({id});
                        }
                    } else if (kind==tag("WRLD") || kind==tag("NAVM") || (kind==tag("CELL") && world) ||
                            (kind==tag("LAND") && world && cell)) {
                        if (Id id=src.resolve(raw)) changes.push_back({i,index,id,kind==tag("WRLD")?id:world,kind,flags,cell});
                    } else if (kind==tag("ACHR") || kind==tag("NPC_") || kind==tag("LVLN") ||
                               kind==tag("FACT") || kind==tag("QUST")) {
                        if (const Id id=src.resolve(raw))
                            populationRecord(areaChanges,kind,id,flags,world,src,b,i,scratch);
                    } else if (kind==tag("REFR") && world) {
                        // Most REFRs are static scenery. Only inspect persistent references
                        // and overrides of known trigger refs, without retaining whole cells.
                        const auto id=src.resolve(raw);
                        const bool known=id && data->triggers.contains(id);
                        if (id && ((flags&0x400u) || known || data->exteriorRefs.contains(id))) {
                            std::optional<Site> candidate;
                            ReferenceChange change{id};
                            if (!(flags&dead) && (flags&0x400u)) {
                                try {
                                    const auto bytes=body(b,i,scratch);
                                    if(!(flags&0x800u))candidate=siteRecord(bytes,src,id,world);
                                    change.marker=markerRecord(bytes,src);
                                    // Fusion Map may return an icon revealed since the start
                                    // of the game. Never promote disabled landing points.
                                    if(change.marker || !(flags&0x800u))change.world=world;
                                } catch(const std::runtime_error&) { /* drop malformed overrides */ }
                            }
                            refs.push_back(change);
                            if (candidate) siteChanges.push_back(*candidate);
                            else if (known) siteChanges.push_back({id});
                        }
                    } else if (kind == tag("NAVI") && !(flags & dead)) {
                        fields(body(b,i,scratch),[&](Id t, Bytes d) {
                            if (t != tag("NVMI") || d.size()<24) return;
                            Id id=src.resolve(read(d,0));
                            float fraction=read<float>(d,20);
                            if (id && fraction>=0 && fraction<=1) evidence.emplace_back(id,fraction);
                        });
                    }
                    i += 24ull+size;
                }
            };
            walk(walk,0,b.size(),0,0,0);
            data->sources.push_back(std::move(src));
            ++stats.plugins;
            indexData.merge(std::move(areaChanges));
            for (auto& e : changes) {
                const auto old = data->winners.find(e.id);
                if (old != data->winners.end() && old->second.kind!=e.kind) continue;
                if (e.kind==tag("NAVM")) {
                    if (old != data->winners.end()) ++stats.replaced;
                    if (e.flags & dead) ++stats.deleted;
                }
                data->winners.insert_or_assign(e.id,e);
            }
            for (auto [id,value]:evidence) data->nvmi[id]=value;
            for(const auto& change:refs) {
                if(change.world)data->exteriorRefs.insert_or_assign(change.ref,change.world);
                else data->exteriorRefs.erase(change.ref);
                if(change.marker)data->markers.insert_or_assign(change.ref,*change.marker);
                else data->markers.erase(change.ref);
            }
            for (const auto& site:siteChanges) {
                if (site.base) data->triggers.insert_or_assign(site.ref,site);
                else data->triggers.erase(site.ref);
            }
            data->say(std::format("[{:08X}] {}  records={} NVMI={}", data->sources.back().file.prefix, name, changes.size(), evidence.size()));
        } catch (const std::exception& e) {
            tick(stop);
            ++stats.partial;
            data->say("Skipped "+name+" - "+e.what());
        }
    }
    for (const auto& [id,e] : data->winners) {
        if (e.flags & dead) continue;
        if (e.kind==tag("WRLD")) ++stats.worlds;
        if (e.kind==tag("NAVM") && e.world) ++stats.meshes;
        if (e.kind==tag("CELL")) ++stats.cells;
    }
    stats.sites=data->triggers.size();
    // With a missing plugin, even the latest known actors might have been deleted
    // or redirected. Keep navigation and native triggers, suppress inferred groups.
    if (!stats.partial) data->locals=indexData.finish(data->addons,stop);
    for (const auto& [w,locals]:data->locals)
        data->say(std::format("Local candidates world={:08X} actor bases={}",w,locals.size()));
    data->say(std::format("Indexed {}/{} plugins, {} worlds, {} exterior meshes ({} replacements, {} deletions), {} cells, {} RE sites",
        stats.plugins, active.size(), stats.worlds, stats.meshes, stats.replaced, stats.deleted, stats.cells,stats.sites));
}

bool Catalog::allowsVehicleDestination(const Query& q) const {
    if(!q.ride.driving() || !q.pickedLocation)return true;
    if(!q.world || !q.knownZ)return false;
    auto local=[&](Id ref){
        const auto match=data->exteriorRefs.find(ref);
        return match!=data->exteriorRefs.end() && match->second==q.world;
    };
    // RouteLink returns the root world, projected XY and the original marker Z.
    // Match all three coordinates against actual root-world markers. Never match
    // by translated name. A missing or ambiguous marker cannot authorize entry.
    bool allowed=false;
    for(const auto& [ref,marker]:data->markers) {
        if(!local(ref) || !(length(marker.pos-q.end)<=.5f))continue;
        if(marker.invalid || (marker.link && !local(marker.link)))return false;
        if(allowed)return false;
        allowed=true;
    }
    return allowed;
}

Area Catalog::area(Id world) const {
    Area result{data->addons};
    if (auto it=data->locals.find(world);it!=data->locals.end()) result.residents=it->second;
    return result;
}

std::vector<Site> Catalog::sites(Id world) const {
    std::vector<Site> out;
    for (const auto& [id,site]:data->triggers) if (site.world==world) out.push_back(site);
    std::sort(out.begin(),out.end(),[](const Site& a,const Site& b){return a.ref<b.ref;});
    return out;
}

std::vector<Id> Catalog::worlds() const {
    std::vector<Id> out;
    for (const auto& [id,e] : data->winners)
        if (e.kind==tag("NAVM") && e.world && !(e.flags&dead)) out.push_back(e.world);
    std::ranges::sort(out);
    out.erase(std::unique(out.begin(),out.end()),out.end());
    std::erase_if(out,[&](Id w) {
        auto it=data->winners.find(w);
        return it==data->winners.end() || it->second.kind!=tag("WRLD") || (it->second.flags&dead);
    });
    return out;
}


namespace {
struct Face {
    Id v[3]{}, adj[3]{none,none,none};
    unsigned char back[3]{3,3,3}, type{};
};
static_assert(sizeof(Face)==28);
constexpr unsigned char blocked=1, preferred=2, waterFace=4;
struct Mesh {
    Id first{}, count{};
};
struct Remote {
    Id face, target;
    I16 other;
    unsigned char side, back;
};
struct Build {
    std::unordered_map<Id,Mesh> mesh;
    std::vector<Remote> links;
    Water water;
    std::unordered_map<Id,U64> cellKeys;
    std::unordered_set<U64> hasHeights;
};
bool sensible(Vec v) {
    return std::abs(v.x)<1e8f && std::abs(v.y)<1e8f && std::abs(v.z)<1e8f;
}
struct Decoder {
    Bytes b;
    Id takeId() { Id id=read(b,0); b=b.subspan(4); return id; }
    Bytes take(std::size_t n) {
        check(n<=b.size(),"truncated NVNM table");
        auto head=b.first(n);
        b=b.subspan(n);
        return head;
    }
    Bytes table(std::size_t stride) { return take(takeId()*stride); }
};
}

struct Graph::Data {
    std::unordered_map<U64,std::bitset<1089>> submerged;
    void land(Build& tmp,Id cell,Bytes b,Statistics& counts) {
        auto it=tmp.cellKeys.find(cell);
        if (it==tmp.cellKeys.end() || b.size()!=1096) return;
        const auto key=it->second;
        auto water=tmp.water.cells.find(key);
        float level=water==tmp.water.cells.end()?tmp.water.level:water->second;
        float base=read<float>(b,0);
        if (!std::isfinite(base) || level < -1e6f) return;
        std::bitset<1089> mask;
        for (int y=0;y<33;++y) {
            base+=read<std::int8_t>(b,4+y*33);
            float height=base;
            for (int x=0;x<33;++x) {
                if (x) height+=read<std::int8_t>(b,4+y*33+x);
                if (height*8.f<level) mask.set(y*33+x);
            }
        }
        if (mask.any()) submerged[key]=mask;
        tmp.hasHeights.insert(key);
        ++counts.land;
    }
    std::vector<Vec> vertices;
    std::vector<Face> faces;
    Vec center(Id i) const {
        const auto& v=faces[i].v;
        return (vertices[v[0]]+vertices[v[1]]+vertices[v[2]])*(1.f/3.f);
    }
    Vec mid(Id i, int k) const {
        const auto& v=faces[i].v;
        return (vertices[v[k]]+vertices[v[(k+1)%3]])*.5f;
    }
    // Independent mod worlds sometimes supply NAVM without a corresponding LAND record.
    // In those cells fall back to the actual wet triangle footprint, never an extrapolated shore.
    void wetFootprint(const Face& face,const Build& tmp) {
        const auto a=vertices[face.v[0]],b=vertices[face.v[1]],c=vertices[face.v[2]];
        const float x0=std::min({a.x,b.x,c.x}),x1=std::max({a.x,b.x,c.x});
        const float y0=std::min({a.y,b.y,c.y}),y1=std::max({a.y,b.y,c.y});
        if (x1-x0>8192 || y1-y0>8192) return;
        auto cell=[](float v){return static_cast<int>(std::floor(v/4096.f));};
        auto cross2=[](Vec u,Vec v){return u.x*v.y-u.y*v.x;};
        const auto u=b-a,v=c-a;
        const auto area=cross2(u,v);
        if (std::abs(area)<.0001f) return;
        for (int cy=cell(y0);cy<=cell(y1);++cy) for (int cx=cell(x0);cx<=cell(x1);++cx) {
            const auto key=Water::key(cx,cy);
            if (tmp.hasHeights.contains(key)) continue;
            auto& mask=submerged[key];
            const float left=cx*4096.f,bottom=cy*4096.f;
            auto grid=[](float offset){return std::clamp(static_cast<int>(std::round(offset/128.f)),0,32);};
            for (int y=grid(y0-bottom);y<=grid(y1-bottom);++y) {
                for (int x=grid(x0-left);x<=grid(x1-left);++x) {
                    if (mask.test(y*33+x)) continue;
                    const Vec w=Vec{left+128*x,bottom+128*y,0}-a;
                    const auto s=cross2(w,v)/area,t=cross2(u,w)/area;
                    if (s>=0 && t>=0 && s+t<=1) mask.set(y*33+x);
                }
            }
        }
    }
    void decode(const Source& src, Id id, Bytes b, float evidence, Build& tmp, Statistics& stats) {
        check(read(b,0)==15 && src.resolve(read(b,8))==stats.world,"unsupported NVNM version or parent");
        Decoder stream{b.subspan(16)};
        auto verts=stream.table(12), tris=stream.table(21), links=stream.table(11);
        const auto nv=static_cast<Id>(verts.size()/12), nt=static_cast<Id>(tris.size()/21);
        check(nv<=65535 && nt<=65535,"unreasonable NVNM counts");
        for (int stride : {10,8,4,18}) stream.table(stride);
        auto div=stream.takeId();
        check(div<=256,"invalid NAVM grid");
        stream.take(32);
        for (Id k=0; k<div*div; ++k) stream.table(2);
        check(stream.b.empty(),"unexpected NVNM tail");
        const auto vi=static_cast<Id>(vertices.size()), base=static_cast<Id>(faces.size());
        check(vertices.size()+nv<=16'000'000 && faces.size()+nt<=12'000'000,"world exceeds memory limit");
        Id extra=0, legacy=0;
        for (Id j=0; j<nv; ++j) check(sensible(read<Vec>(verts,j*12)), "invalid NAVM vertex");
        for (Id j=0; j<nt; ++j) {
            auto p=tris.subspan(21*j,21);
            for (int k=0;k<3;++k) check(read<U16>(p,k*2)<nv,"invalid vertex index");
            extra += (p[16]&2)!=0;
            legacy += (read<U16>(p,17)&64)!=0;
        }
        // NVMI is checked on the individual winning mesh, so a legacy patch can coexist with FO4 records.
        const bool modern=nt && std::abs(float(extra)/nt-evidence)<1e-6f;
        const bool old=nt && std::abs(float(legacy)/nt-evidence)<1e-6f;
        const bool useExtra = modern && (!old || (extra>0 && extra==legacy));
        const bool useLegacy = old && !modern;
        if (useExtra) ++stats.modern;
        else if (useLegacy) ++stats.legacy;
        else ++stats.uncertain;
        tmp.mesh.emplace(id,Mesh{base,nt});
        vertices.resize(vi+nv);
        if (nv) std::memcpy(vertices.data()+vi,verts.data(),verts.size());
        faces.resize(base+nt);
        for (Id j=0; j<nt; ++j) {
            auto p=tris.subspan(21*j,21);
            const auto flags=read<U16>(p,17);
            auto& f=faces[base+j];
            bool isPreferred = (useExtra && (p[16]&2)) || (useLegacy && (flags&64));
            bool wet = (!useLegacy && (p[16]&4)) || (!useExtra && (flags&512));
            if (flags&8) f.type=blocked;
            else if (wet) f.type=blocked|waterFace;
            else if (isPreferred) f.type=preferred;
            for (int k=0;k<3;++k) {
                f.v[k]=vi+read<U16>(p,k*2);
                I16 index=read<I16>(p,6+k*2);
                if (index<0) continue;
                if (flags & (1<<k)) {
                    if (std::size_t(index)>=links.size()/11) continue;
                    auto link=links.subspan(11*index,11);
                    if (read(link,0)==0 && link[10]<3) {
                        tmp.links.push_back({base+j,src.resolve(read(link,4)),read<I16>(link,8),
                            static_cast<unsigned char>(k),link[10]});
                    }
                } else if (static_cast<Id>(index)<nt) f.adj[k]=base+index;
            }
        }
        ++stats.meshes;
    }


    void connect(Build& tmp, Statistics& stats, const Cancel& stop) {
        for (auto& link:tmp.links) {
            auto it=tmp.mesh.find(link.target);
            if (it==tmp.mesh.end() || link.other<0 || static_cast<Id>(link.other)>=it->second.count) continue;
            Face& f=faces[link.face];
            f.adj[link.side]=it->second.first+link.other;
            f.back[link.side]=link.back;
        }
        for (Id i=0; i<faces.size(); ++i) {
            if ((i & 0xffffu)==0) tick(stop);
            auto& f=faces[i];
            Vec pos=center(i);
            if (f.type!=blocked && pos.z<tmp.water.at(pos)) f.type=blocked|waterFace;
            if (f.type&waterFace) wetFootprint(f,tmp);
            if (f.type & blocked) continue;
            ++stats.dry;
            if (f.type & preferred) ++stats.preferred;
        }
        std::erase_if(submerged,[](const auto& pair){return pair.second.none();});
        stats.waterCells=submerged.size();
        // Keep an edge iff both triangles explicitly agree on the same portal and its 3D geometry.
        for (Id i=0;i<faces.size();++i) {
            if ((i & 0xffffu)==0) tick(stop);
            Face& f = faces[i];
            for (int k=0;k<3;++k) {
                Id j=f.adj[k];
                if (j==none) continue;
                Face& g=faces[j];
                if (i==j || ((f.type|g.type)&blocked)) { f.adj[k]=none; continue; }
                auto& s=f.back[k];
                if (s==3) for (unsigned char h=0;h<3;++h) if (g.adj[h]==i) { s=h; break; }
                if (s==3 || g.adj[s]!=i || (g.back[s]!=3 && g.back[s]!=k) ||
                    length(vertices[f.v[k]]-vertices[g.v[(s+1)%3]])>64.f ||
                    length(vertices[f.v[(k+1)%3]]-vertices[g.v[s]])>64.f ||
                    length(mid(i,k)-mid(j,s))>16.f) {
                    f.adj[k]=none;
                    continue;
                }
                g.back[s]=static_cast<unsigned char>(k);
                if (i<j) ++stats.edges;
            }
        }
        stats.triangles=faces.size();
    }
};

bool Graph::overWater(Vec p) const {
    if (!data || !sensible(p)) return false;
    int x=static_cast<int>(std::floor(p.x/4096.f)),y=static_cast<int>(std::floor(p.y/4096.f));
    auto it=data->submerged.find(Water::key(x,y));
    if (it==data->submerged.end()) return false;
    int dx=std::clamp(static_cast<int>(std::round((p.x-4096.f*x)/128.f)),0,32);
    int dy=std::clamp(static_cast<int>(std::round((p.y-4096.f*y)/128.f)),0,32);
    return it->second.test(dy*33+dx);
}

Graph Catalog::build(Id world, Cancel stop) const {
    tick(stop);
    Graph graph;
    auto& counts=graph.stats;
    counts.world=world;
    graph.data=std::make_shared<Graph::Data>();
    auto& g=*graph.data;
    auto parent=data->winners.find(world);
    check(parent!=data->winners.end() && parent->second.kind==tag("WRLD") && !(parent->second.flags&dead),
          "unknown or deleted world");
    std::vector<Entry> records;
    std::size_t meshes=0;
    for (const auto& [id,r]:data->winners) if (r.world==world && !(r.flags&dead)) {
        records.push_back(r);
        if (r.kind==tag("NAVM")) ++meshes;
    }
    check(meshes>0,"world has no exterior NAVM");
    std::ranges::sort(records,[](const auto& a,const auto& b) {
        // Resolve all winning CELL water heights before interpreting the winning LAND records.
        if ((a.kind==tag("LAND"))!=(b.kind==tag("LAND"))) return b.kind==tag("LAND");
        return a.file!=b.file ? a.file<b.file : a.offset<b.offset;
    });
    g.faces.reserve(std::min<std::size_t>(meshes*512,4'000'000));
    g.vertices.reserve(std::min<std::size_t>(meshes*320,3'000'000));
    Build tmp;
    std::vector<unsigned char> scratch;
    Id current=none;
    std::unique_ptr<Mapping> view;
    std::size_t steps=0;
    for (const Entry& e:records) {
        if ((++steps&63)==0) tick(stop);
        const Source& source=data->sources.at(e.file);
        if (current!=e.file) {
            current=e.file;
            view=std::make_unique<Mapping>(source.file.path);
            check(view->stamp==source.stamp && view->bytes.size()==source.size, "active plugin changed on disk, restart required");
        }
        try {
            Bytes nvnm{};
            std::optional<U64> cell;
            float level=1e30f;
            fields(body(view->bytes,e.offset,scratch),[&](Id t, Bytes d) {
                if (e.kind==tag("LAND") && t==tag("VHGT")) g.land(tmp,e.cell,d,counts);
                if (e.kind==tag("NAVM") && t==tag("NVNM")) nvnm=d;
                if (e.kind==tag("WRLD") && t==tag("DNAM") && d.size()>=8) {
                    const float v=read<float>(d,4);
                    if (std::abs(v)<1e6f) tmp.water.level=v;
                }
                if (e.kind!=tag("CELL")) return;
                if (t==tag("XCLC") && d.size()>=8) cell=Water::key(read<int>(d,0),read<int>(d,4));
                if (t==tag("XCLW") && d.size()>=4) level=read<float>(d,0);
            });
            if (cell) {
                tmp.cellKeys[e.id]=*cell;
                if (std::abs(level)<1e6f) tmp.water.cells[*cell]=level;
                else tmp.water.cells.erase(*cell);
            }
            if (e.kind==tag("NAVM")) {
                auto it=data->nvmi.find(e.id);
                g.decode(source,e.id,nvnm,it==data->nvmi.end()?-1.f:it->second,tmp,counts);
            }
        } catch (const std::runtime_error& error) {
            ++counts.skipped;
            if (counts.skipped<=6) data->say(std::format("Skipped {:08X} in {} - {}",e.id,filename(source.file),error.what()));
        }
    }
    view.reset();
    check(!g.faces.empty(),"no usable v15 navigation mesh in world");
    g.connect(tmp,counts,stop);
    data->say(std::format("Bridge check: LAND={} cells with water={}",counts.land,counts.waterCells));
    data->say(std::format("WRLD {:08X}: meshes={} faces={} dry={} pref={} edges={} skipped={} extra={} legacy={} undecided={}",
        world,counts.meshes,counts.triangles,counts.dry,counts.preferred,counts.edges,counts.skipped,counts.modern,counts.legacy,counts.uncertain));
    return graph;
}


namespace {
float dot2(Vec a, Vec b) { return a.x*b.x+a.y*b.y; }
float cross(Vec a, Vec b) { return a.x*b.y-a.y*b.x; }
// Project onto the horizontal footprint, retaining interpolated mesh height for stacked floors.
Vec project(Vec p,Vec a,Vec b,Vec c) {
    Vec u=b-a,v=c-a,w=p-a;
    float den=cross(u,v);
    if (std::abs(den)>1.e-5f) {
        float s=cross(w,v)/den,t=cross(u,w)/den;
        if (s>=0 && t>=0 && s+t<=1.f) return a+u*s+v*t;
    }
    Vec best=a;
    auto edge=[&](Vec x,Vec y) {
        Vec d=y-x;
        float len=dot2(d,d);
        if (len<=1.e-6f) return;
        Vec candidate=x+d*std::clamp(dot2(p-x,d)/len,0.f,1.f);
        if (dot2(candidate-p,candidate-p)<dot2(best-p,best-p)) best=candidate;
    };
    edge(a,b); edge(b,c); edge(c,a);
    return best;
}
struct Anchor {
    Id face{none};
    Vec pos{};
    float score{std::numeric_limits<float>::max()};
};
struct Step {
    float sum, cost;
    Id face;
    bool operator<(const Step& other) const {
        return sum>other.sum || (sum==other.sum && face>other.face);
    }
};
}
bool Graph::nearDeck(Vec point,Id pathFace) const {
    if (!data || pathFace>=data->faces.size() || !sensible(point)) return false;
    // Stay on the route's connected surface. A nearby island, parallel bridge or a deck
    // on another level must not provide support for a shortcut across the river.
    const auto& g=*data;
    std::array<Id,128> queue;
    queue[0]=pathFace;
    std::size_t start=0,end=1;
    for (int ring=0;ring<=9 && start<end;++ring) {
        const auto layer=end;
        while (start<layer) {
            const auto& f=g.faces[queue[start++]];
            if (f.type&blocked) continue;
            Vec offset=project(point,g.vertices[f.v[0]],g.vertices[f.v[1]],g.vertices[f.v[2]])-point;
            if (dot2(offset,offset)<=deckGap*deckGap && std::abs(offset.z)<=256) return true;
            if (ring==9 || dot2(offset,offset)>960.f*960.f) continue;
            for (auto j:f.adj) {
                if (j==none || end==queue.size()) continue;
                auto limit=queue.begin()+end;
                if (std::find(queue.begin(),limit,j)==limit) queue[end++]=j;
            }
        }
    }
    return false;
}
namespace {
// Take a different branch at a real junction and rejoin farther along the
// original chain. A spur ending at the same junction is not a detour.
// Never alter the chosen anchors, cross a blocked face or draw a chord
// through terrain. The unmodified A* result is the fallback.
void tryWrongTurn(const Graph::Data& g,const Query& q,const std::vector<Id>& path,
                  Result& base,const Cancel& stop) {
    if (path.size()<12 || base.distance<120.f*70 || !q.ride.onFoot() || q.turn<1 || q.turn>3) return;
    std::unordered_map<Id,std::size_t> onRoute;
    onRoute.reserve(path.size());
    for (std::size_t i=0;i<path.size();++i) onRoute.emplace(path[i],i);
    std::vector<std::size_t> forks;
    for (std::size_t i=2;i+5<path.size();++i) {
        const auto& f=g.faces[path[i]];
        if (std::ranges::any_of(f.adj,[&](Id j){return j!=none && !onRoute.contains(j) &&
            !(g.faces[j].type&blocked);})) forks.push_back(i);
    }
    if (forks.empty()) return;
    const float cap=std::min(300.f*70,base.distance*(.25f-.05f*q.turn));
    const float target=cap*.65f;
    const float least=std::min(20.f*70,cap*.4f);
    struct Reach {float cost{},length{};Id parent=none;};
    std::unordered_map<Id,Reach> reached;
    Result best;
    float score=std::numeric_limits<float>::max();
    // Rebuild only confirmed candidates. This is the very same sequence
    // of entry/exit portals used by the usual path reconstruction.
    auto consider=[&](std::size_t a,std::size_t b,Id tail) {
        Result candidate;
        auto append=[&](Vec p,Id face) {
            if (!candidate.path.empty()) {
                const auto d=length(candidate.path.back()-p);
                if (d<.001f) return;
                candidate.distance+=d;
                if (g.faces[face].type&preferred) candidate.preferred+=d;
            }
            candidate.path.push_back(p);
            candidate.pathFaces.push_back(face);
        };
        Id last=path.back();
        append(base.path.back(),last);
        auto cross=[&](Id to) {
            const auto& f=g.faces[last];
            for (unsigned char k=0;k<3;++k) if (f.adj[k]==to && f.back[k]<3) {
                append(g.mid(last,k),last);
                append(g.mid(to,f.back[k]),to);
                last=to;
                return true;
            }
            return false;
        };
        for (auto i=path.size()-1;i>b;--i) if (!cross(path[i-1])) return;
        for (Id j=tail;j!=path[a];j=reached.at(j).parent) if (!cross(j)) return;
        if (!cross(path[a])) return;
        for (auto i=a;i>0;--i) if (!cross(path[i-1])) return;
        append(base.path.front(),path.front());
        const float extra=candidate.distance-base.distance;
        if (!std::isfinite(extra) || extra<least || extra>cap) return;
        const auto penalty=std::max(0.f,base.preferred-candidate.preferred);
        const auto rating=std::abs(extra-target)+penalty;
        if (rating>=score) return;
        score=rating;
        best=std::move(candidate);
    };
    // Keep the secondary search local even on a large modded world.
    const auto tries=std::min<std::size_t>(10,forks.size());
    const auto offset=std::size_t(q.turnSeed)%forks.size();
    for (std::size_t trial=0;trial<tries && score>target*.1f;++trial) {
        tick(stop);
        const auto a=forks[(offset+trial*forks.size()/tries)%forks.size()];
        reached.clear();
        reached.emplace(path[a],Reach{});
        std::priority_queue<Step> pending;
        pending.push({0,0,path[a]});
        unsigned visits=0,checks=0;
        while (!pending.empty() && visits<2400 && checks<24) {
            const auto node=pending.top();
            pending.pop();
            const auto at=reached.at(node.face);
            if (node.cost!=at.cost) continue;
            if ((++visits&511U)==0) tick(stop);
            const auto& f=g.faces[node.face];
            for (unsigned char k=0;k<3;++k) {
                const auto j=f.adj[k];
                if (j==none || j==at.parent || f.back[k]>=3 || (g.faces[j].type&blocked)) continue;
                const auto x=g.mid(node.face,k),y=g.mid(j,f.back[k]);
                const auto d=length(g.center(node.face)-x)+length(x-y)+length(y-g.center(j));
                const auto dist=at.length+d;
                if (dist>cap*3.f+70*60) continue;
                if (auto it=onRoute.find(j);it!=onRoute.end()) {
                    if (it->second>a+2 && node.face!=path[a] && dist>=least) {
                        ++checks;
                        consider(a,it->second,node.face);
                    }
                    continue;
                }
                const auto cost=at.cost+d*((g.faces[j].type&preferred)?1.f:std::min(q.offRoad(),3.f));
                if (auto it=reached.find(j);it!=reached.end() && it->second.cost<=cost) continue;
                reached[j]={cost,dist,node.face};
                pending.push({cost,cost,j});
            }
        }
        base.visited+=visits;
    }
    if (best.path.empty()) return;
    base.extra=best.distance-base.distance;
    base.distance=best.distance;
    base.preferred=best.preferred;
    base.path=std::move(best.path);
    base.pathFaces=std::move(best.pathFaces);
    std::reverse(base.path.begin(),base.path.end());
    std::reverse(base.pathFaces.begin(),base.pathFaces.end());
}
} // namespace

Result Graph::find(const Query& q, Cancel stop) const {
    Result r;
    auto fail=[&](std::string error) {
        r.error=std::move(error);
        r.path.clear();
        r.pathFaces.clear();
        return r;
    };
    if (!data || q.world!=stats.world || !q.world) return fail("wrong world");
    if (!q.ride.onFoot() && !q.ride.driving()) return fail("unsupported ride");
    const bool flying=q.ride.mode==Transport::air;
    if (!sensible(q.start) || !sensible(q.end) || !(q.roadBias>=1 && q.roadBias<=15) ||
        !(q.maxSnap>=32 && q.maxSnap<=4096)) return fail("invalid coordinates or settings");
    const auto& g=*data;
    Anchor start,end;
    const float radius=q.maxSnap;
    for (Id i=0;i<g.faces.size();++i) {
        if ((i & 0xffffu)==0) tick(stop);
        const auto& f=g.faces[i];
        if (f.type & blocked) continue;
        const Vec a=g.vertices[f.v[0]],b=g.vertices[f.v[1]],c=g.vertices[f.v[2]];
        const float loX=std::min({a.x,b.x,c.x}),hiX=std::max({a.x,b.x,c.x});
        const float loY=std::min({a.y,b.y,c.y}),hiY=std::max({a.y,b.y,c.y});
        auto consider=[&](Vec p,bool z,float limit,Anchor& anchor) {
            if (p.x<loX-limit || p.x>hiX+limit || p.y<loY-limit || p.y>hiY+limit) return;
            const Vec s=project(p,a,b,c);
            Vec d=s-p;
            if (horizontal(d)>limit || (z && std::abs(d.z)>limit)) return;
            const float score=dot2(d,d)+(z?d.z*d.z*2.f:0.f);
            if (score<anchor.score || (score==anchor.score && s.z<anchor.pos.z)) anchor={i,s,score};
        };
        if (!flying) consider(q.start,true,std::min(q.ride.onFoot()?384.f:768.f,radius),start);
        consider(q.end,q.knownZ,radius,end);
    }
    if (!flying && start.face==none) return fail("no dry mesh near player");
    if (end.face==none) {
        r.noLanding=flying;
        return fail("no dry mesh near destination");
    }
    r.endGap=q.knownZ ? length(end.pos-q.end) : horizontal(end.pos-q.end);
    if (flying) {
        // The take-off point can be high above water or outside the walkable
        // graph. Only the landing point needs a dry exterior surface.
        if (horizontal(end.pos-q.start)<1.f) {
            r.noLanding=true;
            return fail("already there");
        }
        r.path={q.start,end.pos};
        r.pathFaces={none,end.face};
        r.distance=length(end.pos-q.start);
        return r;
    }
    r.startGap=length(start.pos-q.start);
    auto factor=[&](Id i) {
        unsigned char type=g.faces[i].type;
        return (type&preferred) ? 1.f : q.offRoad();
    };
    if (start.face==end.face) {
        r.distance=length(end.pos-start.pos);
        if (r.distance<1) return fail("already there");
        r.path={start.pos,end.pos};
        r.pathFaces={start.face,end.face};
        if (g.faces[start.face].type&preferred) r.preferred=r.distance;
        return r;
    }
    const Vec goal=g.center(end.face);
    std::vector<float> costs(g.faces.size(),std::numeric_limits<float>::max());
    // Store just the reverse side (0..2) on the destination face for reconstruction.
    std::vector<unsigned char> parent(g.faces.size(),3);
    std::priority_queue<Step> queue;
    queue.push({length(g.center(start.face)-goal),0,start.face});
    costs[start.face]=0;
    while (!queue.empty()) {
        auto item=queue.top();
        queue.pop();
        Id i=item.face;
        if (item.cost!=costs[i]) continue;
        if ((++r.visited & 8191u)==0) tick(stop);
        if (i==end.face) break;
        const Face& f=g.faces[i];
        Vec p=g.center(i);
        for (unsigned char k=0;k<3;++k) {
            Id j=f.adj[k];
            if (j==none) continue;
            Vec x=g.mid(i,k),y=g.mid(j,f.back[k]),next=g.center(j);
            float half=length(x-y)*.5f;
            float alt=item.cost+(length(p-x)+half)*factor(i)+(length(next-y)+half)*factor(j);
            if (alt<costs[j]) {
                costs[j]=alt;
                parent[j]=f.back[k];
                queue.push({alt+length(next-goal),alt,j});
            }
        }
    }
    if (parent[end.face]==3) return fail("no connected dry route");
    auto append=[&](Vec pos,Id face) {
        if (!r.path.empty()) {
            float d=length(r.path.back()-pos);
            if (d<.001f) return;
            r.distance+=d;
            if (g.faces[face].type&preferred) r.preferred+=d;
        }
        r.path.push_back(pos);
        r.pathFaces.push_back(face);
    };
    append(end.pos,end.face);
    const bool explore=q.turn>=1 && q.turn<=3 && q.ride.onFoot();
    std::vector<Id> corridor;
    if (explore) corridor.push_back(end.face);
    Id i=end.face;
    for (std::size_t steps=0;i!=start.face;++steps) {
        if (steps>g.faces.size() || parent[i]>=3) return fail("route reconstruction failed");
        unsigned char k=parent[i];
        Id j=g.faces[i].adj[k];
        if (j==none) return fail("missing reverse edge");
        append(g.mid(i,k),i);
        append(g.mid(j,g.faces[i].back[k]),j);
        if (explore) corridor.push_back(j);
        i=j;
    }
    append(start.pos,start.face);
    if (r.distance<1) return fail("already there");
    std::reverse(r.path.begin(),r.path.end());
    std::reverse(r.pathFaces.begin(),r.pathFaces.end());
    if (explore) {
        std::reverse(corridor.begin(),corridor.end());
        tryWrongTurn(g,q,corridor,r,stop);
    }
    return r;
}
} // namespace rb

