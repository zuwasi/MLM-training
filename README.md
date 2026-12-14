# MLM-training — EM exposure calculator (Parasoft static-analysis training)

A small Win32 GUI application that computes electromagnetic exposure around a
40 W transmitter as you move away from it, under free-space far-field
assumptions:

- Power density follows the inverse-square law: `S ∝ 1/r²`
- Electric and magnetic field strengths fall off as `E, H ∝ 1/r`
- Every doubling of the distance quarters the power density (−6.02 dB) and
  halves the field strengths

For a 40 W transmitter the model reproduces:

| Parameter             | At 20 m    | At 40 m    | Reduction |
| --------------------- | ---------- | ---------- | --------- |
| Power density         | 7.96 mW/m² | 1.99 mW/m² | 75%       |
| Electric field        | 1.73 V/m   | 0.866 V/m  | 50%       |
| Magnetic flux density | 5.79 nT    | 2.89 nT    | 50%       |

Relative power density versus the 20 m reference: 40 m → 25%, 60 m → 11.1%,
80 m → 6.3%, 100 m → 4%.

The project is intentionally seeded with three serious defects that live
**across function boundaries**. Compiler warnings (`-Wall -Wextra -Wpedantic`)
are clean, and the program works correctly on its main path. The defects are
found reliably only by static code analysis with interprocedural **flow
analysis**, and fixing any single one of them does **not** make the
application stable, because the defects mask and shift each other.

**Instructors:** the defect list, root causes, interactions, and fixes are in
`docs/instructor/SOLUTIONS.md`. Trainees should not open that file.

## Layout

```
MLM-training/
├── Makefile                    MinGW g++ build (GUI + console binaries)
├── src/physics.{h,cpp}         EM model (clean reference code)
├── src/session.{h,cpp}         Session pipeline (checkpoint, compare, ownership)
├── src/report.{h,cpp}          Table/summary rendering
├── src/main.cpp                Win32 GUI entry + console entry
├── docs/HANDOUT.md             one-page trainee handout (shipped in the zip)
├── dist/MLM-training-classroom.zip  source-only zip for classroom PCs
└── docs/instructor/SOLUTIONS.md  Seeded defects and fixes (instructors only)
```

## Build

Requires MSYS2 on Windows (see "Classroom PC requirements" below) with MinGW
g++, make, and — for the sanitizer target — the clang64 toolchain. `make` on
PATH (C:\MinGW\bin\make or mingw32-make).

```text
make            # builds bin/mlm.exe (GUI) and bin/mlm-console.exe
make run        # starts the GUI
make menu       # console menu with options 1..4
make demo       # scripted fresh run, then a resumed run (may crash - intentional)
make sanitized  # builds bin-asan/mlm-asan{,-console}.exe with ASan + UBSan
make demo-sanitized  # runs the sanitized binary over the scenarios
make clean
```

The plain build uses `-O0 -g` on purpose: the seeded defects then behave
consistently from run to run, which makes classroom reproduction reliable.
The sanitized build links with `-fsanitize=address,undefined` and copies its
runtime DLLs (`libclang_rt.asan_dynamic-x86_64.dll`, `libc++.dll`) next to the
executables, so they run without any PATH changes.

## Running

GUI (`bin\mlm.exe`): four buttons — **1) Fresh survey**, **2) Resume saved**,
**3) Compare previous**, **4) Diagnose the comparison** — and a box for the
far distance from the transmitter.

Console (`bin\mlm-console.exe` without arguments) shows the same menu; option
1 asks for the far distance. Scripted flags remain for demos:
`mlm-console --console [--points N] [--start M] [--end M] [--power W]
[--resume] [--compare] [--diagnose]`. A successful run writes
`mlm_checkpoint.txt`.

## Symptom matrix (what trainees will see)

