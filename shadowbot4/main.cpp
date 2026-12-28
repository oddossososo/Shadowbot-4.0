#include "engine.hpp"
#include "attacks.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

sb::Position board;
sb4::Engine engine;
std::thread worker;
std::atomic<bool> searching{false};

std::vector<std::uint64_t> game_history;
std::array<sb::Move,2> last_game_move{sb::Move::NO_MOVE,sb::Move::NO_MOVE};
std::array<bool,2> has_last_game_move{};

int move_overhead_ms = 50;
bool uci_limit_strength = false;
bool uci_out_of_book = false;
int uci_elo = 3000;
bool hybrid_eval_enabled = false;
int hybrid_hce_weight = 25;
int rfp_margin = 105, probcut_margin = 120, singular_margin = 2, lmr_base = 1, lmr_divisor = 2;

void apply_strength(sb4::Limits& l) {
    if (!uci_limit_strength)
        return;

    const int elo = std::clamp(uci_elo, 100, 3000);

    l.elo = elo;
    l.strength_limit = true;

    const double exponent =
        double(std::min(elo, 2600) - 400) / 2200.0;

    l.node_limit = static_cast<std::uint64_t>(
        elo <= 400
            ? (2.0 + 18.0 * double(elo - 100) / 300.0)
            : std::max(20.0, 20.0 * std::pow(25000.0, exponent))
    );

    if (elo > 2600) {
        l.node_limit = static_cast<std::uint64_t>(
            std::min(
                2500000.0,
                500000.0 * std::pow(5.0, double(elo - 2600) / 400.0)
            )
        );
    }

    const double remaining =
        std::max(0.0, double(2600 - elo) / 2200.0);

    l.strength_tolerance_cp =
        elo <= 400
            ? 550
            : static_cast<int>(
                std::round(300.0 * std::pow(remaining, 1.25))
            );
}

std::filesystem::path executable_directory() {
#ifdef _WIN32
    char buffer[MAX_PATH]{};

    const DWORD n =
        GetModuleFileNameA(nullptr, buffer, MAX_PATH);

    if (n > 0 && n < MAX_PATH)
        return std::filesystem::path(
            std::string(buffer, n)
        ).parent_path();

#else
    std::error_code ec;

    auto p = std::filesystem::read_symlink(
        "/proc/self/exe", ec
    );

    if (!ec && !p.empty())
        return p.parent_path();
#endif

    return std::filesystem::current_path();
}

std::string resolve_eval_path(const std::string& raw) {
    if (raw.empty() || raw == "<embedded>")
        return raw;

    std::filesystem::path p(raw);

    if (p.is_absolute())
        return p.lexically_normal().string();

    std::error_code ec;

    auto beside = executable_directory() / p;

    if (std::filesystem::exists(beside, ec) && !ec)
        return beside.lexically_normal().string();

    return (
        std::filesystem::current_path() / p
    ).lexically_normal().string();
}

void join_worker() {
    if (worker.joinable())
        worker.join();

    searching.store(false);
}

std::vector<std::string> split(const std::string& line) {
    std::istringstream in(line);

    std::vector<std::string> v;
    std::string s;

    while (in >> s)
        v.push_back(s);

    return v;
}

void start_position(const std::vector<std::string>& t) {
    std::size_t i = 1;
    bool ok = false;

    if (i < t.size() && t[i] == "startpos") {
        ok = board.set_fen(
            "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
        );
        ++i;
    }
    else if (i < t.size() && t[i] == "fen") {
        ++i;

        std::string fen;

        while (i < t.size() && t[i] != "moves") {
            if (!fen.empty())
                fen += ' ';

            fen += t[i++];
        }

        ok = board.set_fen(fen);
    }

    if (!ok) {
        std::cout
            << "info string invalid position command"
            << std::endl;
        return;
    }

    game_history.clear();
    game_history.push_back(board.key);
    last_game_move={sb::Move::NO_MOVE,sb::Move::NO_MOVE};
    has_last_game_move={false,false};
    std::vector<std::pair<sb::Position,sb::Move>> move_observations;

    if (i < t.size() && t[i] == "moves") {
        ++i;

        for (; i < t.size(); ++i) {
            sb::Move m;

            if (!sb::parse_uci_move(board, t[i], m)) {
                std::cout
                    << "info string illegal move " << t[i]
                    << std::endl;
                break;
            }

            const sb::Position before=board;
            const auto mover_index=static_cast<std::size_t>(board.side);
            sb::StateInfo st;

            if (board.make_move(
                    m.from,
                    m.to,
                    m.promotion,
                    st,
                    m.ep,
                    m.castle
                )) {
                move_observations.push_back({before,m});
                last_game_move[mover_index]=m;
                has_last_game_move[mover_index]=true;
                game_history.push_back(board.key);
            }
        }
    }

    // The side to move is Shadowbot's side. Rebuild the opponent model from
    // the supplied game history so repeated UCI position commands don't
    // double-count observations.
    engine.reset_opponent_model();
    for (const auto& observation : move_observations) {
        if (observation.first.side != board.side)
            engine.observe_opponent_move(observation.first,observation.second);
    }
}

