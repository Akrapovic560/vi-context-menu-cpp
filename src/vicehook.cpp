#include "vicehook.hpp"

ViceHook g_hook;

template <class T>
static bool get(HMODULE module, const char* name, T& out) {
    FARPROC f = GetProcAddress(module, name);
    if (!f) return false;
    out = reinterpret_cast<T>(f);
    return true;
}

bool ViceHook::load() {
    HMODULE m = GetModuleHandleA("ViceHook.dll");
    if (!m) return false;
    bool ok = get(m, "scriptRegister", script_register_) && get(m, "scriptUnregister", script_unregister_) &&
              get(m, "scriptWait", script_wait_) && get(m, "blockGameInput", block_input_) &&
              get(m, "nativeInit", native_init_) && get(m, "nativePush64", native_push_) &&
              get(m, "nativeCall", native_call_) && get(m, "nativeExists", native_exists_) &&
              get(m, "spawnVehicle", spawn_);
    get(m, "getPadState", pad_);       // optional
    get(m, "getGameBase", game_base_); // optional
    return ok;
}

Result ViceHook::call(uint64_t id, const Arg* args, size_t count) const {
    native_init_(id);
    for (size_t n = 0; n < count; ++n) {
        const Arg& a = args[n];
        switch (a.kind) {
        case Arg::Int: native_push_(a.i); break;
        case Arg::Float: { uint32_t u; memcpy(&u, &a.f, 4); native_push_(u); break; }
        case Arg::Ent: native_push_(a.e.a); native_push_(a.e.b); break;
        case Arg::Vec: {
            uint32_t x, y, z;
            memcpy(&x, &a.v.x, 4); memcpy(&y, &a.v.y, 4); memcpy(&z, &a.v.z, 4);
            native_push_(static_cast<uint64_t>(x) | static_cast<uint64_t>(y) << 32);
            native_push_(z);
            break;
        }
        }
    }
    const uint64_t* r = native_call_();
    return r ? Result{r[0], r[1]} : Result{};
}

bool ViceHook::spawn_vehicle(uint64_t model, Vec3 at, float heading, Entity* out) const {
    SpawnVec v{{at.x, at.y, at.z, 0.0f}};
    int ok = spawn_(model, v, heading, out);
    return ok != 0 && !out->none();
}

uint16_t ViceHook::pad_buttons() const {
    if (!pad_) return 0;
    alignas(16) uint8_t pad[16]{};
    return pad_(pad) ? *reinterpret_cast<uint16_t*>(pad) : 0;
}
