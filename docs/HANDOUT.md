# Trainee handout — MLM EM Exposure

You are given a small Windows application that computes electromagnetic
exposure around a 40 W transmitter as you move away from it (free-space,
far-field): power density follows the inverse-square law, electric and
magnetic field strengths fall off as 1/r, and every doubling of the distance
quarters the power density (−6.02 dB) and halves the field strengths.

| Parameter             | At 20 m    | At 40 m    | Reduction |
| --------------------- | ---------- | ---------- | --------- |
| Power density         | 7.96 mW/m² | 1.99 mW/m² | 75%       |
| Electric field        | 1.73 V/m   | 0.866 V/m  | 50%       |
| Magnetic flux density | 5.79 nT    | 2.89 nT    | 50%       |

Relative power density versus 20 m: 40 m → 25%, 60 m → 11.1%, 80 m → 6.3%,
100 m → 4%.

## Build and run

The project builds with MSYS2 MinGW g++ and GNU make:

```text
make            # bin/mlm.exe (GUI) and bin/mlm-console.exe
make run        # start the GUI
make menu       # console menu (options 1..4)
make demo       # scripted fresh run, then a resumed run
make sanitized  # bin-asan binaries with AddressSanitizer + UBSan
make demo-sanitized
make clean
```

GUI (`bin\mlm.exe`): four buttons — **1) Fresh survey**, **2) Resume
saved**, **3) Compare previous**, **4) Diagnose the comparison** — plus a
box for the far distance from the transmitter.

Console (`bin\mlm-console.exe` without arguments) shows the same menu; option
1 asks for the far distance in metres:

```text
  1) Fresh survey from the transmitter
  2) Resume the saved survey
  3) Compare with the previous session
  4) Show why the comparison was refused
```

Each successful run saves `mlm_checkpoint.txt`. (`mlm-console --console ...`
keeps scripted flags for `make demo`.)

To analyze the project in Parasoft C/C++test, generate its build data file
and import it — the path to `cpptesttrace.exe` is your own C++test install:

```text
make bdf CPPTESTTRACE=C:\your\cpptest\bin\cpptesttrace.exe
```

