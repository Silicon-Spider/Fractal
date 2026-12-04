// Fractal - src/net_file.cpp
//
// The net file of include/fractal/net_file.hpp (docs/SPEC.md 7.2, 7.3, 8, 8.1, 10; NL5):
// the rows a kind mask holds, the two hashes, writing, reading with every refusal, and
// what fractal-net info shows. The format is written out byte by byte in the header.
//
// New code written for Fractal, from the spec's text and the format in the header. It
// uses the copied rules engine only through its public headers: the piece kinds and their
// letters (t5d/types.hpp) and t5d::Md5 (t5d/md5.hpp, RFC 1321), the digest of the checksum
// and of both hashes. No floating point. Every number is put into and taken from the bytes
// one byte at a time, little-endian, with unsigned shifts; a signed value crosses as its
// two's-complement bit pattern through an explicit conversion (defined since C++20). No
// struct is copied to or from the bytes, so a file and its hashes are the same on every
// platform. No value read from a file sizes an allocation or indexes anything before it is
// checked: the counts must be the mask's, the provenance length at most 65,536 and the
// total length the one the fields imply, before the provenance or a table is touched.

#include "fractal/net_file.hpp"

#include <algorithm>
#include <fstream>
#include <ios>
#include <map>
#include <mutex>
#include <utility>

#include "fractal/features.hpp"
#include "t5d/md5.hpp"

namespace fractal {

namespace {

constexpr std::size_t kAcc = static_cast<std::size_t>(kAccumulatorWidth);
constexpr std::size_t kStacksZ = static_cast<std::size_t>(kStacks);
constexpr std::size_t kRelZ = static_cast<std::size_t>(kRelationWidth);
constexpr std::size_t kDigestBytes = 16;

/// The shifts in the header's order, their names and their largest values (net.hpp).
constexpr std::array<const char*, 8> kShiftNames = {"piece", "embedding", "relation", "placement",
                                                    "hidden1", "hidden2", "output", "role"};
constexpr std::array<int, 8> kShiftLimits = {kMaxShift16, kMaxShift32, kMaxShift16, kMaxShift16,
                                             kMaxShift32, kMaxShift32, kMaxShift32, kMaxShift32};

std::string num(std::uint64_t v) { return std::to_string(v); }
std::string num(std::int64_t v) { return std::to_string(v); }

std::string hex_mask(KindMask m) {
  constexpr char kDigits[] = "0123456789abcdef";
  std::string out = "0x";
  bool started = false;
  for (int shift = 28; shift >= 0; shift -= 4) {
    const auto d = static_cast<std::size_t>((m >> shift) & 0xFu);
    if (d != 0 || started || shift <= 8) {
      out.push_back(kDigits[d]);
      started = true;
    }
  }
  return out;
}

[[noreturn]] void refuse(const std::string& reason) { throw NetFileRefused(reason); }

void require_valid(KindMask mask, const char* who) {
  if (!valid_kind_mask(mask)) {
    throw std::invalid_argument(std::string("net file: ") + who + ": a kind mask of " + hex_mask(mask) +
                                (mask == 0 ? ", which holds no kind" : ", which names a kind past the twelve"));
  }
}

// ---- bytes, little-endian, one at a time ----------------------------------------------

class Out {
 public:
  explicit Out(std::vector<std::uint8_t>& bytes) : b_(bytes) {}
  void u8(std::uint8_t v) { b_.push_back(v); }
  void u16(std::uint16_t v) {
    u8(static_cast<std::uint8_t>(v & 0xFFu));
    u8(static_cast<std::uint8_t>(v >> 8));
  }
  void u32(std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) u8(static_cast<std::uint8_t>((v >> (8 * i)) & 0xFFu));
  }
  void u64(std::uint64_t v) {
    for (unsigned i = 0; i < 8; ++i) u8(static_cast<std::uint8_t>((v >> (8 * i)) & 0xFFu));
  }
  void i32(std::int32_t v) { u32(static_cast<std::uint32_t>(v)); }

 private:
  std::vector<std::uint8_t>& b_;
};

class In {
 public:
  In(std::span<const std::uint8_t> bytes, std::size_t at) : b_(bytes), at_(at) {}
  std::uint8_t u8() {
    need(1);
    return b_[at_++];
  }
  std::uint16_t u16() {
    need(2);
    const auto v = static_cast<std::uint16_t>(static_cast<unsigned>(b_[at_]) | (static_cast<unsigned>(b_[at_ + 1]) << 8));
    at_ += 2;
    return v;
  }
  std::uint32_t u32() {
    need(4);
    std::uint32_t v = 0;
    for (std::size_t i = 0; i < 4; ++i) v |= static_cast<std::uint32_t>(b_[at_ + i]) << (8 * i);
    at_ += 4;
    return v;
  }
  std::uint64_t u64() {
    need(8);
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < 8; ++i) v |= static_cast<std::uint64_t>(b_[at_ + i]) << (8 * i);
    at_ += 8;
    return v;
  }
  std::int32_t i32() { return static_cast<std::int32_t>(u32()); }
  std::size_t at() const noexcept { return at_; }

