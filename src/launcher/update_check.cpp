// dbz3 - Update check implementation (GitHub releases API).

#include "update_check.h"
#include "linux_env.h"

#include <rex/cvar.h>  // REX_PLATFORM_WIN32 (via rex/platform.h)
#include <rex/filesystem.h>
#include <rex/logging.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#if REX_PLATFORM_WIN32
#include <windows.h>
#include <shellapi.h>
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "version.lib")
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

REXCVAR_DEFINE_BOOL(dbz3_actualizacion_completa, false, "DBZ3/Launcher",
                    "Retry interrupted update checks and verify release tags against the project URL");

namespace dbz3::launcher {

namespace {

// Repository to check. Kept in sync with tools/make_release.ps1.
constexpr const wchar_t* kApiHost = L"api.github.com";
constexpr const wchar_t* kApiPath =
    L"/repos/novapowers0/DBZ-Budokai-3-HD-Collection/releases/latest";
constexpr const char* kReleaseBase = "https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/releases/tag/";

std::atomic<UpdateState> g_state{UpdateState::kChecking};
std::atomic<bool> g_autostarted{false};  // the automatic check ran at least once
std::atomic<bool> g_inflight{false};     // an HTTP request is in flight
std::mutex g_mutex;
std::string g_latest_version;
std::string g_latest_url;

// "v1.2.3" -> "1.2.3"
std::string StripTag(const std::string& tag) {
  if (!tag.empty() && (tag[0] == 'v' || tag[0] == 'V')) {
    return tag.substr(1);
  }
  return tag;
}

// Only the expected release URL and a comparable project version. Never pass
// arbitrary HTML, an error message or an incomplete tag to ParseVersion.
bool ReleaseMatches(const std::string& tag, const std::string& url) {
  if (tag.empty() || url != kReleaseBase + tag) return false;
  const std::string version = StripTag(tag);
  size_t pos = 0;
  for (int part = 0; part < 4; ++part) {
    if (part && (pos >= version.size() || version[pos++] != '.')) return false;
    const size_t start = pos;
    while (pos < version.size() && version[pos] >= '0' && version[pos] <= '9') ++pos;
    if (pos == start || pos - start > 5) return false;
    if (part >= 2 && (pos == version.size() || version.substr(pos) == "-EX")) return true;
  }
  return false;
}

// Minimal extraction of a top-level JSON string field. The GitHub release
// payload is large, but `tag_name` / `html_url` appear before any nested object
// that could contain another field with the same name, and the API's own
// formatting is stable in practice. A full JSON parser would be overkill here.
std::string JsonStringField(const std::string& body, const char* key) {
  const std::string needle = std::string("\"") + key + "\"";
  size_t p = body.find(needle);
  if (p == std::string::npos) {
    return {};
  }
  p = body.find(':', p + needle.size());
  if (p == std::string::npos) {
    return {};
  }
  p = body.find('"', p + 1);
  if (p == std::string::npos) {
    return {};
  }
  const size_t end = body.find('"', p + 1);
  if (end == std::string::npos) {
    return {};
  }
  return body.substr(p + 1, end - p - 1);
}

// Version with an optional "repack" marker. A release tag like "1.2.4-EX"
// names the version it is a repack of, so only its release number is
// comparable; the local FileVersion carries the extra build number instead
// (1.2.4.1). Both forms mean the same thing: this is a repack of 1.2.4.
struct Version {
  int parts[4] = {0, 0, 0, 0};
  bool suffix = false;  // a tag suffix right after the numbers ("-EX")
};

Version ParseVersion(const std::string& s) {
  Version v;
  std::sscanf(s.c_str(), "%d.%d.%d.%d", &v.parts[0], &v.parts[1], &v.parts[2], &v.parts[3]);
  size_t i = 0;
  while (i < s.size() && (std::isdigit(static_cast<unsigned char>(s[i])) || s[i] == '.')) {
    ++i;
  }
  v.suffix = i > 0 && i < s.size();
  return v;
}

bool IsRepack(const Version& v) { return v.suffix || v.parts[3] > 0; }

// True when `a` is a strictly newer version than `b` ("1.2.10" > "1.2.9").
// Repacks rank above the plain release they are based on (1.2.4-EX > 1.2.4) but
// never above the next release (1.2.4-EX < 1.2.5) and not above the repack build
// itself (a 1.2.4 EX install comparing against the v1.2.4-EX tag is up to date).
bool VersionNewer(const std::string& a, const std::string& b) {
  const Version va = ParseVersion(a);
  const Version vb = ParseVersion(b);
  const int count = (va.suffix || vb.suffix) ? 3 : 4;
  for (int i = 0; i < count; ++i) {
    if (va.parts[i] != vb.parts[i]) {
      return va.parts[i] > vb.parts[i];
    }
  }
  return IsRepack(va) && !IsRepack(vb);
}

}  // namespace

bool IsVersionNewer(const std::string& a, const std::string& b) { return VersionNewer(a, b); }

namespace {

// Ultimo fallo de red, para el log y para el aviso del launcher ("auto: error 12007, ...").
std::mutex g_err_mu;
std::string g_last_error;
void SetNetError(std::string e) {
  std::lock_guard<std::mutex> lk(g_err_mu);
  g_last_error = std::move(e);
}

std::string Narrow(const wchar_t* w) {
  std::string out;
  for (; w && *w; ++w) out += char(*w < 128 ? *w : '?');
  return out;
}

// Ultima via: el curl del sistema (Windows 10 1803+ lo trae en System32; Linux/SteamOS casi siempre). Tiene su
// propia pila de proxy y de certificados, asi que funciona en equipos donde WinHTTP no (antivirus que inspecciona
// HTTPS, revocacion sin respuesta, WPAD roto). `headers` = cabeceras separadas por CRLF. Con `location` no sigue
// redirecciones y devuelve la cabecera Location. Devuelve el cuerpo de un 200 o "".
std::string CurlGet(const std::string& url, const std::string& headers, std::string* location, std::string& why) {
  std::vector<std::string> args = {"curl", "-sS", "--max-time", "40", "--connect-timeout", "15", "-A",
                                   "dbz3-launcher/1.5"};
  for (size_t i = 0; i < headers.size();) {
    size_t e = headers.find("\r\n", i);
    if (e == std::string::npos) e = headers.size();
    if (e > i) {
      args.push_back("-H");
      args.push_back(headers.substr(i, e - i));
    }
    i = e + 2;
  }
  if (location) {
    args.push_back("-o");
#if REX_PLATFORM_WIN32
    args.push_back("NUL");
#else
    args.push_back("/dev/null");
#endif
    args.push_back("-w");
    args.push_back("%{http_code} %{redirect_url}");
  } else {
    args.push_back("-f");
    args.push_back("-L");
  }
  args.push_back(url);
  std::string out;
  int code = -1;
#if REX_PLATFORM_WIN32
  std::wstring cmd;
  for (const std::string& a : args) {
    cmd += L"\"";
    for (char c : a) {
      if (c == '"') cmd += L'\\';
      cmd += wchar_t(uint8_t(c));
    }
    cmd += L"\" ";
  }
  SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
  HANDLE rd = nullptr, wr = nullptr;
  if (!CreatePipe(&rd, &wr, &sa, 0)) {
    why = "curl: sin tuberia";
    return {};
  }
  SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdOutput = wr;
  si.hStdError = wr;
  si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
  PROCESS_INFORMATION pi{};
  wchar_t sys[MAX_PATH] = {};
  GetSystemDirectoryW(sys, MAX_PATH);
  const std::wstring exe = std::wstring(sys) + L"\\curl.exe";
  const BOOL started = CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                                      nullptr, &si, &pi);
  CloseHandle(wr);
  if (!started) {
    CloseHandle(rd);
    why = "curl: no esta en el sistema";
    return {};
  }
  char buf[65536];
  DWORD n = 0;
  while (ReadFile(rd, buf, sizeof(buf), &n, nullptr) && n) out.append(buf, n);
  CloseHandle(rd);
  WaitForSingleObject(pi.hProcess, 45000);
  DWORD ec = 1;
  GetExitCodeProcess(pi.hProcess, &ec);
  code = int(ec);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
#else
  std::string cmd;
  for (const std::string& a : args) {
    cmd += "'";
    for (char c : a) cmd += c == '\'' ? std::string("'\\''") : std::string(1, c);
    cmd += "' ";
  }
  cmd += "2>&1";
  if (FILE* f = popen(cmd.c_str(), "r")) {
    char buf[65536];
    size_t n = 0;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
    code = pclose(f);
  } else {
    why = "curl: no se pudo lanzar";
    return {};
  }
#endif
  if (location) {
    const size_t sp = out.find(' ');
    const int status = std::atoi(out.c_str());
    if (code == 0 && status >= 300 && status < 400 && sp != std::string::npos) {
      *location = out.substr(sp + 1);
      while (!location->empty() && std::isspace(uint8_t(location->back()))) location->pop_back();
      return {};
    }
    why = "curl: HTTP " + std::to_string(status);
    return {};
  }
  if (code != 0) {
    why = "curl: codigo " + std::to_string(code) + " " + out.substr(0, 120);
    return {};
  }
  return out;
}
}  // namespace

std::string LastNetworkError() {
  std::lock_guard<std::mutex> lk(g_err_mu);
  return g_last_error;
}

