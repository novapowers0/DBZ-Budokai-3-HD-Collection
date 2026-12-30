// Estado al instante (solo pruebas locales, cvar dbz3_diag_estado OFF de serie).
// ASTRA: imagen de la RAM guest (DBZ3RAM1, lector tools/estado_diag.py).
// ESTADO_SEGURO (enfoque CBFD-Recompiled PR #113): NO se guarda la pila nativa. Se guarda y se carga
// solo en un punto seguro: todos los hilos guest bloqueados en una espera del sistema (syscall de
// espera de ntdll) y el que pide, en el sondeo de mandos. Cada hilo lleva su firma (pila nativa como
// modulo+desplazamiento). Cargar = arrancar normal, esperar a que el conjunto de hilos y sus firmas
// coincida con el guardado y, en ese mismo punto seguro, sobrescribir RAM guest + PPCContext de cada
// hilo + reloj guest; la GPU no se restaura: se avanza su anillo con NOPs hasta el puntero guardado
// y se invalidan sus caches. Lo que vive en el host (eventos, audio, estado C++ de los modos) NO.
#include "estado_diag.h"
#ifdef _WIN32
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include <windows.h>
#include <psapi.h>
#include <rex/chrono/clock.h>
#include <rex/cvar.h>
#include <rex/graphics/graphics_system.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>
#include <rex/system/mmio_handler.h>
#include <rex/system/thread_state.h>
#include <rex/system/xevent.h>
#include <rex/system/xfile.h>
#include <rex/system/xmemory.h>
#include <rex/system/xthread.h>
#include "generated/dbz3_init.h"
#include "eu_map.h"

REXCVAR_DEFINE_BOOL(dbz3_diag_estado, false, "DBZ3/Dev",
                    "Estado al instante: captura/carga en punto seguro (solo tools/pruebas.py)");

namespace {
std::atomic<uint32_t> g_dispositivo{0};  // dispositivo D3D guest (r3 de la inicializacion del anillo)
}
// Inicializacion del anillo de comandos del D3D guest (una vez al arrancar). Solo anota el dispositivo:
// anillo = *(disp+15300), mascara en dwords = *(disp+15304) (ver rb_snapshot.h). Sin efecto en el juego.
REX_HOOK_RAW(sub_82232870) {
  g_dispositivo.store(ctx.r3.u32, std::memory_order_relaxed);
  __imp__sub_82232870(ctx, base);
}

