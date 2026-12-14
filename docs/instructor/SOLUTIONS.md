# Instructor solutions — MLM-training seeded defects

Do not share with trainees before the exercise. The three defects live in
`src/session.cpp`. All are interprocedural: the faulty value or decision is
produced in one function and consumed in another, so syntax-level checks and
compilers stay silent, and only flow analysis that tracks data and ownership
across calls reports them.

Verified empirically with MinGW g++ 16.2 (`-O0`), Windows: each claim in the
interaction table at the end was reproduced from a live run. The sanitizer
build (`make sanitized`, AddressSanitizer + UBSan via the clang64 toolchain)
catches every defect at runtime as well; see "Runtime sanitizer evidence"
below.

---

## Defect 1 — count/last-index contract mismatch → heap buffer overflow

**Site:** `rebuildFromCheckpoint` (writer of the confusion) → `fillSeries`
(executor of the confusion) → `createSet` (allocator that pays for it).

- `saveCheckpoint` writes `profile.pointCount`, which is the **number of
  samples** (10 by default).
- `rebuildFromCheckpoint` comments that the checkpoint stores "the last
  distance index", and passes `profile.pointCount` as `lastPointIndex`.
- `fillSeries` loops `for (i = 0; i <= lastPointIndex; ++i)` — inclusive — and
  therefore writes **pointCount + 1** samples into an array that `createSet`
  allocated with exactly `pointCount` elements. One full `Sample` (32 bytes)
  is written past the end of the `new Sample[]` block, and `set->count`
  becomes `capacity + 1`.

The fresh-run path is correct because `runSession` passes
`profile.pointCount - 1`. The overflow fires **only when a session is resumed
from a long-range plan**: `runSession` takes the full-replay branch
(`rebuildFromCheckpoint`) only when the saved plan's far distance is beyond
`kLongRangeResumeM` (100 m, session.cpp); short-range recoveries take an
incremental replay that passes the correct last index. That data-dependent
branch is why menu option 2 crashes for some saved surveys and completes
cleanly for others — from the outside it looks erratic, and flow analysis
must connect the file reader (`loadProfile`), the gate, the allocator, and
the inclusive loop to see the whole chain. The misleading comment is what
keeps a human reviewer from catching it.

**Runtime behaviour:** a resume of a long-range plan dies mid-run with heap
corruption (0xC0000374); nothing is printed and the checkpoint is not
rewritten. A resume of a short-range plan never reaches this code and
completes cleanly.

**Fix:** make the convention explicit and single. Have the checkpoint store a
count, and have `rebuildFromCheckpoint` pass `profile.pointCount - 1`, or
change `fillSeries` to take an exclusive count and assert
`count <= set->capacity` before writing.

---

## Defect 2 — split ownership → double free

**Site:** `processSet` (takes ownership conditionally) → `runSession`
(frees unconditionally) → `shutdownRecoveredSets` (frees again).

- When a session was resumed from a **long-range** plan (same
  `kLongRangeResumeM` gate as defect 1), `processSet` pushes the
  `MeasurementSet*` into the recovery registry `g_recoveredSets`.
- `runSession` always calls `finalizeSet(set)` at the end of the run.
- When the application exits, `shutdownRecoveredSets` frees every registered
  set again.

So every **long-range resumed** session is freed twice: once during the run
and once at shutdown. Fresh sessions and short-range resumes have a single
owner and are fine.

**Runtime behaviour:** on a long-range resumed run the exit path crashes with
heap corruption. Because the crash is "at close time", teams routinely dismiss
it as unrelated shutdown noise — until it takes the process down in
production.

**Fix:** give the registry sole ownership of recovered sets (do not finalize
in `runSession` when `profile.resumed` is set), or replace the raw
pointer-plus-registry scheme with `std::unique_ptr` / RAII so ownership cannot
be split.

---

## Defect 3 — pointer to a local escaping into global state → stale-memory read

**Site:** `prepareComparison` (produces the dangling data) →
`stashComparison` (laundering hop) → `renderComparison` (reads the dead data).

- `prepareComparison` fills a **local** array `double ratios[kMaxPoints]` and
  passes it to `stashComparison`, which stores the bare pointer in the
  file-scope struct `g_lastComparison`. When `prepareComparison` returns, the
  pointer dangles into a dead stack frame.
- `runSession` → `buildComparisonSection` then calls `comparisonBanner`
  (512-byte local buffer) between the stash and the read, at the same stack
  depth — that frame lands exactly where the ratios array lived and clobbers
  it with text bytes.
- `renderComparison` finally reads the clobbered values and prints them.

Because the pointer escapes through a helper call rather than a return
statement, compilers do not flag it; interprocedural flow analysis that tracks
pointer escape and use-after-scope does.

**Runtime behaviour:** menu option 3 usually ends with the app's own error —
`*** ERROR: comparison data is corrupt - comparison output skipped ***` and
exit code 1 — because `renderComparison` sanity-checks every ratio (a
prev/current density ratio can never leave (0, 100]) before printing. The
check does not fix anything: the pointer is still dangling, and occasionally a
clobbered value lands inside the valid range and a wrong ratio is printed
with no complaint. Either way the failure is user-visible, not silent.