 private:
  void need(std::size_t n) const {
    if (n > b_.size() - at_) throw std::logic_error("net file: a read past the end of the bytes");
  }
  std::span<const std::uint8_t> b_;
  std::size_t at_;
};

// One table element into the bytes and out of them, by its type.
void put(Out& o, std::int8_t v) { o.u8(static_cast<std::uint8_t>(v)); }
void put(Out& o, std::int16_t v) { o.u16(static_cast<std::uint16_t>(v)); }
void put(Out& o, std::int32_t v) { o.i32(v); }
void get(In& in, std::int8_t& v) { v = static_cast<std::int8_t>(in.u8()); }
void get(In& in, std::int16_t& v) { v = static_cast<std::int16_t>(in.u16()); }
void get(In& in, std::int32_t& v) { v = in.i32(); }

// Every value of the payload in file order (the header comment's sections 1 to 11), `f`
// called on each: one routine for writing and reading, so the two cannot disagree on the
// order. `pieces` and `relations` are the rows held, ascending.
template <class Params, class F>
void each_payload_value(Params& p, const std::vector<std::int32_t>& pieces, const std::vector<std::int32_t>& relations,
                        F&& f) {
  for (const std::int32_t row : pieces) {
    const std::size_t base = static_cast<std::size_t>(row) * kAcc;
    for (std::size_t c = 0; c < kAcc; ++c) f(p.piece[base + c]);
  }
  for (auto& v : p.piece_bias) f(v);
  for (const std::int32_t row : pieces) {
    const std::size_t base = static_cast<std::size_t>(row) * kStacksZ;
    for (std::size_t s = 0; s < kStacksZ; ++s) f(p.material[base + s]);
  }
  for (auto& v : p.embedding) f(v);
  for (auto& v : p.embedding_bias) f(v);
  for (const std::int32_t row : relations) {
    const std::size_t base = static_cast<std::size_t>(row) * kRelZ;
    for (std::size_t c = 0; c < kRelZ; ++c) f(p.relation[base + c]);
  }
  for (auto& v : p.relation_bias) f(v);
  for (auto& v : p.placement) f(v);
  for (auto& v : p.placement_bias) f(v);
  for (auto& h : p.heads) {
    for (auto& v : h.w1) f(v);
    for (auto& v : h.b1) f(v);
    for (auto& v : h.w2) f(v);
    for (auto& v : h.b2) f(v);
    for (auto& v : h.w3) f(v);
    f(h.b3);
  }
  for (auto& stack : p.role_weights) {
    for (auto& v : stack) f(v);
  }
}

void put_header(Out& o, const NetFileHeader& h) {
  for (const std::uint8_t b : h.magic) o.u8(b);
  o.u32(h.version);
  for (const std::uint8_t b : h.architecture_hash) o.u8(b);
  for (const std::uint8_t b : h.feature_set_hash) o.u8(b);
  o.u32(h.kind_mask);
  o.u32(h.piece_rows);
  o.u32(h.relation_rows);
  for (const std::uint8_t s : h.shifts) o.u8(s);
  o.i32(h.score_scale);
  for (const std::uint8_t c : h.stack_map) o.u8(c);
  o.u32(h.provenance_bytes);
  o.u64(h.total_bytes);
  for (const std::uint8_t b : h.checksum) o.u8(b);
}

std::array<std::uint8_t, 8> shift_bytes(const Shifts& s) {
  // A validated net's shifts are 0..31 (refusals).
  return {static_cast<std::uint8_t>(s.piece),   static_cast<std::uint8_t>(s.embedding),
          static_cast<std::uint8_t>(s.relation), static_cast<std::uint8_t>(s.placement),
          static_cast<std::uint8_t>(s.hidden1), static_cast<std::uint8_t>(s.hidden2),
          static_cast<std::uint8_t>(s.output),  static_cast<std::uint8_t>(s.role)};
}

Shifts shifts_of(const NetFileHeader& h) {
  Shifts s;
  s.piece = h.shifts[0];
  s.embedding = h.shifts[1];
  s.relation = h.shifts[2];
  s.placement = h.shifts[3];
  s.hidden1 = h.shifts[4];
  s.hidden2 = h.shifts[5];
  s.output = h.shifts[6];
  s.role = h.shifts[7];
  return s;
}

