#pragma once
#include "ScenarioPacks.h"

namespace rb::travel::stories {
// Keep this plain enough for a host test to use the same record reader as F4SE.
inline constexpr std::uint32_t owner=0x34464252; // RBF4
inline constexpr std::uint32_t record=0x454C4154; // TALE
static_assert(sizeof(Record)==324);

struct SavedRecords {
    Record tales;
    std::vector<std::uint8_t> packs;
    bool custom{};
    explicit SavedRecords(const Memory& data) :
        tales(encode(data)),custom(!data.custom.empty()) {
        if(custom)packs=encodeHistory(data.custom);
    }
    template<class Storage,class Issue>
    void write(const Storage& storage,Issue issue) const {
        if(!storage.WriteRecord(record,recordVersion,tales.data(),std::uint32_t(sizeof(tales))))
            issue("TALE");
        if(custom && (packs.empty() ||
                !storage.WriteRecord(packRecord,packVersion,packs.data(),std::uint32_t(packs.size()))))
            issue("PACK");
    }
};
struct Restored {
    Memory memory;
    bool tales{},packs{};
};
template<class Storage,class Issue>
Restored readRecords(const Storage& storage,Issue rejected) {
    Restored out;
    std::uint32_t type{},version{},length{};
    while(storage.GetNextRecordInfo(type,version,length)) {
        if(type==packRecord && !out.packs) {
            if(version==packVersion && length>=4 && length<=maxRecordBytes) {
                std::vector<std::uint8_t> bytes(length);
                if(storage.ReadRecordData(bytes.data(),length)==length) {
                    if(auto parsed=decodeHistory(version,bytes)) {
                        out.memory.custom=std::move(*parsed);
                        out.packs=true;
                    }
                }
            }
            if(!out.packs)rejected("PACK",version,length);
        } else if(type==record && !out.tales) {
            Record words{};
            if(version==recordVersion && length==sizeof(words) &&
                    storage.ReadRecordData(words.data(),length)==length) {
                if(auto parsed=decode(version,words)) {
                    out.memory.threads=parsed->threads;
                    out.memory.seen=parsed->seen;
                    out.tales=true;
                }
            }
            if(!out.tales)rejected("TALE",version,length);
        }
    }
    return out;
}
} // namespace rb::travel::stories

