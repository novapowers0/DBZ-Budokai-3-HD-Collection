// Online BETA. Solo la interfaz toca Session; el descubrimiento no conoce el juego ni su UDP.
#pragma once

#include <functional>
#include <memory>
#include <string>

namespace dbz3::lobby {

enum class Activity : char { Menu = 'm', Searching = 's', Playing = 'p' };
struct Count {
  int total = -1, searching = 0, playing = 0;
  bool unavailable = false;
  std::string Label() const;
  std::string Detail() const;
};
bool Enabled();
bool QuickEnabled();
Count Update(bool eu, Activity state);  // launcher y juego, hilo de interfaz, sin esperar a la red

enum class Step { Queue, Confirm, Host, Sent, Join, Error };
struct Search;
using Handle = std::shared_ptr<Search>;
// Calcula la huella de contenido en el hilo de busqueda. Una instancia y claves nuevas por intento.
Handle Start(bool eu, std::string compatibility, std::function<std::string()> mods);
Step Status(const Handle& search, std::string& code_or_error);
void Share(const Handle& search, const std::string& code);
void Cancel(Handle& search);

}  // namespace dbz3::lobby