// The magic for a message: printable ASCII as it is, the rest as \xNN.
std::string shown_magic(const std::array<std::uint8_t, 8>& m) {
  constexpr char kDigits[] = "0123456789abcdef";
  std::string out;
  for (const std::uint8_t b : m) {
    if (b >= 0x20 && b < 0x7F && b != '\\') {
      out.push_back(static_cast<char>(b));
    } else {
      out += "\\x";
      out.push_back(kDigits[b >> 4]);
      out.push_back(kDigits[b & 0xFu]);
    }
  }
  return out;
}

// ---- the hashes -----------------------------------------------------------------------

void put_text(Out& o, std::string_view s) {
  o.u32(static_cast<std::uint32_t>(s.size()));
  for (const char c : s) o.u8(static_cast<std::uint8_t>(c));
}

Digest description_hash(std::string_view domain, const Description& d) {
  std::vector<std::uint8_t> bytes;
  Out o(bytes);
  put_text(o, domain);
  o.u32(static_cast<std::uint32_t>(d.size()));
  for (const DescribedItem& item : d) {
    put_text(o, item.name);
    o.u32(static_cast<std::uint32_t>(item.values.size()));
    for (const std::int64_t v : item.values) o.u64(static_cast<std::uint64_t>(v));
  }
  t5d::Md5 md5;
  md5.update(bytes.data(), bytes.size());
  return md5.finish();
}

template <class T>
constexpr std::int64_t width_of() {
  return static_cast<std::int64_t>(sizeof(T));
}

}  // namespace

// ==== B. Kind masks and the rows they hold ===========================================

std::string kind_letters(KindMask mask) {
  std::string out;
  for (int k = 0; k < t5d::kPieceKindCount; ++k) {
    const auto kind = static_cast<t5d::PieceKind>(k);
    if (!holds_kind(mask, kind)) continue;
    if (!out.empty()) out.push_back(' ');
    out.push_back(t5d::letter_of(kind));
  }
  return out;
}

t5d::PieceKind piece_row_kind(int row) noexcept {
  if (row < kPieceKindRows) return static_cast<t5d::PieceKind>(row / (2 * 64));
  return kUnmovedRowKinds[static_cast<std::size_t>((row - kPieceKindRows) / (2 * 64))];
}

std::vector<std::int32_t> held_piece_rows(KindMask mask) {
  require_valid(mask, "held_piece_rows");
  std::vector<std::int32_t> out;
  for (int row = 0; row < kPieceRows; ++row) {
    if (holds_kind(mask, piece_row_kind(row))) out.push_back(row);
  }
  return out;
}

std::vector<std::int32_t> held_relation_rows(KindMask mask) {
  require_valid(mask, "held_relation_rows");
  const LiveRowMap& map = live_row_map();
  if (map.live_count() != kLiveRelationRows) {
    throw std::logic_error("net file: the live-row map has " + std::to_string(map.live_count()) + " rows, the net " +
                           std::to_string(kLiveRelationRows));
  }
  std::vector<std::int32_t> out;
  for (int live = 0; live < map.live_count(); ++live) {
    const RelationRowParts parts = relation_row_parts(map.full_row(live));
    if (holds_kind(mask, parts.attacker) && holds_kind(mask, parts.victim)) out.push_back(live);
  }
  return out;
}

std::uint64_t net_payload_bytes(KindMask mask) {
  return net_payload_bytes(held_piece_rows(mask).size(), held_relation_rows(mask).size());
}

// ==== C. The hashes ====================================================================

std::string hex(const Digest& d) { return t5d::Md5::hex(d); }

