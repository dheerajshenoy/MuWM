# MuWM

MuWM is a tiling wayland compositor based on the [wlroots](https://gitlab.freedesktop.org/wlroots/wlroots) library.


# Features

- Tiling
- Per monitor workspaces
- Sticky Windows
- Lua configuration

# Installation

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
