#pragma once
#include "Journey.hpp"
#include "SDK/Messages/MessageBase.hpp"
#include "SDK/Messages/MessageTypes.hpp"
#include "SDK/Messages/CommandMessages.hpp"

namespace Walk {
constexpr SDK::MessageType::Type UpdateId = 1, ActionId = 16;
enum class Task : uint8_t { Start, Turn, Reset, Save, Demo, Sync };
enum class Notice : uint8_t { None, NoFix, TooNear, TooSoon, SaveFailed };

struct Update : SDK::MessageBase {
    Update() : MessageBase(UpdateId) {}
    View view;
    Notice notice = Notice::None;
};
struct Action : SDK::MessageBase {
    Action(Task t, int when, Preferences p) : MessageBase(ActionId), task(t), deadline(when), prefs(p) {}
    Task task;
    int deadline;
    Preferences prefs;
};
static_assert(sizeof(Update) <= 256 && sizeof(Action) <= 256, "UNA IPC pool limit");
} // namespace Walk
