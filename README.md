# MuWM

MuWM is a tiling wayland compositor based on the [wlroots](https://gitlab.freedesktop.org/wlroots/wlroots) library.


# Features

- Tiling
- Per monitor workspaces
- Sticky Windows
- Lua configuration

# Installation

Install the following dependencies:

1. wlroots-0.20
2. wayland-server
3. wayland-protocols
4. wlr-protocols
5. LuaJIT
6. libinput
7. xkbcommon

Build tools:

- CMake (3.26 or newer)
- pkg-config
- wayland-scanner
- A C++23 compatible compiler (recent GCC or Clang)

Optional (for screen sharing and portals):

- xdg-desktop-portal and a backend such as xdg-desktop-portal-wlr

```shell
git clone https://github.com/dheerajshenoy/MuWM.git &&
cd MuWM &&
mkdir build &&
cd build &&
cmake .. -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr &&
cmake --build . &&
sudo cmake --install .
```

# Why another compositor ?

I want per monitor workspaces and lua configuration to script in my compositor. I don't like the existing compositors, so I decided to write my own.
