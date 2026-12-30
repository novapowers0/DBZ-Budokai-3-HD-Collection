// Buzones separados: presencia (por version), cola (por compatibilidad) y cita (por secreto ECDH).
#include "presencia.h"
#include "room.h"
#include "../launcher/i18n.h"
#include "../launcher/update_check.h"
#include <rex/cvar.h>
#include <rex/logging.h>
#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <ctime>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>
#ifdef _WIN32
#include "pareja_win.h"
#include <winhttp.h>
#endif

REXCVAR_DEFINE_BOOL(dbz3_net_presencia, false, "DBZ3/Online", "BETA: announce anonymous session, version, region and activity to ntfy and show player count");
REXCVAR_DEFINE_BOOL(dbz3_net_rapida, false, "DBZ3/Online", "BETA: private quick match instead of public room announcements (Windows)");

namespace dbz3::lobby {
using i18n::T;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

bool Enabled() { return REXCVAR_GET(dbz3_net_presencia); }
bool QuickEnabled() { return REXCVAR_GET(dbz3_net_rapida); }

std::string Count::Label() const {
  if (unavailable) return T("Contador no disponible", "Count unavailable");
  if (total < 0) return T("Contando jugadores...", "Counting players...");
  if (total == 1) return T("1 jugador en línea ahora", "1 player online now");
  return std::to_string(total) + T(" jugadores en línea ahora", " players online now");
}
std::string Count::Detail() const {
  if (total < 0) return {};
  return std::to_string(searching) + T(" buscando  /  ", " searching  /  ") + std::to_string(playing) + T(" jugando", " playing");
}

struct Search {
  std::mutex mu;
  std::condition_variable cv;
  std::atomic<bool> stop{false};
  Step step = Step::Queue;
  std::string result, room;
  void Set(Step next, std::string text = {}) {
    std::lock_guard lock(mu);
    step = next;
    result = std::move(text);
  }
  bool Wait(std::chrono::seconds delay, bool need_room = false) {
    std::unique_lock lock(mu);
    cv.wait_for(lock, delay, [&] { return stop || (need_room && !room.empty()); });
    return !stop;
  }
};
Step Status(const Handle& s, std::string& value) {
  std::lock_guard lock(s->mu);
  value = s->result;
  return s->step;
}
void Share(const Handle& s, const std::string& code) {
  std::lock_guard lock(s->mu);
  if (s->step == Step::Host && s->room.empty()) {
    s->room = code;
    s->cv.notify_all();
  }
}
void Cancel(Handle& s) {
  if (!s) return;
  {
    // Comparte el mutex de Wait para no perder el aviso entre el predicado y la espera.
    std::lock_guard lock(s->mu);
    s->stop = true;
  }
  s->cv.notify_all();
  s.reset();
}

#ifdef _WIN32
namespace {
using namespace crypto;
enum class Failure { Service, Quota, Config, Peer, Port, Timeout, Mods };

// Misma provision local que el ranking, subclave de dominio propio. Sin clave, nunca se firma con una publica.
std::string SigningKey() {
#if __has_include("../ranking_clave.local.inc")
  constexpr unsigned char seed[] = {
#include "../ranking_clave.local.inc"
  };
  static const auto key = Mac(std::string(reinterpret_cast<const char*>(seed), sizeof seed), "dbz3-lobby-v1");
  return key;
#else
  throw Failure::Config;
#endif
}

struct Config {
  std::string url, suffix, version, region;
  bool local = false;
  explicit Config(bool eu) : version(launcher::CurrentVersion()), region(eu ? "eu" : "us") {
    url = rex::cvar::GetFlagByName("dbz3_mm_url");
    if (const char* u = std::getenv("DBZ3_TEST_MM_URL")) url = u;
    while (!url.empty() && url.back() == '/') url.pop_back();
    const char* topic = std::getenv("DBZ3_TEST_MM_TOPIC");
    if (topic || std::getenv("DBZ3_TEST_MM") || std::getenv("DBZ3_TEST_MM_URL") || std::getenv("DBZ3_NET_LOCAL")) {
      if (!topic || !IsHex(topic, 16)) throw Failure::Config;
      suffix = std::string("-test-") + topic;
      local = url.starts_with("http://127.0.0.1:") && std::getenv("DBZ3_NET_LOCAL");
    }
    if (version.empty() || (!url.starts_with("https://") && !local) || url.find_first_of("@?#\\ \r\n") != std::string::npos)
      throw Failure::Config;
  }
};

struct Http {
  HINTERNET h;
  ~Http() { if (h) WinHttpCloseHandle(h); }
};
// Sin redirecciones ni reintentos transparentes con curl. Un 429 frena ambos canales.
std::atomic<int64_t> cooldown{0};
std::string Get(const Config& cfg, const std::string& path) {
  if (std::time(nullptr) < cooldown.load()) throw Failure::Quota;
  const std::wstring url(cfg.url.begin(), cfg.url.end());
  URL_COMPONENTS parts{};
  parts.dwStructSize = sizeof parts;
  parts.dwHostNameLength = parts.dwUrlPathLength = DWORD(-1);
  if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts) || !parts.dwHostNameLength) throw Failure::Config;
  const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
  if (cfg.local && host != L"127.0.0.1") throw Failure::Config;
  std::wstring route;
  if (parts.dwUrlPathLength) route.assign(parts.lpszUrlPath, parts.dwUrlPathLength);
  route.append(path.begin(), path.end());
  Http client{WinHttpOpen(L"DBZ3HD-Online/1", cfg.local ? WINHTTP_ACCESS_TYPE_NO_PROXY : WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                          WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
  if (!client.h || !WinHttpSetTimeouts(client.h, 4000, 4000, 5000, 5000)) throw Failure::Service;
  Http server{WinHttpConnect(client.h, host.c_str(), parts.nPort, 0)};
  if (!server.h) throw Failure::Service;
  Http req{WinHttpOpenRequest(server.h, L"GET", route.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                              WINHTTP_FLAG_REFRESH | (cfg.local ? 0 : WINHTTP_FLAG_SECURE))};
  DWORD disable = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES, status = 0, len = sizeof status;
  if (!req.h || !WinHttpSetOption(req.h, WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof disable) ||
      !WinHttpSendRequest(req.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) ||
      !WinHttpReceiveResponse(req.h, nullptr) ||
      !WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &len, nullptr))
    throw Failure::Service;
  if (status == 429) { cooldown = std::time(nullptr) + 300; throw Failure::Quota; }
  if (status != 200) throw Failure::Service;
  const auto deadline = Clock::now() + 10s;
  std::string body;
  for (;;) {
    char buf[8192];
    DWORD got = 0;
    if (Clock::now() > deadline || !WinHttpReadData(req.h, buf, sizeof buf, &got) || body.size() + got > 512 * 1024)
      throw Failure::Service;
    if (!got) return body;
    body.append(buf, got);
  }
}

// Sobre ASCII de campos fijos. El tema, la hora y todos los campos estan cubiertos por la firma.
void Send(const Config& c, const std::string& topic, const std::string& body) {
  const auto msg = std::to_string(std::time(nullptr)) + "_" + body;
  const auto tag = Hex(Mac(SigningKey(), topic + ":" + msg)).substr(0, 32);
  Get(c, "/" + topic + "/publish?message=" + msg + "_" + tag);
}

struct Record { int64_t time; std::string body; };
std::vector<Record> Poll(const Config& c, const std::string& topic, int ttl) {
  const auto key = SigningKey();
  std::istringstream input(Get(c, "/" + topic + "/json?poll=1&since=" + std::to_string(ttl) + "s"));
  std::vector<Record> records;
  const auto now = std::time(nullptr);
  std::string line;
  for (int lines = 0; std::getline(input, line);) {
    if (++lines > 2048) throw Failure::Service;
    if (line.size() > 1024 || line.find("\"event\":\"message\"") == std::string::npos) continue;
    const auto p = line.find("\"message\":\"");
    if (p == std::string::npos) continue;
    const auto end = line.find('"', p + 11);
    if (end == std::string::npos || end - p > 320) continue;
    const auto text = line.substr(p + 11, end - p - 11);
    const auto split = text.rfind('_');
    if (split == std::string::npos || split < 12 || split + 33 != text.size() || text[10] != '_') continue;
    int64_t at = 0;
    const auto r = std::from_chars(text.data(), text.data() + 10, at);
    if (r.ec != std::errc{} || r.ptr != text.data() + 10 || at < now - ttl || at > now + 30) continue;
    if (Equal(text.substr(split + 1), Hex(Mac(key, topic + ":" + text.substr(0, split))).substr(0, 32)))
      records.push_back({at, text.substr(11, split - 11)});
  }
  return records;
}

Count Census(const Config& c, Activity activity, bool publish) {
  static const auto id = Hex(Random(16));
  const auto topic = "dbz3hd-online1" + c.suffix;
  const auto prefix = c.version + "_";
  if (publish) Send(c, topic, prefix + c.region + "_" + char(activity) + "_" + id);
  std::map<std::string, Record> last;
  for (const auto& rec : Poll(c, topic, 360)) {
    if (!rec.body.starts_with(prefix)) continue;
    const auto b = rec.body.substr(prefix.size());
    if (b.size() != 37 || (b.substr(0, 3) != "us_" && b.substr(0, 3) != "eu_") ||
        (b[3] != 'm' && b[3] != 's' && b[3] != 'p') || b[4] != '_' || !IsHex(b.substr(5), 32)) continue;
    auto& seen = last[b.substr(5)];
    if (seen.time < rec.time) seen = {rec.time, b};
  }
  Count count;
  count.total = int(last.size());
  for (const auto& [_, rec] : last) {
    count.searching += rec.body[3] == 's';
    count.playing += rec.body[3] == 'p';
  }
  return count;
}

// Cola FIFO (segundo de alta, clave publica para desempatar). La baja es terminal para esa clave,
// incluso si alguien vuelve a publicar un alta antigua. Nadie abre un puerto antes de la confirmacion.
std::string Partner(const Config& c, const std::string& queue, const std::string& mine, bool& host) {
  std::map<std::string, bool> active;
  for (const auto& rec : Poll(c, queue, 75)) {
    const auto& b = rec.body;
    if (b.size() != 139 || (b[0] != 'q' && b[0] != 'x') || b.find_first_not_of("0123456789", 1) < 11 || !IsHex(b.substr(11), 128)) continue;
    auto [it, inserted] = active.try_emplace(b.substr(1), true);
    if (b[0] == 'x') it->second = false;
  }
  std::string first;
  for (const auto& [ticket, open] : active) {
    if (!open) continue;
    if (first.empty()) { first = ticket; continue; }
    if (first == mine || ticket == mine) {
      host = first == mine;
      return host ? ticket : first;
    }
    first.clear();
  }
  return {};
}

bool ValidRoom(const Config& c, const std::string& code) {
  uint32_t ip = 0;
  uint16_t port = 0;
  if (!net::DecodeRoom(code, &ip, &port) || port < 1024 || net::EncodeRoom(ip, port) != code) return false;
  const auto* a = reinterpret_cast<const unsigned char*>(&ip);
  if (c.local) return a[0] == 127 || a[0] == 10 || (a[0] == 192 && a[1] == 168) || (a[0] == 172 && a[1] >= 16 && a[1] <= 31);
  return a[0] && a[0] < 224 && a[0] != 10 && a[0] != 127 && !(a[0] == 100 && a[1] >= 64 && a[1] <= 127) &&
         !(a[0] == 169 && a[1] == 254) && !(a[0] == 172 && a[1] >= 16 && a[1] <= 31) && !(a[0] == 192 && a[1] == 168);
}

void Rendezvous(Search& s, const Config& cfg, const std::string& queue) {
  Ephemeral key;
  const auto ticket = std::to_string(std::time(nullptr)) + key.pub;
  if (s.stop) return;
  Send(cfg, queue, "q" + ticket);
  REXLOG_INFO("dbz3 mm: alta privada confirmada");
  struct Leave {
    const Config& cfg;
    const std::string& queue;
    const std::string& ticket;
    ~Leave() { try { Send(cfg, queue, "x" + ticket); } catch (...) {} }  // si falla, caduca solo
  } leave{cfg, queue, ticket};
  const auto deadline = Clock::now() + 3min;
  auto renewal = Clock::now() + 40s;
  bool host = false;
  std::string peer;
  while (!s.stop) {
    if (Clock::now() >= deadline) throw Failure::Timeout;
    if (Clock::now() >= renewal) { Send(cfg, queue, "q" + ticket); renewal = Clock::now() + 40s; }
    peer = Partner(cfg, queue, ticket, host);
    if (!peer.empty()) break;
    if (!s.Wait(8s)) return;
  }
  if (s.stop) return;
  s.Set(Step::Confirm);
  const auto shared = key.Derive(peer.substr(10), queue + (host ? ticket + peer : peer + ticket));
  const auto topic = "dbz3hd-p1-" + Hex(Mac(shared, "topic")).substr(0, 32) + cfg.suffix;
  const auto proof = "a" + Hex(Mac(shared, "guest"));
  if (!host && !s.stop) Send(cfg, topic, proof);
  const auto end = Clock::now() + 45s;
  while (!s.stop && Clock::now() < end) {
    for (const auto& rec : Poll(cfg, topic, 60)) {
      if (s.stop) return;
      if (host && Equal(rec.body, proof)) {
        s.Set(Step::Host);
        if (!s.Wait(20s, true)) return;
        std::string code;
        { std::lock_guard lock(s.mu); code = s.room; }
        if (!ValidRoom(cfg, code)) throw Failure::Port;
        const auto sealed = Room(shared, code, true);
        if (sealed.empty()) throw Failure::Peer;
        if (s.stop) return;
        Send(cfg, topic, "c" + sealed);
        s.Set(Step::Sent);
        return;
      }
      if (!host && rec.body.starts_with('c')) {
        const auto code = Room(shared, rec.body.substr(1), false);
        if (ValidRoom(cfg, code)) { s.Set(Step::Join, code); return; }
      }
    }
    if (!s.Wait(5s)) return;
  }
  if (!s.stop) throw Failure::Peer;
}
}  // namespace
#endif

