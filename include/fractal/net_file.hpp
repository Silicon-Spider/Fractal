// Fractal - include/fractal/net_file.hpp
//
// The net file (docs/SPEC.md 7.2, 7.3, 8, 8.1 and 10; NL5): a net written to bytes and read
// back, with a header that says what engine it was made for, and the two hashes that say it:
// the ARCHITECTURE hash and the FEATURE-SET hash. Step 5 of spec 14.2, its net-file part.
// The net in memory is fractal/net.hpp; the tool that writes and inspects files is
// tools/net/fractal_net.cpp (fractal-net).
//
// New code written for Fractal, from the spec's text. It calls the rules engine copied from
// Temporal-5D only through its public headers: the piece kinds (t5d/types.hpp) and the MD5
// digest of RFC 1321 (t5d/md5.hpp), which is the file's checksum and the hashes' digest. No
// floating point; every number is written and read one byte at a time, never by copying a
// struct, so a file is the same bytes on every platform. A file is untrusted input: no
// count or length read from it sizes an allocation or an index before it has been checked
// against what the format allows.
//
// WHAT A FILE HOLDS. A net in memory always has all twelve kinds' rows (net.hpp). A file
// holds the rows of the piece kinds its KIND MASK names, and a net read from it has every
// other row zero ("the rest stay empty", 7.2). A net is written with a mask only if every
// row the mask leaves out is zero; otherwise the writer refuses. The rows a mask holds:
//  - PIECE ROWS (7.2): a row is held when its kind is - for a kind row the kind it is of,
//    for an unmoved row the kind whose flag it is. Gen 1 (pawn to king) holds 1,152 of the
//    2,048; the brawn's unmoved rows are not among them.
//  - RELATION ROWS (7.3): a live row is held when its attacker's kind and its victim's kind
//    are both held. Gen 1 holds 18,072 of the 68,304, the live-row map's gen-1 subset.
//
// THE FILE, byte by byte. Every number is little-endian; a signed number is its two's-
// complement bit pattern. Offsets in bytes.
//
//   offset  size  field
//        0     8  MAGIC: the ASCII bytes F R A C T N E T.
//        8     4  FORMAT VERSION, unsigned: 1 (kNetFileVersion).
//       12    16  ARCHITECTURE HASH: an MD5 digest (below).
//       28    16  FEATURE-SET HASH: an MD5 digest, for the kinds held (below).
//       44     4  KIND MASK, unsigned: bit k is set when the file holds kind k, in the
//                 engine's order - pawn 0, knight 1, bishop 2, rook 3, queen 4, king 5,
//                 unicorn 6, dragon 7, princess 8, brawn 9, common king 10, royal queen 11.
//                 Gen 1 is 0x03F, all twelve 0xFFF. Some bit is set; bits 12 to 31 are not.
//       48     4  PIECE ROWS held, unsigned: R, what the mask holds (1,152 or 2,048).
//       52     4  RELATION ROWS held, unsigned: L, what the mask holds (18,072 or 68,304).
//       56     8  SHIFTS, one unsigned byte each, in this order: piece (0..15), embedding
//                 (0..31), relation (0..15), placement (0..15), hidden1 (0..31), hidden2
//                 (0..31), output (0..31), role (0..31).
//       64     4  SCORE SCALE K, signed: 400.
//       68     5  STACK MAP, one unsigned byte per count class 0..4: the stack (0..4)
//                 serving it.
//       73     4  PROVENANCE LENGTH P in bytes, unsigned: at most 65,536.
//       77     8  TOTAL LENGTH of the file in bytes, unsigned: 101 + P + the payload's
//                 length, 522 R + 128 L + 487,108.
//       85    16  CHECKSUM: the MD5 digest of every other byte of the file, in file order
//                 (bytes 0 to 84, then 101 to the end).
//      101     P  PROVENANCE: UTF-8 text, free for the trainer to fill with the net's data
//                 and settings; for the bootstrap and test nets, what they are.
//  101 + P        THE PAYLOAD, every table of the net, in this order (sizes in bytes):
//                  1. piece rows: the held rows, ascending, each its 256 columns, 16-bit
//                     (512 R). Ascending is each held kind's rows for both sides, own then
//                     enemy, in kind order; then the unmoved rows of the held flagged
//                     kinds, in their order (king, rook, pawn, brawn).
//                  2. piece bias: 256, 16-bit (512).
//                  3. material: the same rows in the same order, each its 5 stacks, 16-bit
//                     (10 R).
//                  4. embedding weights: 32 outputs x 256 inputs, by output, 8-bit (8,192).
//                  5. embedding bias: 32, 32-bit (128).
//                  6. relation rows: the held live rows in ascending compact number, each
//                     its 128 columns, 8-bit (128 L).
//                  7. relation bias: 128, 16-bit (256).
//                  8. placement weights: 18 features x 16 columns, by feature, 8-bit (288).
//                  9. placement bias: 16, 16-bit (32).
//                 10. the five heads, stack 0 to 4, each: first layer 32 x 2,944 by output,
//                     8-bit (94,208); its bias, 32, 32-bit (128); second layer 32 x 32 by
//                     output, 8-bit (1,024); its bias, 32, 32-bit (128); output layer 32,
//                     8-bit (32); its bias, 32-bit (4). 95,524 a head, 477,620 in all.
//                 11. role weights: per stack 0 to 4, its four in the pooled order
//                     (mandatory, optional, opponent, inactive), 32-bit (80).
//
// A gen-1 file is 3,401,769 bytes and P; an all-kinds file 10,299,177 and P.
//
// THE HASHES. Each is the MD5 digest of a DESCRIPTION: a list of named items, each a list
// of 64-bit integers, computed from the engine's own constants and functions, never typed
// in. Encoded for the digest as: the domain ("fractal net architecture" or "fractal
// feature set"), then the item count, then per item its name, its values' count and its
// values; a name or domain is its length and its bytes; a count is 4 bytes and a value 8,
// little-endian, two's complement.
//  - The ARCHITECTURE: every shape constant and width (net.hpp, features.hpp's piece-row
//    count and placement layout); every cap and bound (activation 127, weight 127, the 250
//    relations, the pooled cap 8,191, K, the score clamp, the shift limits of each rescale,
//    the largest multiverse); the pooled layout's order (each head role's block, its sum and
//    max offsets, the near and far past sums) and the largest value of each head input; the
//    count classes of 1 to 17 active timelines; each table's element width in bytes; and
//    kPipelineVersion, kept by hand for what constants cannot express: where the relation
//    bias is added, the order of the cut at 250, the rounding of shifts, the material term's
//    arithmetic. The same for every kind mask.
//  - The FEATURE SET, for a kind mask (10, "Net file"): the mask; the kinds' letters in the
//    engine's order; the piece-row layout of the held kinds (each held kind's kind and
//    unmoved rows, by side and square) and the unmoved kinds' order; the live-row map
//    restricted to the held kinds (each held live row's full-row number, in compact order);
//    the relation slots (each displacement class and view square); the displacement classes'
//    edges (the class of every dl, dt in -4..4); the delta-t buckets' edges (the bucket of
//    every half-turn difference -3..12); the centre-distance buckets (positions -6..6, odd
//    and even starts); and kReadingVersion, kept by hand for the reading of 7.3 and what
//    else the tables cannot express: views and their mirror, roles, placement definitions.
// A version kept by hand cannot go stale silently: tests/test_net_file.cpp pins both
// versions with the hashes and with what the feature, relation and evaluation tests pin,
// and fails, saying which version to bump, when those move and the hashes do not.
//
// READING REFUSES a file (NetFileRefused, with a reason naming what failed), checking in
// this order: shorter than the header; a wrong magic; a version it does not know; an
// architecture hash that is not this engine's; a kind mask with no kind or a bit past the
// twelve; a feature-set hash that is not this engine's for the mask; counts that are not the
// mask's; a shift, K or stack-map entry out of range; a provenance length past 65,536; a
// total length other than the one the fields imply; a file shorter than that (truncated) or
// longer (bytes left over); a wrong checksum; provenance that is not UTF-8 (RFC 3629: no
// overlong form, no surrogate, nothing past U+10FFFF); and last, a net that refusals()
// refuses. A refused file never yields a Net. Reading a written file gives a net equal,
// field for field, to the one written, validated.

