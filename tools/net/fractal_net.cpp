// Fractal - tools/net/fractal_net.cpp
//
// fractal-net: writes the bootstrap net and the seeded test nets to net files, and shows
// what a net file holds and whether this engine accepts it (docs/SPEC.md 8.1, 10; NL5). The
// format, every refusal and the two hashes are include/fractal/net_file.hpp's; this program
// only parses its arguments and prints. Nets are kept out of git: write them under build/.
//
// New code written for Fractal. It calls the library (fractal_core) and through it the rules
// engine copied from Temporal-5D, by public headers only.
//
// Usage:
//   fractal-net bootstrap OUT [--kinds gen1|all]   the bootstrap net (8.1), gen1 by default
//   fractal-net test SEED OUT [--kinds gen1|all]   test net SEED (NM14), all by default; a test
//                                                  net has weights in every row, so a gen-1
//                                                  file of one is refused
//   fractal-net info FILE                          the header's fields, both hashes, the size,
//                                                  the checksum, and whether this engine
//                                                  accepts the file and if not why
// A written file is read back and must equal the net written. Exit status: 0 written or
// accepted; 1 refused, or a file that cannot be read or written; 2 usage.

#include <charconv>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "fractal/net.hpp"
#include "fractal/net_file.hpp"

namespace {

using fractal::KindMask;

void usage() {
  std::fputs(
      "usage: fractal-net bootstrap OUT [--kinds gen1|all]\n"
      "       fractal-net test SEED OUT [--kinds gen1|all]\n"
      "       fractal-net info FILE\n"
      "exit status: 0 written or accepted, 1 refused, 2 usage\n",
      stderr);
}

std::optional<KindMask> kinds_named(std::string_view s) {
  if (s == "gen1") return fractal::kGen1KindsMask;
  if (s == "all") return fractal::kAllKindsMask;
  return std::nullopt;
}

std::optional<std::uint64_t> seed_of(std::string_view s) {
  std::uint64_t v = 0;
  const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
  if (ec != std::errc() || end != s.data() + s.size() || s.empty()) return std::nullopt;
  return v;
}

std::string mask_text(KindMask m) {
  char buf[16];
  std::snprintf(buf, sizeof buf, "0x%03x", static_cast<unsigned>(m));
  return buf;
}

// Printable ASCII as it is, everything else as \xNN; with `utf8`, bytes from 0x80 up are
// kept (the text is valid UTF-8) and only control characters other than newline escaped.
std::string escaped(std::string_view s, bool utf8) {
  static constexpr char kDigits[] = "0123456789abcdef";
  std::string out;
  for (const char ch : s) {
    const auto b = static_cast<unsigned char>(ch);
    if ((b >= 0x20 && b < 0x7F && b != '\\') || b == '\n' || (utf8 && b >= 0x80)) {
      out.push_back(ch);
    } else {
      out += "\\x";
      out.push_back(kDigits[b >> 4]);
      out.push_back(kDigits[b & 0xFu]);
    }
  }
  return out;
}

int write(const std::string& out, const fractal::Net& net, KindMask mask, const std::string& provenance) {
  try {
    const std::filesystem::path path(out);
    fractal::save_net_file(path, net, mask, provenance);
    const fractal::NetFile back = fractal::load_net_file(path);
    if (!(back.net.params() == net.params()) || back.provenance != provenance || back.header.kind_mask != mask) {
      std::fprintf(stderr, "fractal-net: %s was read back as another net\n", out.c_str());
      return 1;
    }
    std::printf("wrote %s: %llu bytes, kinds %s (%s), checksum %s\n", out.c_str(),
                static_cast<unsigned long long>(back.header.total_bytes), mask_text(mask).c_str(),
                fractal::kind_letters(mask).c_str(), fractal::hex(back.header.checksum).c_str());
    return 0;
  } catch (const fractal::NetFileRefused& e) {
    std::fprintf(stderr, "fractal-net: %s\n", e.what());
    return 1;
  } catch (const std::exception& e) {
    std::fprintf(stderr, "fractal-net: %s\n", e.what());
    return 1;
  }
}

const char* same(bool equal) { return equal ? "matches" : "DIFFERS"; }

int info(const std::string& file) {
  std::vector<std::uint8_t> bytes;
  try {
    bytes = fractal::load_net_file_bytes(file);
  } catch (const fractal::NetFileRefused& e) {
    std::printf("file             %s\nrefused: %s\n", file.c_str(), e.reason().c_str());
    return 1;
  } catch (const std::exception& e) {
    std::fprintf(stderr, "fractal-net: %s\n", e.what());
    return 1;
  }
  const fractal::NetFileInspection r = fractal::inspect_net_file(bytes);
  const fractal::NetFileHeader& h = r.header;
  std::printf("file             %s\n", file.c_str());
  std::printf("size             %llu bytes\n", static_cast<unsigned long long>(r.size));
  if (r.has_header) {
    const std::string_view magic(reinterpret_cast<const char*>(h.magic.data()), h.magic.size());
    std::printf("magic            \"%s\"\n", escaped(magic, false).c_str());
    std::printf("format version   %u (this engine reads %u)\n", static_cast<unsigned>(h.version),
                static_cast<unsigned>(fractal::kNetFileVersion));
    std::printf("architecture     %s (this engine's: %s, %s)\n", fractal::hex(h.architecture_hash).c_str(),
                fractal::hex(r.expected.architecture).c_str(), same(h.architecture_hash == r.expected.architecture));
    if (r.mask_valid) {
      std::printf("kinds            %s: %s\n", mask_text(h.kind_mask).c_str(), fractal::kind_letters(h.kind_mask).c_str());
      std::printf("feature set      %s (this engine's for these kinds: %s, %s)\n",
                  fractal::hex(h.feature_set_hash).c_str(), fractal::hex(r.expected.feature_set).c_str(),
                  same(h.feature_set_hash == r.expected.feature_set));
      std::printf("piece rows       %u (these kinds hold %u)\n", static_cast<unsigned>(h.piece_rows),
                  static_cast<unsigned>(r.expected_piece_rows));
      std::printf("relation rows    %u (these kinds hold %u)\n", static_cast<unsigned>(h.relation_rows),
                  static_cast<unsigned>(r.expected_relation_rows));
    } else {
      std::printf("kinds            %s: not a valid mask\n", mask_text(h.kind_mask).c_str());
      std::printf("feature set      %s\n", fractal::hex(h.feature_set_hash).c_str());
      std::printf("piece rows       %u\n", static_cast<unsigned>(h.piece_rows));
      std::printf("relation rows    %u\n", static_cast<unsigned>(h.relation_rows));
    }
    std::printf("shifts           piece %u, embedding %u, relation %u, placement %u, hidden1 %u, hidden2 %u, output %u, role %u\n",
                h.shifts[0], h.shifts[1], h.shifts[2], h.shifts[3], h.shifts[4], h.shifts[5], h.shifts[6], h.shifts[7]);
    std::printf("score scale K    %ld\n", static_cast<long>(h.score_scale));
    std::printf("stack map        %u %u %u %u %u (count class 0..4 -> stack)\n", h.stack_map[0], h.stack_map[1],
                h.stack_map[2], h.stack_map[3], h.stack_map[4]);
    std::printf("provenance       %lu bytes\n", static_cast<unsigned long>(h.provenance_bytes));
    if (r.mask_valid && h.provenance_bytes <= fractal::kMaxProvenanceBytes) {
      const std::uint64_t implied = fractal::kNetFileHeaderBytes + h.provenance_bytes +
                                    fractal::net_payload_bytes(r.expected_piece_rows, r.expected_relation_rows);
      std::printf("total length     %llu bytes (the fields imply %llu)\n", static_cast<unsigned long long>(h.total_bytes),
                  static_cast<unsigned long long>(implied));
    } else {
      std::printf("total length     %llu bytes\n", static_cast<unsigned long long>(h.total_bytes));
    }
    if (r.checksum_computed) {
      std::printf("checksum         %s (the bytes give %s, %s)\n", fractal::hex(h.checksum).c_str(),
                  fractal::hex(r.computed_checksum).c_str(), same(h.checksum == r.computed_checksum));
    } else {
      std::printf("checksum         %s (not worked out: the bytes do not hold the provenance)\n",
                  fractal::hex(h.checksum).c_str());
    }
    if (r.provenance_shown) {
      const bool utf8 = fractal::utf8_error_offset(r.provenance) == r.provenance.size();
      std::printf("provenance text%s:\n", utf8 ? "" : " (not UTF-8, escaped)");
      std::string text = escaped(r.provenance, utf8);
      std::size_t start = 0;
      while (start <= text.size()) {
        const std::size_t nl = text.find('\n', start);
        const std::string line = text.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        std::printf("  %s\n", line.c_str());
        if (nl == std::string::npos) break;
        start = nl + 1;
      }
    }
  }
  if (r.accepted) {
    std::printf("accepted\n");
    return 0;
  }
  std::printf("refused: %s\n", r.reason.c_str());
  return 1;
}

}  // namespace