namespace dbz3::estado {
namespace {
using rex::system::XThread;
template <class T> using Ref = rex::system::object_ref<T>;

enum class Evento { cuadro, menu, combate, mapa };
enum class Modo { nada, guardar, cargar, hilos };
struct Peticion {
  Modo modo = Modo::nada;
  std::filesystem::path ruta, ref;
  Evento evento{};
  uint32_t objetivo{}, cuadro{}, intentos{}, cada{};
  bool terminado{}, referencia{}, cargado{};
  uint32_t gestor_ref{}, paso{}, cuadro_estado{};  // cuadro_estado: cuadro del estado guardado
  std::chrono::steady_clock::time_point t_carga{};
};
Peticion& Solicitud() { static Peticion p; return p; }
std::atomic<int64_t> g_ultimo_tick{0};  // ms de steady_clock del ultimo Tick (vigia tras cargar)
std::atomic<bool> mapa_abierto{false};
constexpr uint32_t kBloque = 65536, kFin = UINT32_MAX, kIntentos = 1800;  // ~30 s de cuadros de logica

bool Escribir(FILE* f, const void* p, size_t n) { return std::fwrite(p, 1, n, f) == n; }
uint32_t Leer32(const uint8_t* base, uint32_t at) {
  uint32_t v;
  std::memcpy(&v, base + at, sizeof(v));
  return _byteswap_ulong(v);
}
bool Pelea(const uint8_t* base, uint32_t mgr) {
  uint32_t st = 0; size_t n = 0;
  return mgr && ReadProcessMemory(GetCurrentProcess(), base + mgr + 35128, &st, sizeof(st), &n) && n == 4 && _byteswap_ulong(st) == 4;
}
rex::memory::Memory* Mem() { auto* rt = rex::Runtime::instance(); return rt ? rt->memory() : nullptr; }
std::array<rex::memory::BaseHeap*, 5> Heaps(rex::memory::Memory* mem) {
  return {mem->LookupHeap(0), mem->LookupHeap(0x40000000), mem->LookupHeap(0x80000000), mem->LookupHeap(0x90000000),
          mem->GetPhysicalHeap()};
}
uint32_t V32(uint32_t va) { return _byteswap_ulong(*Mem()->TranslateVirtual<uint32_t*>(va)); }

bool Imagen(FILE* f, PPCContext& ctx, const Peticion& p, uint32_t screen, uint32_t mgr, uint32_t rng) {
  auto* hilo = rex::runtime::ThreadState::Get();
  if (!hilo || !hilo->memory()) return false;
  auto* mem = hilo->memory();
  std::array<uint8_t, PPCContext::kNonVolatileSaveSize> regs{};
  ctx.SaveNonVolatiles(regs.data());
  const uint32_t cab[] = {p.cuadro, uint32_t(g_guest_eu), screen, mgr, rng, hilo->thread_id(),
                          ctx.r1.u32, uint32_t(ctx.lr), uint32_t(regs.size()), uint32_t(p.evento)};
  if (!Escribir(f, "DBZ3RAM1", 8) || !Escribir(f, cab, sizeof(cab)) || !Escribir(f, regs.data(), regs.size())) return false;
  // Las mismas cuatro tablas virtuales y el respaldo fisico que Memory::Save; no duplicar A/C/E.
  // Nunca relajar protecciones; un hueco se registra, no se rellena con ceros. No leer MMIO.
  const auto heaps = Heaps(mem);
  std::vector<uint8_t> buf(kBloque);
  uint32_t bloques = 0;
  for (uint32_t id = 0; id < heaps.size(); ++id) {
    auto* h = heaps[id];
    if (!h) return false;
    const uint64_t fin = uint64_t(h->heap_base()) + h->heap_size();
    for (uint64_t at = h->heap_base(); at < fin;) {
      rex::memory::HeapAllocationInfo r{};
      if (!h->QueryRegionInfo(uint32_t(at), &r) || !r.region_size || at + r.region_size > fin) return false;
      const uint64_t siguiente = at + r.region_size;
      if (r.state & rex::memory::kMemoryAllocationCommit) {
        while (at < siguiente) {
          const uint32_t n = uint32_t(std::min<uint64_t>(kBloque, siguiente - at));
          size_t leidos = 0;
          uint32_t guardados = kFin;  // inaccesible, a diferencia de cero comprobado
          if ((r.protect & rex::memory::kMemoryProtectRead) &&
              ReadProcessMemory(GetCurrentProcess(), h->TranslateRelative(at - h->heap_base()), buf.data(), n, &leidos) && leidos == n)
            guardados = std::all_of(buf.begin(), buf.begin() + n, [](uint8_t b) { return b == 0; }) ? 0 : n;
          const uint32_t reg[] = {id, uint32_t(at), n, r.protect, guardados};
          if (!Escribir(f, reg, sizeof(reg)) || (guardados == n && !Escribir(f, buf.data(), n))) return false;
          ++bloques;
          at += n;
        }
      }
      at = siguiente;
    }
  }
  const uint32_t pie[] = {kFin, bloques, 0, 0, 0};
  return bloques && Escribir(f, pie, sizeof(pie));
}

// ---------------------------------------------------------------- hilos y firmas
constexpr uint32_t kFr = 48, kPropio = 0xFE, kNinguna = 0xFF;
const char* const kEsperas[] = {"NtWaitForSingleObject", "NtWaitForMultipleObjects", "NtDelayExecution",
                                "NtWaitForAlertByThreadId", "NtRemoveIoCompletion", "NtRemoveIoCompletionEx",
                                "NtSignalAndWaitForSingleObject", "NtWaitForKeyedEvent", "NtWaitForWorkViaWorkerFactory",
                                "NtYieldExecution", "NtSuspendThread"};  // ceder en bucle; hilo guest que se suspende a si mismo
uint64_t g_esperas[std::size(kEsperas)]{};
struct Modulo { uint64_t ini, fin; uint32_t hash; char nombre[48]; };
std::vector<Modulo> g_mods;
struct Marco { uint32_t mod, off; };
struct Hilo {
  Ref<XThread> t;
  HANDLE h{};
  uint32_t id{}, handle{}, inicio{}, pcr{}, host{}, espera{kNinguna};
  bool suspendido{}, parado{};
  uint32_t nfr{};
  std::array<Marco, kFr> fr{};
  uint64_t firma{};
  PPCContext* ctx{};
};

uint32_t Fnv32(const char* s) {
  uint32_t h = 2166136261u;
  for (; *s; ++s) h = (h ^ uint8_t(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s)) * 16777619u;
  return h;
}
void LeerModulos() {  // antes de suspender: reserva memoria
  HMODULE hs[1024];
  DWORD n = 0;
  if (!K32EnumProcessModules(GetCurrentProcess(), hs, sizeof(hs), &n)) return;
  g_mods.clear();
  for (DWORD i = 0; i < n / sizeof(HMODULE) && i < 1024; ++i) {
    MODULEINFO mi{};
    Modulo m{};
    if (!K32GetModuleInformation(GetCurrentProcess(), hs[i], &mi, sizeof(mi)) ||
        !K32GetModuleBaseNameA(GetCurrentProcess(), hs[i], m.nombre, sizeof(m.nombre) - 1)) continue;
    m.ini = uint64_t(mi.lpBaseOfDll);
    m.fin = m.ini + mi.SizeOfImage;
    m.hash = Fnv32(m.nombre);
    g_mods.push_back(m);
  }
  if (!g_esperas[0])
    if (HMODULE nt = GetModuleHandleW(L"ntdll.dll"))
      for (size_t k = 0; k < std::size(kEsperas); ++k) g_esperas[k] = uint64_t(GetProcAddress(nt, kEsperas[k]));
}
const char* NombreModulo(uint32_t hash) {
  for (auto& m : g_mods) if (m.hash == hash) return m.nombre;
  return "?";
}
// Sin reservar memoria ni tomar cerrojos de la CRT: se llama con hilos suspendidos.
void Pila(CONTEXT c, Hilo& h) {
  h.nfr = 0;
  while (h.nfr < kFr && c.Rip) {
    Marco& m = h.fr[h.nfr++];
    m = {0, uint32_t(c.Rip)};
    for (auto& md : g_mods) if (c.Rip >= md.ini && c.Rip < md.fin) { m = {md.hash, uint32_t(c.Rip - md.ini)}; break; }
    DWORD64 img = 0;
    auto* fe = RtlLookupFunctionEntry(c.Rip, &img, nullptr);
    if (!fe) {  // hoja (los stubs de syscall de ntdll no tienen .pdata)
      uint64_t ret = 0; SIZE_T n = 0;
      if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(c.Rsp), &ret, 8, &n) || n != 8) break;
      c.Rip = ret;
      c.Rsp += 8;
    } else {
      void* hd = nullptr; DWORD64 est = 0;
      RtlVirtualUnwind(UNW_FLAG_NHANDLER, img, c.Rip, fe, &c, &hd, &est, nullptr);
    }
  }
  uint64_t f = 1469598103934665603ull;
  for (uint32_t i = 0; i < h.nfr; ++i)
    for (uint32_t v : {h.fr[i].mod, h.fr[i].off}) f = (f ^ v) * 1099511628211ull;
  h.firma = f;
}
// Bloqueado en una syscall de espera: RIP justo detras de `syscall` (0F 05) dentro del stub de ntdll.
void Clasificar(const CONTEXT& c, Hilo& h) {
  h.espera = kNinguna;
  for (size_t k = 0; k < std::size(kEsperas); ++k)
    if (g_esperas[k] && c.Rip >= g_esperas[k] + 2 && c.Rip < g_esperas[k] + 32) {
      const auto* p = reinterpret_cast<const uint8_t*>(c.Rip);
      if (p[-2] == 0x0F && p[-1] == 0x05) h.espera = uint32_t(k);
    }
  h.parado = h.espera != kNinguna;
}
// El que pide: una sola llamada en Tick para que su pila sea la misma al guardar y al cargar.
__declspec(noinline) void Propia(Hilo& h, PPCContext& ctx) {
  alignas(16) CONTEXT c{};
  RtlCaptureContext(&c);
  Pila(c, h);
  auto* yo = XThread::GetCurrentThread();
  h.id = yo ? yo->thread_id() : 0;
  h.handle = yo ? yo->handle() : 0;
  h.inicio = yo ? yo->creation_params()->start_address : 0;
  h.pcr = yo ? yo->pcr_ptr() : 0;
  h.espera = kPropio;
  h.parado = true;
  h.ctx = &ctx;
}
// Suspende todos los demas XThread (guest y host) y lee su espera y su pila. Liberar con Soltar.
void Foto(std::vector<Hilo>& hs) {
  LeerModulos();
  hs.resize(1);
  auto* ks = rex::Runtime::instance()->kernel_state();
  auto lista = ks->object_table()->GetObjectsByType<XThread>();
  auto* yo = XThread::GetCurrentThread();
  hs.reserve(lista.size() + 1);
  for (auto& t : lista) {
    if (t.get() == yo || !t->is_running() || !t->thread()) continue;
    Hilo h;
    h.h = HANDLE(t->thread()->native_handle());
    h.id = t->thread_id();
    h.handle = t->handle();
    h.inicio = t->creation_params()->start_address;
    h.pcr = t->pcr_ptr();
    h.host = !t->is_guest_thread();
    h.ctx = t->thread_state() ? t->thread_state()->context() : nullptr;
    h.t = std::move(t);
    hs.push_back(std::move(h));
  }
  // Desde aqui y hasta Soltar: nada de reservar memoria ni registrar.
  for (size_t i = 1; i < hs.size(); ++i) hs[i].suspendido = SuspendThread(hs[i].h) != DWORD(-1);
  for (size_t i = 1; i < hs.size(); ++i) {
    auto& h = hs[i];
    alignas(16) CONTEXT c{};
    c.ContextFlags = CONTEXT_FULL;
    if (!h.suspendido || !GetThreadContext(h.h, &c)) continue;
    Clasificar(c, h);
    Pila(c, h);
  }
}
void Soltar(std::vector<Hilo>& hs) {
  for (size_t i = 1; i < hs.size(); ++i)
    if (hs[i].suspendido) { ResumeThread(hs[i].h); hs[i].suspendido = false; }
}
bool TodosParados(const std::vector<Hilo>& hs) {
  for (auto& h : hs) if (!h.parado) return false;
  return true;
}
std::string Texto(const Hilo& h, uint32_t max = kFr) {
  std::string s;
  char b[96];
  for (uint32_t i = 0; i < h.nfr && i < max; ++i) {
    std::snprintf(b, sizeof(b), "%s%s+%X", i ? "," : "", NombreModulo(h.fr[i].mod), h.fr[i].off);
    s += b;
  }
  return s;
}
const char* NombreEspera(uint32_t e) { return e == kPropio ? "tick" : e < std::size(kEsperas) ? kEsperas[e] : "corriendo"; }

// ---------------------------------------------------------------- GPU y reloj
constexpr uint32_t kMmioGpu = 0x7FC80000, kRbWptr = 0x01C5;
uint32_t GpuLeer(uint32_t reg) {
  uint32_t v = 0;
  auto* m = rex::runtime::MMIOHandler::global_handler();
  return m && m->CheckLoad(kMmioGpu + reg * 4, &v) ? v : UINT32_MAX;
}
struct Gpu { uint32_t disp{}, anillo{}, mascara{}, wptr{}, rptr{}; };
// Lectura sin efectos: WPTR del registro (ultimo escrito por el guest) y RPTR de la copia que el CP deja en RAM.
Gpu LeerGpu() {
  Gpu g;
  g.disp = g_dispositivo.load(std::memory_order_relaxed);
  if (!g.disp) return g;
  g.anillo = V32(g.disp + 15300);
  g.mascara = V32(g.disp + 15304);
  g.wptr = GpuLeer(kRbWptr);
  const uint32_t wb = V32(g.disp + 11024);
  g.rptr = wb ? V32(wb + 60) : UINT32_MAX;
  return g;
}
bool GpuQuieta(const Gpu& g) {
  return g.disp && g.anillo && g.mascara && ((g.mascara + 1) & g.mascara) == 0 && g.mascara < (1u << 20) && g.wptr == g.rptr;
}
uint64_t* RelojGlobal(const char* simbolo) {
  HMODULE m = GetModuleHandleW(L"rexruntime.dll");
  return m ? reinterpret_cast<uint64_t*>(GetProcAddress(m, simbolo)) : nullptr;
}

