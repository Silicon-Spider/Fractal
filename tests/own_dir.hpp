// tests/own_dir.hpp - a directory of a test's own under the temporary directory, shared by the
// suites that write files (tests/test_engine.cpp, tests/test_net_file.cpp, tests/test_protocol.cpp
// and tests/test_selfplay.cpp).
//
// New code, written for Fractal: moved here from tests/test_selfplay.cpp, where it was first
// written, when two test programs running at once (two build folders, or two worktrees, testing
// at the same moment) were found to share files of fixed names in the temporary directory, one
// program removing a file while the other read it. It implements no rule.
//
// AN OWN DIRECTORY is made by std::filesystem::create_directory, which makes a directory only if
// none of that name exists and says whether it made one: the first of `stem`-0, `stem`-1, ... that
// this call made is the test's, so no other process, and no other object of this process, holds the
// same one, on every platform the build supports (MSYS2 included). It is removed, with everything
// in it, when the object goes. Every file a test writes under the temporary directory is written
// inside one.

#ifndef FRACTAL_TESTS_OWN_DIR_HPP
#define FRACTAL_TESTS_OWN_DIR_HPP

#include <filesystem>
#include <stdexcept>
#include <string>
#include <system_error>

namespace fractal_test {

class OwnDir {
 public:
  explicit OwnDir(const std::string& stem) {
    const std::filesystem::path base = std::filesystem::temp_directory_path();
    for (int n = 0; n < 100000; ++n) {
      const std::filesystem::path p = base / (stem + "-" + std::to_string(n));
      std::error_code ec;
      if (std::filesystem::create_directory(p, ec)) {
        path_ = p;
        return;
      }
    }
    throw std::runtime_error("no directory of the test's own under " + base.string());
  }
  ~OwnDir() {
    std::error_code ec;
    std::filesystem::remove_all(path_, ec);
  }
  OwnDir(const OwnDir&) = delete;
  OwnDir& operator=(const OwnDir&) = delete;
  const std::filesystem::path& path() const noexcept { return path_; }

 private:
  std::filesystem::path path_;
};

}  // namespace fractal_test

#endif  // FRACTAL_TESTS_OWN_DIR_HPP