#ifndef FRACTAL_NET_FILE_HPP
#define FRACTAL_NET_FILE_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "fractal/net.hpp"
#include "t5d/types.hpp"

namespace fractal {

// ==== A. The format's constants ====================================================

inline constexpr std::array<std::uint8_t, 8> kNetFileMagic = {'F', 'R', 'A', 'C', 'T', 'N', 'E', 'T'};
inline constexpr std::uint32_t kNetFileVersion = 1;
inline constexpr std::size_t kNetFileHeaderBytes = 101;
inline constexpr std::size_t kNetFileChecksumOffset = 85;
inline constexpr std::uint32_t kMaxProvenanceBytes = 65536;

/// Kept by hand: bump it when the evaluation's arithmetic changes in a way the shape
/// constants do not show (header comment). It is in the architecture hash.
inline constexpr std::int64_t kPipelineVersion = 1;
/// Kept by hand: bump it when the reading of a position's inputs changes in a way the
/// feature tables do not show (header comment). It is in the feature-set hash.
inline constexpr std::int64_t kReadingVersion = 1;

// ==== B. Kind masks and the rows they hold =========================================

using KindMask = std::uint32_t;

constexpr KindMask kind_bit(t5d::PieceKind k) noexcept { return KindMask{1} << t5d::index_of(k); }
constexpr bool holds_kind(KindMask mask, t5d::PieceKind k) noexcept { return (mask & kind_bit(k)) != 0; }

inline constexpr KindMask kAllKindsMask = (KindMask{1} << t5d::kPieceKindCount) - 1;

/// The gen-1 kinds' mask, from is_gen1_kind.
constexpr KindMask gen1_kind_mask() noexcept {
  KindMask m = 0;
  for (int k = 0; k < t5d::kPieceKindCount; ++k) {
    if (is_gen1_kind(static_cast<t5d::PieceKind>(k))) m |= kind_bit(static_cast<t5d::PieceKind>(k));
  }
  return m;
}
inline constexpr KindMask kGen1KindsMask = gen1_kind_mask();

/// Some kind, and none past the twelve.
constexpr bool valid_kind_mask(KindMask mask) noexcept { return mask != 0 && (mask & ~kAllKindsMask) == 0; }

/// "P N B R Q K": the letters of the kinds held, in the engine's order.
std::string kind_letters(KindMask mask);

/// The kind a piece row is of: a kind row's kind, or the kind whose unmoved flag the row is.
/// Precondition: 0 <= row < kPieceRows.
t5d::PieceKind piece_row_kind(int row) noexcept;

/// The piece rows a file of `mask` holds, ascending. Throws std::invalid_argument for a
/// mask that is not valid_kind_mask.
std::vector<std::int32_t> held_piece_rows(KindMask mask);
/// The live relation rows it holds, by compact number, ascending. Throws likewise.
std::vector<std::int32_t> held_relation_rows(KindMask mask);

/// The payload's length for R piece rows and L relation rows held, from the shapes: 522 R +
/// 128 L + 487,108 (header comment).
constexpr std::uint64_t net_payload_bytes(std::uint64_t piece_rows, std::uint64_t relation_rows) noexcept {
  constexpr auto z = [](int v) { return static_cast<std::uint64_t>(v); };
  const std::uint64_t per_piece_row = z(kAccumulatorWidth) * 2 + z(kStacks) * 2;
  const std::uint64_t per_relation_row = z(kRelationWidth);
  const std::uint64_t per_head = z(kHidden1) * z(kHeadInputs) + z(kHidden1) * 4 + z(kHidden2) * z(kHidden1) +
                                 z(kHidden2) * 4 + z(kHidden2) + 4;
  const std::uint64_t fixed = z(kAccumulatorWidth) * 2 + z(kEmbeddingWidth) * z(kAccumulatorWidth) +
                              z(kEmbeddingWidth) * 4 + z(kRelationWidth) * 2 + z(kPlacementFeatures) * z(kPlacementWidth) +
                              z(kPlacementWidth) * 2 + z(kStacks) * per_head + z(kStacks) * z(kHeadRoles) * 4;
  return piece_rows * per_piece_row + relation_rows * per_relation_row + fixed;
}
/// The payload's length for a mask; throws std::invalid_argument for an invalid one.
std::uint64_t net_payload_bytes(KindMask mask);
/// The largest file the format allows: every kind, the longest provenance.
inline constexpr std::uint64_t kMaxNetFileBytes =
    kNetFileHeaderBytes + kMaxProvenanceBytes +
    net_payload_bytes(static_cast<std::uint64_t>(kPieceRows), static_cast<std::uint64_t>(kLiveRelationRows));

// ==== C. The hashes ===================================================================

using Digest = std::array<std::uint8_t, 16>;

/// Lower-case hexadecimal, 32 characters.
std::string hex(const Digest& d);

/// One named item of a description, and a description.
struct DescribedItem {
  std::string name;
  std::vector<std::int64_t> values;