| Scenario                                                  | Observed behaviour                                                  |
| --------------------------------------------------------- | ------------------------------------------------------------------- |
| menu 1 — fresh survey (any distance)                       | correct table, clean exit                                           |
| menu 2 — resume, saved plan with a small far distance      | completes cleanly, exit 0                                           |
| menu 2 — resume, saved plan with a large far distance      | dies with an OS heap-corruption exception (0xC0000374), no output   |
| menu 3 — compare after a saved session                     | usually the app's error "*** ERROR: comparison data is corrupt ***" (exit 1); occasionally a few wrong ratio values slip through |
| menu 3 — compare with nothing saved yet                    | the app prints a NOTE that there is nothing to compare              |
| menu 4 — diagnose after a saved session                    | no crash: a diagnostic report shows the comparison data changing between two reads of the same storage |
| GUI: Quit after menu 2 on a large plan                     | crash                                                               |

The failures are erratic by design: the same option crashes for one saved
plan and completes for another, and which failure appears — an app error
message, a crash mid-run, or garbage data — depends on the data and the heap
state, not on one bad calculation.

## What the sanitized build shows

Optional instructor tooling — not part of the short training, whose loop is
static analysis in C/C++test plus the standard `make` build and symptom
matrix. Skip this section unless you want runtime corroboration.

`make demo-sanitized` runs the same scenarios under AddressSanitizer +
UndefinedBehaviorSanitizer. Every seeded defect is caught at runtime with an
interprocedural stack trace, which is a good cross-check against the static
analysis findings:

| Scenario                                          | Sanitizer report                                                                 |
| ------------------------------------------------- | -------------------------------------------------------------------------------- |
| menu 1 — fresh survey                              | none — clean exit 0                                                              |
| menu 2 — resume, large saved plan                  | `heap-buffer-overflow`, WRITE in `fillSeries` (session.cpp), allocation in `createSet` |
| menu 3 — compare                                   | `heap-use-after-free` READ in `renderComparison`, freed by `releaseComparisonScratch` ← `buildComparisonSection`, allocated in `prepareComparison` |
| menu 4 — diagnose                                  | `heap-use-after-free` READ at the second read in `diagnoseComparison` — the same released buffer |
| overflow fixed + menu 2                            | `heap-use-after-free` READ in `summarizeSession` (`report.cpp`), freed by `finalizeSet` ← `processSet` (the early release) |

For readable function names in the reports, have `llvm-symbolizer.exe`
(included in the MSYS2 `llvm-tools` package) on PATH; without it the reports
still name the defect and the source file via the debug info.

## Analyzing with Parasoft C/C++test (standalone Pro)

C/C++test builds a Makefile project from a **build data file (BDF)** — if you
import a source folder directly, it reports "Nothing to build". One command
generates the BDF by tracing the normal build with `cpptesttrace` from your
C++test installation:

```text
make bdf CPPTESTTRACE=C:\parasoft-standalone-2026_2\cpptest\bin\cpptesttrace.exe
```

