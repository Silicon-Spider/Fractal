// The squares where a royal can be captured (Multiverse::royal_squares), and the set scan that
// passes over every piece none of them is near to (engine/src/check.cpp). Held here to two
// references: the squares to a count from scratch after every kind of edit, and the scan to the
// copied line scan (find_royal_capture, check_witness), which reads no such thing. Few pieces and
// fewer royals stand on these boards, so that one piece alone decides the answer; each way a
// piece captures between boards is met alone and counted.

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "t5d/board.hpp"
#include "t5d/check.hpp"
#include "t5d/fen.hpp"
#include "t5d/movegen.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/reuse.hpp"
#include "t5d/state.hpp"
#include "test_framework.hpp"
#include "test_support.hpp"

using namespace t5d;
using t5d_test::Rng;

namespace {

std::array<std::uint64_t, 2> counted(const Multiverse& mv) {
  std::array<std::uint64_t, 2> out{};
  mv.for_each_board([&](int, int h, const Board& b) {
    const Colour attacker = to_move_at(h);
    out[static_cast<std::size_t>(index_of(attacker))] |= b.royals(opposite(attacker));
  });
  return out;
}

bool as_counted(const Multiverse& mv) {
  const auto want = counted(mv);
  return mv.royal_squares(Colour::White) == want[0] && mv.royal_squares(Colour::Black) == want[1];
}

// A board with a few pieces of any kind: royals on one in `royal_in` of them.
BoardRef few_pieces(Rng& rng, BoardSize size, int pieces, int royal_in) {
  BoardBuilder b(size);
  for (int i = 0; i < pieces; ++i) {
    Piece piece = t5d_test::random_piece(rng);
    if (piece.royal()) piece = Piece(PieceKind::Queen, piece.colour());
    b.put(rng.below(size.width), rng.below(size.height), piece);
  }
  if (rng.below(royal_in) == 0) {
    const PieceKind kind = rng.chance(70) ? PieceKind::King : PieceKind::RoyalQueen;
    b.put(rng.below(size.width), rng.below(size.height), Piece(kind, rng.chance(50) ? Colour::White : Colour::Black));
  }
  return b.publish();
}

Multiverse few_royals(Rng& rng, int royal_in) {
  const BoardSize size{rng.between(3, 8), rng.between(3, 8)};
  Multiverse mv(size, false);
  const int timelines = rng.between(1, 5);
  for (int l = 0; l < timelines; ++l) {
    NewTimeline t;
    t.position = l - timelines / 2;
    t.first_half_turn = rng.below(6);
    for (int n = rng.between(1, 9); n > 0; --n) t.boards.push_back(few_pieces(rng, size, rng.between(0, 3), royal_in));
    mv.add_timeline(std::move(t));
  }
  return mv;
}

}  // namespace

TEST(royal_squares_equal_a_count_from_scratch_after_every_edit) {
  Rng rng(20270101);
  int front = 0, back = 0, appended = 0, replaced = 0, lost = 0;
  for (int game = 0; game < 300; ++game) {
    Multiverse mv = few_royals(rng, 3);
    CHECK(as_counted(mv));
    for (int edit = 0; edit < 20; ++edit) {
      const BoardRef board = few_pieces(rng, mv.board_size(), 2, 2);
      const int p = rng.between(mv.min_timeline(), mv.max_timeline());
      switch (rng.below(3)) {
        case 0: {
          const bool at_front = rng.chance(50);
          NewTimeline t;
          t.position = at_front ? mv.min_timeline() - 1 : mv.max_timeline() + 1;
          t.first_half_turn = rng.below(8);
          t.boards = {board, few_pieces(rng, mv.board_size(), 2, 2)};
          mv.add_timeline(std::move(t));
          ++(at_front ? front : back);
          break;
        }
        case 1:
          mv.append_board(p, board);
          ++appended;
          break;
        default: {
          const auto before = counted(mv);
          mv.replace_head(p, board);
          ++replaced;
          const auto after = counted(mv);
          if (((before[0] & ~after[0]) | (before[1] & ~after[1])) != 0) ++lost;  // a square with its last royal gone
          break;
        }
      }
      CHECK(as_counted(mv));
    }
    // A copy has them, and edits of one leave the other alone; what is moved from has none.
    Multiverse copy = mv;
    CHECK(as_counted(copy));
    copy.append_board(copy.min_timeline(), few_pieces(rng, copy.board_size(), 1, 1));
    CHECK(as_counted(copy));
    CHECK(as_counted(mv));
    Multiverse moved = std::move(copy);
    CHECK(as_counted(moved));
    CHECK_EQ(copy.royal_squares(Colour::White) | copy.royal_squares(Colour::Black), std::uint64_t{0});
    mv = std::move(moved);
    CHECK(as_counted(mv));
    copy = mv;
    CHECK(as_counted(copy));
  }
  CHECK(front > 500 && back > 500 && appended > 1000 && replaced > 1000);
  CHECK(lost > 200);
}

