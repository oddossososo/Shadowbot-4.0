#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace sb4::sbl {

enum class Trigger {
    MateInOne,
    ForcedMate,
    ForcedDraw,
    Losing,
    TablebaseAvailable
};

enum class Action {
    PlayFastestMate,
    PreserveDraw,
    MaximizeDrawChances,
    UseTablebaseResult,
    NormalSearch
};

struct Rule {
    Trigger trigger;
    Action action;
};

struct Policy {
    std::vector<Rule> rules;
    Action fallback = Action::NormalSearch;

    Action action_for(Trigger trigger) const noexcept;
};

// Parses the deliberately small, deterministic SBL rule language.
// A failed parse leaves out unchanged and supplies a human-readable error.
bool parse(std::string_view source, Policy& out, std::string& error);
const char* name(Trigger trigger) noexcept;
const char* name(Action action) noexcept;

} // namespace sb4::sbl
