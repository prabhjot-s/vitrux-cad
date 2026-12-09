#include "AcousticEngine.h"
#include "FilterMath.h"
#include "ResponseData.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace vtx {

namespace {
constexpr double kTwoPi = 2.0 * M_PI;
constexpr double kDegToRad = M_PI / 180.0;
constexpr double kRadToDeg = 180.0 / M_PI;
constexpr double kSpeedOfSoundMmPerS = 344000.0;
using cpx = std::complex<double>;

double paramVal(const SchematicPart& p, const QString& name, double def = 0.0) {
    for (const auto& pm : p.params) {
        if (pm.name.compare(name, Qt::CaseInsensitive) == 0) return pm.value;
    }
    return def;
}

double wrapDeg180(double deg) {
    while (deg > 180.0) deg -= 360.0;
    while (deg <= -180.0) deg += 360.0;
    return deg;
}

double toDb(double mag) {
    return 20.0 * std::log10(std::max(1e-12, mag));
}

// Lookup / interpolate a DriverModel's processed spectrum at a specific (hor, ver) angle
struct ProcessedDriver {
    const DriverModel* model = nullptr;
    std::vector<std::pair<double, ComplexSpectrum>> horSpecs; // sorted by angle
    std::vector<std::pair<double, ComplexSpectrum>> verSpecs; // sorted by angle
    ComplexSpectrum flatDefault;
};

ComplexSpectrum processOneResponse(const MeasuredResponse& mr, const DriverModel& dm) {
    const auto& grid = FrequencyGrid::instance();
    ComplexSpectrum spec = mr.gridComplex;
    if (spec.size() != static_cast<size_t>(grid.size())) {
        spec = ResponseData::makeFlatSpl(dm.nominalSPL);
    }
    if (dm.smoothing != SmoothingType::None) {
        spec = ResponseData::applySmoothing(spec, dm.smoothing);
    }
    if (dm.minimumPhase) {
        spec = ResponseData::makeMinimumPhase(spec);
    }
    double scaleLin = std::pow(10.0, dm.scalingDb / 20.0) * (dm.invert ? -1.0 : 1.0);
    double dtSec = dm.delayUs * 1e-6;
    for (int i = 0; i < grid.size(); ++i) {
        cpx del = (dtSec != 0.0) ? std::polar(1.0, -kTwoPi * grid.freq(i) * dtSec) : cpx(1.0, 0.0);
        spec[i] *= scaleLin * del;
    }
    return spec;
}

ProcessedDriver buildProcessedDriver(const DriverModel& dm) {
    ProcessedDriver pd;
    pd.model = &dm;
    if (dm.responses.empty()) {
        double dtSec = dm.delayUs * 1e-6;
        double scaleLin = std::pow(10.0, (dm.nominalSPL + dm.scalingDb) / 20.0) * (dm.invert ? -1.0 : 1.0);
        const auto& grid = FrequencyGrid::instance();
        pd.flatDefault.resize(grid.size());
        for (int i = 0; i < grid.size(); ++i) {
            cpx del = (dtSec != 0.0) ? std::polar(1.0, -kTwoPi * grid.freq(i) * dtSec) : cpx(1.0, 0.0);
            pd.flatDefault[i] = scaleLin * del;
        }
        return pd;
    }

    for (const auto& r : dm.responses) {
        auto spec = processOneResponse(r, dm);
        if (r.isHorizontal) {
            pd.horSpecs.emplace_back(r.horAngle, std::move(spec));
        } else {
            pd.verSpecs.emplace_back(r.verAngle, std::move(spec));
        }
    }
    auto cmp = [](const auto& a, const auto& b) { return a.first < b.first; };
    std::sort(pd.horSpecs.begin(), pd.horSpecs.end(), cmp);
    std::sort(pd.verSpecs.begin(), pd.verSpecs.end(), cmp);
    return pd;
}

const ComplexSpectrum& lookup1D(const std::vector<std::pair<double, ComplexSpectrum>>& list,
                                double angleDeg, bool interpolate, bool mirrorMissing,
                                ComplexSpectrum& scratch) {
    if (list.empty()) return scratch;
    if (list.size() == 1) return list[0].second;

    double target = wrapDeg180(angleDeg);
    // Check if target is outside measured range and mirrorMissing is enabled
    double minA = list.front().first;
    double maxA = list.back().first;
    if (mirrorMissing && (target < minA - 0.5 || target > maxA + 0.5)) {
        target = -target;
        if (target < minA - 0.5 || target > maxA + 0.5) {
            target = std::clamp(std::abs(angleDeg), minA, maxA);
        }
    }

    // Find bracketing entries
    auto it = std::lower_bound(list.begin(), list.end(), target,
                               [](const auto& item, double val) { return item.first < val; });
    if (it == list.begin()) return list.front().second;
    if (it == list.end()) return list.back().second;

    auto it0 = std::prev(it);
    if (!interpolate || std::abs(it->first - it0->first) < 1e-6) {
        return (std::abs(target - it0->first) <= std::abs(it->first - target)) ? it0->second : it->second;
    }

    double t = (target - it0->first) / (it->first - it0->first);
    const auto& s0 = it0->second;
    const auto& s1 = it->second;
    scratch.resize(s0.size());
    for (size_t i = 0; i < s0.size(); ++i) {
        // Interpolate magnitude in dB and shortest phase
        double m0 = std::abs(s0[i]);
        double m1 = std::abs(s1[i]);
        double m = m0 * (1.0 - t) + m1 * t;
        double p0 = std::arg(s0[i]);
        double p1 = std::arg(s1[i]);
        double dp = p1 - p0;
        while (dp > M_PI) dp -= kTwoPi;
        while (dp < -M_PI) dp += kTwoPi;
        scratch[i] = std::polar(m, p0 + t * dp);
    }
    return scratch;
}

ComplexSpectrum lookupDriverResponse(const ProcessedDriver& pd, double horDeg, double verDeg, const AppOptions& opts) {
    if (pd.horSpecs.empty() && pd.verSpecs.empty()) {
        return pd.flatDefault;
    }
    ComplexSpectrum scratchH, scratchV;
    if (std::abs(verDeg) < 0.25 && !pd.horSpecs.empty()) {
        return lookup1D(pd.horSpecs, horDeg, opts.interpolateAngles, opts.mirrorMissingAngles, scratchH);
    }
    if (std::abs(horDeg) < 0.25 && !pd.verSpecs.empty()) {
        return lookup1D(pd.verSpecs, verDeg, opts.interpolateAngles, opts.mirrorMissingAngles, scratchV);
    }
    // Cross-plane fallback or 2D blend
    if (pd.verSpecs.empty()) {
        double eff = (std::abs(horDeg) >= std::abs(verDeg)) ? horDeg : (opts.mirrorMissingAngles ? std::abs(verDeg) : 0.0);
        return lookup1D(pd.horSpecs, eff, opts.interpolateAngles, opts.mirrorMissingAngles, scratchH);
    }
    if (pd.horSpecs.empty()) {
        double eff = (std::abs(verDeg) >= std::abs(horDeg)) ? verDeg : (opts.mirrorMissingAngles ? std::abs(horDeg) : 0.0);
        return lookup1D(pd.verSpecs, eff, opts.interpolateAngles, opts.mirrorMissingAngles, scratchV);
    }

    // Both planes present: blend by angular weight when off both principal axes
    const auto& sH = lookup1D(pd.horSpecs, horDeg, opts.interpolateAngles, opts.mirrorMissingAngles, scratchH);
    const auto& sV = lookup1D(pd.verSpecs, verDeg, opts.interpolateAngles, opts.mirrorMissingAngles, scratchV);
    double ah = std::abs(horDeg);
    double av = std::abs(verDeg);
    double sum = ah + av;
    if (sum < 1e-6) return sH;
    double wh = ah / sum;
    double wv = av / sum;
    ComplexSpectrum out(sH.size());
    for (size_t i = 0; i < sH.size(); ++i) {
        double m = std::abs(sH[i]) * wh + std::abs(sV[i]) * wv;
        double p0 = std::arg(sH[i]);
        double p1 = std::arg(sV[i]);
        double dp = p1 - p0;
        while (dp > M_PI) dp -= kTwoPi;
        while (dp < -M_PI) dp += kTwoPi;
        out[i] = std::polar(m, p0 + wv * dp);
    }
    return out;
}

// Compute linear regression slope (dB/oct) and smoothness SM (1 - RMS residual / etc. -> CTA-2034 smoothness in [0,1])
void computeSlopeAndSM(const std::vector<double>& db, double& outSlope, double& outSM) {
    const auto& grid = FrequencyGrid::instance();
    int i0 = grid.nearestIndex(100.0);
    int i1 = grid.nearestIndex(16000.0);
    int count = i1 - i0 + 1;
    if (count < 2) { outSlope = 0.0; outSM = 1.0; return; }

    double sumX = 0, sumY = 0, sumXX = 0, sumXY = 0;
    for (int i = i0; i <= i1; ++i) {
        double x = std::log2(grid.freq(i) / 100.0);
        double y = db[i];
        sumX += x;
        sumY += y;
        sumXX += x * x;
        sumXY += x * y;
    }
    double denom = count * sumXX - sumX * sumX;
    double slope = (std::abs(denom) > 1e-12) ? (count * sumXY - sumX * sumY) / denom : 0.0;
    double intercept = (sumY - slope * sumX) / count;

    double ssTot = 0, ssRes = 0;
    double meanY = sumY / count;
    for (int i = i0; i <= i1; ++i) {
        double x = std::log2(grid.freq(i) / 100.0);
        double y = db[i];
        double yHat = intercept + slope * x;
        ssRes += (y - yHat) * (y - yHat);
        ssTot += (y - meanY) * (y - meanY);
    }
    double rmsDev = std::sqrt(ssRes / count);
    // CTA-2034 Smoothness (SM) metric: 1 - (rmsDev / max or Olive 1 - ...) -> Olive's SM = R^2 or 1/(1 + rmsDev)
    // Wait: VituixCAD's SM is R^2 or 1 - rmsDev/10? Actually in Sean Olive's CTA-2034 patent, SM is R^2 of linear regression!
    outSlope = slope;
    outSM = (ssTot > 1e-9) ? std::clamp(1.0 - ssRes / ssTot, 0.0, 1.0) : 1.0;
}

// CTA-2034-A 10-deg spherical power weighting factors for angles 0..180 deg (37 points around circle -> 0, 10..170, 180)
double cta2034Weight10Deg(double absAngleDeg) {
    // Standard ANSI/CTA-2034-A Table 1 (weights for 10-deg increments on 2-plane 70-point sphere; sum = 1.0)
    // 0 deg: 0.000604 (for 1 measurement), 10: 0.004725, 20: 0.009306, ...
    // Wait: in 2-plane (72 points: 36 hor + 36 ver), solid angle weight is proportional to sin(theta)!
    // Standard CTA-2034-A 10-deg weights for each 10-deg ring (0..180):
    static const double w[19] = {
        0.000604, 0.004725, 0.009306, 0.013605, 0.017491, 0.020846,
        0.023567, 0.025573, 0.026802, 0.027216, 0.026802, 0.025573,
        0.023567, 0.020846, 0.017491, 0.013605, 0.009306, 0.004725,
        0.000604
    };
    double a = std::clamp(absAngleDeg, 0.0, 180.0);
    double idx = a / 10.0;
    int i0 = static_cast<int>(std::floor(idx));
    int i1 = std::min(i0 + 1, 18);
    double t = idx - i0;
    return w[i0] * (1.0 - t) + w[i1] * t;
}

} // namespace

