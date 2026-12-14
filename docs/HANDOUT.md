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
interprocedural flow analysis** (e.g. Parasoft C/C++test). Three serious
defects are planted. Each one spans several functions — the faulty value or
decision is produced in one function and consumed in another — which is why
the compiler (`-Wall -Wextra -Wpedantic`) reports nothing and why casual
reading of a single function will not find them. They interact: fixing one
does not make the application stable, because the others move or hide the
failure.

Ground rules: the physics code (`physics.h/.cpp`) is correct and off limits;
treat every comment as a claim to verify, not a fact.

## Deliverable

For each of the three defects: the file and functions involved, the
flow-analysis evidence (which value flows where, or who owns which pointer),
a minimal fix, and proof — after each fix, rebuild with `make` and rerun the
symptom matrix (every menu option, console or GUI) and record what still
fails and why. The exercise is complete only when every option exits cleanly
**and** the comparison prints exactly 1.000 for all points.
