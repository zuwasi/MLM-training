#ifndef MLM_PHYSICS_H
#define MLM_PHYSICS_H

// Free-space, far-field electromagnetic exposure model for an isotropic
// transmitter. All quantities follow from the inverse-square law:
//
//   power density      S(r)  = P / (4 pi r^2)          -> S ~ 1/r^2
//   field strengths    E(r)  = sqrt(30 P) / r          -> E ~ 1/r
//   flux density       B(r)  = E(r) / c                -> B ~ 1/r
//
// Every doubling of the distance cuts the power density to one quarter
// (-6.02 dB) and the field strengths to one half.

struct FieldSample {
    double distanceM;     // metres from the transmitter
    double powerDensity;  // mW/m^2
    double eField;        // V/m
    double bField;        // nT (magnetic flux density)
    double relPowerPct;   // power density relative to the reference distance, %
    double relPowerDb;    // the same ratio expressed in dB
};

class FieldModel {
public:
    explicit FieldModel(double transmitterPowerW, double referenceDistanceM = 20.0);

    FieldSample sampleAt(double distanceM) const;

    double transmitterPowerW() const { return powerW; }
    double referenceDistanceM() const { return refM; }

private:
    double powerW;
    double refM;
};

#endif  // MLM_PHYSICS_H
