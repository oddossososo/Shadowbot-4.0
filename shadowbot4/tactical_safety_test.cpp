#include "engine.hpp"
#include "attacks.hpp"

#include <iostream>
#include <string>
#include <vector>

namespace sb4 {
struct EngineTestAccess {
    static int see(const Engine& engine,sb::Position position,const sb::Move& move){
        return engine.see(position,move);
    }
};
}

namespace {
bool play(sb::Position& position,const std::string& uci){
    sb::Move move;
    if(!sb::parse_uci_move(position,uci,move)){
        std::cerr<<"Could not parse fixture move "<<uci<<" in "<<position.fen()<<"\n";
        return false;
    }
    sb::StateInfo state;
    if(!position.make_move(move.from,move.to,move.promotion,state,move.ep,move.castle)){
        std::cerr<<"Could not apply fixture move "<<uci<<"\n";
        return false;
    }
    return true;
}
bool choose_not(sb4::Engine& engine,const sb::Position& position,
                const std::string& forbidden,const char* label){
    sb4::Limits limits;
    limits.depth=8;
    limits.node_limit=500000;
    const auto result=engine.search(position,limits);
    const auto chosen=sb::move_to_uci(result.best);
    std::cout<<label<<": "<<chosen<<" (depth "<<result.depth
             <<", nodes "<<result.nodes<<")\n";
    if(chosen==forbidden){
        std::cerr<<label<<" selected the known tactical blunder "<<forbidden<<"\n";
        return false;
    }
    return result.best.from>=0;
}
}

int main(){
    sb::init_attacks();
    sb::init_zobrist();
    sb::Position position;
    if(!position.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"))
        return 1;

    // Recreate the supplied Petrov/Stafford game through 6...Nxd2.
    const std::vector<std::string> opening={
        "e2e4","e7e5","g1f3","g8f6","f3e5","b8c6",
        "e5c6","f6e4","c6d8","e8d8","b1a3","e4d2"
    };
    for(const auto& move:opening)if(!play(position,move))return 1;

    sb4::Engine engine;
    // Verify the exact tactical capture is visible to move generation and SEE.
    sb::Position rook_test=position;
    sb::Move rook_move;
    if(!sb::parse_uci_move(rook_test,"a1b1",rook_move))return 1;
    sb::StateInfo rook_state;
    if(!rook_test.make_move(rook_move.from,rook_move.to,rook_move.promotion,
                            rook_state,rook_move.ep,rook_move.castle))return 1;
    sb::MoveList replies;
    sb::generate_legal(rook_test,replies);
    bool found_knight_capture=false;
    for(const auto& reply:replies){
        if(sb::move_to_uci(reply)!="d2b1")continue;
        found_knight_capture=true;
        const int see=sb4::EngineTestAccess::see(engine,rook_test,reply);
        std::cout<<"SEE for ...Nxb1: "<<see<<"\\n";
        if(see<80){
            std::cerr<<"SEE failed to recognize the rook-winning capture\\n";
            return 1;
        }
    }
    if(!found_knight_capture){
        std::cerr<<"Legal ...Nxb1 capture missing after Rb1\\n";
        return 1;
    }
    // 7.Rb1?? allows ...Nxb1, winning the rook after the a3-knight is
    // tactically overloaded by ...Bxa3. The engine must prefer a safe move.
    if(!choose_not(engine,position,"a1b1","after 6...Nxd2"))return 1;

    // Recreate the played blunder and verify the next decision too.
    if(!play(position,"a1b1"))return 1;
    if(!play(position,"d2b1"))return 1;
    // 8.Bd2?? places the c1-bishop on the knight's capture square.
    if(!choose_not(engine,position,"c1d2","after 7...Nxb1"))return 1;

    std::cout<<"PASS 0Gv75rGp tactical safety regressions\n";
    return 0;
}
