// EcoBusWindows.cpp — attach() of the Ecosystem Bus (layout v1) on Windows.
// The same scheme as on macOS: the bus lives in memory owned by the process (never freed); its address is
// published in the process environment tagged with the process id, so every plug-in file loaded into the same
// DAW process finds the same bus. A named mutex serialises creation. Compile this file once per Windows build.
#if defined (_WIN32)
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>

namespace eco
{
Shared* attachWindows()
{
    static const char* kEnv = "ECOSYSTEM_BUS_V1";
    const DWORD pid = GetCurrentProcessId();
    char mutexName[64];
    std::snprintf (mutexName, sizeof (mutexName), "Local\\ecosystem-bus-v1-%lu", (unsigned long) pid);
    HANDLE mtx = CreateMutexA (nullptr, FALSE, mutexName);
    if (mtx != nullptr) WaitForSingleObject (mtx, 5000);

    Shared* s = nullptr;
    char env[64] {};
    if (GetEnvironmentVariableA (kEnv, env, (DWORD) sizeof (env)) > 0)
    {
        long long p = 0; unsigned long long addr = 0;
        if (std::sscanf (env, "%lld:%llx", &p, &addr) == 2 && p == (long long) pid && addr != 0)
            s = reinterpret_cast<Shared*> ((uintptr_t) addr);
    }
    if (s == nullptr)
    {
        void* m = VirtualAlloc (nullptr, sizeof (Shared), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);   // zero-filled
        if (m != nullptr)
        {
            s = static_cast<Shared*> (m);
            s->version = kLayoutVersion;
            s->size = sizeof (Shared);
            s->magic.store (kMagic, std::memory_order_release);
            char buf[64];
            std::snprintf (buf, sizeof (buf), "%lld:%llx", (long long) pid, (unsigned long long) (uintptr_t) s);
            SetEnvironmentVariableA (kEnv, buf);
        }
    }
    if (mtx != nullptr) { ReleaseMutex (mtx); CloseHandle (mtx); }
    return s;
}

// 396 Core 0.8.0: the System block and member directory (EcoSystem.h), the same scheme
namespace sys
{
Shared* attachWindows()
{
    static const char* kEnv = "ECOSYSTEM_SYS_V1";
    const DWORD pid = GetCurrentProcessId();
    char mutexName[64];
    std::snprintf (mutexName, sizeof (mutexName), "Local\\ecosystem-sys-v1-%lu", (unsigned long) pid);
    HANDLE mtx = CreateMutexA (nullptr, FALSE, mutexName);
    if (mtx != nullptr) WaitForSingleObject (mtx, 5000);

    Shared* s = nullptr;
    char env[64] {};
    if (GetEnvironmentVariableA (kEnv, env, (DWORD) sizeof (env)) > 0)
    {
        long long p = 0; unsigned long long addr = 0;
        if (std::sscanf (env, "%lld:%llx", &p, &addr) == 2 && p == (long long) pid && addr != 0)
            s = reinterpret_cast<Shared*> ((uintptr_t) addr);
    }
    if (s == nullptr)
    {
        void* m = VirtualAlloc (nullptr, sizeof (Shared), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);   // zero-filled
        if (m != nullptr)
        {
            s = static_cast<Shared*> (m);
            s->version = kVersion;
            s->size = sizeof (Shared);
            for (auto& b : s->control.busProfile) b.store (-1);
            s->magic.store (kMagic, std::memory_order_release);
            char buf[64];
            std::snprintf (buf, sizeof (buf), "%lld:%llx", (long long) pid, (unsigned long long) (uintptr_t) s);
            SetEnvironmentVariableA (kEnv, buf);
        }
    }
    if (mtx != nullptr) { ReleaseMutex (mtx); CloseHandle (mtx); }
    return s;
}
} // namespace sys
} // namespace eco
#endif
