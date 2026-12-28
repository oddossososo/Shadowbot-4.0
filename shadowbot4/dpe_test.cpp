#include "dpe.hpp"
#include "attacks.hpp"
#include <iostream>
int main() {
    sb::init_attacks();
    sb::init_zobrist();
    sb::Position p;
    if(!p.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1")) {
        std::cerr<<"DPE test: invalid start FEN\n";
        return 1;
    }
    const auto s=sb4::dpe::derive(p);
    const auto reckless=sb4::dpe::derive(p,{},sb4::dpe::Mode::Reckless);
    const auto reckless_level=sb4::dpe::derive(p,{},sb4::dpe::Mode::Reckless,0);
    const auto reckless_ahead=sb4::dpe::derive(p,{},sb4::dpe::Mode::Reckless,400);
    const auto reckless_behind=sb4::dpe::derive(p,{},sb4::dpe::Mode::Reckless,-400);
    if(reckless_level.risk_tolerance<=reckless_ahead.risk_tolerance ||
       reckless_behind.risk_tolerance<=reckless_level.risk_tolerance ||
       reckless_level.initiative<=reckless_ahead.initiative) return 6;
    if(reckless.aggression<=s.aggression || reckless.risk_tolerance<=s.risk_tolerance) return 5;
    const auto winning=sb4::dpe::derive(p,{},sb4::dpe::Mode::BalancedPlus,151);
    const auto equal_low=sb4::dpe::derive(p,{},sb4::dpe::Mode::BalancedPlus,-30);
    const auto equal_high=sb4::dpe::derive(p,{},sb4::dpe::Mode::BalancedPlus,150);
    const auto counterplay=sb4::dpe::derive(p,{},sb4::dpe::Mode::BalancedPlus,-100);
    const auto counterplay_floor=sb4::dpe::derive(p,{},sb4::dpe::Mode::BalancedPlus,-200);
    const auto severe=sb4::dpe::derive(p,{},sb4::dpe::Mode::BalancedPlus,-201);
    const auto neutral=sb4::dpe::derive(p,{},sb4::dpe::Mode::BalancedPlus,0);
    if(winning.simplification<=neutral.simplification ||
       winning.king_safety<=neutral.king_safety ||
       winning.material_preservation<=neutral.material_preservation ||
       winning.aggression>=neutral.aggression || winning.risk_tolerance>=neutral.risk_tolerance ||
       equal_low.aggression!=neutral.aggression ||
       equal_high.aggression!=neutral.aggression ||
       counterplay.aggression<80 || counterplay.initiative<82 ||
       counterplay.piece_activity<84 || counterplay_floor.aggression<80 ||
       severe.aggression!=neutral.aggression) return 7;
    const int weights[]={s.aggression,s.risk_tolerance,s.tactical_urgency,s.defensive_caution,
        s.positional_pressure,s.king_safety,s.initiative,s.simplification,s.piece_activity,
        s.material_preservation};
    for(int v:weights) if(v<0||v>100) return 2;
    sb::MoveList moves;
    sb::generate_legal(p,moves);
    if(moves.empty()) return 3;
    const int bonus=sb4::dpe::quiet_move_order_bonus(p,moves[0],s);
    if(bonus< -120||bonus>120) return 4;
    std::cout<<"DPE bounded STAT vector and move-order test passed\n";
    return 0;
}