#if REX_PLATFORM_WIN32
namespace {

// Sesiones a probar, en orden. Muchos PCs fallan solo con una: la deteccion automatica del proxy (WPAD/PAC) se
// cuelga o da un proxy muerto (12180/12002), y hay redes donde solo sirve la directa o el proxy del sistema.
// Se fuerza TLS 1.2/1.3: en Windows antiguos WinHTTP sale con TLS 1.0, que GitHub rechaza.
HINTERNET OpenSession(int mode, const wchar_t* agent) {
  static const DWORD kAccess[3] = {WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                   WINHTTP_ACCESS_TYPE_NO_PROXY};
  HINTERNET s = WinHttpOpen(agent, kAccess[mode], WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!s) return nullptr;   // p. ej. AUTOMATIC_PROXY antes de Windows 8.1: pasa a la siguiente via
#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3 0x00002000
#endif
  DWORD protos = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
  if (!WinHttpSetOption(s, WINHTTP_OPTION_SECURE_PROTOCOLS, &protos, sizeof(protos))) {
    protos = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;   // sistemas sin TLS 1.3
    WinHttpSetOption(s, WINHTTP_OPTION_SECURE_PROTOCOLS, &protos, sizeof(protos));
  }
  return s;
}

const char* kModeName[3] = {"auto", "sistema", "directa"};

// Una peticion. status = codigo HTTP (0 sin respuesta); err = GetLastError del fallo. Con `location` no sigue
// redirecciones y devuelve la cabecera Location.
std::string GetOnce(HINTERNET session, const wchar_t* host, const wchar_t* path, const wchar_t* headers,
                    DWORD& status, DWORD& err, std::wstring* location, bool check_body) {
  std::string body;
  status = 0;
  err = 0;
  HINTERNET connect = WinHttpConnect(session, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
  if (!connect) {
    err = GetLastError();
    return body;
  }
  // GitHub rejects API requests without a User-Agent (WinHttpOpen sets one).
  HINTERNET request = WinHttpOpenRequest(connect, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                         WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
  if (request) {
    if (location) {
      DWORD no_redirect = WINHTTP_DISABLE_REDIRECTS;
      WinHttpSetOption(request, WINHTTP_OPTION_DISABLE_FEATURE, &no_redirect, sizeof(no_redirect));
    }
    if (WinHttpSendRequest(request, headers ? headers : WINHTTP_NO_ADDITIONAL_HEADERS,
                           headers ? DWORD(-1) : 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(request, nullptr)) {
      DWORD status_len = sizeof(status);
      WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                          WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_len, WINHTTP_NO_HEADER_INDEX);
      if (location && status >= 300 && status < 400) {
        DWORD size = 0;
        WinHttpQueryHeaders(request, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, nullptr, &size,
                            WINHTTP_NO_HEADER_INDEX);
        location->resize(size / sizeof(wchar_t));
        if (!size || !WinHttpQueryHeaders(request, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                                          location->data(), &size, WINHTTP_NO_HEADER_INDEX)) {
          location->clear();
        } else {
          location->resize(size / sizeof(wchar_t));
        }
      } else if (status == 200) {
        for (;;) {
          DWORD available = 0;
          if (!WinHttpQueryDataAvailable(request, &available)) {
            if (check_body) err = GetLastError();
            break;
          }
          if (!available) break;
          std::string chunk(available, '\0');
          DWORD read = 0;
          if (!WinHttpReadData(request, chunk.data(), available, &read)) {
            if (check_body) err = GetLastError();
            break;
          }
          if (!read) {
            if (check_body) err = ERROR_HANDLE_EOF;
            break;
          }
          chunk.resize(read);
          body += chunk;
        }
        // A 200 only confirms the headers. A broken body must not suppress the
        // next route or erase LastNetworkError(). WinHTTP isn't decompressing here.
        if (check_body) {
          DWORD bytes = 0, len = sizeof(bytes);
          if (!err && (body.empty() ||
              (WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                                   WINHTTP_HEADER_NAME_BY_INDEX, &bytes, &len, WINHTTP_NO_HEADER_INDEX) &&
               bytes != body.size()))) err = ERROR_HANDLE_EOF;
          if (err) {
            status = 0;
            body.clear();
          }
        }
      }
    } else {
      err = GetLastError();
    }
    WinHttpCloseHandle(request);
  } else {
    err = GetLastError();
  }
  WinHttpCloseHandle(connect);
  return body;
}

// Prueba las tres vias de WinHTTP y, si ninguna llega al servidor, curl. Un 4xx/5xx es respuesta del servidor:
// no se reintenta por otra via. Deja el motivo en el log y en LastNetworkError().
std::string GetAnyRoute(const wchar_t* host, const wchar_t* path, const wchar_t* headers, std::wstring* location,
                        bool check_body = false) {
  std::string why;
  const auto add = [&](const std::string& w) { why += (why.empty() ? "" : ", ") + w; };
  // PRUEBA: DBZ3_TEST_NET_SKIP=N salta las N primeras vias de WinHTTP (3 = solo curl).
  static const int skip = std::getenv("DBZ3_TEST_NET_SKIP") ? std::atoi(std::getenv("DBZ3_TEST_NET_SKIP")) : 0;
  for (int mode = 0; mode < 3; ++mode) {
    if (mode < skip) {
      add(std::string(kModeName[mode]) + ": saltada (prueba)");
      continue;
    }
    HINTERNET session = OpenSession(mode, L"dbz3-launcher/1.5");
    if (!session) {
      add(std::string(kModeName[mode]) + ": sin sesion " + std::to_string(GetLastError()));
      continue;
    }
    WinHttpSetTimeouts(session, 10000, 10000, 15000, 15000);
    DWORD status = 0, err = 0;
    std::string body = GetOnce(session, host, path, headers, status, err, location, check_body);
    WinHttpCloseHandle(session);
    if (status == 200 || (location && !location->empty())) {
      if (!why.empty()) REXLOG_INFO("dbz3 red: conectado por la via {} tras: {}", kModeName[mode], why);
      SetNetError({});
      return body;
    }
    if (status != 0) {
      add(std::string(kModeName[mode]) + ": HTTP " + std::to_string(status));
      break;
    }
    add(std::string(kModeName[mode]) + ": error " + std::to_string(err));
  }
  if (why.find("HTTP") == std::string::npos) {   // ninguna via llego al servidor: curl
    std::string cw, loc;
    const std::string url = "https://" + Narrow(host) + Narrow(path);
    std::string body = CurlGet(url, Narrow(headers), location ? &loc : nullptr, cw);
    if (!body.empty() || !loc.empty()) {
      if (location) *location = std::wstring(loc.begin(), loc.end());
      REXLOG_INFO("dbz3 red: conectado con curl tras: {}", why);
      SetNetError({});
      return body;
    }
    add(cw);
  }
  REXLOG_WARN("dbz3 red: no se pudo leer https://{}{} ({})", Narrow(host), Narrow(path), why);
  SetNetError(why);
  return {};
}

}  // namespace

std::string HttpGet(const wchar_t* host, const wchar_t* path, const wchar_t* headers) {
  return GetAnyRoute(host, path, headers, nullptr);
}

namespace {
std::string GetRedirect(const wchar_t* host, const wchar_t* path) {
  std::wstring location;
  GetAnyRoute(host, path, nullptr, &location);
  return std::string(location.begin(), location.end());
}
}  // namespace

namespace {
// Plan B de las descargas (2026-10-19, pack HD de 2,9 GB que "no baja" en el PC de un jugador): curl.exe del sistema
// (Windows 10 1803+), con reintentos que siguen donde se corto (-C -). El token solo va al primer host: curl no reenvia
// -H Authorization a otro host al seguir la redireccion. El progreso se lee del tamano del fichero temporal.
long long CurlDownloadWin(const std::string& url, const std::string& headers, const std::filesystem::path& tmp,
                          const std::function<void(long long)>& progress, const std::atomic<bool>* cancelar, std::string& why) {
  std::vector<std::string> args = {"curl", "-sSfL", "--connect-timeout", "20", "--retry", "8", "--retry-delay", "3",
                                   "-C", "-", "-A", "dbz3-novas-mods/1.5", "-o", "@OUT@"};   // @OUT@: la ruta (ancha)
  for (size_t i = 0; i < headers.size();) {
    size_t e = headers.find("\r\n", i);
    if (e == std::string::npos) e = headers.size();
    if (e > i) {
      args.push_back("-H");
      args.push_back(headers.substr(i, e - i));
    }
    i = e + 2;
  }
  args.push_back(url);
  std::wstring cmd;
  for (const std::string& a : args) {
    std::wstring w;
    for (char c : a) w += wchar_t(uint8_t(c));   // cabeceras y URL: ASCII
    if (a == "@OUT@") w = tmp.wstring();
    cmd += L"\"";
    for (wchar_t c : w) {
      if (c == L'"') cmd += L'\\';
      cmd += c;
    }
    cmd += L"\" ";
  }
  wchar_t sys[MAX_PATH] = {};
  GetSystemDirectoryW(sys, MAX_PATH);
  const std::wstring exe = std::wstring(sys) + L"\\curl.exe";
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
    why = "curl: no esta en el sistema";
    return -1;
  }
  std::error_code ec;
  while (WaitForSingleObject(pi.hProcess, 500) == WAIT_TIMEOUT) {
    if (cancelar && *cancelar) TerminateProcess(pi.hProcess, 1);
    if (progress) progress((long long)std::filesystem::file_size(tmp, ec));
  }
  DWORD code = 1;
  GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  if (code != 0) {
    why = "curl: codigo " + std::to_string(code);
    return -1;
  }
  const long long n = (long long)std::filesystem::file_size(tmp, ec);
  return ec ? -1 : n;
}
}  // namespace

long long HttpDownloadReanudable(const std::string& url, const std::string& headers, const std::filesystem::path& out,
                                 const std::function<void(long long)>& progress, const std::atomic<bool>* cancelar) {
  std::string why;
  const long long n = CurlDownloadWin(url, headers, out, progress, cancelar, why);
  if (n < 0) SetNetError(why);
  return n;
}

