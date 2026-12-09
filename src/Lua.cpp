#include "MuWM.hpp"

// clang-format off
#include "lua.hpp"
#include "LuaBridge/LuaBridge.h" // order is important: must be after lua.hpp
// clang-format on

void
MuWM::init_lua()
{
    L = luaL_newstate();
    luaL_openlibs(L);

    luabridge::getGlobalNamespace(L)
        .beginNamespace("muwm")
        .beginClass<MuWM>("MuWM")
        .addFunction("reload", &MuWM::reload)
        .addFunction("quit", &MuWM::quit)
        .addFunction("spawn", &MuWM::spawn)
        .endClass()
        .endNamespace();

    if (luaL_dofile(L, "init.lua") != LUA_OK)
    {
        wlr_log(WLR_ERROR, "Failed to load lua script: %s",
                lua_tostring(L, -1));
        lua_pop(L, 1);
    }
}