Description architecture_description() {
  Description d;
  const auto add = [&d](const char* name, std::vector<std::int64_t> values) { d.push_back({name, std::move(values)}); };
  add("pipeline version", {kPipelineVersion});
  add("output stacks", {kStacks});
  add("piece rows", {kPieceRows});
  add("accumulator width", {kAccumulatorWidth});
  add("embedding width", {kEmbeddingWidth});
  add("relation width", {kRelationWidth});
  add("relation rows", {kLiveRelationRows});
  add("placement features", {kPlacementFeatures});
  add("placement width", {kPlacementWidth});
  {
    std::vector<std::int64_t> groups;
    for (const int v : kPlacementGroupOffsets) groups.push_back(v);
    for (const int v : kPlacementGroupSizes) groups.push_back(v);
    add("placement groups: offsets, then sizes", std::move(groups));
  }
  add("board vector width", {kBoardVectorWidth});
  add("head roles", {kHeadRoles});
  add("pooled block of mandatory, optional, opponent, inactive",
      {pool_index(HeadRole::Mandatory), pool_index(HeadRole::Optional), pool_index(HeadRole::Opponent),
       pool_index(HeadRole::Inactive)});
  {
    std::vector<std::int64_t> offsets;
    for (int pool = 0; pool < kHeadRoles; ++pool) {
      offsets.push_back(pooled_sum_offset(pool));
      offsets.push_back(pooled_max_offset(pool));
    }
    offsets.push_back(kPastOffsetNear);
    offsets.push_back(kPastOffsetFar);
    offsets.push_back(kPooledWidth);
    add("pooled offsets: each role's sum and max, near, far, width", std::move(offsets));
  }
  add("head inputs", {kHeadInputs});
  {
    std::vector<std::int64_t> maxima;
    for (int i = 0; i < kHeadInputs; ++i) maxima.push_back(head_input_max(i));
    add("head input maxima", std::move(maxima));
  }
  add("hidden widths", {kHidden1, kHidden2});
  add("activation max", {kActivationMax});
  add("8-bit weight max", {kWeight8Max});
  add("relation bound", {kRelationBound});
  add("pooled sum cap", {kPooledSumCap});
  add("score scale", {kScoreScale});
  add("score clamp", {kScoreClamp});
  {
    std::vector<std::int64_t> limits;
    for (const int v : kShiftLimits) limits.push_back(v);
    add("shift limits: piece, embedding, relation, placement, hidden1, hidden2, output, role", std::move(limits));
  }
  add("largest multiverse in head boards", {kMaxHeadBoards});
  {
    std::vector<std::int64_t> classes;
    for (int n = 1; n <= 17; ++n) classes.push_back(count_class(n));
    add("count classes of 1 to 17 active timelines", std::move(classes));
  }
  add("element bytes in payload order",
      {width_of<decltype(NetParams::piece)::value_type>(), width_of<decltype(NetParams::piece_bias)::value_type>(),
       width_of<decltype(NetParams::material)::value_type>(), width_of<decltype(NetParams::embedding)::value_type>(),
       width_of<decltype(NetParams::embedding_bias)::value_type>(),
       width_of<decltype(NetParams::relation)::value_type>(),
       width_of<decltype(NetParams::relation_bias)::value_type>(),
       width_of<decltype(NetParams::placement)::value_type>(),
       width_of<decltype(NetParams::placement_bias)::value_type>(), width_of<decltype(HeadWeights::w1)::value_type>(),
       width_of<decltype(HeadWeights::b1)::value_type>(), width_of<decltype(HeadWeights::w2)::value_type>(),
       width_of<decltype(HeadWeights::b2)::value_type>(), width_of<decltype(HeadWeights::w3)::value_type>(),
       width_of<decltype(HeadWeights::b3)>(), width_of<decltype(NetParams::role_weights)::value_type::value_type>()});
  return d;
}

Description feature_set_description(KindMask mask) {
  require_valid(mask, "feature_set_description");
  Description d;
  const auto add = [&d](const char* name, std::vector<std::int64_t> values) { d.push_back({name, std::move(values)}); };
  add("reading version", {kReadingVersion});
  add("kinds held", {static_cast<std::int64_t>(mask)});
  {
    std::vector<std::int64_t> letters;
    for (int k = 0; k < t5d::kPieceKindCount; ++k) letters.push_back(t5d::letter_of(static_cast<t5d::PieceKind>(k)));
    add("kind letters in the engine's order", std::move(letters));
  }
  {
    std::vector<std::int64_t> layout;
    for (int k = 0; k < t5d::kPieceKindCount; ++k) {
      const auto kind = static_cast<t5d::PieceKind>(k);
      if (!holds_kind(mask, kind)) continue;
      for (const Side side : {Side::Own, Side::Enemy}) {
        for (int sq = 0; sq < 64; ++sq) {
          layout.push_back(piece_row(kind, side, sq));
          layout.push_back(unmoved_row(kind, side, sq));
        }
      }
    }
    add("piece rows of the kinds held: kind row and unmoved row, by kind, side and square", std::move(layout));
  }
  {
    std::vector<std::int64_t> order;
    for (const t5d::PieceKind k : kUnmovedRowKinds) order.push_back(t5d::index_of(k));
    add("unmoved kinds", std::move(order));
  }
  {
    std::vector<std::int64_t> slots;
    for (int c = 0; c < kDisplacementClasses; ++c) {
      for (int sq = 0; sq < 64; ++sq) slots.push_back(relation_slot(static_cast<Displacement>(c), sq));
    }
    add("relation slots by class and view square", std::move(slots));
  }
  {
    const LiveRowMap& map = live_row_map();
    std::vector<std::int64_t> rows;
    for (const std::int32_t live : held_relation_rows(mask)) rows.push_back(map.full_row(live));
    add("full rows of the live rows held, in compact order", std::move(rows));
  }
  {
    std::vector<std::int64_t> classes;
    for (int dl = -4; dl <= 4; ++dl) {
      for (int dt = -4; dt <= 4; ++dt) classes.push_back(class_index(displacement_class(dl, dt)));
    }
    add("displacement classes of dl, dt in -4..4", std::move(classes));
  }
  {
    std::vector<std::int64_t> buckets;
    for (int d2 = -3; d2 <= 12; ++d2) buckets.push_back(static_cast<int>(present_delta(d2, 0)));
    add("delta-t buckets of half-turn differences -3..12", std::move(buckets));
  }
  {
    std::vector<std::int64_t> distances;
    for (const bool even : {false, true}) {
      for (int p = -6; p <= 6; ++p) distances.push_back(static_cast<int>(centre_distance(p, even)));
    }
    add("centre distances of positions -6..6, odd then even starts", std::move(distances));
  }
  return d;
}