TEST(royal_squares_the_set_scan_finds_what_the_line_scan_finds_with_one_royal_near) {
  // [kind of the one capturer][board axes of its step][axes within the board]: positions where a
  // single capture exists, so the set scan's answer rests on that piece and that line.
  std::array<std::array<std::array<int, 3>, 3>, kPieceKindCount> alone{};
  Rng rng(7);
  const RuleOptions rules;
  int yes = 0, no = 0;
  for (int i = 0; i < 400000; ++i) {
    const Multiverse mv = few_royals(rng, rng.between(1, 12));
    for (const Colour attacker : {Colour::White, Colour::Black}) {
      std::vector<RoyalCapture> all;
      const std::optional<RoyalCapture> first = find_royal_capture(mv, rules, attacker);
      const bool found = royal_capture_exists(mv, rules, attacker);
      if (found != first.has_value()) {
        CHECK_EQ(found, first.has_value());
        continue;
      }
      ++(found ? yes : no);
      if (!found) continue;
      for_each_royal_capture(mv, rules, attacker, {}, [&](const RoyalCapture& c) {
        all.push_back(c);
        return all.size() > 1;
      });
      CHECK(!all.empty() && all.front() == *first);
      if (all.size() != 1) continue;
      const Vec4 v = all.front().step;
      const auto moves = [](int d) { return static_cast<std::size_t>(d != 0 ? 1 : 0); };
      ++alone[static_cast<std::size_t>(index_of(all.front().attacker.kind()))][moves(v.l) + moves(v.t)][moves(v.x) + moves(v.y)];
    }
  }
  CHECK(yes > 20000 && no > 20000);
  const auto met = [&](PieceKind k, std::size_t boards, std::size_t within) {
    const int n = alone[static_cast<std::size_t>(index_of(k))][boards][within];
    if (n < 5) CHECK_EQ(std::string(1, Piece(k, Colour::White).letter()) + std::to_string(boards) + std::to_string(within), std::string("met 5 times"));
  };
  for (const PieceKind k : {PieceKind::Rook, PieceKind::Princess, PieceKind::Queen}) met(k, 1, 0);
  for (const PieceKind k : {PieceKind::Bishop, PieceKind::Princess, PieceKind::Queen}) {
    met(k, 1, 1);
    met(k, 2, 0);
  }
  for (const PieceKind k : {PieceKind::Unicorn, PieceKind::Queen}) {
    met(k, 1, 2);
    met(k, 2, 1);
  }
  for (const PieceKind k : {PieceKind::Dragon, PieceKind::Queen, PieceKind::CommonKing}) met(k, 2, 2);
  for (const PieceKind k : {PieceKind::CommonKing}) {
    met(k, 1, 0);
    met(k, 1, 1);
    met(k, 1, 2);
    met(k, 2, 0);
    met(k, 2, 1);
  }
  for (const PieceKind k : {PieceKind::Pawn, PieceKind::Brawn}) met(k, 2, 0);
  met(PieceKind::Brawn, 1, 1);
  met(PieceKind::Knight, 1, 1);
  met(PieceKind::Knight, 2, 0);
}