int main(int argc, char** argv) {
  std::vector<std::string> args(argv + 1, argv + argc);
  if (args.empty()) {
    usage();
    return 2;
  }
  // The trailing --kinds option of bootstrap and test.
  const auto kinds_option = [&](std::size_t first, KindMask fallback) -> std::optional<KindMask> {
    if (args.size() == first) return fallback;
    if (args.size() == first + 2 && args[first] == "--kinds") return kinds_named(args[first + 1]);
    return std::nullopt;
  };
  const std::string& command = args[0];
  if (command == "bootstrap" && args.size() >= 2) {
    const std::optional<KindMask> mask = kinds_option(2, fractal::kGen1KindsMask);
    if (!mask) {
      usage();
      return 2;
    }
    return write(args[1], fractal::bootstrap_net(), *mask, fractal::bootstrap_provenance());
  }
  if (command == "test" && args.size() >= 3) {
    const std::optional<std::uint64_t> seed = seed_of(args[1]);
    const std::optional<KindMask> mask = kinds_option(3, fractal::kAllKindsMask);
    if (!seed || !mask) {
      usage();
      return 2;
    }
    return write(args[2], fractal::test_net(*seed), *mask, fractal::test_net_provenance(*seed));
  }
  if (command == "info" && args.size() == 2) return info(args[1]);
  usage();
  return 2;
}