Digest architecture_hash_of(const Description& d) { return description_hash("fractal net architecture", d); }
Digest feature_set_hash_of(const Description& d) { return description_hash("fractal feature set", d); }

NetHashes net_hashes(KindMask mask) {
  require_valid(mask, "net_hashes");
  static std::mutex lock;
  static std::map<KindMask, NetHashes> known;
  {
    const std::lock_guard<std::mutex> guard(lock);
    const auto it = known.find(mask);
    if (it != known.end()) return it->second;
  }
  NetHashes h;
  h.architecture = architecture_hash_of(architecture_description());
  h.feature_set = feature_set_hash_of(feature_set_description(mask));
  const std::lock_guard<std::mutex> guard(lock);
  known.emplace(mask, h);
  return h;
}

// ==== D. Writing and reading ===========================================================

std::size_t utf8_error_offset(std::string_view text) noexcept {
  const std::size_t n = text.size();
  std::size_t i = 0;
  while (i < n) {
    const auto b0 = static_cast<std::uint8_t>(text[i]);
    if (b0 < 0x80) {
      ++i;
      continue;
    }
    // RFC 3629, section 4: the second byte's range depends on the first.
    std::size_t len = 0;
    std::uint8_t lo = 0x80;
    std::uint8_t hi = 0xBF;
    if (b0 >= 0xC2 && b0 <= 0xDF) {
      len = 2;
    } else if (b0 == 0xE0) {
      len = 3;
      lo = 0xA0;
    } else if ((b0 >= 0xE1 && b0 <= 0xEC) || b0 == 0xEE || b0 == 0xEF) {
      len = 3;
    } else if (b0 == 0xED) {
      len = 3;
      hi = 0x9F;
    } else if (b0 == 0xF0) {
      len = 4;
      lo = 0x90;
    } else if (b0 >= 0xF1 && b0 <= 0xF3) {
      len = 4;
    } else if (b0 == 0xF4) {
      len = 4;
      hi = 0x8F;
    } else {
      return i;
    }
    if (n - i < len) return i;
    const auto b1 = static_cast<std::uint8_t>(text[i + 1]);
    if (b1 < lo || b1 > hi) return i;
    for (std::size_t k = 2; k < len; ++k) {
      const auto b = static_cast<std::uint8_t>(text[i + k]);
      if (b < 0x80 || b > 0xBF) return i;
    }
    i += len;
  }
  return n;
}

