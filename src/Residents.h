#pragma once
#include "Nav.h"
#include <unordered_map>
#include <unordered_set>

// Transient, read-only records for inferring a custom world's ordinary outdoor
// population. No pointers into a file mapping or engine objects survive indexing.
namespace rb::residents {
struct Placement {
    Id world{},actor{};
    Vec point{};
    bool persistent{};
};
struct Base {
    std::string editor;
    Id parent{},flags{};
    unsigned mask{};
    int level=1,aggression=-1;
    std::vector<Id> factions;
    bool valid{};
};
struct List {
    std::string editor;
    struct Item {Id actor{}; int level{};};
    std::vector<Item> entries;
};
struct Index {
    std::unordered_map<Id,Placement> refs;
    std::unordered_map<Id,Base> bases;
    std::unordered_map<Id,List> lists;
    std::unordered_map<Id,std::string> factions;
    std::unordered_map<Id,std::vector<Id>> quests;
    void merge(Index&& update);
    std::unordered_map<Id,std::vector<Resident>> finish(Addons addons,const Cancel& stop) const;
};
} // namespace rb::residents
