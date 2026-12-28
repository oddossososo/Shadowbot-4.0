#pragma once
#include "position.hpp"
#include "attacks.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace sb4::eval_terms {
inline int rr(sb::Color c, int sq) noexcept {
    return c == sb::WHITE ? sb::rank_of(sq) : 7 - sb::rank_of(sq);
}
inline int phase(const sb::Position& p) noexcept {
    return 4 * std::popcount(p.pieces(sb::QUEEN)) +
           2 * std::popcount(p.pieces(sb::ROOK)) +
               std::popcount(p.pieces(sb::KNIGHT)) +
               std::popcount(p.pieces(sb::BISHOP));
}
inline bool has_queen(const sb::Position& p, sb::Color c) noexcept {
    return p.pieces(sb::QUEEN, c) != 0;
}
inline bool castled_king(const sb::Position& p, sb::Color c) noexcept {
    const int k = p.king_square(c);
    return k >= 0 && rr(c, k) == 0 &&
           (sb::file_of(k) == 2 || sb::file_of(k) == 6);
}
inline bool passed(const sb::Position& p, sb::Color c, int sq) noexcept {
    const int f = sb::file_of(sq), r = sb::rank_of(sq);
    for (int q = 0; q < 64; ++q) {
        const auto pc = p.board[q];
        if (!pc || sb::color_of(pc) == c || sb::type_of(pc) != sb::PAWN) continue;
        if (std::abs(sb::file_of(q) - f) <= 1 &&
            (c == sb::WHITE ? sb::rank_of(q) > r : sb::rank_of(q) < r)) return false;
    }
    return true;
}
inline int chebyshev(int a, int b) noexcept {
    return std::max(std::abs(sb::file_of(a) - sb::file_of(b)),
                    std::abs(sb::rank_of(a) - sb::rank_of(b)));
}
inline bool clear_file_between(const sb::Position& p, int a, int b) noexcept {
    if (sb::file_of(a) != sb::file_of(b) && sb::rank_of(a) != sb::rank_of(b)) return false;
    const int df = (sb::file_of(b) > sb::file_of(a)) - (sb::file_of(b) < sb::file_of(a));
    const int dr = (sb::rank_of(b) > sb::rank_of(a)) - (sb::rank_of(b) < sb::rank_of(a));
    for (int f = sb::file_of(a) + df, r = sb::rank_of(a) + dr;
         f != sb::file_of(b) || r != sb::rank_of(b); f += df, r += dr)
        if (p.board[sb::make_square(f, r)] != sb::EMPTY) return false;
    return true;
}
inline int side_terms(const sb::Position& p, sb::Color c) noexcept {
    const sb::Color enemy = ~c;
    const int sign = c == sb::WHITE ? 1 : -1;
    const int ph = phase(p);
    const int home = c == sb::WHITE ? 0 : 7;
    const int pawn_home = c == sb::WHITE ? 1 : 6;
    const int king = p.king_square(c);
    int score = 0;

    // Opening development and king safety: board/phase-only gates keep TT scores stable.
    if (ph >= 18) {
        int undeveloped = 0;
        bool minor_home = false;
        for (int type : {int(sb::KNIGHT), int(sb::BISHOP)}) {
            auto bb = p.pieces(static_cast<sb::PieceType>(type), c);
            while (bb) {
                const int sq = std::countr_zero(bb); bb &= bb - 1;
                const bool on_home = sb::rank_of(sq) == home;
                minor_home |= on_home;
                if (!on_home) score += 20;
            }
        }
        const bool castled = castled_king(p, c);
        if (castled && has_queen(p, c) && has_queen(p, enemy)) score += 45;
        if (!castled && minor_home) {
            for (int f : {0, 1, 6, 7}) {
                const int home_sq = sb::make_square(f, pawn_home);
                const auto pc = p.board[home_sq];
                bool advanced = false;
                for (int r = 0; r < 8; ++r) {
                    const auto q = p.board[sb::make_square(f, r)];
                    if (q && sb::color_of(q) == c && sb::type_of(q) == sb::PAWN && r != pawn_home)
                        advanced = true;
                }
                if (advanced || (pc && sb::color_of(pc) == c && sb::type_of(pc) != sb::PAWN))
                    score -= 35;
            }
        }
        // Penalize losing both original rights while the king remains on e1/e8.
        if (!castled && king >= 0 && sb::file_of(king) == 4 && rr(c, king) == 0 &&
            has_queen(p, c) && has_queen(p, enemy)) {
            const unsigned mask = c == sb::WHITE ? 3u : 12u;
            if ((p.castling & mask) != mask) score -= 45;
        }
    }

    // Central occupation/control by pawns and minor pieces.
    constexpr int center[4] = {sb::make_square(3,3), sb::make_square(4,3),
                               sb::make_square(3,4), sb::make_square(4,4)};
    for (int sq : center) {
        const auto pc = p.board[sq];
        if (pc && sb::color_of(pc) == c) {
            const auto t = sb::type_of(pc);
            if (t == sb::PAWN) score += 18;
            else if (t == sb::KNIGHT || t == sb::BISHOP) score += 16;
        } else if (p.attacked(sq, c)) score += 8;
    }

    // Bishop pair scales with the number of pawns exchanged.
    if (std::popcount(p.pieces(sb::BISHOP, c)) >= 2) {
        const int pawns_gone = 16 - std::popcount(p.pieces(sb::PAWN));
        score += std::min(50, 35 + std::max(0, pawns_gone));
    }

    // Rooks: open/semi-open files, seventh rank, and connected coordination.
    int rooks[2] = {-1, -1}, rook_count = 0;
    auto rb = p.pieces(sb::ROOK, c);
    while (rb) {
        const int sq = std::countr_zero(rb); rb &= rb - 1;
        if (rook_count < 2) rooks[rook_count] = sq;
        ++rook_count;
        const int f = sb::file_of(sq);
        bool own_pawn = false, enemy_pawn = false;
        for (int r = 0; r < 8; ++r) {
            const auto q = p.board[sb::make_square(f, r)];
            if (q && sb::type_of(q) == sb::PAWN) {
                if (sb::color_of(q) == c) own_pawn = true; else enemy_pawn = true;
            }
        }
        if (!own_pawn) score += enemy_pawn ? 25 : 25;
        if (rr(c, sq) == 6) score += 35;
    }
    if (rook_count >= 2 && clear_file_between(p, rooks[0], rooks[1])) score += 15;

    // Protected, stable knight outposts.
    auto nb = p.pieces(sb::KNIGHT, c);
    const auto own_pawns = p.pieces(sb::PAWN, c);
    const auto enemy_pawns = p.pieces(sb::PAWN, enemy);
    while (nb) {
        const int sq = std::countr_zero(nb); nb &= nb - 1;
        const int rank = rr(c, sq);
        if (rank < 3 || rank > 5) continue;
        const bool supported = (sb::attacks::pawn(enemy, sb::Square(sq)) & own_pawns) != 0;
        const auto enemy_pawn_attacks =
            (enemy == sb::WHITE ? sb::attacks::pawn(sb::WHITE, sb::Square(sq))
                                : sb::attacks::pawn(sb::BLACK, sb::Square(sq)));
        (void)enemy_pawn_attacks;
        bool reachable = false;
        auto ep = enemy_pawns;
        while (ep) {
            const int psq = std::countr_zero(ep); ep &= ep - 1;
            if (std::abs(sb::file_of(psq) - sb::file_of(sq)) <= 1 &&
                rr(enemy, psq) < 5) reachable = true;
        }
        if (supported && !reachable) score += 20 + (rank == 4 ? 10 : 0);
    }

    // Castled king shield: count missing or over-advanced shield pawns.
    if (castled_king(p, c) && ph >= 8 && ph <= 18) {
        const bool king_side = sb::file_of(king) == 6;
        const int first = king_side ? 5 : 0;
        const int last = king_side ? 7 : 2;
        int damage = 0;
        for (int f = first; f <= last; ++f) {
            int pawn_sq = -1;
            for (int r = 0; r < 8; ++r) {
                const auto q = p.board[sb::make_square(f, r)];
                if (q && sb::color_of(q) == c && sb::type_of(q) == sb::PAWN) {
                    pawn_sq = sb::make_square(f, r); break;
                }
            }
            if (pawn_sq < 0) damage += 25;
            else if (rr(c, pawn_sq) > 2) damage += 20;
        }
        score -= std::min(75, damage);
    }

    // Middlegame piece restriction and undeveloped minors.
    if (ph <= 18) {
        for (int type : {int(sb::KNIGHT), int(sb::BISHOP)}) {
            auto bb = p.pieces(static_cast<sb::PieceType>(type), c);
            while (bb) {
                const int sq = std::countr_zero(bb); bb &= bb - 1;
                if (sb::rank_of(sq) == home) score -= 20;
                else {
                    sb::Bitboard moves = type == int(sb::KNIGHT)
                        ? sb::attacks::knight(sb::Square(sq))
                        : sb::attacks::bishop(sb::Square(sq), p.occupied());
                    moves &= ~p.occupied(c);
                    sb::Bitboard enemy_pawn_attacks = 0;
                    auto enemy_pawns_scan = enemy_pawns;
                    while (enemy_pawns_scan) {
                        const int psq = std::countr_zero(enemy_pawns_scan);
                        enemy_pawns_scan &= enemy_pawns_scan - 1;
                        enemy_pawn_attacks |= sb::attacks::pawn(enemy, sb::Square(psq));
                    }
                    moves &= ~enemy_pawn_attacks;
                    if (std::popcount(moves) <= 1) score -= 40;
                }
            }
        }
    }

    // Blocked original central pawns.
    for (int f : {3, 4}) {
        const int pawn_sq = sb::make_square(f, pawn_home);
        const auto pawn = p.board[pawn_sq];
        if (pawn && sb::color_of(pawn) == c && sb::type_of(pawn) == sb::PAWN) {
            const int forward = sb::make_square(f, pawn_home + (c == sb::WHITE ? 1 : -1));
            const auto blocker = p.board[forward];
            if (blocker && sb::color_of(blocker) == c && sb::type_of(blocker) != sb::PAWN)
                score -= 25;
        }
    }

    // Pawn structure: doubled, isolated, and backward on a semi-open file.
    int file_count[8]{};
    for (int f = 0; f < 8; ++f)
        for (int r = 0; r < 8; ++r) {
            const auto q = p.board[sb::make_square(f, r)];
            if (q && sb::color_of(q) == c && sb::type_of(q) == sb::PAWN) ++file_count[f];
        }
    for (int f = 0; f < 8; ++f) if (file_count[f] > 1) score -= 15 * (file_count[f] - 1);
    for (int sq = 0; sq < 64; ++sq) {
        const auto pc = p.board[sq];
        if (!pc || sb::color_of(pc) != c || sb::type_of(pc) != sb::PAWN) continue;
        const int f = sb::file_of(sq), r = sb::rank_of(sq);
        const bool adjacent = (f > 0 && file_count[f-1] > 0) || (f < 7 && file_count[f+1] > 0);
        if (!adjacent) score -= 18;
        bool enemy_file_pawn = false;
        for (int er = 0; er < 8; ++er) {
            const auto q = p.board[sb::make_square(f, er)];
            if (q && sb::color_of(q) == enemy && sb::type_of(q) == sb::PAWN) enemy_file_pawn = true;
        }
        bool friendly_support = false;
        for (int df : {-1, 1}) {
            const int nf = f + df;
            if (nf < 0 || nf > 7) continue;
            for (int pr = 0; pr < 8; ++pr) {
                const auto q = p.board[sb::make_square(nf, pr)];
                if (q && sb::color_of(q) == c && sb::type_of(q) == sb::PAWN &&
                    (c == sb::WHITE ? pr <= r : pr >= r)) friendly_support = true;
            }
        }
        const int forward_rank = r + (c == sb::WHITE ? 1 : -1);
        if (!enemy_file_pawn && !friendly_support && forward_rank >= 0 && forward_rank < 8) {
            const int forward = sb::make_square(f, forward_rank);
            if (p.attacked(forward, enemy)) score -= 20;
        }
    }

    // When ahead, penalize an enemy passer that has no friendly blockade on its file.
    const int material = 100 * (std::popcount(p.pieces(sb::PAWN, c)) -
                                std::popcount(p.pieces(sb::PAWN, enemy))) +
                         320 * (std::popcount(p.pieces(sb::KNIGHT, c)) -
                                std::popcount(p.pieces(sb::KNIGHT, enemy))) +
                         330 * (std::popcount(p.pieces(sb::BISHOP, c)) -
                                std::popcount(p.pieces(sb::BISHOP, enemy))) +
                         500 * (std::popcount(p.pieces(sb::ROOK, c)) -
                                std::popcount(p.pieces(sb::ROOK, enemy))) +
                         900 * (std::popcount(p.pieces(sb::QUEEN, c)) -
                                std::popcount(p.pieces(sb::QUEEN, enemy)));
    if (material > 150) {
        auto ep = p.pieces(sb::PAWN, enemy);
        while (ep) {
            const int sq = std::countr_zero(ep); ep &= ep - 1;
            if (!passed(p, enemy, sq)) continue;
            const int f = sb::file_of(sq), r = sb::rank_of(sq);
            bool blockaded = false;
            for (int q = 0; q < 64; ++q) {
                const auto pc = p.board[q];
                if (!pc || sb::color_of(pc) != c || sb::type_of(pc) == sb::PAWN) continue;
                if (sb::file_of(q) == f &&
                    (c == sb::WHITE ? sb::rank_of(q) > r : sb::rank_of(q) < r)) blockaded = true;
            }
            if (!blockaded) score -= std::min(60, 25 + std::max(0, rr(enemy, sq) - 2) * 7);
        }
    }

    // Connected/protected passed-pawn support in the endgame.
    if (ph <= 12) {
        auto pp = p.pieces(sb::PAWN, c);
        while (pp) {
            const int sq = std::countr_zero(pp); pp &= pp - 1;
            if (!passed(p, c, sq)) continue;
            const int f = sb::file_of(sq), r = sb::rank_of(sq);
            const int rank = rr(c, sq);
            bool protected_pawn = (sb::attacks::pawn(enemy, sb::Square(sq)) & own_pawns) != 0;
            bool connected = false;
            for (int df : {-1, 1}) {
                const int nf = f + df;
                if (nf < 0 || nf > 7) continue;
                for (int dr = -1; dr <= 1; ++dr) {
                    const int nr = r + dr;
                    if (nr < 0 || nr > 7) continue;
                    const int qsq = sb::make_square(nf, nr);
                    const auto q = p.board[qsq];
                    if (q && sb::color_of(q) == c && sb::type_of(q) == sb::PAWN &&
                        passed(p, c, qsq)) connected = true;
                }
            }
            if (protected_pawn || connected) {
                const int own_king = p.king_square(c);
                const int proximity = own_king >= 0 ? std::max(0, 7 - chebyshev(own_king, sq)) : 0;
                score += std::min(90, 25 + rank * 7 + (protected_pawn ? 12 : 0) +
                                       (connected ? 15 : 0) + proximity * 2);
            }
        }
    }
    return sign * score;
}
inline int white_score(const sb::Position& p) noexcept {
    return side_terms(p, sb::WHITE) + side_terms(p, sb::BLACK);
}
} // namespace sb4::eval_terms