// ---------------------------------------------------------------- archivo de hilos (DBZ3HIL1)
struct Archivo { uint32_t handle{}; uint64_t pos{}; std::string ruta; Ref<rex::system::XFile> f; };
void ListarArchivos(std::vector<Archivo>& out) {  // antes de suspender
  out.clear();
  for (auto& f : rex::Runtime::instance()->kernel_state()->object_table()->GetObjectsByType<rex::system::XFile>())
    out.push_back({f->handle(), 0, f->path(), f});
}
// Diagnostico: tabla de objetos del kernel (handle:tipo[:hilo]) en orden de handle.
void LogObjetos(const char* que) {
  auto objs = rex::Runtime::instance()->kernel_state()->object_table()->GetAllObjects();
  std::vector<std::pair<uint32_t, std::string>> v;
  for (auto& o : objs)
    for (uint32_t h : o->handles()) {
      std::string s = std::to_string(uint32_t(o->type()));
      if (o->type() == rex::system::XObject::Type::Thread) s += ":" + std::to_string(static_cast<XThread*>(o.get())->thread_id());
      v.push_back({h, s});
    }
  std::sort(v.begin(), v.end());
  std::string t;
  char b[24];
  for (auto& [h, s] : v) { std::snprintf(b, sizeof(b), " %X:", h & 0xFFFF); t += b + s; }
  REXLOG_INFO("dbz3 estado: objetos {} ({}):{}", que, v.size(), t);
}
// Handles del kernel: el orden de creacion de eventos entre hilos guest es de carrera, asi que el mismo
// objeto puede tener otro numero en el arranque que carga. Se guarda la tabla y al cargar se traduce.
constexpr uint32_t kHandleBase = 0xF8000000u, kHandleRango = 0x40000u;
struct Objeto { uint32_t handle, tipo, extra, guest; };  // guest: cabecera del objeto en la RAM guest (o 0)
void ListarObjetos(std::vector<Objeto>& out) {  // antes de suspender
  out.clear();
  for (auto& o : rex::Runtime::instance()->kernel_state()->object_table()->GetAllObjects())
    for (uint32_t h : o->handles())
      out.push_back({h, uint32_t(o->type()),
                     o->type() == rex::system::XObject::Type::Thread ? static_cast<XThread*>(o.get())->thread_id() : 0u,
                     o->guest_object()});
  std::sort(out.begin(), out.end(), [](const Objeto& a, const Objeto& b) { return a.handle < b.handle; });
}
int TipoDe(const std::vector<Objeto>& v, uint32_t h) {
  auto it = std::lower_bound(v.begin(), v.end(), h, [](const Objeto& o, uint32_t x) { return o.handle < x; });
  return it != v.end() && it->handle == h ? int(it->tipo) : -1;
}
using Mapa = std::unordered_map<uint32_t, uint32_t>;
// Estado de los eventos del host (senalado o no): la RAM guest no lo contiene para los que ya tienen objeto host.
struct Senal { uint32_t handle, estado; };
void ListarEventos(std::vector<Ref<rex::system::XEvent>>& evs) {  // antes de suspender
  evs = rex::Runtime::instance()->kernel_state()->object_table()->GetObjectsByType<rex::system::XEvent>();
}
void LeerEventos(std::vector<Ref<rex::system::XEvent>>& evs, std::vector<Senal>& out) {  // con hilos suspendidos
  out.clear();
  for (auto& e : evs) { uint32_t st = 0; e->Query(nullptr, &st); out.push_back({e->handle(), st}); }
}
// Mapa de reservas de los siete heaps guest (las vistas fisicas A0/C0/E0 incluidas): al cargar se deja igual
// que al guardar (las reservas fisicas de arriba cambian de tamano entre arranques).
struct Region { uint32_t heap, base, tam, estado, prot, ab, at; };
std::array<rex::memory::BaseHeap*, 7> HeapsVista() {
  auto* m = Mem();
  return {m->LookupHeap(0), m->LookupHeap(0x40000000), m->LookupHeap(0x80000000), m->LookupHeap(0x90000000),
          m->LookupHeap(0xA0000000), m->LookupHeap(0xC0000000), m->LookupHeap(0xE0000000)};
}
void ListarRegiones(std::vector<Region>& out) {
  out.clear();
  const auto hs = HeapsVista();
  for (uint32_t k = 0; k < hs.size(); ++k) {
    auto* h = hs[k];
    const uint64_t fin = uint64_t(h->heap_base()) + h->heap_size();
    for (uint64_t at = h->heap_base(); at < fin;) {
      rex::memory::HeapAllocationInfo q{};
      if (!h->QueryRegionInfo(uint32_t(at), &q) || !q.region_size) break;
      if (q.state) out.push_back({k, q.base_address, q.region_size, q.state, q.protect, q.allocation_base, q.allocation_size});
      at = uint64_t(q.base_address) + q.region_size;
    }
  }
}
// Devuelve cuantas reservas se liberaron y se crearon. Con los hilos suspendidos.
std::pair<uint32_t, uint32_t> Reconciliar(const std::vector<Region>& guardado) {
  std::vector<Region> vivo;
  ListarRegiones(vivo);
  const auto hs = HeapsVista();
  auto reservas = [](const std::vector<Region>& v) {
    std::vector<std::array<uint32_t, 3>> a;
    for (auto& x : v) if (a.empty() || a.back() != std::array<uint32_t, 3>{x.heap, x.ab, x.at}) a.push_back({x.heap, x.ab, x.at});
    std::sort(a.begin(), a.end());
    a.erase(std::unique(a.begin(), a.end()), a.end());
    return a;
  };
  const auto rg = reservas(guardado), rv = reservas(vivo);
  uint32_t liberadas = 0, creadas = 0;
  for (auto& x : rv)
    if (!std::binary_search(rg.begin(), rg.end(), x)) liberadas += hs[x[0]]->Release(x[1]);
  for (auto& x : rg)
    if (!std::binary_search(rv.begin(), rv.end(), x)) {
      auto it = std::find_if(guardado.begin(), guardado.end(), [&](const Region& g) { return g.heap == x[0] && g.ab == x[1]; });
      creadas += hs[x[0]]->AllocFixed(x[1], x[2], hs[x[0]]->page_size(), rex::memory::kMemoryAllocationReserve, it->prot);
    }
  for (auto& g : guardado)  // compromiso y proteccion de cada tramo, como al guardar
    if (g.estado & rex::memory::kMemoryAllocationCommit)
      hs[g.heap]->AllocFixed(g.base, g.tam, hs[g.heap]->page_size(), rex::memory::kMemoryAllocationCommit, g.prot);
    else
      hs[g.heap]->Decommit(g.base, g.tam);
  return {liberadas, creadas};
}  // handle guardado -> handle vivo (solo los que cambian)
struct HiloG { uint32_t id, handle, inicio, pcr, host, espera; uint64_t firma; std::vector<Marco> fr; std::vector<uint8_t> ctx; };
struct Guardado {
  uint32_t cuadro{};
  uint64_t ticks{}, base_tiempo{};
  Gpu gpu;
  std::vector<HiloG> hilos;
  std::vector<Archivo> archivos;
  std::vector<std::pair<uint32_t, std::string>> mods;
  std::vector<Objeto> objetos;
  std::vector<Region> regiones;
  std::vector<Senal> senales;
  std::vector<uint8_t> ram;  // ram.bin entero
};
Guardado& Carga() { static Guardado g; return g; }

