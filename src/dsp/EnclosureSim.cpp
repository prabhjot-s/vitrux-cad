#include "EnclosureSim.h"
#include "FilterMath.h"
#include "ResponseData.h"
#include <QFile>
#include <QTextStream>
#include <algorithm>
#include <cmath>

namespace vtx {

namespace {
constexpr double kRho0 = 1.204;      // kg/m^3 air density @ 20C
constexpr double kC0 = 344.0;        // m/s speed of sound
constexpr double kTwoPi = 2.0 * M_PI;
using cpx = std::complex<double>;
} // namespace

std::vector<TSDriver> EnclosureSim::builtinDrivers() {
    return {
        {false, "Seas", "L22RNX/P", "W", "Active", 8.0, 6.0, 23.0, 2.07, 0.38, 0.32, 2.01, 29.0, 1.65, 72.0, 220.0, 8.15, 110.0, 6.0, 0.0, 10.2, 0.9},
        {false, "Seas", "L22RN4X/P", "W", "Active", 8.0, 6.1, 21.0, 3.13, 0.29, 0.27, 1.76, 42.0, 1.37, 93.0, 220.0, 10.7, 125.0, 7.0, 0.0, 20.1, 1.5},
        {false, "Dayton Audio", "RSS315HF-4", "SW", "Active", 12.0, 3.2, 22.8, 4.39, 0.45, 0.41, 6.15, 188.6, 0.26, 86.2, 487.0, 16.5, 400.0, 14.0, 0.0, 14.5, 1.4},
        {false, "Scan-Speak", "18W/8531G00", "W", "Active", 7.0, 5.8, 28.0, 4.9, 0.39, 0.36, 0.63, 17.5, 1.84, 59.0, 150.0, 6.8, 70.0, 6.5, 0.0, 11.2, 0.4},
        {false, "Peerless", "XLS-10 830452", "SW", "Active", 10.0, 3.5, 18.8, 2.68, 0.20, 0.19, 5.7, 129.0, 0.56, 84.0, 324.0, 16.2, 300.0, 12.5, 0.0, 16.0, 2.1},
        {false, "Audax", "HM170Z18", "W", "Active", 6.5, 6.2, 39.0, 2.55, 0.41, 0.35, 1.35, 14.1, 1.18, 29.0, 132.0, 7.2, 70.0, 4.5, 0.0, 9.5, 0.5},
        {false, "SB Acoustics", "SB23NRXS45-8", "W", "Active", 8.0, 5.6, 25.5, 5.5, 0.39, 0.36, 1.07, 36.7, 1.06, 75.0, 224.0, 9.2, 90.0, 6.5, 0.0, 12.8, 0.7}
    };
}

bool EnclosureSim::loadDriversFile(const QString& path, std::vector<TSDriver>& out) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
    QTextStream ts(&f);
    std::vector<TSDriver> loaded;
    while (!ts.atEnd()) {
        QString line = ts.readLine().trimmed();
        if (line.isEmpty() || line.startsWith("Manufacturer")) continue;
        QStringList p = line.split('\t');
        if (p.size() < 18) continue;
        TSDriver d;
        d.manufacturer = p[0]; d.model = p[1]; d.type = p[2]; d.status = p[3];
        d.sizeIn = p[4].toDouble(); d.Re = std::max(0.1, p[5].toDouble());
        d.fs = std::max(5.0, p[6].toDouble()); d.Qms = std::max(0.1, p[7].toDouble());
        d.Qes = std::max(0.05, p[8].toDouble()); d.Qts = std::max(0.05, p[9].toDouble());
        d.Rms = p[10].toDouble(); d.Mms = std::max(0.5, p[11].toDouble());
        d.Cms = p[12].toDouble(); d.Vas = std::max(0.1, p[13].toDouble());
        d.Sd = std::max(1.0, p[14].toDouble()); d.BL = std::max(0.1, p[15].toDouble());
        d.Pmax = p[16].toDouble(); d.Xmax = std::max(0.5, p[17].toDouble());
        if (p.size() > 18) d.Beta = p[18].toDouble();
        if (p.size() > 19) d.Z1k = p[19].toDouble();
        loaded.push_back(d);
    }
    if (!loaded.empty()) out = std::move(loaded);
    return !out.empty();
}

