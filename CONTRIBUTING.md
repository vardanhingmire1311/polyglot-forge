# Contributing

Polyglot Forge is a C++20 CMake project. Keep the source tree of a migration input read-only.

## Build and test

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Add a detection fixture case whenever you add a language to `src/registry.cpp`. The test `Detect.EveryRegisteredLanguage` fails if a registered language cannot be recognized.

## Adding a language

1. Add a `LanguageSpec` in `src/registry.cpp` with extensions, category, and honest support flags.
2. If migration is not meaningful, set plan, rule transform, and LLM flags to false and write the reason in `notes`.
3. Prefer a tree-sitter grammar when one can be vendored cleanly. Otherwise the regex fallback is acceptable if the detection test passes.
4. Do not mark a transform as implemented until a test proves the output.

## Verification rule

Do not mark a unit `verified` unless it compiles, its tests pass, and contract checks pass. A missing toolchain is `needs-review`, not success.

## Pull requests

Keep changes focused. Include the test command you ran and its result.
