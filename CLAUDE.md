# xmutil

Last verified: 2026-12-28

C++ tool that converts system-dynamics models between formats: Vensim `.mdl`,
Dynamo `.dyn`, XMILE (`.xmile` / `.stmx`) and Powersim Studio `.sip` in; XMILE
or Vensim `.mdl` out.
CLI binary `XMUtil`, plus a WASM build and (optionally) a Qt UI.

## Tech Stack
- C++, linking the system tinyxml2 and ICU libraries on Linux (matching
  upstream): local builds need the dev packages (`tinyxml2-devel` +
  `libicu-devel` on Fedora, `tinyxml2-dev` + `icu-dev` on Alpine), or run the
  build and tests in a container that has them.
- Build: CMake (3.21+ for `CMakePresets.json`) + Ninja. `CMakeLists.txt` at
  the repo root defines `XMUtil`, `xmutil_test`, and (under emcmake)
  `XMUtil_wasm`. macOS builds link the static ICU/tinyxml2 in
  `third_party/mac/lib-<arch>` when it exists, else `third_party/mac/lib`
  (override with `-DXMUTIL_MAC_LIB_DIR=...`). Those folders and
  `third_party/include` are gitignored, local-only build products.
- macOS deployment target is 10.15, matching the ICU build (an Intel build
  for 10.15+ is required; arm64 is clamped to 11.0). Do not use libc++
  features newer than that: floating-point `std::to_chars` is 13.3+
  (ShortestDouble in XMUtil.cpp reimplements it;
  `test/ShortestDoubleTest.cpp` pins it).
  The `mac-arm` / `mac-intel` presets build arm64 / x86_64 releases into
  `out/mac-arm` / `out/mac-intel`.
- Parsers: bison/flex grammars under `src/Vensim/` and `src/Dynamo/`
  (generated `*.tab.*` are committed; the `.y` sources are the source of truth
  for operator precedence).

## Commands
- Release builds + tests in one step: `./build.bash` (macOS: both Mac presets,
  building any missing `third_party/mac/lib-<arch>` and `third_party/include`
  from ICU 54.2 / tinyxml2 8.0.0 sources under `out/third_party`; Linux:
  native `release` preset against system packages). Windows: `build.bat`
  (prebuilt ICU 78.3 Win64 + tinyxml2 sources into `third_party`, then
  `out/msvs` Release). Both take `--skip-tests`.
- Configure: `cmake --preset debug` (or `release`; build dirs are
  `out/Debug` / `out/Release`). Re-run after adding source files.
- Build everything: `cmake --build --preset debug`
- Build the CLI only: `cmake --build --preset debug --target XMUtil`
- Run the tests: `out/Debug/xmutil_test` (exit code 0 == all passed), or
  `ctest --preset debug`, which also runs both CLI round-trip scripts
- Qt UI: add `-DXMUTIL_WITH_UI=ON -DCMAKE_PREFIX_PATH=<qt install>` at configure
- WASM: `emcmake cmake --preset wasm && cmake --build --preset wasm`
  (outputs `out/wasm/xmutil.{js,wasm}`)
- CLI smoke round-trip (mdl): `bash test/cli_roundtrip.sh` (run from repo root)
- CLI smoke round-trip (xmile): `bash test/cli_xmile_roundtrip.sh`
- Format: `./format.sh` (clang-format in place; run before committing).
  Generated `*.tab.{cpp,hpp}` are excluded via `find -not -name` so the
  filter works under BSD `find` on macOS too. On Windows `clang-format` is
  usually not on PATH; Visual Studio ships one in `VC/Tools/Llvm/x64/bin`.
- Binary is at `out/Debug/XMUtil`; `out/Release/` mirrors it.

### Windows / Visual Studio
- `build.bat` is the one-step release build (see Commands). It is CRLF via
  `.gitattributes` (`*.bat eol=crlf`): cmd misparses LF-only batch files.
