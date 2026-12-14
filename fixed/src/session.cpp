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
// this file is identical except for those marked changes.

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

// FIX 3: the comparison storage is owned by this file for as long as the
// report layer reads it. The buggy version stored a bare pointer to a heap
// buffer that demo machinery released (and the heap recycled) before
// renderComparison read through it; now the report reads an owned buffer
// that nothing releases mid-report.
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
    // FIX 1: the checkpoint stores the point count (1..kMaxPoints), not a
    // loop bound. The buggy version passed it as the last index, so the fill
    // wrote one sample past the end of the array - a buffer overflow that
    // only surfaced when the overwritten memory happened to hold live data.
    fillSeries(set, profile.pointCount - 1, profile, model);
}

void processSet(MeasurementSet* set, const Profile& profile) {
    // FIX 2: no early finalize here. finalizeSet releases the set's series,
    // so finalizing under the long-range gate left runSession holding a
    // dangling pointer that summarizeSession and appendTable then read and
    // that finalizeSet released a second time. Ownership stays solely with
    // runSession, which finalizes once after all work is done.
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
