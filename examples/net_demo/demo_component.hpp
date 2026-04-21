#pragma once
#include "ftxui_module.hpp"

namespace net_demo {

/**
 * Interactive FTXUI gallery served over a telnet connection.
 * Derives from FtxuiModule — the host only needs to call
 * OnReceive() and Idle(); all rendering and input handling
 * is done internally.
 */
class DemoModule : public FtxuiModule {
public:
    DemoModule(IOConnection* connection, void* token, const tchar* arguments);
    ftxui::Component CreateComponent() override;

    // ModuleFactory-compatible static constructor for Module::Register().
    static Module* Create(IOConnection* conn, void* token, const tchar* args) {
        return new DemoModule(conn, token, args);
    }
};

}  // namespace net_demo