bool EscribirHilos(const std::filesystem::path& ruta, uint32_t cuadro, const std::vector<Hilo>& hs, uint64_t ticks,
                   uint64_t base_t, const Gpu& g, const std::vector<Archivo>& arch, const std::vector<Objeto>& objs,
                   const std::vector<Region>& regs, const std::vector<Senal>& sen) {
  FILE* f = _wfopen(ruta.c_str(), L"wbx");
  if (!f) return false;
  bool ok = Escribir(f, "DBZ3HIL1", 8);
  const uint32_t cab[] = {1, cuadro, uint32_t(hs.size()), g.disp, g.anillo, g.mascara, g.wptr, g.rptr, uint32_t(sizeof(PPCContext))};
  ok = ok && Escribir(f, cab, sizeof(cab)) && Escribir(f, &ticks, 8) && Escribir(f, &base_t, 8);
  for (auto& h : hs) {
    const uint32_t c[] = {h.id, h.handle, h.inicio, h.pcr, h.host, h.espera, h.ctx ? 1u : 0u, h.nfr};
    ok = ok && Escribir(f, c, sizeof(c)) && Escribir(f, &h.firma, 8) && Escribir(f, h.fr.data(), h.nfr * sizeof(Marco));
    PPCContext vacio{};
    ok = ok && Escribir(f, h.ctx ? h.ctx : &vacio, sizeof(PPCContext));
  }
  const uint32_t na = uint32_t(arch.size());
  ok = ok && Escribir(f, &na, 4);
  for (auto& a : arch) {
    const uint32_t l = uint32_t(a.ruta.size());
    ok = ok && Escribir(f, &a.handle, 4) && Escribir(f, &a.pos, 8) && Escribir(f, &l, 4) && Escribir(f, a.ruta.data(), l);
  }
  const uint32_t nm = uint32_t(g_mods.size());
  ok = ok && Escribir(f, &nm, 4);
  for (auto& m : g_mods) {
    const uint32_t l = uint32_t(std::strlen(m.nombre));
    ok = ok && Escribir(f, &m.hash, 4) && Escribir(f, &l, 4) && Escribir(f, m.nombre, l);
  }
  const uint32_t no = uint32_t(objs.size());
  ok = ok && Escribir(f, &no, 4) && Escribir(f, objs.data(), objs.size() * sizeof(Objeto));
  const uint32_t nr = uint32_t(regs.size());
  ok = ok && Escribir(f, &nr, 4) && Escribir(f, regs.data(), regs.size() * sizeof(Region));
  const uint32_t ns = uint32_t(sen.size());
  ok = ok && Escribir(f, &ns, 4) && Escribir(f, sen.data(), sen.size() * sizeof(Senal));
  return std::fclose(f) == 0 && ok;
}

bool LeerTodo(const std::filesystem::path& ruta, std::vector<uint8_t>& out) {
  std::ifstream f(ruta, std::ios::binary | std::ios::ate);
  if (!f) return false;
  out.resize(size_t(f.tellg()));
  f.seekg(0);
  return bool(f.read(reinterpret_cast<char*>(out.data()), std::streamsize(out.size())));
}
bool LeerHilos(const std::filesystem::path& ruta, Guardado& g) {
  std::vector<uint8_t> b;
  if (!LeerTodo(ruta, b)) return false;
  size_t at = 0;
  auto toma = [&](void* p, size_t n) { if (at + n > b.size()) return false; std::memcpy(p, b.data() + at, n); at += n; return true; };
  char mag[8];
  uint32_t cab[9];
  if (!toma(mag, 8) || std::memcmp(mag, "DBZ3HIL1", 8) || !toma(cab, sizeof(cab)) || cab[0] != 1 || cab[8] != sizeof(PPCContext) ||
      cab[2] == 0 || cab[2] > 256 || !toma(&g.ticks, 8) || !toma(&g.base_tiempo, 8)) return false;
  g.cuadro = cab[1];
  g.gpu = {cab[3], cab[4], cab[5], cab[6], cab[7]};
  g.hilos.resize(cab[2]);
  for (auto& h : g.hilos) {
    uint32_t c[8];
    if (!toma(c, sizeof(c)) || c[7] > kFr || !toma(&h.firma, 8)) return false;
    h = {c[0], c[1], c[2], c[3], c[4], c[5], h.firma, std::vector<Marco>(c[7]), std::vector<uint8_t>(c[6] ? sizeof(PPCContext) : 0)};
    std::vector<uint8_t> ctx(sizeof(PPCContext));
    if (!toma(h.fr.data(), h.fr.size() * sizeof(Marco)) || !toma(ctx.data(), ctx.size())) return false;
    if (!h.ctx.empty()) h.ctx = std::move(ctx);
  }
  uint32_t na = 0;
  if (!toma(&na, 4) || na > 4096) return false;
  g.archivos.resize(na);
  for (auto& a : g.archivos) {
    uint32_t l = 0;
    if (!toma(&a.handle, 4) || !toma(&a.pos, 8) || !toma(&l, 4) || l > 4096) return false;
    a.ruta.resize(l);
    if (!toma(a.ruta.data(), l)) return false;
  }
  std::sort(g.archivos.begin(), g.archivos.end(), [](const Archivo& a, const Archivo& b) { return a.ruta < b.ruta; });
  uint32_t nm = 0;
  if (!toma(&nm, 4) || nm > 4096) return false;
  for (uint32_t i = 0; i < nm; ++i) {
    uint32_t h = 0, l = 0;
    if (!toma(&h, 4) || !toma(&l, 4) || l > 255) return false;
    std::string s(l, '\0');
    if (!toma(s.data(), l)) return false;
    g.mods.push_back({h, std::move(s)});
  }
  uint32_t no = 0;
  if (!toma(&no, 4) || no > kHandleRango) return false;
  g.objetos.resize(no);
  if (!toma(g.objetos.data(), no * sizeof(Objeto))) return false;
  uint32_t nr = 0;
  if (!toma(&nr, 4) || nr > (1u << 22)) return false;
  g.regiones.resize(nr);
  if (!toma(g.regiones.data(), nr * sizeof(Region))) return false;
  uint32_t ns = 0;
  if (!toma(&ns, 4) || ns > kHandleRango) return false;
  g.senales.resize(ns);
  if (!toma(g.senales.data(), ns * sizeof(Senal))) return false;
  return at == b.size();
}

// Coincidencia: el mismo conjunto de hilos (id, handle, entrada, PCR) con la misma firma y todos parados.
// Devuelve el numero de diferencias; `dif` recibe indices (vivo|guardado<<16) sin reservar memoria.
uint32_t Comparar(const std::vector<Hilo>& hs, const Guardado& g, std::array<uint32_t, 16>& dif) {
  uint32_t n = 0;
  auto anota = [&](uint32_t v) { if (n < dif.size()) dif[n] = v; ++n; };
  for (uint32_t i = 0; i < hs.size(); ++i) {
    uint32_t j = 0;
    while (j < g.hilos.size() && g.hilos[j].id != hs[i].id) ++j;
    if (j == g.hilos.size()) { anota(i | 0xFFFF0000u); continue; }
    const auto& s = g.hilos[j];
    if (s.inicio != hs[i].inicio || s.pcr != hs[i].pcr || s.firma != hs[i].firma ||
        !hs[i].parado || (s.ctx.empty() != !hs[i].ctx))
      anota(i | (j << 16));
  }
  if (hs.size() != g.hilos.size())
    for (uint32_t j = 0; j < g.hilos.size(); ++j) {
      bool esta = false;
      for (auto& h : hs) esta = esta || h.id == g.hilos[j].id;
      if (!esta) anota(0xFFFFu | (j << 16));
    }
  return n;
}
void LogDiferencias(const std::vector<Hilo>& hs, const Guardado& g, const std::array<uint32_t, 16>& dif, uint32_t n) {
  for (uint32_t k = 0; k < n && k < dif.size(); ++k) {
    const uint32_t i = dif[k] & 0xFFFF, j = dif[k] >> 16;
    std::string vivo = i < hs.size() ? Texto(hs[i]) : "-", guard = "-";
    if (j < g.hilos.size()) {
      Hilo t;
      t.nfr = uint32_t(std::min<size_t>(g.hilos[j].fr.size(), kFr));
      std::copy_n(g.hilos[j].fr.begin(), t.nfr, t.fr.begin());
      guard = Texto(t);
    }
    const Hilo* v = i < hs.size() ? &hs[i] : nullptr;
    const HiloG* s = j < g.hilos.size() ? &g.hilos[j] : nullptr;
    REXLOG_INFO("dbz3 estado: dif hilo id={} espera={}/{} h={:08X}/{:08X} ini={:08X}/{:08X} pcr={:08X}/{:08X} firma={:016X}/{:016X} "
                "marcos={}/{} vivo=[{}] guardado=[{}]",
                v ? v->id : s->id, v ? NombreEspera(v->espera) : "-", s ? NombreEspera(s->espera) : "-", v ? v->handle : 0,
                s ? s->handle : 0, v ? v->inicio : 0, s ? s->inicio : 0, v ? v->pcr : 0, s ? s->pcr : 0, v ? v->firma : 0,
                s ? s->firma : 0, v ? v->nfr : 0, s ? s->fr.size() : 0, vivo, guard);
  }
}

