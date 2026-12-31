#pragma once

#include <chrono>
#include <filesystem>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace dbz3::heroe_ui {

// El proceso que prepara las historias puede sobrevivir al juego. El registro
// heredado conserva la exclusión incluso si se cierra la ventana durante el montaje.
class RegistroMontaje {
 public:
  RegistroMontaje() = default;
  RegistroMontaje(const RegistroMontaje&) = delete;
  RegistroMontaje& operator=(const RegistroMontaje&) = delete;
  ~RegistroMontaje() {
#ifdef _WIN32
    if (archivo_ != INVALID_HANDLE_VALUE) CloseHandle(archivo_);
#else
    if (archivo_ >= 0) close(archivo_);
#endif
  }

  bool Abrir(const std::filesystem::path& ruta, std::chrono::milliseconds limite) {
    const auto fin = std::chrono::steady_clock::now() + limite;
#ifdef _WIN32
    if (archivo_ != INVALID_HANDLE_VALUE) return false;
#else
    if (archivo_ >= 0) return false;
    // Sin O_CLOEXEC. El intérprete conserva el bloqueo al salir el juego.
    archivo_ = open(ruta.c_str(), O_WRONLY | O_CREAT | O_NOFOLLOW, 0600);
    if (archivo_ < 0) return false;
#endif
    for (;;) {
#ifdef _WIN32
      // Un escritor de 1.5.8 también tiene GENERIC_WRITE sobre este registro.
      archivo_ = CreateFileW(ruta.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                             OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
      if (archivo_ != INVALID_HANDLE_VALUE) return true;
      if (GetLastError() != ERROR_SHARING_VIOLATION) return false;
#else
      if (flock(archivo_, LOCK_EX | LOCK_NB) == 0) return true;
      if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) return false;
#endif
      if (std::chrono::steady_clock::now() >= fin) return false;
      std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
  }

#ifdef _WIN32
  // Truncar solo al lanzar el trabajo. Si el primer montaje terminó, queda su registro.
  HANDLE SalidaHeredable() const {
    HANDLE salida = INVALID_HANDLE_VALUE;
    if (!SetFilePointerEx(archivo_, {}, nullptr, FILE_BEGIN) || !SetEndOfFile(archivo_) ||
        !DuplicateHandle(GetCurrentProcess(), archivo_, GetCurrentProcess(), &salida, 0,
                         TRUE, DUPLICATE_SAME_ACCESS)) return INVALID_HANDLE_VALUE;
    return salida;
  }
#endif

 private:
#ifdef _WIN32
  HANDLE archivo_ = INVALID_HANDLE_VALUE;
#else
  int archivo_ = -1;
#endif
};

}  // namespace dbz3::heroe_ui
