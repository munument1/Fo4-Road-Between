#pragma once
#include "Encounters.h"
#include "Translation.h"
#include <array>
#include <vector>
#include <bitset>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <cstdint>
#include <optional>
#include <random>
#include <span>

namespace rb::travel::stories {
constexpr int total=80;
// Stable on disk. Append new IDs and flags. Never store a pointer, a form ID,
// a pending transfer or a player inventory snapshot in an F4SE save.
enum class Thread : unsigned {
    none, purse, rescue, convoy, signal, pursuit, rematch, family,
    parcel, fugitive, key, receiver, witness, count
};
constexpr std::uint32_t flag(Thread t) {
    return t==Thread::none?0U:1U<<(static_cast<unsigned>(t)-1);
}
// External IDs live in a separate co-save record. A pack's position in the
// current load order is never a persistent identifier.
struct History {
    std::uint32_t stamp{};
    bool lead{},completed{};
    bool operator==(const History&) const = default;
};
using Records=std::map<std::string,History,std::less<>>;
constexpr std::size_t maxHistory=4096;
struct Memory {
    Records custom;
    std::uint32_t threads{};
    // Whole game minutes plus one. Zero means never encountered.
    std::array<std::uint32_t,total> seen{};
    bool has(Thread t) const {return (threads&flag(t))!=0;}
    bool operator==(const Memory&) const = default;
};
constexpr std::uint32_t recordVersion=1;
using Record=std::array<std::uint32_t,total+1>;
Record encode(const Memory& memory);
std::optional<Memory> decode(std::uint32_t version,std::span<const std::uint32_t> words);
std::uint32_t minuteStamp(double days);

enum class Supply : unsigned {caps,pin,water,stim,away,radx,cola,rounds,cell,ten,count};
using Inventory=std::array<int,static_cast<unsigned>(Supply::count)>;
struct Goods {
    Supply item=Supply::caps;
    int count{};
    unsigned index() const {return static_cast<unsigned>(item);}
};
struct Terms {
    Inventory stock{};
    Inventory delta{};
    bool canPay(Goods price) const;
    bool apply(Goods price,Goods reward);
    bool empty() const;
};
// Resolved IDs live only in the current trip. No game pointers cross to a worker.
enum class Resource {health,ap,custom};
struct Drain {
    Resource resource{};
    Id form{};
    int amount{};
};
struct Extras {
    Id equip{};
    bool addIfMissing=true;
    std::array<Drain,4> drain{};
    bool empty() const {return !equip && !drain[0].amount;}
};
enum class Party {any,required,none};
struct Requirements {
    std::array<Id,8> perks{},keywords{};
    Party companion=Party::any;
    std::array<Id,8> companions{}; // any one of these NPCs, or anybody if empty
    bool missing{};
};
enum class Payment {none,paid,shortfall,reverted,conflict,partial};
struct Account {
    virtual ~Account()=default;
    // Negative indicates an unavailable or invalid form.
    virtual int count(Supply item) const=0;
    virtual void change(Supply item,int amount)=0;
    // Older hosts have no access to player forms and must not offer restricted stories.
    virtual bool perk(Id) const {return false;}
    virtual bool keyword(Id) const {return false;}
    // Whether one of these NPCs follows the player, or anybody if none are given.
    // Empty if the host cannot tell.
    virtual std::optional<bool> accompanied(std::span<const Id>) const {return {};}
    virtual int owned(Id) const {return -1;}
    virtual bool grant(Id) {return false;}
    virtual bool equip(Id) {return false;}
    virtual std::optional<float> value(const Drain&) const {return {};}
    virtual bool damage(const Drain&,float) {return false;}
};
bool affordable(const Inventory& net,const Account& account);
Payment settle(const Inventory& net,Account& account);

constexpr int maxCooldownHours=168;
struct Library;
struct Rules {
    bool enabled=true,follow=true,combat=true;
    int cooldown=72,priority=50;
    std::array<int,4> weight{100,100,100,100};
    bool custom=true;
    int customChance=35;
    std::shared_ptr<const Library> library;
};
enum class Kind {people,salvage,hazard,faction};
enum class Gate {
    any,common,island,park,robots,brotherhood,railroad,institute,minutemen,
    custom,night,day,glowing,gang
};
struct Word {
    const char* key{};
    const char* fallback{};
    const char* get(const lang::Text& text) const {return key?text.get(key,fallback):(fallback?fallback:"");}
};
struct Effect {
    Goods gain{};
    int bonus{},pace{},delay{}; // +pace increases the remaining duration in 10% steps.
    Thread opens=Thread::none;
    bool shortcut{},fight{};
    const char* leadsTo{}; // qualified, stable custom ID owned by Rules::library
    bool oneTimeLead{}; // resolved by the loader once for the whole trip
    Extras extras{};
};
struct Action {
    int stat=-1,base{},minutes{};
    Goods cost{};
    Effect win{},lose{};
    Word label{},success{},failure{};
};
struct Story {
    int id{};
    Kind kind{};
    Gate gate{};
    int level{},weight{};
    Thread needs{};
    Scene danger{};
    Word title{},prompt{};
    std::array<Action,3> actions{};
    int count=2; // Pass by is implicit and always occupies the next input.
    const char* key{};
    bool followUp{},once{};
    int cooldown=-1;
    Id world{}; // optional resolved WRLD in this load order, never serialized
    Requirements requiresPlayer{};
    auto responses() const {return std::span(actions).first(count);}
    bool needsPlayer() const;
    bool original() const {return id==4 || id==12 || id==15;}
};
const Story& get(int id);
const Story& get(int id,const Rules& rules);
std::span<const Story> catalogue();
const char* itemName(Supply item,const lang::Text& text);
struct Context {
    Id world{};
    const Population& population;
    Vec where{};
    int hour{};
    bool driving{};
    bool room{};
};
struct Session {
    Memory memory{};
    Terms deal{};
    std::uint32_t stamp{};
    std::bitset<total> offered;
    std::set<std::string,std::less<>> played,opened,qualified;
    std::vector<Extras> pending;
    void qualify(const Rules& rules,const Account& player);
    bool eligible(const Story& s) const;
    bool payable(const Account& player) const;
    std::size_t offers() const {return offered.count()+played.size();}
    bool changed{};
    std::uint64_t epoch{};
    int weight(const Story& story,const Context& context,const Rules& rules) const;
    int draw(const Context& context,const Rules& rules,std::mt19937& rng) const;
    bool allowed(const Action& a) const;
    bool resolve(const Story& story,int choice,bool won,const Rules& rules);
};
struct Archive {
    Memory saved{};
    std::uint64_t epoch=1;
    void reset(const Memory& memory={});
    Session start(Inventory stock,std::uint32_t stamp) const;
    bool current(const Session& session) const;
    Payment finish(const Session& session,int code,Account& account);
};
struct Pace {
    double anchor{},spent{}; // fraction of path, fraction of original duration
    int steps{};
    bool shortcut{};
    int percent() const {return (100+steps*10)*(shortcut?80:100)/100;}
    double elapsed(double fraction) const;
    double totalTime() const {return elapsed(1.);}
    void change(double fraction,const Effect& effect);
};
} // namespace rb::travel::stories