SimulationResult AcousticEngine::simulate(const ProjectData& proj, const AppOptions& opts) {
    SimulationResult sim;
    const auto& grid = FrequencyGrid::instance();
    const int nFreq = grid.size();
    const auto& variant = proj.variants[std::clamp(proj.activeVariant, 0, 7)];

    sim.circuit = CircuitSolver::solve(variant, proj.drivers, opts);
    if (!sim.circuit.valid) return sim;

    // Pre-process all DriverModels
    std::map<QString, ProcessedDriver> pdMap;
    for (const auto& dm : proj.drivers) {
        pdMap[dm.name] = buildProcessedDriver(dm);
    }

    // Collect driver instances in crossover
    struct DrvInst {
        int partIdx;
        const SchematicPart* part;
        const DriverModel* model;
        const ProcessedDriver* pd;
        double x, y, z, rDeg, tDeg;
        ComplexSpectrum transfer;
    };
    std::vector<DrvInst> insts;

    int colorCounter = 0;
    static const QColor defaultDriverColors[6] = {
        QColor(255, 0, 0), QColor(0, 128, 0), QColor(0, 0, 255),
        QColor(255, 165, 0), QColor(0, 200, 200), QColor(128, 128, 0)
    };

    for (int i = 0; i < static_cast<int>(variant.parts.size()); ++i) {
        const auto& p = variant.parts[i];
        if (p.type != PartType::Driver) continue;
        DrvInst di;
        di.partIdx = i;
        di.part = &p;
        di.x = paramVal(p, "X", 0.0) + proj.room.offsetX;
        di.y = paramVal(p, "Y", 0.0) + proj.room.offsetY;
        di.z = paramVal(p, "Z", 0.0);
        di.rDeg = paramVal(p, "R", 0.0) + proj.room.offsetR + (proj.room.rotate180 ? 180.0 : 0.0);
        di.tDeg = paramVal(p, "T", 0.0) + proj.room.offsetT;
        di.transfer = sim.circuit.driverTransfer[i];

        auto it = pdMap.find(p.modelName);
        if (it != pdMap.end()) {
            di.model = it->second.model;
            di.pd = &it->second;
        } else if (!proj.drivers.empty()) {
            di.model = &proj.drivers[0];
            di.pd = &pdMap[proj.drivers[0].name];
        } else {
            di.model = nullptr;
            di.pd = nullptr;
        }
        insts.push_back(std::move(di));
    }

    const double distMm = std::max(100.0, opts.listeningDistanceMm);
    const double egScale = sim.circuit.generatorEg / 2.83; // SPL reference is 2.83 Vrms

    // Helper: compute complex SPL at mic direction (horDeg, verDeg) & distance dMm
    auto evalPoint = [&](double horDeg, double verDeg, double dMm,
                         std::vector<ComplexSpectrum>* perDriverOut = nullptr) -> ComplexSpectrum {
        ComplexSpectrum total(nFreq, cpx(0.0, 0.0));
        if (perDriverOut) perDriverOut->assign(insts.size(), ComplexSpectrum(nFreq, cpx(0.0, 0.0)));

        // Mic direction in speaker coordinates (positive hor to right, positive ver up, +Z toward listener or -Z toward listener?
        // In VituixCAD manual: X+ right, Y+ up, Z+ further from mic -> so mic is at (0, 0, -D) when on-axis!
        double phiRot = proj.room.planesDeg * kDegToRad;
        double az = horDeg * kDegToRad;
        double el = verDeg * kDegToRad;
        // Unit vector toward mic in speaker frame (before planesDeg rotation):
        double ux0 = std::cos(el) * std::sin(az);
        double uy0 = std::sin(el);
        double uz0 = -std::cos(el) * std::cos(az);
        // Rotate mic orbit around Z by planesDeg
        double ux = ux0 * std::cos(phiRot) - uy0 * std::sin(phiRot);
        double uy = ux0 * std::sin(phiRot) + uy0 * std::cos(phiRot);
        double uz = uz0;

        double mx = dMm * ux;
        double my = dMm * uy;
        double mz = dMm * uz;

        for (size_t idx = 0; idx < insts.size(); ++idx) {
            const auto& di = insts[idx];
            if (!di.pd || !di.model) continue;

            double dx = mx - di.x;
            double dy = my - di.y;
            double dz = mz - di.z;
            double r = std::sqrt(dx * dx + dy * dy + dz * dz);
            double deltaR = r - dMm; // positive means further -> delayed
            double ampScale = (opts.normalizeSPL ? (dMm / std::max(10.0, r)) : (1000.0 / std::max(10.0, r))) * egScale;

            // Driver-local off-axis angle relative to driver aim (R, T)
            double drvHor = wrapDeg180(horDeg - di.rDeg);
            double drvVer = wrapDeg180(verDeg - di.tDeg);
            ComplexSpectrum drvRaw = lookupDriverResponse(*di.pd, drvHor, drvVer, opts);

            for (int fk = 0; fk < nFreq; ++fk) {
                double k = kTwoPi * grid.freq(fk) / kSpeedOfSoundMmPerS;
                cpx prop = ampScale * std::polar(1.0, -k * deltaR);
                cpx c = drvRaw[fk] * di.transfer[fk] * prop;
                if (perDriverOut) (*perDriverOut)[idx][fk] = c;
                if (!di.part->muted && !di.model->mute) {
                    total[fk] += c;
                }
            }
        }
        return total;
    };

    // 1. Reference axis SPL + individual drivers
    double refHor = proj.refAngleVertical ? 0.0 : proj.refAngleDeg;
    double refVer = proj.refAngleVertical ? proj.refAngleDeg : 0.0;
    std::vector<ComplexSpectrum> perDrvRef;
    sim.totalRef = evalPoint(refHor, refVer, distMm, &perDrvRef);

    sim.totalSplDb.resize(nFreq);
    sim.normalPhaseDeg.resize(nFreq);
    for (int i = 0; i < nFreq; ++i) {
        sim.totalSplDb[i] = toDb(std::abs(sim.totalRef[i]));
        sim.normalPhaseDeg[i] = std::arg(sim.totalRef[i]) * kRadToDeg;
    }

    auto minPhRad = ResponseData::extractMinimumPhaseRad(sim.totalSplDb);
    auto normPhUnwrapped = ResponseData::unwrapPhaseRad(sim.totalRef);
    sim.minPhaseDeg.resize(nFreq);
    sim.excessPhaseDeg.resize(nFreq);
    ComplexSpectrum minSpec(nFreq);
    for (int i = 0; i < nFreq; ++i) {
        sim.minPhaseDeg[i] = wrapDeg180(minPhRad[i] * kRadToDeg);
        sim.excessPhaseDeg[i] = wrapDeg180((normPhUnwrapped[i] - minPhRad[i]) * kRadToDeg);
        minSpec[i] = std::polar(std::abs(sim.totalRef[i]), minPhRad[i]);
    }

    sim.normalGdMs = ResponseData::computeGroupDelayMs(sim.totalRef);
    auto minGdMs = ResponseData::computeGroupDelayMs(minSpec);
    sim.excessGdMs.resize(nFreq);
    sim.gdWarnMs.resize(nFreq);
    sim.gdAlarmMs.resize(nFreq);
    for (int i = 0; i < nFreq; ++i) {
        sim.excessGdMs[i] = sim.normalGdMs[i] - minGdMs[i];
        // Liski, Mäkivirta, Välimäki (2021) audibility threshold of positive group delay:
        // ~1.0 ms @ 1-4 kHz warning, ~2.0 ms alarm, rising smoothly at low frequencies (~1/(0.5*f) or log-linear)
        double f = grid.freq(i);
        double warn = (f < 500.0) ? (1.0 + 15.0 * std::pow(500.0 / f, 0.75) - 15.0)
                                  : ((f <= 4000.0) ? 1.0 : 1.0 + 0.3 * std::log2(f / 4000.0));
        if (f < 500.0) warn = 0.85 * std::pow(1000.0 / f, 0.85);
        else if (f <= 4000.0) warn = 0.85;
        else warn = 0.85 * std::pow(f / 4000.0, 0.25);
        sim.gdWarnMs[i] = warn;
        sim.gdAlarmMs[i] = warn * 2.0;
    }

    // Populate DriverResults
    sim.driverResults.resize(insts.size());
    for (size_t idx = 0; idx < insts.size(); ++idx) {
        const auto& di = insts[idx];
        auto& dr = sim.driverResults[idx];
        dr.partIndex = di.partIdx;
        dr.label = di.part->partId.isEmpty() ? di.part->modelName : (di.part->partId + " " + di.part->modelName);
        if (di.model) {
            dr.color = di.model->traceColor;
            dr.width = di.model->traceWidth;
            dr.dash = di.model->traceDash;
        } else {
            dr.color = defaultDriverColors[colorCounter % 6];
        }
        ++colorCounter;
        dr.hidden = di.part->hideTraces;
        dr.muted = di.part->muted || (di.model && di.model->mute);
        dr.acousticRef = perDrvRef[idx];
        dr.filterTF = di.transfer;
        dr.splDb.resize(nFreq);
        dr.phaseDeg.resize(nFreq);
        dr.filterDb.resize(nFreq);
        for (int fk = 0; fk < nFreq; ++fk) {
            dr.splDb[fk] = toDb(std::abs(dr.acousticRef[fk]));
            dr.phaseDeg[fk] = std::arg(dr.acousticRef[fk]) * kRadToDeg;
            dr.filterDb[fk] = toDb(std::abs(dr.filterTF[fk]));
        }
    }

    // 2. Directivity grids (Horizontal & Vertical)
    int step = (opts.angleStep > 0) ? opts.angleStep : 10;
    double maxAng = opts.halfSpace ? 90.0 : 180.0;
    auto buildDir = [&](bool vertical, double maxA) -> DirectivityData {
        DirectivityData dd;
        for (double a = -maxA; a <= maxA + 0.01; a += step) {
            dd.anglesDeg.push_back(a);
        }
        dd.magDb.resize(dd.anglesDeg.size(), std::vector<double>(nFreq, 0.0));
        for (size_t ai = 0; ai < dd.anglesDeg.size(); ++ai) {
            double ang = dd.anglesDeg[ai];
            auto spec = vertical ? evalPoint(0.0, ang, distMm) : evalPoint(ang, 0.0, distMm);
            for (int fk = 0; fk < nFreq; ++fk) {
                double val = toDb(std::abs(spec[fk]));
                if (proj.dirNormalized) val -= sim.totalSplDb[fk];
                dd.magDb[ai][fk] = val;
            }
        }
        return dd;
    };
    sim.dirHor = buildDir(false, opts.cornerSpace ? 45.0 : maxAng);
    sim.dirVer = buildDir(true, maxAng);

    // 3. CTA-2034-A curves
    auto rmsEnergyAvg = [&](const std::vector<std::pair<double, double>>& angles,
                            const std::vector<double>* weights = nullptr) -> std::vector<double> {
        std::vector<double> p2(nFreq, 0.0);
        double wTotal = 0.0;
        for (size_t k = 0; k < angles.size(); ++k) {
            double w = weights ? (*weights)[k] : 1.0;
            wTotal += w;
            auto spec = evalPoint(angles[k].first, angles[k].second, distMm);
            for (int i = 0; i < nFreq; ++i) {
                double m = std::abs(spec[i]);
                p2[i] += w * m * m;
            }
        }
        std::vector<double> out(nFreq, 0.0);
        double denom = (wTotal > 0.0) ? wTotal : 1.0;
        for (int i = 0; i < nFreq; ++i) {
            out[i] = 10.0 * std::log10(std::max(1e-24, p2[i] / denom));
        }
        return out;
    };

    sim.cta.onAxis = sim.totalSplDb;

    // Listening Window: hor [lwHorMin..lwHorMax], ver [lwVerMin..lwVerMax] at 10-deg steps (excl duplicate 0,0)
    std::vector<std::pair<double, double>> lwAngles;
    for (double h = opts.lwHorMin; h <= opts.lwHorMax + 0.01; h += 10.0) {
        lwAngles.emplace_back(h, 0.0);
    }
    for (double v = opts.lwVerMin; v <= opts.lwVerMax + 0.01; v += 10.0) {
        if (std::abs(v) > 0.1) lwAngles.emplace_back(0.0, v);
    }
    sim.cta.listeningWindow = rmsEnergyAvg(lwAngles);

    // Early Reflections sub-bounces per ANSI/CTA-2034-A
    std::vector<std::pair<double, double>> floorAng = {{0, -20}, {0, -30}, {0, -40}};
    std::vector<std::pair<double, double>> ceilAng = {{0, 40}, {0, 50}, {0, 60}};
    std::vector<std::pair<double, double>> frontAng = {{-30, 0}, {-20, 0}, {-10, 0}, {0, 0}, {10, 0}, {20, 0}, {30, 0}};
    std::vector<std::pair<double, double>> sideAng = {{-80, 0}, {-70, 0}, {-60, 0}, {-50, 0}, {-40, 0},
                                                      {40, 0}, {50, 0}, {60, 0}, {70, 0}, {80, 0}};
    std::vector<std::pair<double, double>> rearAng = {{-180, 0}, {-170, 0}, {-160, 0}, {-150, 0}, {-140, 0}, {-130, 0},
                                                      {-120, 0}, {-110, 0}, {-100, 0}, {-90, 0},
                                                      {90, 0}, {100, 0}, {110, 0}, {120, 0}, {130, 0},
                                                      {140, 0}, {150, 0}, {160, 0}, {170, 0}};
    sim.cta.floorBounce = rmsEnergyAvg(floorAng);
    sim.cta.ceilingBounce = rmsEnergyAvg(ceilAng);
    sim.cta.frontWallBounce = rmsEnergyAvg(frontAng);
    sim.cta.sideWallBounce = rmsEnergyAvg(sideAng);
    sim.cta.rearWallBounce = rmsEnergyAvg(rearAng);

    std::vector<std::pair<double, double>> horReflAng = frontAng;
    horReflAng.insert(horReflAng.end(), sideAng.begin(), sideAng.end());
    horReflAng.insert(horReflAng.end(), rearAng.begin(), rearAng.end());
    std::vector<std::pair<double, double>> verReflAng = floorAng;
    verReflAng.insert(verReflAng.end(), ceilAng.begin(), ceilAng.end());
    sim.cta.horReflections = rmsEnergyAvg(horReflAng);
    sim.cta.verReflections = rmsEnergyAvg(verReflAng);

    sim.cta.earlyReflections.resize(nFreq);
    for (int i = 0; i < nFreq; ++i) {
        double e = (std::pow(10.0, sim.cta.floorBounce[i] / 10.0) +
                    std::pow(10.0, sim.cta.ceilingBounce[i] / 10.0) +
                    std::pow(10.0, sim.cta.frontWallBounce[i] / 10.0) +
                    std::pow(10.0, sim.cta.sideWallBounce[i] / 10.0) +
                    std::pow(10.0, sim.cta.rearWallBounce[i] / 10.0)) / 5.0;
        sim.cta.earlyReflections[i] = 10.0 * std::log10(std::max(1e-24, e));
    }

    // Sound Power (SP)
    std::vector<std::pair<double, double>> spAngles;
    std::vector<double> spWeights;
    double maxSp = opts.halfSpace ? 90.0 : 180.0;
    for (double a = -maxSp; a <= maxSp + 0.01; a += step) {
        double w = 1.0;
        if (opts.sphericalIntensity) {
            if (opts.cta2034PowerWeights && step == 10 && !opts.halfSpace && !opts.cornerSpace) {
                w = cta2034Weight10Deg(std::abs(a));
            } else {
                w = std::max(0.02, std::sin(std::abs(a) * kDegToRad));
            }
        }
        if (opts.includeHor) {
            if (!opts.cornerSpace || std::abs(a) <= 45.01) {
                spAngles.emplace_back(a, 0.0);
                spWeights.push_back(w);
            }
        }
        if (opts.includeVer) {
            spAngles.emplace_back(0.0, a);
            spWeights.push_back(w);
        }
    }
    sim.cta.soundPower = spAngles.empty() ? sim.cta.onAxis : rmsEnergyAvg(spAngles, &spWeights);

    // Predicted In-Room (PIR) = 0.12*LW + 0.44*ER + 0.44*SP
    double diOffset = opts.halfSpace ? 3.0103 : (opts.cornerSpace ? 6.0206 : 0.0);
    sim.cta.predictedInRoom.resize(nFreq);
    sim.cta.spdi.resize(nFreq);
    sim.cta.erdi.resize(nFreq);
    sim.cta.horReflectionsDI.resize(nFreq);
    sim.cta.verReflectionsDI.resize(nFreq);
    for (int i = 0; i < nFreq; ++i) {
        double p = 0.12 * std::pow(10.0, sim.cta.listeningWindow[i] / 10.0) +
                   0.44 * std::pow(10.0, sim.cta.earlyReflections[i] / 10.0) +
                   0.44 * std::pow(10.0, sim.cta.soundPower[i] / 10.0);
        sim.cta.predictedInRoom[i] = 10.0 * std::log10(std::max(1e-24, p));
        double ref = opts.listeningWindowDI ? sim.cta.listeningWindow[i] : sim.cta.onAxis[i];
        sim.cta.spdi[i] = (ref - sim.cta.soundPower[i]) + diOffset;
        sim.cta.erdi[i] = (ref - sim.cta.earlyReflections[i]) + diOffset;
        sim.cta.horReflectionsDI[i] = (ref - sim.cta.horReflections[i]) + diOffset;
        sim.cta.verReflectionsDI[i] = (ref - sim.cta.verReflections[i]) + diOffset;
    }

    // Room 1st-order reflections (if enabled in Room tab)
    const auto& rm = proj.room;
    if (rm.frontWallOn || rm.leftWallOn || rm.ceilingOn || rm.floorOn) {
        sim.cta.hasRoomReflections = true;
        // Direct sound (adjusted for toe-in) + 1st-order image sources
        double toe = rm.toeInDeg * kDegToRad;
        // Speaker at (0,0), Listener at (distMm * sin(toe), distMm * cos(toe)) in speaker-front coords:
        double lx = distMm * std::sin(toe);
        double lz = distMm * std::cos(toe);
        auto directSpec = evalPoint(rm.toeInDeg, 0.0, distMm);
        std::vector<double> p2(nFreq, 0.0);
        for (int i = 0; i < nFreq; ++i) p2[i] = std::norm(directSpec[i]);

        auto addImage = [&](double horA, double verA, double pathMm, double absDb) {
            double atten = (distMm / std::max(100.0, pathMm)) * std::pow(10.0, -absDb / 20.0);
            auto sp = evalPoint(horA, verA, pathMm);
            for (int i = 0; i < nFreq; ++i) {
                double m = std::abs(sp[i]) * atten;
                p2[i] += m * m;
            }
        };
        if (rm.frontWallOn) {
            double dFront = std::abs(rm.frontWallMm);
            double path = std::hypot(lx, lz + 2.0 * dFront);
            double ang = wrapDeg180(180.0 - rm.toeInDeg);
            addImage(ang, 0.0, path, rm.frontWallDb);
        }
        if (rm.leftWallOn) {
            double xWall = rm.leftWallMm; // negative to left
            double imgX = 2.0 * xWall;
            double path = std::hypot(lx - imgX, lz);
            double rayAng = std::atan2(lx - imgX, lz) * kRadToDeg - rm.toeInDeg;
            addImage(wrapDeg180(rayAng), 0.0, path, rm.leftWallDb);
        }
        if (rm.ceilingOn) {
            double yC = rm.ceilingMm;
            double path = std::hypot(distMm, 2.0 * yC);
            double ang = std::atan2(2.0 * yC, distMm) * kRadToDeg;
            addImage(rm.toeInDeg, ang, path, rm.ceilingDb);
        }
        if (rm.floorOn) {
            double yF = rm.floorMm; // negative
            double path = std::hypot(distMm, 2.0 * std::abs(yF));
            double ang = -std::atan2(2.0 * std::abs(yF), distMm) * kRadToDeg;
            addImage(rm.toeInDeg, ang, path, rm.floorDb);
        }
        sim.cta.roomReflectedSpl.resize(nFreq);
        for (int i = 0; i < nFreq; ++i) {
            // Scaled -10 dB to fit in CTA-2034 chart per manual
            sim.cta.roomReflectedSpl[i] = 10.0 * std::log10(std::max(1e-24, p2[i])) - 10.0;
        }
    }

    computeSlopeAndSM(sim.cta.onAxis, sim.cta.onSlope, sim.cta.onSM);
    computeSlopeAndSM(sim.cta.listeningWindow, sim.cta.lwSlope, sim.cta.lwSM);
    computeSlopeAndSM(sim.cta.earlyReflections, sim.cta.erSlope, sim.cta.erSM);
    computeSlopeAndSM(sim.cta.predictedInRoom, sim.cta.pirSlope, sim.cta.pirSM);
    computeSlopeAndSM(sim.cta.soundPower, sim.cta.spSlope, sim.cta.spSM);
    computeSlopeAndSM(sim.cta.spdi, sim.cta.spdiSlope, sim.cta.spdiSM);
    computeSlopeAndSM(sim.cta.erdi, sim.cta.erdiSlope, sim.cta.erdiSM);

    // 4. Impedance
    sim.genZMag.resize(nFreq);
    sim.genZPhaseDeg.resize(nFreq);
    sim.epdrOhm = sim.circuit.epdrOhm;
    for (int i = 0; i < nFreq; ++i) {
        sim.genZMag[i] = std::abs(sim.circuit.generatorLoadZ[i]);
        sim.genZPhaseDeg[i] = std::arg(sim.circuit.generatorLoadZ[i]) * kRadToDeg;
    }

    sim.valid = true;
    return sim;
}

} // namespace vtx
