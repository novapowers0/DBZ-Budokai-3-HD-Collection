// Guardado transaccional de dbz3_user.toml. No depende del juego ni del SDK.
#pragma once

#include <chrono>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <utility>
#include <system_error>

namespace dbz3::settings_file {
namespace fs = std::filesystem;

struct Snapshot {
  bool exists = false;
  std::string bytes;

  bool operator==(const Snapshot&) const = default;
};

// Un fallo de lectura de un fichero bloqueado puede parecer EOF. El tamaño
// anunciado debe coincidir con los bytes leídos, incluso en Windows.
inline bool Read(const fs::path& path, Snapshot& result) {
  result = {};
  std::error_code ec;
  const auto status = fs::symlink_status(path, ec);
  if (status.type() == fs::file_type::not_found) return true;
  if (ec || !fs::is_regular_file(status)) return false;
  const auto size = fs::file_size(path, ec);
  if (ec || size > result.bytes.max_size() || size > (std::numeric_limits<std::streamsize>::max)()) return false;
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  result.bytes.resize(static_cast<size_t>(size));
  if (size && !in.read(result.bytes.data(), static_cast<std::streamsize>(size))) return false;
  if (in.peek() != std::char_traits<char>::eof() || in.bad()) return false;
  result.exists = true;
  return true;
}

inline bool Write(const fs::path& path, const std::string& bytes) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  out.close();
  Snapshot check;
  return out.good() && Read(path, check) && check.exists && check.bytes == bytes;
}

class Transaction {
 public:
  Transaction() = default;
  Transaction(const Transaction&) = delete;
  Transaction& operator=(const Transaction&) = delete;

  bool Begin(const fs::path& target) {
    if (!dir_.empty()) return false;
    auto dir = target;
    dir += ".txn-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    std::error_code ec;
    if (!fs::create_directory(dir, ec)) return false;
    dir_ = dir;
    return true;
  }

  ~Transaction() {
    if (dir_.empty()) return;
    std::error_code ec;
    fs::remove(WorkingFile(), ec);
    fs::remove(dir_, ec);
  }

  fs::path WorkingFile() const { return dir_ / "dbz3_user.toml"; }

  // SaveConfig no devuelve estado. Al combinar un TOML válido conserva
  // las secciones y suprime las últimas líneas vacías. Una sección al final permite
  // rechazar tanto un prefijo válido truncado como una escritura omitida.
  template <class Writer>
  bool Render(std::string input, Writer writer, std::string& result) const {
    if (dir_.empty()) return false;
    const auto temp = WorkingFile();
    if (!input.empty() && input.back() != '\n') input += '\n';
    std::string name = "__dbz3_save_end";
    while (input.find(name) != std::string::npos) name += '_';
    const std::string end = "[" + name + "]";
    input += end;
    input += "\n\n";
    if (!Write(temp, input)) return false;
    writer(temp);
    Snapshot output;
    if (!Read(temp, output) || !output.exists) return false;
    auto& text = output.bytes;
    if (text.empty() || text.back() != '\n') return false;
    text.pop_back();
    if (!text.empty() && text.back() == '\r') text.pop_back();
    if (!text.ends_with(end)) return false;
    text.resize(text.size() - end.size());
    if (!text.empty() && text.back() != '\n') return false;
    result = std::move(text);
    return true;
  }

  bool Commit(const fs::path& target, const Snapshot& original, const std::string& normalized) const {
    if (dir_.empty() || normalized.empty()) return false;
    const auto temp = WorkingFile();
    if (!Write(temp, normalized)) return false;
    Snapshot current;
    if (!Read(target, current) || current != original) return false;
    std::error_code ec;
    if (original.exists) {
      const auto permissions = fs::status(target, ec).permissions();
      if (ec || (permissions & (fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write)) == fs::perms::none)
        return false;
      fs::permissions(temp, permissions, ec);
      if (ec) return false;
    }
    fs::rename(temp, target, ec);
    return !ec;
  }

 private:
  fs::path dir_;
};
}  // namespace dbz3::settings_file
