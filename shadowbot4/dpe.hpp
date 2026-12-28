#pragma once
// Dynamic Playstyle Engine v2: Balanced+ default and bounded Reckless preset.
#include "movegen.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

namespace sb4::dpe {
struct StyleVector {
    int aggression=50, risk_tolerance=50, tactical_urgency=50;
    int defensive_caution=50, positional_pressure=50, king_safety=50;
    int initiative=50, simplification=50, piece_activity=50, material_preservation=50;
};
struct OpponentProfile {
    int aggression=50, tactical=50, defensive=50, risk_tolerance=50;
};
inline int clamp_weight(int v) noexcept { return std::clamp(v,0,100); }

enum class Mode : std::uint8_t { BalancedPlus=0, Reckless=1 };

inline StyleVector derive(const sb::Position& p,const OpponentProfile& opponent={},Mode mode=Mode::BalancedPlus,int eval_cp=0) noexcept {
    constexpr int values[6]={100,320,335,500,950,20000};
    int balance=0, own_nonpawn=0, enemy_nonpawn=0;
    for(int type=sb::KNIGHT;type<=sb::QUEEN;++type) {
        const int own=std::popcount(p.piece_bb[p.side][type]);
        const int enemy=std::popcount(p.piece_bb[~p.side][type]);
        balance+=(own-enemy)*values[type];
        own_nonpawn+=own; enemy_nonpawn+=enemy;
    }
    const bool ahead=balance>180, behind=balance< -180, checked=p.in_check(p.side);
    const int enemy_king=p.king_square(~p.side), own_king=p.king_square(p.side);
    int proximity=0, exposed=0;
    if(enemy_king>=0) for(int type=sb::KNIGHT;type<=sb::QUEEN;++type) {
        auto bb=p.piece_bb[p.side][type];
        while(bb) {
            const int sq=std::countr_zero(bb); bb&=bb-1;
            const int d=std::max(std::abs(sb::file_of(sq)-sb::file_of(enemy_king)),
                                 std::abs(sb::rank_of(sq)-sb::rank_of(enemy_king)));
            if(d<=2) ++proximity;
        }
    }
    if(own_king>=0) for(int df=-1;df<=1;++df) for(int dr=-1;dr<=1;++dr) {
        const int f=sb::file_of(own_king)+df, r=sb::rank_of(own_king)+dr;
        if(f>=0&&f<8&&r>=0&&r<8&&p.attacked(sb::make_square(f,r),~p.side)) ++exposed;
    }
    // Balanced+ is deliberately a little more proactive than a neutral 50/50 baseline.
    std::array<int,10> base{
        clamp_weight(58+(behind?18:0)-(ahead?8:0)+proximity*5),
        clamp_weight(48+(behind?24:0)-(ahead?12:0)),
        clamp_weight(65+(checked?25:0)+proximity*4),
        clamp_weight(65+(checked?25:0)+exposed*5),
        clamp_weight(60+proximity*4),
        clamp_weight(60+exposed*5-(checked?8:0)),
        clamp_weight(60+proximity*5),
        clamp_weight(50+(ahead?28:0)-(behind?12:0)),
        clamp_weight(60+(own_nonpawn>enemy_nonpawn?4:0)),
        clamp_weight(65+(behind?15:0)-(ahead?8:0))
    };
    if(mode==Mode::Reckless) {
        // Holy Chess wink: deliberately high-variance style, never a tactical override.
        base[0]=clamp_weight(base[0]+24);
        base[1]=clamp_weight(base[1]+32);
        base[2]=clamp_weight(base[2]+12);
        base[3]=clamp_weight(base[3]-18);
        base[4]=clamp_weight(base[4]+8);
        base[6]=clamp_weight(base[6]+18);
        base[7]=clamp_weight(base[7]-20);
        base[9]=clamp_weight(base[9]-20);
    }
    base[0]=clamp_weight(base[0]+(opponent.defensive-50)/5-(opponent.aggression-50)/8);
    base[1]=clamp_weight(base[1]+(opponent.tactical-50)/6);
    base[2]=clamp_weight(base[2]+(opponent.tactical-50)/5);
    base[3]=clamp_weight(base[3]+(opponent.aggression-50)/6);
    base[4]=clamp_weight(base[4]+(opponent.defensive-50)/8);
    base[9]=clamp_weight(base[9]-(opponent.risk_tolerance-50)/8);
    std::array<int,10> stat=base;
    for(int layer=0;layer<10;++layer) {
        const int i=layer%10, j=(i+1)%10, k=(i+3)%10;
        const int mixed=(2*stat[i]+stat[j]+base[k])/4;
        const int curved=(mixed*(200-mixed))/100;
        stat[i]=clamp_weight((3*mixed+curved)/4);
    }
    if(mode==Mode::Reckless) {
        // Apply the evaluation response after STAT mixing so the final controller
        // preserves the intended ordering: level/behind = more willing to take
        // calculated risks; clearly ahead = protect the advantage.
        const bool level=std::abs(eval_cp)<=120;
        const bool clearly_ahead=eval_cp>=250;
        const bool clearly_behind=eval_cp<=-250;
        stat[0]=clamp_weight(stat[0]+(level?5:(clearly_behind?4:0)));
        stat[1]=clamp_weight(stat[1]+(level?8:(clearly_behind?12:(clearly_ahead?-8:0))));
        stat[2]=clamp_weight(stat[2]+(level?4:0));
        stat[3]=clamp_weight(stat[3]-(level?3:0));
        stat[6]=clamp_weight(stat[6]+(level?6:(clearly_behind?3:(clearly_ahead?-4:0))));
        stat[7]=clamp_weight(stat[7]-(level?5:0));
    }
    if(mode==Mode::BalancedPlus) {
        // Three-zone Balanced+ response, driven by a root-perspective centipawn score.
        // The neutral band deliberately leaves the adaptive STAT vector untouched.
        if(eval_cp>150) {
            stat[0]=clamp_weight(stat[0]-12);  // reduce speculative aggression
            stat[1]=clamp_weight(stat[1]-18);  // avoid unnecessary risk
            stat[2]=clamp_weight(stat[2]+8);
            stat[3]=clamp_weight(stat[3]+18);
            stat[4]=clamp_weight(stat[4]+8);
            stat[5]=clamp_weight(stat[5]+22); // secure the king
            stat[6]=clamp_weight(stat[6]-4);
            stat[7]=clamp_weight(stat[7]+30); // welcome sound trades
            stat[8]=clamp_weight(stat[8]+8);
            stat[9]=clamp_weight(stat[9]+22); // preserve the material edge
        } else if(eval_cp>=-200 && eval_cp< -30) {
            // Balanced+ counterplay profile: approximately 80/100 aggression.
            stat[0]=clamp_weight(std::max(stat[0],80));
            stat[1]=clamp_weight(std::max(stat[1],78));
            stat[2]=clamp_weight(std::max(stat[2],82));
            stat[3]=clamp_weight(std::min(stat[3],42));
            stat[4]=clamp_weight(std::max(stat[4],74));
            stat[5]=clamp_weight(std::min(stat[5],52));
            stat[6]=clamp_weight(std::max(stat[6],82));
            stat[7]=clamp_weight(std::min(stat[7],38));
            stat[8]=clamp_weight(std::max(stat[8],84));
            stat[9]=clamp_weight(std::min(stat[9],50));
        }
    }
    return {stat[0],stat[1],stat[2],stat[3],stat[4],
            stat[5],stat[6],stat[7],stat[8],stat[9]};
}
inline int quiet_move_order_bonus(const sb::Position& p,const sb::Move& m,const StyleVector& s) noexcept {
    if(m.from<0||m.to<0) return 0;
    const auto piece=p.board[m.from];
    if(!piece) return 0;
    const int type=sb::type_of(piece);
    const int center=7-(std::abs(3-sb::file_of(m.to))+std::abs(3-sb::rank_of(m.to)));
    const int enemy_king=p.king_square(~p.side);
    int bonus=(center*s.positional_pressure)/18;
    if(enemy_king>=0&&type!=sb::PAWN&&type!=sb::KING) {
        const int d=std::max(std::abs(sb::file_of(m.to)-sb::file_of(enemy_king)),
                             std::abs(sb::rank_of(m.to)-sb::rank_of(enemy_king)));
        if(d<=2) bonus+=(3-d)*s.aggression/5;
    }
    if(p.attacked(m.to,~p.side)&&!p.attacked(m.to,p.side)) {
        constexpr int piece_values[6]={100,320,335,500,950,20000};
        bonus-=(piece_values[type]*(100-s.risk_tolerance))/180;
    }
    if(p.in_check(p.side)) bonus+=(s.tactical_urgency+s.defensive_caution)/12;
    if(type==sb::KING && !p.attacked(m.to,~p.side)) bonus+=s.king_safety/3;
    if(type!=sb::PAWN && type!=sb::KING) bonus+=center*s.piece_activity/24;
    if(type==sb::PAWN) {
        const int from_rank=sb::rank_of(m.from), to_rank=sb::rank_of(m.to);
        const int step=p.side==sb::WHITE?1:-1;
        bool passed=true;
        for(int sq=0;sq<64;++sq) {
            const auto enemy=p.board[sq];
            if(!enemy||sb::color_of(enemy)==p.side||sb::type_of(enemy)!=sb::PAWN)continue;
            if(std::abs(sb::file_of(sq)-sb::file_of(m.from))<=1 &&
               (p.side==sb::WHITE?sb::rank_of(sq)>from_rank:sb::rank_of(sq)<from_rank))
                passed=false;
        }
        if(passed && to_rank!= (p.side==sb::WHITE?7:0))
            bonus+=std::max(0,(p.side==sb::WHITE?to_rank:7-to_rank))*s.piece_activity/18;
    }
    return std::clamp(bonus,-120,120);
}
} // namespace sb4::dpe
