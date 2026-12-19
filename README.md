# pickygit

pickygit is a terminal tool that splits a huge diff or a messy branch history into small, ordered
commits you can review one at a time. It is written in C++23 and runs the git you already have.

This is the walking skeleton. It builds and checks itself on Windows, Linux and macOS, and
`pickygit --version` is all it does so far.

## Build and check

You need a C++23 compiler, CMake 3.29 or newer, Ninja, clang-format 21, clang-tidy 21, Python 3,
and [vcpkg](https://github.com/microsoft/vcpkg) with `VCPKG_ROOT` pointing at it. On Windows, run
from a Developer PowerShell for Visual Studio.

```sh
cmake --workflow --preset check
build/check/pickygit --version
```

The first command configures, builds and tests. Every build also runs the lint and clang-tidy, and
the tests run under AddressSanitizer and UndefinedBehaviorSanitizer.

## Download

Each release has archives for Windows x64, Linux x64 and macOS on Apple silicon. The Windows build
needs no runtime installed, the Linux build needs glibc 2.39 or newer, and the macOS build needs
macOS 14 or newer.

## License

MIT, see [LICENSE](LICENSE).