TEST(royal_squares_every_slide_between_boards_is_found_from_every_square) {
  // The masks are read off the royals' files, ranks and diagonals, and the boards of the tests
  // above are too few for a long slide. So: each slide of one to seven steps, from every square
  // it fits on, alone on boards that hold the slider and the royal and nothing else.
  const BoardSize size{8, 8};
  const BoardRef empty = BoardBuilder(size).publish();
  const RuleOptions rules;
  const std::array<std::vector<PieceKind>, 5> movers = {{
      {},
      {PieceKind::Rook, PieceKind::Princess, PieceKind::Queen, PieceKind::RoyalQueen},
      {PieceKind::Bishop, PieceKind::Princess, PieceKind::Queen},
      {PieceKind::Unicorn, PieceKind::Queen},
      {PieceKind::Dragon, PieceKind::Queen},
  }};
  int slides = 0;
  for (const Colour attacker : {Colour::White, Colour::Black}) {
    const int h = 16 + index_of(attacker);  // the attacker's to move on
    for (int i = 0; i < 7 * 9 * 7; ++i) {
      // Along its own timeline a slider goes back only: it stands on the last board.
      const std::array<std::array<int, 2>, 7> ways = {{{0, -1}, {-1, -1}, {-1, 0}, {-1, 1}, {1, -1}, {1, 0}, {1, 1}}};
      const auto [dl, dt] = ways[static_cast<std::size_t>(i % 7)];
      const int dx = i / 7 % 3 - 1;
      const int dy = i / 21 % 3 - 1;
      const int n = i / 63 + 1;
      const auto axes = static_cast<std::size_t>((dl != 0) + (dt != 0) + (dx != 0) + (dy != 0));
      for (int square = 0; square < kSquareCount; ++square) {
        const int x = file_of(square) + n * dx;
        const int y = rank_of(square) + n * dy;
        if (x < 0 || x > 7 || y < 0 || y > 7) continue;
        BoardBuilder last(size);
        last.put(x, y, Piece(PieceKind::King, opposite(attacker)));
        const BoardRef target = last.publish();
        for (const PieceKind kind : movers[axes]) {
          BoardBuilder first(size);
          first.put(file_of(square), rank_of(square), Piece(kind, attacker));
          Multiverse mv(size, false);
          if (dl == 0) {
            NewTimeline t;
            t.first_half_turn = h - 2 * n;
            t.boards.assign(static_cast<std::size_t>(2 * n + 1), empty);
            t.boards.front() = target;
            t.boards.back() = first.publish();
            mv.add_timeline(std::move(t));
          } else {
            for (int k = 0; k <= n; ++k) {
              NewTimeline t;
              t.position = k * dl;
              t.first_half_turn = h + 2 * k * dt;
              t.boards = {k == 0 ? first.publish() : k == n ? target : empty};
              mv.add_timeline(std::move(t));
            }
          }
          if (!royal_capture_exists(mv, rules, attacker)) {
            CHECK_EQ(std::string(1, Piece(kind, Colour::White).letter()) + " " + std::to_string(dl) + " " + std::to_string(dt) + " " +
                         std::to_string(dx) + " " + std::to_string(dy) + ", " + std::to_string(n) + " steps from " + std::to_string(square),
                     std::string("found"));
          }
          ++slides;
        }
      }
    }
  }
  CHECK_EQ(slides, 67648);  // 2 colours, 3 ways of one board axis (5,600 each) and 4 of two (4,256)
}