void EnclosureSim::alignClosed(const TSDriver& d, EnclosureParams& p, double qtc) {
    double ratio = std::max(1.05, qtc / std::max(0.05, d.Qts));
    double nMult = p.driverCount * (p.isobaric ? 0.5 : 1.0);
    p.vbRearL = std::max(1.0, (d.Vas * nMult) / (ratio * ratio - 1.0));
}

void EnclosureSim::alignReflex(const TSDriver& d, EnclosureParams& p, const QString& alignType, double ql) {
    double qts = std::max(0.12, d.Qts);
    double nMult = p.driverCount * (p.isobaric ? 0.5 : 1.0);
    double vas = d.Vas * nMult;
    double alpha = 1.0, h = 1.0;

    if (alignType == "SBB4" || alignType == "BB4") {
        // Bullock SBB4 approximation
        alpha = 1.0 / (2.5 * qts * qts) - 1.0;
        h = 1.0;
    } else if (alignType == "SC4" || alignType == "C4") {
        alpha = 1.0 / (2.0 * qts * qts) - 0.8;
        h = std::pow(qts / 0.4, -0.5);
    } else if (alignType == "QC") {
        // Quasi-Chebyshev 0.5 dB
        alpha = 2.8 * std::pow(qts / 0.35, -1.6);
        h = std::pow(qts / 0.35, -0.65);
    } else {
        // QB3 / SQB3
        alpha = 1.4 * std::pow(0.4 / qts, 2.4);
        h = std::pow(0.4 / qts, 0.9);
    }
    alpha = std::clamp(alpha, 0.2, 8.0);
    h = std::clamp(h, 0.55, 2.0);
    p.vbRearL = std::max(1.0, vas / alpha);
    p.fbRearHz = std::clamp(d.fs * h, 10.0, 200.0);
    p.qlRear = ql;
    p.lockFbRear = false;
    p.ventRearLenCm = computeVentLengthCm(p.vbRearL, p.fbRearHz, p.ventRearDiaCm, p.ventRearCount, p.ventRearEndCorr);
}

double EnclosureSim::computeVentLengthCm(double vbL, double fbHz, double diaCm, int count, double endCorr) {
    double vbM3 = std::max(1e-4, vbL * 1e-3);
    double rM = std::max(0.005, diaCm * 0.005);
    double svM2 = count * M_PI * rM * rM;
    double w = kTwoPi * std::max(5.0, fbHz);
    double lEff = (kC0 * kC0 * svM2) / (w * w * vbM3);
    double lPhys = std::max(0.01, lEff - endCorr * 2.0 * rM);
    return lPhys * 100.0;
}

