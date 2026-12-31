// Standalone C++20. Each case uses a private directory on the test volume.
#ifdef NDEBUG
#undef NDEBUG  // Run the same assertions in Release builds.
#endif
#include "../src/launcher/settings_file.h"

#if defined(__unix__) || defined(__APPLE__)
#include <csignal>
#include <sys/resource.h>
#endif

#include <cassert>
#include <iostream>

using namespace dbz3::settings_file;

static std::string contents(const fs::path& path) {
  Snapshot file;
  assert(Read(path, file) && file.exists);
  return file.bytes;
}

int main() {
  const auto dir = fs::temp_directory_path() /
      ("dbz3_settings_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  assert(fs::create_directory(dir));
  const auto path = dir / "dbz3_user.toml";
  Snapshot before;
  assert(Read(path, before) && !before.exists);
  const std::string initial = "# personal\nkey = 1\n[editor]\nvalue = 7\n";
  {
    Transaction first;
    assert(first.Begin(path) && first.Commit(path, before, initial));
  }
  assert(Read(path, before) && before.bytes == initial);
  std::string rendered;
  {
    Transaction txn;
    assert(txn.Begin(path));
    // Writer never opened the file. A successful parse alone misses this.
    assert(!txn.Render(initial, [](const fs::path&) {}, rendered));
    // Simulate running out of space just after a complete, parseable line.
    assert(!txn.Render(initial, [](const fs::path& temp) {
      assert(Write(temp, "key = 2\n"));
    }, rendered));
    // A partially written end marker and an empty write must both fail.
    assert(!txn.Render(initial, [](const fs::path& temp) {
      const auto bytes = contents(temp);
      fs::resize_file(temp, bytes.size() - 3);
    }, rendered));
    assert(!txn.Render(initial, [](const fs::path& temp) {
      fs::resize_file(temp, 0);
    }, rendered));
    assert(!txn.Commit(path, before, {}));
    assert(contents(path) == initial);
#if defined(__unix__) || defined(__APPLE__)
    // Limit this test process only. The kernel stops a real write partway
    // through the file without filling the volume used by the build.
    rlimit previous{};
    assert(getrlimit(RLIMIT_FSIZE, &previous) == 0);
    const auto handler = std::signal(SIGXFSZ, SIG_IGN);
    assert(handler != SIG_ERR);
    auto limit = previous;
    limit.rlim_cur = 8;
    assert(setrlimit(RLIMIT_FSIZE, &limit) == 0);
    assert(!txn.Commit(path, before, "key = 4\nnext = 5\n"));
    assert(setrlimit(RLIMIT_FSIZE, &previous) == 0);
    assert(std::signal(SIGXFSZ, handler) != SIG_ERR);
    assert(contents(path) == initial);
    std::cout << "Short write rejected, original unchanged\n";
#endif
    // The SDK preserves comments and sections but trims empty final lines.
    auto regular = [](const fs::path& temp) {
      auto bytes = contents(temp);
      bytes.pop_back();
      bytes.replace(bytes.find("key = 1"), 7, "key = 2");
      assert(Write(temp, bytes));
    };
    assert(txn.Render(initial, regular, rendered));
    assert(rendered == "# personal\nkey = 2\n[editor]\nvalue = 7\n");
    // A private key named like the marker must survive.
    std::string with_section = initial + "[__dbz3_save_end]\na = 8\n";
    assert(txn.Render(with_section, regular, rendered));
    assert(rendered == "# personal\nkey = 2\n[editor]\nvalue = 7\n[__dbz3_save_end]\na = 8\n");
    // Reject concurrent edits and preserve the other writer's bytes.
    assert(Write(path, "other = 3\n"));
    assert(!txn.Commit(path, before, rendered));
    assert(contents(path) == "other = 3\n");
    assert(Read(path, before));
    assert(txn.Commit(path, before, rendered));
    assert(contents(path) == rendered);
  }
  assert(fs::remove(path));
  assert(fs::remove(dir));  // Fails if any stage was left behind.
  std::cout << "Settings file tests passed\n";
}
