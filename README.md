# Open Phone Abstraction Library

## Introduction

OPAL is a C++ class library for building multi-media applications. Originally
intended for Voice over IP (VoIP) it has grown extensively over the years. It
supports a number of standard protocols as well as some proprietary ones such
as Microsoft Lync. It is built on top of PTLib, which provides basic services
and some portability management.


## Building OPAL with CMake

CMake builds OPAL on macOS, Windows, Linux, MinGW-w64, Android, and iOS.
The library target is `opal`, and consumers use the imported target `OPAL::opal`.
On macOS and Linux the shared library is `libopal`, a debug build is `libopal_d`,
and a static build adds `_s` (`libopal_s` or `libopal_d_s`). 64-bit MSVC installs
`opal64` (`opal64d` for Debug); a static build is `opal64s` and `opal64sd`. Other
Windows toolchains keep `opal.dll`. OPAL links `PTLib::ptlib`, so build PTLib
with CMake first. See `README.Cmake` in the PTLib tree.

Requirements:

- CMake 3.16 or newer (3.20 or newer for C++23)
- a compiler for the selected C++ standard, which defaults to C++20
- a C11 compiler
- a PTLib CMake build or install

The default build is a shared Release library with codec plugins. Sample
programs are off until `-DOPAL_BUILD_SAMPLES=ON`. Protocol features follow
the options in `cmake/OPALOptions.cmake`. A feature that needs something
PTLib was built without is turned off. Set that option to `ON` to make the
missing PTLib feature a configure error.

