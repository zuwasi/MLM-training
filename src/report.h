#ifndef MLM_REPORT_H
#define MLM_REPORT_H

#include <string>

class FieldModel;
struct MeasurementSet;
struct Profile;

// Renders the distance table for one session run.
void appendTable(std::string& out, const MeasurementSet* set,
                 const FieldModel* model);

// One-line summary of the run (peak exposure and where it occurs).
std::string summarizeSession(const Profile* profile, const MeasurementSet* set);

// Header rendered above the prev/current comparison block.
std::string comparisonBanner(const Profile* profile);

// Physics notes rendered after the table.
void appendExposureNotes(std::string& out, const FieldModel* model);

#endif  // MLM_REPORT_H
