#include "session.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#include "physics.h"
#include "report.h"

// FIXED VERSION of session.cpp. The three seeded defects are corrected at
// their sites; search for "FIX" to find them. The buggy training copy of
// this file (training/src/session.cpp) is identical except for those marked
// changes, and every FIX block below quotes the original buggy code.
//
// FIX INDEX (all defects live in this file, session.cpp; the buggy original
// code is training/src/session.cpp):
//   FIX 1  this file:  lines 281-329 (buggy line fixed at 329)
//          training copy: rebuildFromCheckpoint, line 258
//          Buffer overflow: checkpoint replay fills one Sample past the end
//          of the sample array. Parasoft BD-PB-ARRAY.
//   FIX 2  this file:  lines 333-391 (finalizeSet call removed)
//          training copy: processSet, line 265 (early finalizeSet);
//          second free in runSession, line 329
//          Early ownership release: report reads freed samples and
//          finalizeSet runs twice. Parasoft BD-PB-LIFETIME + BD-RES-FREE.
//   FIX 3  this file:  lines 66-122 (owned std::vector replaces new[])
//          training copy: prepareComparison new[], line 44;
//          releaseComparisonScratch, line 54; release+churn calls,
//          lines 127-128 and 145-146
//          Dangling comparison buffer deleted before the report reads it.
//          Parasoft BD-PB-LIFETIME + BD-RES-FREE.
//
// FIXED LINE NUMBERS, one line per fix (this file, session.cpp):
//   FIX 1  line 329: fillSeries(set, profile.pointCount - 1, ...)
//   FIX 2  lines 389-390: processSet body does no ownership action
//   FIX 3  line 122: std::vector<double> g_comparisonStorage (owned)
//
// The defects interact: on a resumed long-range run (menu option 2 with a
// saved checkpoint and end > 100 m) FIX 1's overflow corrupts neighbouring
// heap memory while FIX 2 has already freed the set the report reads.
// Fixing one alone leaves the other crashing or corrupting, so all three
// fixes are needed before every option runs cleanly. Parasoft Bug Detective
// (flow analysis) is what surfaces all three; the compiler is silent for
// every one of them (-Wall -Wextra -Wpedantic report nothing).

