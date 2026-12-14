#include "report.h"

#include <cmath>
#include <cstdio>

#include "physics.h"
#include "session.h"

namespace {
constexpr double kDoublingDb = 6.02;  // dB lost per doubling of the distance
}  // namespace

void appendTable(std::string& out, const MeasurementSet* set,
                 const FieldModel* model) {
    char line[160];
    out += "\n   r(m)   S(mW/m^2)  %of20m  dB(vs20m)   E(V/m)    B(nT)\n";
    out += "  -------------------------------------------------------\n";
    for (int i = 0; i < set->count; ++i) {
        const Sample& s = set->samples[i];
        const FieldSample f = model->sampleAt(s.distanceM);
        std::snprintf(line, sizeof line,
                      " %7.1f  %10.3f  %7.1f  %9.2f  %8.3f  %8.3f\n",
                      s.distanceM, f.powerDensity, f.relPowerPct, f.relPowerDb,
                      f.eField, f.bField);
        out += line;
    }
}

std::string summarizeSession(const Profile* profile, const MeasurementSet* set) {
    char scratch[512];

    double peak = 0.0;
    double peakR = 0.0;
    for (int i = 0; i < set->count; ++i) {
        if (set->samples[i].powerDensity > peak) {
            peak = set->samples[i].powerDensity;
            peakR = set->samples[i].distanceM;
        }
    }

    std::snprintf(scratch, sizeof scratch,
                  "EM exposure session: %.0f W transmitter, %d points over "
                  "%.0f..%.0f m, peak %.3f mW/m^2 at %.1f m\n",
                  profile->powerW, profile->pointCount, profile->startM,
                  profile->endM, peak, peakR);
    return std::string(scratch);
}

std::string comparisonBanner(const Profile* profile) {
    char scratch[512];
    std::snprintf(scratch, sizeof scratch,
                  "\nComparison against the previous session "
                  "(checkpoint: %.0f W, %.0f..%.0f m):\n",
                  profile->powerW, profile->startM, profile->endM);
    return std::string(scratch);
}

void appendExposureNotes(std::string& out, const FieldModel* model) {
    char scratch[512];

    const double ref = model->referenceDistanceM();
    const double quarterPct = 100.0 / 4.0;  // one doubling of the distance
    const double halfPct = 100.0 / 2.0;
    std::snprintf(scratch, sizeof scratch,
                  "\nNotes (free-space, far-field, %.0f W constant power):\n"
                  "  Doubling the distance quarters the power density "
                  "(%.1f%% left, -%.2f dB).\n"
                  "  Doubling the distance halves E and H/B (%.1f%% left, "
                  "-%.2f dB).\n"
                  "  Reference distance for the percentages: %.0f m.\n"
                  "  Buildings, reflections and obstacles change real values.\n",
                  model->transmitterPowerW(), quarterPct, kDoublingDb, halfPct,
                  kDoublingDb, ref);
    out += scratch;
}