std::vector<std::uint8_t> write_net_file(const Net& net, KindMask mask, std::string_view provenance) {
  if (!net.validated()) throw std::invalid_argument("net file: the net has not passed validation");
  require_valid(mask, "write_net_file");
  if (provenance.size() > kMaxProvenanceBytes) {
    throw std::invalid_argument("net file: provenance of " + num(std::uint64_t{provenance.size()}) +
                                " bytes, past the " + num(std::uint64_t{kMaxProvenanceBytes}) + " allowed");
  }
  if (const std::size_t bad = utf8_error_offset(provenance); bad != provenance.size()) {
    throw std::invalid_argument("net file: provenance that is not UTF-8, at its byte " + num(std::uint64_t{bad}));
  }
  const NetParams& p = net.params();
  const std::vector<std::int32_t> pieces = held_piece_rows(mask);
  const std::vector<std::int32_t> relations = held_relation_rows(mask);

  // Every row the mask leaves out must be zero (7.2, "the rest stay empty").
  std::vector<bool> piece_held(static_cast<std::size_t>(kPieceRows), false);
  for (const std::int32_t row : pieces) piece_held[static_cast<std::size_t>(row)] = true;
  for (std::size_t row = 0; row < piece_held.size(); ++row) {
    if (piece_held[row]) continue;
    const auto* w = p.piece.data() + row * kAcc;
    const auto* m = p.material.data() + row * kStacksZ;
    if (std::any_of(w, w + kAcc, [](std::int16_t v) { return v != 0; }) ||
        std::any_of(m, m + kStacksZ, [](std::int16_t v) { return v != 0; })) {
      const int r = static_cast<int>(row);
      throw std::invalid_argument("net file: piece row " + std::to_string(r) + " (" +
                                  (r < kPieceKindRows ? "a kind row" : "an unmoved row") + " of kind " +
                                  std::string(1, t5d::letter_of(piece_row_kind(r))) +
                                  ") has a non-zero weight, and a file of kinds " + kind_letters(mask) +
                                  " leaves it out");
    }
  }
  std::vector<bool> relation_held(static_cast<std::size_t>(kLiveRelationRows), false);
  for (const std::int32_t row : relations) relation_held[static_cast<std::size_t>(row)] = true;
  for (std::size_t row = 0; row < relation_held.size(); ++row) {
    if (relation_held[row]) continue;
    const auto* w = p.relation.data() + row * kRelZ;
    if (std::any_of(w, w + kRelZ, [](std::int8_t v) { return v != 0; })) {
      const RelationRowParts parts = relation_row_parts(live_row_map().full_row(static_cast<int>(row)));
      throw std::invalid_argument("net file: relation row " + std::to_string(row) + " (" +
                                  std::string(1, t5d::letter_of(parts.attacker)) + " on " +
                                  std::string(1, t5d::letter_of(parts.victim)) +
                                  ") has a non-zero weight, and a file of kinds " + kind_letters(mask) +
                                  " leaves it out");
    }
  }

  NetFileHeader h;
  h.magic = kNetFileMagic;
  h.version = kNetFileVersion;
  const NetHashes hashes = net_hashes(mask);
  h.architecture_hash = hashes.architecture;
  h.feature_set_hash = hashes.feature_set;
  h.kind_mask = mask;
  h.piece_rows = static_cast<std::uint32_t>(pieces.size());
  h.relation_rows = static_cast<std::uint32_t>(relations.size());
  h.shifts = shift_bytes(p.shifts);
  h.score_scale = p.score_scale;
  h.stack_map = p.stack_map;
  h.provenance_bytes = static_cast<std::uint32_t>(provenance.size());
  h.total_bytes = kNetFileHeaderBytes + provenance.size() + net_payload_bytes(pieces.size(), relations.size());

  std::vector<std::uint8_t> bytes;
  bytes.reserve(static_cast<std::size_t>(h.total_bytes));
  Out o(bytes);
  put_header(o, h);  // the checksum is filled in below
  for (const char c : provenance) o.u8(static_cast<std::uint8_t>(c));
  each_payload_value(p, pieces, relations, [&o](const auto& v) { put(o, v); });
  if (bytes.size() != h.total_bytes) {
    throw std::logic_error("net file: wrote " + num(std::uint64_t{bytes.size()}) + " bytes, not the " +
                           num(h.total_bytes) + " the header gives");
  }
  const Digest sum = net_file_checksum(bytes, provenance.size());
  for (std::size_t i = 0; i < kDigestBytes; ++i) bytes[kNetFileChecksumOffset + i] = sum[i];
  return bytes;
}

NetFileHeader parse_net_file_header(std::span<const std::uint8_t> bytes) {
  if (bytes.size() < kNetFileHeaderBytes) {
    refuse("truncated: the file is " + num(std::uint64_t{bytes.size()}) + " bytes, shorter than its " +
           num(std::uint64_t{kNetFileHeaderBytes}) + "-byte header");
  }
  In in(bytes, 0);
  NetFileHeader h;
  for (std::uint8_t& b : h.magic) b = in.u8();
  h.version = in.u32();
  for (std::uint8_t& b : h.architecture_hash) b = in.u8();
  for (std::uint8_t& b : h.feature_set_hash) b = in.u8();
  h.kind_mask = in.u32();
  h.piece_rows = in.u32();
  h.relation_rows = in.u32();
  for (std::uint8_t& s : h.shifts) s = in.u8();
  h.score_scale = in.i32();
  for (std::uint8_t& c : h.stack_map) c = in.u8();
  h.provenance_bytes = in.u32();
  h.total_bytes = in.u64();
  for (std::uint8_t& b : h.checksum) b = in.u8();
  return h;
}

