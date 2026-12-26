# pickygit

pickygit is a terminal tool that splits a huge diff or a messy branch history into small, ordered
commits you can review one at a time. It is written in C++23 and runs the git you already have.

Run with no arguments in a git repository, `pickygit` plans your uncommitted change. It orders
the changed files into commits by fixed rules, using the imports in TypeScript, C++, Rust, Python
and Go files, and prints the plan as one line of JSON. It writes no commit, moves no ref and never
touches your files. It doesn't title the commits or make them yet.

## Build and check

You need a C++23 compiler, CMake 3.29 or newer, Ninja, clang-format 21, clang-tidy 21, Python 3,
and [vcpkg](https://github.com/microsoft/vcpkg) with `VCPKG_ROOT` pointing at it. On Windows, run
from a Developer PowerShell for Visual Studio.

```sh
cmake --workflow --preset check
build/check/pickygit --version
```

The first command configures, builds and runs the quick tests. Every build also runs the lint and
clang-tidy, and the quick tests run under AddressSanitizer and UndefinedBehaviorSanitizer.
`cmake --workflow --preset heavy` makes a release build and runs the slow tests, the ones with very
large inputs, without sanitizers.

## Download

Each release has archives for Windows x64, Linux x64 and macOS on Apple silicon. The Windows build
needs no runtime installed, the Linux build needs glibc 2.39 or newer, and the macOS build needs
macOS 14 or newer. Every system needs git 2.36 or newer.

## License

MIT, see [LICENSE](LICENSE).
