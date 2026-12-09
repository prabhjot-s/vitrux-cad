#pragma once

#include "CircuitSolver.h"
#include "FrequencyGrid.h"
#include "ProjectModels.h"
#include <vector>

namespace vtx {

struct DriverResult {
    int partIndex = -1;
    QString label;
    QColor color = Qt::red;
    int width = 1;
    DashStyleType dash = DashStyleType::Solid;
    bool hidden = false;
    bool muted = false;

    ComplexSpectrum acousticRef;  // Complex SPL at ref angle
    ComplexSpectrum filterTF;     // Electrical filter transfer V_drv / Eg
    std::vector<double> splDb;
    std::vector<double> phaseDeg;
    std::vector<double> filterDb;
};

struct DirectivityData {
    std::vector<double> anglesDeg;               // Sorted off-axis angles
    std::vector<std::vector<double>> magDb;      // [angleIdx][freqIdx]
};

struct CTA2034Data {
    std::vector<double> onAxis;
    std::vector<double> listeningWindow;
    std::vector<double> earlyReflections;
    std::vector<double> soundPower;
    std::vector<double> predictedInRoom;
    std::vector<double> spdi;
    std::vector<double> erdi;

    std::vector<double> floorBounce;
    std::vector<double> ceilingBounce;
    std::vector<double> frontWallBounce;
    std::vector<double> sideWallBounce;
    std::vector<double> rearWallBounce;
    std::vector<double> horReflections;
    std::vector<double> verReflections;
    std::vector<double> horReflectionsDI;
    std::vector<double> verReflectionsDI;

    bool hasRoomReflections = false;
    std::vector<double> roomReflectedSpl; // Scaled -10 dB for CTA-2034 chart

    // Metrics @ 100..16000 Hz
    double onSlope = 0.0, onSM = 0.0;
    double lwSlope = 0.0, lwSM = 0.0;
    double erSlope = 0.0, erSM = 0.0;
    double pirSlope = 0.0, pirSM = 0.0;
    double spSlope = 0.0, spSM = 0.0;
    double spdiSlope = 0.0, spdiSM = 0.0;
    double erdiSlope = 0.0, erdiSM = 0.0;
};

struct SimulationResult {
    bool valid = false;
    CircuitResult circuit;

    // SPL & Phase
    ComplexSpectrum totalRef;
    std::vector<double> totalSplDb;
    std::vector<double> normalPhaseDeg;
    std::vector<double> minPhaseDeg;
    std::vector<double> excessPhaseDeg;

    // Group delay (ms)
    std::vector<double> normalGdMs;
    std::vector<double> excessGdMs;
    std::vector<double> gdWarnMs;
    std::vector<double> gdAlarmMs;

    // Drivers
    std::vector<DriverResult> driverResults;

    // CTA-2034
    CTA2034Data cta;

    // Directivity
    DirectivityData dirHor;
    DirectivityData dirVer;

    // Impedance
    std::vector<double> genZMag;
    std::vector<double> genZPhaseDeg;
    std::vector<double> epdrOhm;
};

class AcousticEngine {
public:
    static SimulationResult simulate(const ProjectData& proj, const AppOptions& opts);
};

} // namespace vtx