**Fix:** make `g_lastComparison` own its data (`std::vector<double>` or a
static array copy), or pass the ratios by value/reference through the report
builder instead of through global pointer state.

**Menu option 4 (diagnose) is teaching scaffolding, not a hint about the
fix.** It reruns the same data step (`prepareComparison`) and reads the
stored ratios twice: once right after the step, once after other work has
run over the same stack region. In the verified plain build the first read
shows the correct ratios (all 1.000, because the previous session is
recomputed from the same plan) and the second read shows 10 of 10 values
replaced by garbage such as `4.59429e+155` — evidence, visible to trainees,
that the data behind the comparison does not survive until it is read. It
names no function and no defect; the root cause remains the exercise. Under
the sanitized build option 4 does not always abort (whether ASan reports
depends on whether the dead bytes currently sit inside a poisoned scope), so
keep option 3 as the sanitizer demo for defect 3.

---

## Why fixing one defect is not enough

The defects form a chain, and each one relocates or hides the next:

| Build state                        | Resume-run outcome                          | Evidence from the runs            |
| ---------------------------------- | ------------------------------------------- | --------------------------------- |
| No fixes                           | crash mid-run, no output, checkpoint not saved | exit 0xC0000374, checkpoint mtime unchanged |
| Only defect 1 fixed                | full correct output, **still crashes** at shutdown (defect 2 double free) | exit 0xC0000374, checkpoint saved |
| Only defect 2 fixed                | **still crashes** at the single free of the block corrupted by defect 1 | exit 0xC0000374, checkpoint saved |
| All three fixed                    | clean run, correct output, comparison ratios all 1.000 | exit 0 |

Fixing the overflow alone moves the crash from mid-run to shutdown and the
team believes they regressed something else. Fixing the double free alone
still crashes on the corrupted heap. Fixing both still leaves silently wrong
comparison numbers from defect 3. Stability and correctness only arrive
together, which is exactly the lesson the flow-analysis exercise should land.

## Runtime sanitizer evidence

`make sanitized` builds `bin-asan/mlm-asan{,-console}.exe` with
AddressSanitizer + UndefinedBehaviorSanitizer (clang64 clang, because MSYS2's
MinGW gcc ships no ASan runtime). `make demo-sanitized` runs the scenarios.
All reports below were reproduced from live runs:

- **Fresh runs and short resumes:** no findings, exit 0 — the physics and
  most calculations are clean; a resume from 100 m or closer uses the guarded
  path and stays defect-free.
- **Menu 2 after a fresh run past 100 m (long-range resume):**
  `heap-buffer-overflow`, WRITE at the `fillSeries` loop write
  (`session.cpp:189`) via `rebuildFromCheckpoint:201` ← `runSession:245`,
  with the allocation stack pointing at `createSet:175` — the two ends of
  the count/last-index mismatch on screen.
- **Menu 3 (compare):** `stack-use-after-scope` READ in `renderComparison`
  (`session.cpp:132`) reached from `buildComparisonSection:70` ←
  `runSession:261` — the escaped local `ratios` array from
  `prepareComparison`, read after the frame it lived in is gone.
- **Overflow fixed, then a long-range resume (menu 2):**
  `heap-use-after-free` in `finalizeSet` (`session.cpp:212`) reached from
  `shutdownRecoveredSets:218`, with the free stack `finalizeSet:213` ←
  `runSession:278` and the allocation stack in `createSet` — the double free.

Use the sanitizer reports in class to confirm each static-analysis finding
and to show the same cross-function chains the flow analysis reports. Note
the ordering effect: with the overflow still present, the resume run aborts
at the first bad write, so the double free is only observable once defect 1
is fixed — the same masking the interaction table shows.

## Erratic behaviour, explained

- Fresh runs and most calculations are always correct — the defects sit on the
  resume/compare paths, not in the physics.
- The overflow corrupts whatever the allocator placed after the samples block,
  so the crash point (and whether it crashes at all) depends on heap layout
  and the run's parameters.
- The comparison garbage differs from run to run because it is dead stack
  bytes, so the wrong numbers are never the same twice.
- Menu 2 with no checkpoint file silently falls back to a fresh run, so the
  same option crashes on one PC and passes on another.
- On the GUI, every failure is visible: option 2 after a long fresh run
  makes the window vanish as the OS kills the process with the heap-corruption
  exception (0xC0000374 — a desktop PC with default settings also shows the
  standard "stopped working" dialog), and the app shows its
  `APP ERROR: the session failed` banner for the corrupt-comparison exit, so
  nothing fails silently.

## Reference: correct values (40 W, reference 20 m)

| r (m) | S (mW/m²) | % of 20 m | dB vs 20 m | E (V/m) | B (nT) |
| ----- | --------- | --------- | ---------- | ------- | ------ |
| 20    | 7.958     | 100.0     | 0.00       | 1.732   | 5.777  |
| 40    | 1.989     | 25.0      | −6.02      | 0.866   | 2.889  |
| 60    | 0.884     | 11.1      | −9.54      | 0.577   | 1.926  |
| 80    | 0.497     | 6.2       | −12.04     | 0.433   | 1.444  |
| 100   | 0.318     | 4.0       | −13.98     | 0.346   | 1.155  |