// Sobrescribe la RAM guest con ram.bin. Primero valida que cada bloque cae en memoria comprometida.
enum class Paso { validar, votar, escribir };
struct FalloRam { uint32_t heap, at, n, estado, base, tam, bloques; } g_fallo_ram{};  // ultimo bloque que no cuadro
uint32_t BE(const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return _byteswap_ulong(v); }
bool AplicarRam(const std::vector<uint8_t>& ram, Paso paso, const Mapa* mapa = nullptr, const std::vector<Objeto>* guardados = nullptr,
                const std::vector<Objeto>* vivos = nullptr, std::unordered_map<uint64_t, uint32_t>* votos = nullptr) {
  auto* mem = Mem();
  const auto heaps = Heaps(mem);
  size_t at = 8 + 40;
  if (ram.size() < at + 20 || std::memcmp(ram.data(), "DBZ3RAM1", 8)) return false;
  uint32_t nv;
  std::memcpy(&nv, ram.data() + 8 + 32, 4);
  at += nv;
  while (at + 20 <= ram.size()) {
    uint32_t r[5];
    std::memcpy(r, ram.data() + at, 20);
    at += 20;
    if (r[0] == kFin) return paso != Paso::validar || !g_fallo_ram.bloques;
    if (r[0] >= heaps.size() || !heaps[r[0]] || r[2] > kBloque) return false;
    auto* h = heaps[r[0]];
    const uint8_t* datos = r[4] == r[2] ? ram.data() + at : nullptr;
    if (datos) at += r[2];
    if (r[4] == kFin) continue;  // no se leyo al guardar: se deja
    if (paso == Paso::validar) {
      rex::memory::HeapAllocationInfo q{};
      if (!h->QueryRegionInfo(r[1], &q) || !(q.state & rex::memory::kMemoryAllocationCommit) ||
          uint64_t(q.base_address) + q.region_size < uint64_t(r[1]) + r[2]) {
        if (!g_fallo_ram.bloques++) g_fallo_ram = {r[0], r[1], r[2], q.state, q.base_address, q.region_size, 1};
      }
      continue;
    }
    uint8_t* dst = h->TranslateRelative(r[1] - h->heap_base());
    if (paso == Paso::votar) {  // misma direccion: handle guardado frente a handle vivo del mismo tipo
      if (datos && (r[3] & rex::memory::kMemoryProtectRead))
        for (uint32_t o = 0; o + 4 <= r[2]; o += 4) {
          const uint32_t v = BE(datos + o);
          if (v - kHandleBase >= kHandleRango) continue;
          const int t = TipoDe(*guardados, v);
          if (t < 0) continue;
          const uint32_t w = BE(dst + o);
          if (TipoDe(*vivos, w) == t) ++(*votos)[uint64_t(v) << 32 | w];
        }
      continue;
    }
    if (datos && mapa && !mapa->empty()) {  // traducir handles en el bloque antes de copiarlo
      static std::vector<uint8_t> tmp(kBloque);
      std::memcpy(tmp.data(), datos, r[2]);
      for (uint32_t o = 0; o + 4 <= r[2]; o += 4) {
        const uint32_t v = BE(tmp.data() + o);
        if (v - kHandleBase >= kHandleRango) continue;
        auto it = mapa->find(v);
        if (it != mapa->end()) { const uint32_t w = _byteswap_ulong(it->second); std::memcpy(tmp.data() + o, &w, 4); }
      }
      datos = tmp.data();
    }
    if (r[3] & rex::memory::kMemoryProtectWrite) {
      // Las paginas vigiladas por la GPU fallan y el manejador las invalida, como con una escritura guest.
      if (datos) std::memcpy(dst, datos, r[2]); else std::memset(dst, 0, r[2]);
    } else {
      static const std::vector<uint8_t> ceros(kBloque);
      SIZE_T n = 0;
      WriteProcessMemory(GetCurrentProcess(), dst, datos ? datos : ceros.data(), r[2], &n);
    }
  }
  return false;
}
// Traduccion guardado->vivo: hilos por id y archivos por ruta (exactos); el resto por votos de la RAM
// (misma direccion, mismo tipo en los dos arranques). Devuelve los handles guardados que se quedan sin pareja.
uint32_t Remapear(const Guardado& g, const std::vector<Objeto>& vivos, const std::vector<Hilo>& hs,
                  const std::vector<Archivo>& arch, Mapa& mapa, uint32_t& votados, std::vector<uint32_t>& sin_pareja) {
  std::unordered_map<uint32_t, uint32_t> par, inv;  // guardado->vivo y vivo->guardado
  auto une = [&](uint32_t s, uint32_t v) {
    if (par.count(s) || inv.count(v)) return;
    par[s] = v;
    inv[v] = s;
  };
  for (auto& h : g.hilos)
    for (auto& x : hs) if (x.id == h.id) une(h.handle, x.handle);
  // Objetos con cabecera en la RAM guest (KEVENT, KTHREAD...): la misma direccion es el mismo objeto.
  for (auto& o : g.objetos)
    if (o.guest)
      for (auto& v : vivos) if (v.guest == o.guest && v.tipo == o.tipo) { une(o.handle, v.handle); break; }
  for (auto& a : g.archivos)
    for (auto& b : arch) if (a.ruta == b.ruta && !inv.count(b.handle)) { une(a.handle, b.handle); break; }
  // (los archivos guardados ya se comprobaron en Cargar: cada uno tiene pareja viva por ruta)
  std::unordered_map<uint64_t, uint32_t> votos;
  AplicarRam(g.ram, Paso::votar, nullptr, &g.objetos, &vivos, &votos);
  std::vector<std::pair<uint32_t, uint64_t>> orden;
  for (auto& [k, n] : votos) orden.push_back({n, k});
  std::sort(orden.rbegin(), orden.rend());
  votados = 0;
  for (auto& [n, k] : orden) { const size_t antes = par.size(); une(uint32_t(k >> 32), uint32_t(k)); votados += par.size() > antes; }
  // Sin votos: el mismo numero si ese objeto vivo existe, es del mismo tipo y nadie lo ha reclamado.
  // Las cabeceras guest se emparejan por direccion o se sueltan (abajo); nunca por el numero.
  sin_pareja.clear();
  for (auto& o : g.objetos) {
    if (par.count(o.handle)) continue;
    if (!o.guest && TipoDe(vivos, o.handle) == int(o.tipo) && !inv.count(o.handle)) une(o.handle, o.handle);
    else sin_pareja.push_back(o.handle);
  }
  mapa.clear();
  for (auto& [s, v] : par) if (s != v) mapa[s] = v;
  // Un handle guardado sin pareja que en este arranque es OTRO objeto se anula: mejor handle invalido que tipo cambiado.
  for (uint32_t h : sin_pareja) if (inv.count(h) || TipoDe(vivos, h) >= 0) mapa[h] = 0;
  return uint32_t(sin_pareja.size());
}
// Vigia tras cargar (solo diagnostico): si el hilo del juego deja de llegar al sondeo 4 s, registra donde espera cada hilo.
std::atomic<uint32_t> g_ticks{0};
// Vigia tras cargar (diagnostico): a los 2 s toma 60 muestras (cada 50 ms) de donde esta cada hilo y registra el
// reparto por hilo; asi se compara una carga buena con una lenta. Tambien avisa si el juego deja de llegar al sondeo.
void Vigia() {
  std::thread([] {
    using namespace std::chrono;
    std::this_thread::sleep_for(seconds(2));
    if (Solicitud().paso == 0) return;
    const uint32_t t0 = g_ticks.load();
    const auto c0 = steady_clock::now();
    std::map<std::string, uint32_t> cuenta;
    std::vector<Hilo> hs;
    for (int k = 0; k < 60; ++k) {
      Foto(hs);
      Soltar(hs);
      for (size_t i = 1; i < hs.size(); ++i) {
        const Hilo& h = hs[i];
        char b[64];
        uint32_t m = 0;  // primer marco fuera de ntdll/kernelbase/ucrt
        while (m + 1 < h.nfr && (h.fr[m].mod == Fnv32("ntdll.dll") || h.fr[m].mod == Fnv32("KERNELBASE.dll") ||
                                  h.fr[m].mod == Fnv32("ucrtbase.dll") || h.fr[m].mod == Fnv32("MSVCP140.dll"))) ++m;
        std::snprintf(b, sizeof(b), "%u %s %s+%X", h.id, NombreEspera(h.espera), h.nfr ? NombreModulo(h.fr[m].mod) : "-",
                      h.nfr ? h.fr[m].off : 0);
        ++cuenta[b];
      }
      std::this_thread::sleep_for(milliseconds(50));
    }
    const double s = duration<double>(steady_clock::now() - c0).count();
    REXLOG_INFO("dbz3 estado: VIGIA {:.1f} cuadros/s de logica tras cargar; reparto por hilo (60 muestras):", (g_ticks.load() - t0) / s);
    for (auto& [k, n] : cuenta) if (n >= 6) REXLOG_INFO("dbz3 estado: VIGIA {} x{}", k, n);
  }).detach();
}
}  // namespace

