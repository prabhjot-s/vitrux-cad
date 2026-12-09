#pragma once

#include "FrequencyGrid.h"
#include "ProjectModels.h"
#include <QString>
#include <vector>

namespace vtx {

struct TSDriver {
    bool selected = false;
    QString manufacturer;
    QString model;
    QString type = "W";
    QString status = "Active";
    double sizeIn = 8.0;
    double Re = 6.0;
    double fs = 23.0;
    double Qms = 2.07;
    double Qes = 0.38;
    double Qts = 0.32;
    double Rms = 2.01;
    double Mms = 29.0;  // g
    double Cms = 1.65;  // mm/N
    double Vas = 72.0;  // l
    double Sd = 220.0;  // cm^2
    double BL = 8.15;   // Tm
    double Pmax = 110.0;
    double Xmax = 6.0;  // mm
    double Beta = 0.0;
    double Z1k = 10.2;
    double Le = 0.8;    // mH (derived or stored)
};

enum class RadiatorType {
    InfiniteBaffle = 0,
    Closed,
    BassReflex,
    PassiveRadiator,
    DoubleTunedReflex,
    BandPass1,
    BandPass1P,
    BandPass2,
    BandPass3
};

enum class WiringType {
    Series = 0,
    Parallel,
    TwoParTwo,
    ThreeParThree
};

struct EnclosureParams {
    RadiatorType radiator = RadiatorType::BassReflex;
    int driverCount = 1;
    bool isobaric = false;
    WiringType wiring = WiringType::Series;
    double extraMassG = 0.0;
    double voltageV = 2.83;
    double rsOhm = 0.0;

    // Rear Box 1
    double vbRearL = 45.7;
    double qaRear = 100.0;
    double qlRear = 15.0;
    double fbRearHz = 27.7;
    bool lockFbRear = false;
    double ventRearLenCm = 27.3;
    double ventRearDiaCm = 7.0;
    double ventRearQp = 100.0;
    int ventRearCount = 1;
    double ventRearEndCorr = 0.85;

    // Front Box 2 (Bandpass / Double-tuned)
    double vbFrontL = 25.0;
    double qaFront = 100.0;
    double qlFront = 15.0;
    double fbFrontHz = 55.0;
    double ventFrontLenCm = 15.0;
    double ventFrontDiaCm = 7.0;
    double ventFrontQp = 100.0;
    int ventFrontCount = 1;
    double ventFrontEndCorr = 0.85;

    // Passive radiator
    double prVasL = 120.0;
    double prSdCm2 = 220.0;
    double prQms = 8.0;
    double prMmsG = 60.0;
    double prFsHz = 18.0;
    double prXmaxMm = 12.0;
    int prCount = 1;

    // Filter tab
    bool hpOn = false; QString hpType = "2nd order"; double hpHz = 20.0; double hpQ = 0.71;
    bool lpOn = false; QString lpType = "2nd order"; double lpHz = 1000.0; double lpQ = 0.71;
    bool peq1On = false; double peq1Db = 0.0; double peq1Hz = 50.0; double peq1Q = 1.0;
    bool ltOn = false; double ltFo = 50.0; double ltQo = 0.5; double ltFp = 30.0; double ltQp = 0.71;
};

struct EnclosureResult {
    bool valid = false;
    std::vector<double> splTotalDb;
    std::vector<double> splConeDb;
    std::vector<double> splPortDb;
    std::vector<double> splMaxDb;
    std::vector<double> phaseDeg;

    std::vector<double> zMagOhm;
    std::vector<double> zPhaseDeg;
    std::vector<double> epdrOhm;

    std::vector<double> powerRealW;
    std::vector<double> powerApparentVA;
    std::vector<double> excursionMm;
    std::vector<double> prExcursionMm;
    std::vector<double> ventVelocityMs;
    std::vector<double> gdMs;
    std::vector<double> filterDb;

    double f3Hz = 0.0, f6Hz = 0.0, f10Hz = 0.0;
    double zMinOhm = 0.0, zMaxOhm = 0.0;
    double maxExcMm = 0.0, maxVelMs = 0.0, maxGdMs = 0.0;
    double qtcClosed = 0.707;
    double fbCalcHz = 0.0;
};

class EnclosureSim {
public:
    static std::vector<TSDriver> builtinDrivers();
    static bool loadDriversFile(const QString& path, std::vector<TSDriver>& out);
    static void alignClosed(const TSDriver& d, EnclosureParams& p, double qtc);
    static void alignReflex(const TSDriver& d, EnclosureParams& p, const QString& alignType, double ql);
    static double computeVentLengthCm(double vbL, double fbHz, double diaCm, int count, double endCorr);
    static EnclosureResult simulate(const TSDriver& drv, EnclosureParams& p, const AppOptions& opts);
};

} // namespace vtx