long long HttpDownload(const std::string& url, const std::wstring& headers,
                       const std::filesystem::path& out, bool append,
                       const std::function<void(long long)>& progress) {
  std::error_code size_ec;
  const auto out_start = append && std::filesystem::exists(out, size_ec) ? std::filesystem::file_size(out, size_ec) : 0;
  std::wstring next(url.begin(), url.end());
  std::wstring first_host;
  long long written = -1;
  const std::wstring start = next;
  std::string why;
  // PRUEBA: DBZ3_TEST_NET_SKIP=3 baja directamente con curl (como en GetAnyRoute)
  static const int skip = std::getenv("DBZ3_TEST_NET_SKIP") ? std::atoi(std::getenv("DBZ3_TEST_NET_SKIP")) : 0;
  for (int mode = skip; mode < 3 && written < 0; ++mode) {
  next = start;
  first_host.clear();
  bool answered = false;   // el servidor contesto (aunque fuese con un error): no se prueba otra via
  HINTERNET session = OpenSession(mode, L"dbz3-novas-mods/1.5");
  if (!session) continue;
  WinHttpSetTimeouts(session, 15000, 15000, 30000, 60000);
  for (int hop = 0; hop < 5 && written < 0; ++hop) {
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256] = {};
    std::vector<wchar_t> path(next.size() + 1), extra(next.size() + 1);
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path.data();
    uc.dwUrlPathLength = DWORD(path.size());
    uc.lpszExtraInfo = extra.data();   // la query (firma de los enlaces de assets) va aparte
    uc.dwExtraInfoLength = DWORD(extra.size());
    if (!WinHttpCrackUrl(next.c_str(), 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) break;
    if (hop == 0) first_host = host;
    const std::wstring object = std::wstring(path.data()) + extra.data();
    HINTERNET connect = WinHttpConnect(session, host, uc.nPort, 0);
    if (!connect) break;
    HINTERNET request = WinHttpOpenRequest(connect, L"GET", object.c_str(), nullptr, WINHTTP_NO_REFERER,
                                           WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    std::wstring location;
    bool redirect = false;
    if (request) {
      DWORD no_redirect = WINHTTP_DISABLE_REDIRECTS;
      WinHttpSetOption(request, WINHTTP_OPTION_DISABLE_FEATURE, &no_redirect, sizeof(no_redirect));
      const bool same_host = first_host == host;
      if (WinHttpSendRequest(request, same_host && !headers.empty() ? headers.c_str() : WINHTTP_NO_ADDITIONAL_HEADERS,
                             same_host && !headers.empty() ? DWORD(-1) : 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
          WinHttpReceiveResponse(request, nullptr)) {
        DWORD status = 0, len = sizeof(status);
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &len, WINHTTP_NO_HEADER_INDEX);
        answered = true;
        if (status != 200 && !(status >= 301 && status <= 308)) why = "HTTP " + std::to_string(status);
        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
          DWORD size = 0;
          WinHttpQueryHeaders(request, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, nullptr, &size,
                              WINHTTP_NO_HEADER_INDEX);
          location.resize(size / sizeof(wchar_t));
          if (size && WinHttpQueryHeaders(request, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                                          location.data(), &size, WINHTTP_NO_HEADER_INDEX)) {
            location.resize(size / sizeof(wchar_t));
            redirect = true;
          }
        } else if (status == 200) {
          std::ofstream file(out, std::ios::binary | (append ? std::ios::app : std::ios::trunc));
          long long total = 0;
          std::vector<char> chunk(1 << 20);
          bool ok = bool(file);
          while (ok) {
            DWORD read = 0;
            if (!WinHttpReadData(request, chunk.data(), DWORD(chunk.size()), &read)) {
              ok = false;
              break;
            }
            if (read == 0) break;   // fin del cuerpo
            file.write(chunk.data(), read);
            ok = bool(file);
            total += read;
            if (progress) progress(total);
          }
          file.close();
          if (ok && !file.fail()) written = total;
          else why = "descarga cortada o disco lleno";
        }
      } else {
        why = std::string(kModeName[mode]) + ": error " + std::to_string(GetLastError());
      }
      WinHttpCloseHandle(request);
    }
    WinHttpCloseHandle(connect);
    if (!redirect) break;
    next = location;
  }
  WinHttpCloseHandle(session);
  if (answered) break;
  }
  if (written < 0 && why.rfind("HTTP 4", 0) != 0) {   // corte, disco o red: curl (un 4xx no lo arregla otra via)
    REXLOG_WARN("dbz3 red: descarga por WinHTTP fallida ({}); se reintenta con curl", why);
    std::error_code ec;
    std::filesystem::resize_file(out, out_start, ec);   // fuera lo que dejo a medias en este fichero
    if (!append) std::filesystem::remove(out, ec);
    const std::filesystem::path tmp = out.string() + ".parte";
    std::filesystem::remove(tmp, ec);
    std::string cw;
    const long long n = CurlDownloadWin(url, std::string(headers.begin(), headers.end()), tmp, progress, nullptr, cw);
    if (n >= 0) {
      std::ifstream in(tmp, std::ios::binary);
      std::ofstream o(out, std::ios::binary | (append ? std::ios::app : std::ios::trunc));
      o << in.rdbuf();
      in.close();
      o.close();
      if (o) written = n;
      else why = "disco lleno al copiar";
    } else {
      why += ", " + cw;
    }
    std::filesystem::remove(tmp, ec);
  }
  if (written < 0) {
    REXLOG_WARN("dbz3 red: descarga fallida ({})", why);
    SetNetError(why);
  }
  return written;
}

#else

long long HttpDownloadReanudable(const std::string&, const std::string&, const std::filesystem::path&,
                                 const std::function<void(long long)>&, const std::atomic<bool>*) {
  return -1;   // los videos HD solo existen en Windows
}

std::string HttpGet(const wchar_t* host, const wchar_t* path, const wchar_t* headers) {
  std::string why;
  std::string body = CurlGet("https://" + Narrow(host) + Narrow(path), Narrow(headers), nullptr, why);
  if (body.empty()) {
    REXLOG_WARN("dbz3 red: no se pudo leer https://{}{} ({})", Narrow(host), Narrow(path), why);
    SetNetError(why);
  } else {
    SetNetError({});
  }
  return body;
}

namespace {
std::string GetRedirect(const wchar_t* host, const wchar_t* path) {
  std::string why, loc;
  CurlGet("https://" + Narrow(host) + Narrow(path), {}, &loc, why);
  return loc;
}
}  // namespace

// ponytail: sin progreso en Linux (curl escribe directo al fichero); add when a progress bar is needed there.
long long HttpDownload(const std::string& url, const std::wstring& headers, const std::filesystem::path& out,
                       bool append, const std::function<void(long long)>& progress) {
  const std::filesystem::path tmp = out.string() + ".curl";
  std::string cmd = "curl -sSfL --connect-timeout 15 -A dbz3-launcher/1.5 -o '" + tmp.string() + "' ";
  const std::string h(headers.begin(), headers.end());   // el token solo va al primer host (curl no lo reenvia)
  for (size_t i = 0; i < h.size();) {
    size_t e = h.find("\r\n", i);
    if (e == std::string::npos) e = h.size();
    if (e > i) cmd += "-H '" + h.substr(i, e - i) + "' ";
    i = e + 2;
  }
  cmd += "'" + url + "'";
  if (std::system(cmd.c_str()) != 0) {
    std::error_code ec;
    std::filesystem::remove(tmp, ec);
    SetNetError("curl: descarga fallida");
    return -1;
  }
  std::ifstream in(tmp, std::ios::binary);
  std::ofstream o(out, std::ios::binary | (append ? std::ios::app : std::ios::trunc));
  o << in.rdbuf();
  const long long n = (long long)in.tellg();
  in.close();
  o.close();
  std::error_code ec;
  const long long size = (long long)std::filesystem::file_size(tmp, ec);
  std::filesystem::remove(tmp, ec);
  if (!o) return -1;
  if (progress) progress(size);
  (void)n;
  return size;
}

#endif  // REX_PLATFORM_WIN32

std::string CurrentVersion() {
  static const std::string kVersion = []() -> std::string {
#if REX_PLATFORM_WIN32
    wchar_t path[MAX_PATH] = {};
    if (GetModuleFileNameW(GetModuleHandleW(nullptr), path, MAX_PATH)) {
      DWORD unused = 0;
      const DWORD size = GetFileVersionInfoSizeW(path, &unused);
      if (size) {
        std::vector<uint8_t> data(size);
        if (GetFileVersionInfoW(path, 0, size, data.data())) {
          VS_FIXEDFILEINFO* info = nullptr;
          UINT len = 0;
          if (VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &len) && info) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%d.%d.%d.%d", HIWORD(info->dwFileVersionMS),
                          LOWORD(info->dwFileVersionMS), HIWORD(info->dwFileVersionLS),
                          LOWORD(info->dwFileVersionLS));
            return buf;
          }
        }
      }
    }
#endif
#if !REX_PLATFORM_WIN32
    // D4-06: en Linux el ejecutable no lleva VERSIONINFO (version.rc solo se compila
    // en Windows). Las DLL del runtime publican su sello por cvar (rex/dbz3_build.h);
    // se usa como version del juego si esta disponible.
    const std::string runtime_build = rex::cvar::GetFlagByName("dbz3_runtime_build");
    if (!runtime_build.empty()) {
      return runtime_build;
    }
#endif
    return {};
  }();
  return kVersion;
}

std::string CurrentVersionLabel() {
  const std::string raw = CurrentVersion();
  if (raw.empty()) {
    return {};
  }
  const Version v = ParseVersion(raw);
  char buf[64];
  if (v.parts[3] > 0) {
    std::snprintf(buf, sizeof(buf), "%d.%d.%d.%d", v.parts[0], v.parts[1], v.parts[2], v.parts[3]);
  } else {
    std::snprintf(buf, sizeof(buf), "%d.%d.%d", v.parts[0], v.parts[1], v.parts[2]);
  }
  return buf;
}

