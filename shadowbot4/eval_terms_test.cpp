#include "eval_terms.hpp"
#include "engine.hpp"
#include <iostream>
#include <string>

int main() {
    sb::init_attacks();
    sb::Position start, wing, developed, castled, opening, same_board_late;
    if (!start.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1") ||
        !wing.set_fen("rnbqkbnr/pppppppp/8/8/7P/8/PPPPPPP1/RNBQKBNR w KQkq - 0 1") ||
        !developed.set_fen("rnbqkbnr/pppppppp/8/8/8/5N2/PPPPPPPP/RNBQKB1R w KQkq - 0 1") ||
        !castled.set_fen("rnbqkbnr/pppppppp/8/8/2B5/5N2/PPPPPPPP/RNBQ1RK1 w kq - 2 3") ||
        !same_board_late.set_fen("rnbqkbnr/pppppppp/8/8/7P/8/PPPPPPP1/RNBQKBNR w KQkq - 0 50") ||
        !opening.set_fen("r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 2 3")) {
        std::cerr << "evaluation test FEN invalid\n";
        return 1;
    }

    const int base = sb4::eval_terms::white_score(start);
    const int wing_score = sb4::eval_terms::white_score(wing);
    if (wing_score >= base) {
        std::cerr << "premature wing-pawn advance was not penalized: "
                  << wing_score << " vs " << base << "\n";
        return 2;
    }
    if (sb4::eval_terms::white_score(same_board_late) != wing_score) {
        std::cerr << "evaluation depends on fullmove number (TT key instability)\n";
        return 3;
    }
    if (sb4::eval_terms::white_score(developed) <= base) {
        std::cerr << "minor-piece development/central control reward missing\n";
        return 4;
    }
    if (sb4::eval_terms::white_score(castled) <= sb4::eval_terms::white_score(developed)) {
        std::cerr << "early castling reward missing\n";
        return 5;
    }

    sb4::Engine engine;
    engine.set_eval_file("");
    engine.new_game();
    sb4::Limits limits;
    limits.depth = 5;
    limits.node_limit = 150000;
    const auto result = engine.search(opening, limits);
    const std::string best = sb::move_to_uci(result.best);
    if (best != "f1b5" && best != "f1c4" && best != "b1c3" && best != "d2d4") {
        std::cerr << "opening regression expected Bb5/Bc4/Nc3/d4, got " << best << "\n";
        return 6;
    }
    std::cout << "PASS deterministic evaluation terms and opening regression: " << best << "\n";
    return 0;
}
