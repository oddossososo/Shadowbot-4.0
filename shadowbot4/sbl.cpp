#include "sbl.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <string>
#include <unordered_set>

namespace sb4::sbl {
namespace {
std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}
std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}
bool parse_trigger(const std::string& token, Trigger& value) {
    const auto key = lower(token);
    if (key == "mate_in_one") value = Trigger::MateInOne;
    else if (key == "forced_mate") value = Trigger::ForcedMate;
    else if (key == "forced_draw") value = Trigger::ForcedDraw;
    else if (key == "losing") value = Trigger::Losing;
    else if (key == "tablebase_available") value = Trigger::TablebaseAvailable;
    else return false;
    return true;
}
bool parse_action(const std::string& token, Action& value) {
    const auto key = lower(token);
    if (key == "play_fastest_mate") value = Action::PlayFastestMate;
    else if (key == "preserve_draw") value = Action::PreserveDraw;
    else if (key == "maximize_draw_chances") value = Action::MaximizeDrawChances;
    else if (key == "use_tablebase_result") value = Action::UseTablebaseResult;
    else if (key == "normal_search") value = Action::NormalSearch;
    else return false;
    return true;
}
} // namespace

const char* name(Trigger trigger) noexcept {
    switch (trigger) {
    case Trigger::MateInOne: return "mate_in_one";
    case Trigger::ForcedMate: return "forced_mate";
    case Trigger::ForcedDraw: return "forced_draw";
    case Trigger::Losing: return "losing";
    case Trigger::TablebaseAvailable: return "tablebase_available";
    }
    return "unknown";
}
const char* name(Action action) noexcept {
    switch (action) {
    case Action::PlayFastestMate: return "play_fastest_mate";
    case Action::PreserveDraw: return "preserve_draw";
    case Action::MaximizeDrawChances: return "maximize_draw_chances";
    case Action::UseTablebaseResult: return "use_tablebase_result";
    case Action::NormalSearch: return "normal_search";
    }
    return "unknown";
}

Action Policy::action_for(Trigger trigger) const noexcept {
    for (const auto& rule : rules)
        if (rule.trigger == trigger) return rule.action;
    return fallback;
}

bool parse(std::string_view source, Policy& out, std::string& error) {
    Policy candidate;
    std::unordered_set<int> seen;
    std::istringstream input{std::string(source)};
    std::string line;
    std::size_t line_number = 0;
    bool saw_default = false;

    while (std::getline(input, line)) {
        ++line_number;
        if (const auto comment = line.find('#'); comment != std::string::npos)
            line.erase(comment);
        line = trim(std::move(line));
        if (line.empty()) continue;
        if (!line.empty() && line.back() == ';') line.pop_back();
        const auto arrow = line.find("=>");
        if (arrow == std::string::npos || line.find("=>", arrow + 2) != std::string::npos) {
            error = "line " + std::to_string(line_number) + ": expected 'RULE trigger => action;' or 'DEFAULT => action;'";
            return false;
        }
        const auto lhs = lower(trim(line.substr(0, arrow)));
        const auto rhs = trim(line.substr(arrow + 2));
        Action action{};
        if (!parse_action(rhs, action)) {
            error = "line " + std::to_string(line_number) + ": unknown action '" + rhs + "'";
            return false;
        }
        if (lhs == "default") {
            if (saw_default) {
                error = "line " + std::to_string(line_number) + ": duplicate DEFAULT";
                return false;
            }
            candidate.fallback = action;
            saw_default = true;
            continue;
        }
        constexpr const char* prefix = "rule ";
        if (lhs.rfind(prefix, 0) != 0) {
            error = "line " + std::to_string(line_number) + ": expected RULE or DEFAULT";
            return false;
        }
        Trigger trigger{};
        const auto trigger_token = trim(lhs.substr(5));
        if (!parse_trigger(trigger_token, trigger)) {
            error = "line " + std::to_string(line_number) + ": unknown trigger '" + trigger_token + "'";
            return false;
        }
        const int key = static_cast<int>(trigger);
        if (!seen.insert(key).second) {
            error = "line " + std::to_string(line_number) + ": duplicate rule for '" + trigger_token + "'";
            return false;
        }
        candidate.rules.push_back({trigger, action});
    }
    out = std::move(candidate);
    error.clear();
    return true;
}

} // namespace sb4::sbl