void AvisarMapa() {
  if (REXCVAR_GET(dbz3_diag_estado)) mapa_abierto.store(true, std::memory_order_release);
}

static bool Selector(const std::wstring& en, Peticion& p) {
  if (en == L"menu") p.evento = Evento::menu;
  else if (en == L"combate") p.evento = Evento::combate;
  else if (en == L"mapa-heroe") p.evento = Evento::mapa;
  else {
    if (en.empty() || en.size() > 9 || en.find_first_not_of(L"0123456789") != en.npos) return false;
    p.evento = Evento::cuadro;
    p.objetivo = uint32_t(std::stoul(en));
    if (!p.objetivo) return false;
  }
  return true;
}

bool Armar() {
  if (!REXCVAR_GET(dbz3_diag_estado) || !std::getenv("DBZ3_NO_DIALOGS") || g_guest_eu) return false;
  auto& p = Solicitud();
  LeerModulos();
  if (const wchar_t* h = _wgetenv(L"DBZ3_TEST_ESTADO_HILOS")) {
    p.modo = Modo::hilos;
    p.cada = uint32_t(std::wcstoul(h, nullptr, 10));
    if (!p.cada) return false;
    REXLOG_INFO("dbz3 estado: inventario de hilos cada {} cuadros", p.cada);
    return true;
  }
  const wchar_t* cargar = _wgetenv(L"DBZ3_TEST_ESTADO_CARGAR");
  const wchar_t* arg = cargar ? cargar : _wgetenv(L"DBZ3_TEST_ESTADO_GUARDAR");
  if (!arg) return false;
  std::wstring s(arg);
  const auto pos = s.rfind(L'@');
  if (pos == s.npos || pos == 0) return false;
  p.ruta = s.substr(0, pos);
  if (!p.ruta.is_absolute() || !Selector(s.substr(pos + 1), p)) return false;
  const char* ref = std::getenv("DBZ3_TEST_ESTADO_600");
  p.referencia = ref && std::strcmp(ref, "1") == 0;
  if (p.referencia && p.evento == Evento::combate && (!std::getenv("DBZ3_RB_SOLO") || std::getenv("DBZ3_RB_COM") || std::getenv("DBZ3_RB_SCRIPT")))
    return false;
  if (cargar) {
    p.modo = Modo::cargar;
    const wchar_t* r = _wgetenv(L"DBZ3_TEST_ESTADO_REF");
    if (p.referencia && (!r || !std::filesystem::path(r).is_absolute())) return false;
    if (r) p.ref = r;
    auto& g = Carga();
    if (!LeerHilos(std::filesystem::path(p.ruta.wstring() + L".hilos"), g) || !LeerTodo(p.ruta, g.ram)) {
      REXLOG_ERROR("dbz3 estado: no se pudo leer el estado guardado");
      return false;
    }
    REXLOG_INFO("dbz3 estado: carga armada ({} hilos guardados, {} MB de RAM)", g.hilos.size(), g.ram.size() >> 20);
  } else {
    p.modo = Modo::guardar;
    p.ref = p.ruta.wstring() + L".600";
    REXLOG_INFO("dbz3 estado: guardado en punto seguro armado");
  }
  return true;
}

static void Inventario(PPCContext& ctx, uint8_t* base, Peticion& p, Hilo& propio) {
  static std::vector<Hilo> hs;
  static std::vector<std::pair<uint32_t, uint64_t>> vistos;  // (id, firma) ya registrados
  Foto(hs);
  hs[0] = std::move(propio);
  Soltar(hs);
  uint64_t conj = 1469598103934665603ull;
  uint32_t parados = 0;
  for (auto& h : hs) {
    conj = (conj ^ h.id) * 1099511628211ull;
    conj = (conj ^ h.firma) * 1099511628211ull;
    parados += h.parado;
  }
  REXLOG_INFO("dbz3 estado: hilos cuadro={} pantalla={} total={} parados={} conjunto={:016X}", p.cuadro,
              base[GuestAddr(0x824BA110, 0x824BA100)], hs.size(), parados, conj);
  for (auto& h : hs) {
    const std::pair<uint32_t, uint64_t> k{h.id, h.firma};
    if (vistos.size() >= 400 || std::find(vistos.begin(), vistos.end(), k) != vistos.end()) continue;
    vistos.push_back(k);
    REXLOG_INFO("dbz3 estado: hilo id={} h={:08X} ini={:08X} host={} espera={} firma={:016X} pila=[{}]", h.id, h.handle,
                h.inicio, h.host, NombreEspera(h.espera), h.firma, Texto(h, 20));
  }
  (void)ctx;
}

static void Guardar(PPCContext& ctx, uint8_t* base, Peticion& p, Hilo& propio, uint32_t screen, uint32_t mgr, int32_t& indice_mando) {
  static std::vector<Hilo> hs;
  std::vector<Archivo> arch;
  std::vector<Objeto> objs;
  std::vector<Ref<rex::system::XEvent>> evs;
  std::vector<Senal> sen;
  ListarArchivos(arch);
  ListarObjetos(objs);
  ListarEventos(evs);
  Foto(hs);
  hs[0] = std::move(propio);
  const Gpu g = LeerGpu();
  if (!TodosParados(hs) || !GpuQuieta(g)) {
    Soltar(hs);
    if (++p.intentos % 300 == 0 || p.intentos >= kIntentos) {
      uint32_t corriendo = 0;
      for (auto& h : hs) corriendo += !h.parado;
      REXLOG_INFO("dbz3 estado: sin punto seguro tras {} intentos ({} hilos corriendo, gpu w={} r={})", p.intentos, corriendo,
                  g.wptr, g.rptr);
      for (auto& h : hs) if (!h.parado) REXLOG_INFO("dbz3 estado: corriendo id={} pila=[{}]", h.id, Texto(h, 12));
    }
    if (p.intentos >= kIntentos) { p.terminado = true; REXLOG_ERROR("dbz3 estado: guardado fallido: no hubo punto seguro"); }
    return;
  }
  for (auto& a : arch) a.pos = a.f->position();
  std::vector<Region> regs;
  ListarRegiones(regs);
  LeerEventos(evs, sen);
  const uint64_t ticks = rex::chrono::Clock::QueryGuestTickCount(), base_t = rex::chrono::Clock::guest_system_time_base();
  const auto t0 = std::chrono::steady_clock::now();
  bool ok = false;
  if (FILE* f = _wfopen(p.ruta.c_str(), L"wbx")) {
    ok = Imagen(f, ctx, p, screen, mgr, Leer32(base, GA(0x82310670)));
    ok = std::fclose(f) == 0 && ok;
  }
  // Contextos leidos con los hilos aun suspendidos.
  ok = ok && EscribirHilos(std::filesystem::path(p.ruta.wstring() + L".hilos"), p.cuadro, hs, ticks, base_t, g, arch, objs, regs, sen);
  Soltar(hs);
  p.terminado = true;
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  if (!ok) { REXLOG_ERROR("dbz3 estado: captura incompleta; conservar aparte"); return; }
  LogObjetos("guardar");
  REXLOG_INFO("dbz3 estado: RAM cerrada cuadro={} pantalla={} punto seguro: {} hilos parados tras {} intentos, gpu w={}, {:.0f} ms",
              p.cuadro, screen, hs.size(), p.intentos, g.wptr, ms);
  p.cuadro_estado = p.cuadro;
  p.gestor_ref = mgr;
  p.paso = 1;
  indice_mando = mgr && p.referencia ? 0 : -1;
}

