#include "engine.hpp"
#include "attacks.hpp"
#include <iostream>

namespace sb4 {
struct EngineTestAccess {
    static int penalty(const Engine& engine,const sb::Position& root,const sb::Move& move,
                       const sb::Move& last,bool has_last) {
        return engine.root_move_safety_penalty(root,move,last,has_last);
    }
};
}

int main() {
    sb::init_attacks();
    sb4::Engine engine;
    engine.set_eval_file("");

    sb::Position previous, attacked, safe;
    if (!previous.set_fen("4k2r/pppp1pp1/8/7p/6Q1/8/PPPP1PPP/R3K2R w KQk - 0 30") ||
        !attacked.set_fen("4k2r/pppp1pp1/8/7p/6Q1/8/PPPP1PPP/1R2K2R w Kk - 1 30") ||
        !safe.set_fen("4k2r/pppp1pp1/8/8/6Q1/8/PPPP1PPP/1R2K2R w Kk - 1 30")) {
        std::cerr << "invalid tactical-safety regression FEN\n";
        return 1;
    }

    sb::Move last, reversal, queen_escape;
    if (!sb::parse_uci_move(previous,"a1b1",last) ||
        !sb::parse_uci_move(attacked,"b1a1",reversal) ||
        !sb::parse_uci_move(attacked,"g4e2",queen_escape)) {
        std::cerr << "could not parse tactical-safety regression moves\n";
        return 2;
    }

    const int hanging_queen = sb4::EngineTestAccess::penalty(engine,attacked,reversal,last,true);
    const int queen_escape_penalty = sb4::EngineTestAccess::penalty(engine,attacked,queen_escape,last,true);
    if (hanging_queen < 750) {
        std::cerr << "move leaving the queen en prise was not rejected strongly: "
                  << hanging_queen << " cp\n";
        return 3;
    }
    if (queen_escape_penalty != 0) {
        std::cerr << "safe queen retreat received an unexpected penalty: "
                  << queen_escape_penalty << " cp\n";
        return 4;
    }

    const int reversal_penalty = sb4::EngineTestAccess::penalty(engine,safe,reversal,last,true);
    if (reversal_penalty != 65) {
        std::cerr << "unproductive two-ply reversal penalty mismatch: "
                  << reversal_penalty << " cp\n";
        return 5;
    }

    const int no_history_penalty = sb4::EngineTestAccess::penalty(engine,safe,reversal,
                                                                  sb::Move::NO_MOVE,false);
    if (no_history_penalty != 0) {
        std::cerr << "reversal penalty applied without game history\n";
        return 6;
    }

    sb4::Limits search_limits;
    search_limits.depth=3;
    search_limits.node_limit=50000;
    search_limits.last_own_move=last;
    search_limits.has_last_own_move=true;
    const auto search_result=engine.search(attacked,search_limits);
    if(search_result.best==reversal){
        std::cerr << "root selection still chose the queen-hanging rook reversal\n";
        return 15;
    }

    sb::Position promotion_position, promotion_block_position;
    if (!promotion_position.set_fen("4k3/8/8/8/8/3K4/4N1p1/R1B4q w - - 0 34") ||
        !promotion_block_position.set_fen("4k2r/8/8/8/8/3K4/4N1p1/R1B5 w k - 0 34")) {
        std::cerr << "invalid passed-pawn promotion regression FEN\n";
        return 7;
    }
    sb::Move rook_shuffle, block_promotion;
    if (!sb::parse_uci_move(promotion_position,"a1b1",rook_shuffle) ||
        !sb::parse_uci_move(promotion_block_position,"e2g1",block_promotion)) {
        std::cerr << "could not parse promotion-threat regression moves\n";
        return 8;
    }
    const int promotion_allowed = sb4::EngineTestAccess::penalty(
        engine,promotion_position,rook_shuffle,sb::Move::NO_MOVE,false);
    const int promotion_blocked = sb4::EngineTestAccess::penalty(
        engine,promotion_block_position,block_promotion,sb::Move::NO_MOVE,false);
    if (promotion_allowed < 200) {
        std::cerr << "protected immediate promotion threat was not penalized by its material swing: "
                  << promotion_allowed << " cp\n";
        return 9;
    }
    if (promotion_blocked != 0) {
        std::cerr << "move that blocks promotion received a false penalty: "
                  << promotion_blocked << " cp\n";
        return 10;
    }

    sb::Position passed_threat;
    if (!passed_threat.set_fen("4k2r/8/8/8/8/5p2/6P1/R3K3 w k - 0 26")) {
        std::cerr << "invalid seventh-rank pawn-threat regression FEN\n";
        return 11;
    }
    sb::Move allow_pawn_advance, stop_pawn_advance;
    if (!sb::parse_uci_move(passed_threat,"a1b1",allow_pawn_advance) ||
        !sb::parse_uci_move(passed_threat,"g2f3",stop_pawn_advance)) {
        std::cerr << "could not parse seventh-rank pawn-threat regression moves\n";
        return 12;
    }
    const int allow_advance_penalty = sb4::EngineTestAccess::penalty(
        engine,passed_threat,allow_pawn_advance,sb::Move::NO_MOVE,false);
    const int stop_advance_penalty = sb4::EngineTestAccess::penalty(
        engine,passed_threat,stop_pawn_advance,sb::Move::NO_MOVE,false);
    if (allow_advance_penalty < 450) {
        std::cerr << "one-move-away promotion threat was not penalized: "
                  << allow_advance_penalty << " cp\n";
        return 13;
    }
    if (stop_advance_penalty != 0) {
        std::cerr << "move preventing the promotion route received a false penalty: "
                  << stop_advance_penalty << " cp\n";
        return 14;
    }

    std::cout << "PASS queen safety, promotion threats and anti-shuffle checks\n";
    return 0;
}