TEST(royal_squares_the_captures_listed_by_their_sources_are_the_line_scans) {
  // Under the switch `royal` the list (for_each_royal_capture) is made from the pieces the set
  // scan names, every one of them, where the tests above ask only whether there is one.
  const t5d::reuse::Switches before = t5d::reuse::on;
  const RuleOptions rules;
  Rng rng(41);
  int lists = 0, several = 0;
  std::array<int, kPieceKindCount> sources{};
  for (int i = 0; i < 60000; ++i) {
    const Multiverse mv = few_royals(rng, rng.between(1, 3));
    for (const Colour attacker : {Colour::White, Colour::Black}) {
      std::array<std::vector<RoyalCapture>, 2> found;
      for (const bool sets : {false, true}) {
        t5d::reuse::on.royal = sets;
        for_each_royal_capture(mv, rules, attacker, {}, [&](const RoyalCapture& c) {
          found[sets ? 1 : 0].push_back(c);
          return false;
        });
      }
      CHECK(found[0] == found[1]);
      if (found[0].empty()) continue;
      ++lists;
      if (found[0].size() > 1) ++several;
      for (const RoyalCapture& c : found[0]) {
        if (!c.step.physical()) ++sources[static_cast<std::size_t>(index_of(c.attacker.kind()))];
      }
    }
  }
  t5d::reuse::on = before;
  CHECK(lists > 10000 && several > 3000);
  for (const PieceKind k : {PieceKind::Pawn, PieceKind::Brawn, PieceKind::Knight, PieceKind::Bishop, PieceKind::Rook, PieceKind::Princess,
                            PieceKind::Queen, PieceKind::Unicorn, PieceKind::Dragon, PieceKind::CommonKing}) {
    CHECK(sources[static_cast<std::size_t>(index_of(k))] > 50);
  }
}

TEST(royal_squares_check_through_a_passed_board_equals_the_passed_multiverse) {
  // The passed boards are read in place, and so are their royals: check_witness builds the
  // passed multiverse and asks the line scan.
  const std::vector<std::pair<std::vector<std::string>, BoardSize>> starts = {
      {{"[r*nbqk*bnr*/p*p*p*p*p*p*p*p*/8/8/8/8/P*P*P*P*P*P*P*P*/R*NBQK*BNR*:0:1:w]"}, {8, 8}},
      {{"[4k3/8/2q5/8/8/5N2/8/R3K2B:0:1:w]"}, {8, 8}},
      {{"[2k2/1q3/5/3R1/2K2:-1:1:w]", "[2k2/5/1n3/5/2K1B:0:1:w]", "[k4/2r2/5/1U3/4K:+1:1:w]"}, {5, 5}},
      {{"[2k/3/K2:0:1:w]"}, {3, 3}},
  };
  Rng rng(99);
  MoveList moves;
  int checks = 0, calm = 0;
  // A game's first boards: none of the opponent's stands yet, so the passed boards alone say where
  // a royal is, and a check between two of them rests on that.
  int first_checks = 0;
  for (int i = 0; i < 20000; ++i) {
    const BoardSize size{rng.between(3, 8), rng.between(3, 8)};
    Multiverse mv(size, false);
    for (int l = -1; l <= 1; ++l) {
      NewTimeline t;
      t.position = l;
      t.first_half_turn = 2;
      t.boards.push_back(few_pieces(rng, size, rng.between(0, 3), 2));
      mv.add_timeline(std::move(t));
    }
    const GameState s(std::move(mv), RuleOptions{});
    const std::optional<RoyalCapture> witness = check_witness(s);
    CHECK_EQ(in_check(s), witness.has_value());
    if (witness && !witness->step.physical()) ++first_checks;
  }
  CHECK(first_checks > 200);
  for (const auto& [boards, size] : starts) {
    for (int g = 0; g < 60; ++g) {
      GameState s = game_from_fen(boards, size, Parity::Infer);
      for (int turn = 0; turn < 20; ++turn) {
        const std::optional<RoyalCapture> witness = check_witness(s);
        CHECK_EQ(in_check(s), witness.has_value());
        ++(witness ? checks : calm);
        const GameState start = s;
        bool done = false;
        for (int attempt = 0; attempt < 6 && !done; ++attempt) {
          s = start;
          while (!s.obligations_met()) {
            generate_moves(s, moves);
            if (moves.empty()) break;
            s.apply(moves[static_cast<std::size_t>(rng.below(static_cast<int>(moves.size())))]);
          }
          done = s.obligations_met();
        }
        if (!done) break;
        CHECK_EQ(royals_safe(s), !submission_witness(s).has_value());
        s.submit(CheckRuling::none());
        CHECK(as_counted(s.multiverse()));
      }
    }
  }
  CHECK(checks > 200 && calm > 200);
}
