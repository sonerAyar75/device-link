# Contributing

## What belongs here

A part belongs here once a second project really uses it. The commands of a project never do: the library must not know what a payload means.

Of the support for a chip, only what carries bytes belongs here: UART, USB, and the tick the engine needs. Processor clock, motors and sensors stay in the project.

## Building and testing

| Tool | Needed for |
|---|---|
| CMake 3.16, a C99 and a C++17 compiler | the C library and its tests |
| .NET SDK 8 or newer | the PC library and its tests |
| Doxygen 1.9.8 or newer | the API reference |

```
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release
dotnet test dotnet/DeviceLink.sln
```

The drivers need the headers of a chip and are compiled by the firmware projects. The tests cover everything above them, with a fake driver behind the real driver headers.

## Rules

- C99 without heap and without blocking calls. The code compiles without warnings.
- The dependencies point one way, see [Architecture](docs/architecture.md): the engine includes no driver, a driver knows nothing about the protocol.
- A change of the bytes on the wire starts in [the protocol](docs/protocol.md), including its test vectors; then both implementations follow.
- Every header can be included from C++.
- `SimulatedDevice` follows the same rules as `c/comm`. A change of one is a change of both.

## Documentation

```
cmake --build build --target docs
```

The pages are in `build/docs/html/index.html`. Without CMake, create `build/docs` and run `doxygen docs/doxygen/Doxyfile` from the root. The run fails on every undocumented function, parameter or member and on every broken reference.

- The public C API is documented in the header, with `@param` and `@return`. Say what the type does not show: units, ranges, who owns a buffer, whether an interrupt may call it, what happens on failure.
- C# uses XML comments, with `<remarks>` for threads and lifetimes.
- A new C module gets a topic in `docs/doxygen/groups.dox` and joins it with `@addtogroup`.
- Comments inside a function say why, not what.

## Releasing

1. Write the changes into [CHANGELOG.md](CHANGELOG.md).
2. Set the version in `CMakeLists.txt`, `dotnet/Directory.Build.props` and `docs/doxygen/Doxyfile`.
3. Run all tests and build the documentation.
4. Tag `main` with `vMAJOR.MINOR.PATCH` and push it with the tag. A published tag never moves.
5. Move the projects to the new version one at a time, each with its own tests.
