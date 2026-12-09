# LuaBridge3 (vendored)

Header-only C++ <-> Lua binding library, copied unmodified from
https://github.com/kunitoki/LuaBridge3

- Version: tag `3.0-rc9`
- Commit: `d4d57cc2b195794eb50ad8f5682b67db045ddaeb`
- Licence: MIT, see `LICENSE.txt`
- Only the generated single header `Distribution/LuaBridge/LuaBridge.h` is kept.
  Do not edit it: upstream regenerates it.

To update, copy `Distribution/LuaBridge/LuaBridge.h` from a new tag over
`LuaBridge.h` and change the version and commit above.

## Usage

MuWM embeds LuaJIT (Lua 5.1 semantics). Include the Lua headers before
LuaBridge, or it fails with `Lua headers must be included prior to LuaBridge
ones`:

```cpp
#include <lua.hpp>
#include <LuaBridge/LuaBridge.h>
```

Keep all LuaBridge use in one module (`src/Lua.cpp`). Read/write data members
are bound with `addPropertyReadWrite("name", &T::member)`; `addProperty` is
read-only. C++ default arguments are not visible from Lua.