void StartUpdateCheck() {
  if (g_autostarted.exchange(true)) {
    return;
  }
  RequestUpdateCheck();
}

void RequestUpdateCheck() {
  if (g_inflight.exchange(true)) {
    return;  // a request is already on its way; keep the current state
  }
  g_state.store(UpdateState::kChecking, std::memory_order_release);
  try {
  std::thread([]() {
    struct ReleaseInflight {
      ~ReleaseInflight() { g_inflight.store(false, std::memory_order_release); }
    } release;
    try {
    const bool strict = REXCVAR_GET(dbz3_actualizacion_completa);
#if REX_PLATFORM_WIN32
    const std::string body = GetAnyRoute(kApiHost, kApiPath, nullptr, nullptr, strict);
#else
    const std::string body = HttpGet(kApiHost, kApiPath);
#endif
    std::string tag = JsonStringField(body, "tag_name");
    std::string url = JsonStringField(body, "html_url");
    if (strict && !ReleaseMatches(tag, url)) tag.clear();
    if (tag.empty()) {   // API agotada (60/hora por IP compartida) o bloqueada: la pagina publica redirige al tag
      const std::string loc = GetRedirect(L"github.com", L"/novapowers0/DBZ-Budokai-3-HD-Collection/releases/latest");
      const size_t at = loc.rfind("/tag/");
      if (at != std::string::npos) {
        tag = loc.substr(at + 5);
        url = loc;
      }
    }
    if (tag.empty() || url.empty() || (strict && !ReleaseMatches(tag, url))) {
      if (strict && LastNetworkError().empty()) SetNetError("GitHub: respuesta de version incompleta");
      g_state.store(UpdateState::kFailed, std::memory_order_release);
      return;
    }
    const std::string latest = StripTag(tag);
    {
      std::lock_guard<std::mutex> lock(g_mutex);
      g_latest_version = latest;
      g_latest_url = url;
    }
    const std::string current = CurrentVersion();
    const bool newer = current.empty() || VersionNewer(latest, current);
    g_state.store(newer ? UpdateState::kAvailable : UpdateState::kUpToDate,
                  std::memory_order_release);
    } catch (...) {
      g_state.store(UpdateState::kFailed, std::memory_order_release);
    }
  }).detach();
  } catch (...) {
    g_state.store(UpdateState::kFailed, std::memory_order_release);
    g_inflight.store(false, std::memory_order_release);
  }
}

UpdateState GetUpdateState() {
  return g_state.load(std::memory_order_acquire);
}

std::string LatestVersion() {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_latest_version;
}

std::string LatestReleaseUrl() {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_latest_url;
}
// --- Installed-file consistency ---------------------------------------------
// See the header for why: a user who updates by copying only some of the files
// ends up with a build that cannot be identified from its log, and the report
// becomes unactionable. Reading each component's VERSIONINFO (once, cached)
// makes a mixed install obvious both in the log and on screen.

namespace {

#if REX_PLATFORM_WIN32

std::string FileVersionString(const std::wstring& path) {
  DWORD unused = 0;
  const DWORD size = GetFileVersionInfoSizeW(path.c_str(), &unused);
  if (size == 0) {
    return {};
  }
  std::vector<uint8_t> data(size);
  if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data())) {
    return {};
  }
  VS_FIXEDFILEINFO* info = nullptr;
  UINT len = 0;
  if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &len) || !info) {
    return {};
  }
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%d.%d.%d.%d", HIWORD(info->dwFileVersionMS),
                LOWORD(info->dwFileVersionMS), HIWORD(info->dwFileVersionLS),
                LOWORD(info->dwFileVersionLS));
  return buf;
}

// Directory of the running executable (where the launcher and the DLLs live).
std::wstring ExeDirectory() {
  wchar_t path[MAX_PATH] = {};
  if (!GetModuleFileNameW(GetModuleHandleW(nullptr), path, MAX_PATH)) {
    return {};
  }
  std::wstring dir(path);
  const size_t slash = dir.find_last_of(L"\\/");
  if (slash != std::wstring::npos) {
    dir.resize(slash + 1);
  }
  return dir;
}

// VERSIONINFO of a file that sits next to the executable (empty when the file
// has no version resource, which is the case for the ReXGlue runtime DLLs).
std::string DllFileVersion(const char* file_name) {
  const int needed = MultiByteToWideChar(CP_UTF8, 0, file_name, -1, nullptr, 0);
  std::wstring wide(needed > 0 ? size_t(needed) : 0, L'\0');
  if (needed > 0) {
    MultiByteToWideChar(CP_UTF8, 0, file_name, -1, wide.data(), needed);
    wide.resize(size_t(needed - 1));
  }
  return FileVersionString(ExeDirectory() + wide);
}

// Real OS version. GetVersionExW lies unless the process is manifested for the// newest Windows, so RtlGetVersion (ntdll) is used instead -- it is what a
// support log needs to be useful.
std::string OsVersionString() {
  struct OsVersionInfo {
    ULONG size;
    ULONG major;
    ULONG minor;
    ULONG build;
    ULONG platform_id;
    wchar_t csd[128];
  };
  using RtlGetVersionFn = LONG(WINAPI*)(OsVersionInfo*);
  OsVersionInfo info = {};
  info.size = sizeof(info);
  HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
  auto rtl_get_version =
      ntdll ? reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion")) : nullptr;
  if (!rtl_get_version || rtl_get_version(&info) != 0) {
    return "?";
  }
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%lu.%lu.%lu", info.major, info.minor, info.build);
  return buf;
}

uint64_t TotalRamMb() {
  MEMORYSTATUSEX status = {};
  status.dwLength = sizeof(status);
  if (!GlobalMemoryStatusEx(&status)) {
    return 0;
  }
  return status.ullTotalPhys >> 20;
}

#else

std::string DllFileVersion(const char*) { return {}; }

#endif  // REX_PLATFORM_WIN32

// Name of the component that does not match the executable, filled by the probe
// inside InstalledComponents() (empty when the install is consistent).
std::string g_component_mismatch;

// Logs one line with everything a support report needs to be actionable without
// a second round trip (OS, RAM, versions of every installed component) plus a
// warning when they do not match.
void LogEnvironmentOnce(const std::vector<InstalledComponent>& components,
                        const std::string& mismatch) {
  std::string line = "dbz3: entorno os=";
#if REX_PLATFORM_WIN32
  line += OsVersionString();
  const uint64_t ram_mb = TotalRamMb();
  if (ram_mb) {
    line += " ram=" + std::to_string(ram_mb) + "MB";
  }
#else
  line += "linux " + LinuxEnvSummary();   // distro, nucleo, RAM, sesion grafica, Steam/Flatpak (linux_env.h)
#endif
  for (const InstalledComponent& component : components) {
    line += " " + component.file_name + "=";
    line += component.version.empty() ? "?" : component.version;
  }
  REXLOG_INFO("{}", line);
  if (!mismatch.empty()) {
    REXLOG_WARN(
        "dbz3: aviso - instalacion mixta: {0} no coincide con dbz3.exe (o es de una version "
        "que no se puede identificar) - al actualizar hay que reemplazar TODOS los ficheros: "
        "descomprime el zip completo en una carpeta nueva (o copia el exe Y las DLLs)",
        mismatch);
  }
}

}  // namespace

const std::vector<InstalledComponent>& InstalledComponents() {
  static std::vector<InstalledComponent> components;
  static bool probed = false;
  if (probed) {
    return components;
  }
  probed = true;
  // The runtime DLLs carry no VERSIONINFO, so each one publishes its build stamp
  // as a cvar of its own (`dbz3_gpu_build` / `dbz3_runtime_build`, defined in
  // rex/dbz3_build.h and bumped together with src/version.rc). The cvar registry
  // is shared between the exe and the DLLs, so reading them from here is enough.
#if REX_PLATFORM_WIN32
  components.push_back({"dbz3.exe", CurrentVersion(), true});
#else
  components.push_back({"dbz3", CurrentVersion(), true});
#endif
  components.push_back({"rexgpu-xenos", rex::cvar::GetFlagByName("dbz3_gpu_build"), true});
  components.push_back({"rexruntime", rex::cvar::GetFlagByName("dbz3_runtime_build"), true});
#if REX_PLATFORM_WIN32
  components.push_back({"amd_fidelityfx_dx12.dll", DllFileVersion("amd_fidelityfx_dx12.dll"),
                        false});
#endif
  // Major.minor.patch must match the executable; a repack build number
  // (1.2.4.1 vs 1.2.4.0) is not a mismatch. A component that cannot be
  // identified at all (an older build, which has no stamp) counts as a mismatch
  // too: that is exactly the "new exe over an old folder" case.
  const std::string reference = components[0].version;
  if (!reference.empty()) {
    const Version ref = ParseVersion(reference);
    for (const InstalledComponent& component : components) {
      if (!component.must_match) {
        continue;
      }
      if (component.version.empty()) {
        g_component_mismatch = component.file_name;
        break;
      }
      const Version v = ParseVersion(component.version);
      if (v.parts[0] != ref.parts[0] || v.parts[1] != ref.parts[1] ||
          v.parts[2] != ref.parts[2]) {   // el 4.o numero (repack) no cuenta, como dice el comentario
        g_component_mismatch = component.file_name;
        break;
      }
    }
  }
  LogEnvironmentOnce(components, g_component_mismatch);
  return components;
}

std::string InstalledVersionMismatch() {
  InstalledComponents();
  return g_component_mismatch;
}

