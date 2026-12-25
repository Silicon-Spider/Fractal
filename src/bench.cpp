// Fractal - src/bench.cpp
//
// The positions of `bench` (include/fractal/bench.hpp, whose header comment says what they are
// and where each comes from). New code written for Fractal. Data only.

#include "fractal/bench.hpp"

#include <iterator>

namespace fractal {

namespace {

// Each entry: its name, its source, and the arguments of `position`, split over string literals
// only to keep the lines short.
constexpr BenchPosition kPositions[] = {
    {"Standard",
     "the set-up's start (t5d/variants.hpp)",
     "odd fen [r*nbqk*bnr*/p*p*p*p*p*p*p*p*/8/8/8/8/P*P*P*P*P*P*P*P*/R*NBQK*BNR*:0:1:w]"},
    {"Standard - Turn Zero",
     "the set-up's start (t5d/variants.hpp)",
     "startpos"},
    {"Standard - Two Timelines",
     "the set-up's start (t5d/variants.hpp)",
     "even fen [r*nbqk*bnr*/p*p*p*p*p*p*p*p*/8/8/8/8/P*P*P*P*P*P*P*P*/R*NBQK*BNR*:-1:1:w]"
     "[r*nbqk*bnr*/p*p*p*p*p*p*p*p*/8/8/8/8/P*P*P*P*P*P*P*P*/R*NBQK*BNR*:0:1:w]"},
    {"Standard - Half Reflected",
     "the set-up's start (t5d/variants.hpp)",
     "odd fen [r*nbk*qbnr*/p*p*p*p*p*p*p*p*/8/8/8/8/P*P*P*P*P*P*P*P*/R*NBQK*BNR*:0:1:w]"},
    {"Standard - Defended Pawn",
     "the set-up's start (t5d/variants.hpp)",
     "odd fen [r*qbnk*bnr*/p*p*p*p*p*p*p*p*/8/8/8/8/P*P*P*P*P*P*P*P*/R*QBNK*BNR*:0:1:w]"},
    {"Standard - Reversed Royalty",
     "the set-up's start (t5d/variants.hpp)",
     "odd fen [r*nbycbnr*/p*p*p*p*p*p*p*p*/8/8/8/8/P*P*P*P*P*P*P*P*/R*NBYCBNR*:0:1:w]"},
    {"Very Small - Open",
     "the set-up's start (t5d/variants.hpp)",
     "size 4x4 odd fen [nbr*k*/3p*/P*3/K*R*BN:0:1:w]"},
    {"Very Small",
     "the set-up's start (t5d/variants.hpp)",
     "size 4x4 odd fen [nbr*k*/p*p*p*p*/P*P*P*P*/K*R*BN:0:1:w]"},
    {"Small",
     "the set-up's start (t5d/variants.hpp)",
     "size 5x5 odd fen [k*qbnr*/p*p*p*p*p*/5/P*P*P*P*P*/K*QBNR*:0:1:w]"},
    {"Focused - Just Kings",
     "the set-up's start (t5d/variants.hpp)",
     "size 3x3 odd fen [2k*/3/K*2:0:1:w]"},
    {"Focused - Just Pawns",
     "the set-up's start (t5d/variants.hpp)",
     "size 5x5 odd fen [p*p*p*p*k*/5/5/5/K*P*P*P*P*:0:1:w]"},
    {"Focused - Just Brawns",
     "the set-up's start (t5d/variants.hpp)",
     "size 5x5 odd fen [w*w*w*w*k*/5/5/5/K*W*W*W*W*:0:1:w]"},
    {"Misc - Timeline Battleground",
     "the set-up's start (t5d/variants.hpp)",
     "size 5x5 odd fen [r*r*k*r*r*/bbqbb/p*p*p*p*p*/5/P*P*P*P*P*:-1:1:w]"
     "[nnnnn/p*p*p*p*p*/5/P*P*P*P*P*/NNNNN:0:1:w][p*p*p*p*p*/5/P*P*P*P*P*/BBQBB/R*R*K*R*R*:1:1:w]"},
    {"Misc - Timeline Tactician",
     "the set-up's start (t5d/variants.hpp)",
     "size 4x4 even fen [k*bnr*/p*p*p*p*/4/4:-1:1:w][4/4/P*P*P*P*/K*BNR*:0:1:w]"},
    {"Misc - Timeline Strategos",
     "the set-up's start (t5d/variants.hpp)",
     "size 5x5 even fen [nbk*ur*/p*p*p*p*p*/5/5/5:-1:1:w][5/5/5/P*P*P*P*P*/R*UK*BN:0:1:w]"},
    {"Misc - Timeline Formations",
     "the set-up's start (t5d/variants.hpp)",
     "size 5x5 even fen [p*p*p*p*p*/5/5/5/2K*2:-1:1:w][2k*2/5/5/5/P*P*P*P*P*:0:1:w]"},
    {"Standard - Turn Zero, t0db-0191",
     "t0database record t0db-0191.5dpgn (GameNum 191), after 25 turns",
     "startpos moves (0T1)g1f3 submit (0T1)g8f6 submit (0T2)d2d4 submit (0T2)d7d5 submit (0T3)c2c3 "
     "submit (0T3)c7c6 submit (0T4)c1f4 submit (0T4)c8g4 submit (0T5)e2e3 submit (0T5)b8d7 submit "
     "(0T6)h2h3 submit (0T6)g4h5 submit (0T7)b1d2 submit (0T7)h7h6 submit (0T8)f1d3 submit (0T8)g7g5 "
     "submit (0T9)f4h2 submit (0T9)h8g8 submit (0T10)d1c2 submit (0T10)h5f3 submit (0T11)d2f3 submit "
     "(0T11)f6e4 submit (0T12)d3e4 submit (0T12)d5e4 submit (0T13)c2e4 submit"},
    {"Standard - Turn Zero, t0db-0381",
     "t0database record t0db-0381.5dpgn (GameNum 381), after 40 turns",
     "startpos moves (0T1)e2e3 submit (0T1)g8f6 submit (0T2)g1f3 submit (0T2)e7e6 submit (0T3)b2b3 "
     "submit (0T3)b7b6 submit (0T4)c1b2 submit (0T4)c8b7 submit (0T5)b1c3 submit (0T5)b8c6 submit "
     "(0T6)f1d3 submit (0T6)f8d6 submit (0T7)c3e4 submit (0T7)d8e7 submit (0T8)e4f6 submit (0T8)g7f6 "
     "submit (0T9)h1g1 submit (0T9)e8c8 submit (0T10)d3e4 submit (0T10)f6f5 submit (0T11)e4c6 submit "
     "(0T11)d7c6 submit (0T12)d1e2 submit (0T12)c6c5 submit (0T13)f3d4 submit (0T13)c5d4 submit "
     "(0T14)b2d4 submit (0T14)d6h2 submit (0T15)g1h1 submit (0T15)d8d4 submit (0T16)e3d4 submit "
     "(0T16)e7d6 submit (0T17)a2a4 submit (0T17)d6d4 submit (0T18)a1d1 submit (0T18)h2e5 submit "
     "(0T19)c2c3 submit (0T19)d4(0T16)a1 submit (-1T17)e2d1 submit (-1T17)a1d1 submit"},
    {"Standard - Turn Zero, t0db-0286",
     "t0database record t0db-0286.5dpgn (GameNum 286), after 24 turns",
     "startpos moves (0T1)e2e4 submit (0T1)e7e6 submit (0T2)d2d4 submit (0T2)d8h4 submit (0T3)d1f3 "
     "submit (0T3)h4f6 submit (0T4)c1e3 submit (0T4)f6f3 submit (0T5)g1f3 submit (0T5)g7g6 submit "
     "(0T6)f3e5 submit (0T6)f7f5 submit (0T7)e4f5 submit (0T7)b8c6 submit (0T8)b1a3 submit "
     "(0T8)f8(0T3)f3 submit (-1T4)g1f3 submit (-1T4)f8b4 submit (-1T5)e1(0T6)d1 submit (-1T5)b4e1 "
     "submit (-1T6)f3e1 submit (-1T6)h4e4 (1T6)g8f6 submit (0T9)e3(0T5)a3 submit (2T5)f8b4 submit"},
    {"Standard - Turn Zero, t0db-0666",
     "t0database record t0db-0666.5dpgn (GameNum 666), after 24 turns",
     "startpos moves (0T1)b1c3 submit (0T1)g8f6 submit (0T2)c3e4 submit (0T2)c7c6 submit (0T3)e4g5 "
     "submit (0T3)d8b6 submit (0T4)e2e3 submit (0T4)b6(0T0)f2 submit (-1T1)e1f2 submit (-1T1)g8h6 "
     "submit (-1T2)e2e3 submit (-1T2)e7e6 submit (-1T3)d1h5 submit (-1T3)d8f6 submit (-1T4)f2e1 "
     "submit (-1T4)h6g4 submit (0T5)g5(0T3)f5 submit (1T3)d8b6 submit (1T4)e4f6 submit (1T4)g7f6 "
     "submit (1T5)f5(-1T5)f6 submit (-1T5)g4f6 (0T5)d7d5 (1T5)d7d5 submit (1T6)e2e3 (-1T6)h5f7 "
     "(0T6)d1f3 submit (0T6)f8(-1T6)f7 (1T6)h7h5 submit"},
    {"Standard - Turn Zero, t0db-0476",
     "t0database record t0db-0476.5dpgn (GameNum 476), after 40 turns",
     "startpos moves (0T1)g1f3 submit (0T1)g8f6 submit (0T2)d2d4 submit (0T2)d7d5 submit (0T3)c2c3 "
     "submit (0T3)c7c6 submit (0T4)c1g5 submit (0T4)c8f5 submit (0T5)e2e3 submit (0T5)e7e6 submit "
     "(0T6)b1d2 submit (0T6)h7h6 submit (0T7)g5h4 submit (0T7)b8d7 submit (0T8)f3e5 submit (0T8)g7g5 "
     "submit (0T9)h4g3 submit (0T9)d7e5 submit (0T10)g3e5 submit (0T10)h8g8 submit (0T11)d1f3 submit "
     "(0T11)g5g4 submit (0T12)f3f5 submit (0T12)g8g5 submit (0T13)f5f6 submit (0T13)d8f6 submit "
     "(0T14)e5f6 submit (0T14)g5f5 submit (0T15)f6h4 submit (0T15)f5(0T12)f5 submit (-1T13)e5g3 "
     "submit (-1T13)f6e4 submit (-1T14)d2e4 submit (-1T14)d5e4 submit (-1T15)f1c4 submit (-1T15)f8d6 "
     "submit (0T16)h4f6 (-1T16)h1f1 submit (-1T16)d8e7 (0T16)a8d8 submit (0T17)f1d3 (-1T17)e1c1 "
     "submit (-1T17)e8c8 (0T17)a7a6 submit"},
    {"Standard - Defended Pawn, t0db-0124",
     "t0database record t0db-0124.5dpgn (GameNum 124), after 16 turns",
     "odd fen [r*qbnk*bnr*/p*p*p*p*p*p*p*p*/8/8/8/8/P*P*P*P*P*P*P*P*/R*QBNK*BNR*:0:1:w] moves "
     "(0T1)g1f3 submit (0T1)g8f6 submit (0T2)g2g3 submit (0T2)b7b6 submit (0T3)f1g2 submit (0T3)d8e6 "
     "submit (0T4)d1e3 submit (0T4)b6b5 submit (0T5)e1g1 submit (0T5)b8b6 submit (0T6)d2d4 submit "
     "(0T6)c8b7 submit (0T7)d4d5 submit (0T7)f6d5 submit (0T8)c2c3 submit (0T8)d5f6 submit"},
    {"Standard, t0db-0115",
     "t0database record t0db-0115.5dpgn (GameNum 115), after 16 turns",
     "odd fen [r*nbqk*bnr*/p*p*p*p*p*p*p*p*/8/8/8/8/P*P*P*P*P*P*P*P*/R*NBQK*BNR*:0:1:w] moves "
     "(0T1)e2e4 submit (0T1)g8f6 submit (0T2)d1f3 submit (0T2)d7d5 submit (0T3)e4d5 submit (0T3)d8d5 "
     "submit (0T4)f3d5 submit (0T4)c8e6 submit (0T5)d5(0T4)d5 submit (1T4)f6d5 submit (1T5)f3d5 "
     "submit (1T5)c8e6 (0T5)b8d7 submit (1T6)d5(0T6)e6 submit (0T6)f7e6 (1T6)e8d7 submit (0T7)d2d4 "
     "(1T7)f1b5 submit (1T7)d7d6 (0T7)e8f7 submit"},
    {"Standard - Two Timelines, t0db-0344",
     "t0database record t0db-0344.5dpgn (GameNum 344), after 24 turns",
     "even fen [r*nbqk*bnr*/p*p*p*p*p*p*p*p*/8/8/8/8/P*P*P*P*P*P*P*P*/R*NBQK*BNR*:-1:1:w]"
     "[r*nbqk*bnr*/p*p*p*p*p*p*p*p*/8/8/8/8/P*P*P*P*P*P*P*P*/R*NBQK*BNR*:0:1:w] moves (-1T1)e2e3 "
     "(0T1)e2e3 submit (-1T1)g8f6 (0T1)g8f6 submit (-1T2)d1h5 (0T2)g1h3 submit (-1T2)f6h5 (0T2)e7e6 "
     "submit (0T3)h3(-1T3)h5 submit (-1T3)e7e6 (0T3)b7b6 submit (0T4)d1f3 (-1T4)g1h3 submit "
     "(-1T4)g7g6 (0T4)b8c6 submit (0T5)f3(-1T5)f3 submit (0T5)f6(-1T5)h6 submit (-1T6)h5f6 (0T6)f1c4 "
     "submit (0T6)d8e7 (-1T6)d8f6 submit (-1T7)f3f6 (0T7)c4e6 submit (0T7)d7e6 (-1T7)b8c6 submit "
     "(0T8)b1c3 (-1T8)f6f4 submit (0T8)c8a6 (-1T8)h6f5 submit (-1T9)f4(-1T7)f6 submit (1T7)h8g8 "
     "submit (1T8)h3g5 submit (1T8)b8c6 submit (1T9)f6(0T9)e7 submit (0T9)f8e7 (1T9)c6e5 (-1T9)f8g7 "
     "submit (1T10)f3g3 (-1T10)b1c3 (0T10)b2b3 submit (1T10)h6f5 (0T10)e7f6 (-1T10)c6b4 submit"},
};

}  // namespace

std::span<const BenchPosition> bench_positions() noexcept { return {std::begin(kPositions), std::end(kPositions)}; }

}  // namespace fractal