void go(const std::vector<std::string>& t) {
    sb4::Limits l;

    l.move_overhead_ms = move_overhead_ms;
    l.out_of_book = uci_out_of_book;

    apply_strength(l);

    for (std::size_t i = 1; i < t.size(); ++i) {
        auto number = [&](int& out) {
            if (i + 1 < t.size()) {
                try {
                    out = std::stoi(t[++i]);
                }
                catch (...) {
                    out = 0;
                }
            }
        };

        if (t[i] == "depth")
            number(l.depth);
        else if (t[i] == "movetime")
            number(l.movetime_ms);
        else if (t[i] == "wtime")
            number(l.wtime_ms);
        else if (t[i] == "btime")
            number(l.btime_ms);
        else if (t[i] == "winc")
            number(l.winc_ms);
        else if (t[i] == "binc")
            number(l.binc_ms);
        else if (t[i] == "infinite")
            l.depth = 120;
    }

    l.repetition_keys = game_history;
    const auto own_index=static_cast<std::size_t>(board.side);
    if(has_last_game_move[own_index]){
        l.last_own_move=last_game_move[own_index];
        l.has_last_own_move=true;
    }

    const sb::Position root = board;

    searching.store(true);

    worker = std::thread([root, l]() {
        auto r = engine.search(root, l);

        // Independent root legality verification.
        sb::Position verify = root;
        sb::MoveList legal;

        sb::generate_legal(verify, legal);

        const bool valid =
            std::find(legal.begin(), legal.end(), r.best)
            != legal.end();

        const sb::Move best =
            valid
                ? r.best
                : (legal.empty()
                    ? sb::Move::NO_MOVE
                    : legal[0]);

        if (!valid) {
            std::cout
                << "info string WARNING engine returned invalid root move; legal fallback used"
                << std::endl;
        }

        std::cout
            << "info string moves_without_proven_forced_mate " << r.survival_moves
            << " forced_mate_moves " << r.forced_loss_moves
            << " unverified_moves " << r.survival_unknown
            << " proof_horizon_plies 5"
            << " winning_guard_active " << (r.winning_guard ? 1 : 0)
            << (r.only_survival_move_verified
                ? " only_survival_move " + sb::move_to_uci(r.only_survival_move)
                : "")
            << std::endl;

        std::cout
            << "info depth " << r.depth
            << " seldepth " << r.seldepth
            << " score cp " << r.score
            << " nodes " << r.nodes
            << "\n";

        std::cout
            << "bestmove "
            << (best.from < 0
                ? std::string("0000")
                : sb::move_to_uci(best))
            << std::endl;

        searching.store(false);
    });
}

void bench(int depth) {
    sb4::Limits limits;

    limits.depth = std::clamp(depth, 1, 20);

    const auto start = std::chrono::steady_clock::now();

    const auto result = engine.search(board, limits);

    const auto ms = std::max<std::int64_t>(
        1,
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start
        ).count()
    );

    const auto nps =
        result.nodes * 1000u /
        static_cast<std::uint64_t>(ms);

    std::cout
        << "info string bench depth " << result.depth
        << " seldepth " << result.seldepth
        << " nodes " << result.nodes
        << " time " << ms
        << " nps " << nps
        << "\n";

    std::cout
        << "bestmove "
        << (result.best.from < 0
            ? std::string("0000")
            : sb::move_to_uci(result.best))
        << std::endl;
}

} // namespace

