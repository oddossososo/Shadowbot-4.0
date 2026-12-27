#include "sbl.hpp"

#include <cassert>
#include <string>

int main() {
    using namespace sb4::sbl;
    const std::string program =
        "# Shadowbot Logic example\n"
        "RULE mate_in_one => play_fastest_mate;\n"
        "RULE forced_draw => preserve_draw;\n"
        "RULE losing => maximize_draw_chances;\n"
        "RULE tablebase_available => use_tablebase_result;\n"
        "DEFAULT => normal_search;\n";
    Policy policy;
    std::string error;
    assert(parse(program, policy, error));
    assert(error.empty());
    assert(policy.action_for(Trigger::MateInOne) == Action::PlayFastestMate);
    assert(policy.action_for(Trigger::ForcedDraw) == Action::PreserveDraw);
    assert(policy.action_for(Trigger::Losing) == Action::MaximizeDrawChances);
    assert(policy.action_for(Trigger::TablebaseAvailable) == Action::UseTablebaseResult);
    assert(policy.action_for(Trigger::ForcedMate) == Action::NormalSearch);

    const auto before = policy.rules.size();
    assert(!parse("RULE losing => imaginary_action;\n", policy, error));
    assert(!error.empty());
    assert(policy.rules.size() == before); // failed parses are transactional

    assert(!parse("RULE losing => maximize_draw_chances;\nRULE losing => preserve_draw;\n",
                  policy, error));
    assert(!error.empty());
    return 0;
}