Digest net_file_checksum(std::span<const std::uint8_t> bytes, std::size_t provenance_bytes) {
  if (provenance_bytes > kMaxProvenanceBytes || bytes.size() < kNetFileHeaderBytes + provenance_bytes) {
    throw std::invalid_argument("net file: a checksum of bytes that do not hold the header and provenance");
  }
  const std::size_t payload = kNetFileHeaderBytes + provenance_bytes;
  t5d::Md5 md5;
  md5.update(bytes.data(), kNetFileChecksumOffset);                    // the header before the checksum
  md5.update(bytes.data() + kNetFileHeaderBytes, provenance_bytes);    // the provenance
  md5.update(bytes.data() + payload, bytes.size() - payload);          // the payload
  return md5.finish();
}

NetFile read_net_file(std::span<const std::uint8_t> bytes) {
  const NetFileHeader h = parse_net_file_header(bytes);
  if (h.magic != kNetFileMagic) {
    refuse("not a Fractal net file: its magic is \"" + shown_magic(h.magic) + "\", not \"FRACTNET\"");
  }
  if (h.version != kNetFileVersion) {
    refuse("an unknown format version, " + num(std::uint64_t{h.version}) + ": this engine reads version " +
           num(std::uint64_t{kNetFileVersion}));
  }
  const Digest architecture = net_hashes(kAllKindsMask).architecture;
  if (h.architecture_hash != architecture) {
    refuse("the architecture hash " + hex(h.architecture_hash) + " is not this engine's, " + hex(architecture));
  }
  if (!valid_kind_mask(h.kind_mask)) {
    refuse("a kind mask of " + hex_mask(h.kind_mask) +
           (h.kind_mask == 0 ? ", which holds no kind" : ", which names a kind past the twelve"));
  }
  const NetHashes want = net_hashes(h.kind_mask);
  if (h.feature_set_hash != want.feature_set) {
    refuse("the feature-set hash " + hex(h.feature_set_hash) + " is not this engine's for kinds " +
           kind_letters(h.kind_mask) + ", " + hex(want.feature_set));
  }
  const std::vector<std::int32_t> pieces = held_piece_rows(h.kind_mask);
  const std::vector<std::int32_t> relations = held_relation_rows(h.kind_mask);
  if (h.piece_rows != pieces.size() || h.relation_rows != relations.size()) {
    refuse("counts that do not follow from the kind mask: the header counts " + num(std::uint64_t{h.piece_rows}) +
           " piece rows and " + num(std::uint64_t{h.relation_rows}) + " relation rows, where kinds " +
           kind_letters(h.kind_mask) + " hold " + num(std::uint64_t{pieces.size()}) + " and " +
           num(std::uint64_t{relations.size()}));
  }
  for (std::size_t i = 0; i < h.shifts.size(); ++i) {
    if (h.shifts[i] > kShiftLimits[i]) {
      refuse(std::string("a shift out of range: the ") + kShiftNames[i] + " shift is " + num(std::uint64_t{h.shifts[i]}) +
             ", not 0.." + num(std::int64_t{kShiftLimits[i]}));
    }
  }
  if (h.score_scale != kScoreScale) {
    refuse("a score scale K of " + num(std::int64_t{h.score_scale}) + ", not " + num(std::int64_t{kScoreScale}));
  }
  for (std::size_t c = 0; c < h.stack_map.size(); ++c) {
    if (h.stack_map[c] >= kStacks) {
      refuse("a stack map entry out of range: count class " + num(std::uint64_t{c}) + " names stack " +
             num(std::uint64_t{h.stack_map[c]}) + ", not 0.." + num(std::int64_t{kStacks - 1}));
    }
  }
  if (h.provenance_bytes > kMaxProvenanceBytes) {
    refuse("provenance too long: " + num(std::uint64_t{h.provenance_bytes}) + " bytes, past the " +
           num(std::uint64_t{kMaxProvenanceBytes}) + " allowed");
  }
  const std::uint64_t implied =
      kNetFileHeaderBytes + h.provenance_bytes + net_payload_bytes(pieces.size(), relations.size());
  if (h.total_bytes != implied) {
    refuse("a total length of " + num(h.total_bytes) + " bytes, not the " + num(implied) + " its fields imply");
  }
  if (bytes.size() < implied) {
    refuse("truncated: the file is " + num(std::uint64_t{bytes.size()}) + " bytes of the " + num(implied) +
           " its header gives");
  }
  if (bytes.size() > implied) {
    refuse("bytes left over: the file is " + num(std::uint64_t{bytes.size()}) + " bytes, " +
           num(std::uint64_t{bytes.size() - implied}) + " past the " + num(implied) + " its header gives");
  }
  const Digest sum = net_file_checksum(bytes, h.provenance_bytes);
  if (sum != h.checksum) refuse("a wrong checksum: the header gives " + hex(h.checksum) + ", the bytes " + hex(sum));
  const std::string_view provenance(reinterpret_cast<const char*>(bytes.data() + kNetFileHeaderBytes), h.provenance_bytes);
  if (const std::size_t bad = utf8_error_offset(provenance); bad != provenance.size()) {
    refuse("provenance that is not UTF-8, at its byte " + num(std::uint64_t{bad}));
  }

  NetFile out;
  out.header = h;
  out.provenance.assign(provenance);
  NetParams& p = out.net.edit();
  p.shifts = shifts_of(h);
  p.score_scale = h.score_scale;
  p.stack_map = h.stack_map;
  In in(bytes, kNetFileHeaderBytes + h.provenance_bytes);
  each_payload_value(p, pieces, relations, [&in](auto& v) { get(in, v); });
  if (in.at() != bytes.size()) throw std::logic_error("net file: the payload was not read to its end");
  const std::vector<std::string> why = out.net.validate();
  if (!why.empty()) {
    refuse("the net fails validation: " + why.front() +
           (why.size() > 1 ? " (and " + num(std::uint64_t{why.size() - 1}) + " more)" : std::string()));
  }
  return out;
}