namespace {

constexpr int kMaxPoints = 16;

// Long-range resumes rebuild the full saved plan (used by FIX 2's path in
// the buggy version).
constexpr double kLongRangeResumeM = 100.0;

// Result of the most recent prev/current comparison, consumed by the report
// builder right after it is produced.
struct Comparison {
    const double* ratios;
    int count;
};

Comparison g_lastComparison{nullptr, 0};

// FIX 3: dangling comparison buffer, fixed with owned storage.
//
// ORIGINAL (buggy) code:
//     Comparison prepareComparison(const MeasurementSet* prev,
//                                  const MeasurementSet* curr) {
//         double* scratch = new double[kMaxPoints];
//         int n = computeComparisonRatios(prev, curr, scratch, kMaxPoints);
//         g_lastComparison.ratios = scratch;
//         g_lastComparison.count = n;
//         return g_lastComparison;
//     }
//     void releaseComparisonScratch() {
//         delete[] g_lastComparison.ratios;
//     }
// and in buildComparisonSection, between computing and rendering:
//     prepareComparison(prev, curr);
//     releaseComparisonScratch();      // deletes the buffer the report holds
//     churnComparisonScratch();        // re-occupies it with poison values
//     out += banner;
//     const int rc = renderComparison(out);
//
// PROBLEM:
//     g_lastComparison.ratios is a raw pointer into heap memory owned by
//     nobody in particular. releaseComparisonScratch() deletes it while
//     g_lastComparison still points at it, and churnComparisonScratch()
//     deliberately re-occupies the same block with recognizable negative
//     values before renderComparison reads through the stale pointer.
//     Usually the poison trips renderComparison's sanity check and option 3
//     fails with "comparison data is corrupt". When the heap recycles the
//     block differently (allocation order changes, different point count),
//     the read shows stale-but-plausible data and option 3 silently prints
//     wrong ratios - the erratic face of the same defect.
//
// FIX:
//     The ratios live in a file-scope std::vector<double> that this file
//     owns for as long as the report layer reads it. prepareComparison()
//     assigns it fresh each run and points g_lastComparison.ratios at its
//     data; nothing deletes it mid-report. All the release/churn demo
//     machinery (releaseComparisonScratch, churnComparisonScratch,
//     releaseChurnBlocks) is gone.
//
// DETECTED BY:
//     Parasoft Bug Detective (flow analysis): BD-PB-LIFETIME "Dereference of
//     deallocated memory" on the reads through g_lastComparison.ratios in
//     renderComparison (option 3) and diagnoseComparison (option 4), plus
//     BD-RES-FREE confirming the delete happens before the read. The
//     compiler cannot see it: the delete and the read are in different
//     functions connected only through the global.
//
// STANDARDS:
//     CERT C++ MEM50-CPP "Do not access freed memory"; EXP54-CPP "Do not
//     access an object outside its lifetime". Parasoft maps the same
//     finding to CERT C MEM30-C for C code.
//     MISRA C++:2008 Rule 18-4-1 "Dynamic heap memory allocation shall not
//     be used" is the design-level cure this fix follows: raw new/delete
//     ownership hand-offs are replaced by an owned container (RAII).
std::vector<double> g_comparisonStorage;

int computeComparisonRatios(const MeasurementSet* prev,
                            const MeasurementSet* curr, double* out, int cap) {
    int n = prev->count < curr->count ? prev->count : curr->count;
    if (n > cap) n = cap;
    for (int i = 0; i < n; ++i) {
        const double currDensity = curr->samples[i].powerDensity;
        out[i] = currDensity > 0.0 ? prev->samples[i].powerDensity / currDensity
                                   : 0.0;
    }
    return n;
}

Comparison prepareComparison(const MeasurementSet* prev,
                             const MeasurementSet* curr) {
    g_comparisonStorage.assign(kMaxPoints, 0.0);
    int n = computeComparisonRatios(prev, curr, g_comparisonStorage.data(),
                                    kMaxPoints);
    g_lastComparison.ratios = g_comparisonStorage.data();
    g_lastComparison.count = n;
    return g_lastComparison;
}

MeasurementSet* loadPreviousSession(const Profile& profile,
                                    const FieldModel* model) {
    MeasurementSet* prev = createSet(profile.pointCount);
    fillSeries(prev, profile.pointCount - 1, profile, model);
    return prev;
}

int buildComparisonSection(std::string& out, const MeasurementSet* prev,
                           const MeasurementSet* curr, const Profile* profile) {
    // FIX 3 (continued): the comparison storage is owned, so nothing releases
    // it between the comparison step and the render - the report reads data
    // that stays valid the whole time.
    const std::string banner = comparisonBanner(profile);
    prepareComparison(prev, curr);
    out += banner;
    return renderComparison(out);
}

// Option 4: rerun the data step behind the comparison and show what the
// report would have read. Prints evidence only; the interpretation is the
// trainee's job.
void diagnoseComparison(const MeasurementSet* prev, const MeasurementSet* curr,
                        std::string& out) {
    prepareComparison(prev, curr);
    const int n = g_lastComparison.count;
    double first[kMaxPoints];
    for (int i = 0; i < n; ++i) first[i] = g_lastComparison.ratios[i];

    double second[kMaxPoints];
    int changed = 0;
    for (int i = 0; i < n; ++i) {
        second[i] = g_lastComparison.ratios[i];
        if (second[i] != first[i]) ++changed;
    }

    char line[96];
    out += "\nCOMPARISON DIAGNOSTICS\n";
    out += "  Rerunning the data step behind option 3 and inspecting what it holds.\n\n";
    std::snprintf(line, sizeof line, "  comparison points stored: %d\n", n);
    out += line;
    out += "  first read of the stored ratios:\n";
    for (int i = 0; i < n; ++i) {
        std::snprintf(line, sizeof line, "    point %2d: %.6g\n", i, first[i]);
        out += line;
    }
    out += "  the same storage, re-read after other work has run:\n";
    for (int i = 0; i < n; ++i) {
        std::snprintf(line, sizeof line, "    point %2d: %.6g\n", i, second[i]);
        out += line;
    }
    std::snprintf(line, sizeof line,
                  "  values that changed between the two reads: %d of %d\n",
                  changed, n);
    out += line;
    out += "  The storage stayed valid between the two reads. With the\n";
    out += "  ownership defect this data was released before it was read,\n";
    out += "  and the re-read showed whatever had reused the memory - which\n";
    out += "  is why option 3 refused the comparison instead of printing it.\n";
    g_lastComparison = Comparison{nullptr, 0};
}

}  // namespace

int renderComparison(std::string& out) {
    if (g_lastComparison.count <= 0 || g_lastComparison.ratios == nullptr) {
        return 0;
    }
    for (int i = 0; i < g_lastComparison.count; ++i) {
        const double ratio = g_lastComparison.ratios[i];
        // Sanity check: a prev/current power-density ratio can never leave (0, 100].
        if (!(ratio > 0.0 && ratio <= 100.0)) {
            out += "\n*** ERROR: comparison data is corrupt - comparison output skipped ***\n";
            g_lastComparison = Comparison{nullptr, 0};
            return 1;
        }
        char line[96];
        std::snprintf(line, sizeof line, "  point %2d: x %.3f\n", i, ratio);
        out += line;
    }
    g_lastComparison = Comparison{nullptr, 0};
    return 0;
}

