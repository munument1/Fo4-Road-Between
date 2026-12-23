#include "Stories.h"
#include "StoryTable.h"
#include "ScenarioPacks.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace rb::travel::stories {
namespace {
constexpr std::uint32_t lastMinute=1'440'000'001;
bool glowing(Vec p) {
    // Approximate perimeter of the Commonwealth's outer Glowing Sea region.
    constexpr Vec boundary[]={{-110091,-65860},{-138754,-90700},{-138754,-129690},
        {-109835,-150572},{-91095,-150572},{-73994,-148149},{-54130,-134143},
        {-54387,-70481},{-75693,-62009}};
    bool inside=false;
    auto a=boundary[std::size(boundary)-1];
    for (auto b:boundary) {
        if ((a.y>p.y)!=(b.y>p.y) && p.x<(b.x-a.x)*(p.y-a.y)/(b.y-a.y)+a.x) inside=!inside;
        a=b;
    }
    return inside;
}
bool fits(Gate gate,const Context& c) {
    const auto& p=c.population;
    const auto& a=p.addons;
    const bool common=c.world==0x3C;
    switch (gate) {
        case Gate::any:return true;
        case Gate::common:return common;
        case Gate::island:return a.island(c.world);
        case Gate::park:return a.park(c.world);
        case Gate::robots:return common && a.robot && p.robots.attacks && p.level>=15;
        case Gate::brotherhood:return common && p.brotherhood.encountered && !p.brotherhood.destroyed && !p.brotherhood.enemy && !p.brotherhood.expelled;
        case Gate::railroad:return common && p.railroad.encountered && !p.railroad.destroyed && !p.railroad.enemy && !p.railroad.expelled;
        case Gate::institute:return common && p.institute.encountered && !p.institute.destroyed;
        case Gate::minutemen:return common && p.minutemen;
        case Gate::custom:return a.custom(c.world);
        case Gate::night:return c.hour<6 || c.hour>=20;
        case Gate::day:return c.hour>=6 && c.hour<20;
        case Gate::glowing:return common && glowing(c.where);
        case Gate::gang:return a.park(c.world) && (p.gangs.kickedOut || p.gangs.rebel!=0);
    }
    return false;
}
bool hasGoods(const Inventory& stock,const Action& a) {
    for (auto g:{a.cost,a.win.gain,a.lose.gain})
        if (g.count && stock[g.index()]<0) return false;
    return true;
}
}
const Story& get(int id) {
    if (id<1 || id>total) throw std::out_of_range("story id");
    return table[id-1];
}
std::span<const Story> catalogue() {return table;}
const char* itemName(Supply item,const lang::Text& t) {
    switch (item) {
        case Supply::caps:return t.get("goods.caps","caps");
        case Supply::pin:return t.get("goods.pin","Bobby pin");
        case Supply::water:return t.get("goods.water","Purified water");
        case Supply::stim:return t.get("goods.stim","Stimpak");
        case Supply::away:return t.get("goods.away","RadAway");
        case Supply::radx:return t.get("goods.radx","Rad-X");
        case Supply::cola:return t.get("goods.cola","Nuka-Cola");
        case Supply::rounds:return t.get("goods.rounds",".38 round");
        case Supply::cell:return t.get("goods.cell","Fusion cell");
        case Supply::ten:return t.get("goods.ten","10mm round");
        default:return "";
    }
}
std::uint32_t minuteStamp(double days) {
    return std::isfinite(days) && days>=0 && days<=1.e6?
        1+static_cast<std::uint32_t>(std::floor(days*1440.)):0;
}
Record encode(const Memory& m) {
    Record out{};
    out[0]=m.threads;
    std::ranges::copy(m.seen,out.begin()+1);
    return out;
}
std::optional<Memory> decode(std::uint32_t version,std::span<const std::uint32_t> words) {
    if (version!=recordVersion || words.size()!=Record{}.size() || words[0]>=flag(Thread::count)) return {};
    Memory out;
    out.threads=words[0];
    std::copy(words.begin()+1,words.end(),out.seen.begin());
    if (std::ranges::any_of(out.seen,[](auto n){return n>lastMinute;})) return {};
    return out;
}
bool Terms::canPay(Goods g) const {
    if (!g.count) return true;
    return g.count>0 && g.index()<stock.size() && stock[g.index()]>=0 &&
        static_cast<long long>(stock[g.index()])+delta[g.index()]>=g.count;
}
bool Terms::apply(Goods price,Goods reward) {
    if (!canPay(price) || price.count>1000 || reward.index()>=stock.size() ||
        reward.count<0 || reward.count>1000 || (reward.count && stock[reward.index()]<0)) return false;
    auto proposed=delta;
    if (price.count) proposed[price.index()]-=price.count;
    proposed[reward.index()]+=reward.count;
    for (unsigned i=0;i<proposed.size();++i) {
        const auto n=proposed[i];
        if (n < -8000 || n>8000 ||
            static_cast<long long>(stock[i])+n>std::numeric_limits<int>::max()) return false;
    }
    delta=proposed;
    return true;
}
bool Terms::empty() const {return std::ranges::all_of(delta,[](int n){return !n;});}
namespace {
bool validBalance(int amount,int change) {
    return amount>=0 && change>=-8000 && change<=8000 &&
        static_cast<long long>(amount)+change>=0 &&
        static_cast<long long>(amount)+change<=std::numeric_limits<int>::max();
}
}
bool affordable(const Inventory& net,const Account& account) {
    for (unsigned i=0;i<net.size();++i)
        if (net[i] && !validBalance(account.count(Supply(i)),net[i])) return false;
    return true;
}
Payment settle(const Inventory& net,Account& account) {
    Inventory before{};
    bool any=false;
    for (unsigned i=0;i<net.size();++i) if (net[i]) {
        any=true;
        before[i]=account.count(Supply(i));
        if (!validBalance(before[i],net[i])) return Payment::shortfall;
    }
    if (!any) return Payment::none;
    // Only undo bounded changes observed during this invocation. Never force an
    // inventory back to a snapshot from departure or overwrite another mod's edits.
    std::array<unsigned,Inventory{}.size()> order{};
    Inventory applied{};
    unsigned used=0;
    bool conflict=false;
    const auto undo=[&] {
        while (used) {
            const auto i=order[--used];
            const auto item=Supply(i);
            if (account.count(item)!=before[i]+applied[i]) {conflict=true;continue;}
            account.change(item,-applied[i]);
            if (account.count(item)!=before[i]) conflict=true;
        }
        return conflict?Payment::conflict:Payment::reverted;
    };
    for (bool debit:{true,false}) for (unsigned i=0;i<net.size();++i) {
        if (!net[i] || (net[i]<0)!=debit) continue;
        const auto item=Supply(i);
        if (account.count(item)!=before[i]) return undo();
        account.change(item,net[i]);
        const auto after=account.count(item);
        if (after<0) {conflict=true;return undo();}
        const int got=after-before[i];
        if (got<std::min(0,net[i]) || got>std::max(0,net[i])) {conflict=true;return undo();}
        if (got) {order[used++]=i;applied[i]=got;}
        if (got!=net[i]) return undo();
    }
    for (unsigned i=0;i<net.size();++i)
        if (net[i] && account.count(Supply(i))!=before[i]+net[i]) return undo();
    return Payment::paid;
}

