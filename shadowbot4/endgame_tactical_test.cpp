#include "engine.hpp"
#include "attacks.hpp"
#include <algorithm>
#include <array>
#include <iostream>
#include <set>
#include <string>
#include <vector>

namespace sb4 {
struct EngineTestAccess {
    static int evaluate_white(Engine& engine,const sb::Position& position){
        nnue3::Accumulator accumulator{};
        const int score=engine.evaluate(position,accumulator);
        return position.side==sb::WHITE?score:-score;
    }
};
}

namespace {
int king_distance(int a,int b){
    return std::max(std::abs(sb::file_of(a)-sb::file_of(b)),
                    std::abs(sb::rank_of(a)-sb::rank_of(b)));
}
char fen_piece(sb::Piece piece){
    char c=' ';
    switch(sb::type_of(piece)){
    case sb::PAWN:c='p';break;case sb::KNIGHT:c='n';break;
    case sb::BISHOP:c='b';break;case sb::ROOK:c='r';break;
    case sb::QUEEN:c='q';break;case sb::KING:c='k';break;
    default:return ' ';
    }
    return sb::color_of(piece)==sb::WHITE?char(c-'a'+'A'):c;
}
std::string make_fen(const std::array<sb::Piece,64>& board,sb::Color side){
    std::string fen;
    for(int rank=7;rank>=0;--rank){
        int empty=0;
        for(int file=0;file<8;++file){
            const auto piece=board[sb::make_square(file,rank)];
            if(piece==sb::EMPTY){++empty;continue;}
            if(empty){fen+=char('0'+empty);empty=0;}
            fen+=fen_piece(piece);
        }
        if(empty)fen+=char('0'+empty);
        if(rank)fen+='/';
    }
    fen+=side==sb::WHITE?" w - - 0 1":" b - - 0 1";
    return fen;
}
bool find_mate(sb::Position position,sb::Move& mating_move){
    sb::MoveList moves;sb::generate_legal(position,moves);
    for(const auto& move:moves){
        sb::StateInfo state;
        if(!position.make_move(move.from,move.to,move.promotion,state,move.ep,move.castle))continue;
        bool mate=false;
        if(position.in_check(position.side)){
            sb::MoveList replies;sb::generate_legal(position,replies);
            mate=replies.empty();
        }
        position.unmake_move(state);
        if(mate){mating_move=move;return true;}
    }
    return false;
}
bool run_mate_case(sb4::Engine& engine,const std::string& fen,
                   const std::string& label,const std::string& expected_move={}){
    sb::Position position;
    if(!position.set_fen(fen)){std::cerr<<label<<": invalid FEN\n";return false;}
    sb::Move proof;
    if(!find_mate(position,proof)){std::cerr<<label<<": fixture has no mate in one\n";return false;}
    if(!expected_move.empty()){
        sb::Move expected;
        if(!sb::parse_uci_move(position,expected_move,expected)){
            std::cerr<<label<<": expected move is illegal\n";return false;
        }
        sb::Position verify=position;sb::StateInfo state;
        if(!verify.make_move(expected.from,expected.to,expected.promotion,state,expected.ep,expected.castle)||
           !verify.in_check(verify.side)){
            std::cerr<<label<<": expected move does not give check\n";return false;
        }
        sb::MoveList replies;sb::generate_legal(verify,replies);
        if(!replies.empty()){std::cerr<<label<<": expected move is not mate\n";return false;}
    }
    engine.new_game();
    sb4::Limits limits;limits.depth=3;limits.node_limit=20000;
    const auto result=engine.search(position,limits);
    if(result.best.from<0||result.score<sb4::MATE-sb4::MAX_PLY){
        std::cerr<<label<<": engine failed to report a proven mate; score="
                 <<result.score<<" nodes="<<result.nodes<<"\n";return false;
    }
    sb::Position child=position;sb::StateInfo state;
    if(!child.make_move(result.best.from,result.best.to,result.best.promotion,
                        state,result.best.ep,result.best.castle)||!child.in_check(child.side)){
        std::cerr<<label<<": returned move does not give check\n";return false;
    }
    sb::MoveList replies;sb::generate_legal(child,replies);
    if(!replies.empty()){
        std::cerr<<label<<": returned move is not checkmate: "
                 <<sb::move_to_uci(result.best)<<"\n";return false;
    }
    if(!expected_move.empty()&&sb::move_to_uci(result.best)!=expected_move){
        std::cerr<<label<<": expected "<<expected_move<<" but selected "
                 <<sb::move_to_uci(result.best)<<"\n";return false;
    }
    std::cout<<"PASS "<<label<<": "<<sb::move_to_uci(result.best)
             <<" nodes="<<result.nodes<<"\n";
    return true;
}
bool endgame_eval_tests(){
    sb4::Engine engine;engine.set_eval_file("");
    auto eval=[&](const std::string& fen){
        sb::Position p;
        if(!p.set_fen(fen))return -sb4::INF;
        return sb4::EngineTestAccess::evaluate_white(engine,p);
    };
    const int advanced=eval("7k/8/8/3P4/8/8/8/K7 w - - 0 1");
    const int backward=eval("7k/8/8/8/3P4/8/8/K7 w - - 0 1");
    if(advanced<=backward){std::cerr<<"advanced passer should outscore the backward passer\n";return false;}

    const int connected=eval("7k/8/8/2PP4/8/8/8/K7 w - - 0 1");
    const int split=eval("7k/8/8/2P4P/8/8/8/K7 w - - 0 1");
    if(connected<=split){std::cerr<<"connected passed pawns should receive a bonus\n";return false;}

    const int supported=eval("7k/8/8/3P4/2P5/8/8/K7 w - - 0 1");
    const int unsupported=eval("7k/8/8/3P4/8/2P5/8/K7 w - - 0 1");
    if(supported<=unsupported){std::cerr<<"pawn-protected passer should outscore unsupported passer\n";return false;}

    const int close_king=eval("7k/8/8/3P4/8/8/8/2K5 w - - 0 1");
    const int distant_king=eval("7k/8/8/3P4/8/8/8/K7 w - - 0 1");
    if(close_king<=distant_king){std::cerr<<"king proximity to passer should be rewarded\n";return false;}

    const int unstoppable=eval("7k/8/8/3P4/8/8/8/K7 w - - 0 1");
    const int catchable=eval("8/4k3/8/3P4/8/8/8/K7 w - - 0 1");
    if(unstoppable<=catchable){std::cerr<<"rule-of-square passer should outscore catchable passer\n";return false;}

    const int same_bishops=eval("5b1k/8/8/8/3P4/8/8/K1B5 w - - 0 1");
    const int opposite_bishops=eval("4b2k/8/8/8/3P4/8/8/K1B5 w - - 0 1");
    if(opposite_bishops>=same_bishops){std::cerr<<"opposite-coloured bishop ending should be scaled down\n";return false;}

    const int philidor_like=eval("8/4k3/8/4P3/8/r7/8/R3K3 w - - 0 1");
    const int rook_endgame_open=eval("7k/8/8/4P3/8/r7/8/R3K3 w - - 0 1");
    if(philidor_like>=rook_endgame_open){std::cerr<<"Philidor-like defensive shell should reduce the score\n";return false;}

    const int lucena_like=eval("r6k/8/4K3/4P3/8/8/8/4R3 w - - 0 1");
    const int lucena_missing=eval("r6k/8/8/4P3/4K3/8/8/4R3 w - - 0 1");
    if(lucena_like<=lucena_missing){std::cerr<<"Lucena-like king-front/rook-behind setup should be rewarded\n";return false;}

    std::cout<<"PASS pure-C++ endgame evaluation: passer race, connected/protected passers, king proximity, opposite bishops, Philidor/Lucena cues\n";
    return true;
}
bool generated_mate_suite(){
    sb4::Engine engine;
    int total=0,back_rank=0,king_zone_sacrifices=0;
    std::set<std::string> seen;
    for(sb::Color attacker:{sb::WHITE,sb::BLACK}){
        for(int own_king=0;own_king<64&&total<32;++own_king){
            for(int enemy_king=0;enemy_king<64&&total<32;++enemy_king){
                if(king_distance(own_king,enemy_king)<=1)continue;
                for(int queen=0;queen<64&&total<32;++queen){
                    if(queen==own_king||queen==enemy_king)continue;
                    std::array<sb::Piece,64> board{};
                    board[own_king]=sb::make_piece(attacker,sb::KING);
                    board[enemy_king]=sb::make_piece(~attacker,sb::KING);
                    board[queen]=sb::make_piece(attacker,sb::QUEEN);
                    const std::string fen=make_fen(board,attacker);
                    if(!seen.insert(fen).second)continue;
                    sb::Position p;
                    if(!p.set_fen(fen)||p.in_check(~attacker))continue;
                    sb::Move mate;
                    if(!find_mate(p,mate))continue;

                    const int enemy_home=attacker==sb::WHITE?7:0;
                    if(sb::rank_of(enemy_king)==enemy_home&&
                       sb::rank_of(mate.to)==enemy_home)++back_rank;
                    if(king_distance(mate.to,enemy_king)<=1&&
                       king_distance(own_king,mate.to)<=1)++king_zone_sacrifices;

                    if(!run_mate_case(engine,fen,"generated KQK mate "+std::to_string(total+1)))return false;
                    ++total;
                }
            }
        }
    }
    if(total<20){std::cerr<<"only generated "<<total<<" deterministic mate fixtures\n";return false;}
    if(back_rank==0){std::cerr<<"generated suite did not cover a back-rank mate\n";return false;}
    if(king_zone_sacrifices==0){std::cerr<<"generated suite did not cover a protected king-zone queen sacrifice\n";return false;}
    std::cout<<"PASS generated tactical suite: "<<total<<" forced mates, "
             <<back_rank<<" back-rank patterns, "<<king_zone_sacrifices
             <<" protected king-zone sacrifices\n";
    return true;
}
}

int main(){
    sb::init_attacks();sb::init_zobrist();
    bool ok=endgame_eval_tests();

    // Regression from the real missed-mate line: ...Qe1#.
    sb4::Engine mate_engine;
    ok=run_mate_case(mate_engine,
        "r3kb1r/ppp1nppp/2p5/4p1B1/8/8/PPP1qPPP/RN4K1 b kq - 1 10",
        "missed ...Qe1# regression","e2e1")&&ok;
    ok=generated_mate_suite()&&ok;
    return ok?0:1;
}
