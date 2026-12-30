#pragma once

#include <filesystem>

namespace dbz3::launcher {

// Los datos pueden estar en otro disco. El kit instalado junto al ejecutable
// tiene prioridad sobre cualquier carpeta de datos de una compilación anterior.
inline std::filesystem::path ModToolRoot(const std::filesystem::path& exe_dir) {
  std::error_code ec;
  if (std::filesystem::is_directory(exe_dir / "mod center hd", ec)) return exe_dir;
  auto probe = exe_dir;
  for (int depth = 0; depth < 6; ++depth) {
    if (std::filesystem::is_directory(probe / "us", ec) ||
        std::filesystem::is_directory(probe / "eu", ec) ||
        std::filesystem::is_directory(probe / "assets" / "us", ec) ||
        std::filesystem::is_directory(probe / "assets" / "eu", ec)) {
      return probe;
    }
    if (probe == probe.parent_path()) break;
    probe = probe.parent_path();
  }
  return exe_dir;
}

}  // namespace dbz3::launcher
