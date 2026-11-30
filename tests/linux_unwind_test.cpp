// #61/#19/#55 (Linux): a guest thread that exits calls pthread_exit(). glibc runs that forced unwind with
// libgcc_s (dlopen'ed privately), but libc++abi's personality resolved _Unwind_* to the bundled LLVM
// libunwind.so.1: two unwinders on one stack -> crash/hang (black screen at the DU ending).
// The package puts libgcc_s.so.1 first in dbz3's DT_NEEDED so every _Unwind_* resolves to it.
// This reproduces the exit path: a C++ frame with a destructor, then pthread_exit().
#include <pthread.h>

#include <cstdio>

static bool g_destructor_ran = false;

struct Guard {
  ~Guard() { g_destructor_ran = true; }
};

static void ExitFromCxxFrame() {
  Guard guard;
  pthread_exit(nullptr);
}

static void* ThreadBody(void*) {
  // No try/catch here: libc++abi aborts ("uncaught foreign exception") when a catch(...) rethrows glibc's
  // forced unwind; the guest threads only need their destructors run while the stack unwinds.
  ExitFromCxxFrame();
  return nullptr;
}

int main() {
  pthread_t thread;
  if (pthread_create(&thread, nullptr, ThreadBody, nullptr) != 0) return 2;
  pthread_join(thread, nullptr);
  std::puts(g_destructor_ran ? "unwind ok" : "destructor not run");
  return g_destructor_ran ? 0 : 1;
}