SRTP uses libsrtp2 when PTLib has OpenSSL. Acoustic echo cancellation
uses speexdsp when it is present, and the bundled Speex code otherwise.
Codec plugins are described [below](#codec-plugins).

`cmake -LH build` lists the `OPAL_*` options.

### Common commands

From the top of the OPAL tree, with `<ptlib>` either a PTLib install prefix
or a PTLib CMake build directory that contains `PTLibConfig.cmake`:

```sh
cmake -S . -B build -DOPAL_PTLIB_DIR=<ptlib>
cmake --build build
cmake --install build --prefix /usr/local
```

Remove the files from that install with:

```sh
cmake --build build --target uninstall
```

Use the same privileges as the install. A prefix such as `/usr/local` needs
`sudo` on both commands. `uninstall` reads `install_manifest.txt` in the build
tree, so it removes the last prefix this tree was installed to. Empty
directories created for those files are removed. The prefix itself is left
in place.

Useful options, passed on the first cmake command:

| Option | Effect |
| --- | --- |
| `-DBUILD_SHARED_LIBS=OFF` | static library |
| `-DOPAL_BUILD_SAMPLES=ON` | sample programs, including OpenPhone when `wx-config` and `wxrc` are found |
| `-DOPAL_PLUGINS=OFF` | library only, no codec plugins |
| `-DOPAL_T38_CAPABILITY=OFF` | omit T.38 and fax, including the SpanDSP plugin and the fax sample |
| `-DOPAL_OPALMIN=ON` | omit T.38, fax, RFC 4175, T.120, Skinny, and line interface devices. Also turns obsolete codecs off |
| `-DOPAL_OBSOLETE_CODECS=ON` | enable Speex, iLBC, LPC-10, H.261, G.722, G.722.1, G.722.2, G.726, G.728, GSM 06.10, Theora, G.723.1, and VoiceAge G.729. These are off by default |
| `-DOPAL_CXX_STANDARD=17` | C++ standard 17, 20, or 23 (default 20). Written to `opal_config.h` as `OPAL_CXX_STANDARD`, and required of projects that link `OPAL::opal`. Use the same value as `PTLIB_CXX_STANDARD`. 23 needs CMake 3.20 |
| `-DCMAKE_BUILD_TYPE=Debug` | single-config generators (Ninja, Makefiles) |

Single-config generators also accept:

```sh
cmake --build build --target debug
cmake --build build --target both
```

`debug` configures a second tree in `build/debug` with `CMAKE_BUILD_TYPE=Debug`.
That build keeps `PTRACE`, the same way PTLib's `debug` target does. When
`<ptlib>/debug` already contains a PTLib CMake package, the debug tree links
that library. `both` builds the default tree and the debug tree.

Visual Studio and other multi-config generators use `--config` instead:

```sh
cmake --build build --config Release
cmake --build build --config Debug
```

Install produces:

- the public headers and `opal_config.h`
- the shared or static library
- `lib/pkgconfig/opal.pc`, which requires ptlib
- `lib/cmake/OPAL/OPALConfig.cmake`
- codec plugins under `lib/opal-<version>/{audio,video,fax}`

MinGW and Cygwin install plugins into a `plugins` directory under the
prefix. A program looks there when it is started with that layout.

### Using OPAL from another project

A CMake application uses the CMake package. `OPALConfig.cmake` defines the
imported target `OPAL::opal` and loads PTLib. A program links both imported
targets. The build directory is a CMake package too, so a consumer can use
OPAL before it is installed. Set `OPAL_DIR` to the build directory or to an
install prefix, and set `PTLib_DIR` the same way when PTLib is outside the
default search path. A prefix already on `CMAKE_PREFIX_PATH` is found with
no extra variable.

```cmake
cmake_minimum_required(VERSION 3.16)
project(myapp LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PTLib CONFIG REQUIRED)
find_package(OPAL CONFIG REQUIRED)
add_executable(myapp main.cxx)
target_link_libraries(myapp PRIVATE OPAL::opal PTLib::ptlib)
```

Configure it against a build tree or an install prefix:

```sh
cmake -S . -B build \
  -DPTLib_DIR=<ptlib-build-or-prefix> \
  -DOPAL_DIR=<opal-build-or-prefix>
```

For an install under `/usr/local`, `CMAKE_PREFIX_PATH=/usr/local` is enough and
`PTLib_DIR` and `OPAL_DIR` can be omitted. Linking `OPAL::opal` requires the C++
standard this OPAL was built with. That value is `OPAL_CXX_STANDARD` in
`opal_config.h`. The default is 20. PTLib headers follow `P_CXX_STANDARD` from
the PTLib build.

A Linux application can also build a binary `.deb` of itself. `install()`
names the files CPack puts in the package, and `include(CPack)` adds the
`package` target. Put this after the executable is defined. Add `VERSION` to
the `project()` call, as in `project(myapp VERSION 1.0.0)`, to set the package
version.

```cmake
include(GNUInstallDirs)
install(TARGETS myapp
  RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(CPACK_GENERATOR "DEB")
  set(CPACK_PACKAGE_NAME "myapp")
  set(CPACK_PACKAGE_CONTACT "Name <email@example.com>")
  set(CPACK_DEBIAN_PACKAGE_MAINTAINER "${CPACK_PACKAGE_CONTACT}")
  set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "My OPAL application")
  set(CPACK_DEBIAN_PACKAGE_SECTION "comm")
  set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
  set(CPACK_DEBIAN_FILE_NAME "DEB-DEFAULT")
  include(CPack)
endif()
```

`CPACK_DEBIAN_PACKAGE_SHLIBDEPS` records a dependency on the installed ptlib
and opal packages. Install `dpkg-dev` so cpack can run `dpkg-shlibdeps`, and
install those `.deb` packages first so the SONAMEs map to package names.
Configure with `-DCMAKE_INSTALL_PREFIX=/usr`, then:

```sh
cmake --build build --target package
```

The `.deb` is written in the build directory.

Plugins in the build tree land in `build/plugins/{audio,video,fax}`. The
path compiled into libopal is the install directory. To load the plugins
from a build tree, point `PTLIBPLUGINDIR` at that plugins directory:

```sh
export PTLIBPLUGINDIR="$PWD/build/plugins"
```

OpenPhone is part of the sample build when wxWidgets supplies both
`wx-config` and `wxrc`. Homebrew's wxWidgets package provides both.

### Creating a new application

`cmake/OPALNewApp.cmake` writes a `CMakeLists.txt` for a program that uses
PTLib and OPAL. Run it from the application directory, which is where
the file is written. CMake is the only requirement. The script does not
prompt. The project name is that directory's name. With no source list,
the `.c`, `.cxx`, `.cpp`, and header files beside the new `CMakeLists.txt` are
used. `OPAL_NEW_APP_SOURCES` names subdirectories to search recursively,
separated by semicolons, such as `App` or `src;include`. OPAL is the tree
that contains the script, and PTLib is the sibling `ptlib` directory when
that checkout exists.

```sh
cmake -P /path/to/opal/cmake/OPALNewApp.cmake

cmake -DOPAL_NEW_APP_SOURCES=App \
  -P /path/to/opal/cmake/OPALNewApp.cmake
```

The install, including the .deb package, puts the script and its
template beside `OPALConfig.cmake` in `<libdir>/cmake/OPAL`, which is
`/usr/local/lib/cmake/OPAL` by default. Run from there, it points the new
program at that installed OPAL, and PTLib is found on the default search
path unless `OPAL_NEW_APP_PTLIB` is given:

```sh
cmake -P /usr/local/lib/cmake/OPAL/OPALNewApp.cmake
```

If the PTLib or OPAL directory in the generated file is a source tree
with no build in it, the installed package is used instead.

The generated file accepts a source tree, a build directory, or an
install prefix for each library. Build PTLib and OPAL first, then from
the new program's directory:

```sh
cmake -S . -B build
cmake --build build
```

An existing `CMakeLists.txt` is left unchanged. Replace it by passing
`-DOPAL_NEW_APP_FORCE=ON` before `-P`. Other overrides, also before `-P`:

```sh
cmake -DOPAL_NEW_APP_NAME=<project> \
  -DOPAL_NEW_APP_SOURCES=<dir>[;<dir>...] \
  -DOPAL_NEW_APP_PTLIB=<ptlib-checkout-or-prefix> \
  -P /path/to/opal/cmake/OPALNewApp.cmake
```

### pkg-config

pkg-config reads `opal.pc` after install. The copy written into the build
directory already contains the install prefix, so it describes the
installed tree. If that prefix is outside the default search path:

```sh
export PKG_CONFIG_PATH=/usr/local/lib/pkgconfig
pkg-config --cflags --libs opal
```

`opal.pc` requires ptlib, so that command follows the requirement and prints
both libraries, such as `-lopal` and `-lpt`. Its `Cflags` line is empty. The `-I`
comes from `ptlib.pc`, which means both libraries are installed under the
same prefix. The C++ standard is recorded in `ptlib.pc` as the `cxxflags` and
`cplusplus_std` variables, as `-std=c++NN` for the standard selected when
PTLib was built. `pkg-config --cflags` leaves that flag out, so the program
still needs to compile as that standard. `Libs.private` in `ptlib.pc` is empty, so
`pkg-config --static` does not add OpenSSL, libdl, or the other libraries a
static link needs.

### Codec plugins

Plugins are on by default. `-DOPAL_PLUGINS=OFF` builds libopal alone.
`cmake --build build` builds every plugin that configure accepted.
Each plugin is a loadable module named `<codec>_ptplugin`. The suffix is
`.dylib` on macOS, `.dll` on Windows and Cygwin, and `.so` elsewhere. Plugins
link PTLib. They are loaded by libopal at run time and are not part of
the libopal link line.

Build one plugin after configure:

```sh
cmake --build build --target opus_ptplugin
```

On Visual Studio add `--config Release`. The CMake target is the file name
without the suffix, for example `h264_ffmpeg_ptplugin`.

Build-tree layout:

```text
build/plugins/audio/<codec>_ptplugin.<suffix>
build/plugins/video/<codec>_ptplugin.<suffix>
build/plugins/fax/<codec>_ptplugin.<suffix>
build/plugins/lid/<name>_ptplugin.<suffix>
```

Install copies that tree to `lib/opal-<version>/{audio,video,fax,lid}`. MinGW
and Cygwin use `plugins/{audio,video,fax,lid}` under the install prefix. The
directory compiled into libopal is the install path. A program run from
the build tree loads plugins when `PTLIBPLUGINDIR` points at `build/plugins`:

```sh
export PTLIBPLUGINDIR="$PWD/build/plugins"
```

On Windows set `PTLIBPLUGINDIR` to the same plugins directory. OPAL walks
those `audio`, `video`, `fax`, and `lid` subdirectories and loads files whose name
ends in `_ptplugin` and whose suffix matches the platform.

These plugins are built from sources in the tree:

- audio: `gsmamrcodec`, `iSAC`, `ima_adpcm`, `silk`

`-DOPAL_OBSOLETE_CODECS=ON` also builds these from sources in the tree:

- audio: `g722`, `g7221`, `g7222`, `g726`, `gsm0610`, `iLBC`, `lpc10`
- video: `h261_vic`

`plugins/LID/sample_lid.cxx` is an example line-interface plugin. It is not
built. The plugin reports one device named `sample` and does not drive
hardware. Copy that file to start a
plugin for a real device. A `NULL` function pointer in the definition means
that call is unimplemented.

Obsolete codecs stay out of the build until `-DOPAL_OBSOLETE_CODECS=ON`.
That flag also builds Speex, from the system library when pkg-config finds
`speex` and from `plugins/audio/Speex/libspeex` otherwise. The target is
`speex_ptplugin` in either case. SpeexDSP acoustic echo cancellation stays
in the default build. On Windows, the same flag builds G.723.1 ACM, and
VoiceAge G.729 when `va_g729/va_g729a.h` has been unpacked beside the plugin.

These plugins are added when pkg-config finds the named module. Configure
prints a skip line when the module is absent. Install the library and run
cmake again to pick it up.

| Plugin | pkg-config module |
| --- | --- |
| `opus` | `opus` |
| `celt` | `celt` |
| `spandsp` | `spandsp` (`fax/spandsp_ptplugin`) |
| `h263_ffmpeg` | `libavcodec` |
| `h264_ffmpeg` | `libavcodec`, `libswscale` |
| `h265_ffmpeg` | `libavcodec` |
| `mpeg4_ffmpeg` | `libavcodec` |
| `aac` | `libavcodec` |
| `theora` | `theoraenc theoradec ogg` |
| `vp8_webm` | `vpx` |
| `vp9_webm` | `vpx` |
| `openh264` | `openh264` |

The H.264 FFmpeg plugin uses whatever H.264 encoder libavcodec provides,
including libx264 built into FFmpeg.
`openh264` uses the headers under `plugins/video/openh264/inc_*` and the
installed libopenh264.

SBC is built only when `plugins/audio/SBC` contains the BlueZ SBC sources.
The copies in the repository are placeholders, so configure skips it
until those sources are present.

### Testing codecs

With `-DOPAL_BUILD_SAMPLES=ON`, the `codectest` CTest entry checks every
audio and video codec in the build, including the plugins in
`build/plugins`. Each codec runs in its own process, so a crash or hang is
reported as a failure and the remaining codecs still run.

```sh
ctest --test-dir build -R codectest -V
```

On Visual Studio add `-C Release`.

The same test runs directly, in one process, for all codecs or for those
named on the command line. It exits with a non-zero status on any failure.

```sh
PTLIBPLUGINDIR="$PWD/build/plugins" build/samples/codectest --selftest
PTLIBPLUGINDIR="$PWD/build/plugins" build/samples/codectest --selftest -i Opus-16 VP8-WebM
```

Each codec encodes and decodes a generated signal held in memory, so no
sound card, camera or display is needed. Audio codecs get three seconds of
a speech-like signal. The test checks the decoded duration, level, loudness
envelope and spectrum, and also the signal-to-noise ratio for G.711. Video
codecs get 30 CIF frames of a moving pattern, and the test checks the
number of decoded frames and their PSNR. `-i` shows the full log for
passing codecs too. The limits are at the top of
`samples/codectest/selftest.cxx`.

### vcpkg

`vcpkg.json` lists the optional libraries. PTLib has its own manifest in
the PTLib tree; use the same vcpkg checkout for both configures and leave
manifest mode on (do not pass `-DVCPKG_MANIFEST_MODE=OFF`). Each tree gets
its own `build/vcpkg_installed`. OPAL's manifest always installs openssl,
expat, and sdl2 so `PTLibConfig.cmake`'s `find_dependency` calls succeed.
On Windows it also installs cyrus-sasl, libpcap, lua, and gstreamer.
PTLib links those when the probes succeed, and the exported config then
requires their pkg-config modules (libsasl2, libpcap, and the GStreamer
modules) or the Lua CMake package. cyrus-sasl installs `libsasl.dll` and
`libsasl.lib`.
The default features are libsrtp, speexdsp, and ffmpeg.

On Windows, CMake loads the vcpkg toolchain the same way PTLib does
(see that tree's `README.Cmake`) unless one was already given or
`-DOPAL_USE_VCPKG=OFF` is set. It also installs the codec ports vcpkg
can build for Visual Studio: Opus, libvpx, and OpenH264.
`-DOPAL_OBSOLETE_CODECS=ON` adds Speex and Theora. An explicit
`-DVCPKG_MANIFEST_FEATURES` list replaces that automatic set. The
default features are still installed. On other systems, pass the
toolchain file yourself:

```sh
cmake -S . -B build -DOPAL_PTLIB_DIR=<ptlib> "-DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake"
```

`-DOPAL_BUILD_SAMPLES=ON` also enables the `wxwidgets` feature, which supplies
wxWidgets and `wxrc` for OpenPhone. Reconfigure after changing features so
vcpkg can install them. `wxrc` is taken from that install's `tools/wxwidgets`
directory.

CELT and SpanDSP are not in the vcpkg registry, so those two plugins
still need a library CMake can find with pkg-config.

### macOS

Install Xcode or the Xcode command line tools, then CMake. Build PTLib
first (see `README.Cmake` in the PTLib tree for its Homebrew packages).
Homebrew supplies the OPAL codec and sample dependencies:

```sh
brew install cmake pkgconf opus speex speexdsp ffmpeg theora libvpx \
  srtp openh264
```

| Package | Purpose |
| --- | --- |
| `srtp` | libsrtp2 (SRTP; pkg-config name `libsrtp2`) |
| `opus` | Opus audio plugin |
| `speex` | Speex audio plugin |
| `speexdsp` | acoustic echo cancellation |
| `ffmpeg` | H.263 and related video plugins, and the AAC audio plugin |
| `theora` | Theora video plugin |
| `libvpx` | VP8 and VP9 video plugins |
| `openh264` | OpenH264 video plugin |
| `spandsp` | T.38 / fax plugin (optional) |
| `wxwidgets` | OpenPhone (`-DOPAL_BUILD_SAMPLES=ON`) |

CELT is not packaged in Homebrew; that plugin stays off unless libcelt is
available another way. Use the same `-DCMAKE_PREFIX_PATH` PTLib was
configured with so both builds see the same libraries, for example
`/opt/homebrew` on Apple silicon or `/usr/local` on Intel.

```sh
cmake -S . -B build -DOPAL_PTLIB_DIR=<ptlib> \
  -DCMAKE_PREFIX_PATH=/opt/homebrew -DOPAL_BUILD_SAMPLES=ON
cmake --build build
cmake --install build --prefix "$HOME/opal"
```

### Windows

Use Visual Studio 2022 or later, with the C++ desktop workload, and CMake.
Build PTLib with the same generator, then from this directory run
`configure_vs.bat`. It writes `build\OPAL.sln` plus the vcxproj files.
Visual Studio 2026 writes `build\OPAL.slnx` instead of `build\OPAL.sln`.
When the PTLib directory is a Visual Studio build, its projects are added
to this solution under the PTLib folder. Configure PTLib with the same
generator first. Pass `-DOPAL_INCLUDE_PTLIB_PROJECTS=OFF` to leave them out.
With no argument it uses `..\ptlib\build` when that directory contains
`PTLibConfig.cmake`. Pass a PTLib build directory or install prefix
otherwise:

```bat
configure_vs.bat
configure_vs.bat C:\ptlib\build
```

If `VCPKG_ROOT` is set, the script passes that vcpkg toolchain to CMake.
Otherwise CMake looks for a checkout itself. See the [vcpkg](#vcpkg) section.
Visual Studio 2022 is configured with `vs_2022.bat`. Build PTLib with
`ptlib\vs_2022.bat` first. With no argument, OPAL uses `..\ptlib\build_2022`
when that directory contains `PTLibConfig.cmake`. The script writes
`build_2022\OPAL.sln` and uses a current vcpkg, cloning one into
`C:\src\vcpkg` when `VCPKG_ROOT` is unset or too old to build the ports.

```bat
vs_2022.bat
vs_2022.bat C:\ptlib\build_2022
cmake --build build_2022 --config Release
```

Visual Studio 2026 is configured with `vs_2026.bat`. Build PTLib with
`ptlib\vs_2026.bat` first. With no argument, OPAL uses `..\ptlib\build_2026`.
The script writes `build_2026\OPAL.slnx`.

```bat
vs_2026.bat
vs_2026.bat C:\ptlib\build_2026
cmake --build build_2026 --config Release
cmake --install build_2022 --config Release --prefix C:\opal
```

`cmake --help` lists the generator name for a newer Visual Studio.
Multi-config builds pass `--config Release` or `--config Debug` on both the
build and the install command.

Optional libraries come from vcpkg when that toolchain is found. See the
[vcpkg](#vcpkg) section. Pass the toolchain file only when CMake should use a
checkout it would not find on its own:

```text
-DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake
```

V8 JavaScript comes from PTLib. OPAL does not look for a V8 library of
its own. On Windows, PTLib leaves V8 out of a default configure. Pass
`-DPTLIB_V8=ON` on the PTLib configure to search the same directories as
`configure.exe`, or `-DPTLIB_V8_DIR` when the build is somewhere else. If
that search finds nothing and no directory was given, PTLib is built
without V8 and OPAL has no JavaScript interpreter. See the Windows
section of `README.Cmake` in the PTLib tree.

### Linux

Install CMake, a compiler for the selected C++ standard (C++20 by default),
pkg-config, and the development packages for the codecs you want. On Debian
and Ubuntu that is typically `build-essential`, `cmake`, `pkg-config`,
`libopus-dev`, `libspeex-dev`, `libspeexdsp-dev`, `libavcodec-dev`,
`libtheora-dev`, `libvpx-dev`, and `libsrtp2-dev`. wxWidgets is needed for
OpenPhone.

```sh
cmake -S . -B build -DOPAL_PTLIB_DIR=<ptlib>
cmake --build build
sudo cmake --install build --prefix /usr/local
```

#### Debian packages

A Linux configure can also build one binary `.deb`. It contains the same
files as `cmake --install`: the shared library, codec plugins, headers,
`opal.pc`, and the CMake package files. There is no separate development
package and no source package.

Install the PTLib `.deb` first, and install `dpkg-dev` so cpack can run
`dpkg-shlibdeps`, which then records the dependency on the installed ptlib
package. The package installs under `CMAKE_INSTALL_PREFIX`, the same prefix
that is compiled into the codec plugin directory, `opal.pc` and the CMake
package files. The default is `/usr/local`; configure with
`-DCMAKE_INSTALL_PREFIX=/usr` for a package that installs under `/usr`:

```sh
cmake -S . -B build -DCMAKE_INSTALL_PREFIX=/usr -DOPAL_PTLIB_DIR=/usr
cmake --build build
cmake --build build --target package
```

Installing or removing the package runs `ldconfig` through dpkg's trigger. The
library directory must be one `ldconfig` searches: `/usr/lib`,
`/usr/local/lib` and the multiarch directories are; a prefix such as
`/opt/opal` also needs an `/etc/ld.so.conf.d` entry.

The `package` target writes `opal_<version>_<arch>.deb` in the build
directory. `cpack -G DEB` from that directory does the same thing. The
Debian version uses `~alpha` or `~beta` in place of the hyphen in the OPAL
version, so `4.0.0-alpha` is packaged as `4.0.0~alpha`.

`Depends` lists libpt and the shared libraries this build actually linked.
Install the package with:

```sh
sudo dpkg -i build/opal_*.deb
```

### MinGW-w64

Use the 64-bit MinGW-w64 toolchain, and a PTLib build made with that same
toolchain. Plugins are installed into a `plugins` directory next to the
process.

From an MSYS2 mingw64 shell, where gcc is already `x86_64-w64-mingw32-gcc`:

```sh
cmake -S . -B build -G Ninja -DOPAL_PTLIB_DIR=<ptlib>
cmake --build build
cmake --install build --prefix /mingw64
```

Cross compiling from Linux:

```sh
cmake -S . -B build-mingw \
  -DOPAL_PTLIB_DIR=<ptlib-mingw> \
  -DCMAKE_SYSTEM_NAME=Windows \
  -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc \
  -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ \
  -DCMAKE_FIND_ROOT_PATH=/usr/x86_64-w64-mingw32
cmake --build build-mingw
```

`CMAKE_FIND_ROOT_PATH` is the prefix that holds the MinGW builds of the
codec libraries. CMake will not use the host Linux copies. `<ptlib-mingw>`
is a PTLib build configured for the same cross compiler.

Cross compiling from macOS, after `brew install mingw-w64`. Delete
`build-mingw` first if a previous configure already cached the host `ar`.
CMake otherwise picks `/usr/bin/ar`, which cannot read the response files
it writes for a Windows link, and the compiler test fails.

```sh
cmake -S . -B build-mingw \
  -DOPAL_PTLIB_DIR=<ptlib-mingw> \
  -DCMAKE_SYSTEM_NAME=Windows \
  -DCMAKE_SYSTEM_PROCESSOR=x86_64 \
  -DCMAKE_C_COMPILER=/opt/homebrew/bin/x86_64-w64-mingw32-gcc \
  -DCMAKE_CXX_COMPILER=/opt/homebrew/bin/x86_64-w64-mingw32-g++ \
  -DCMAKE_RC_COMPILER=/opt/homebrew/bin/x86_64-w64-mingw32-windres \
  -DCMAKE_AR=/opt/homebrew/bin/x86_64-w64-mingw32-ar \
  -DCMAKE_RANLIB=/opt/homebrew/bin/x86_64-w64-mingw32-ranlib
cmake --build build-mingw
```

On an Intel Mac the Homebrew prefix is `/usr/local` instead of `/opt/homebrew`.
`CMAKE_AR` and `CMAKE_RANLIB` must be set on this first configure.

### Android

Use the Android NDK toolchain file, and a PTLib static library built with
the same ABI and platform. Desktop packages on the host are not used.

```sh
cmake -S . -B build-android \
  -DOPAL_PTLIB_DIR=<ptlib-android> \
  -DCMAKE_TOOLCHAIN_FILE=$ANDROID_NDK/build/cmake/android.toolchain.cmake \
  -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=android-24 \
  -DBUILD_SHARED_LIBS=OFF
cmake --build build-android
```

`ANDROID_ABI` is one of `arm64-v8a`, `armeabi-v7a`, `x86_64`, or `x86`. Repeat the
configure and build once per ABI. Codec plugins that need a host
pkg-config library are skipped. Put Android builds of those libraries on
`CMAKE_PREFIX_PATH` and `CMAKE_FIND_ROOT_PATH` when you want them.

### iOS

Configure with CMake's iOS system name. This requires Xcode and a PTLib
build made with the same SDK and architectures.

```sh
cmake -S . -B build-ios -G Xcode \
  -DOPAL_PTLIB_DIR=<ptlib-ios> \
  -DCMAKE_SYSTEM_NAME=iOS \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 \
  -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build build-ios --config Release
```

The device SDK is the default. The simulator uses:

```text
-DCMAKE_OSX_SYSROOT=iphonesimulator
```

Host Homebrew libraries are not used for an iOS build.