Profile loadProfile(const SessionOptions& opt) {
    Profile p{};
    p.pointCount = opt.pointCount;
    p.startM = opt.startM;
    p.endM = opt.endM;
    p.powerW = opt.powerW;
    p.resumed = false;

    if (opt.resume) {
        std::ifstream in(opt.checkpointPath.c_str());
        if (in.is_open()) {
            std::string line;
            if (std::getline(in, line)) p.pointCount = std::atoi(line.c_str());
            if (std::getline(in, line)) p.startM = std::atof(line.c_str());
            if (std::getline(in, line)) p.endM = std::atof(line.c_str());
            if (std::getline(in, line)) p.powerW = std::atof(line.c_str());
            p.resumed = true;
        }
    }

    if (p.pointCount < 2) p.pointCount = 2;
    if (p.pointCount > kMaxPoints) p.pointCount = kMaxPoints;
    if (p.endM <= p.startM) p.endM = p.startM + 10.0;
    return p;
}

MeasurementSet* createSet(int capacity) {
    MeasurementSet* set = new MeasurementSet;
    set->samples = new Sample[capacity > 0 ? capacity : 1];
    set->count = 0;
    set->capacity = capacity;
    return set;
}

void fillSeries(MeasurementSet* set, int lastPointIndex, const Profile& profile,
                const FieldModel* model) {
    // Writes every index from 0 through lastPointIndex, inclusive.
    const double step = (profile.endM - profile.startM) /
                        static_cast<double>(profile.pointCount - 1);
    for (int i = 0; i <= lastPointIndex; ++i) {
        const double r = profile.startM + step * static_cast<double>(i);
        const FieldSample f = model->sampleAt(r);
        set->samples[i].distanceM = r;
        set->samples[i].powerDensity = f.powerDensity;
        set->samples[i].eField = f.eField;
        set->samples[i].bField = f.bField;
    }
    set->count = lastPointIndex + 1;
}

void rebuildFromCheckpoint(MeasurementSet* set, const Profile& profile,
                           const FieldModel* model) {
    // FIX 1: one-element buffer overflow on the checkpoint-resume path.
    //
    // ORIGINAL (buggy) code:
    //     // The checkpoint stores the last distance index that was measured
    //     // before the previous run ended, so replay through that index.
    //     fillSeries(set, profile.pointCount, profile, model);
    //
    // PROBLEM:
    //     The checkpoint file stores the point COUNT (2..kMaxPoints), not
    //     the last index. fillSeries() writes indices 0..lastPointIndex
    //     inclusive, so passing the count as the bound writes one whole
    //     Sample (four doubles) past the end of the array createSet()
    //     allocated with pointCount elements: set->samples[pointCount].
    //
    //     The crash is erratic by construction. The overflow lands on
    //     whatever heap chunk follows the array; whether that memory is
    //     live, free, or untouched decides whether the run dies with heap
    //     corruption (Windows exit 0xC0000374), prints corrupted numbers, or
    //     appears to work. Fresh runs never reach this call site - the other
    //     fillSeries call uses the correct bound - so only the resume path
    //     (menu option 2 with a saved checkpoint) is affected, and small
    //     point counts may survive it.
    //
    //     Interaction: on long-range resumes (end > 100 m) FIX 2 frees the
    //     set before the report reads it, so the overflowed array is freed
    //     memory being written past again. Fixing only FIX 2 leaves this
    //     crash; fixing only FIX 1 leaves the use-after-free below.
    //
    // FIX:
    //     Pass profile.pointCount - 1, the last valid index of an array of
    //     pointCount elements, matching the fresh-run call in runSession.
    //
    // DETECTED BY:
    //     Parasoft Bug Detective (flow analysis): BD-PB-ARRAY "Out of bounds
    //     array access" at the samples[i] write inside fillSeries, with the
    //     interprocedural path rebuildFromCheckpoint -> fillSeries showing
    //     the too-large bound arriving from the checkpoint. The compiler is
    //     silent (-Wall -Wextra -Wpedantic report nothing) because the bound
    //     is a runtime value read from the checkpoint file.
    //
    // STANDARDS:
    //     CERT C ARR30-C "Do not form or use out-of-bounds pointers or array
    //     subscripts" (CERT C++ inherits it for raw arrays); CERT C++
    //     EXP54-CPP for the write outside the array's lifetime.
    //     MISRA C:2012 Rule 18.1 "A pointer resulting from arithmetic on a
    //     pointer operand shall address an element of the same array as that
    //     operand (or one past the last element)"; Directive 4.1 "Run-time
    //     failures shall be minimized".
    fillSeries(set, profile.pointCount - 1, profile, model);
}

