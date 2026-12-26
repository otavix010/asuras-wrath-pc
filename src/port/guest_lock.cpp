// The atomic sections' fault handler and compare-and-swaps (guest_lock.h).

#include "guest_lock.h"

#include <windows.h>

// Microsoft x64: rcx the address, edx/rdx the expected value, r8 the new one. The handler counts on the offsets below.
extern "C" __attribute__((naked, noinline)) bool port_guest_cas32(void*, uint32_t, uint32_t) {
  __asm__(
      ".byte 0x89, 0xD0\n"                    //  0: mov eax, edx
      ".byte 0xF0, 0x44, 0x0F, 0xB1, 0x01\n"  //  2: lock cmpxchg [rcx], r8d
      ".byte 0x0F, 0x94, 0xC0\n"              //  7: sete al
      ".byte 0xC3\n"                          // 10: ret
      ".byte 0xF0, 0x83, 0x09, 0x00\n"        // 11: lock or dword ptr [rcx], 0
      ".byte 0x31, 0xC0\n"                    // 15: xor eax, eax
      ".byte 0xC3\n");                        // 17: ret
}

extern "C" __attribute__((naked, noinline)) bool port_guest_cas64(void*, uint64_t, uint64_t) {
  __asm__(
      ".byte 0x48, 0x89, 0xD0\n"              //  0: mov rax, rdx
      ".byte 0xF0, 0x4C, 0x0F, 0xB1, 0x01\n"  //  3: lock cmpxchg [rcx], r8
      ".byte 0x0F, 0x94, 0xC0\n"              //  8: sete al
      ".byte 0xC3\n"                          // 11: ret
      ".byte 0xF0, 0x83, 0x09, 0x00\n"        // 12: lock or dword ptr [rcx], 0
      ".byte 0x31, 0xC0\n"                    // 16: xor eax, eax
      ".byte 0xC3\n");                        // 18: ret
}

namespace port::guest_lock {

std::atomic<bool> g_handler{false};

namespace {

// Only gives the line back; the fault itself is the runtime's to solve, in the handlers after this one.
LONG CALLBACK OnFault(EXCEPTION_POINTERS* info) {
  if (info->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || !t_line) return EXCEPTION_CONTINUE_SEARCH;
  std::mutex* line = t_line;
  t_line = nullptr;
  t_lost = true;
  line->unlock();
  DWORD64& pc = info->ContextRecord->Rip;
  if (pc == reinterpret_cast<DWORD64>(&port_guest_cas32) + 2) {
    pc += 9;
    return EXCEPTION_CONTINUE_EXECUTION;
  }
  if (pc == reinterpret_cast<DWORD64>(&port_guest_cas64) + 3) {
    pc += 9;
    return EXCEPTION_CONTINUE_EXECUTION;
  }
  return EXCEPTION_CONTINUE_SEARCH;
}

}  // namespace

void InstallHandler() {
  static const bool installed = [] {
    const bool ok = AddVectoredExceptionHandler(1, OnFault) != nullptr;
    g_handler.store(true, std::memory_order_relaxed);
    return ok;
  }();
  (void)installed;
}

}  // namespace port::guest_lock