EnclosureResult EnclosureSim::simulate(const TSDriver& drv, EnclosureParams& p, const AppOptions& opts) {
    EnclosureResult res;
    const auto& g = FrequencyGrid::instance();
    const int nFreq = g.size();

    // Effective driver parameters for N drivers (with optional isobaric & extra mass)
    int nDrv = std::max(1, p.driverCount);
    double sdSingle = drv.Sd * 1e-4; // m^2
    double mmsSingle = (drv.Mms + p.extraMassG) * 1e-3; // kg
    double cmsSingle = (drv.Cms > 0) ? (drv.Cms * 1e-3) : (1.0 / (std::pow(kTwoPi * drv.fs, 2) * (drv.Mms * 1e-3)));
    double rmsSingle = (drv.Rms > 0) ? drv.Rms : (kTwoPi * drv.fs * (drv.Mms * 1e-3) / drv.Qms);
    double reSingle = drv.Re;
    double blSingle = drv.BL;
    double leSingle = (drv.Le > 0 ? drv.Le : (drv.Z1k > drv.Re ? std::sqrt(std::max(0.0, drv.Z1k * drv.Z1k - drv.Re * drv.Re)) / (kTwoPi * 1000.0) * 1000.0 : 0.5)) * 1e-3;

    // Isobaric pairs double moving mass and Re/BL depending on wiring, halve Vas
    double mmsTotal = mmsSingle * nDrv * (p.isobaric ? 2.0 : 1.0);
    double cmsTotal = cmsSingle / (nDrv * (p.isobaric ? 2.0 : 1.0));
    double rmsTotal = rmsSingle * nDrv * (p.isobaric ? 2.0 : 1.0);
    double sdTotal = sdSingle * nDrv; // Acoustically radiating front area

    // Electrical wiring scaling of Re, Le, BL
    double sFac = 1.0, pFac = 1.0;
    if (p.wiring == WiringType::Series) { sFac = nDrv; pFac = 1.0; }
    else if (p.wiring == WiringType::Parallel) { sFac = 1.0; pFac = nDrv; }
    else if (p.wiring == WiringType::TwoParTwo) { sFac = 2.0; pFac = std::max(1.0, nDrv / 2.0); }
    else { sFac = 3.0; pFac = std::max(1.0, nDrv / 3.0); }
    double elecMult = sFac / pFac;
    double reEff = reSingle * elecMult * (p.isobaric ? 2.0 : 1.0);
    double leEff = leSingle * elecMult * (p.isobaric ? 2.0 : 1.0);
    // Force factor for total cone: F = BL_eff * I_in, back-EMF = BL_eff * u_cone
    // Mechanical impedance transformed by BL^2: for N drivers total electrical Z_mot = (N * BL^2 / Z_mech_tot) * (sFac/pFac) -> BL_eff = BL * sqrt(N * elecMult * (isobaric?2:1))
    double blEff = blSingle * std::sqrt(nDrv * elecMult * (p.isobaric ? 2.0 : 1.0));

    // Mechanical equivalent of Driver
    // Acoustical-mechanical coupling: Force on diaphragm = BL_eff * I = (Z_m_drv + Sd^2 * Z_a_box) * u
    double vbRear = std::max(0.0005, p.vbRearL * 1e-3);
    double cabRear = vbRear / (kRho0 * kC0 * kC0); // Acoustic compliance m^5/N
    double svRear = std::max(1e-5, p.ventRearCount * M_PI * std::pow(p.ventRearDiaCm * 0.005, 2));
    double lenRearEff = p.ventRearLenCm * 0.01 + p.ventRearEndCorr * (p.ventRearDiaCm * 0.01);
    double mapPort = kRho0 * lenRearEff / svRear;
    if (p.lockFbRear) {
        p.ventRearLenCm = computeVentLengthCm(p.vbRearL, p.fbRearHz, p.ventRearDiaCm, p.ventRearCount, p.ventRearEndCorr);
        lenRearEff = p.ventRearLenCm * 0.01 + p.ventRearEndCorr * (p.ventRearDiaCm * 0.01);
        mapPort = kRho0 * lenRearEff / svRear;
    } else if (p.radiator == RadiatorType::BassReflex || p.radiator == RadiatorType::BandPass1 ||
               p.radiator == RadiatorType::BandPass2 || p.radiator == RadiatorType::BandPass3 ||
               p.radiator == RadiatorType::DoubleTunedReflex) {
        p.fbRearHz = 1.0 / (kTwoPi * std::sqrt(mapPort * cabRear));
    } else if (p.radiator == RadiatorType::Closed) {
        double cTot = 1.0 / (1.0 / cmsTotal + sdTotal * sdTotal / cabRear);
        double fsClosed = 1.0 / (kTwoPi * std::sqrt(mmsTotal * cTot));
        p.fbRearHz = fsClosed;
        res.qtcClosed = (1.0 / (kTwoPi * fsClosed * cTot)) * std::sqrt(mmsTotal * cTot) / (rmsTotal + blEff * blEff / reEff);
        // Exact Qtc = Qts * sqrt(1 + Vas/Vb)
        double vasTotal = drv.Vas * 1e-3 * nDrv * (p.isobaric ? 0.5 : 1.0);
        res.qtcClosed = drv.Qts * std::sqrt(1.0 + vasTotal / vbRear);
    } else {
        p.fbRearHz = drv.fs;
    }
    res.fbCalcHz = p.fbRearHz;

    // Passive radiator acoustic mass & compliance
    double sdPr = std::max(1e-4, p.prSdCm2 * 1e-4 * p.prCount);
    double mapPr = (p.prMmsG * 1e-3 * p.prCount) / (sdPr * sdPr);
    double capPr = (p.prVasL * 1e-3 * p.prCount) / (kRho0 * kC0 * kC0);
    double rapPr = (p.prFsHz > 0) ? (kTwoPi * p.prFsHz * mapPr / std::max(0.5, p.prQms)) : 0.1;

    // Optional Filter stage evaluation
    ComplexSpectrum filtH(nFreq, cpx(1.0, 0.0));
    auto mulFilter = [&](PartType pt, const QString& sh, double f, double q, double db = 0.0) {
        SchematicPart sp; sp.type = pt; sp.shape = sh; sp.order = 2;
        sp.params = {{"f", f, "Hz", 5, 40000, false, ""}, {"Q", q, "", 0.1, 10, false, ""}, {"A", db, "dB", -30, 30, false, ""}};
        auto h = FilterMath::evaluatePartTransfer(sp, opts);
        for (int i = 0; i < nFreq; ++i) filtH[i] *= h[i];
    };
    if (p.hpOn) mulFilter(PartType::ActiveHighPass, p.hpType, p.hpHz, p.hpQ);
    if (p.lpOn) mulFilter(PartType::ActiveLowPass, p.lpType, p.lpHz, p.lpQ);
    if (p.peq1On) mulFilter(PartType::ActivePeakNotch, "Parametric EQ", p.peq1Hz, p.peq1Q, p.peq1Db);
    if (p.ltOn) {
        SchematicPart sp; sp.type = PartType::ActiveLinkwitzTransform;
        sp.params = {{"fo", p.ltFo, "Hz", 5, 1000, false, ""}, {"Qo", p.ltQo, "", 0.1, 10, false, ""},
                     {"fp", p.ltFp, "Hz", 5, 1000, false, ""}, {"Qp", p.ltQp, "", 0.1, 10, false, ""}};
        auto h = FilterMath::evaluatePartTransfer(sp, opts);
        for (int i = 0; i < nFreq; ++i) filtH[i] *= h[i];
    }

    res.splTotalDb.resize(nFreq);
    res.splConeDb.resize(nFreq);
    res.splPortDb.resize(nFreq);
    res.splMaxDb.resize(nFreq);
    res.phaseDeg.resize(nFreq);
    res.zMagOhm.resize(nFreq);
    res.zPhaseDeg.resize(nFreq);
    res.epdrOhm.resize(nFreq);
    res.powerRealW.resize(nFreq);
    res.powerApparentVA.resize(nFreq);
    res.excursionMm.resize(nFreq);
    res.prExcursionMm.resize(nFreq);
    res.ventVelocityMs.resize(nFreq);
    res.filterDb.resize(nFreq);

    ComplexSpectrum splComplex(nFreq);
    double rMeas = 1.0; // 1 meter half-space reference: p = j * w * rho0 * Q / (2 * pi * r)
    double pRef = 20e-6;

    for (int i = 0; i < nFreq; ++i) {
        double f = g.freq(i);
        double w = kTwoPi * f;
        cpx jw(0.0, w);

        // Acoustic impedance loading back of cone Z_ab (in acoustic Ohms = Pa*s/m^3)
        cpx Zbox(0.0, 0.0);
        double wLeak = (p.fbRearHz > 5.0) ? (kTwoPi * p.fbRearHz) : w;
        cpx Yleak((wLeak * cabRear) / std::max(1.0, p.qlRear), 0.0);
        double ra = 1.0 / (std::max(1.0, p.qaRear) * w * cabRear);
        cpx Zcab = cpx(ra, -1.0 / (w * cabRear));
        double rapPort = (1.0 / std::max(1.0, p.ventRearQp)) * w * mapPort;
        cpx Zport = cpx(rapPort, w * mapPort);
        cpx Zpr = cpx(rapPr, w * mapPr - 1.0 / (w * capPr));

        if (p.radiator == RadiatorType::InfiniteBaffle) {
            Zbox = cpx(0.0, 0.0);
        } else if (p.radiator == RadiatorType::Closed) {
            Zbox = 1.0 / (1.0 / Zcab + Yleak);
        } else if (p.radiator == RadiatorType::BassReflex || p.radiator == RadiatorType::BandPass1 ||
                   p.radiator == RadiatorType::BandPass2 || p.radiator == RadiatorType::BandPass3) {
            cpx Yp = 1.0 / Zport + Yleak;
            Zbox = 1.0 / (1.0 / Zcab + Yp);
        } else if (p.radiator == RadiatorType::PassiveRadiator || p.radiator == RadiatorType::BandPass1P) {
            cpx Ypr = 1.0 / Zpr + Yleak;
            Zbox = 1.0 / (1.0 / Zcab + Ypr);
        } else if (p.radiator == RadiatorType::DoubleTunedReflex) {
            cpx Yp1 = 1.0 / Zport + Yleak;
            double cab2 = std::max(1e-4, p.vbFrontL * 1e-3) / (kRho0 * kC0 * kC0);
            cpx Zcab2(0.0, -1.0 / (w * cab2));
            Zbox = 1.0 / (1.0 / (Zcab + Zcab2) + Yp1);
        }

        // Front chamber impedance for Band-pass enclosures
        cpx Zfront(0.0, 0.0);
        cpx ZportFront(1e9, 0.0);
        if (p.radiator == RadiatorType::BandPass1 || p.radiator == RadiatorType::BandPass1P ||
            p.radiator == RadiatorType::BandPass2 || p.radiator == RadiatorType::BandPass3) {
            double vbF = std::max(0.0005, p.vbFrontL * 1e-3);
            double cabF = vbF / (kRho0 * kC0 * kC0);
            double svF = std::max(1e-5, p.ventFrontCount * M_PI * std::pow(p.ventFrontDiaCm * 0.005, 2));
            double lenF = p.ventFrontLenCm * 0.01 + p.ventFrontEndCorr * (p.ventFrontDiaCm * 0.01);
            double mapF = kRho0 * lenF / svF;
            ZportFront = cpx((1.0 / std::max(1.0, p.ventFrontQp)) * w * mapF, w * mapF);
            cpx ZcabF(1.0 / (std::max(1.0, p.qaFront) * w * cabF), -1.0 / (w * cabF));
            Zfront = 1.0 / (1.0 / ZcabF + 1.0 / ZportFront);
        }

        // Total mechanical impedance seen by driver
        cpx ZmDrv = cpx(rmsTotal, w * mmsTotal - 1.0 / (w * cmsTotal));
        cpx ZmTotal = ZmDrv + sdTotal * sdTotal * (Zbox + Zfront);

        // Electrical impedance Z_e = Re + jw*Le + BL^2 / ZmTotal
        cpx Ze = cpx(reEff, w * leEff) + (blEff * blEff) / ZmTotal;
        res.zMagOhm[i] = std::abs(Ze);
        res.zPhaseDeg[i] = std::arg(Ze) * 180.0 / M_PI;
        double phiZ = std::abs(std::arg(Ze));
        res.epdrOhm[i] = res.zMagOhm[i] / (1.0 + 0.45 * std::sin(phiZ));

        // Drive voltage after filter & Rs
        cpx Ug = p.voltageV * filtH[i];
        res.filterDb[i] = 20.0 * std::log10(std::max(1e-12, std::abs(filtH[i])));
        cpx I = Ug / (Ze + p.rsOhm);
        cpx S_app = Ug * std::conj(I);
        res.powerApparentVA[i] = std::abs(S_app);
        res.powerRealW[i] = std::max(0.0, S_app.real());

        // Cone velocity u_d and volume velocity Q_d = Sd * u_d
        cpx uDrv = (blEff * I) / ZmTotal;
        cpx Qd = sdTotal * uDrv;

        // Port / PR volume velocity Q_p = (Qd * Zbox) / Zport
        cpx Qp(0.0, 0.0);
        if (p.radiator == RadiatorType::BassReflex || p.radiator == RadiatorType::DoubleTunedReflex) {
            Qp = -(Qd * Zbox) / Zport; // In phase above Fb, opposite sign in internal convention -> total Q = Qd - Qp!
        } else if (p.radiator == RadiatorType::PassiveRadiator) {
            Qp = -(Qd * Zbox) / Zpr;
        } else if (p.radiator == RadiatorType::BandPass1 || p.radiator == RadiatorType::BandPass1P) {
            cpx Qf = (Qd * Zfront) / ZportFront;
            Qd = cpx(0.0, 0.0);
            Qp = Qf;
        } else if (p.radiator == RadiatorType::BandPass2 || p.radiator == RadiatorType::BandPass3) {
            cpx Qf = (Qd * Zfront) / ZportFront;
            cpx Qr = -(Qd * Zbox) / Zport;
            Qd = Qr;
            Qp = Qf;
        }

        // Half-space (2pi) pressure at 1m: p = j * w * rho0 * Q / (2 * pi * r)
        cpx pCone = jw * kRho0 * Qd / (kTwoPi * rMeas);
        cpx pPort = jw * kRho0 * Qp / (kTwoPi * rMeas);
        cpx pTot = pCone + pPort;
        splComplex[i] = pTot / pRef;

        res.splConeDb[i] = 20.0 * std::log10(std::max(1e-12, std::abs(pCone) / pRef));
        res.splPortDb[i] = 20.0 * std::log10(std::max(1e-12, std::abs(pPort) / pRef));
        res.splTotalDb[i] = 20.0 * std::log10(std::max(1e-12, std::abs(pTot) / pRef));
        res.phaseDeg[i] = std::arg(pTot) * 180.0 / M_PI;

        double xPeakMm = (std::abs(uDrv) * std::sqrt(2.0) / w) * 1000.0;
        res.excursionMm[i] = xPeakMm;
        res.prExcursionMm[i] = (p.radiator == RadiatorType::PassiveRadiator || p.radiator == RadiatorType::BandPass1P)
                                   ? ((std::abs(Qp) / sdPr * std::sqrt(2.0) / w) * 1000.0)
                                   : 0.0;
        res.ventVelocityMs[i] = (std::abs(Qp) / svRear) * std::sqrt(2.0);

        // Max SPL limited by Pmax and Xmax
        double scaleP = std::sqrt(std::max(0.1, drv.Pmax * nDrv) / std::max(1e-6, res.powerRealW[i]));
        double scaleX = drv.Xmax / std::max(1e-6, xPeakMm);
        double maxScale = std::min(scaleP, scaleX);
        res.splMaxDb[i] = res.splTotalDb[i] + 20.0 * std::log10(std::max(1e-3, maxScale));
    }

    res.gdMs = ResponseData::computeGroupDelayMs(splComplex);

    // Statistics
    int iRef = g.nearestIndex(200.0);
    double refSpl = res.splTotalDb[iRef];
    for (int i = iRef; i >= 0; --i) {
        if (res.f3Hz == 0.0 && res.splTotalDb[i] < refSpl - 3.0) res.f3Hz = g.freq(i);
        if (res.f6Hz == 0.0 && res.splTotalDb[i] < refSpl - 6.0) res.f6Hz = g.freq(i);
        if (res.f10Hz == 0.0 && res.splTotalDb[i] < refSpl - 10.0) res.f10Hz = g.freq(i);
    }
    res.zMinOhm = *std::min_element(res.zMagOhm.begin(), res.zMagOhm.end());
    res.zMaxOhm = *std::max_element(res.zMagOhm.begin(), res.zMagOhm.end());
    res.maxExcMm = *std::max_element(res.excursionMm.begin(), res.excursionMm.end());
    res.maxVelMs = *std::max_element(res.ventVelocityMs.begin(), res.ventVelocityMs.end());
    res.maxGdMs = *std::max_element(res.gdMs.begin(), res.gdMs.end());
    res.valid = true;
    return res;
}

} // namespace vtx
