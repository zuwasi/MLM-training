#include "session.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <fstream>
#include <string>

#include "physics.h"
#include "report.h"

namespace {

constexpr int kMaxPoints = 16;

// Long-range recoveries release their measurement set before the report is
// built, so the memory is back in the pool while the report is still running.
constexpr double kLongRangeResumeM = 100.0;

// Result of the most recent prev/current comparison, consumed by the report
// builder right after it is produced.
struct Comparison {
    const double* ratios;
    int count;
};

Comparison g_lastComparison{nullptr, 0};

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
    double* scratch = new double[kMaxPoints];
    int n = computeComparisonRatios(prev, curr, scratch, kMaxPoints);
    g_lastComparison.ratios = scratch;
    g_lastComparison.count = n;
    return g_lastComparison;
}

// Called from demo machinery between building the banner and rendering the
// comparison table. Releases the scratch buffer the report layer still holds
// through g_lastComparison, mimicking a report-pool recycle.
void releaseComparisonScratch() {
    delete[] g_lastComparison.ratios;
}

// Same-size churn pool for the demo: fills released heap memory with
// recognizable garbage before the report layer reads through its stale
// pointer, so stale reads show real values instead of "whatever was there".
// If the heap does not hand the released block back within the pool pass,
// the reclaim loop keeps taking same-size blocks until it does; the try cap
// bounds the loop for heaps whose recycling is randomized.
constexpr int kChurnBlocks = 16;
constexpr int kChurnTries = 512;

double* g_churnBlocks[kChurnBlocks] = {nullptr};

void churnComparisonScratch() {
    // Address of the released block, kept as an integer: the block is freed
    // memory at this point, and the recycler only compares addresses.
    const uintptr_t releasedAddr =
        reinterpret_cast<uintptr_t>(g_lastComparison.ratios);

    for (int i = 0; i < kChurnBlocks; ++i) {
        g_churnBlocks[i] = new double[kMaxPoints];
        for (int j = 0; j < kMaxPoints; ++j) {
            g_churnBlocks[i][j] =
                -(static_cast<double>(i * kMaxPoints + j) + 1.0);
        }
        if (reinterpret_cast<uintptr_t>(g_churnBlocks[i]) == releasedAddr) {
            return;  // the pool already re-inhabited the released block
        }
    }

    // The pool missed it; keep taking same-size blocks until the heap
    // recycles the released one, poison it, and keep it alive so the poison
    // is still there when the report reads through the stale pointer.
    for (int t = 0; t < kChurnTries; ++t) {
        double* block = new double[kMaxPoints];
        const bool hit =
            reinterpret_cast<uintptr_t>(block) == releasedAddr;
        if (hit) {
            for (int j = 0; j < kMaxPoints; ++j) {
                block[j] = -(static_cast<double>(j) + 1.0);
            }
            delete[] g_churnBlocks[0];
            g_churnBlocks[0] = block;
            return;
        }
        delete[] block;
    }
}

void releaseChurnBlocks() {
    for (int i = 0; i < kChurnBlocks; ++i) {
        delete[] g_churnBlocks[i];
        g_churnBlocks[i] = nullptr;
    }
}

MeasurementSet* loadPreviousSession(const Profile& profile,
                                    const FieldModel* model) {
    MeasurementSet* prev = createSet(profile.pointCount);
    fillSeries(prev, profile.pointCount - 1, profile, model);
    return prev;
}

int buildComparisonSection(std::string& out, const MeasurementSet* prev,
                           const MeasurementSet* curr, const Profile* profile) {
    // The banner is built before the comparison step and the report layer
    // renders from g_lastComparison afterwards. Demo machinery releases the
    // comparison buffer in between and churns the heap, so the render reads
    // memory that no longer holds the comparison.
    const std::string banner = comparisonBanner(profile);
    prepareComparison(prev, curr);
    releaseComparisonScratch();
    churnComparisonScratch();
    out += banner;
    const int rc = renderComparison(out);
    releaseChurnBlocks();
    return rc;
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

    releaseComparisonScratch();
    churnComparisonScratch();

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
    out += "  the same storage, re-read after it was released and reused:\n";
    for (int i = 0; i < n; ++i) {
        std::snprintf(line, sizeof line, "    point %2d: %.6g\n", i, second[i]);
        out += line;
    }
    std::snprintf(line, sizeof line,
                  "  values that changed between the two reads: %d of %d\n",
                  changed, n);
    out += line;
    out += "  The memory behind the stored pointer has already been released,\n";
    out += "  so its contents are whatever reused it. A report can only print\n";
    out += "  data that stays valid while it is read, which is why option 3\n";
    out += "  refuses the comparison instead of printing it.\n";
    g_lastComparison = Comparison{nullptr, 0};
    releaseChurnBlocks();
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
    // The checkpoint stores the last distance index that was measured before
    // the previous run ended, so replay through that index.
    fillSeries(set, profile.pointCount, profile, model);
}

void processSet(MeasurementSet* set, const Profile& profile) {
    if (profile.resumed && profile.endM > kLongRangeResumeM) {
        // Long-range recoveries are archived immediately after the rebuild:
        // the set is returned to the pool before the report layer runs.
        finalizeSet(set);
    }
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
