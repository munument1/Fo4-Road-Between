#pragma once
// Function tables one B21 mod offers another (B21_Teams answering B21_Respawn's "who can revive?"). The owner
// publishes a static table at plugin load; a caller finds it at kGameDataReady or later and does nothing when it
// is missing. Tables are append-only structs whose first field is `std::uint32_t size` (sizeof the owner's
// struct): read a field added later only when `size` covers it (FUSIONFRAMEWORK_API_HAS).
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>

#define FUSIONFRAMEWORK_API_HAS(table, field) \
    ((table) && (table)->size >= offsetof(std::remove_cvref_t<decltype(*(table))>, field) + sizeof((table)->field))

namespace fusionframework::api {
// `table` must outlive the process (a static). Publishing a name again replaces the earlier table.
void Publish(std::string_view name, const void* table);
const void* Find(std::string_view name);

template <class Table>
const Table* Find(std::string_view name)
{
    return static_cast<const Table*>(Find(name));
}
}