  friend bool operator==(const DescribedItem&, const DescribedItem&) = default;
};
using Description = std::vector<DescribedItem>;

/// This engine's architecture, and its feature set for a mask (header comment). The
/// second throws std::invalid_argument for an invalid mask.
Description architecture_description();
Description feature_set_description(KindMask mask);

/// The digest of a described architecture or feature set: the test seam through which a
/// change to any one constant or edge is shown to move the hash.
Digest architecture_hash_of(const Description& d);
Digest feature_set_hash_of(const Description& d);

struct NetHashes {
  Digest architecture{};
  Digest feature_set{};

  friend bool operator==(const NetHashes&, const NetHashes&) = default;
};

/// This engine's two hashes for a mask (kept once worked out). Throws
/// std::invalid_argument for an invalid mask.
NetHashes net_hashes(KindMask mask);

// ==== D. Writing and reading ==========================================================

/// The header's fields as the file has them, unchecked.
struct NetFileHeader {
  std::array<std::uint8_t, 8> magic{};
  std::uint32_t version = 0;
  Digest architecture_hash{};
  Digest feature_set_hash{};
  KindMask kind_mask = 0;
  std::uint32_t piece_rows = 0;
  std::uint32_t relation_rows = 0;
  /// piece, embedding, relation, placement, hidden1, hidden2, output, role.
  std::array<std::uint8_t, 8> shifts{};
  std::int32_t score_scale = 0;
  std::array<std::uint8_t, kStacks> stack_map{};
  std::uint32_t provenance_bytes = 0;
  std::uint64_t total_bytes = 0;
  Digest checksum{};