then import `em-test.bdf` into C/C++test (new project from the build data
file, or via the project's Parasoft build settings) and build there.

## Reported symptoms

| Scenario                                                 | Observed behaviour                                                 |
| -------------------------------------------------------- | ------------------------------------------------------------------ |
| 1 — fresh survey (any distance)                           | correct table, clean exit                                          |
| 2 — resume after a survey saved with a small far distance | completes cleanly, exit 0                                          |
| 2 — resume after a survey saved with a large far distance | dies with an OS heap-corruption exception (0xC0000374), no output  |
| 3 — compare after a saved session                         | usually the app's own error "*** ERROR: comparison data is corrupt ***" (exit 1); occasionally a few wrong ratio values slip through |
| 3 — compare with nothing saved yet                        | the app prints a NOTE that there is nothing to compare             |
| 4 — diagnose after a saved session                        | no crash: a diagnostic report shows the comparison data changing between two reads of the same storage |
| GUI: Quit after option 2 on a large plan                  | crash                                                              |

The failures are erratic: the same option crashes for one saved plan and runs
cleanly for another, and which failure appears — an app error message, a
crash mid-run, or a crash at the end — depends on the data and the heap/stack
state, not on one bad calculation. Fresh surveys and the physics are always
correct.

Option 4 is a helper for symptom 3: it reruns the exact data step behind the
comparison and shows what the report would read, twice. Use its output as
evidence; the root cause is still yours to find with the analyser.

## Your mission

Find the defects that cause these symptoms, using **static code analysis with
interprocedural flow analysis** (e.g. Parasoft C/C++test) and the sanitizer
build as your evidence. Three serious defects are planted. Each one spans
several functions — the faulty value or decision is produced in one function
and consumed in another — which is why the compiler (`-Wall -Wextra
-Wpedantic`) reports nothing and why casual reading of a single function will
not find them. They interact: fixing one does not make the application
stable, because the others move or hide the failure.

Ground rules: the physics code (`physics.h/.cpp`) is correct and off limits;
treat every comment as a claim to verify, not a fact.

## Deliverable

For each of the three defects: the file and functions involved, the
flow-analysis evidence (which value flows where, or who owns which pointer),
a minimal fix, and proof — after each fix, rerun the symptom matrix and the
sanitizer demo and record what still fails and why. The exercise is complete
only when every option exits cleanly **and** the comparison prints exactly
1.000 for all points.

## Appendix A — sanitizer evidence (captured output)

Captured from the `make sanitized` console binary (`bin-asan`), Windows,
clang64 clang + AddressSanitizer/UBSan. Reports are trimmed: shadow bytes,
the legend, and long template names are omitted. The reports show **where**
memory dies — not why. Mapping each report to its cross-function root cause
is the exercise.

### Fresh survey (option 1) — no findings

```text
(no sanitizer output, exit 0)
```

### Option 2, large saved plan — heap-buffer-overflow

```text
==29732==ERROR: AddressSanitizer: heap-buffer-overflow on address 0x118ab5aa0180
WRITE of size 8 at 0x118ab5aa0180 thread T0
    #0 fillSeries(MeasurementSet*, int, Profile const&, FieldModel const*)  src/session.cpp:189:35
    #1 rebuildFromCheckpoint(MeasurementSet*, Profile const&, FieldModel const*)  src/session.cpp:201:5
    #2 runSession(SessionOptions const&, std::string&)  src/session.cpp:245:9
    #3 runAndReport(SessionOptions const&)  src/main.cpp:229:20
    #4 main  src/main.cpp:253:16

0x118ab5aa0180 is located 0 bytes after 320-byte region [0x118ab5aa0040,0x118ab5aa0180)
allocated by thread T0 here:
    #0 operator new[](unsigned long long)
    #1 createSet(int)  src/session.cpp:175:20
    #2 runSession(SessionOptions const&, std::string&)  src/session.cpp:240:27
    #3 runAndReport(SessionOptions const&)  src/main.cpp:229:20
    #4 main  src/main.cpp:253:16
SUMMARY: AddressSanitizer: heap-buffer-overflow src/session.cpp:189:35 in fillSeries(...)
==29732==ABORTING   (exit 1)
```

### Option 3, compare — read of a scope that has ended

```text
==42568==ERROR: AddressSanitizer: stack-use-after-scope on address 0x00e3d10ff400
READ of size 8 at 0x00e3d10ff400 thread T0
    #0 renderComparison(std::string&)  src/session.cpp:132:30
    #1 buildComparisonSection(...)  src/session.cpp:70:12
    #2 runSession(SessionOptions const&, std::string&)  src/session.cpp:209:17
    #3 runAndReport(SessionOptions const&)  src/main.cpp:229:20
    #4 main  src/main.cpp:253:16

Address 0x00e3d10ff400 is located in stack of thread T0 at offset 96 in frame
    #0 renderComparison(std::string&)  src/session.cpp:127
  This frame has 1 object(s):
    [32, 128) 'line' (line 139) <== Memory access at offset 96 is inside this variable
SUMMARY: AddressSanitizer: stack-use-after-scope src/session.cpp:132:30 in renderComparison(...)
==42568==ABORTING   (exit 1)
```

Note: ASan maps the dead bytes onto the current frame's local `line` buffer —
the pointer being read belongs to a scope that has already ended. Finding
that pointer, and which function let it escape, is part of the exercise.

### Option 4, diagnose — evidence, not a guaranteed report

Option 4 reruns the comparison data step and reads the stored ratios twice.
Under the sanitizer it may abort or may not, because the report only fires
when the dead bytes currently sit inside a poisoned region:

```text
COMPARISON DIAGNOSTICS
  comparison points stored: 10
  first read of the stored ratios:
    point  0: 1
    ...
  the same storage, re-read after other work has run:
    point  0: 4.59429e+155
    ...
  values that changed between the two reads: 5 of 10
  The stored comparison data is not stable between reads. ...
```

In this captured run the diagnostic completed with no sanitizer report (exit
0) yet still showed the data changing between the two reads — the app-level
evidence for why option 3 refuses the comparison. Treat option 3 as the
reliable sanitizer demo for this defect.

### Option 2 with the overflow already fixed — double free

This report appears only once the overflow is fixed (try it after your first
fix): the resume run then gets further and dies at shutdown instead.

```text
==50752==ERROR: AddressSanitizer: heap-use-after-free on address 0x12d8c84a0050
READ of size 8 at 0x12d8c84a0050 thread T0
    #0 finalizeSet(MeasurementSet*)  src/session.cpp:212:19
    #1 shutdownRecoveredSets()  src/session.cpp:218:9
    #2 runAndReport(SessionOptions const&)  src/main.cpp:236:5
    #3 main  src/main.cpp:253:16

0x12d8c84a0050 is located 0 bytes inside of 16-byte region
freed by thread T0 here:
    #0 operator delete(void*)
    #1 finalizeSet(MeasurementSet*)  src/session.cpp:213:5
    #2 runSession(SessionOptions const&, std::string&)  src/session.cpp:278:5
    #3 runAndReport(SessionOptions const&)  src/main.cpp:229:20
(also allocated by createSet(...) via runSession — see the allocation stack in the live report)
==50752==ABORTING   (exit 1)
```

`finalizeSet` reads the samples pointer of a `MeasurementSet` that was already
deleted — the same set is freed once during the run and again at shutdown.