void processSet(MeasurementSet* set, const Profile& profile) {
    // FIX 2: early ownership release under the long-range gate.
    //
    // ORIGINAL (buggy) code:
    //     void processSet(MeasurementSet* set, const Profile& profile) {
    //         if (profile.resumed && profile.endM > kLongRangeResumeM) {
    //             // Long-range recoveries are archived immediately after the
    //             // rebuild: the set is returned to the pool before the
    //             // report layer runs.
    //             finalizeSet(set);        // delete[] set->samples; delete set;
    //         }
    //     }
    //
    // PROBLEM:
    //     finalizeSet() deletes set->samples and the set itself, but
    //     runSession() keeps using the set afterwards on every path: the
    //     report reads set->samples[i] in summarizeSession() and
    //     appendTable() (use-after-free - the table prints whatever reused
    //     the freed block, so values look plausible until the heap recycles
    //     the block and they turn to garbage), and the final finalizeSet(set)
    //     at the end of runSession deletes the same two pointers again
    //     (double free - aborts the heap when the allocator catches it).
    //
    //     The defect is erratic because the freed block is usually still
    //     intact when the report reads it; only when report-building
    //     allocations (std::string growth) recycle it do the printed values
    //     become garbage, and only certain allocation orders trip the
    //     allocator's double-free check.
    //
    //     Interaction: with FIX 1 unfixed, the same resume path overflows
    //     the array before this free, so the heap is already corrupt here;
    //     fixing this defect alone does not stop the resume crash.
    //
    // FIX:
    //     Ownership is single and explicit: runSession() creates the set and
    //     is the only place that finalizes it, once, after the report (and
    //     any comparison) is done. processSet() keeps its place in the
    //     pipeline but performs no ownership action.
    //
    // DETECTED BY:
    //     Parasoft Bug Detective (flow analysis): BD-PB-LIFETIME "Dereference
    //     of deallocated memory" on the summarizeSession/appendTable reads
    //     of set->samples, and BD-RES-FREE on the second finalizeSet at the
    //     end of runSession. Both findings name the full path
    //     processSet -> runSession -> summarizeSession/appendTable/
    //     finalizeSet. The compiler sees nothing wrong: each function
    //     individually is plausible C++.
    //
    // STANDARDS:
    //     CERT C++ MEM50-CPP "Do not access freed memory"; EXP54-CPP "Do not
    //     access an object outside its lifetime"; MEM51-CPP "Properly
    //     deallocate dynamically allocated resources" (every allocation
    //     released exactly once - the double free violates it).
    //     MISRA C++:2008 Rule 18-4-1 "Dynamic heap memory allocation shall
    //     not be used" is the design-level cure; with manual allocation,
    //     enforce a single owner per allocation. MISRA C:2012 Directive 4.1
    //     "Run-time failures shall be minimized".
    (void)set;
    (void)profile;
}

void finalizeSet(MeasurementSet* set) {
    delete[] set->samples;
    delete set;
}

void saveCheckpoint(const Profile& profile, const std::string& path) {
    std::ofstream out(path.c_str());
    if (!out.is_open()) return;
    out << profile.pointCount << "\n"
        << profile.startM << "\n"
        << profile.endM << "\n"
        << profile.powerW << "\n";
}

bool checkpointExists(const std::string& path) {
    std::ifstream in(path.c_str());
    return in.is_open();
}

int runSession(const SessionOptions& opt, std::string& report) {
    const Profile profile = loadProfile(opt);
    const FieldModel model(profile.powerW);
    MeasurementSet* set = createSet(profile.pointCount);
    int rc = 0;

    if (profile.resumed && profile.endM > kLongRangeResumeM) {
        // Long-range recoveries replay the full saved plan through its last index.
        rebuildFromCheckpoint(set, profile, &model);
    } else {
        // Fresh surveys and short-range recoveries fill the plan directly.
        fillSeries(set, profile.pointCount - 1, profile, &model);
    }

    processSet(set, profile);

    report.clear();
    report += summarizeSession(&profile, set);
    appendTable(report, set, &model);
    appendExposureNotes(report, &model);

    if (opt.compare) {
        if (checkpointExists(opt.checkpointPath)) {
            MeasurementSet* prev = loadPreviousSession(profile, &model);
            if (buildComparisonSection(report, prev, set, &profile) != 0) {
                rc = 1;
            }
            finalizeSet(prev);
        } else {
            report += "\nNOTE: no previous session saved yet - nothing to compare\n";
        }
    } else if (opt.diagnose) {
        if (checkpointExists(opt.checkpointPath)) {
            MeasurementSet* prev = loadPreviousSession(profile, &model);
            diagnoseComparison(prev, set, report);
            finalizeSet(prev);
        } else {
            report += "\nNOTE: no previous session saved yet - nothing to diagnose\n";
        }
    }

    finalizeSet(set);
    saveCheckpoint(profile, opt.checkpointPath);
    return rc;
}
