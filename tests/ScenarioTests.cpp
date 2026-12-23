#include "Fixture.h"
#include "ScenarioEffectTests.h"
#include "SaveRecords.h"
#include "Journey.h"
#include <iostream>

namespace {
using namespace rb;
using namespace rb::travel;
namespace st=rb::travel::stories;

struct Bag final : st::Account {
    st::Inventory stock{};
    int count(st::Supply type)const override{return stock[unsigned(type)];}
    void change(st::Supply type,int n)override{stock[unsigned(type)]+=n;}
};
}
void scenarioChecks() {
    effect_tests::run();
    const auto plugins=st::activePlugins(std::array<File,1>{{{"Fallout4.esm",0,{}}}});
    auto library=st::loadPacks("examples",plugins);
    require(library && library->stories.size()==3 && library->packs.size()==2,"common scenario pack folder");
    const auto original=fixture::make("radio");
    fixture::write(original/"radio.json",fixture::read("examples/MileSixRadio.json"));
    Config cfg;
    cfg.nativeSites=false;cfg.rate=100;cfg.limit=1;
    cfg.hostile=cfg.friendly=0;
    cfg.tales.customChance=100;
    cfg.tales.library=st::loadPacks(original,plugins);
    Population people;people.level=12;
    Bag bag;
    st::Archive history;
    constexpr Special stats{20,20,20,20,20,20,20};
    auto trip=[&]{
        auto route=std::make_shared<Route>(std::vector<Vec>{{0,0,0},{70000,0,0}});
        Journey j(1,0x3c,{},route,"Travel",cfg,720,7,{},people);
        require(j.begin(stats,720,0,history.start(bag.stock,6000)),"begin pack journey");
        j.advance(900,stats);
        return j;
    };
    auto radio=trip();
    require(cfg.allowPacks() && radio.view.count()==4 && !radio.view.choices[1].available &&
        std::string(radio.view.tale().title.get({}))=="Mile Six Radio","raw title and three actions plus pass");
    auto pass=radio;
    require(pass.input(Input::fourth) && !pass.journal().memory.custom.at("mile-six-radio/relay").completed,
        "free fourth action keeps the lead");
    auto pins=radio;
    require(pins.input(Input::third) && pins.journal().deal.delta[1]==3,"third paid action");
    require(radio.input(Input::first) && radio.view.won && radio.view.bonus==10 &&
            radio.view.effect.leadsTo,"custom SPECIAL branch");
    require(history.finish(radio.journal(),1,bag)==st::Payment::none,"commit after travel");
    auto restored=st::decodeHistory(1,st::encodeHistory(history.saved.custom));
    require(restored && restored->at("mile-six-radio/blue-finch").lead && st::owner==0x34464252,"RBF4 leads");
    cfg.tales.library=library;
    history.saved.custom=*restored;
    people.level=1;
    auto medic=trip();
    require(medic.view.count()==3 && medic.view.tale().followUp && medic.input(Input::first) &&
            medic.journal().deal.delta[3]==2 && !bag.stock[3],"defer follow-up reward");
    require(history.finish(medic.journal(),1,bag)==st::Payment::paid && bag.stock[3]==2,"settle after arrival");
    history.reset();
    cfg.ride={Transport::road,1,2,1};
    require(!cfg.allowPacks() && !trip().view.story,"vehicle encounters off");
    cfg.vehicleEncounters=true;
    auto car=trip();
    require(cfg.allowPacks() && car.view.story>st::total && car.view.count()==4 && !car.view.battle,
            "ground vehicles opt in to peaceful stories");
    people.level=12;
    st::Session session;
    session.deal.stock.fill(99);
    auto& toll=library->stories.back();
    require(session.weight(toll,{0x3c,people,{},12,false,true},cfg.tales)>0 &&
        !session.weight(toll,{0x3c,people,{},12,true,true},cfg.tales),"no combat stories in a car");
    cfg.ride={Transport::air,1,2,1};
    require(!cfg.allowPacks() && !trip().view.story,"no flight encounters");
    cfg.ride={};cfg.tales.custom=false;
    require(!cfg.allowPacks() && trip().view.story<=st::total,"packs off");
    std::cout<<"PASS shared packs, dynamic 1-4 input, RBF4 lead, payout, car opt-in, combat veto and no flights\n";
}