namespace {
bool usable(const Extras& e,const Account& player) {
    if (e.equip) {
        const auto count=player.owned(e.equip);
        if (count<0 || (!count && !e.addIfMissing)) return false;
    }
    for (const auto& d:e.drain) if (d.amount) {
        const auto n=player.value(d);
        if (!n || !std::isfinite(*n)) return false;
    }
    return true;
}
bool qualifies(const Story& s,const Account& player) {
    if (s.requiresPlayer.missing) return false;
    for (auto id:s.requiresPlayer.perks) if (id && !player.perk(id)) return false;
    for (auto id:s.requiresPlayer.keywords) if (id && !player.keyword(id)) return false;
    if (const auto party=s.requiresPlayer.companion;party!=Party::any) {
        const auto& named=s.requiresPlayer.companions;
        const auto who=std::span(named).first(std::ranges::find(named,Id{})-named.begin());
        if (player.accompanied(who)!=std::optional(party==Party::required)) return false;
    }
    for (const auto& a:s.responses())
        if (!usable(a.win.extras,player) || !usable(a.lose.extras,player)) return false;
    return true;
}
// Inventory exchanges have already committed. Native equipment and damage may
// notify external scripts and are never undone or retried after a partial result.
bool deliver(const Extras& e,Account& player) {
    bool ok=true;
    if (e.equip) {
        int n=player.owned(e.equip);
        if (!n && e.addIfMissing && player.grant(e.equip)) n=player.owned(e.equip);
        if (n<=0 || !player.equip(e.equip)) ok=false;
    }
    for (const auto& d:e.drain) if (d.amount) {
        const auto current=player.value(d);
        if (!current || !std::isfinite(*current)) {ok=false; continue;}
        const float floor=d.resource==Resource::health?1.f:0.f;
        const auto delta=std::min(float(d.amount),*current-floor);
        if (delta>0.f && !player.damage(d,delta)) ok=false;
    }
    return ok;
}
}
bool Story::needsPlayer() const {
    if (requiresPlayer.missing || requiresPlayer.perks[0] || requiresPlayer.keywords[0] ||
        requiresPlayer.companion!=Party::any) return true;
    for (const auto& a:responses()) if (!a.win.extras.empty() || !a.lose.extras.empty()) return true;
    return false;
}
void Session::qualify(const Rules& rules,const Account& player) {
    qualified.clear();
    if (!rules.enabled || !rules.custom || !rules.library) return;
    for (const auto& s:rules.library->stories) {
        if (s.key && s.needsPlayer() && qualifies(s,player)) qualified.insert(s.key);
    }
}
bool Session::eligible(const Story& s) const {
    return !s.needsPlayer() || (s.key && !s.requiresPlayer.missing && qualified.contains(s.key));
}
bool Session::payable(const Account& player) const {
    return affordable(deal.delta,player) && std::ranges::all_of(pending,[&](const Extras& e) {
        return usable(e,player);
    });
}

