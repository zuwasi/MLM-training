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

## Defect 2 — conditional release meets unconditional release → double free

**Site:** `processSet` (releases the set under a data-dependent gate) →
`runSession` (reads the set for the report, then releases it again
unconditionally).

- When a session was resumed from a **long-range** plan (the same
  `kLongRangeResumeM` gate as defect 1), `processSet` calls
  `finalizeSet(set)`: the measurement set is returned to the heap pool
  before the report layer runs. The comment says the set is "archived";
  what actually happens is a release.
- `runSession` then builds the report from that same `set` — reading memory
  the pool has already recycled — and calls `finalizeSet(set)` a second time
  at the end of the run, returning the same block to the pool twice.

So every **long-range resumed** session both reads and double-frees released
memory. Fresh sessions and short-range resumes keep a single owner and are
fine.

**Runtime behaviour:** on a long-range resumed run the process dies with heap
corruption (0xC0000374) before any output appears. The first wrong step is
the report reading the recycled block; the visible crash comes when the heap
manager handles the second free. Because nothing prints, teams routinely
blame the resume feature itself — and the same run is completely healthy for
short-range plans.

**Fix:** give the gate one owner. Either drop the early `finalizeSet` from
`processSet` so ownership stays with `runSession`, or replace the raw
pointer hand-off with `std::unique_ptr` / RAII so ownership cannot be split.

---

## Defect 3 — released buffer kept in global state → stale-memory read

**Site:** `prepareComparison` (allocates the comparison data) →
`releaseComparisonScratch` (releases it while the report still holds the
pointer) → `renderComparison` (reads the recycled data).

- `prepareComparison` allocates the comparison ratios on the heap and stores
  the bare pointer in the file-scope struct `g_lastComparison`. The report
  layer is the consumer, but the buffer is owned by nobody in particular.
- `buildComparisonSection` builds the report banner, prepares the
  comparison, and then runs the demo machinery: `releaseComparisonScratch`
  `delete[]`s the buffer while `g_lastComparison` still points into it, and
  `churnComparisonScratch` allocates a pool of same-size blocks filled with
  recognizable garbage — so the released block is re-inhabited by values the
  comparison never produced before the report reads it.
- `renderComparison` finally reads the recycled values and prints them.

The pointer crosses a helper-call boundary into global state, and the release
happens in a different function than the allocation and the read, so
compilers stay silent; interprocedural flow analysis that tracks the
lifetime of the heap object across the calls reports it.

**Runtime behaviour:** menu option 3 usually ends with the app's own error —
`*** ERROR: comparison data is corrupt - comparison output skipped ***` and
exit code 1 — because `renderComparison` sanity-checks every ratio (a
prev/current density ratio can never leave (0, 100]) before printing. The
check does not fix anything: the pointer is still dangling, and occasionally
a recycled value lands inside the valid range and a wrong ratio is printed
with no complaint. Either way the failure is user-visible, not silent.

**Fix:** make `g_lastComparison` own its data (`std::vector<double>` or a
static array copy), or pass the ratios by value/reference through the report
builder instead of through global pointer state.

**Menu option 4 (diagnose) is teaching scaffolding, not a hint about the
fix.** It reruns the same data step (`prepareComparison`) and reads the
stored ratios twice: once right after the step, once after the buffer has
been released and the churn pool has reused its memory. In the verified
plain build the first read shows the correct ratios (all 1.000, because the
previous session is recomputed from the same plan) and the second read shows
10 of 10 values replaced by the churn pool's garbage (negative values such
as −17, −18, … — which slot recycled the block varies run to run) —
evidence, visible to trainees, that the memory behind the stored pointer was
already released and now belongs to someone else. It names no function and
no defect; the root cause remains the exercise. Under the sanitized build
option 4 aborts with a `heap-use-after-free` report, so it works as a
sanitizer demo too.

---

## Why fixing one defect is not enough

The defects form a chain, and each one relocates or hides the next:

| Build state                        | Resume-run outcome                          | Evidence from the runs            |
| ---------------------------------- | ------------------------------------------- | --------------------------------- |
| No fixes                           | crash mid-run, no output, checkpoint not saved | exit 0xC0000374                |
| Only defect 1 fixed                | **still crashes** mid-run — defect 2 releases the set before the report reads it | exit 0xC0000374, no output |
| Only defect 2 fixed                | **still crashes** mid-run — defect 1's overflow writes past the samples block | exit 0xC0000374, no output |
| Defects 1 + 2 fixed                | resume clean, but option 3 now shows the corrupt-comparison error (defect 3) | resume exit 0, option 3 exit 1 |
| All three fixed                    | clean run, correct output, comparison ratios all 1.000 | exit 0 |

Fixing the overflow alone changes nothing the user can see: the resume run
still dies mid-run with no output, now from defect 2 instead of defect 1, and
without static analysis the team cannot even tell which defect they removed.
Fixing the double free alone still crashes on the corrupted heap. Only when
both memory defects are fixed does the resume path survive — and then option
3 starts showing its own visible error, the corrupt-comparison banner from
defect 3. Stability and correctness only arrive together, which is exactly
the lesson the flow-analysis exercise should land.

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
  (`session.cpp:246`) via `rebuildFromCheckpoint:258`, with the allocation
  stack pointing at `createSet:232` — the two ends of the count/last-index
  mismatch on screen.
- **Menu 3 (compare):** `heap-use-after-free` READ in `renderComparison`
  (`session.cpp:189`), freed by `releaseComparisonScratch:55` ←
  `buildComparisonSection`, allocated in `prepareComparison:44` — the buffer
  the report still points at, released and recycled before the read.
- **Menu 4 (diagnose):** `heap-use-after-free` READ at the second read
  (`session.cpp:151`) — the same chain through `diagnoseComparison`, shown
  twice on screen.
- **Defect 1 fixed, then a long-range resume (menu 2):**
  `heap-use-after-free` READ in `summarizeSession` (`report.cpp:34`), freed
  by `finalizeSet:271` ← `processSet:265`, allocated in `createSet` —
  defect 2, visible only once the overflow stops masking it.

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
- The comparison garbage differs from run to run because it comes from
  whatever recycled block the allocator hands back; in practice the churn
  pool's negative poison values show up (−17, −18, … in the captured run),
  but a recycled value can occasionally land inside the valid range and
  print as a plausible-looking wrong ratio.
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