#if !REX_PLATFORM_WIN32
// fork+exec de xdg-open sin pasar por /bin/sh; un hilo recoge al hijo para no dejar zombis.
static void SpawnXdgOpen(const std::string& arg) {
  const pid_t pid = fork();
  if (pid == 0) {
    execlp("xdg-open", "xdg-open", arg.c_str(), static_cast<char*>(nullptr));
    _exit(127);   // sin xdg-open: no hace nada, como antes
  }
  if (pid > 0) {
    std::thread([pid] { int st = 0; waitpid(pid, &st, 0); }).detach();
  }
}
#endif

void OpenUrl(const std::string& url) {
  // Solo https: los enlaces de autor vienen del catalogo de Nova's Mods y un texto como
  // "C:\algo.exe" no debe poder abrir un fichero local.
  if (url.rfind("https://", 0) != 0) {
    return;
  }
#if REX_PLATFORM_WIN32
  ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
  SpawnXdgOpen(url);   // argv directo, sin shell
#endif
}

void OpenFolder(const std::filesystem::path& dir) {
#if REX_PLATFORM_WIN32
  std::system(("explorer \"" + dir.string() + "\"").c_str());   // identico a los 7 botones de antes
#else
  SpawnXdgOpen(dir.string());
#endif
}

bool HttpGetUrl(const std::string& url, std::string& body) {
  body.clear();
  if (url.rfind("http://", 0) == 0) {   // solo para el servidor falso de las pruebas
    std::string why;
    body = CurlGet(url, {}, nullptr, why);
    SetNetError(why);
    return why.empty();
  }
  if (url.rfind("https://", 0) != 0) return false;
  const size_t slash = url.find('/', 8);
  const std::string host = url.substr(8, slash == std::string::npos ? std::string::npos : slash - 8);
  const std::string path = slash == std::string::npos ? "/" : url.substr(slash);
  body = HttpGet(std::wstring(host.begin(), host.end()).c_str(), std::wstring(path.begin(), path.end()).c_str());
  return LastNetworkError().empty();
}

// ============================================================================
// X2: seguridad del jugador: SHA-256, manifiesto, staging verificado y
// respaldo/restauracion de ajustes, partidas y mods.
// ============================================================================

namespace {

namespace fs = std::filesystem;

inline uint32_t Rotr32(uint32_t x, unsigned n) { return (x >> n) | (x << (32 - n)); }

constexpr uint32_t kSha256K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};

struct Sha256Ctx {
  uint32_t h[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                   0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
  uint64_t total = 0;
  uint8_t buf[64] = {};
  size_t buflen = 0;

  void Block(const uint8_t* p) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
      w[i] = (uint32_t(p[i * 4]) << 24) | (uint32_t(p[i * 4 + 1]) << 16) |
             (uint32_t(p[i * 4 + 2]) << 8) | uint32_t(p[i * 4 + 3]);
    }
    for (int i = 16; i < 64; ++i) {
      const uint32_t s0 = Rotr32(w[i - 15], 7) ^ Rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
      const uint32_t s1 = Rotr32(w[i - 2], 17) ^ Rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; ++i) {
      const uint32_t s1 = Rotr32(e, 6) ^ Rotr32(e, 11) ^ Rotr32(e, 25);
      const uint32_t ch = (e & f) ^ (~e & g);
      const uint32_t t1 = hh + s1 + ch + kSha256K[i] + w[i];
      const uint32_t s0 = Rotr32(a, 2) ^ Rotr32(a, 13) ^ Rotr32(a, 22);
      const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
      const uint32_t t2 = s0 + maj;
      hh = g;
      g = f;
      f = e;
      e = d + t1;
      d = c;
      c = b;
      b = a;
      a = t1 + t2;
    }
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
    h[4] += e;
    h[5] += f;
    h[6] += g;
    h[7] += hh;
  }

  void Update(const uint8_t* data, size_t n) {
    total += n;
    while (n > 0) {
      const size_t take = std::min(n, sizeof(buf) - buflen);
      std::memcpy(buf + buflen, data, take);
      buflen += take;
      data += take;
      n -= take;
      if (buflen == sizeof(buf)) {
        Block(buf);
        buflen = 0;
      }
    }
  }

  void Final(uint8_t out[32]) {
    const uint64_t bits = total * 8;
    const uint8_t one = 0x80;
    Update(&one, 1);
    const uint8_t zero = 0;
    while (buflen != 56) Update(&zero, 1);
    uint8_t len[8];
    for (int i = 0; i < 8; ++i) len[i] = uint8_t(bits >> (56 - i * 8));
    Update(len, 8);
    for (int i = 0; i < 8; ++i) {
      out[i * 4] = uint8_t(h[i] >> 24);
      out[i * 4 + 1] = uint8_t(h[i] >> 16);
      out[i * 4 + 2] = uint8_t(h[i] >> 8);
      out[i * 4 + 3] = uint8_t(h[i]);
    }
  }
};

std::string HexLower(const uint8_t* bytes, size_t n) {
  static const char kHex[] = "0123456789abcdef";
  std::string out;
  out.resize(n * 2);
  for (size_t i = 0; i < n; ++i) {
    out[i * 2] = kHex[bytes[i] >> 4];
    out[i * 2 + 1] = kHex[bytes[i] & 0x0f];
  }
  return out;
}

std::string TrimCopy(std::string s) {
  size_t b = 0;
  while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
  size_t e = s.size();
  while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
  return s.substr(b, e - b);
}

std::string LowerCopy(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

bool IsSha256Hex(const std::string& s) {
  if (s.size() != 64) return false;
  for (char c : s) {
    if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
  }
  return true;
}

bool ParseU64Digits(const std::string& s, unsigned long long& out) {
  if (s.empty()) return false;
  unsigned long long v = 0;
  for (char c : s) {
    if (c < '0' || c > '9') return false;
    const unsigned long long d = static_cast<unsigned long long>(c - '0');
    if (v > (std::numeric_limits<unsigned long long>::max() - d) / 10) return false;
    v = v * 10 + d;
  }
  out = v;
  return true;
}

bool ParseBoolText(const std::string& v, bool& out) {
  const std::string s = LowerCopy(v);
  if (s == "1" || s == "true" || s == "yes" || s == "on") { out = true; return true; }
  if (s == "0" || s == "false" || s == "no" || s == "off") { out = false; return true; }
  return false;
}

bool SafeArtifactName(const std::string& name) {
  if (name.empty() || name == "." || name == "..") return false;
  if (name.find('/') != std::string::npos || name.find('\\') != std::string::npos) return false;
  if (name.find(':') != std::string::npos) return false;
  for (unsigned char c : name) {
    if (c < 0x20) return false;
  }
  return true;
}

std::vector<std::string> SplitChar(const std::string& s, char sep) {
  std::vector<std::string> out;
  size_t start = 0;
  for (;;) {
    const size_t p = s.find(sep, start);
    if (p == std::string::npos) {
      out.push_back(s.substr(start));
      break;
    }
    out.push_back(s.substr(start, p - start));
    start = p + 1;
  }
  return out;
}

UpdateVerifyResult MakeStatus(UpdateArtifactStatus status, std::string detail = {}) {
  UpdateVerifyResult r;
  r.status = status;
  r.detail = std::move(detail);
  return r;
}

// --- Respaldo: utilidades de rutas y copia -----------------------------------

fs::path PathFromUtf8(const std::string& s) {
  return fs::path(std::u8string(s.begin(), s.end()));
}

std::string PathToUtf8(const fs::path& p) {
  const std::u8string u = p.generic_u8string();
  return std::string(reinterpret_cast<const char*>(u.data()), u.size());
}

bool SafeRelPath(const std::string& rel) {
  if (rel.empty() || rel.front() == '/') return false;
  if (rel.find('\\') != std::string::npos || rel.find(':') != std::string::npos) return false;
  if (rel.find('\t') != std::string::npos || rel.find('\n') != std::string::npos ||
      rel.find('\r') != std::string::npos)
    return false;
  for (const std::string& part : SplitChar(rel, '/')) {
    if (part.empty() || part == "." || part == "..") return false;
  }
  return true;
}

bool IsSameOrUnder(const fs::path& child, const fs::path& parent) {
  if (child.empty() || parent.empty()) return false;
  std::error_code ec;
  fs::path c = fs::weakly_canonical(child, ec);
  if (ec) c = fs::absolute(child, ec).lexically_normal();
  fs::path p = fs::weakly_canonical(parent, ec);
  if (ec) p = fs::absolute(parent, ec).lexically_normal();
  auto ci = c.begin();
  for (auto pi = p.begin(); pi != p.end(); ++pi, ++ci) {
    if (ci == c.end() || *ci != *pi) return false;
  }
  return true;
}

bool CopyFileChecked(const fs::path& from, const fs::path& to, std::string* error) {
  std::error_code ec;
  if (!to.parent_path().empty()) fs::create_directories(to.parent_path(), ec);
  if (ec) {
    if (error) *error = "create_directories: " + ec.message();
    return false;
  }
  fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
  if (ec) {
    if (error) *error = "copy_file: " + ec.message();
    return false;
  }
  return true;
}

bool CopyTreeOrFile(const fs::path& from, const fs::path& to, std::string* error) {
  std::error_code ec;
  if (fs::is_regular_file(from, ec)) return CopyFileChecked(from, to, error);
  if (!fs::is_directory(from, ec)) {
    if (error) *error = "origen no regular: " + PathToUtf8(from);
    return false;
  }
  fs::create_directories(to, ec);
  if (ec) {
    if (error) *error = "create_directories: " + ec.message();
    return false;
  }
  for (fs::recursive_directory_iterator it(from, fs::directory_options::skip_permission_denied, ec), end;
       !ec && it != end; it.increment(ec)) {
    const fs::path rel = it->path().lexically_relative(from);
    if (it->is_directory(ec)) {
      fs::create_directories(to / rel, ec);
      if (ec) {
        if (error) *error = "create_directories: " + ec.message();
        return false;
      }
    } else if (it->is_regular_file(ec)) {
      if (!CopyFileChecked(it->path(), to / rel, error)) return false;
    }
  }
  if (ec) {
    if (error) *error = "recorrido: " + ec.message();
    return false;
  }
  return true;
}

bool MoveAside(const fs::path& src, const fs::path& dst, std::string* error) {
  std::error_code ec;
  if (!fs::exists(src, ec)) return !ec;
  if (ec) {
    if (error) *error = "exists: " + ec.message();
    return false;
  }
  if (!dst.parent_path().empty()) fs::create_directories(dst.parent_path(), ec);
  if (ec) {
    if (error) *error = "create_directories: " + ec.message();
    return false;
  }
  fs::rename(src, dst, ec);
  if (!ec) return true;
  ec.clear();
  if (!CopyTreeOrFile(src, dst, error)) return false;
  fs::remove_all(src, ec);
  if (ec) {
    if (error) *error = "remove_all tras copiar: " + ec.message();
    return false;
  }
  return true;
}

struct BackupEntry {
  std::string kind;
  std::string rel;
  std::string sha;
  unsigned long long size = 0;
};

struct BackupManifest {
  bool present_settings = false;
  bool present_user_data = false;
  bool present_mods = false;
  std::vector<BackupEntry> entries;
};

const char* KindFolder(const std::string& kind) {
  if (kind == "settings") return "settings";
  if (kind == "user_data") return "user_data";
  if (kind == "mods") return "mods";
  return nullptr;
}

bool KindPresent(const BackupManifest& m, const std::string& kind, bool& out) {
  if (kind == "settings") { out = m.present_settings; return true; }
  if (kind == "user_data") { out = m.present_user_data; return true; }
  if (kind == "mods") { out = m.present_mods; return true; }
  return false;
}

fs::path KindDest(const PlayerDataPaths& paths, const std::string& kind) {
  if (kind == "settings") return paths.settings_file;
  if (kind == "user_data") return paths.user_data_dir;
  if (kind == "mods") return paths.mods_dir;
  return {};
}

bool WriteBackupManifest(const fs::path& dir, const BackupManifest& m, std::string* error) {
  const fs::path tmp = dir / "manifest.txt.tmp";
  const fs::path final_path = dir / "manifest.txt";
  unsigned long long total = 0;
  for (const auto& e : m.entries) total += e.size;
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) {
      if (error) *error = "no se pudo escribir manifest.txt";
      return false;
    }
    out << "dbz3-backup-v1\n";
    out << "present_settings=" << (m.present_settings ? 1 : 0) << "\n";
    out << "present_user_data=" << (m.present_user_data ? 1 : 0) << "\n";
    out << "present_mods=" << (m.present_mods ? 1 : 0) << "\n";
    for (const auto& e : m.entries) {
      out << "F\t" << e.kind << "\t" << e.rel << "\t" << e.sha << "\t" << e.size << "\n";
    }
    out << "files=" << m.entries.size() << "\n";
    out << "bytes=" << total << "\n";
    out << "complete=1\n";
    out.close();
    if (!out) {
      if (error) *error = "no se pudo cerrar manifest.txt";
      return false;
    }
  }
  std::error_code ec;
  fs::rename(tmp, final_path, ec);
  if (ec) {
    fs::remove(final_path, ec);
    ec.clear();
    fs::rename(tmp, final_path, ec);
  }
  if (ec) {
    if (error) *error = "rename manifest.txt: " + ec.message();
    return false;
  }
  return true;
}