  friend bool operator==(const NetFileHeader&, const NetFileHeader&) = default;
};

/// Why a file was refused.
class NetFileRefused : public std::runtime_error {
 public:
  explicit NetFileRefused(const std::string& reason) : std::runtime_error("net file refused: " + reason), reason_(reason) {}
  const std::string& reason() const noexcept { return reason_; }

 private:
  std::string reason_;
};

/// What a file gives: its header, its provenance and its net, validated.
struct NetFile {
  NetFileHeader header;
  std::string provenance;
  Net net;
};

/// The file of `net` holding the kinds of `mask`, with `provenance`. Throws
/// std::invalid_argument for a net that has not passed validation, an invalid mask, a net
/// with a non-zero weight in a row the mask leaves out, or provenance longer than 65,536
/// bytes or not UTF-8.
std::vector<std::uint8_t> write_net_file(const Net& net, KindMask mask, std::string_view provenance);

/// The header's fields from a file's first 101 bytes, unchecked. Throws NetFileRefused for
/// fewer bytes.
NetFileHeader parse_net_file_header(std::span<const std::uint8_t> bytes);

/// The checksum of a whole file's bytes whose provenance is `provenance_bytes` long: the
/// MD5 of bytes 0 to 84, the provenance and the payload. Precondition: the bytes hold the
/// header and the provenance.
Digest net_file_checksum(std::span<const std::uint8_t> bytes, std::size_t provenance_bytes);

/// The net a file holds (header comment, "Reading refuses"). Throws NetFileRefused.
NetFile read_net_file(std::span<const std::uint8_t> bytes);

/// A file's bytes, read whole. Throws NetFileRefused for a file longer than any net file
/// (kMaxNetFileBytes), read no further, and std::runtime_error for one that cannot be read.
std::vector<std::uint8_t> load_net_file_bytes(const std::filesystem::path& path);

/// read_net_file of a file's bytes.
NetFile load_net_file(const std::filesystem::path& path);

/// Writes write_net_file's bytes to `path`, replacing it. Throws as write_net_file, and
/// std::runtime_error for a file that cannot be written.
void save_net_file(const std::filesystem::path& path, const Net& net, KindMask mask, std::string_view provenance);

/// What fractal-net info prints: the header as far as the bytes hold it, the checksum the
/// bytes give, this engine's hashes for the header's mask, and the verdict.
struct NetFileInspection {
  std::uint64_t size = 0;
  bool has_header = false;            // the bytes hold the whole header
  NetFileHeader header;               // when has_header
  bool mask_valid = false;            // the header's mask is valid_kind_mask
  NetHashes expected{};               // this engine's, for the header's mask, when mask_valid
  std::uint32_t expected_piece_rows = 0;     // the mask's, when mask_valid
  std::uint32_t expected_relation_rows = 0;  // the mask's, when mask_valid
  bool checksum_computed = false;     // the provenance length is within bound and the bytes hold it
  Digest computed_checksum{};         // when checksum_computed
  bool provenance_shown = false;      // likewise
  std::string provenance;             // the provenance bytes, as they are, when provenance_shown
  bool accepted = false;
  std::string reason;                 // why not, when refused
};

NetFileInspection inspect_net_file(std::span<const std::uint8_t> bytes);

/// The first byte at which `text` stops being UTF-8 (RFC 3629), or text.size() when it is.
std::size_t utf8_error_offset(std::string_view text) noexcept;

/// The provenance fractal-net writes for the bootstrap net and for test net `seed`.
std::string bootstrap_provenance();
std::string test_net_provenance(std::uint64_t seed);

}  // namespace fractal

#endif  // FRACTAL_NET_FILE_HPP