static void Cargar(PPCContext& ctx, uint8_t* base, Peticion& p, Hilo& propio, int32_t& indice_mando) {
  static std::vector<Hilo> hs;
  static std::array<uint32_t, 16> dif{};
  auto& g = Carga();
  std::vector<Archivo> arch;
  std::vector<Objeto> vivos;
  std::vector<Ref<rex::system::XEvent>> evs;
  ListarArchivos(arch);
  ListarObjetos(vivos);
  ListarEventos(evs);
  std::sort(arch.begin(), arch.end(), [](const Archivo& a, const Archivo& b) { return a.ruta < b.ruta; });
  Foto(hs);
  hs[0] = std::move(propio);
  const Gpu gv = LeerGpu();
  uint32_t n = Comparar(hs, g, dif);
  // Los archivos abiertos al guardar deben estar abiertos (misma ruta); los de mas del arranque vivo se quedan
  // abiertos sin uso (el juego los abre y cierra solo, p. ej. la musica del menu).
  std::vector<int> par_arch(g.archivos.size(), -1);
  bool archivos = true;
  for (size_t i = 0; i < g.archivos.size(); ++i) {
    for (size_t j = 0; j < arch.size() && par_arch[i] < 0; ++j)
      if (arch[j].ruta == g.archivos[i].ruta && std::find(par_arch.begin(), par_arch.end(), int(j)) == par_arch.end()) par_arch[i] = int(j);
    archivos = archivos && par_arch[i] >= 0;
  }
  const bool gpu = GpuQuieta(gv) && gv.disp == g.gpu.disp && gv.anillo == g.gpu.anillo && gv.mascara == g.gpu.mascara;
  g_fallo_ram = {};
  const bool ram = !n && gpu && archivos;
  if (ram) AplicarRam(g.ram, Paso::validar);  // solo diagnostico: Reconciliar arregla las reservas
  if (!ram) {
    Soltar(hs);
    ++p.intentos;
    if (p.intentos == 1 || p.intentos % 300 == 0 || p.intentos >= kIntentos) {
      REXLOG_INFO("dbz3 estado: intento {} sin coincidencia: {} hilos vivos / {} guardados, {} diferencias, archivos vivos/guardados {}/{} {}, gpu {}",
                  p.intentos, hs.size(), g.hilos.size(), n, arch.size(), g.archivos.size(), archivos ? "cubiertos" : "faltan",
                  gpu ? "ok" : "distinta");
      LogDiferencias(hs, g, dif, n);
      if (g_fallo_ram.bloques)
        REXLOG_INFO("dbz3 estado: RAM: {} bloques guardados caen fuera de memoria comprometida; primero heap={} {:08X}+{:X} "
                    "(estado {:X}, region {:08X}+{:X})", g_fallo_ram.bloques, g_fallo_ram.heap, g_fallo_ram.at, g_fallo_ram.n,
                    g_fallo_ram.estado, g_fallo_ram.base, g_fallo_ram.tam);
      if (p.intentos == 1) LogObjetos("cargar");
      for (size_t i = 0; i < std::max(arch.size(), g.archivos.size()); ++i)
        REXLOG_INFO("dbz3 estado: archivo {} vivo={:08X} {} guardado={:08X} {}", i, i < arch.size() ? arch[i].handle : 0,
                    i < arch.size() ? arch[i].ruta : "-", i < g.archivos.size() ? g.archivos[i].handle : 0,
                    i < g.archivos.size() ? g.archivos[i].ruta : "-");
    }
    if (p.intentos >= kIntentos) { p.terminado = true; REXLOG_ERROR("dbz3 estado: carga fallida: los hilos no coinciden"); }
    return;
  }
  // Punto seguro coincidente: todos los hilos suspendidos en la misma espera que al guardar.
  const auto t0 = std::chrono::steady_clock::now();
  const auto [liberadas, creadas] = Reconciliar(g.regiones);
  const uint32_t fuera = g_fallo_ram.bloques;
  g_fallo_ram = {};
  if (!AplicarRam(g.ram, Paso::validar)) {
    Soltar(hs);
    p.terminado = true;
    REXLOG_ERROR("dbz3 estado: carga fallida: {} bloques siguen fuera de memoria tras reconciliar (heap={} {:08X})",
                 g_fallo_ram.bloques, g_fallo_ram.heap, g_fallo_ram.at);
    return;
  }
  Mapa mapa;
  uint32_t votados = 0;
  std::vector<uint32_t> sin_pareja;
  const uint32_t sueltos = Remapear(g, vivos, hs, arch, mapa, votados, sin_pareja);
  AplicarRam(g.ram, Paso::escribir, &mapa);
  // Eventos emparejados: el mismo estado (senalado/no) que al guardar.
  uint32_t eventos = 0;
  for (auto& sn : g.senales) {
    auto m = mapa.find(sn.handle);
    const uint32_t hv = m == mapa.end() ? sn.handle : m->second;
    if (!hv || std::find(sin_pareja.begin(), sin_pareja.end(), sn.handle) != sin_pareja.end()) continue;
    for (auto& e : evs)
      if (e->handle() == hv) {
        uint32_t st = 0;
        e->Query(nullptr, &st);
        if (st != sn.estado) { sn.estado ? (void)e->Set(0, false) : (void)e->Reset(); ++eventos; }
        break;
      }
  }
  // Cabeceras guest de objetos sin pareja: quitar la marca del host (lista de espera vacia, como KeInitializeEvent)
  // para que el kernel cree uno nuevo desde la cabecera guardada en el primer uso.
  uint32_t soltadas = 0;
  for (uint32_t h : sin_pareja) {
    auto o = std::find_if(g.objetos.begin(), g.objetos.end(), [&](const Objeto& x) { return x.handle == h; });
    if (o == g.objetos.end() || !o->guest) continue;
    auto* cab = Mem()->TranslateVirtual<uint8_t*>(o->guest);
    if (BE(cab + 8) != uint32_t(rex::system::kXObjSignature)) continue;
    const uint32_t lista = _byteswap_ulong(o->guest + 8);
    std::memcpy(cab + 8, &lista, 4);
    std::memcpy(cab + 12, &lista, 4);
    ++soltadas;
  }
  uint32_t regs = 0;
  for (auto& h : hs) {
    auto it = std::find_if(g.hilos.begin(), g.hilos.end(), [&](const HiloG& s) { return s.id == h.id; });
    if (!h.ctx || it->ctx.empty()) continue;
    std::memcpy(static_cast<void*>(h.ctx), it->ctx.data(), sizeof(PPCContext));
    for (PPCRegister* r = &h.ctx->r3; r <= &h.ctx->r31; ++r)  // GPR con un handle guardado (32 bits altos a cero)
      if (auto m = mapa.find(r->u32); r->u64 <= 0xFFFFFFFFull && m != mapa.end()) { r->u64 = m->second; ++regs; }
  }
  for (size_t i = 0; i < g.archivos.size(); ++i) arch[par_arch[i]].f->set_position(g.archivos[i].pos);
  // Reloj guest: mismo tick y misma base que al guardar (los sellos de tiempo de la RAM guardada siguen valiendo).
  uint64_t* tick = RelojGlobal("?last_guest_tick_count_@chrono@rex@@3_KA");
  uint64_t* host = RelojGlobal("?last_host_tick_count_@chrono@rex@@3_KA");
  // Nunca hacia atras: el hilo de vblank de la GPU (graphics_system.cpp) guarda su ultimo vblank en ticks guest
  // y con el reloj atrasado su resta sin signo da la vuelta y dispara interrupciones sin parar (medido: 1-7
  // cuadros/s tras cargar, hilo de interrupciones en ExecuteInterrupt/XEvent::Set). Si el arranque vivo va por
  // delante del guardado, se conserva su reloj: el guest ve un salto hacia delante igual a la diferencia.
  const uint64_t vivo = rex::chrono::Clock::QueryGuestTickCount();
  const int64_t desfase_ms = int64_t(g.ticks - vivo) * 1000 / int64_t(rex::chrono::Clock::guest_tick_frequency());
  const bool reloj_guardado = g.ticks >= vivo;
  if (reloj_guardado && tick && host) { *host = rex::chrono::Clock::QueryHostTickCount(); *tick = g.ticks; }
  rex::chrono::Clock::set_guest_system_time_base(g.base_tiempo);
  // GPU: el CP esta quieto en gv.wptr; el guest guardado cree que va por g.gpu.wptr. Se reinicia el anillo del CP
  // (lectura a 0, misma base y tamano) y se rellena [0, wptr guardado) con NOPs (paquete tipo 2): el CP avanza
  // hacia delante hasta el puntero guardado. Avanzar desde gv.wptr dando la vuelta al anillo dejaba la mitad de
  // esas cargas a 1-7 cuadros/s (5 de 9 con vuelta, 0 de 14 sin vuelta; hilo de interrupciones GPU ocupado).
  {
    const uint32_t va = g.gpu.anillo;
    const uint32_t fis = Mem()->GetPhysicalAddress(va);  // lo mismo que MmGetPhysicalAddress del guest
    uint32_t log2 = 0;
    while ((4u << log2) < (g.gpu.mascara + 1) * 4u) ++log2;  // bytes = 4 << log2 -> size_log2 = log2 + 2 - 3
    for (uint32_t i = 0; i < g.gpu.wptr; ++i)
      *Mem()->TranslateVirtual<uint32_t*>(va + i * 4) = _byteswap_ulong(0x80000000u);
    rex::Runtime::instance()->graphics_system()->InitializeRingBuffer(fis, log2 - 1);
    rex::runtime::MMIOHandler::global_handler()->CheckStore(kMmioGpu + kRbWptr * 4, g.gpu.wptr);
  }
  if (auto* gs = static_cast<rex::graphics::GraphicsSystem*>(rex::Runtime::instance()->graphics_system())) {
    gs->ClearCaches();
    gs->InvalidateGpuMemory();
  }
  Soltar(hs);
  p.terminado = p.cargado = true;
  p.t_carga = std::chrono::steady_clock::now();
  Vigia();
  FILETIME c{}, e{}, k{}, u{};
  GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u);
  FILETIME ahora{};
  GetSystemTimeAsFileTime(&ahora);
  const double proc_s = double((uint64_t(ahora.dwHighDateTime) << 32 | ahora.dwLowDateTime) -
                               (uint64_t(c.dwHighDateTime) << 32 | c.dwLowDateTime)) / 1e7;
  REXLOG_INFO("dbz3 estado: memoria: {} bloques fuera antes de reconciliar, {} reservas liberadas, {} creadas", fuera, liberadas,
              creadas);
  REXLOG_INFO("dbz3 estado: reloj guest: guardado {} ms {} del vivo -> {}", desfase_ms < 0 ? -desfase_ms : desfase_ms,
              desfase_ms < 0 ? "por detras" : "por delante", reloj_guardado ? "se pone el guardado" : "se conserva el vivo");
  REXLOG_INFO("dbz3 estado: eventos: {} guardados, {} cambiados al estado guardado", g.senales.size(), eventos);
  REXLOG_INFO("dbz3 estado: handles: {} guardados, {} cambian de numero, {} por votos de la RAM, {} sin pareja ({} cabeceras guest soltadas), {} registros",
              g.objetos.size(), mapa.size(), votados, sueltos, soltadas, regs);
  REXLOG_INFO("dbz3 estado: CARGADO cuadro_guardado={} cuadro_local={} intentos={} hilos={} gpu {}->{} en {:.0f} ms; proceso {:.3f} s",
              g.cuadro, p.cuadro, p.intentos, hs.size(), gv.wptr, g.gpu.wptr,
              std::chrono::duration<double, std::milli>(p.t_carga - t0).count(), proc_s);
  g.ram.clear();
  g.ram.shrink_to_fit();
  const uint32_t mgr = Leer32(base, GA(0x823D6CF4));
  p.gestor_ref = Pelea(base, mgr) ? mgr : 0;
  p.cuadro_estado = g.cuadro;
  p.paso = 1;
  indice_mando = p.gestor_ref && p.referencia ? 0 : -1;
}