Every machine has its own install path, so each user points `CPPTESTTRACE`
at their own `cpptesttrace.exe` (the example above is one PC's path; leave
it out to use the Makefile's built-in default). The result is `em-test.bdf`
in the project root, named for the C++test project `EM-test`.

Then import it in C/C++test standalone — as a new project from the build
data file, or by pointing the existing project's Parasoft build settings at
`em-test.bdf`. After importing, Project → Build compiles all five sources
and static analysis runs on the imported commands. If C++test has no built-in
compiler family for the MSYS2 g++ version in use, clone the closest GCC
family (Preferences → C/C++test → Compilers) and select it for the project.

## Analyzing from the command line (standard C/C++test)

The same analysis runs headless with `cpptestcli` - the standard (non-GUI)
C/C++test. Two PowerShell scripts in `cli\` drive it against the training
project; both take `-CppTestHome` and default to `C:\parasoft\CPP_STD\cpptest`:

```text
powershell -ExecutionPolicy Bypass -File cli\1-create-bdf.ps1              # trace the build -> training\em-cli.bdf
powershell -ExecutionPolicy Bypass -File cli\2-run-analysis.ps1            # MISRA C 2025 over the .bdf -> cli\reports\
```

`2-run-analysis.ps1` reads `cli\cpptest.properties` (EULA acceptance, report
options) plus a machine-local `cli\license.local.properties` (gitignored -
create it once per machine, it never gets committed) and writes an HTML + CSV
report under `cli\reports\misra-c-2025`. The default compiler family is
`gcc_16-64`, matching the training toolchain; pass `-Compiler <id>` (see
`cpptestcli.exe -list-compilers`) if your g++ needs a different one. The GUI
and CLI use the same engines: a finding must appear in both or in neither.

License for `cli\license.local.properties` - pick one block (placeholders, no
real credentials):

```text
# Network license from a Parasoft License Server:
cpptest.license.use_network=true
license.network.use.specified.server=true
license.network.auth.enabled=true
license.network.url=https://license-server-host:8443
license.network.user=admin
license.network.password=your-license-server-password
cpptest.license.network.edition=server_compliance_edition
```

```text
# Or a local password key issued by Parasoft:
cpptest.license.use_network=false
cpptest.license.local.password=LICENSE-PASSWORD
```

Tip: a GUI install that already works keeps its license values in the
plain-text file `<install>\license` next to cpptest.exe (`license.network.*`
keys); copy them from there into `cli\license.local.properties`.

## Classroom PC requirements

One MSYS2 installation (default `C:\msys64`) with these packages, all
installable with `pacman -S --needed <package>`:

| Package (ucrt64 environment)                      | Needed for                          |
| ------------------------------------------------- | ----------------------------------- |
| `mingw-w64-ucrt-x86_64-gcc`                       | plain build (make, GUI + console)   |
| `mingw-w64-ucrt-x86_64-llvm-tools`                | readable sanitizer reports (llvm-symbolizer) |

| Package (clang64 environment)                     | Needed for                          |
| ------------------------------------------------- | ----------------------------------- |
| `mingw-w64-clang-x86_64-clang`                    | `make sanitized`                    |
| `mingw-w64-clang-x86_64-compiler-rt`              | ASan/UBSan runtime                  |
| `mingw-w64-clang-x86_64-libc++`                   | C++ standard library for the sanitized build |
| `mingw-w64-clang-x86_64-lld`                      | linker used by the sanitized build  |
| `mingw-w64-clang-x86_64-crt`, `-headers`, `-libwinpthread` | pulled in as dependencies   |

Plus one of: `make` (C:\MinGW or MSYS2 `mingw-w64-ucrt64-x86_64-make`) or
`mingw32-make`. No other software is required; the sanitized executables ship
their own runtime DLLs. Note that the ucrt64 gcc has **no** ASan runtime in
MSYS2 — that is why the sanitizer target uses clang64.

## Using it in a Parasoft C/C++test training session

Point the analysis at `src/` with a configuration that enables interprocedural
data-flow analysis (flow analysis for security and reliability, e.g. buffer
overflow, resource leak / double free, and scope-of-variable categories). The
three seeded defects are invisible to syntax-level checks and to the compiler;
flow analysis across `session.cpp` reports each of them. Suggested classroom
flow:

1. Run the symptom matrix above and collect crash evidence.
2. Run `make demo-sanitized` and read the AddressSanitizer reports — each one
   shows the cross-function chain behind a crash.
3. Run static analysis and map each reported finding to an observed symptom
   and a sanitizer report.
4. Fix one defect, rebuild, rerun the matrix — show that a crash remains.
5. Fix all three and show the app is both stable **and** numerically correct
   (comparison ratios must all be exactly 1.000, sanitizer silent).

## Assumptions

Free-space propagation, far-field conditions, constant transmitter power and
unchanged antenna direction. Buildings, reflections and other obstacles can
affect actual exposure.