std::vector<std::uint8_t> load_net_file_bytes(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw std::runtime_error("net file: cannot open " + path.string());
  in.seekg(0, std::ios::end);
  const std::streamoff end = in.tellg();
  if (!in || end < 0) throw std::runtime_error("net file: cannot read " + path.string());
  const auto size = static_cast<std::uint64_t>(end);
  if (size > kMaxNetFileBytes) {
    refuse("the file is " + num(size) + " bytes, longer than any net file (" + num(kMaxNetFileBytes) + ")");
  }
  in.seekg(0, std::ios::beg);
  std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
  in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));
  if (static_cast<std::uint64_t>(in.gcount()) != size) throw std::runtime_error("net file: cannot read all of " + path.string());
  if (in.peek() != std::ifstream::traits_type::eof()) {
    throw std::runtime_error("net file: " + path.string() + " grew while it was read");
  }
  return bytes;
}

NetFile load_net_file(const std::filesystem::path& path) {
  const std::vector<std::uint8_t> bytes = load_net_file_bytes(path);
  return read_net_file(bytes);
}

void save_net_file(const std::filesystem::path& path, const Net& net, KindMask mask, std::string_view provenance) {
  const std::vector<std::uint8_t> bytes = write_net_file(net, mask, provenance);
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) throw std::runtime_error("net file: cannot create " + path.string());
  out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  out.close();
  if (!out) throw std::runtime_error("net file: cannot write " + path.string());
}

NetFileInspection inspect_net_file(std::span<const std::uint8_t> bytes) {
  NetFileInspection r;
  r.size = bytes.size();
  if (bytes.size() >= kNetFileHeaderBytes) {
    r.has_header = true;
    r.header = parse_net_file_header(bytes);
    r.mask_valid = valid_kind_mask(r.header.kind_mask);
    if (r.mask_valid) {
      r.expected = net_hashes(r.header.kind_mask);
      r.expected_piece_rows = static_cast<std::uint32_t>(held_piece_rows(r.header.kind_mask).size());
      r.expected_relation_rows = static_cast<std::uint32_t>(held_relation_rows(r.header.kind_mask).size());
    } else {
      r.expected.architecture = net_hashes(kAllKindsMask).architecture;
    }
    const std::uint32_t pb = r.header.provenance_bytes;
    if (pb <= kMaxProvenanceBytes && bytes.size() >= kNetFileHeaderBytes + pb) {
      r.checksum_computed = true;
      r.computed_checksum = net_file_checksum(bytes, pb);
      r.provenance_shown = true;
      r.provenance.assign(reinterpret_cast<const char*>(bytes.data() + kNetFileHeaderBytes), pb);
    }
  }
  try {
    (void)read_net_file(bytes);
    r.accepted = true;
  } catch (const NetFileRefused& e) {
    r.reason = e.reason();
  }
  return r;
}

std::string bootstrap_provenance() {
  return "Fractal bootstrap net (docs/SPEC.md 8.1): the material path alone, every other weight zero. Material "
         "columns pawn 100, knight 400, bishop 450, rook 350, queen 1,200, king 0 and the other six kinds 0, the same "
         "in every stack; role weights one over 1, 2, 3.5, 6.5 and 12 for mandatory, optional and opponent boards and a "
         "quarter of that for inactive ones, at shift 16. Trained on nothing: written by fractal-net from "
         "fractal::bootstrap_net().";
}

std::string test_net_provenance(std::uint64_t seed) {
  return "Fractal test net, seed " + std::to_string(seed) +
         " (docs/SPEC.md 12.1, NM14): seeded random weights of the full shape, for tests only, never for play. "
         "Written by fractal-net from fractal::test_net(" +
         std::to_string(seed) + ").";
}

}  // namespace fractal
