# Demo runbook — showing the seeded defects in class

Instructor-facing. Total ~15 minutes. Everything runs from the project root
on a classroom PC set up per README ("Classroom PC requirements"). The GUI
(`make run`) is good for projection; the console (`bin\mlm-console.exe`) is
good for showing exit codes. The runbook uses the console so every exit code
is visible; the same demo on the window is in "GUI variant" below — run
whichever fits the room, or both.

## Before class

`make` and `make sanitized` (both clean), and make sure `mlm_checkpoint.txt`
holds a short-range plan or does not exist — run
``"1`n80" | .\bin\mlm-console.exe`` once to reset it safely.

Read exit codes in PowerShell with `$LASTEXITCODE`, never cmd's
`%ERRORLEVEL%` on the same line (it is stale there).

## Act 1 — the app works (2 min)

```powershell
"1`n80" | .\bin\mlm-console.exe; $LASTEXITCODE    # exit 0
```

Point out the numbers against the handout table: 20 m → 7.958 mW/m²,
40 m → 1.989 (25%, −6.02 dB), fields halve per doubling.

## Act 2 — the erratic crash: resume (3 min)

Same command, two different outcomes, depending only on the saved plan:

```powershell
"1`n200" | .\bin\mlm-console.exe; $LASTEXITCODE   # exit 0, saves a long plan
"2`n"    | .\bin\mlm-console.exe; $LASTEXITCODE   # crash: -1073740940 = 0xC0000374
```

Then show the erratic half:

```powershell
"1`n80" | .\bin\mlm-console.exe; $LASTEXITCODE    # exit 0, saves a short plan
"2`n"   | .\bin\mlm-console.exe; $LASTEXITCODE    # exit 0 - same option, clean run
```

Emphasize: option 2 did not change; the saved data decided. In the GUI the
same sequence makes the window vanish (on desktop PCs with default settings,
Windows shows its "stopped working" dialog).

## Act 3 — the silent-wrong-data path: compare (3 min)

```powershell
"3`n" | .\bin\mlm-console.exe; $LASTEXITCODE   # corrupt-data error, exit 1
"3`n" | .\bin\mlm-console.exe; $LASTEXITCODE   # rerun: a wrong ratio may slip through
"4`n" | .\bin\mlm-console.exe; $LASTEXITCODE   # diagnostics, exit 0
```

Option 4 is the payoff for act 3: the first read of the stored comparison
ratios is correct (all 1.000), the re-read after the buffer was released and
its memory reused shows the churn pool's negative garbage (e.g. `-17`,
`-18`, ... — the values vary run to run), "values that changed: 10 of 10".
The memory behind the stored pointer is gone by the time it is read — that
is why option 3 refuses to print. Do not name the mechanism; let the class
chase it.

## Act 4 — the sanitizer confirms, but only where (4 min)

```powershell
make demo-sanitized
```

Walk the three reports (addresses differ per run, that is normal):

- resume → `heap-buffer-overflow`, WRITE in `fillSeries` reached from
  `rebuildFromCheckpoint`, allocated in `createSet` — both ends of the
  defect on one screen, several functions apart.
- compare → `heap-use-after-free` READ in `renderComparison`, freed by
  `releaseComparisonScratch` ← `buildComparisonSection` — the buffer the
  report still points at, released before the read.
- diagnose → `heap-use-after-free` READ at the second read — the same chain
  through `diagnoseComparison`, confirming what option 4 printed.

## Act 5 — hand out the exercise (1 min)

Distribute `MLM-training-classroom.zip` (or point at the repo). Mission in
the handout: three defects, all interprocedural, found with Parasoft flow
analysis; symptom matrix in hand; fixing one is not enough. Tease: after
their first fix, the resume run will crash *later*, not run clean.

## GUI variant — the same demo on the window (10 min)

Launch with `make run`. The GUI hides exit codes, so the crash shows as the
**window vanishing** (plus the standard "stopped working" dialog on a normal
desktop), while the compare failure shows as a visible **APP ERROR banner**
in the report pane. For projection this is the more dramatic version.

1. **It works.** Set "Far distance (m):" to 80, click **1) Fresh survey** →
   the pane fills with the correct table (7.958 mW/m² at 20 m, 1.989 at
   40 m, −6.02 dB per doubling).
2. **The erratic crash.** Set the distance to **200**, click **1)** again →
   still clean, and this saves the long-range checkpoint. Click
   **2) Resume saved** → the window disappears; the OS killed the process
   (0xC0000374). Relaunch, set the distance to 80, click **1)**, then **2)**
   → it completes cleanly. Same button, opposite outcome — the saved plan
   decided.
3. **The silent-wrong-data path.** Click **3) Compare previous** → the pane
   scrolls to show `APP ERROR: the session failed (code 1)` and
   `*** ERROR: comparison data is corrupt - comparison output skipped ***`.
   Click it a few times across runs — occasionally wrong ratios slip
   through instead, which is the erratic part.
4. **The evidence.** Click **4) Diagnose the comparison** → the pane
   auto-scrolls to the bottom: first read all `1`, re-read the churn pool's
   negative garbage (e.g. `-17`, `-18`, ... — values vary run to run),
   `values that changed between the two reads: 10 of 10`, and the closing
   explanation. This is the "why" without naming the mechanism.
5. Keep `make demo-sanitized` as a separate terminal act — the sanitizer
   reports are console output.

GUI notes: after the option-2 crash you must relaunch the app; the
checkpoint still holds the long plan, so clicking **2)** crashes again —
useful, not a defect in the demo. And the crash gate is the saved distance:
over 100 m crashes, 100 m or under is clean.

## If something does not reproduce

- Resume did not crash → the checkpoint holds a short-range plan; redo
  ``"1`n200"`` first (the crash gate is a saved distance over 100 m).
- Compare printed ratios without the error → that is the seeded defect
  landing in-range; rerun it, and say "this is why it is erratic".
- `make demo-sanitized` reports differ from the handout appendix → line
  numbers in the appendix match the shipped sources; PIDs/addresses never do.
