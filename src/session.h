#ifndef MLM_SESSION_H
#define MLM_SESSION_H

#include <string>

class FieldModel;

// One measured point of the exposure survey.
struct Sample {
    double distanceM;
    double powerDensity;  // mW/m^2
    double eField;        // V/m
    double bField;        // nT
};

// A growable-at-the-front set of samples owned by one session run.
struct MeasurementSet {
    Sample* samples;
    int count;
    int capacity;
};

// The distance plan a session computes: pointCount evenly spaced distances
// between startM and endM, both inclusive.
struct Profile {
    int pointCount;
    double startM;
    double endM;
    double powerW;
    bool resumed;
};

struct SessionOptions {
    double powerW = 40.0;
    double startM = 20.0;
    double endM = 200.0;
    int pointCount = 10;
    bool resume = false;
    bool compare = false;
    bool diagnose = false;
    std::string checkpointPath = "mlm_checkpoint.txt";
};

// Pipeline steps. Call order for one run:
//   loadProfile -> createSet -> fillSeries or rebuildFromCheckpoint
//   -> processSet -> build report (+ optional comparison)
//   -> finalizeSet -> saveCheckpoint
// shutdownRecoveredSets runs once when the application exits.

Profile loadProfile(const SessionOptions& opt);
MeasurementSet* createSet(int capacity);
void fillSeries(MeasurementSet* set, int lastPointIndex, const Profile& profile,
                const FieldModel* model);
void processSet(MeasurementSet* set, const Profile& profile);
int renderComparison(std::string& out);
void finalizeSet(MeasurementSet* set);
void shutdownRecoveredSets();
void saveCheckpoint(const Profile& profile, const std::string& path);
bool checkpointExists(const std::string& path);

int runSession(const SessionOptions& opt, std::string& report);

#endif  // MLM_SESSION_H
