// tests/test_net_file.cpp - the tests of the net file (include/fractal/net_file.hpp; spec
// 7.2, 7.3, 8, 8.1, 10; NL5).
//
// New code, written for Fractal from the spec's text and the format in net_file.hpp's header
// comment. It reads the copied engine through its public headers (and t5d::Md5, RFC 1321,
// for a second computation of the checksum), the random games of tests/relation_games.hpp
// and the hand-built positions of tests/eval_positions.hpp; it takes no file format, test or
// test position from any other implementation.
//
//  1. Round trips: bytes -> a net equal field for field -> the same bytes, for the bootstrap
//     net and the test nets with each mask they can be written with.
//  2. Sizes: worked out here from the shapes, against spec 8's 3.4 MB and 10 MB.
//  3. The bytes are what the format says: the header field by field, written out here, and
//     every value of the payload by a SECOND DECODER written here from the format's text,
//     with its own section offsets and its own lists of the rows held.
//  4. Evaluation through a file: the evaluation tests' pinned scores from nets read back, and
//     a gen-1 file's net scoring as the twelve-kind net it was cut from on gen-1 positions.
//  5. Every refusal, each planted alone on a good file with its checksum made right again
//     (but for the checksum's own cases), each naming its reason; truncation at every
//     section boundary; bit flips across the file; huge claims refused without allocating
//     for them (a watch on operator new, below).
//  6. Writing refuses an unvalidated net, a mask that would drop a non-zero row, and bad
//     provenance.
//  7. The hashes: the masks, every described constant and edge, and the guard that keeps the
//     two hand-kept versions from going stale.
//  8. Pins, recorded from this implementation.
//  9. The functions fractal-net calls (the suite has no way to find a built program).
//
// THE ALLOCATION WATCH. This file replaces the global operator new and delete of the test
// program with malloc and free. While a watch is on, it records the largest request and
// refuses any over 16 MiB with std::bad_alloc, so that a reader that sized an allocation
// from a header's claim fails the test instead of trying to allocate 4 GB. With no watch
// on, it only forwards to malloc and free.
//
// NOT IN A SANITISED BUILD (CMake's FRACTAL_SANITIZE, which defines FRACTAL_SANITIZED; NM17).
// A sanitiser's runtime brings its own operator new and delete, and checks that what one
// form of new made, the matching form of delete frees. Replacing some of the forms here
// would take those checks away from every test in the program, and the forms left to the
// runtime would then meet this file's delete and be reported as mismatched. So there the
// operators are the sanitiser's, kAllocationWatched is false, and the cases below still hold
// that every hostile header is refused but not how little was allocated on the way: the
// builds without a sanitiser hold that.

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <new>
#include <random>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "eval_positions.hpp"
#include "fractal/eval.hpp"
#include "fractal/features.hpp"
#include "fractal/net.hpp"
#include "fractal/net_file.hpp"
#include "fractal/relations.hpp"
#include "relation_games.hpp"
#include "t5d/md5.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/state.hpp"
#include "t5d/types.hpp"
#include "test_framework.hpp"

// ---- the allocation watch ---------------------------------------------------------------------

namespace {
std::atomic<bool> g_watching{false};
std::atomic<std::size_t> g_largest{0};
}  // namespace

#if defined(FRACTAL_SANITIZED)
namespace {
constexpr bool kAllocationWatched = false;
}  // namespace
#else
namespace {
constexpr bool kAllocationWatched = true;
constexpr std::size_t kWatchCap = std::size_t{16} << 20;
}  // namespace

// Not inlined: inlined into a new-expression's caller, free() on operator new's pointer
// draws GCC's mismatched-new-delete warning, though the pair is this file's own.
[[gnu::noinline]] void* operator new(std::size_t n) {
  if (g_watching.load(std::memory_order_relaxed)) {
    std::size_t seen = g_largest.load(std::memory_order_relaxed);
    while (n > seen && !g_largest.compare_exchange_weak(seen, n, std::memory_order_relaxed)) {
    }
    if (n > kWatchCap) throw std::bad_alloc();
  }
  void* p = std::malloc(n == 0 ? 1 : n);
  if (p == nullptr) throw std::bad_alloc();
  return p;
}
[[gnu::noinline]] void operator delete(void* p) noexcept { std::free(p); }
[[gnu::noinline]] void operator delete(void* p, std::size_t) noexcept { std::free(p); }
#endif

using namespace t5d;
using fractal::Digest;
using fractal::KindMask;
using fractal::Net;
using fractal::NetFileRefused;
using fractal::NetParams;
using fractal_test::Fnv;
using fractal_test::games;
using fractal_test::Played;

