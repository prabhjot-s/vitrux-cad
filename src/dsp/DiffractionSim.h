#pragma once

#include "FrequencyGrid.h"
#include "ProjectModels.h"
#include <QPointF>
#include <vector>

namespace vtx {

struct DiffractionConfig {
    double widthMm = 240.0;
    double heightMm = 400.0;
    int cornerCount = 4;
    double edgeRadiusMm = 20.0;
    bool idealEdge = false;
    bool openBaffle = false;

    bool circularDriver = true;
    double drvWidthMm = 130.0;
    double drvHeightMm = 130.0;
    double drvSdCm2 = 132.7;
    int drvCount = 1;
    double drvStepMm = 200.0;

    bool waveguideOn = false;
    double wgCutoffHz = 1000.0;
    double wgSlopeDbOct = -3.0;

    double axisDistMm = 30000.0;
    double angleHorDeg = 0.0;
    double angleVerDeg = 0.0;

    bool floorOn = false;
    double floorYMm = -700.0;
    bool wallOn = false;
    double wallXMm = -1500.0;
    double absorptionDb = 3.0;

    bool fullSpace = false;
    MeasuredResponse halfSpaceResp;
    bool hasHalfSpace = false;

    std::vector<QPointF> corners; // Baffle polygon vertices in mm
    std::vector<QPointF> drivers; // Driver centers in mm
    QPointF micPos{120.0, 200.0}; // Mic projection on baffle plane in mm
};

struct DiffractionResult {
    bool valid = false;
    ComplexSpectrum spectrum;
    std::vector<double> magDb;
    std::vector<double> phaseDeg;
};

class DiffractionSim {
public:
    static void initDefaultBaffle(DiffractionConfig& cfg);
    static DiffractionResult simulate(const DiffractionConfig& cfg, double horOverrideDeg = 1e9, double verOverrideDeg = 1e9);
    static bool saveVxb(const QString& path, const DiffractionConfig& cfg);
    static bool loadVxb(const QString& path, DiffractionConfig& cfg);
};

} // namespace vtx
