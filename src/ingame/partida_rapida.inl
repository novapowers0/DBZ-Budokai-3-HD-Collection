// Incluido desde online_panel.cpp. Este adaptador solo abre o une una sala desde el hilo de la interfaz.
namespace Lobby = dbz3::lobby;
struct QuickMatch {
  Lobby::Handle search;
  Lobby::Step step = Lobby::Step::Queue;
  double connecting = 0;
  bool opened = false;

  void Start(bool tag, const std::function<std::string()>& mods) {
    Cancel();
    const auto rules = dbz3::net::CombatRules::Now();
    const auto group = g_build_digest + (tag ? ":tag:" : ":duel:") + std::to_string(rules.flags) + ":" + std::to_string(rules.reversion);
    search = Lobby::Start(dbz3::g_guest_eu, group, mods);
    step = Lobby::Step::Queue;
    connecting = 0;
    opened = false;
    REXLOG_INFO("dbz3 mm: buscando partida privada");
  }
  void Cancel() { Lobby::Cancel(search); }
  const char* Message() const {
    if (step == Lobby::Step::Queue) return T::T("Buscando rival con tu version, region, modo, reglas y mods...", "Searching for the same version, region, mode, rules and mods...");
    if (step == Lobby::Step::Confirm) return T::T("Confirmando rival por canal privado...", "Confirming opponent via private channel...");
    if (step == Lobby::Step::Host) return T::T("Preparando sala privada...", "Preparing private room...");
    return T::T("Rival confirmado. Conectando por UDP...", "Opponent confirmed. Connecting via UDP...");
  }
  void Tick(Session& s, double now, int port, int delay, std::string& error) {
    if (!search) return;
    auto fail = [&](std::string reason) {
      Cancel();
      s.Close();
      error = std::move(reason);
      REXLOG_WARN("dbz3 mm: fallo de partida privada: {}", error);
    };
    std::string value;
    step = Lobby::Status(search, value);
    if (step == Lobby::Step::Error) return fail(value);
    if (s.link() == Link::kError || s.link() == Link::kLost) return fail(s.Status());
    if (step == Lobby::Step::Host) {
      if (!opened && !s.Host(uint16_t(port), uint8_t(delay), &value)) return fail(value);
      opened = true;
      std::string how;
      const auto code = s.RoomCode(&how);
      if (!code.empty() && (how != "local" || std::getenv("DBZ3_NET_LOCAL"))) Lobby::Share(search, code);
    }
    if (step != Lobby::Step::Sent && step != Lobby::Step::Join) return;
    if (!connecting) {
      std::string err;
      if (step == Lobby::Step::Join && !s.Join(value, uint16_t(port), &err)) return fail(err);
      connecting = now;
    }
    if (s.link() == Link::kConnected || s.link() == Link::kStarting || s.link() == Link::kPlaying) {
      Cancel();
      REXLOG_INFO("dbz3 mm: emparejados ({}) por canal privado", opened ? "anfitrion" : "invitado");
    } else if (now - connecting > 35) {
      fail(T::T("El rival no responde. Revisa UDP y el router o vuelve a buscar.", "No answer from opponent. Check UDP and the router or retry."));
    }
  }
};
QuickMatch g_quick;
Lobby::Count g_online_count;
