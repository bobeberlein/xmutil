# XMUtil

XMUtil converts system dynamics models between formats.

| Reads | Writes |
|---|---|
| Vensim `.mdl` | XMILE `.xmile`, `.stmx` |
| XMILE `.xmile`, `.stmx` | Vensim `.mdl` |
| Dynamo `.dyn` | |
| Powersim Studio `.sip` | |

Any input can be written to either output, except that an XMILE model with modules can only be written as `.mdl`.

How the translations work:

- [Vensim to XMILE](VensimToXMILE.md)
- [XMILE to Vensim](XMILEtoVensim.md)

## Usage

```
XMUtil model.mdl                 # writes model.xmile
XMUtil --to-mdl model.stmx       # writes model.mdl
XMUtil model.stmx converted.mdl  # the output extension sets the format
XMUtil --stdio < model.mdl > model.xmile
```

The input extension sets the input format. Anything other than `.dyn`, `.xmile`, `.stmx` or `.sip` is read as Vensim. If the output would overwrite the input, `.regen` is added to its name.

Warnings and errors go to stderr. Check them after each conversion: an equation that cannot be read may be left out while the rest of the model is converted.

| Option | Effect |
|---|---|
| `--to-mdl` | Write Vensim `.mdl` instead of XMILE |
| `--stdio` | Read stdin and write stdout. XMILE and Powersim input are detected; anything else is read as Vensim |
| `--longnames` | Rename variables to their documentation text when it is short enough. Default for Dynamo |
| `--shortnames` | Keep variable names as written. Default for Vensim |
| `--sectors` | Write views or groups as sectors of one XMILE model instead of modules |
| `--no-views` | Ignore Vensim sketch views. Groups then set the modules |
| `--flat` | Write one XMILE model, ignoring views and groups |
| `--dynamo-sections` | Read numbered banners such as `{*** 3.10 TITLE }` as module 3, sector TITLE |
| `--section-modules` | Same, with each section a module nested in its numbered module |
| `--help` | List the options |

## Build

The build scripts make a release build and run the tests. Add `--skip-tests` to build only.

| Platform | Command | Output | Needs |
|---|---|---|---|
| Windows | `build.bat` | `out\msvs\Release\XMUtil.exe` | Visual Studio 2022 or later with the Desktop development with C++ workload |
| macOS | `./build.bash` | `out/mac-arm/XMUtil`, `out/mac-intel/XMUtil` | Xcode command line tools, CMake, Ninja |
| Linux | `./build.bash` | `out/Release/XMUtil` | A C++ compiler, CMake, Ninja, and the ICU and tinyxml2 development packages |

On Windows and macOS the first run downloads ICU and tinyxml2 into `third_party`. On macOS it also compiles them, which takes several minutes. The Mac builds run on macOS 11.0 or later (Apple silicon) and 10.15 or later (Intel).

### Development builds

CMake 3.21 or later is required. On Windows and macOS, run the build script once first to fetch the libraries.

macOS and Linux:

```
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Windows:

```
cmake --preset msvs
cmake --build out/msvs --config Debug
ctest --test-dir out/msvs -C Debug
```

The `msvs` preset creates `out/msvs/XMUtil.sln` for Visual Studio 2022. On a Mac, `cmake --preset xcode` creates `out/xcode/XMUtil.xcodeproj`.

Run `./format.sh` before committing. It needs `clang-format` on the path.

### Qt interface

The optional interface needs Qt 5 and replaces the command line in that build:

```
cmake --preset debug -DXMUTIL_WITH_UI=ON -DCMAKE_PREFIX_PATH=/path/to/qt
```

On Windows use the `msvs` preset and put the Qt DLLs beside `XMUtil.exe` or on the path.

### Docker

```
docker build -t xmutil .
docker run -i --rm xmutil < model.mdl > model.xmile
```

### WebAssembly

Activate the [Emscripten SDK](https://emscripten.org/), then:

```
git clone --branch 8.0.0 https://github.com/leethomason/tinyxml2 third_party/build/tinyxml2
mkdir -p third_party/include
cp third_party/build/tinyxml2/tinyxml2.h third_party/include
emcmake cmake --preset wasm
cmake --build --preset wasm
```

This writes `xmutil.js` and `xmutil.wasm` to `out/wasm`. The module has one function, which converts Vensim text to XMILE and returns an empty string on failure:

```javascript
createXMUtilModule().then(function (Module) {
  const xmile = Module.convertMdlToXmile(mdl);
});
```

Its optional arguments, in order, are `isCompact` (default false), `isLongName` (default 0; 1 for long names) and `isAsSectors` (default false).

To try it, run `python3 -m http.server 8000` in the repository root and open http://localhost:8000/test_wasm.html. This build lowercases ASCII letters only, so names that differ only in the case of accented letters are treated as different.

## License

[MIT](LICENSE.md)
