#pragma once
#include "Stories.h"
namespace rb::travel::stories {
bool install();
bool ready();
Session departure(const Rules& rules={});
bool canTransfer(const Session& s);
Payment complete(const Session& s,int code);
} // namespace rb::travel::stories
