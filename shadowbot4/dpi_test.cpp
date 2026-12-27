#include "dpi.hpp"
#include "attacks.hpp"
#include <iostream>

int main() {
    sb::init_attacks();
    sb::init_zobrist();
    sb::Position opening;
    if(!opening.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1")) return 1;
    const auto calm=sb4::dpi::analyze(opening,0);
    if(calm.phase!=sb4::dpi::Phase::Opening||calm.legal_move_count!=20) return 2;
    if(calm.time_multiplier<1000||calm.time_multiplier>1600||calm.depth_extension<0||calm.depth_extension>1) return 3;

    sb::Position danger;
    if(!danger.set_fen("r3k2r/ppp2ppp/2n1bn2/3qp3/3PP3/2N1BN2/PPP2PPP/R2Q1RK1 w kq - 0 1")) return 4;
    const auto urgent=sb4::dpi::analyze(danger,-420,180);
    if(urgent.criticality<calm.criticality) return 5;

    sb4::dpi::OpponentModel model;
    sb::MoveList moves;
    sb::generate_legal(opening,moves);
    if(moves.empty()) return 6;
    model.observe(opening,moves[0]);
    if(model.profile().observations!=1) return 7;

    const auto bounded=sb4::dpi::analyze(opening,500,0,model.profile());
    const int values[]={bounded.criticality,bounded.uncertainty,bounded.risk_tolerance,
        bounded.tactical_urgency,bounded.defensive_caution,bounded.simplification,
        bounded.initiative,bounded.opening_preference,bounded.endgame_preference};
    for(int value:values) if(value<0||value>100) return 8;
    std::cout<<"DPI phase, criticality, bounded controls, and opponent model tests passed\n";
    return 0;
}
