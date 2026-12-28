#include "engine.hpp"
#include "attacks.hpp"
#include <iostream>
#include <string>

namespace sb4 {
struct EngineTestAccess {
    static int evaluate_white(Engine& engine,const sb::Position& p){
        nnue3::Accumulator acc{};
        const int score=engine.evaluate(p,acc);
        return p.side==sb::WHITE?score:-score;
    }
};
}
int main(){
    sb4::Engine engine;
    engine.set_eval_file("");
    sb::Position start,developed,castled,wing_push;
    if(!start.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1") ||
       !developed.set_fen("r1bqk1nr/pppp1ppp/2n5/4p3/2B1P3/5N2/PPPP1PPP/RN1QK2R w KQkq - 2 3") ||
       !castled.set_fen("r1bqk1nr/pppp1ppp/2n5/4p3/2B1P3/5N2/PPPP1PPP/RN1Q1RK1 w kq - 4 5") ||
       !wing_push.set_fen("rnbqkbnr/pppppppp/8/8/7P/8/PPPPPPP1/RNBQKBNR b KQkq - 0 1")){
        std::cerr<<"opening test FEN invalid\n";return 1;
    }
    const int base=sb4::EngineTestAccess::evaluate_white(engine,start);
    const int push=sb4::EngineTestAccess::evaluate_white(engine,wing_push);
    const int castle=sb4::EngineTestAccess::evaluate_white(engine,castled);
    if(push>base+20){std::cerr<<"early wing-pawn push penalty missing: "<<push<<" vs "<<base<<"\n";return 2;}
    if(castle<=base+20){std::cerr<<"early castling bonus missing: "<<castle<<" vs "<<base<<"\n";return 3;}

    sb::Position opening;
    if(!opening.set_fen("r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 2 3"))return 4;
    engine.new_game();
    sb4::Limits limits;limits.depth=5;limits.node_limit=150000;
    const auto result=engine.search(opening,limits);
    const std::string best=sb::move_to_uci(result.best);
    if(best!="f1b5" && best!="f1c4" && best!="b1c3" && best!="d2d4"){
        std::cerr<<"opening regression: expected Bb5/Bc4/Nc3/d4, got "<<best<<"\n";
        return 5;
    }
    std::cout<<"PASS opening development and castling: "<<best<<"\n";
    return 0;
}
