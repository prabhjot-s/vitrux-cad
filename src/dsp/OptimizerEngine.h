#pragma once

#include "AcousticEngine.h"
#include "ProjectModels.h"
#include <functional>
#include <vector>

namespace vtx {

enum class OptimizeMode {
    RefAxisDriver = 0,
    FilterGainDriver,
    PreferenceRating,
    RefAxisSpeaker,
    ListeningWindow
};

enum class PowerOptMode {
    None = 0,
    SoundPower,
    PredictedInRoom
};

struct PreferenceMetrics {
    struct Row {
        QString curve, name;
        double aad = 0, nbd = 0, sm = 0, slope = 0, sl = 0, lfx = 0, lfq = 0;
    };
    Row on, lw, er, pir, sp, erdi, spdi;
    double rating = 0.0;
    double refSpl = 85.0;
    double linearityDb = 0.0;
};

struct PreferenceSettings {
    double base = 5.0;
    double wSmOn = 2.0, wSmLw = 0.0, wSmEr = 0.0, wSmPir = 3.0, wSmSp = 0.0;
    double wAadOn = 0.0, wNbdOn = 2.5, wNbdPir = 3.5, wLfx = 0.0, wLfq = 0.0;
    bool useSlOn = true; double targetSlOn = -0.05;
    bool useSlLw = false; double targetSlLw = -0.2;
    bool useSlPir = true; double targetSlPir = -1.0;
    bool useSlSp = false; double targetSlSp = -1.75;
    bool withSub = false;
};

struct OptimizeConfig {
    OptimizeMode mode = OptimizeMode::RefAxisSpeaker;
    int driverPartIndex = -1;
    PowerOptMode powerMode = PowerOptMode::PredictedInRoom;
    double axialWeight = 50.0;
    double powerWeight = 50.0;
    bool seekLevel = false;
    bool minImpedanceOn = true;
    bool epdrMode = false;
    double minImpedanceOhm = 2.0;
    bool maxGainOn = false;
    double maxGainDb = 20.0;
    bool linearityOn = false;
    double linearityMaxDb = 3.0;
    int maxEvaluations = 300;
    SnapSeries snap = SnapSeries::E12;
    bool snapAfter = false;
    PreferenceSettings pref;
};

class OptimizerEngine {
public:
    static PreferenceMetrics computePreference(const SimulationResult& sim, const PreferenceSettings& ps);

    // Runs Nelder-Mead simplex optimization in-place on proj. Returns final error.
    static double optimize(ProjectData& proj, const AppOptions& opts, const OptimizeConfig& cfg,
                           std::function<bool(int eval, double err)> progressCb = nullptr);
};

} // namespace vtx