- Generate the solution: `cmake --preset msvs` -> `out/msvs/XMUtil.sln`
  (VS 2022, x64). Visual Studio can also open the repo folder directly and
  pick up `CMakePresets.json`.
- Build: `cmake --build out/msvs --config Debug`. Output lands in
  `out/msvs/Debug/`; a post-build step copies every DLL in
  `third_party/win/lib/dlls` next to the binaries.
- tinyxml2 has no prebuilt Windows lib, so `third_party/include/tinyxml2.cpp`
  is compiled into each target (`xmutil_platform_sources` in `CMakeLists.txt`).
- `.gitattributes` forces LF checkouts (`* text=auto eol=lf`) whatever
  `core.autocrlf` says: the writer copies input line endings into `<doc>` text,
  so CRLF fixtures broke `MdlXmileByteIdentity_teacup`. `test/fixtures/**` is
  `-text` instead -- several vendored models are CRLF/mixed on purpose and must
  stay byte-identical to their sources.

## CLI
- `XMUtil <model>` converts to XMILE (writes `<base>.xmile`). An XMILE->XMILE
  run on a `.xmile` input writes `<base>.regen.xmile` to avoid clobbering its
  own input (a `.stmx` input yields a `.xmile` output, so no rename is needed).
- `XMUtil --to-mdl <model>` converts to Vensim `.mdl`. A Vensim->Vensim run
  writes `<base>.regen.mdl` to avoid clobbering its own input.
- `XMUtil <model> <output>` writes to `<output>` as given (no `.regen`); its
  extension picks the format (`.mdl` -> Vensim, `.xmile`/`.stmx` -> XMILE), and
  `--to-mdl` with an XMILE output name is an error. With `--stdio` the output
  path still applies.
- `--longnames` renames variables to their documentation text when it is short
  enough (the default for Dynamo); `--shortnames` keeps the names as written
  (the default for Vensim). Neither affects XMILE input.
- XMILE structure for Vensim/Dynamo input: `--sectors` (one model with sectors
  instead of modules), `--no-views` (ignore sketch views, so groups set the
  modules), `--flat` (one model, ignoring views and groups),
  `--dynamo-sections` (numbered banners become module N with sectors),
  `--section-modules` (the same, with nested modules instead of sectors).
- `--stdio` reads stdin / writes stdout. `--want-complete` is accepted and does
  nothing. Input format is chosen by file extension (case-insensitive):
  `.dyn` -> Dynamo, `.xmile` or `.stmx` -> XMILE, `.sip` -> Powersim, else
  Vensim. Under `--stdio` XMILE and `.sip` are sniffed from the content.

## Project Structure
- `README.md` (usage, builds), `VensimToXMILE.md` and `XMILEtoVensim.md` (how
  each translation works, for users). Update the matching guide when a change
  alters what a conversion writes or loses.
- `src/` - engine + tools. `Main.cpp` is the CLI entry; `XMUtil.{h,cpp}` holds
  the `extern "C"` conversion entry points: `convert_mdl_to_xmile`,
  `convert_to_mdl` (Vensim/Dynamo in), and `convert_xmile_to_xmile`,
  `convert_xmile_to_mdl` (XMILE in), `convert_sip_to_xmile`,
  `convert_sip_to_mdl` (Powersim in). All return a strdup'd heap buffer
  the caller must `free`, or NULL on failure.
- `src/Vensim/`, `src/Dynamo/` - input parsers (the readers).
- `src/Symbol/`, `src/Function/` - the in-memory model: `Expression` trees,
  `Variable`, `Symbol`, namespaces.