int main() {
    sb::init_attacks();
    sb::init_zobrist();

    board.set_fen(
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
    );

#ifdef SHADOWBOT_HAS_EMBEDDED_NNUE3
    engine.set_eval_file("<embedded>");
#endif

    std::string line;

    while (std::getline(std::cin, line)) {
        const auto t = split(line);

        if (t.empty())
            continue;

        if (t[0] == "uci") {
            std::cout
                << "id name Shadowbot 4.0\n"
                << "id author oddossososo\n"
                << "option name HybridEval type check default false\n"
                << "option name HybridHCEWeight type spin default 25 min 0 max 50\n"
                << "option name Hash type spin default 64 min 1 max 2048\n"
                << "option name Threads type spin default 1 min 1 max 1\n"
                << "option name RFPMargin type spin default 105 min 25 max 300\n"
                << "option name ProbCutMargin type spin default 120 min 50 max 400\n"
                << "option name SingularMargin type spin default 2 min 0 max 10\n"
                << "option name LMRBase type spin default 1 min 0 max 4\n"
                << "option name LMRDivisor type spin default 2 min 1 max 8\n"
                << "option name Move Overhead type spin default 50 min 0 max 5000\n"
                << "option name OutOfBook type check default false\n"
                << "option name Playstyle type combo default Balanced+ var Balanced+ var Reckless\n";

#ifdef SHADOWBOT_HAS_EMBEDDED_NNUE3
            std::cout
                << "option name EvalFile type string default <embedded>\n";
#else
            std::cout
                << "option name EvalFile type string default\n";
#endif

            std::cout
                << "option name UCI_LimitStrength type check default false\n"
                << "option name UCI_Elo type spin default 3000 min 100 max 3000\n"
                << "uciok"
                << std::endl;
        }

        else if (t[0] == "setoption") {
            const auto name_pos = line.find("name ");

            const auto value_pos = line.find(
                " value ",
                name_pos == std::string::npos ? 0 : name_pos
            );

            if (name_pos != std::string::npos) {
                const std::string name = line.substr(
                    name_pos + 5,
                    (value_pos == std::string::npos
                        ? line.size()
                        : value_pos) - (name_pos + 5)
                );

                const std::string value =
                    value_pos == std::string::npos
                        ? std::string{}
                        : line.substr(value_pos + 7);

                try {
                    if (name == "Hash") {
                        const int mb =
                            std::clamp(std::stoi(value), 1, 2048);

                        engine.stop();
                        join_worker();

                        std::cout
                            << "info string Hash "
                            << (
                                engine.resize_hash(mb)
                                    ? "set to " +
                                        std::to_string(engine.hash_megabytes()) +
                                        " MB"
                                    : "resize failed; previous Hash retained"
                            )
                            << std::endl;
                    }

                    else if (name == "Threads") {
                        std::cout
                            << "info string Threads fixed at 1 (single-thread build)"
                            << std::endl;
                    }

                    else if (name == "RFPMargin" || name == "ProbCutMargin" ||
                             name == "SingularMargin" || name == "LMRBase" ||
                             name == "LMRDivisor") {
                        engine.stop();
                        join_worker();
                        const int parsed = std::stoi(value);
                        if (name == "RFPMargin") rfp_margin = std::clamp(parsed,25,300);
                        else if (name == "ProbCutMargin") probcut_margin = std::clamp(parsed,50,400);
                        else if (name == "SingularMargin") singular_margin = std::clamp(parsed,0,10);
                        else if (name == "LMRBase") lmr_base = std::clamp(parsed,0,4);
                        else lmr_divisor = std::clamp(parsed,1,8);
                        engine.set_search_tuning(rfp_margin,probcut_margin,singular_margin,lmr_base,lmr_divisor);
                        std::cout << "info string " << name << " updated" << std::endl;
                    }

                    else if (name == "Move Overhead") {
                        move_overhead_ms =
                            std::clamp(std::stoi(value), 0, 5000);

                        std::cout
                            << "info string Move Overhead set to "
                            << move_overhead_ms << " ms"
                            << std::endl;
                    }

                    else if (name == "Playstyle") {
                        engine.stop();
                        join_worker();
                        if (value == "Balanced+" || value == "Balanced") {
                            engine.set_playstyle(0);
                            std::cout << "info string Playstyle Balanced+ (slightly proactive default)" << std::endl;
                        } else if (value == "Reckless") {
                            engine.set_playstyle(1);
                            std::cout << "info string Playstyle Reckless (Holy Chess wink; tactical safeguards retained)" << std::endl;
                        } else {
                            std::cout << "info string unknown Playstyle; keeping current setting" << std::endl;
                        }
                    }

                    else if (name == "OutOfBook") {
                        uci_out_of_book =
                            (value == "true" || value == "1");

                        std::cout
                            << "info string OutOfBook "
                            << (uci_out_of_book ? "true" : "false")
                            << std::endl;
                    }

                    else if (name == "UCI_LimitStrength") {
                        uci_limit_strength =
                            (value == "true" || value == "1");

                        std::cout
                            << "info string UCI_LimitStrength "
                            << (uci_limit_strength ? "true" : "false")
                            << std::endl;
                    }

                    else if (name == "UCI_Elo") {
                        uci_elo =
                            std::clamp(std::stoi(value), 100, 3000);

                        std::cout
                            << "info string UCI_Elo set to "
                            << uci_elo
                            << std::endl;
                    }

                    else if (name == "HybridEval") {
                        engine.stop();
                        join_worker();
                        hybrid_eval_enabled = (value == "true" || value == "1");
                        engine.set_hybrid_eval(hybrid_eval_enabled, hybrid_hce_weight);
                        std::cout << "info string HybridEval " << (hybrid_eval_enabled ? "true" : "false") << std::endl;
                    }

                    else if (name == "HybridHCEWeight") {
                        engine.stop();
                        join_worker();
                        hybrid_hce_weight = std::clamp(std::stoi(value), 0, 50);
                        engine.set_hybrid_eval(hybrid_eval_enabled, hybrid_hce_weight);
                        std::cout << "info string HybridHCEWeight set to " << hybrid_hce_weight << "%" << std::endl;
                    }

                    else if (name == "EvalFile") {
                        engine.stop();
                        join_worker();

                        const std::string resolved =
                            resolve_eval_path(value);

                        if (engine.set_eval_file(
                                value.empty()
                                    ? std::string{}
                                    : resolved
                            )) {
                            std::cout
                                << "info string "
                                << (
                                    value.empty()
                                        ? "NNUE disabled; handcrafted fallback active"
                                        : "loaded SBNNUE3 " + resolved
                                )
                                << std::endl;
                        }
                        else {
                            std::cout
                                << "info string failed to load SBNNUE3; previous evaluator retained"
                                << std::endl;
                        }
                    }
                }
                catch (const std::exception&) {
                    std::cout
                        << "info string invalid setoption value"
                        << std::endl;
                }
            }
        }

        else if (t[0] == "isready") {
            std::cout << "readyok" << std::endl;
        }

        else if (t[0] == "ucinewgame") {
            engine.stop();
            join_worker();

            engine.new_game();

            board.set_fen(
                "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
            );

            game_history.clear();
        }

        else if (t[0] == "position") {
            engine.stop();
            join_worker();

            start_position(t);
        }

        else if (t[0] == "go") {
            engine.stop();
            join_worker();

            if (t.size() >= 3 && t[1] == "perft") {
                const int d =
                    std::clamp(std::stoi(t[2]), 0, 8);

                auto copy = board;

                const auto n = sb::perft(copy, d);

                std::cout
                    << "info string perft " << d
                    << " nodes " << n
                    << "\nbestmove 0000"
                    << std::endl;
            }
            else {
                go(t);
            }
        }

        else if (t[0] == "bench") {
            engine.stop();
            join_worker();

            const int d =
                t.size() > 1 ? std::stoi(t[1]) : 10;

            bench(d);
        }

        else if (t[0] == "perft" && t.size() > 1) {
            engine.stop();
            join_worker();

            const int d =
                std::clamp(std::stoi(t[1]), 0, 8);

            auto copy = board;

            std::cout
                << "perft " << d << " "
                << sb::perft(copy, d)
                << std::endl;
        }

        else if (t[0] == "stop") {
            engine.stop();
            join_worker();
        }

        else if (t[0] == "quit") {
            engine.stop();
            join_worker();
            break;
        }

        else if (t[0] == "d") {
            std::cout << board.fen() << std::endl;
        }
    }

    engine.stop();
    join_worker();

    return 0;
}