Count Update(bool eu, Activity state) {
  if (!Enabled()) return {};
#ifdef _WIN32
  struct Result { std::atomic<bool> ready{false}; Count count; };
  static std::shared_ptr<Result> pending;
  static Count cached;
  static Clock::time_point poll, beat, change;
  static Activity last = Activity::Menu;
  static bool region = false;
  const auto now = Clock::now();
  if (pending && pending->ready) {
    cached = pending->count;
    pending.reset();
    if (cached.unavailable) poll = change = now + 90s;
    else REXLOG_INFO("dbz3 presencia: total {} buscando {} jugando {}", cached.total, cached.searching, cached.playing);
  }
  const bool publish = now >= beat || ((last != state || eu != region) && now >= change);
  if (!pending && (publish || now >= poll)) {
    if (publish) { beat = now + 150s; change = now + 10s; last = state; region = eu; }
    poll = now + (state == Activity::Searching ? 15s : 120s);
    pending = std::make_shared<Result>();
    std::thread([r = pending, eu, state, publish] {
      try { r->count = Census(Config(eu), state, publish); }
      catch (...) { r->count.unavailable = true; }
      r->ready = true;
    }).detach();
  }
  return cached;
#else
  return {-1, 0, 0, true};
#endif
}

Handle Start(bool eu, std::string compatibility, std::function<std::string()> mods) {
  auto s = std::make_shared<Search>();
#ifdef _WIN32
  static Clock::time_point next;
  if (Clock::now() < next) {
    s->Set(Step::Error, T("Espera unos segundos antes de buscar otra vez.", "Wait a few seconds before searching again."));
    return s;
  }
  next = Clock::now() + 15s;
  std::thread([s, eu, compatibility, mods] {
    try {
      Config cfg(eu);
      const auto hash = mods();
      if (hash.empty()) throw Failure::Mods;
      const auto group = cfg.version + ":" + cfg.region + ":" + compatibility + ":" + hash;
      Rendezvous(*s, cfg, "dbz3hd-q1-" + Hex(Mac(SigningKey(), group)).substr(0, 32) + cfg.suffix);
    } catch (Failure e) {
      const char* msg = T("Sin respuesta del servicio. Reintenta o usa un codigo privado.", "Service unavailable. Retry or use a private code.");
      if (e == Failure::Config) msg = T("Comprueba la URL HTTPS y la instalacion de Online.", "Check the HTTPS URL and Online installation.");
      if (e == Failure::Quota) msg = T("Limite del servicio. Usa un codigo privado o prueba mas tarde.", "Service limit reached. Use a private code or try later.");
      if (e == Failure::Peer) msg = T("El rival no confirmó la partida. Vuelve a buscar.", "No confirmation from the opponent. Search again.");
      if (e == Failure::Port) msg = T("No se obtuvo una sala pública. Revisa UDP y UPnP o usa un código.", "No public endpoint. Check UDP and UPnP or use a code.");
      if (e == Failure::Timeout) msg = T("Sin rival compatible. Comprueba version, region, reglas y mods.", "No compatible player. Check version, region, rules and mods.");
      if (e == Failure::Mods) msg = T("No se pudieron comprobar tus mods.", "Could not check your mods.");
      s->Set(Step::Error, msg);
    } catch (...) {
      s->Set(Step::Error, T("No se pudo proteger la sala. Vuelve a buscar.", "Could not secure the room. Search again."));
    }
  }).detach();
#else
  s->Set(Step::Error, T("Partida rapida requiere Windows.", "Quick match requires Windows."));
#endif
  return s;
}
}  // namespace dbz3::lobby
