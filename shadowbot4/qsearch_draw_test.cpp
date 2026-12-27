#include "engine.hpp"
#include "attacks.hpp"
#include <iostream>

namespace sb4 {
struct EngineTestAccess {
    static int qsearch(Engine& engine, sb::Position& position) {
        nnue3::Accumulator accumulator{};
        return engine.quiescence(position, accumulator, -INF, INF, 0, 0);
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
    std::cout << "quiescence stalemate correctly scored as draw\n";
    return 0;
}