bool Session::allowed(const Action& a) const {
    return hasGoods(deal.stock,a) && deal.canPay(a.cost);
}
namespace {
const History& history(const Records& records,const char* key) {
    static constexpr History empty{};
    auto it=records.find(key);
    return it==records.end()?empty:it->second;
}
bool hasRoom(const Records& records,const Story& s,const char* next=nullptr) {
    const auto extra=std::size_t(!records.contains(s.key))+
        std::size_t(next && !records.contains(next));
    return records.size()+extra<=maxHistory;
}
}
int Session::weight(const Story& s,const Context& c,const Rules& r) const {
    if (!r.enabled || s.id<1 || c.population.level<s.level || (s.world && s.world!=c.world) ||
        !fits(s.gate,c) || (s.danger!=Scene::none && (!r.combat || c.driving || !c.room ||
        !roster(s.danger,c.world,c.population)))) return 0;
    std::uint32_t last{};
    if(s.key) {
        if(!r.custom || !r.library || !eligible(s) || played.contains(s.key) || !hasRoom(memory.custom,s))return 0;
        const auto& current=history(memory.custom,s.key);
        if(s.once && current.completed)return 0;
        // An opened lead becomes eligible on the next trip, after settlement.
        if(s.followUp && (!r.follow || !current.lead || opened.contains(s.key)))return 0;
        last=current.stamp;
    } else {
        if(s.id>total || offered[s.id-1])return 0;
        if(s.needs!=Thread::none && (!r.follow || !memory.has(s.needs)))return 0;
        last=memory.seen[s.id-1];
    }
    const auto wait=static_cast<unsigned>(std::clamp(s.cooldown>=0?s.cooldown:r.cooldown,0,maxCooldownHours)*60);
    if (stamp && last && stamp>=last && stamp-last<wait) return 0;
    bool available=false;
    for (const auto& a:s.responses()) {
        if (!r.follow && (a.win.opens!=Thread::none || a.win.leadsTo) && !a.win.gain.count &&
            !a.win.bonus && !a.win.pace && !a.win.shortcut && !a.win.fight && a.win.extras.empty()) return 0;
        if (allowed(a)) available=true;
        if(r.follow)for(const auto* e:{&a.win,&a.lose}) {
            if(e->opens!=Thread::none && memory.has(e->opens))return 0;
            if(e->leadsTo) {
                const auto& lead=history(memory.custom,e->leadsTo);
                if(lead.lead || !hasRoom(memory.custom,s,e->leadsTo))return 0;
                if(lead.completed && e->oneTimeLead)return 0;
            }
        }
    }
    if (!available) return 0;
    const int scale=std::clamp(r.weight[static_cast<unsigned>(s.kind)],0,200);
    const int local=s.gate==Gate::glowing?7:s.gate==Gate::any || s.gate==Gate::day || s.gate==Gate::night?1:3;
    return scale*s.weight*local*(s.needs!=Thread::none || s.followUp?12:1);
}
int Session::draw(const Context& c,const Rules& r,std::mt19937& rng) const {
    if(!r.enabled)return 0;
    int sum=0;
    std::array<int,total> pool{};
    for (const auto& s:table) {
        sum+=weight(s,c,r);
        pool[s.id-1]=sum;
    }
    // A missing or ineligible pack never consumes the baseline random stream.
    if(r.custom && r.customChance>0 && r.library && !r.library->stories.empty()) {
        int extra=0;
        std::vector<int> custom;
        custom.reserve(r.library->stories.size());
        for(const auto& s:r.library->stories) {
            extra+=weight(s,c,r);
            custom.push_back(extra);
        }
        if(extra && (!sum || r.customChance==100 ||
            std::uniform_int_distribution<int>(1,100)(rng)<=r.customChance)) {
            const auto n=std::uniform_int_distribution<int>(1,extra)(rng);
            return total+1+int(std::lower_bound(custom.begin(),custom.end(),n)-custom.begin());
        }
    }
    if (!sum) return 0;
    const auto n=std::uniform_int_distribution<int>(1,sum)(rng);
    return int(std::lower_bound(pool.begin(),pool.end(),n)-pool.begin())+1;
}
bool Session::resolve(const Story& s,int choice,bool won,const Rules& r) {
    if (s.id<1 || choice<0 || choice>s.count || !r.enabled)return false;
    if(s.key) {
        const auto& current=history(memory.custom,s.key);
        if(!r.custom || !r.library || !eligible(s) || played.contains(s.key) || !hasRoom(memory.custom,s) ||
           (s.once && current.completed) || (s.followUp && (!r.follow || !current.lead || opened.contains(s.key))))return false;
    } else if(s.id>total || offered[s.id-1] ||
        (s.needs!=Thread::none && (!r.follow || !memory.has(s.needs))))return false;
    if (choice<s.count) {
        const auto& a=s.actions[choice];
        const auto& result=won?a.win:a.lose;
        if(s.key && r.follow && result.leadsTo && !hasRoom(memory.custom,s,result.leadsTo))return false;
        if (!allowed(a) || !deal.apply(a.cost,result.gain)) return false;
        if (!result.extras.empty()) pending.push_back(result.extras);
        if(s.key) {
            auto& status=memory.custom[s.key];
            status.completed=true;
            status.lead=false;
            if(r.follow && result.leadsTo) {
                memory.custom[result.leadsTo].lead=true;
                opened.insert(result.leadsTo);
            }
        } else if (r.follow) {
            memory.threads&=~flag(s.needs);
            memory.threads|=flag(result.opens);
        }
    }
    if(s.key) {
        played.insert(s.key);
        // A pass keeps the lead and the one-time opportunity.
        if(stamp)memory.custom[s.key].stamp=stamp;
    } else {
        offered.set(s.id-1);
        if (stamp) memory.seen[s.id-1]=stamp;
    }
    changed=true;
    return true;
}
void Archive::reset(const Memory& memory) {
    saved=memory;
    ++epoch;
}
Session Archive::start(Inventory stock,std::uint32_t stamp) const {
    Session s;
    s.deal.stock=stock;
    s.memory=saved;
    s.stamp=stamp;
    s.epoch=epoch;
    return s;
}
bool Archive::current(const Session& session) const {
    return session.epoch && session.epoch==epoch;
}
Payment Archive::finish(const Session& session,int code,Account& account) {
    if (!current(session)) return Payment::conflict;
    // A failed ticket can never be replayed later as a successful one.
    ++epoch;
    if (code<1 || code>7 || !session.changed) return Payment::none;
    if (!session.pending.empty() && !session.payable(account)) return Payment::shortfall;
    const auto result=settle(session.deal.delta,account);
    if (result!=Payment::paid && result!=Payment::none) return result;
    saved=session.memory;
    if (session.pending.empty()) return result;
    bool delivered=true;
    for (const auto& effects:session.pending) if (!deliver(effects,account)) delivered=false;
    return delivered?Payment::paid:Payment::partial;
}
double Pace::elapsed(double f) const {
    return spent+(std::clamp(f,anchor,1.)-anchor)*percent()/100.;
}
void Pace::change(double f,const Effect& e) {
    if ((!e.pace && !e.shortcut) || !std::isfinite(f)) return;
    f=std::clamp(f,anchor,1.);
    spent=elapsed(f);
    anchor=f;
    steps=std::clamp(steps+e.pace,-3,3);
    shortcut|=e.shortcut;
}
} // namespace rb::travel::stories
