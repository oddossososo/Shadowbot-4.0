#pragma once
// Dynamic Position Intelligence: position classification and coordinated
// search/style controls. This layer influences preferences and effort only;
// legal moves, mate proofs, and tactical search remain authoritative.
#include "movegen.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

namespace sb4::dpi {

enum class Plan : std::uint8_t { Develop, AttackKing, ImproveWorstPiece, CreatePassedPawn, PushPassedPawn, Simplify, Hold };
enum class Phase : std::uint8_t { Opening, Middlegame, Endgame };
enum class Style : std::uint8_t { Balanced, Tactical, Attacking, Defensive, Positional, Conversion, Survival };

struct OpponentProfile {
    int aggression=50, tactical=50, defensive=50, risk_tolerance=50;
    int observations=0;
    void observe(bool gave_check, bool captured, bool advanced_toward_king,
                 bool made_quiet_development, bool accepted_material_risk) noexcept {
        const auto blend=[](int old_value,int sample,int count) {
            const int weight=std::min(12,count+1);
            return std::clamp((old_value*(weight-1)+sample)/weight,0,100);
        };
        aggression=blend(aggression,(gave_check||advanced_toward_king)?82:(made_quiet_development?35:55),observations);
        tactical=blend(tactical,(gave_check||captured)?78:42,observations);
        defensive=blend(defensive,(made_quiet_development&&!gave_check&&!captured)?72:38,observations);
        risk_tolerance=blend(risk_tolerance,accepted_material_risk?82:45,observations);
        ++observations;
    }
};

struct Signals {
    Phase phase=Phase::Opening;
    Style style=Style::Balanced;
    Plan plan=Plan::Develop;
    int material_balance_cp=0;
    int king_danger=0;
    int hanging_material=0;
    int passed_pawns=0;
    int center_control=0;
    int development_imbalance=0;
    int legal_move_count=0;
    int tactical_density=0;
    int criticality=0;          // 0..100
    int uncertainty=0;           // 0..100
    int risk_tolerance=50;        // 0..100
    int tactical_urgency=50;      // 0..100
    int defensive_caution=50;    // 0..100
    int simplification=50;       // 0..100
    int initiative=50;           // 0..100
    int time_multiplier=1000;     // permille; hard deadline is never extended
    int depth_extension=0;        // additional plies, bounded to 0..1
    int opening_preference=50;
    int endgame_preference=50;
};

inline int clamp100(int v) noexcept { return std::clamp(v,0,100); }
inline int distance(int a,int b) noexcept {
    return std::max(std::abs(sb::file_of(a)-sb::file_of(b)),
                    std::abs(sb::rank_of(a)-sb::rank_of(b)));
}

// Dynamic opponent tendencies can be fed from the game's observed move stream.
// It deliberately does not infer a style from one move.
class OpponentModel {
public:
    void observe(const sb::Position& before,const sb::Move& move) noexcept {
        if(move.from<0||move.to<0||!before.board[move.from])return;
        sb::Position after=before;
        sb::StateInfo state;
        if(!after.make_move(move.from,move.to,move.promotion,state,move.ep,move.castle))return;
        const auto piece=before.board[move.from];
        const bool check=after.in_check(after.side);
        const bool capture=before.is_capture(move);
        const int enemy_king=before.king_square(~before.side);
        const bool toward=enemy_king>=0 && distance(move.to,enemy_king)<distance(move.from,enemy_king);
        const bool quiet_development=!capture&&!check&&sb::type_of(piece)!=sb::PAWN&&
            sb::type_of(piece)!=sb::KING&&before.fullmove<=12;
        const int victim=move.ep?100:(before.board[move.to]?piece_value(sb::type_of(before.board[move.to])):0);
        const int attacker=piece_value(sb::type_of(piece));
        profile_.observe(check,capture,toward,quiet_development,capture&&attacker>victim+80);
    }
    const OpponentProfile& profile() const noexcept { return profile_; }
    void reset() noexcept { profile_=OpponentProfile{}; }
private:
    static int piece_value(sb::PieceType type) noexcept {
        constexpr int values[6]={100,320,330,500,900,20000};
        return type>=sb::PAWN&&type<=sb::KING?values[type]:0;
    }
    OpponentProfile profile_{};
};

inline Signals analyze(const sb::Position& p,int eval_cp,int eval_swing_cp=0,
                       const OpponentProfile& opponent={}) noexcept {
    Signals out;
    constexpr int value[6]={100,320,330,500,900,20000};
    int phase_units=0,own_material=0,enemy_material=0,own_developed=0,enemy_developed=0;
    int attacked_valuable=0, defended_valuable=0, enemy_king_pressure=0, own_king_danger=0;
    int center=0,passed=0,legal_count=0,tactical=0;
    for(int sq=0;sq<64;++sq) {
        const auto pc=p.board[sq]; if(!pc)continue;
        const auto side=sb::color_of(pc); const auto type=sb::type_of(pc);
        const int sign=side==p.side?1:-1;
        if(type!=sb::PAWN&&type!=sb::KING) {
            if(sign>0)own_material+=value[type]; else enemy_material+=value[type];
            phase_units+=type==sb::QUEEN?4:(type==sb::ROOK?2:1);
            const int home_rank=side==sb::WHITE?0:7;
            if(sb::rank_of(sq)!=home_rank&&type!=sb::ROOK) {
                if(sign>0)++own_developed; else ++enemy_developed;
            }
        }
        if((sb::file_of(sq)>=2&&sb::file_of(sq)<=5)&&
           (sb::rank_of(sq)>=2&&sb::rank_of(sq)<=5))center+=sign;
        if(type==sb::PAWN) {
            bool is_passed=true;
            for(int q=0;q<64&&is_passed;++q) {
                const auto enemy=p.board[q];
                if(!enemy||sb::color_of(enemy)==side||sb::type_of(enemy)!=sb::PAWN)continue;
                if(std::abs(sb::file_of(q)-sb::file_of(sq))<=1 &&
                   (side==sb::WHITE?sb::rank_of(q)>sb::rank_of(sq):sb::rank_of(q)<sb::rank_of(sq)))
                    is_passed=false;
            }
            if(is_passed)passed+=sign;
        }
        if(type==sb::QUEEN||type==sb::ROOK||type==sb::KNIGHT||type==sb::BISHOP) {
            const bool attacked=p.attacked(sq,~side);
            const bool defended=p.attacked(sq,side);
            if(attacked&&!defended) {
                if(sign>0)attacked_valuable+=value[type]; else enemy_king_pressure+=value[type];
            }
            if(type==sb::QUEEN||type==sb::ROOK) {
                if(attacked&&sign>0)++own_king_danger;
            }
        }
    }
    sb::MoveList moves;
    sb::Position copy=p; sb::generate_legal(copy,moves); legal_count=moves.size();
    for(int i=0;i<moves.size();++i) {
        const auto& m=moves[i];
        if(p.is_capture(m)||m.promotion!=sb::NO_PIECE)++tactical;
        sb::Position child=p;sb::StateInfo st;
        if(child.make_move(m.from,m.to,m.promotion,st,m.ep,m.castle)&&child.in_check(child.side))
            ++tactical;
    }
    out.material_balance_cp=(own_material-enemy_material);
    out.king_danger=std::min(100,own_king_danger*24+
        (p.in_check(p.side)?45:0)+std::max(0,attacked_valuable-250)/12);
    out.hanging_material=attacked_valuable;
    out.passed_pawns=passed;
    out.center_control=center;
    out.development_imbalance=own_developed-enemy_developed;
    out.legal_move_count=legal_count;
    out.tactical_density=std::min(100,tactical*100/std::max(1,legal_count));
    out.phase=phase_units<=8?Phase::Endgame:(p.fullmove<=12&&phase_units>=14?Phase::Opening:Phase::Middlegame);
    out.criticality=clamp100((p.in_check(p.side)?45:0)+out.king_danger/2+
        out.tactical_density/3+std::min(20,std::abs(eval_swing_cp)/12));
    out.uncertainty=clamp100(15+out.tactical_density/2+
        std::min(30,std::abs(eval_swing_cp)/8)+(legal_count<=3?20:0));
    const bool behind=eval_cp< -180, ahead=eval_cp>180;
    out.risk_tolerance=clamp100(50+(behind?22:0)-(ahead?18:0)+
        (opponent.defensive-50)/5-(opponent.aggression-50)/8);
    out.tactical_urgency=clamp100(45+out.criticality/2+(opponent.tactical-50)/4);
    out.defensive_caution=clamp100(45+out.king_danger/2+(ahead?12:0));
    out.simplification=clamp100(50+(ahead?25:0)-(behind?22:0)+
        (out.phase==Phase::Endgame?8:0));
    out.initiative=clamp100(50+std::max(0,center)*5+std::max(0,-out.development_imbalance)*3);
    out.time_multiplier=1000+out.criticality*4+out.uncertainty*2;
    out.depth_extension=out.criticality>=68?1:0;
    out.opening_preference=clamp100(50+(out.phase==Phase::Opening?18:0)+out.development_imbalance*4);
    out.endgame_preference=clamp100(50+(out.phase==Phase::Endgame?25:0)+std::max(0,passed)*8);
    if(p.in_check(p.side)||out.king_danger>=55)out.style=Style::Survival;
    else if(behind&&out.criticality>=35)out.style=Style::Attacking;
    else if(ahead&&out.simplification>=65)out.style=Style::Conversion;
    else if(out.tactical_density>=45)out.style=Style::Tactical;
    else if(out.phase==Phase::Endgame)out.style=Style::Positional;
    else out.style=Style::Balanced;
    if(out.style==Style::Survival)out.plan=Plan::Hold;
    else if(out.style==Style::Conversion)out.plan=Plan::Simplify;
    else if(out.phase==Phase::Endgame&&passed>0)out.plan=Plan::PushPassedPawn;
    else if(passed<0)out.plan=Plan::CreatePassedPawn;
    else if(out.king_danger<25&&enemy_king_pressure>300)out.plan=Plan::AttackKing;
    else if(out.phase==Phase::Opening)out.plan=Plan::Develop;
    else out.plan=Plan::ImproveWorstPiece;
    return out;
}
} // namespace sb4::dpi
