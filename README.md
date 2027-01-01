# Polyglot Forge

Native C++20 migration engine. It scans a legacy codebase, writes a plan, generates a separate target project, and refuses to call the result verified unless compile, tests, and contract checks all pass.

The source directory is never modified. Output goes to `./migrated/<name>-<stack>/` unless `--out` is set.

## Windows quick start

1. Download `forge-windows-x64.zip` from the GitHub Releases page and unzip it.
2. Double-click `forge-gui.exe`. You can also double-click `forge.exe` with no arguments to open the same window.
3. Choose the source folder, pick a target stack, and click Scan, Plan, or Migrate.

![Polyglot Forge desktop window](docs/gui.png)

The window shows the source folder, target stack, output folder, progress, log, and a summary of verified versus needs-review items. Download a free local model from the AI section if you want AI-assisted migration.

Command-line use is still available:

```bat
forge scan examples\legacy-erp
forge migrate examples\legacy-erp --to spring-angular
```

Optional local AI from the command line:

```bat
forge ai setup
forge ai status
```

4. Scan and migrate the sample Java EE app:

```bat
forge scan examples\legacy-erp
forge migrate examples\legacy-erp --to spring-angular
```

`forge migrate` exits with code 2 when any unit is still `needs-review`. That is expected for the sample until a human reviews the Angular stubs. The Spring Boot backend is verified only when Maven reports that compile and tests passed.

Hardware for the default model:

| Model | License | RAM | Notes |
|---|---|---|---|
| Qwen2.5-Coder 7B Instruct Q4_K_M | Apache-2.0 | 12 GB+ or a GPU | Default when the machine has enough RAM |
| Qwen2.5-Coder 1.5B Instruct Q4_K_M | Apache-2.0 | about 4 GB | Automatic fallback on low-RAM or CPU-only machines |

Qwen2.5-Coder 3B is not used. It is published under the Qwen Research license, not Apache-2.0. Model weights are downloaded into the user data directory and are never stored in this repository.

`forge ai setup` downloads the GGUF. The default build links llama.cpp, so `forge migrate` runs inference inside `forge` when the model file is present. Configure with `-DFORGE_WITH_LLAMA=OFF` only if you want a smaller binary that talks to an external endpoint instead. An OpenAI-compatible endpoint remains an optional override through `FORGE_LLM_BASE_URL`. `--no-ai` disables AI. If a pair has no rule-based transform and no model is installed, Forge prints `Run: forge ai setup` and does not invent a migration.

## Build from source

Requirements: CMake 3.20+, a C++20 compiler, and network access the first time GoogleTest is fetched.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/forge languages
ctest --test-dir build --output-on-failure
```

Windows, static runtime:

```bat
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Enable the sanitizer build with `-DFORGE_SANITIZE=ON` and warnings as errors with `-DFORGE_WERROR=ON`. Link llama.cpp with `-DFORGE_WITH_LLAMA=ON`.

## Commands

| Command | Purpose |
|---|---|
| `forge scan <path>` | Writes `inventory.json`, `analysis.json`, and `dependency-graph.mmd` |
| `forge plan <path> --to <stack>` | Writes `blueprint.md` |
| `forge migrate <path> --to <stack> [--one-to-n] [--no-ai]` | Generates the target and runs verification gates |
| `forge validate <generated-path>` | Builds and tests the generated project when the toolchain exists |
| `forge report <generated-path>` | Writes the HTML/JSON report, parity matrix, rollback plan, and deployment guide |
| `forge status` | Prints the last run ledger |
| `forge languages` | Lists the 122 registered languages and the honest support flags |
| `forge ai setup` / `status` / `models` | Local model download and hardware-based model choice |

## What v0.1 actually transforms

The flagship path is Java EE / JBoss style code (servlets, `@Stateless`, `@MessageDriven`, JPA, JSP, `web.xml` security) to JDK 21, Spring Boot 3, Maven, and Angular standalone stubs, plus Docker and a generated CI file.

Rule-based transforms that are implemented and tested:

- Python 2 to 3, conservative replacements only
- JavaScript to TypeScript, preserving programs that are already valid TypeScript
- Java to Kotlin for a small class subset; other Java files are marked `needs-review`
- PHP 7 to 8 for curly string offsets and `(real)` casts
- AngularJS controllers to Angular standalone component stubs
- Java EE to Spring Boot 3 + Angular

Other registered languages are detected and analyzed. Planning works for any registered source. Pairs without a rule-based transform stay `needs-review` unless a later AI pass compiles and passes the same gates. AI output is never marked verified just because a model returned text.

## Accuracy and verification

A migrated unit is `verified` only when all of these are true:

1. The generated project compiles.
2. Its generated tests pass.
3. Contract checks pass: every source servlet mapping exists on the target.

Otherwise the unit is `needs-review` and the reason is written to `verify.json` and `MIGRATION_REPORT.html`. `forge migrate` exits non-zero if any unit is unverified. The report does not say 100% while that is true.

Differential testing for the sample app compiles `OrderRules` from the source and from the generated backend, runs the same inputs, and records the comparison in `PARITY_MATRIX.csv`.

What still needs a human:

- Servlet method bodies are mapped to REST endpoints, not proven equivalent line by line.
- Angular components are stubs for JSP pages.
- Spring Security is generated from `web.xml` roles and still needs a realm review.
- AI translations, when used, require the same compile and parity gates and a person to read the diff.

Malformed, binary, and very large files are scanned without aborting the process. Parsers cap input size.

## Language matrix

`forge languages` prints the live matrix. Summary:

| Group | Detect | Analyze | Plan | Rule transform | LLM |
|---|---|---|---|---|---|
| Java, Java EE, JSP | yes | yes | yes | Java EE flagship | yes |
| Python | yes | yes | yes | Python 2 to 3 | yes |
| Other application languages in the registry | yes | yes | yes | no | yes, if a model is installed |
| Query languages | yes | yes | yes | no | limited |
| HDL, shaders, visual languages, esoteric languages | yes | yes | no | no | no |

Tree-sitter is used for Java, JavaScript, Python, C, Go, JSON, and Rust when those grammars are present. Every other language uses a regex fallback. Detection tests cover every registered language.

## Architecture

```mermaid
graph LR
  CLI[forge CLI] --> Scan[multithreaded scan]
  Scan --> Detect[language registry]
  Scan --> Parse[tree-sitter or regex]
  Parse --> Analyze[Java EE analyzer]
  Analyze --> Plan[blueprint]
  Plan --> Generate[Spring Boot and Angular]
  Generate --> Verify[compile, tests, contract, differential]
  Verify --> Report[report and parity matrix]
```

## Release

The release workflow builds on a `v*` tag and attaches `forge-windows-x64.zip`.

```bash
git tag v0.1.0
git push --tags
```

## License

Apache-2.0. See `LICENSE`.