- `src/Xmile/` - XMILE reader AND writer (see its CLAUDE.md).
- `src/Mdl/` - the Vensim `.mdl` writer (see its CLAUDE.md).
- `src/PowerSim/` - Powersim Studio `.sip` reader: `CompoundFile` (minimal
  read-only OLE/CFB container reader) and `SipReader`, which lowers a project
  to XMILE text that then goes through the XMILE reader as usual. The format is
  reverse-engineered; the notes at the top of `SipReader.cpp` record what is
  known. Model plus diagrams (one XMILE view per Powersim diagram; an
  undecodable diagram is dropped with a note, never fatal). Powersim stores no
  variable units (all AUTO), so `InferUnits` re-derives them from the literals'
  `<<unit>>` annotations and the stock/flow time relation. Arrays, submodels,
  several components, unknown operators, and unit annotations that Powersim
  would rescale (`<<da>>` in a model run in years) are rejected with a message
  rather than guessed at.
- `src/Model.{h,cpp}` - the `Model` container. `Model::ParseXMILE` is the
  convenience entry that constructs an `XmileReader` and drives one parse;
  `Model::RunPostParsePipeline` is the shared post-parse sequence
  (`ConfirmAllAllocations` -> `MarkVariableTypes` (main + every macro) ->
  `AdjustGroupNames` -> `CheckGhostOwners` -> `ResolveWildcardSubscripts`) that
  every conversion entry point invokes after parsing and before serialization.
  `ResolveWildcardSubscripts` binds the XMILE reader's bare `*` wildcard
  subscripts to their referenced variable's dimension family; it runs last
  because it needs the element/family ownership `MarkVariableTypes` establishes,
  and is a no-op for Vensim/Dynamo input (no wildcard entries).
- `test/` - the test suite (see Testing below).
- `third_party/` - upstream's prebuilt-library scaffolding for the Windows and
  macOS builds (nothing is vendored for Linux; tinyxml2 and ICU come from the
  system there). A gitignored `third_party/simlin/` reference checkout of the
  simlin project may exist locally; do NOT edit it (it has its own
  CLAUDE.md/AGENTS.md files that apply only to that subtree).

## Testing
The project had zero tests before the mdl-writer work. Tests now live under
`test/` and build into the `xmutil_test` CMake target (defined in `CMakeLists.txt`),
which links the same engine sources as `XMUtil` but swaps `Main.cpp` for a
minimal self-registering harness (`test/TestHarness.{h,cpp}`: `TEST(name)`,
`CHECK`, `CHECK_EQ_STR`). New test `.cpp` files must be added to the
`xmutil_test` source list in `CMakeLists.txt`, then re-run `cmake --preset debug`.
The suite is organized by direction: `test/mdl/` covers the .mdl writer and
shares `ModelComparator` / `RoundTrip` helpers; `test/xmile/` covers the
XMILE reader (round-trips XMILE -> Model -> XMILE/MDL, with the helpers in
`test/xmile/RoundTrip.{h,cpp}`); `test/powersim/` covers the `.sip` reader.
Fixtures the tests load from disk resolve
via the `XMUTIL_SRC_ROOT` define (set to `CMAKE_CURRENT_SOURCE_DIR`).

Real model fixtures live under `test/fixtures/` (byte-identical vendored
copies; provenance in `test/fixtures/README.md`). Two corpus tests drive them:
`test/xmile/XmileCorpusTest.cpp` round-trips an allow-list of `.xmile`/`.stmx`
models in both directions and has a coverage walk that fails if any fixture on
disk is in none of its allow/deferred/module-document tables; `test/mdl/
CorpusRoundTripTest.cpp` round-trips an allow-list of Vensim `.mdl` models and
stress-tests the large `C-LEARN v77` export (read from upstream's own
`test_models/` directory, deliberately not vendored under `test/fixtures/`).
Adding a `.xmile`/`.stmx` fixture therefore requires triaging it into one of
the XMILE corpus tables.

## Conventions
- Generated parser tables (`src/*/*.tab.*`) are committed; regenerate via the
  grammar, do not hand-edit the tables.
- No emoji in commit messages, code comments, or docs. Comments explain WHY /
  the non-obvious, never restate the next line of code.

## Boundaries
- Safe to edit: `src/`, `test/`.
- Do not edit `third_party/` (upstream build scaffolding, plus any local
  simlin reference checkout).