namespace {

using Bytes = std::vector<std::uint8_t>;

constexpr KindMask kGen1 = fractal::kGen1KindsMask;
constexpr KindMask kAll = fractal::kAllKindsMask;

struct AllocationWatch {
  AllocationWatch() {
    g_largest.store(0);
    g_watching.store(true);
  }
  ~AllocationWatch() { g_watching.store(false); }
  AllocationWatch(const AllocationWatch&) = delete;
  AllocationWatch& operator=(const AllocationWatch&) = delete;
  std::size_t largest() const { return g_largest.load(); }
  /// Nothing over 1 MiB was asked for while this watch was on. Where the operators are the
  /// sanitiser's (kAllocationWatched false) nothing is seen, and this holds nothing.
  bool stayed_small() const { return !kAllocationWatched || largest() < (std::size_t{1} << 20); }
};

// ---- the format, written out here from net_file.hpp's header comment ----------------------------

constexpr std::size_t kHeader = 101;
constexpr std::size_t kChecksumAt = 85;
constexpr std::size_t kHeadBytes = 32 * 2944 + 32 * 4 + 32 * 32 + 32 * 4 + 32 + 4;  // 95,524

// Where each section starts, for provenance P, R piece rows and L relation rows held.
struct Layout {
  std::size_t piece = 0, piece_bias = 0, material = 0, embedding = 0, embedding_bias = 0, relation = 0,
              relation_bias = 0, placement = 0, placement_bias = 0, heads = 0, role = 0, end = 0;
};

Layout layout_of(std::size_t p, std::size_t r, std::size_t l) {
  Layout x;
  x.piece = kHeader + p;
  x.piece_bias = x.piece + r * 256 * 2;
  x.material = x.piece_bias + 256 * 2;
  x.embedding = x.material + r * 5 * 2;
  x.embedding_bias = x.embedding + 32 * 256;
  x.relation = x.embedding_bias + 32 * 4;
  x.relation_bias = x.relation + l * 128;
  x.placement = x.relation_bias + 128 * 2;
  x.placement_bias = x.placement + 18 * 16;
  x.heads = x.placement_bias + 16 * 2;
  x.role = x.heads + 5 * kHeadBytes;
  x.end = x.role + 5 * 4 * 4;
  return x;
}

std::uint64_t le(const Bytes& b, std::size_t at, std::size_t n) {
  std::uint64_t v = 0;
  for (std::size_t i = 0; i < n; ++i) v |= static_cast<std::uint64_t>(b[at + i]) << (8 * i);
  return v;
}
void put_le(Bytes& b, std::size_t at, std::size_t n, std::uint64_t v) {
  for (std::size_t i = 0; i < n; ++i) b[at + i] = static_cast<std::uint8_t>((v >> (8 * i)) & 0xFFu);
}
std::int8_t s8(const Bytes& b, std::size_t at) { return static_cast<std::int8_t>(b[at]); }
std::int16_t s16(const Bytes& b, std::size_t at) { return static_cast<std::int16_t>(static_cast<std::uint16_t>(le(b, at, 2))); }
std::int32_t s32(const Bytes& b, std::size_t at) { return static_cast<std::int32_t>(static_cast<std::uint32_t>(le(b, at, 4))); }

// The checksum, worked here: MD5 of bytes 0-84 and 101 to the end.
Digest checksum_here(const Bytes& b) {
  t5d::Md5 md5;
  md5.update(b.data(), kChecksumAt);
  md5.update(b.data() + kHeader, b.size() - kHeader);
  return md5.finish();
}
void fix_checksum(Bytes& b) {
  const Digest d = checksum_here(b);
  std::copy(d.begin(), d.end(), b.begin() + static_cast<std::ptrdiff_t>(kChecksumAt));
}

// The kind of a piece row, from spec 7.2: kind x 2 sides x 64 squares, then the unmoved rows
// of king, rook, pawn and brawn.
PieceKind kind_of_piece_row(int row) {
  if (row < 1536) return static_cast<PieceKind>(row / 128);
  constexpr std::array<PieceKind, 4> unmoved = {PieceKind::King, PieceKind::Rook, PieceKind::Pawn, PieceKind::Brawn};
  return unmoved[static_cast<std::size_t>((row - 1536) / 128)];
}
bool in_mask(KindMask m, PieceKind k) { return ((m >> index_of(k)) & 1u) != 0; }

// The rows a mask holds, worked here: piece rows by the rule above; relation rows, the
// features module's gen-1 subset for gen 1 and every live row for all twelve.
std::vector<int> piece_rows_here(KindMask m) {
  std::vector<int> out;
  for (int r = 0; r < 2048; ++r) {
    if (in_mask(m, kind_of_piece_row(r))) out.push_back(r);
  }
  return out;
}
std::vector<int> relation_rows_here(KindMask m) {
  std::vector<int> out;
  if (m == kGen1) {
    for (const std::int32_t r : fractal::live_row_map().gen1_rows()) out.push_back(r);
  } else if (m == kAll) {
    for (int r = 0; r < 68304; ++r) out.push_back(r);
  } else {
    throw std::logic_error("relation_rows_here: gen 1 or all only");
  }
  return out;
}

// The SECOND DECODER: every value of a file, at offsets worked from the format's text.
NetParams decode_here(const Bytes& b, KindMask m) {
  const std::vector<int> pieces = piece_rows_here(m);
  const std::vector<int> relations = relation_rows_here(m);
  const Layout x = layout_of(static_cast<std::size_t>(le(b, 73, 4)), pieces.size(), relations.size());
  NetParams p;
  p.shifts.piece = b[56];
  p.shifts.embedding = b[57];
  p.shifts.relation = b[58];
  p.shifts.placement = b[59];
  p.shifts.hidden1 = b[60];
  p.shifts.hidden2 = b[61];
  p.shifts.output = b[62];
  p.shifts.role = b[63];
  p.score_scale = s32(b, 64);
  for (std::size_t c = 0; c < 5; ++c) p.stack_map[c] = b[68 + c];
  for (std::size_t k = 0; k < pieces.size(); ++k) {
    const auto row = static_cast<std::size_t>(pieces[k]);
    for (std::size_t c = 0; c < 256; ++c) p.piece[row * 256 + c] = s16(b, x.piece + (k * 256 + c) * 2);
    for (std::size_t s = 0; s < 5; ++s) p.material[row * 5 + s] = s16(b, x.material + (k * 5 + s) * 2);
  }
  for (std::size_t c = 0; c < 256; ++c) p.piece_bias[c] = s16(b, x.piece_bias + c * 2);
  for (std::size_t i = 0; i < 32 * 256; ++i) p.embedding[i] = s8(b, x.embedding + i);
  for (std::size_t j = 0; j < 32; ++j) p.embedding_bias[j] = s32(b, x.embedding_bias + j * 4);
  for (std::size_t k = 0; k < relations.size(); ++k) {
    const auto row = static_cast<std::size_t>(relations[k]);
    for (std::size_t c = 0; c < 128; ++c) p.relation[row * 128 + c] = s8(b, x.relation + k * 128 + c);
  }
  for (std::size_t c = 0; c < 128; ++c) p.relation_bias[c] = s16(b, x.relation_bias + c * 2);
  for (std::size_t i = 0; i < 18 * 16; ++i) p.placement[i] = s8(b, x.placement + i);
  for (std::size_t c = 0; c < 16; ++c) p.placement_bias[c] = s16(b, x.placement_bias + c * 2);
  for (std::size_t st = 0; st < 5; ++st) {
    fractal::HeadWeights& h = p.heads[st];
    const std::size_t base = x.heads + st * kHeadBytes;
    for (std::size_t i = 0; i < 32 * 2944; ++i) h.w1[i] = s8(b, base + i);
    for (std::size_t j = 0; j < 32; ++j) h.b1[j] = s32(b, base + 94208 + j * 4);
    for (std::size_t i = 0; i < 32 * 32; ++i) h.w2[i] = s8(b, base + 94336 + i);
    for (std::size_t j = 0; j < 32; ++j) h.b2[j] = s32(b, base + 95360 + j * 4);
    for (std::size_t j = 0; j < 32; ++j) h.w3[j] = s8(b, base + 95488 + j);
    h.b3 = s32(b, base + 95520);
  }
  for (std::size_t st = 0; st < 5; ++st) {
    for (std::size_t r = 0; r < 4; ++r) p.role_weights[st][r] = s32(b, x.role + (st * 4 + r) * 4);
  }
  if (x.end != b.size()) throw std::logic_error("decode_here: the sections end at " + std::to_string(x.end) + ", the file at " + std::to_string(b.size()));
  return p;
}

// The first field in which two nets' weights differ, or "".
std::string first_difference(const NetParams& a, const NetParams& b) {
  if (a.piece != b.piece) return "the piece table";
  if (a.piece_bias != b.piece_bias) return "the piece bias";
  if (a.material != b.material) return "the material table";
  if (a.embedding != b.embedding) return "the embedding layer";
  if (a.embedding_bias != b.embedding_bias) return "the embedding bias";
  if (a.relation != b.relation) return "the relation table";
  if (a.relation_bias != b.relation_bias) return "the relation bias";
  if (a.placement != b.placement) return "the placement layer";
  if (a.placement_bias != b.placement_bias) return "the placement bias";
  for (std::size_t s = 0; s < 5; ++s) {
    const std::string head = "head " + std::to_string(s) + "'s ";
    if (a.heads[s].w1 != b.heads[s].w1) return head + "first layer";
    if (a.heads[s].b1 != b.heads[s].b1) return head + "first bias";
    if (a.heads[s].w2 != b.heads[s].w2) return head + "second layer";
    if (a.heads[s].b2 != b.heads[s].b2) return head + "second bias";
    if (a.heads[s].w3 != b.heads[s].w3) return head + "output layer";
    if (a.heads[s].b3 != b.heads[s].b3) return head + "output bias";
  }
  if (a.role_weights != b.role_weights) return "the role weights";
  if (a.shifts.piece != b.shifts.piece) return "the piece shift";
  if (a.shifts.embedding != b.shifts.embedding) return "the embedding shift";
  if (a.shifts.relation != b.shifts.relation) return "the relation shift";
  if (a.shifts.placement != b.shifts.placement) return "the placement shift";
  if (a.shifts.hidden1 != b.shifts.hidden1) return "the hidden1 shift";
  if (a.shifts.hidden2 != b.shifts.hidden2) return "the hidden2 shift";
  if (a.shifts.output != b.shifts.output) return "the output shift";
  if (a.shifts.role != b.shifts.role) return "the role shift";
  if (a.stack_map != b.stack_map) return "the stack map";
  if (a.score_scale != b.score_scale) return "the score scale";
  if (!(a == b)) return "some field first_difference does not name";
  return "";
}

// ---- the nets -----------------------------------------------------------------------------------

Net validated(Net n, const char* what) {
  const std::vector<std::string> why = n.validate();
  if (!why.empty()) throw std::logic_error(std::string(what) + " is refused: " + why.front());
  return n;
}

// `net` with every row a file of `mask` leaves out made zero (worked here, not by the library).
Net cut_to(const Net& net, KindMask mask) {
  Net out = net;
  NetParams& p = out.edit();
  for (int r = 0; r < 2048; ++r) {
    if (in_mask(mask, kind_of_piece_row(r))) continue;
    const auto row = static_cast<std::size_t>(r);
    std::fill(p.piece.begin() + static_cast<std::ptrdiff_t>(row * 256), p.piece.begin() + static_cast<std::ptrdiff_t>(row * 256 + 256), std::int16_t{0});
    std::fill(p.material.begin() + static_cast<std::ptrdiff_t>(row * 5), p.material.begin() + static_cast<std::ptrdiff_t>(row * 5 + 5), std::int16_t{0});
  }
  const fractal::LiveRowMap& map = fractal::live_row_map();
  for (int live = 0; live < map.live_count(); ++live) {
    const fractal::RelationRowParts parts = fractal::relation_row_parts(map.full_row(live));
    if (in_mask(mask, parts.attacker) && in_mask(mask, parts.victim)) continue;
    const auto row = static_cast<std::size_t>(live);
    std::fill(p.relation.begin() + static_cast<std::ptrdiff_t>(row * 128), p.relation.begin() + static_cast<std::ptrdiff_t>(row * 128 + 128), std::int8_t{0});
  }
  return validated(std::move(out), "a cut net");
}

const Net& boot() {
  static const Net n = fractal::bootstrap_net();
  return n;
}
const Net& net1() {
  static const Net n = fractal::test_net(1);
  return n;
}
const Net& net2() {
  static const Net n = fractal::test_net(2);
  return n;
}
// Test net 3 cut to the gen-1 kinds: non-zero weights everywhere a gen-1 file holds.
const Net& gen1_of_net3() {
  static const Net n = cut_to(fractal::test_net(3), kGen1);
  return n;
}
// Test net 1 cut to the gen-1 kinds: the net of the refusal tests and of section 4.
const Net& gen1_of_net1() {
  static const Net n = cut_to(net1(), kGen1);
  return n;
}
// The bootstrap net with eight different shifts and a stack map that moves every class.
const Net& distinct() {
  static const Net n = [] {
    Net x = boot();
    x.edit().shifts = fractal::Shifts{1, 2, 3, 4, 5, 6, 7, 16};
    x.edit().stack_map = {2, 0, 4, 1, 3};
    return validated(std::move(x), "the distinct-shift net");
  }();
  return n;
}
// Test net 1 with each stack served by its lower neighbour.
const Net& net1_mapped() {
  static const Net n = [] {
    Net x = net1();
    x.edit().stack_map = {0, 0, 1, 2, 3};
    return validated(std::move(x), "the mapped test net");
  }();
  return n;
}

// The refusal tests' good file: test net 1 cut to gen 1, with provenance holding UTF-8
// beyond ASCII.
const std::string& good_provenance() {
  static const std::string s = "The refusal tests' net: test net 1 cut to the gen-1 kinds. \xC3\x9C" "ber, \xE2\x88\x91, \xF0\x9F\x8C\x8D.";
  return s;
}
const Bytes& good() {
  static const Bytes b = fractal::write_net_file(gen1_of_net1(), kGen1, good_provenance());
  return b;
}
const Layout& good_layout() {
  static const Layout x = layout_of(good_provenance().size(), 1152, 18072);
  return x;
}

// ---- verdicts -------------------------------------------------------------------------------------

std::string verdict(const Bytes& b) {
  try {
    (void)fractal::read_net_file(b);
    return "accepted";
  } catch (const NetFileRefused& e) {
    return "refused: " + e.reason();
  } catch (const std::bad_alloc&) {
    return "threw std::bad_alloc";
  } catch (const std::exception& e) {
    return std::string("threw: ") + e.what();
  }
}

void expect_refused(const std::string& what, const Bytes& b, const std::string& tag) {
  const std::string v = verdict(b);
  const bool ok = v.rfind("refused: ", 0) == 0 && v.find(tag) != std::string::npos;
  CHECK_EQ(what + (ok ? " refused for \"" + tag + "\"" : " -> " + v), what + " refused for \"" + tag + "\"");
}

void expect_accepted(const std::string& what, const Bytes& b) { CHECK_EQ(what + ": " + verdict(b), what + ": accepted"); }

// A copy of the good file with `plant` applied and the checksum made right again.
template <class F>
Bytes planted(F plant, bool fix = true) {
  Bytes b = good();
  plant(b);
  if (fix && b.size() >= kHeader) fix_checksum(b);
  return b;
}

// ---- a round trip -----------------------------------------------------------------------------

void round_trip(const std::string& what, const Net& net, KindMask mask, const std::string& provenance) {
  const Bytes bytes = fractal::write_net_file(net, mask, provenance);
  fractal::NetFile f;
  try {
    f = fractal::read_net_file(bytes);
  } catch (const std::exception& e) {
    CHECK_EQ(what + ": " + e.what(), what + ": read back");
    return;
  }
  CHECK_EQ(what + ": " + first_difference(f.net.params(), net.params()), what + ": ");
  CHECK(f.net.validated());
  CHECK_EQ(f.provenance, provenance);
  CHECK_EQ(f.header.kind_mask, mask);
  CHECK_EQ(f.header.total_bytes, std::uint64_t{bytes.size()});
  const Bytes again = fractal::write_net_file(f.net, mask, f.provenance);
  CHECK_EQ(what + (again == bytes ? ": the same bytes" : ": other bytes"), what + ": the same bytes");
}

// ---- the evaluation pins (tests/test_eval.cpp's) ------------------------------------------------

constexpr std::array<std::uint64_t, 3> kEvalPins = {8271279728929755492ull, 7171407181150327557ull,
                                                    2767655654371349052ull};

// FNV-1a over each position's score, output, material term and stack, over every random
// turn start and then the hand-built positions, in order: test_eval's pin.
std::uint64_t eval_pin_of(const Net& net, std::size_t& positions) {
  Fnv f;
  positions = 0;
  const auto feed = [&](const GameState& s) {
    const fractal::Evaluation e = fractal::evaluate(net, s);
    f.feed(e.score);
    f.feed(e.output);
    f.feed(e.material);
    f.feed(e.stack);
    ++positions;
  };
  for (const Played& game : games()) {
    for (const GameState& s : game.turn_starts) feed(s);
  }
  for (const auto& [name, s] : fractal_test::hand_built()) feed(s);
  return f.h;
}

// Whether every board of the position holds only gen-1 kinds.
bool only_gen1_kinds(const GameState& s) {
  for (const TimelineRef& t : s.multiverse().timelines()) {
    for (const BoardRef& b : t->boards()) {
      for (std::uint64_t bits = b->occupied(); bits != 0; bits &= bits - 1) {
        if (!fractal::is_gen1_kind(b->at(std::countr_zero(bits)).kind())) return false;
      }
    }
  }
  return true;
}

// A temporary directory, removed with everything in it at the end of the test.
struct TempDir {
  std::filesystem::path path;
  TempDir() {
    std::random_device rd;
    path = std::filesystem::temp_directory_path() / ("fractal-net-file-test-" + std::to_string(rd()) + std::to_string(rd()));
    std::filesystem::create_directories(path);
  }
  ~TempDir() {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
  }
  TempDir(const TempDir&) = delete;
  TempDir& operator=(const TempDir&) = delete;
};

void write_file(const std::filesystem::path& p, const Bytes& b) {
  std::ofstream out(p, std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
}

}  // namespace

// ==== 1. round trips ===============================================================================

TEST(net_file_round_trip_the_bootstrap_net_gen1) {
  round_trip("the bootstrap net, gen 1", boot(), kGen1, fractal::bootstrap_provenance());
}

TEST(net_file_round_trip_the_bootstrap_net_all_kinds) {
  round_trip("the bootstrap net, all kinds", boot(), kAll, fractal::bootstrap_provenance());
}

TEST(net_file_round_trip_test_net_1) { round_trip("test net 1", net1(), kAll, fractal::test_net_provenance(1)); }

TEST(net_file_round_trip_test_net_2) { round_trip("test net 2", net2(), kAll, fractal::test_net_provenance(2)); }

TEST(net_file_round_trip_a_gen1_net_with_every_gen1_weight_non_zero) {
  // Test net 3 cut to gen 1 has no zero weight in any row a gen-1 file holds, nor in any
  // other table: the round trip cannot pass by reading zeros.
  const NetParams& p = gen1_of_net3().params();
  std::size_t zeros = 0;
  for (const int r : piece_rows_here(kGen1)) {
    const auto row = static_cast<std::size_t>(r);
    for (std::size_t c = 0; c < 256; ++c) {
      if (p.piece[row * 256 + c] == 0) ++zeros;
    }
    for (std::size_t s = 0; s < 5; ++s) {
      if (p.material[row * 5 + s] == 0) ++zeros;
    }
  }
  for (const int r : relation_rows_here(kGen1)) {
    const auto row = static_cast<std::size_t>(r);
    for (std::size_t c = 0; c < 128; ++c) {
      if (p.relation[row * 128 + c] == 0) ++zeros;
    }
  }
  CHECK_EQ(zeros, std::size_t{0});
  round_trip("test net 3 cut to gen 1, as gen 1", gen1_of_net3(), kGen1, "test net 3, cut to the gen-1 kinds");
  round_trip("test net 3 cut to gen 1, as all kinds", gen1_of_net3(), kAll, "test net 3, cut to the gen-1 kinds");
}

TEST(net_file_round_trip_distinct_shifts_and_a_moved_stack_map) {
  round_trip("distinct shifts, gen 1", distinct(), kGen1, "");
  round_trip("distinct shifts, all kinds", distinct(), kAll, "");
  round_trip("test net 1, stacks served by neighbours", net1_mapped(), kAll, "mapped");
}

TEST(net_file_round_trip_the_longest_provenance) {
  const std::string longest(fractal::kMaxProvenanceBytes, 'x');
  round_trip("65,536 bytes of provenance", boot(), kGen1, longest);
}

TEST(net_file_round_trip_through_a_path) {
  TempDir dir;
  const std::filesystem::path p = dir.path / "net1.fnet";
  fractal::save_net_file(p, net1(), kAll, fractal::test_net_provenance(1));
  CHECK_EQ(std::filesystem::file_size(p), std::uintmax_t{fractal::write_net_file(net1(), kAll, fractal::test_net_provenance(1)).size()});
  const fractal::NetFile f = fractal::load_net_file(p);
  CHECK_EQ(first_difference(f.net.params(), net1().params()), std::string());
  CHECK(f.net.validated());
  CHECK_THROWS_WITH(fractal::load_net_file(dir.path / "missing.fnet"), std::runtime_error, "cannot open");
}

// ==== 2. sizes ===================================================================================

TEST(net_file_sizes_follow_from_the_shapes) {
  // Worked here from spec 8's table: per piece row 256 16-bit columns and 5 16-bit material
  // columns; per relation row 128 bytes; then the biases, the embedding, the placement layer,
  // five heads of 2,944 -> 32 -> 32 -> 1 and 20 role weights.
  const std::uint64_t fixed = 256 * 2 + 32 * 256 + 32 * 4 + 128 * 2 + 18 * 16 + 16 * 2 + 5 * kHeadBytes + 20 * 4;
  CHECK_EQ(fixed, std::uint64_t{487108});
  const std::uint64_t gen1 = kHeader + 1152 * (256 * 2 + 5 * 2) + 18072 * 128 + fixed;   // 7.2 and 7.3's counts
  const std::uint64_t all = kHeader + 2048 * (256 * 2 + 5 * 2) + 68304 * 128 + fixed;
  CHECK_EQ(gen1, std::uint64_t{3401769});
  CHECK_EQ(all, std::uint64_t{10299177});
  CHECK_EQ(std::uint64_t{fractal::write_net_file(boot(), kGen1, "").size()}, gen1);
  CHECK_EQ(std::uint64_t{fractal::write_net_file(boot(), kAll, "").size()}, all);
  CHECK_EQ(fractal::net_payload_bytes(kGen1), gen1 - kHeader);
  CHECK_EQ(fractal::net_payload_bytes(kAll), all - kHeader);
  CHECK_EQ(fractal::kMaxNetFileBytes, all + 65536);
  // Spec 8: "a 3.4 MB file" and "10 MB": within 1% and 5%. A gen-1 file is 3.40 MB (0.05%
  // over 3.4); an all-kinds file 10.30 MB (3.0% over 10).
  CHECK(gen1 * 100 > 3400000 * 99 && gen1 * 100 < 3400000 * 101);
  CHECK(all * 100 > 10000000 * 95 && all * 100 < 10000000 * 105);
  // The rows held, as the library counts them, and as features.hpp and the spec do.
  CHECK_EQ(fractal::held_piece_rows(kGen1).size(), std::size_t{1152});
  CHECK_EQ(fractal::held_piece_rows(kAll).size(), std::size_t{2048});
  CHECK_EQ(fractal::held_relation_rows(kGen1).size(), std::size_t{18072});
  CHECK_EQ(fractal::held_relation_rows(kAll).size(), std::size_t{68304});
  CHECK_EQ(fractal::held_relation_rows(kGen1), fractal::live_row_map().gen1_rows());
  std::vector<std::int32_t> mine;
  for (const int r : piece_rows_here(kGen1)) mine.push_back(r);
  CHECK_EQ(fractal::held_piece_rows(kGen1), mine);
  for (const std::int32_t r : fractal::held_piece_rows(kGen1)) CHECK(fractal::is_gen1_piece_row(r));
}

// ==== 3. the bytes are what the format says =========================================================

TEST(net_file_the_header_of_the_bootstrap_gen1_file_field_by_field) {
  const std::string prov = fractal::bootstrap_provenance();
  const Bytes b = fractal::write_net_file(boot(), kGen1, prov);
  const fractal::NetHashes h = fractal::net_hashes(kGen1);
  const auto bytes_at = [&](std::size_t at, std::size_t n) { return Bytes(b.begin() + static_cast<std::ptrdiff_t>(at), b.begin() + static_cast<std::ptrdiff_t>(at + n)); };
  CHECK_EQ(bytes_at(0, 8), (Bytes{'F', 'R', 'A', 'C', 'T', 'N', 'E', 'T'}));
  CHECK_EQ(bytes_at(8, 4), (Bytes{1, 0, 0, 0}));                                 // version 1
  CHECK_EQ(bytes_at(12, 16), Bytes(h.architecture.begin(), h.architecture.end()));
  CHECK_EQ(bytes_at(28, 16), Bytes(h.feature_set.begin(), h.feature_set.end()));
  CHECK_EQ(bytes_at(44, 4), (Bytes{0x3F, 0, 0, 0}));                             // pawn to king
  CHECK_EQ(bytes_at(48, 4), (Bytes{0x80, 0x04, 0, 0}));                          // 1,152 = 0x0480, low byte first
  CHECK_EQ(bytes_at(52, 4), (Bytes{0x98, 0x46, 0, 0}));                          // 18,072 = 0x4698
  CHECK_EQ(bytes_at(56, 8), (Bytes{0, 0, 0, 0, 0, 0, 0, 16}));                   // the shifts, role 16
  CHECK_EQ(bytes_at(64, 4), (Bytes{0x90, 0x01, 0, 0}));                          // K = 400 = 0x0190
  CHECK_EQ(bytes_at(68, 5), (Bytes{0, 1, 2, 3, 4}));                             // the stack map
  CHECK_EQ(le(b, 73, 4), std::uint64_t{prov.size()});
  CHECK_EQ(prov.size(), std::size_t{440});
  CHECK_EQ(bytes_at(73, 4), (Bytes{0xB8, 0x01, 0, 0}));                          // 440 = 0x01B8
  CHECK_EQ(le(b, 77, 8), std::uint64_t{3401769 + 440});
  CHECK_EQ(bytes_at(77, 8), (Bytes{0xE1, 0xE9, 0x33, 0, 0, 0, 0, 0}));            // 3,402,209 = 0x33E9E1
  const Digest sum = checksum_here(b);
  CHECK_EQ(bytes_at(85, 16), Bytes(sum.begin(), sum.end()));
  CHECK_EQ(std::string(b.begin() + 101, b.begin() + 101 + 440), prov);
  CHECK_EQ(b.size(), std::size_t{3402209});
  // The library's parse of the header gives the same fields.
  const fractal::NetFileHeader ph = fractal::parse_net_file_header(b);
  CHECK_EQ(ph.piece_rows, std::uint32_t{1152});
  CHECK_EQ(ph.relation_rows, std::uint32_t{18072});
  CHECK_EQ(ph.total_bytes, std::uint64_t{3402209});
  CHECK(ph.checksum == sum);
}

TEST(net_file_every_payload_value_where_the_format_puts_it) {
  // The second decoder reads every value of each file at the offsets worked here; the net
  // it gives must be the net written, field for field.
  const struct {
    const char* what;
    const Net* net;
    KindMask mask;
  } cases[] = {
      {"test net 1, all kinds", &net1(), kAll},
      {"test net 3 cut to gen 1, gen 1", &gen1_of_net3(), kGen1},
      {"distinct shifts, gen 1", &distinct(), kGen1},
      {"test net 1 mapped, all kinds", &net1_mapped(), kAll},
  };
  for (const auto& c : cases) {
    const Bytes b = fractal::write_net_file(*c.net, c.mask, "seven b");
    NetParams p;
    try {
      p = decode_here(b, c.mask);
    } catch (const std::exception& e) {
      CHECK_EQ(std::string(c.what) + ": " + e.what(), std::string(c.what) + ": decoded");
      continue;
    }
    CHECK_EQ(std::string(c.what) + ": " + first_difference(p, c.net->params()), std::string(c.what) + ": ");
  }
  // And at a few places worked out by hand: the gen-1 file's 769th piece row is row 1,536
  // (the king's first unmoved row), its last 1,919 (the pawn's last); a test net's first
  // relation row in a gen-1 file is the gen-1 subset's first.
  const Bytes b = fractal::write_net_file(gen1_of_net3(), kGen1, "");
  const Layout x = layout_of(0, 1152, 18072);
  const NetParams& p = gen1_of_net3().params();
  CHECK_EQ(s16(b, x.piece + (768 * 256) * 2), p.piece[1536 * 256]);
  CHECK_EQ(s16(b, x.piece + (1151 * 256 + 255) * 2), p.piece[1919 * 256 + 255]);
  CHECK_EQ(s16(b, x.material + (1151 * 5 + 4) * 2), p.material[1919 * 5 + 4]);
  const auto first_rel = static_cast<std::size_t>(fractal::live_row_map().gen1_rows().front());
  CHECK_EQ(s8(b, x.relation), p.relation[first_rel * 128]);
  CHECK_EQ(s32(b, x.role + 19 * 4), p.role_weights[4][3]);
  CHECK_EQ(s32(b, x.heads + 4 * kHeadBytes + 95520), p.heads[4].b3);
}

// ==== 4. evaluation through a file ===================================================================

TEST(net_file_nets_read_back_give_the_reference_pins) {
  const struct {
    const char* what;
    const Net* net;
    KindMask mask;
    std::size_t pin;
  } cases[] = {
      {"the bootstrap net from a gen-1 file", &boot(), kGen1, 0},
      {"the bootstrap net from an all-kinds file", &boot(), kAll, 0},
      {"test net 1 from a file", &net1(), kAll, 1},
      {"test net 2 from a file", &net2(), kAll, 2},
  };
  for (const auto& c : cases) {
    const fractal::NetFile f = fractal::read_net_file(fractal::write_net_file(*c.net, c.mask, c.what));
    std::size_t positions = 0;
    const std::uint64_t pin = eval_pin_of(f.net, positions);
    CHECK_EQ(positions, std::size_t{823});
    CHECK_EQ(std::string(c.what) + (pin == kEvalPins[c.pin] ? ": the pin" : ": " + std::to_string(pin)),
             std::string(c.what) + ": the pin");
  }
}

TEST(net_file_a_gen1_file_scores_gen1_positions_as_the_net_it_was_cut_from) {
  const fractal::NetFile f = fractal::read_net_file(fractal::write_net_file(gen1_of_net1(), kGen1, ""));
  std::size_t gen1_positions = 0;
  std::size_t others = 0;
  std::size_t others_differing = 0;
  const auto compare = [&](const std::string& name, const GameState& s) {
    const fractal::Evaluation cut = fractal::evaluate(f.net, s);
    const fractal::Evaluation full = fractal::evaluate(net1(), s);
    const bool same = cut.score == full.score && cut.output == full.output && cut.material == full.material &&
                      cut.stack == full.stack && cut.head_input == full.head_input && cut.hidden1 == full.hidden1;
    if (only_gen1_kinds(s)) {
      ++gen1_positions;
      CHECK_EQ(name + (same ? ": the same" : ": " + std::to_string(cut.score) + " against " + std::to_string(full.score)),
               name + ": the same");
    } else {
      ++others;
      if (!same) ++others_differing;
    }
  };
  for (const Played& game : games()) {
    for (std::size_t t = 0; t < game.turn_starts.size(); ++t) compare(game.name + " " + std::to_string(t), game.turn_starts[t]);
  }
  for (const auto& [name, s] : fractal_test::hand_built()) compare(name, s);
  // 596 of the 823 positions hold only gen-1 kinds; on every one of the other 227 the rows
  // the cut dropped show.
  CHECK_EQ(gen1_positions, std::size_t{596});
  CHECK_EQ(others, std::size_t{227});
  CHECK_EQ(others_differing, std::size_t{227});
}

// ==== 5. every refusal ===============================================================================

TEST(net_file_the_good_file_is_accepted) {
  expect_accepted("the good file", good());
  CHECK_EQ(good().size(), good_layout().end);
  const fractal::NetFile f = fractal::read_net_file(good());
  CHECK_EQ(f.provenance, good_provenance());
}

TEST(net_file_refuses_a_wrong_magic) {
  expect_refused("magic FRACTNEX", planted([](Bytes& b) { b[7] = 'X'; }), "not a Fractal net file");
  expect_refused("magic lower case", planted([](Bytes& b) { b[0] = 'f'; }), "not a Fractal net file");
  expect_refused("magic zero", planted([](Bytes& b) { std::fill(b.begin(), b.begin() + 8, std::uint8_t{0}); }), "not a Fractal net file");
}

TEST(net_file_refuses_an_unknown_version) {
  expect_refused("version 0", planted([](Bytes& b) { put_le(b, 8, 4, 0); }), "unknown format version");
  expect_refused("version 2", planted([](Bytes& b) { put_le(b, 8, 4, 2); }), "unknown format version");
  expect_refused("version 2^24 + 1", planted([](Bytes& b) { put_le(b, 8, 4, (1u << 24) + 1); }), "unknown format version");
}

TEST(net_file_refuses_a_wrong_architecture_hash) {
  expect_refused("architecture hash, first byte", planted([](Bytes& b) { b[12] ^= 0x01; }), "architecture hash");
  expect_refused("architecture hash, last byte", planted([](Bytes& b) { b[27] ^= 0x80; }), "architecture hash");
}

TEST(net_file_refuses_a_wrong_feature_set_hash) {
  expect_refused("feature-set hash, first byte", planted([](Bytes& b) { b[28] ^= 0x01; }), "feature-set hash");
  expect_refused("feature-set hash, last byte", planted([](Bytes& b) { b[43] ^= 0x80; }), "feature-set hash");
  // A gen-1 file carrying the all-kinds hash.
  const fractal::NetHashes all = fractal::net_hashes(kAll);
  expect_refused("the all-kinds hash on a gen-1 file",
                 planted([&](Bytes& b) { std::copy(all.feature_set.begin(), all.feature_set.end(), b.begin() + 28); }),
                 "feature-set hash");
}

TEST(net_file_refuses_a_bad_kind_mask) {
  expect_refused("no kind", planted([](Bytes& b) { put_le(b, 44, 4, 0); }), "kind mask");
  expect_refused("a thirteenth kind", planted([](Bytes& b) { put_le(b, 44, 4, 0x103F); }), "kind mask");
  expect_refused("bit 31", planted([](Bytes& b) { put_le(b, 44, 4, 0x8000003Fu); }), "kind mask");
}

TEST(net_file_refuses_counts_the_mask_does_not_give) {
  expect_refused("1,153 piece rows", planted([](Bytes& b) { put_le(b, 48, 4, 1153); }), "counts that do not follow");
  expect_refused("2,048 piece rows", planted([](Bytes& b) { put_le(b, 48, 4, 2048); }), "counts that do not follow");
  expect_refused("18,071 relation rows", planted([](Bytes& b) { put_le(b, 52, 4, 18071); }), "counts that do not follow");
  expect_refused("68,304 relation rows", planted([](Bytes& b) { put_le(b, 52, 4, 68304); }), "counts that do not follow");
  // The mask says all twelve, with the all-kinds hash, and the counts stay gen 1's.
  const fractal::NetHashes all = fractal::net_hashes(kAll);
  expect_refused("an all-kinds mask with gen-1 counts", planted([&](Bytes& b) {
                   put_le(b, 44, 4, 0xFFF);
                   std::copy(all.feature_set.begin(), all.feature_set.end(), b.begin() + 28);
                 }),
                 "counts that do not follow");
}

TEST(net_file_refuses_a_shift_out_of_range) {
  const std::array<std::uint8_t, 8> most = {15, 31, 15, 15, 31, 31, 31, 31};
  const std::array<const char*, 8> names = {"piece", "embedding", "relation", "placement", "hidden1", "hidden2", "output", "role"};
  for (std::size_t i = 0; i < 8; ++i) {
    const std::string what = std::string("the ") + names[i] + " shift";
    expect_accepted(what + " at its largest", planted([&](Bytes& b) { b[56 + i] = most[i]; }));
    expect_refused(what + " one past", planted([&](Bytes& b) { b[56 + i] = static_cast<std::uint8_t>(most[i] + 1); }),
                   std::string("a shift out of range: the ") + names[i] + " shift");
    expect_refused(what + " at 255", planted([&](Bytes& b) { b[56 + i] = 255; }), "a shift out of range");
  }
}

TEST(net_file_refuses_a_score_scale_other_than_400) {
  for (const std::int64_t k : {401LL, 399LL, 0LL, -400LL, 2147483647LL}) {
    expect_refused("K = " + std::to_string(k), planted([&](Bytes& b) { put_le(b, 64, 4, static_cast<std::uint64_t>(k) & 0xFFFFFFFFu); }),
                   "score scale");
  }
}

TEST(net_file_refuses_a_stack_map_entry_out_of_range) {
  for (std::size_t c = 0; c < 5; ++c) {
    const std::string what = "count class " + std::to_string(c);
    expect_accepted(what + " served by stack 4", planted([&](Bytes& b) { b[68 + c] = 4; }));
    expect_refused(what + " served by stack 5", planted([&](Bytes& b) { b[68 + c] = 5; }),
                   "stack map entry out of range: count class " + std::to_string(c));
    expect_refused(what + " served by stack 255", planted([&](Bytes& b) { b[68 + c] = 255; }), "stack map entry out of range");
  }
}

TEST(net_file_refuses_provenance_too_long) {
  // 65,537 bytes of provenance, the lengths and checksum made right.
  const auto longer = [](std::size_t extra) {
    return planted([extra](Bytes& b) {
      const std::size_t p = static_cast<std::size_t>(le(b, 73, 4));
      const std::size_t now = 65536 + extra;
      b.insert(b.begin() + static_cast<std::ptrdiff_t>(kHeader + p), now - p, std::uint8_t{'y'});
      put_le(b, 73, 4, now);
      put_le(b, 77, 8, b.size());
    });
  };
  expect_accepted("65,536 bytes of provenance", longer(0));
  expect_refused("65,537 bytes of provenance", longer(1), "provenance too long");
}

TEST(net_file_refuses_provenance_that_is_not_utf8) {
  const std::size_t at = kHeader + 4;  // inside the ASCII part
  const std::size_t umlaut = kHeader + good_provenance().find('\xC3');
  expect_refused("a byte 0xFF", planted([&](Bytes& b) { b[at] = 0xFF; }), "not UTF-8");
  expect_refused("a lone continuation byte", planted([&](Bytes& b) { b[at] = 0x80; }), "not UTF-8");
  expect_refused("an overlong slash", planted([&](Bytes& b) { b[at] = 0xC0; b[at + 1] = 0xAF; }), "not UTF-8");
  expect_refused("a surrogate", planted([&](Bytes& b) { b[at] = 0xED; b[at + 1] = 0xA0; b[at + 2] = 0x80; }), "not UTF-8");
  expect_refused("past U+10FFFF", planted([&](Bytes& b) { b[at] = 0xF4; b[at + 1] = 0x90; b[at + 2] = 0x80; b[at + 3] = 0x80; }), "not UTF-8");
  expect_refused("a sequence cut short", planted([&](Bytes& b) { b[umlaut + 1] = 'x'; }), "not UTF-8");
  // The function itself, on cases worked from RFC 3629's table.
  using fractal::utf8_error_offset;
  CHECK_EQ(utf8_error_offset(""), std::size_t{0});
  CHECK_EQ(utf8_error_offset("plain"), std::size_t{5});
  CHECK_EQ(utf8_error_offset("\xC2\x80\xDF\xBF"), std::size_t{4});
  CHECK_EQ(utf8_error_offset("\xE0\xA0\x80\xED\x9F\xBF\xEE\x80\x80"), std::size_t{9});
  CHECK_EQ(utf8_error_offset("\xF0\x90\x80\x80\xF4\x8F\xBF\xBF"), std::size_t{8});
  CHECK_EQ(utf8_error_offset("ab\xC1\xBF"), std::size_t{2});       // overlong
  CHECK_EQ(utf8_error_offset("ab\xE0\x9F\xBF"), std::size_t{2});   // overlong
  CHECK_EQ(utf8_error_offset("ab\xED\xA0\x80"), std::size_t{2});   // surrogate
  CHECK_EQ(utf8_error_offset("ab\xF0\x8F\xBF\xBF"), std::size_t{2});  // overlong
  CHECK_EQ(utf8_error_offset("ab\xF4\x90\x80\x80"), std::size_t{2});  // past U+10FFFF
  CHECK_EQ(utf8_error_offset("ab\xF5\x80\x80\x80"), std::size_t{2});
  CHECK_EQ(utf8_error_offset("ab\xE2\x82"), std::size_t{2});          // cut short at the end
  CHECK_EQ(utf8_error_offset("ab\xE2\x28\xA1"), std::size_t{2});      // a bad continuation
}

TEST(net_file_refuses_a_total_length_the_fields_do_not_imply) {
  expect_refused("one more", planted([](Bytes& b) { put_le(b, 77, 8, le(b, 77, 8) + 1); }), "total length");
  expect_refused("one less", planted([](Bytes& b) { put_le(b, 77, 8, le(b, 77, 8) - 1); }), "total length");
  expect_refused("4 GB", planted([](Bytes& b) { put_le(b, 77, 8, std::uint64_t{1} << 32); }), "total length");
  expect_refused("2^64 - 1", planted([](Bytes& b) { put_le(b, 77, 8, ~std::uint64_t{0}); }), "total length");
}

TEST(net_file_refuses_a_file_truncated_at_every_section_boundary) {
  const Layout& x = good_layout();
  std::vector<std::size_t> cuts = {0,           1,           7,          8,           50,          84,
                                   100,         kHeader,     x.piece - 1, x.piece,    x.piece + 1, x.piece_bias,
                                   x.material, x.embedding, x.embedding_bias, x.relation, x.relation_bias,
                                   x.placement, x.placement_bias, x.heads, x.role, x.end - 1};
  for (std::size_t s = 1; s < 5; ++s) cuts.push_back(x.heads + s * kHeadBytes);
  for (std::size_t k = 1; k < 16; ++k) cuts.push_back(x.end * k / 16 + k);  // a spread of others
  for (const std::size_t cut : cuts) {
    expect_refused("cut to " + std::to_string(cut) + " bytes",
                   Bytes(good().begin(), good().begin() + static_cast<std::ptrdiff_t>(cut)), "truncated");
  }
}

TEST(net_file_refuses_bytes_left_over) {
  for (const std::size_t extra : {std::size_t{1}, std::size_t{16}, std::size_t{4096}}) {
    Bytes b = good();
    b.insert(b.end(), extra, std::uint8_t{0});
    expect_refused(std::to_string(extra) + " bytes appended", b, "bytes left over");
    // With the checksum made right over them too.
    Bytes c = b;
    fix_checksum(c);
    expect_refused(std::to_string(extra) + " bytes appended, checksum fixed", c, "bytes left over");
  }
}

TEST(net_file_refuses_a_wrong_checksum) {
  expect_refused("the checksum's first bit", planted([](Bytes& b) { b[85] ^= 0x01; }, false), "wrong checksum");
  expect_refused("the checksum's last bit", planted([](Bytes& b) { b[100] ^= 0x80; }, false), "wrong checksum");
}

TEST(net_file_refuses_one_bit_flipped_anywhere) {
  // One bit flipped, the checksum left as written. Where no other check reads the byte -
  // a shift, a stack-map entry that stays in range, the provenance, the payload - only the
  // checksum can refuse it; elsewhere in the header any reason will do.
  const Layout& x = good_layout();
  const std::size_t p = good_provenance().size();
  std::vector<std::size_t> checksum_only = {56, 57, 58, 59, 60, 61, 62, 63, 68, 69, 70, 71,
                                            kHeader, kHeader + p / 2, kHeader + p - 1};
  const std::vector<std::size_t> sections = {x.piece, x.piece_bias, x.material, x.embedding, x.embedding_bias, x.relation,
                                             x.relation_bias, x.placement, x.placement_bias, x.heads, x.role};
  for (const std::size_t s : sections) {
    checksum_only.push_back(s);
    checksum_only.push_back(s + 1);
  }
  checksum_only.push_back(x.end - 1);
  for (std::size_t k = 1; k < 32; ++k) checksum_only.push_back(x.piece + (x.end - x.piece) * k / 32 + 3 * k);
  for (const std::size_t at : checksum_only) {
    for (const std::uint8_t bit : {std::uint8_t{0x01}, std::uint8_t{0x40}}) {
      if (at >= 56 && at < 72 && bit == 0x40) continue;  // would leave the range: below
      expect_refused("bit " + std::to_string(bit) + " of byte " + std::to_string(at),
                     planted([&](Bytes& b) { b[at] ^= bit; }, false), "wrong checksum");
    }
  }
  const std::vector<std::size_t> elsewhere = {0, 3, 7, 8, 11, 12, 20, 27, 28, 35, 43, 44, 45, 47, 48, 50, 51, 52, 55,
                                              64, 65, 67, 72, 73, 75, 76, 77, 80, 84, 85, 92, 100};
  for (const std::size_t at : elsewhere) {
    for (const std::uint8_t bit : {std::uint8_t{0x01}, std::uint8_t{0x80}}) {
      const Bytes b = planted([&](Bytes& c) { c[at] ^= bit; }, false);
      const std::string v = verdict(b);
      CHECK_EQ("bit " + std::to_string(bit) + " of byte " + std::to_string(at) + (v.rfind("refused: ", 0) == 0 ? ": refused" : ": " + v),
               "bit " + std::to_string(bit) + " of byte " + std::to_string(at) + ": refused");
    }
  }
}

TEST(net_file_refuses_a_net_that_fails_validation) {
  // The checksum is right; the net is not.
  const Layout& x = good_layout();
  expect_refused("an embedding weight of -128", planted([&](Bytes& b) { b[x.embedding + 100] = 0x80; }), "an 8-bit weight of -128");
  expect_refused("a relation weight of -128", planted([&](Bytes& b) { b[x.relation + 5000] = 0x80; }), "fails validation");
  expect_refused("a head weight of -128", planted([&](Bytes& b) { b[x.heads + 2 * kHeadBytes + 95488] = 0x80; }), "an 8-bit weight of -128");
  // Piece bias column 0 at 32,000: the column's saturating weights carry it past 32,767.
  expect_refused("a piece accumulator that can overflow", planted([&](Bytes& b) { put_le(b, x.piece_bias, 2, 32000); }),
                 "a piece accumulator column, 0,");
  expect_refused("a relation accumulator that can overflow", planted([&](Bytes& b) { put_le(b, x.relation_bias, 2, 32000); }),
                 "a relation accumulator column, 0,");
}

TEST(net_file_refuses_huge_claims_without_allocating_for_them) {
  // A file of the header alone, claiming a 4 GB file, a 4 GB provenance, or 4 billion rows.
  const Bytes header(good().begin(), good().begin() + static_cast<std::ptrdiff_t>(kHeader));
  const struct {
    const char* what;
    std::size_t at;
    std::size_t n;
    std::uint64_t value;
    const char* tag;
  } claims[] = {
      {"a 4 GB file", 77, 8, std::uint64_t{1} << 32, "total length"},
      {"a 16 EB file", 77, 8, ~std::uint64_t{0}, "total length"},
      {"a 4 GB provenance", 73, 4, 0xFFFFFFFFu, "provenance too long"},
      {"4 billion piece rows", 48, 4, 0xFFFFFFFFu, "counts that do not follow"},
      {"4 billion relation rows", 52, 4, 0xFFFFFFFFu, "counts that do not follow"},
  };
  (void)fractal::net_hashes(kGen1);  // worked out once, outside the watch
  (void)fractal::net_hashes(kAll);
  for (const auto& c : claims) {
    Bytes b = header;
    put_le(b, c.at, c.n, c.value);
    std::size_t largest = 0;
    bool small = false;
    std::string v;
    {
      AllocationWatch watch;
      v = verdict(b);
      largest = watch.largest();
      small = watch.stayed_small();
    }
    const bool ok = v.rfind("refused: ", 0) == 0 && v.find(c.tag) != std::string::npos;
    CHECK_EQ(std::string(c.what) + (ok ? ": refused" : ": " + v), std::string(c.what) + ": refused");
    CHECK_EQ(std::string(c.what) + (small ? ": under 1 MiB" : ": " + std::to_string(largest) + " bytes"),
             std::string(c.what) + ": under 1 MiB");
  }
  // Through a path: the tiny file claiming 4 GB, and a file longer than any net file.
  TempDir dir;
  Bytes four = header;
  put_le(four, 77, 8, std::uint64_t{1} << 32);
  write_file(dir.path / "tiny.fnet", four);
  write_file(dir.path / "long.fnet", Bytes(static_cast<std::size_t>(fractal::kMaxNetFileBytes) + 1, std::uint8_t{0}));
  {
    AllocationWatch watch;
    CHECK_THROWS_WITH(fractal::load_net_file(dir.path / "tiny.fnet"), NetFileRefused, "total length");
    CHECK_THROWS_WITH(fractal::load_net_file(dir.path / "long.fnet"), NetFileRefused, "longer than any net file");
    CHECK(watch.stayed_small());
  }
}

// ==== 6. writing refuses ===============================================================================

TEST(net_file_writing_refuses_a_net_not_validated) {
  Net n = boot();
  (void)n.edit();
  CHECK_THROWS_WITH(fractal::write_net_file(n, kGen1, ""), std::invalid_argument, "has not passed validation");
  CHECK_THROWS_WITH(fractal::write_net_file(Net(boot().params()), kAll, ""), std::invalid_argument, "has not passed validation");
  CHECK_THROWS_WITH(fractal::write_net_file(Net(), kAll, ""), std::invalid_argument, "has not passed validation");
}

TEST(net_file_writing_refuses_a_mask_that_would_drop_a_non_zero_row) {
  // Each weight alone on the bootstrap net, outside the gen-1 rows: refused with gen 1,
  // written with all twelve.
  const auto relation_row_of = [](PieceKind attacker, PieceKind victim) {
    const fractal::LiveRowMap& map = fractal::live_row_map();
    for (int live = 0; live < map.live_count(); ++live) {
      const fractal::RelationRowParts parts = fractal::relation_row_parts(map.full_row(live));
      if (parts.attacker == attacker && parts.victim == victim) return static_cast<std::size_t>(live);
    }
    throw std::logic_error("no live row");
  };
  const struct {
    const char* what;
    void (*plant)(NetParams&, std::size_t);
    std::size_t index;
    const char* tag;
  } cases[] = {
      {"a unicorn's kind row", [](NetParams& p, std::size_t i) { p.piece[i] = 1; }, 768 * 256 + 3, "piece row 768"},
      {"the royal queen's last kind row", [](NetParams& p, std::size_t i) { p.piece[i] = -1; }, 1535 * 256 + 255, "piece row 1535"},
      {"the brawn's unmoved row", [](NetParams& p, std::size_t i) { p.piece[i] = 7; }, 1920 * 256, "piece row 1920"},
      {"a dragon's material", [](NetParams& p, std::size_t i) { p.material[i] = 5; }, (7 * 128 + 9) * 5 + 2, "piece row 905"},
      {"a unicorn attacking a pawn", [](NetParams& p, std::size_t i) { p.relation[i] = 1; }, 0, "relation row"},
      {"a pawn attacking a princess", [](NetParams& p, std::size_t i) { p.relation[i] = -1; }, 1, "relation row"},
  };
  for (std::size_t k = 0; k < std::size(cases); ++k) {
    const auto& c = cases[k];
    std::size_t index = c.index;
    if (k == 4) index = relation_row_of(PieceKind::Unicorn, PieceKind::Pawn) * 128 + 5;
    if (k == 5) index = relation_row_of(PieceKind::Pawn, PieceKind::Princess) * 128 + 127;
    Net n = boot();
    c.plant(n.edit(), index);
    REQUIRE(n.validate().empty());
    CHECK_THROWS_WITH(fractal::write_net_file(n, kGen1, ""), std::invalid_argument, c.tag);
    CHECK_THROWS_WITH(fractal::write_net_file(n, kGen1, ""), std::invalid_argument, "leaves it out");
    round_trip(std::string(c.what) + ", all kinds", n, kAll, "");
  }
  // A test net has weights in every row: it cannot be written as gen 1, nor as any one kind.
  CHECK_THROWS_WITH(fractal::write_net_file(net1(), kGen1, ""), std::invalid_argument, "non-zero weight");
  CHECK_THROWS_WITH(fractal::write_net_file(boot(), fractal::kind_bit(PieceKind::King), ""), std::invalid_argument, "non-zero weight");
}

TEST(net_file_writing_refuses_a_bad_mask_or_provenance) {
  CHECK_THROWS_WITH(fractal::write_net_file(boot(), 0, ""), std::invalid_argument, "holds no kind");
  CHECK_THROWS_WITH(fractal::write_net_file(boot(), 0x1FFF, ""), std::invalid_argument, "past the twelve");
  CHECK_THROWS_WITH(fractal::write_net_file(boot(), kGen1, std::string(65537, 'x')), std::invalid_argument, "past the 65536 allowed");
  CHECK_THROWS_WITH(fractal::write_net_file(boot(), kGen1, "ok \xFF no"), std::invalid_argument, "not UTF-8, at its byte 3");
}

// ==== 7. the hashes ===============================================================================

TEST(net_file_hashes_of_the_two_masks) {
  const fractal::NetHashes g = fractal::net_hashes(kGen1);
  const fractal::NetHashes a = fractal::net_hashes(kAll);
  CHECK(g.architecture == a.architecture);
  CHECK(g.feature_set != a.feature_set);
  CHECK(g.architecture == fractal::architecture_hash_of(fractal::architecture_description()));
  CHECK(g.feature_set == fractal::feature_set_hash_of(fractal::feature_set_description(kGen1)));
  CHECK(a.feature_set == fractal::feature_set_hash_of(fractal::feature_set_description(kAll)));
  // Every single-kind mask, gen 1 and all twelve: fourteen different feature sets, one architecture.
  std::set<std::string> seen;
  for (int k = 0; k < kPieceKindCount; ++k) {
    const fractal::NetHashes h = fractal::net_hashes(fractal::kind_bit(static_cast<PieceKind>(k)));
    CHECK(h.architecture == a.architecture);
    seen.insert(fractal::hex(h.feature_set));
  }
  seen.insert(fractal::hex(g.feature_set));
  seen.insert(fractal::hex(a.feature_set));
  CHECK_EQ(seen.size(), std::size_t{14});
  CHECK_THROWS_AS(fractal::net_hashes(0), std::invalid_argument);
  CHECK_THROWS_AS(fractal::net_hashes(0x1000), std::invalid_argument);
}

TEST(net_file_hashes_describe_the_constants_and_edges) {
  // What the descriptions hold, against values written out here from the spec.
  const auto find = [](const fractal::Description& d, std::string_view name) -> std::vector<std::int64_t> {
    for (const fractal::DescribedItem& item : d) {
      if (item.name.find(name) != std::string::npos) return item.values;
    }
    return {-999};
  };
  const fractal::Description arch = fractal::architecture_description();
  CHECK_EQ(find(arch, "pipeline version"), std::vector<std::int64_t>{fractal::kPipelineVersion});
  CHECK_EQ(find(arch, "accumulator width"), std::vector<std::int64_t>{256});
  CHECK_EQ(find(arch, "relation rows"), std::vector<std::int64_t>{68304});
  CHECK_EQ(find(arch, "hidden widths"), (std::vector<std::int64_t>{32, 32}));
  CHECK_EQ(find(arch, "relation bound"), std::vector<std::int64_t>{250});
  CHECK_EQ(find(arch, "pooled sum cap"), std::vector<std::int64_t>{8191});
  CHECK_EQ(find(arch, "score scale"), std::vector<std::int64_t>{400});
  CHECK_EQ(find(arch, "pooled block"), (std::vector<std::int64_t>{0, 1, 2, 3}));
  CHECK_EQ(find(arch, "shift limits"), (std::vector<std::int64_t>{15, 31, 15, 15, 31, 31, 31, 31}));
  // Spec 8, "Output stacks": 1, 2, 3-4, 5-8, 9+.
  CHECK_EQ(find(arch, "count classes"), (std::vector<std::int64_t>{0, 1, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4}));
  CHECK_EQ(find(arch, "element bytes"), (std::vector<std::int64_t>{2, 2, 2, 1, 4, 1, 2, 1, 2, 1, 4, 1, 4, 1, 4, 4}));
  CHECK_EQ(find(arch, "head input maxima").size(), std::size_t{2944});

  const fractal::Description fs = fractal::feature_set_description(kGen1);
  CHECK_EQ(find(fs, "reading version"), std::vector<std::int64_t>{fractal::kReadingVersion});
  CHECK_EQ(find(fs, "kinds held"), std::vector<std::int64_t>{0x3F});
  CHECK_EQ(find(fs, "piece rows of the kinds held").size(), std::size_t{6 * 2 * 64 * 2});
  const std::vector<std::int64_t> held = find(fs, "full rows of the live rows held");
  CHECK_EQ(held.size(), std::size_t{18072});
  std::vector<std::int64_t> expected;
  for (const std::int32_t live : fractal::live_row_map().gen1_rows()) expected.push_back(fractal::live_row_map().full_row(live));
  CHECK(held == expected);
  // Spec 7.3's classes: same board; timeline only 1, 2, 3+; time only 1, 2, 3+; both 1, 2+.
  const std::vector<std::int64_t> classes = find(fs, "displacement classes");
  REQUIRE_EQ(classes.size(), std::size_t{81});
  const auto cls = [&](int dl, int dt) { return classes[static_cast<std::size_t>((dl + 4) * 9 + (dt + 4))]; };
  CHECK_EQ(cls(0, 0), 0);
  CHECK_EQ(cls(1, 0), 1);
  CHECK_EQ(cls(-2, 0), 2);
  CHECK_EQ(cls(3, 0), 3);
  CHECK_EQ(cls(-4, 0), 3);
  CHECK_EQ(cls(0, -1), 4);
  CHECK_EQ(cls(0, 2), 5);
  CHECK_EQ(cls(0, -3), 6);
  CHECK_EQ(cls(1, -1), 7);
  CHECK_EQ(cls(-1, 2), 8);
  CHECK_EQ(cls(4, -4), 8);
  // Spec 7.4's buckets of half-turn differences -3..12: behind; 0; 1 (1-2); 2 (3-4); 3-4 (5-8); 5+ (9+).
  CHECK_EQ(find(fs, "delta-t buckets"), (std::vector<std::int64_t>{0, 0, 0, 1, 2, 2, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5}));

  // Changing any one value of any item moves the hash: every value of the short items, the
  // first, middle and last of the long ones.
  const auto every_change_moves = [](const fractal::Description& d, Digest (*hash)(const fractal::Description&),
                                     const std::string& which) {
    const Digest base = hash(d);
    std::size_t tried = 0;
    for (std::size_t i = 0; i < d.size(); ++i) {
      std::vector<std::size_t> at;
      const std::size_t n = d[i].values.size();
      if (n <= 64) {
        for (std::size_t k = 0; k < n; ++k) at.push_back(k);
      } else {
        at = {0, n / 2, n - 1};
      }
      for (const std::size_t k : at) {
        fractal::Description changed = d;
        changed[i].values[k] += 1;
        ++tried;
        CHECK_EQ(which + ", " + d[i].name + " [" + std::to_string(k) + "]" + (hash(changed) == base ? ": the same hash" : ": moved"),
                 which + ", " + d[i].name + " [" + std::to_string(k) + "]: moved");
      }
      fractal::Description renamed = d;
      renamed[i].name += "'";
      CHECK(hash(renamed) != base);
      fractal::Description dropped = d;
      dropped.erase(dropped.begin() + static_cast<std::ptrdiff_t>(i));
      CHECK(hash(dropped) != base);
      if (i + 1 < d.size() && !d[i].values.empty()) {
        // A value moved across the boundary between two items.
        fractal::Description moved = d;
        moved[i + 1].values.insert(moved[i + 1].values.begin(), moved[i].values.back());
        moved[i].values.pop_back();
        CHECK(hash(moved) != base);
      }
    }
    CHECK(tried > 50);
  };
  every_change_moves(arch, fractal::architecture_hash_of, "architecture");
  every_change_moves(fs, fractal::feature_set_hash_of, "feature set");
  // The two domains differ on one description.
  CHECK(fractal::architecture_hash_of(arch) != fractal::feature_set_hash_of(arch));
}

TEST(net_file_the_hand_kept_versions_cannot_go_stale) {
  // RECORDED FROM THIS IMPLEMENTATION (3 December 2026), not worked out: the two hand-kept
  // versions, the hashes, and what tests/test_features.cpp ("the rows of the random games"),
  // tests/test_relations.cpp ("the totals on the random games") and tests/test_eval.cpp
  // ("the scores of the position set") pin, worked again here by the same rules. If those
  // move while the hashes do not, a version is stale: the test says which to bump. When the
  // hashes move, every net written before is refused: record this pin again, on purpose,
  // with the reason in the gate report.
  constexpr std::int64_t kPinnedReading = 1;
  constexpr std::int64_t kPinnedPipeline = 1;
  const std::string pinned_architecture = "b6041c4d7b3390af952ff510dc9e7916";
  const std::string pinned_gen1 = "4f786284c27c408282d251023f6d91cc";
  const std::string pinned_all = "ed66554862c46622447dbef34aadc4e1";
  constexpr std::uint64_t kPinnedFactRows = 128716736352702987ull;
  constexpr std::uint64_t kPinnedRelationTotals = 7774459719347857020ull;

  // test_features' pin: every fact's outcome, full row and compact row, in both views.
  Fnv rows;
  // test_relations' pin: every fact in output order, as its sixteen-value key.
  Fnv totals;
  fractal::RelationScratch scratch;
  std::vector<fractal::RelationFact> facts;
  for (const Played& game : games()) {
    for (const GameState& s : game.turn_starts) {
      fractal::relation_facts(s, facts, scratch);
      totals.feed(static_cast<long long>(facts.size()));
      for (const fractal::RelationFact& x : facts) {
        for (const int v : {x.attacker.code(), int{x.attacker_square}, int{x.attacker_timeline}, int{x.attacker_half_turn},
                            x.attacker_on_copy ? 1 : 0, x.victim.code(), int{x.victim_square}, int{x.victim_timeline},
                            int{x.victim_half_turn}, x.victim_on_copy ? 1 : 0, x.victim_on_head ? 1 : 0,
                            x.en_passant ? 1 : 0, int{x.dl}, int{x.dt}, x.passed ? 1 : 0, 0}) {
          totals.feed(v);
        }
      }
      const int height = s.multiverse().board_size().height;
      for (const Colour v : {Colour::White, Colour::Black}) {
        rows.feed(static_cast<long long>(facts.size()));
        for (const fractal::RelationFact& x : facts) {
          const fractal::RelationRow r = fractal::relation_row(x, v, height);
          rows.feed(static_cast<long long>(r.outcome));
          rows.feed(r.full);
          rows.feed(r.live);
        }
      }
    }
  }
  std::array<std::uint64_t, 3> eval{};
  {
    std::size_t positions = 0;
    eval[0] = eval_pin_of(boot(), positions);
    eval[1] = eval_pin_of(net1(), positions);
    eval[2] = eval_pin_of(net2(), positions);
  }
  const std::string architecture = fractal::hex(fractal::net_hashes(kAll).architecture);
  const std::string gen1 = fractal::hex(fractal::net_hashes(kGen1).feature_set);
  const std::string all = fractal::hex(fractal::net_hashes(kAll).feature_set);

  const bool architecture_moved = architecture != pinned_architecture;
  const bool feature_set_moved = gen1 != pinned_gen1 || all != pinned_all;
  const bool reading_moved = rows.h != kPinnedFactRows || totals.h != kPinnedRelationTotals;
  const bool evaluation_moved = eval != kEvalPins;
  const std::string now = " (now: architecture " + architecture + ", gen-1 feature set " + gen1 + ", all-kinds " + all +
                          ", fact rows " + std::to_string(rows.h) + ", relation totals " + std::to_string(totals.h) +
                          ", evaluation " + std::to_string(eval[0]) + " " + std::to_string(eval[1]) + " " +
                          std::to_string(eval[2]) + ")";
  if (reading_moved && !feature_set_moved) {
    t5d_test::record_failure(__FILE__, __LINE__,
                             "the relation reading moved and the feature-set hashes did not: bump fractal::kReadingVersion "
                             "(include/fractal/net_file.hpp), then record this pin again" + now);
  }
  if (evaluation_moved && !reading_moved && !architecture_moved && !feature_set_moved) {
    t5d_test::record_failure(__FILE__, __LINE__,
                             "the evaluation's pins moved and neither hash did: if the pipeline's arithmetic changed, bump "
                             "fractal::kPipelineVersion (include/fractal/net_file.hpp); if only the test nets or the position "
                             "set changed, record this pin again" + now);
  }
  if (architecture_moved || feature_set_moved) {
    t5d_test::record_failure(__FILE__, __LINE__,
                             "the hashes are not those pinned, so every net file written before is refused: record this pin "
                             "again, on purpose, with the reason in the gate report" + now);
  }
  CHECK_EQ(fractal::kReadingVersion, kPinnedReading);
  CHECK_EQ(fractal::kPipelineVersion, kPinnedPipeline);
}

// ==== 8. pins ======================================================================================

TEST(net_file_pin_the_bootstrap_files) {
  // The bootstrap net as fractal-net bootstrap writes it, gen 1 and all twelve kinds: size
  // and checksum. RECORDED FROM THIS IMPLEMENTATION (3 December 2026), not worked out. They
  // are the same on every platform: every number is written byte by byte, little-endian,
  // from fixed-width integers; the hashes are MD5 over the same byte encoding of integers
  // the engine computes; the bootstrap net is integer constants and the provenance a fixed
  // ASCII text. A change that moves them changes the file; record them again only on purpose.
  const Bytes g = fractal::write_net_file(boot(), kGen1, fractal::bootstrap_provenance());
  const Bytes a = fractal::write_net_file(boot(), kAll, fractal::bootstrap_provenance());
  CHECK_EQ(g.size(), std::size_t{3402209});
  CHECK_EQ(a.size(), std::size_t{10299617});
  CHECK_EQ(fractal::hex(checksum_here(g)), std::string("3e01963b5118f00e75397b8d8b3a2842"));
  CHECK_EQ(fractal::hex(checksum_here(a)), std::string("62cc606252d3a3595b3c93cd1aa52e5a"));
}

// ==== 9. what fractal-net calls ======================================================================

TEST(net_file_inspection_shows_the_header_and_the_verdict) {
  const fractal::NetFileInspection ok = fractal::inspect_net_file(good());
  CHECK(ok.accepted);
  CHECK(ok.has_header);
  CHECK(ok.mask_valid);
  CHECK_EQ(ok.size, std::uint64_t{good().size()});
  CHECK(ok.expected == fractal::net_hashes(kGen1));
  CHECK_EQ(ok.expected_piece_rows, std::uint32_t{1152});
  CHECK_EQ(ok.expected_relation_rows, std::uint32_t{18072});
  CHECK(ok.checksum_computed);
  CHECK(ok.computed_checksum == ok.header.checksum);
  CHECK_EQ(ok.provenance, good_provenance());

  Bytes changed = good();
  changed[good_layout().relation + 77] ^= 0x10;
  const fractal::NetFileInspection bad = fractal::inspect_net_file(changed);
  CHECK(!bad.accepted);
  CHECK(bad.reason.find("wrong checksum") != std::string::npos);
  CHECK(bad.computed_checksum != bad.header.checksum);

  const fractal::NetFileInspection shortened = fractal::inspect_net_file(Bytes(good().begin(), good().begin() + 40));
  CHECK(!shortened.has_header);
  CHECK(!shortened.accepted);
  CHECK(shortened.reason.find("truncated") != std::string::npos);

  Bytes masked = good();
  put_le(masked, 44, 4, 0);
  const fractal::NetFileInspection nomask = fractal::inspect_net_file(masked);
  CHECK(nomask.has_header);
  CHECK(!nomask.mask_valid);
  CHECK(nomask.reason.find("kind mask") != std::string::npos);

  // A 4 GB provenance claimed: shown neither as text nor checksummed, and nothing allocated for it.
  Bytes longprov = good();
  put_le(longprov, 73, 4, 0xFFFFFFFFu);
  (void)fractal::net_hashes(kGen1);
  (void)fractal::net_hashes(kAll);
  fractal::NetFileInspection lp;
  {
    AllocationWatch watch;
    lp = fractal::inspect_net_file(longprov);
    CHECK(watch.stayed_small());
  }
  CHECK(!lp.checksum_computed);
  CHECK(!lp.provenance_shown);
  CHECK(lp.reason.find("provenance too long") != std::string::npos);
}

TEST(net_file_the_tool_s_provenance_texts) {
  const std::string b = fractal::bootstrap_provenance();
  const std::string t = fractal::test_net_provenance(12345);
  CHECK_EQ(fractal::utf8_error_offset(b), b.size());
  CHECK_EQ(fractal::utf8_error_offset(t), t.size());
  CHECK(b.size() <= fractal::kMaxProvenanceBytes);
  CHECK(b.find("bootstrap") != std::string::npos);
  CHECK(t.find("seed 12345") != std::string::npos);
  CHECK(t.find("never for play") != std::string::npos);
  CHECK_EQ(fractal::kind_letters(kGen1), std::string("P N B R Q K"));
  CHECK_EQ(fractal::kind_letters(kAll).size(), std::size_t{23});
}
