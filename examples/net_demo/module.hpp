#pragma once
// NOTE: tchar must be defined before including this header.
// Include your project's platform/types header first.
// If you have no such header, a char fallback is provided below.
#ifndef tchar
typedef char tchar;
#endif

#include <cstdint>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

class IOConnection;
class Module;

typedef Module* (*ModuleFactory)(IOConnection* connection, void* token, const tchar* arguments);

/**
 * Base class for command modules.
 * Override OnReceive, OnDisconnect, and the constructor in derived classes.
 */
class Module {
public:
    static void Register(const tchar* id, ModuleFactory factoryfunction);
    static Module* Create(const tchar* modulename, IOConnection* connection, void* token, const tchar* arguments);
    static bool Exists(const tchar* modulename);
protected:
    Module(IOConnection* connection, void* token, const tchar* arguments);
public:
    virtual ~Module() = default;
    virtual void OnReceive(const uint8_t* message, const size_t len) = 0;
    virtual void OnDisconnect() = 0;
    virtual void Idle() {}
protected:
    bool Send(const uint8_t* message, const size_t len);
    bool Send(const tchar* text);
    void Exit();
    IOConnection* mConnection = nullptr;
    void*         mToken      = nullptr;
    std::vector<std::string> mArguments;  // one entry per whitespace-delimited token
};

class IOConnection {
public:
    typedef enum {
        IOCONNOPT_TXNODELAY,
    } tIOConnectionOption;

    virtual bool Send(void* token, const uint8_t* message, const size_t len) = 0;
    virtual bool Send(void* token, const tchar* text) = 0;
    virtual void Exit(void* token) = 0;
    virtual void SetOption(tIOConnectionOption optsel, int optval) = 0;
    virtual ~IOConnection() = default;
    virtual bool isFree(const size_t freespace = 12000) const = 0;
};

// ── Inline implementations ────────────────────────────────────────────────────

namespace detail {
inline std::unordered_map<std::string, ModuleFactory>& module_registry() {
    static std::unordered_map<std::string, ModuleFactory> r;
    return r;
}
}  // namespace detail

inline void Module::Register(const tchar* id, ModuleFactory f) {
    detail::module_registry()[id] = f;
}

inline Module* Module::Create(const tchar* name, IOConnection* conn, void* token, const tchar* args) {
    auto& r = detail::module_registry();
    auto it = r.find(name);
    return it != r.end() ? it->second(conn, token, args) : nullptr;
}

inline bool Module::Exists(const tchar* name) {
    return detail::module_registry().count(name) > 0;
}

inline Module::Module(IOConnection* conn, void* token, const tchar* args)
    : mConnection(conn), mToken(token) {
    if (args && *args) {
        std::istringstream iss(args);
        std::string tok;
        while (iss >> tok) mArguments.push_back(tok);
    }
}

inline bool Module::Send(const uint8_t* msg, const size_t len) {
    return mConnection && mConnection->Send(mToken, msg, len);
}

inline bool Module::Send(const tchar* text) {
    return mConnection && mConnection->Send(mToken, text);
}

inline void Module::Exit() {
    if (mConnection) mConnection->Exit(mToken);
}
