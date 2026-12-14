# Demo runbook — showing the seeded defects in class

Instructor-facing. Total ~15 minutes. Everything runs from the project root
on a classroom PC set up per README ("Classroom PC requirements"). The GUI
(`make run`) is good for projection; the console (`bin\mlm-console.exe`) is
good for showing exit codes. The runbook uses the console so every exit code
is visible; run the same options in the GUI if you prefer the window.

Before class: `make` and `make sanitized` (both clean), and make sure
`mlm_checkpoint.txt` holds a short-range plan or does not exist — run
`"1`n80" | .\bin\mlm-console.exe` once to reset it safely.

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
"1`n200" | .\bin\mlm-console.exe; $LASTEXITCODE   # exit 0, saves a long-range plan
"2`n"    | .\bin\mlm-console.exe; $LASTEXITCODE   # OS kills the process: -1073740940 (0xC0000374)
```

Then show the erratic half:

```powershell
"1`n80" | .\bin\mlm-console.exe; $LASTEXITCODE    # exit 0, saves a short-range plan
"2`n"   | .\bin\mlm-console.exe; $LASTEXITCODE    # exit 0 — identical option, clean run
```

Emphasize: option 2 did not change; the saved data decided. In the GUI the
same sequence makes the window vanish (on desktop PCs with default settings,
Windows shows its "stopped working" dialog).

## Act 3 — the silent-wrong-data path: compare (3 min)

```powershell
"3`n" | .\bin\mlm-console.exe; $LASTEXITCODE      # *** ERROR: comparison data is corrupt ... exit 1
"3`n" | .\bin\mlm-console.exe; $LASTEXITCODE      # run it a few times: occasionally a wrong ratio slips through instead
"4`n" | .\bin\mlm-console.exe; $LASTEXITCODE      # exit 0
```

Option 4 is the payoff for act 3: the first read of the stored comparison
ratios is correct (all 1.000), the re-read after other work has run is
garbage (`4.59429e+155`, ...), "values that changed: 10 of 10". The data dies
between being produced and being read — that is why option 3 refuses to
print. Do not name the mechanism; let the class chase it.

## Act 4 — the sanitizer confirms, but only where (4 min)

```powershell
make demo-sanitized
```

Walk the three reports (addresses differ per run, that is normal):

- resume → `heap-buffer-overflow`, WRITE in `fillSeries` reached from
  `rebuildFromCheckpoint` ← `runSession`, allocated in `createSet` — both
  ends of the defect on one screen, several functions apart.
- compare → `stack-use-after-scope` READ in `renderComparison` — the dead
  data from act 3, caught at the read.
- diagnose → usually completes with no report while still showing the
  values change: sanitizers show *where* memory dies, not *why*.

## Act 5 — hand out the exercise (1 min)

Distribute `MLM-training-classroom.zip` (or point at the repo). Mission in
the handout: three defects, all interprocedural, found with Parasoft flow
analysis; symptom matrix in hand; fixing one is not enough. Tease: after
their first fix, the resume run will crash *later*, not run clean.

## If something does not reproduce

- Resume did not crash → the checkpoint holds a short-range plan; redo
  `"1`n200"` first (the crash gate is a saved distance over 100 m).
- Compare printed ratios without the error → that is the seeded defect
  landing in-range; rerun it, and say "this is why it is erratic".
- `make demo-sanitized` reports differ from the handout appendix → line
  numbers in the appendix match the shipped sources; PIDs/addresses never do.
