#include "physics.h"

#include <cmath>

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kSpeedOfLight = 299792458.0;  // m/s
}  // namespace

FieldModel::FieldModel(double transmitterPowerW, double referenceDistanceM)
    : powerW(transmitterPowerW), refM(referenceDistanceM) {}

FieldSample FieldModel::sampleAt(double distanceM) const {
    FieldSample s{};
    s.distanceM = distanceM;

    const double densityWm2 =
        powerW / (4.0 * kPi * distanceM * distanceM);  // W/m^2
    s.powerDensity = densityWm2 * 1000.0;              // mW/m^2

    s.eField = std::sqrt(30.0 * powerW) / distanceM;   // V/m
    s.bField = (s.eField / kSpeedOfLight) * 1.0e9;     // T -> nT

    const double ratio = (refM / distanceM) * (refM / distanceM);
    s.relPowerPct = ratio * 100.0;
    s.relPowerDb = 10.0 * std::log10(ratio);
    return s;
}