bool LoadBackupManifest(const fs::path& dir, BackupManifest& out, bool verify_hashes,
                        std::string* error) {
  out = {};
  std::ifstream in(dir / "manifest.txt", std::ios::binary);
  if (!in) {
    if (error) *error = "falta manifest.txt";
    return false;
  }
  std::string line;
  if (!std::getline(in, line)) {
    if (error) *error = "manifest.txt vacio";
    return false;
  }
  if (!line.empty() && line.back() == '\r') line.pop_back();
  if (line != "dbz3-backup-v1") {
    if (error) *error = "cabecera de respaldo desconocida";
    return false;
  }
  bool complete = false;
  bool have_files = false, have_bytes = false;
  unsigned long long declared_files = 0, declared_bytes = 0;
  int settings_entries = 0;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;
    if (line.rfind("F\t", 0) == 0) {
      const auto parts = SplitChar(line, '\t');
      if (parts.size() != 5) {
        if (error) *error = "linea de archivo invalida";
        return false;
      }
      BackupEntry e;
      e.kind = parts[1];
      e.rel = parts[2];
      e.sha = LowerCopy(parts[3]);
      if (!KindFolder(e.kind) || !SafeRelPath(e.rel) || !IsSha256Hex(e.sha) ||
          !ParseU64Digits(parts[4], e.size)) {
        if (error) *error = "entrada de respaldo invalida";
        return false;
      }
      bool present = false;
      KindPresent(out, e.kind, present);
      if (!present) {
        if (error) *error = "archivo en una fuente marcada como ausente";
        return false;
      }
      if (e.kind == "settings" && ++settings_entries > 1) {
        if (error) *error = "demasiados archivos de ajustes";
        return false;
      }
      for (const auto& prev : out.entries) {
        if (prev.kind == e.kind && prev.rel == e.rel) {
          if (error) *error = "entrada duplicada";
          return false;
        }
      }
      out.entries.push_back(std::move(e));
    } else if (line.rfind("present_settings=", 0) == 0) {
      if (line.substr(17) == "1") out.present_settings = true;
      else if (line.substr(17) != "0") { if (error) *error = "present_settings invalido"; return false; }
    } else if (line.rfind("present_user_data=", 0) == 0) {
      if (line.substr(18) == "1") out.present_user_data = true;
      else if (line.substr(18) != "0") { if (error) *error = "present_user_data invalido"; return false; }
    } else if (line.rfind("present_mods=", 0) == 0) {
      if (line.substr(13) == "1") out.present_mods = true;
      else if (line.substr(13) != "0") { if (error) *error = "present_mods invalido"; return false; }
    } else if (line.rfind("files=", 0) == 0) {
      if (!ParseU64Digits(line.substr(6), declared_files)) { if (error) *error = "files invalido"; return false; }
      have_files = true;
    } else if (line.rfind("bytes=", 0) == 0) {
      if (!ParseU64Digits(line.substr(6), declared_bytes)) { if (error) *error = "bytes invalido"; return false; }
      have_bytes = true;
    } else if (line == "complete=1") {
      complete = true;
    } else {
      if (error) *error = "linea desconocida en manifest.txt";
      return false;
    }
  }
  if (!complete || !have_files || !have_bytes || declared_files != out.entries.size()) {
    if (error) *error = "respaldo incompleto";
    return false;
  }
  unsigned long long total = 0;
  for (const auto& e : out.entries) total += e.size;
  if (total != declared_bytes) {
    if (error) *error = "bytes del respaldo no coinciden";
    return false;
  }
  if (out.present_settings != (settings_entries == 1)) {
    if (error) *error = "estado de ajustes incoherente";
    return false;
  }
  if (!verify_hashes) return true;
  for (const auto& e : out.entries) {
    const fs::path file = dir / KindFolder(e.kind) / PathFromUtf8(e.rel);
    std::error_code ec;
    if (!fs::is_regular_file(file, ec)) {
      if (error) *error = "falta archivo del respaldo: " + e.rel;
      return false;
    }
    const auto size = fs::file_size(file, ec);
    if (ec || size != e.size) {
      if (error) *error = "tamano distinto en el respaldo: " + e.rel;
      return false;
    }
    const std::string actual = Sha256File(file);
    if (actual.empty() || actual != e.sha) {
      if (error) *error = "SHA-256 distinto en el respaldo: " + e.rel;
      return false;
    }
  }
  return true;
}

bool ApplyBackupSnapshot(const fs::path& backup_dir, const BackupManifest& m,
                         const PlayerDataPaths& paths, const fs::path& apartados,
                         std::string& error) {
  for (const char* kind : {"settings", "user_data", "mods"}) {
    const std::string k(kind);
    bool present = false;
    KindPresent(m, k, present);
    const fs::path dest = KindDest(paths, k);
    if (dest.empty()) continue;
    std::error_code ec;
    if (fs::exists(dest, ec)) {
      if (ec || !MoveAside(dest, apartados / k, &error)) {
        if (error.empty()) error = "no se pudo apartar " + k + ": " + ec.message();
        return false;
      }
    }
    if (!present) continue;
    if (k == "settings") {
      const BackupEntry* entry = nullptr;
      for (const auto& e : m.entries)
        if (e.kind == "settings") entry = &e;
      if (!entry) {
        error = "respaldo sin archivo de ajustes";
        return false;
      }
      if (!CopyFileChecked(backup_dir / "settings" / PathFromUtf8(entry->rel), dest, &error)) return false;
    } else {
      fs::create_directories(dest, ec);
      if (ec) {
        error = "create_directories: " + ec.message();
        return false;
      }
      for (const auto& e : m.entries) {
        if (e.kind != k) continue;
        if (!CopyFileChecked(backup_dir / KindFolder(k) / PathFromUtf8(e.rel),
                             dest / PathFromUtf8(e.rel), &error))
          return false;
      }
    }
  }
  for (const auto& e : m.entries) {
    const fs::path dest = e.kind == "settings" ? KindDest(paths, e.kind)
                                               : KindDest(paths, e.kind) / PathFromUtf8(e.rel);
    std::error_code ec;
    const auto size = fs::file_size(dest, ec);
    const std::string actual = Sha256File(dest);
    if (ec || size != e.size || actual.empty() || actual != e.sha) {
      error = "verificacion tras restaurar fallo: " + e.rel;
      return false;
    }
  }
  return true;
}

}  // namespace

