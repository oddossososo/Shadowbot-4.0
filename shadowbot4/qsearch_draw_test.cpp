#include "engine.hpp"
#include "attacks.hpp"
#include <iostream>

namespace sb4 {
struct EngineTestAccess {
    static int qsearch(Engine& engine, sb::Position& position, int alpha=-INF, int beta=INF) {
        nnue3::Accumulator accumulator{};
        return engine.quiescence(position, accumulator, alpha, beta, 0, 0, true);
    }
    static int qsearch_repeated_root(Engine& engine, sb::Position& position) {
        engine.repetition_history_={position.key,position.key};
        nnue3::Accumulator accumulator{};
        return engine.quiescence(position, accumulator, -INF, INF, 0, 0, true);
    }
};
}

int main() {
    sb::init_attacks();
    sb::init_zobrist();

    // Black is stalemated: its king is not in check and every adjacent
    // square is controlled by the white queen or king.
    sb::Position position;
    if (!position.set_fen("k7/8/1QK5/8/8/8/8/8 b - - 0 1")) {
        std::cerr << "failed to load stalemate FEN\n";
        return 1;
    }
    if (position.in_check(position.side)) {
        std::cerr << "stalemate fixture unexpectedly has its king in check\n";
        return 2;
    }
    sb::MoveList legal;
    sb::generate_legal(position, legal);
    if (!legal.empty()) {
        std::cerr << "stalemate fixture unexpectedly has legal moves\n";
        return 3;
    }

    sb4::Engine engine;
    const int score = sb4::EngineTestAccess::qsearch(engine, position);
    if (score != 0) {
        std::cerr << "quiescence scored stalemate as " << score << " instead of draw\n";
        return 4;
    }
    const int fail_high_score = sb4::EngineTestAccess::qsearch(engine, position, -sb4::INF, -sb4::INF);
    if (fail_high_score != 0) {
        std::cerr << "quiescence stand-pat cutoff hid stalemate: "
                  << fail_high_score << "\\n";
        return 7;
    }
    std::cout << "quiescence stalemate correctly scored as draw, including fail-high windows\\n";

    sb::Position start;
    if (!start.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1")) {
        std::cerr << "failed to load repetition fixture\n";
        return 5;
    }
    sb4::Engine repetition_engine;
    const int repeated_score = sb4::EngineTestAccess::qsearch_repeated_root(repetition_engine, start);
    if (repeated_score != 0) {
        std::cerr << "quiescence failed to score a threefold repetition as a draw: "
                  << repeated_score << "\n";
        return 6;
    }
    std::cout << "quiescence repetition correctly scored as draw\n";
    return 0;
}