void Tick(PPCContext& ctx, uint8_t* base, int32_t& indice_mando) {
  auto& p = Solicitud();
  g_ticks.fetch_add(1);
  g_ultimo_tick.store(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
  indice_mando = -1;
  if (p.paso) {
    // Testigo: tras guardar (sin cargar) o tras cargar, 600 cuadros; en pelea t0..t599 usan ScriptPad(0..599).
    if (p.paso == 2 && p.cargado) {
      REXLOG_INFO("dbz3 estado: primer cuadro tras carga {:.0f} ms",
                  std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - p.t_carga).count());
    }
    if (p.gestor_ref && (Leer32(base, GA(0x823D6CF4)) != p.gestor_ref || !Pelea(base, p.gestor_ref))) {
      p.paso = 0;
      REXLOG_WARN("dbz3 estado: referencia interrumpida: termino la pelea");
      return;
    }
    if (p.gestor_ref && p.referencia && !p.ref.empty()) {  // biseccion: el gestor de cada cuadro del testigo
      static FILE* cuadros = _wfopen((p.ref.wstring() + L".cuadros").c_str(), L"wbx");
      if (cuadros) { std::fwrite(base + p.gestor_ref, 1, 35200, cuadros); if (p.paso == 600) std::fclose(cuadros); }
    }
    if (p.paso < 600) { if (p.gestor_ref && p.referencia) indice_mando = int32_t(p.paso); ++p.paso; return; }
    p.paso = 0;
    const uint32_t rng = Leer32(base, GA(0x82310670));
    const uint8_t screen = base[GuestAddr(0x824BA110, 0x824BA100)];
    if (!p.ref.empty()) {
      if (FILE* f = _wfopen(p.ref.c_str(), L"wbx")) {
        const uint32_t cab[] = {p.cuadro_estado, p.cuadro_estado + 600, p.gestor_ref, rng};
        bool ok = Escribir(f, "DBZ3REF1", 8) && Escribir(f, cab, sizeof(cab));
        std::vector<uint8_t> vacio(35200);
        ok = ok && Escribir(f, p.gestor_ref ? base + p.gestor_ref : vacio.data(), 35200);
        ok = std::fclose(f) == 0 && ok;
        if (!ok) REXLOG_ERROR("dbz3 estado: no se pudo escribir la referencia 600");
      }
    }
    uint64_t h = 1469598103934665603ull;
    if (p.gestor_ref) for (uint32_t i = 0; i < 35200; ++i) h = (h ^ base[p.gestor_ref + i]) * 1099511628211ull;
    REXLOG_INFO("dbz3 estado: referencia 600 cerrada cuadro={} pantalla={} rng={} gestor_fnv={:016X} {}", p.cuadro_estado + 600, screen, rng,
                h, p.cargado ? "tras carga" : "sin cargar");
    return;
  }
  if (p.terminado) return;
  ++p.cuadro;
  if (p.modo == Modo::hilos) {
    if (p.cuadro % p.cada == 0) { Hilo yo; Propia(yo, ctx); Inventario(ctx, base, p, yo); }
    return;
  }
  const uint8_t screen = base[GuestAddr(0x824BA110, 0x824BA100)];
  // El combate local pedido por el HUB puede conservar el ID de la pantalla anterior: la fuente es el gestor en estado 4.
  uint32_t mgr = Leer32(base, GA(0x823D6CF4));
  if (mgr && (mgr < 0x10000 || mgr > 0xC0000000u - 35200 || (mgr & 3))) mgr = 0;
  if (!p.intentos && ((p.evento == Evento::cuadro && p.cuadro < p.objetivo) || (p.evento == Evento::menu && screen != 5) ||
                      (p.evento == Evento::mapa && !mapa_abierto.load(std::memory_order_acquire)))) return;
  if (!Pelea(base, mgr)) mgr = 0;
  if (p.evento == Evento::combate && !mgr) return;
  Hilo yo;
  Propia(yo, ctx);  // unica llamada: misma pila del que pide al guardar y al cargar
  if (p.modo == Modo::guardar) Guardar(ctx, base, p, yo, screen, mgr, indice_mando);
  else Cargar(ctx, base, p, yo, indice_mando);
}
}  // namespace dbz3::estado
#endif