std::string Sha256Hex(const void* data, size_t size) {
  Sha256Ctx ctx;
  if (data && size) ctx.Update(static_cast<const uint8_t*>(data), size);
  uint8_t out[32];
  ctx.Final(out);
  return HexLower(out, sizeof(out));
}

std::string Sha256String(const std::string& bytes) {
  return Sha256Hex(bytes.data(), bytes.size());
}

std::string Sha256File(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return {};
  Sha256Ctx ctx;
  std::vector<char> chunk(1 << 20);
  while (in) {
    in.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
    const std::streamsize got = in.gcount();
    if (got > 0) ctx.Update(reinterpret_cast<const uint8_t*>(chunk.data()), static_cast<size_t>(got));
  }
  if (in.bad()) return {};
  uint8_t out[32];
  ctx.Final(out);
  return HexLower(out, sizeof(out));
}

bool ParseUpdateManifest(const std::string& text, UpdateManifest& out, std::string* error) {
  out = {};
  bool have_version = false;
  bool have_format = false;
  std::vector<std::string> names;
  size_t start = 0;
  int line_no = 0;
  while (start <= text.size()) {
    const size_t nl = text.find('\n', start);
    std::string line = text.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    ++line_no;
    if (nl == std::string::npos) start = text.size() + 1;
    else start = nl + 1;
    const std::string t = TrimCopy(line);
    if (t.empty() || t.front() == '#') continue;
    const size_t eq = t.find('=');
    if (eq == std::string::npos) {
      if (error) *error = "linea " + std::to_string(line_no) + " sin '='";
      out = {};
      return false;
    }
    const std::string key = LowerCopy(TrimCopy(t.substr(0, eq)));
    const std::string value = TrimCopy(t.substr(eq + 1));
    if (key == "version") {
      if (value.empty()) {
        if (error) *error = "version vacia";
        out = {};
        return false;
      }
      out.version = value;
      have_version = true;
    } else if (key == "channel") {
      if (value.empty()) {
        if (error) *error = "channel vacio";
        out = {};
        return false;
      }
      out.channel = value;
    } else if (key == "format") {
      unsigned long long v = 0;
      if (!ParseU64Digits(value, v) || v != 1) {
        if (error) *error = "formato de manifiesto no admitido";
        out = {};
        return false;
      }
      out.format = 1;
      have_format = true;
    } else if (key == "require_sha256") {
      if (!ParseBoolText(value, out.require_sha256)) {
        if (error) *error = "require_sha256 invalido";
        out = {};
        return false;
      }
    } else if (key == "file" || key == "artifact") {
      const auto parts = SplitChar(value, '|');
      if (parts.size() < 2 || parts.size() > 4) {
        if (error) *error = "linea file invalida";
        out = {};
        return false;
      }
      UpdateArtifact a;
      a.name = TrimCopy(parts[0]);
      a.sha256 = LowerCopy(TrimCopy(parts[1]));
      if (!SafeArtifactName(a.name)) {
        if (error) *error = "nombre de archivo invalido en el manifiesto";
        out = {};
        return false;
      }
      if (!a.sha256.empty() && !IsSha256Hex(a.sha256)) {
        if (error) *error = "SHA-256 mal formado en el manifiesto";
        out = {};
        return false;
      }
      if (parts.size() >= 3 && !TrimCopy(parts[2]).empty()) {
        if (!ParseU64Digits(TrimCopy(parts[2]), a.size)) {
          if (error) *error = "tamano invalido en el manifiesto";
          out = {};
          return false;
        }
      }
      if (parts.size() == 4) a.url = TrimCopy(parts[3]);
      if (std::find(names.begin(), names.end(), a.name) != names.end()) {
        if (error) *error = "archivo duplicado en el manifiesto";
        out = {};
        return false;
      }
      names.push_back(a.name);
      out.files.push_back(std::move(a));
    } else {
      if (error) *error = "clave desconocida en el manifiesto: " + key;
      out = {};
      return false;
    }
  }
  if (!have_version || out.files.empty()) {
    if (error) *error = "manifiesto sin version o sin archivos";
    out = {};
    return false;
  }
  // Si hay version, el formato implicito es el 1; have_format solo comprueba
  // que, si aparece, sea el admitido.
  (void)have_format;
  return true;
}

UpdateVerifyResult VerifyUpdateArtifact(const std::filesystem::path& artifact,
                                        const UpdateManifest& manifest,
                                        const std::string& artifact_name) {
  const UpdateArtifact* entry = nullptr;
  for (const auto& f : manifest.files) {
    if (f.name == artifact_name) {
      entry = &f;
      break;
    }
  }
  if (!entry) return MakeStatus(UpdateArtifactStatus::kNotInManifest, "not in manifest");
  UpdateVerifyResult r;
  r.expected_sha256 = LowerCopy(entry->sha256);
  r.expected_size = entry->size;
  std::error_code ec;
  if (!fs::is_regular_file(artifact, ec)) {
    r.status = UpdateArtifactStatus::kMissingFile;
    r.detail = ec ? ec.message() : "missing";
    return r;
  }
  const auto actual_size = fs::file_size(artifact, ec);
  if (ec) {
    r.status = UpdateArtifactStatus::kIoError;
    r.detail = ec.message();
    return r;
  }
  r.actual_size = static_cast<unsigned long long>(actual_size);
  if (r.actual_size == 0) {
    r.status = UpdateArtifactStatus::kEmptyFile;
    r.detail = "empty";
    return r;
  }
  if (r.expected_sha256.empty()) {
    if (manifest.require_sha256) {
      r.status = UpdateArtifactStatus::kHashMissing;
      r.detail = "sha256 required by manifest";
      return r;
    }
    if (r.expected_size != 0 && r.actual_size != r.expected_size) {
      r.status = UpdateArtifactStatus::kSizeMismatch;
      r.detail = "size mismatch";
      return r;
    }
    r.actual_sha256 = Sha256File(artifact);
    if (r.actual_sha256.empty()) {
      r.status = UpdateArtifactStatus::kIoError;
      r.detail = "could not read file";
      return r;
    }
    r.status = UpdateArtifactStatus::kOk;
    r.verified = false;
    r.detail = "sha256 not required";
    return r;
  }
  if (!IsSha256Hex(r.expected_sha256)) {
    r.status = UpdateArtifactStatus::kHashMalformed;
    r.detail = "malformed sha256";
    return r;
  }
  if (r.expected_size != 0 && r.actual_size != r.expected_size) {
    r.status = UpdateArtifactStatus::kSizeMismatch;
    r.detail = "size mismatch";
    return r;
  }
  r.actual_sha256 = Sha256File(artifact);
  if (r.actual_sha256.empty()) {
    r.status = UpdateArtifactStatus::kIoError;
    r.detail = "could not read file";
    return r;
  }
  if (r.actual_sha256 != r.expected_sha256) {
    r.status = UpdateArtifactStatus::kHashMismatch;
    r.detail = "sha256 mismatch";
    return r;
  }
  r.status = UpdateArtifactStatus::kOk;
  r.verified = true;
  return r;
}

UpdateVerifyResult VerifyUpdateArtifactHash(const std::filesystem::path& artifact,
                                            const std::string& sha256,
                                            unsigned long long size) {
  UpdateManifest m;
  m.version = "0";
  m.require_sha256 = true;
  const std::string name = PathToUtf8(artifact.filename()).empty()
                               ? std::string("artifact")
                               : PathToUtf8(artifact.filename());
  UpdateArtifact a;
  a.name = name;
  a.sha256 = sha256;
  a.size = size;
  m.files.push_back(std::move(a));
  return VerifyUpdateArtifact(artifact, m, name);
}

UpdateVerifyResult StageVerifiedUpdate(const std::filesystem::path& artifact,
                                       const UpdateVerifyResult& check,
                                       const std::filesystem::path& staging_dir,
                                       const std::string& artifact_name,
                                       std::filesystem::path* staged_path) {
  if (staged_path) staged_path->clear();
  if (!check.ok()) return check;
  if (!SafeArtifactName(artifact_name)) {
    return MakeStatus(UpdateArtifactStatus::kIoError, "invalid artifact name");
  }
  if (check.expected_sha256.empty() || !IsSha256Hex(check.expected_sha256)) {
    UpdateVerifyResult r = MakeStatus(UpdateArtifactStatus::kHashMissing, "no sha256 to verify staged copy");
    r.verified = false;
    return r;
  }
  std::error_code ec;
  fs::create_directories(staging_dir, ec);
  if (ec) return MakeStatus(UpdateArtifactStatus::kIoError, "create staging dir: " + ec.message());
  const fs::path final_path = staging_dir / PathFromUtf8(artifact_name);
  fs::path tmp = final_path;
  tmp += ".parte";
  fs::remove(tmp, ec);
  ec.clear();
  if (!CopyFileChecked(artifact, tmp, nullptr)) {
    return MakeStatus(UpdateArtifactStatus::kIoError, "copy to staging failed");
  }
  UpdateVerifyResult v = VerifyUpdateArtifactHash(tmp, check.expected_sha256, check.expected_size);
  if (!v.ok()) {
    std::error_code rec;
    fs::remove(tmp, rec);
    v.detail = "staged copy rejected: " + v.detail;
    return v;
  }
  fs::remove(final_path, ec);
  ec.clear();
  fs::rename(tmp, final_path, ec);
  if (ec) {
    std::error_code rec;
    fs::remove(tmp, rec);
    return MakeStatus(UpdateArtifactStatus::kIoError, "rename staged copy: " + ec.message());
  }
  v.actual_sha256 = Sha256File(final_path);
  if (v.actual_sha256 != check.expected_sha256) {
    std::error_code rec;
    fs::remove(final_path, rec);
    UpdateVerifyResult bad = MakeStatus(UpdateArtifactStatus::kHashMismatch, "staged copy changed");
    bad.expected_sha256 = check.expected_sha256;
    bad.actual_sha256 = v.actual_sha256;
    return bad;
  }
  if (staged_path) *staged_path = final_path;
  return v;
}

const char* UpdateArtifactStatusTextEs(UpdateArtifactStatus status) {
  switch (status) {
    case UpdateArtifactStatus::kOk:
      return "Actualizacion verificada.";
    case UpdateArtifactStatus::kNotInManifest:
      return "Actualizacion rechazada: el archivo no esta en el manifiesto.";
    case UpdateArtifactStatus::kMissingFile:
      return "Actualizacion rechazada: falta el archivo descargado.";
    case UpdateArtifactStatus::kEmptyFile:
      return "Actualizacion rechazada: el archivo esta incompleto o danado.";
    case UpdateArtifactStatus::kHashMissing:
      return "Actualizacion rechazada: falta el SHA-256 en el manifiesto.";
    case UpdateArtifactStatus::kHashMalformed:
      return "Actualizacion rechazada: el SHA-256 del manifiesto no es valido.";
    case UpdateArtifactStatus::kHashMismatch:
      return "Actualizacion rechazada: el archivo no coincide con su SHA-256.";
    case UpdateArtifactStatus::kSizeMismatch:
      return "Actualizacion rechazada: el tamano del archivo no coincide.";
    case UpdateArtifactStatus::kIoError:
      return "Actualizacion rechazada: no se pudo leer o guardar el archivo.";
  }
  return "Actualizacion rechazada: no se pudo leer o guardar el archivo.";
}

const char* UpdateArtifactStatusTextEn(UpdateArtifactStatus status) {
  switch (status) {
    case UpdateArtifactStatus::kOk:
      return "Update verified.";
    case UpdateArtifactStatus::kNotInManifest:
      return "Update rejected: the file is not in the manifest.";
    case UpdateArtifactStatus::kMissingFile:
      return "Update rejected: the downloaded file is missing.";
    case UpdateArtifactStatus::kEmptyFile:
      return "Update rejected: the file is incomplete or damaged.";
    case UpdateArtifactStatus::kHashMissing:
      return "Update rejected: the manifest has no SHA-256.";
    case UpdateArtifactStatus::kHashMalformed:
      return "Update rejected: the manifest SHA-256 is not valid.";
    case UpdateArtifactStatus::kHashMismatch:
      return "Update rejected: the file does not match its SHA-256.";
    case UpdateArtifactStatus::kSizeMismatch:
      return "Update rejected: the file size does not match.";
    case UpdateArtifactStatus::kIoError:
      return "Update rejected: the file could not be read or saved.";
  }
  return "Update rejected: the file could not be read or saved.";
}

PlayerDataPaths DefaultPlayerDataPaths() {
  const fs::path dir = rex::filesystem::GetExecutableFolder();
  PlayerDataPaths p;
  p.settings_file = dir / "dbz3_user.toml";
  p.user_data_dir = dir / "user_data" / "dbz3";
  p.mods_dir = dir / "mods";
  return p;
}

std::filesystem::path DefaultUpdateBackupRoot() {
  return rex::filesystem::GetExecutableFolder() / "respaldos_actualizacion";
}

PlayerDataBackup BackupPlayerDataBeforeUpdate(const PlayerDataPaths& paths,
                                              const std::filesystem::path& backup_root) {
  PlayerDataBackup r;
  if (backup_root.empty()) {
    r.error = "backup_root vacio";
    return r;
  }
  for (const auto& src : {paths.user_data_dir, paths.mods_dir}) {
    if (!src.empty() && IsSameOrUnder(backup_root, src)) {
      r.error = "la carpeta de respaldo no puede estar dentro de " + PathToUtf8(src);
      return r;
    }
  }
  std::error_code ec;
  fs::create_directories(backup_root, ec);
  if (ec) {
    r.error = "create_directories: " + ec.message();
    return r;
  }
  fs::path backup_dir;
  for (int attempt = 0; attempt < 100 && backup_dir.empty(); ++attempt) {
    const auto ticks = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    fs::path candidate = backup_root / ("update_" + std::to_string(ticks) +
                                       (attempt ? "_" + std::to_string(attempt) : ""));
    if (fs::create_directory(candidate, ec)) backup_dir = candidate;
    else if (ec) {
      r.error = "create backup dir: " + ec.message();
      return r;
    }
  }
  if (backup_dir.empty()) {
    r.error = "no se pudo crear una carpeta de respaldo unica";
    return r;
  }
  r.backup_dir = backup_dir;
  BackupManifest m;
  auto add_file = [&](const std::string& kind, const std::string& rel, const fs::path& file) -> bool {
    const std::string sha = Sha256File(file);
    if (sha.empty()) {
      r.error = "no se pudo leer " + rel;
      return false;
    }
    const auto size = fs::file_size(file, ec);
    if (ec) {
      r.error = "file_size: " + ec.message();
      return false;
    }
    const fs::path dst = backup_dir / KindFolder(kind) / PathFromUtf8(rel);
    if (!CopyFileChecked(file, dst, &r.error)) return false;
    const std::string copied = Sha256File(dst);
    const auto copied_size = fs::file_size(dst, ec);
    if (ec || copied != sha || copied_size != size) {
      r.error = "copia no coincide: " + rel;
      return false;
    }
    m.entries.push_back({kind, rel, sha, static_cast<unsigned long long>(size)});
    ++r.files;
    r.bytes += static_cast<unsigned long long>(size);
    return true;
  };
  if (!paths.settings_file.empty()) {
    const bool exists = fs::exists(paths.settings_file, ec);
    if (ec) {
      r.error = "exists: " + ec.message();
      return r;
    }
    if (exists) {
      if (!fs::is_regular_file(paths.settings_file, ec)) {
        r.error = "ajustes no es un archivo regular";
        return r;
      }
      m.present_settings = true;
      const std::string name = PathToUtf8(paths.settings_file.filename());
      if (!SafeRelPath(name)) {
        r.error = "nombre de ajustes invalido";
        return r;
      }
      if (!add_file("settings", name, paths.settings_file)) return r;
    }
  }
  for (const auto& item : {std::pair<std::string, fs::path>{"user_data", paths.user_data_dir},
                           std::pair<std::string, fs::path>{"mods", paths.mods_dir}}) {
    const std::string& kind = item.first;
    const fs::path& dir = item.second;
    if (dir.empty()) continue;
    const bool exists = fs::exists(dir, ec);
    if (ec) {
      r.error = "exists: " + ec.message();
      return r;
    }
    bool& present = kind == "user_data" ? m.present_user_data : m.present_mods;
    if (!exists) continue;
    if (!fs::is_directory(dir, ec)) {
      r.error = kind + " no es una carpeta";
      return r;
    }
    present = true;
    for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
      const bool regular = it->is_regular_file(ec);
      if (ec) break;
      if (!regular) continue;
      const std::string rel = PathToUtf8(it->path().lexically_relative(dir));
      if (!SafeRelPath(rel)) {
        r.error = "ruta no representable en el respaldo: " + rel;
        return r;
      }
      if (!add_file(kind, rel, it->path())) return r;
    }
    if (ec) {
      r.error = "recorrido de " + kind + ": " + ec.message();
      return r;
    }
  }
  if (!WriteBackupManifest(backup_dir, m, &r.error)) return r;
  r.ok = true;
  return r;
}

bool RestorePlayerDataBackup(const std::filesystem::path& backup_dir,
                             const PlayerDataPaths& paths,
                             const std::filesystem::path& backup_root,
                             std::string* error) {
  BackupManifest m;
  std::string err;
  if (!LoadBackupManifest(backup_dir, m, true, &err)) {
    if (error) *error = err;
    return false;
  }
  PlayerDataBackup safety = BackupPlayerDataBeforeUpdate(paths, backup_root / "antes_restaurar");
  if (!safety.ok) {
    if (error) *error = "no se pudo apartar el estado actual: " + safety.error;
    return false;
  }
  std::string apply_err;
  if (!ApplyBackupSnapshot(backup_dir, m, paths, safety.backup_dir / "apartados", apply_err)) {
    BackupManifest sm;
    std::string rollback_err, verify_err;
    if (LoadBackupManifest(safety.backup_dir, sm, true, &verify_err)) {
      const fs::path apart = safety.backup_dir / "fallidos";
      ApplyBackupSnapshot(safety.backup_dir, sm, paths, apart, rollback_err);
    }
    if (error) *error = apply_err + (rollback_err.empty() ? "" : " (rollback: " + rollback_err + ")");
    return false;
  }
  if (error) error->clear();
  return true;
}

std::filesystem::path LatestPlayerDataBackup(const std::filesystem::path& backup_root) {
  std::error_code ec;
  if (!fs::is_directory(backup_root, ec)) return {};
  std::vector<fs::path> candidates;
  for (fs::directory_iterator it(backup_root, fs::directory_options::skip_permission_denied, ec), end;
       !ec && it != end; it.increment(ec)) {
    if (!it->is_directory(ec)) continue;
    const std::string name = PathToUtf8(it->path().filename());
    if (name.rfind("update_", 0) != 0) continue;
    candidates.push_back(it->path());
  }
  std::sort(candidates.begin(), candidates.end(),
            [](const fs::path& a, const fs::path& b) { return a.filename() > b.filename(); });
  for (const auto& dir : candidates) {
    BackupManifest m;
    std::string err;
    if (LoadBackupManifest(dir, m, false, &err)) return dir;
  }
  return {};
}

}  // namespace dbz3::launcher
