#include "OptimizerEngine.h"
#include "FrequencyGrid.h"
#include "ResponseData.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace vtx {

namespace {

double computeBandSlope(const std::vector<double>& db, double fLow, double fHigh, double& outSM) {
    const auto& g = FrequencyGrid::instance();
    int i0 = g.nearestIndex(fLow);
    int i1 = g.nearestIndex(fHigh);
    int cnt = i1 - i0 + 1;
    if (cnt < 2) { outSM = 1.0; return 0.0; }
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (int i = i0; i <= i1; ++i) {
        double x = std::log2(g.freq(i) / fLow);
        double y = db[i];
        sx += x; sy += y; sxx += x * x; sxy += x * y;
    }
    double denom = cnt * sxx - sx * sx;
    double slope = (std::abs(denom) > 1e-12) ? (cnt * sxy - sx * sy) / denom : 0.0;
    double intercept = (sy - slope * sx) / cnt;
    double ssRes = 0.0, ssTotSlope = 0.0;
    double meanY = sy / cnt;
    for (int i = i0; i <= i1; ++i) {
        double x = std::log2(g.freq(i) / fLow);
        double res = db[i] - (intercept + slope * x);
        ssRes += res * res;
        // Normalized slope -1.0 reference so SM doesn't collapse when slope == 0
        double ref = (meanY - 1.0 * (x - sx / cnt)) - meanY;
        double d = (db[i] - (intercept + slope * x)) + (-1.0 * (x - sx / cnt));
        ssTotSlope += d * d;
    }
    outSM = (ssTotSlope > 1e-9) ? std::clamp(1.0 - ssRes / ssTotSlope, 0.0, 1.0) : 1.0;
    return slope;
}

double computeAAD(const std::vector<double>& db) {
    const auto& g = FrequencyGrid::instance();
    int r0 = g.nearestIndex(200.0), r1 = g.nearestIndex(400.0);
    double refMean = 0.0;
    for (int i = r0; i <= r1; ++i) refMean += db[i];
    refMean /= std::max(1, r1 - r0 + 1);
    int i0 = g.nearestIndex(100.0), i1 = g.nearestIndex(16000.0);
    double sum = 0.0;
    for (int i = i0; i <= i1; ++i) sum += std::abs(db[i] - refMean);
    return sum / std::max(1, i1 - i0 + 1);
}

double computeNBD(const std::vector<double>& db) {
    const auto& g = FrequencyGrid::instance();
    // Moving average detrended 1/2-oct band average deviation from 100 Hz..12 kHz
    int halfOct = FrequencyGrid::kPointsPerOctave / 2;
    int i0 = g.nearestIndex(100.0), i1 = g.nearestIndex(12000.0);
    double sumBands = 0.0;
    int bands = 0;
    for (int b = i0; b + halfOct <= i1; b += halfOct / 2) {
        double mean = 0.0;
        for (int k = b; k < b + halfOct; ++k) mean += db[k];
        mean /= halfOct;
        double dev = 0.0;
        for (int k = b; k < b + halfOct; ++k) dev += std::abs(db[k] - mean);
        sumBands += dev / halfOct;
        ++bands;
    }
    return (bands > 0) ? sumBands / bands : 0.0;
}

void computeLFXandLFQ(const std::vector<double>& db, double refDb, double& outLfx, double& outLfq) {
    const auto& g = FrequencyGrid::instance();
    int i300 = g.nearestIndex(300.0);
    double target = refDb - 6.0;
    double lfxHz = 20.0;
    for (int i = i300; i >= 0; --i) {
        if (db[i] < target) {
            lfxHz = g.freq(i);
            break;
        }
    }
    outLfx = std::log10(std::max(10.0, lfxHz));
    int iStart = g.nearestIndex(lfxHz);
    double dev = 0.0;
    int cnt = 0;
    for (int i = iStart; i <= i300; ++i) {
        dev += std::abs(db[i] - refDb);
        ++cnt;
    }
    outLfq = (cnt > 0) ? (dev / cnt) : 0.0;
}

double snapEValue(double v, SnapSeries series) {
    if (v <= 0.0) return v;
    static const double e12[] = {1.0, 1.2, 1.5, 1.8, 2.2, 2.7, 3.3, 3.9, 4.7, 5.6, 6.8, 8.2};
    static const double e24[] = {1.0, 1.1, 1.2, 1.3, 1.5, 1.6, 1.8, 2.0, 2.2, 2.4, 2.7, 3.0,
                                 3.3, 3.6, 3.9, 4.3, 4.7, 5.1, 5.6, 6.2, 6.8, 7.5, 8.2, 9.1};
    double dec = std::pow(10.0, std::floor(std::log10(v)));
    double m = v / dec;
    if (series == SnapSeries::E48) {
        int k = static_cast<int>(std::llround(48.0 * std::log10(m)));
        return dec * std::pow(10.0, k / 48.0);
    }
    const double* arr = (series == SnapSeries::E12) ? e12 : e24;
    int len = (series == SnapSeries::E12) ? 12 : 24;
    double best = arr[0];
    double bestD = 1e9;
    for (int i = 0; i < len; ++i) {
        double d = std::abs(m - arr[i]);
        if (d < bestD) { bestD = d; best = arr[i]; }
    }
    return best * dec;
}

} // namespace

PreferenceMetrics OptimizerEngine::computePreference(const SimulationResult& sim, const PreferenceSettings& ps) {
    PreferenceMetrics pm;
    if (!sim.valid || sim.cta.onAxis.empty()) return pm;
    const auto& g = FrequencyGrid::instance();

    auto fillRow = [&](PreferenceMetrics::Row& r, const QString& c, const QString& n, const std::vector<double>& db) {
        r.curve = c; r.name = n;
        r.aad = computeAAD(db);
        r.nbd = computeNBD(db);
        r.slope = computeBandSlope(db, 100.0, 16000.0, r.sm);
    };
    fillRow(pm.on, "ON", "On/Ref axis response", sim.cta.onAxis);
    fillRow(pm.lw, "LW", "Listening Window", sim.cta.listeningWindow);
    fillRow(pm.er, "ER", "Early Reflections", sim.cta.earlyReflections);
    fillRow(pm.pir, "PIR", "Predicted In-room", sim.cta.predictedInRoom);
    fillRow(pm.sp, "SP", "Sound Power", sim.cta.soundPower);
    fillRow(pm.erdi, "ERDI", "Early Reflections DI", sim.cta.erdi);
    fillRow(pm.spdi, "SPDI", "Sound Power DI", sim.cta.spdi);

    int r0 = g.nearestIndex(200.0), r1 = g.nearestIndex(400.0);
    double refSum = 0.0;
    for (int i = r0; i <= r1; ++i) refSum += sim.cta.listeningWindow[i];
    pm.refSpl = refSum / std::max(1, r1 - r0 + 1);

    int i100 = g.nearestIndex(100.0), i16k = g.nearestIndex(16000.0);
    double mn = 1e9, mx = -1e9;
    for (int i = i100; i <= i16k; ++i) {
        mn = std::min(mn, sim.cta.onAxis[i]);
        mx = std::max(mx, sim.cta.onAxis[i]);
    }
    pm.linearityDb = (mx > mn) ? (mx - mn) : 0.0;

    double lfxLw = 0, lfqLw = 0, lfxSp = 0, lfqSp = 0;
    computeLFXandLFQ(sim.cta.listeningWindow, pm.refSpl, lfxLw, lfqLw);
    computeLFXandLFQ(sim.cta.soundPower, pm.refSpl, lfxSp, lfqSp);
    pm.lw.lfx = lfxLw; pm.lw.lfq = lfqLw;
    pm.sp.lfx = lfxSp; pm.sp.lfq = lfqSp;

    double effLfx = std::min(lfxLw, lfxSp);
    double effLfq = std::min(lfqLw, lfqSp);

    pm.on.sl = std::abs(pm.on.slope - ps.targetSlOn);
    pm.lw.sl = std::abs(pm.lw.slope - ps.targetSlLw);
    pm.pir.sl = std::abs(pm.pir.slope - ps.targetSlPir);
    pm.sp.sl = std::abs(pm.sp.slope - ps.targetSlSp);

    double score = ps.base
        + ps.wSmOn * pm.on.sm + ps.wSmLw * pm.lw.sm + ps.wSmEr * pm.er.sm + ps.wSmPir * pm.pir.sm + ps.wSmSp * pm.sp.sm
        - ps.wAadOn * pm.on.aad - ps.wNbdOn * pm.on.nbd - ps.wNbdPir * pm.pir.nbd;
    if (!ps.withSub) {
        score -= ps.wLfx * effLfx + ps.wLfq * effLfq;
    }
    if (ps.useSlOn) score -= pm.on.sl;
    if (ps.useSlLw) score -= pm.lw.sl;
    if (ps.useSlPir) score -= pm.pir.sl;
    if (ps.useSlSp) score -= pm.sp.sl;
    pm.rating = score;
    return pm;
}

double OptimizerEngine::optimize(ProjectData& proj, const AppOptions& opts, const OptimizeConfig& cfg,
                                 std::function<bool(int eval, double err)> progressCb) {
    struct VarRef {
        int partIdx;
        int paramIdx;
        double minV, maxV;
        bool isLog;
    };
    auto& parts = proj.variants[std::clamp(proj.activeVariant, 0, 7)].parts;
    std::vector<VarRef> vars;
    for (int i = 0; i < static_cast<int>(parts.size()); ++i) {
        for (int j = 0; j < static_cast<int>(parts[i].params.size()); ++j) {
            const auto& pm = parts[i].params[j];
            if (!pm.optimize) continue;
            bool isLog = (pm.minVal > 0.0 && pm.maxVal / pm.minVal > 20.0);
            vars.push_back({i, j, pm.minVal, pm.maxVal, isLog});
        }
    }
    const int dim = static_cast<int>(vars.size());
    if (dim == 0) return 0.0;

    const auto& g = FrequencyGrid::instance();
    int i0 = g.nearestIndex(opts.xMin);
    int i1 = g.nearestIndex(opts.xMax);

    auto targetSplAt = [&](int fk) {
        double lf0 = std::log2(std::max(5.0, proj.target.splStartHz));
        double lf1 = std::log2(std::max(10.0, proj.target.splEndHz));
        double t = (std::abs(lf1 - lf0) > 1e-6) ? (std::log2(g.freq(fk)) - lf0) / (lf1 - lf0) : 0.0;
        return proj.target.splStartDb + t * (proj.target.splEndDb - proj.target.splStartDb);
    };
    auto targetPwrAt = [&](int fk) {
        double lf0 = std::log2(std::max(5.0, proj.target.powerStartHz));
        double lf1 = std::log2(std::max(10.0, proj.target.powerEndHz));
        double t = (std::abs(lf1 - lf0) > 1e-6) ? (std::log2(g.freq(fk)) - lf0) / (lf1 - lf0) : 0.0;
        return proj.target.powerStartDb + t * (proj.target.powerEndDb - proj.target.powerStartDb);
    };

    int evals = 0;
    bool cancelled = false;
    auto evaluateVec = [&](const std::vector<double>& x) -> double {
        for (int k = 0; k < dim; ++k) {
            const auto& vr = vars[k];
            double val = vr.isLog ? std::exp(x[k]) : x[k];
            parts[vr.partIdx].params[vr.paramIdx].value = std::clamp(val, vr.minV, vr.maxV);
        }
        auto sim = AcousticEngine::simulate(proj, opts);
        if (!sim.valid) return 1e9;

        double err = 0.0;
        if (cfg.mode == OptimizeMode::PreferenceRating) {
            auto pm = computePreference(sim, cfg.pref);
            err = std::max(0.0, 12.0 - pm.rating);
        } else {
            const std::vector<double>* mainCurve = &sim.totalSplDb;
            if (cfg.mode == OptimizeMode::ListeningWindow) mainCurve = &sim.cta.listeningWindow;
            else if (cfg.mode == OptimizeMode::RefAxisDriver || cfg.mode == OptimizeMode::FilterGainDriver) {
                for (const auto& dr : sim.driverResults) {
                    if (dr.partIndex == cfg.driverPartIndex) {
                        mainCurve = (cfg.mode == OptimizeMode::FilterGainDriver) ? &dr.filterDb : &dr.splDb;
                        break;
                    }
                }
            }
            // Mean level offset if seekLevel is false
            double offset = 0.0;
            if (!cfg.seekLevel) {
                double dSum = 0.0;
                for (int fk = i0; fk <= i1; ++fk) dSum += targetSplAt(fk) - (*mainCurve)[fk];
                offset = dSum / std::max(1, i1 - i0 + 1);
            }
            double mseMain = 0.0;
            for (int fk = i0; fk <= i1; ++fk) {
                double d = ((*mainCurve)[fk] + offset) - targetSplAt(fk);
                mseMain += d * d;
            }
            mseMain /= std::max(1, i1 - i0 + 1);

            double msePwr = 0.0;
            if ((cfg.mode == OptimizeMode::RefAxisSpeaker || cfg.mode == OptimizeMode::ListeningWindow) &&
                cfg.powerMode != PowerOptMode::None) {
                const auto& pwrC = (cfg.powerMode == PowerOptMode::SoundPower) ? sim.cta.soundPower : sim.cta.predictedInRoom;
                double pOff = 0.0;
                if (!cfg.seekLevel) {
                    double dSum = 0.0;
                    for (int fk = i0; fk <= i1; ++fk) dSum += targetPwrAt(fk) - pwrC[fk];
                    pOff = dSum / std::max(1, i1 - i0 + 1);
                }
                for (int fk = i0; fk <= i1; ++fk) {
                    double d = (pwrC[fk] + pOff) - targetPwrAt(fk);
                    msePwr += d * d;
                }
                msePwr /= std::max(1, i1 - i0 + 1);
            }
            double wSum = std::max(1.0, cfg.axialWeight + (cfg.powerMode != PowerOptMode::None ? cfg.powerWeight : 0.0));
            err = (cfg.axialWeight * mseMain + (cfg.powerMode != PowerOptMode::None ? cfg.powerWeight * msePwr : 0.0)) / wSum;
        }

        // Penalties
        if (cfg.minImpedanceOn && !sim.genZMag.empty()) {
            const auto& zVec = cfg.epdrMode ? sim.epdrOhm : sim.genZMag;
            double zMin = *std::min_element(zVec.begin() + i0, zVec.begin() + i1 + 1);
            if (zMin < cfg.minImpedanceOhm) {
                double viol = cfg.minImpedanceOhm - zMin;
                err += 25.0 * viol * viol;
            }
        }
        if (cfg.maxGainOn) {
            for (const auto& dr : sim.driverResults) {
                double gMax = *std::max_element(dr.filterDb.begin() + i0, dr.filterDb.begin() + i1 + 1);
                if (gMax > cfg.maxGainDb) {
                    double viol = gMax - cfg.maxGainDb;
                    err += 10.0 * viol * viol;
                }
            }
        }
        if (cfg.linearityOn) {
            auto mn = *std::min_element(sim.totalSplDb.begin() + i0, sim.totalSplDb.begin() + i1 + 1);
            auto mx = *std::max_element(sim.totalSplDb.begin() + i0, sim.totalSplDb.begin() + i1 + 1);
            if (mx - mn > cfg.linearityMaxDb) {
                double viol = (mx - mn) - cfg.linearityMaxDb;
                err += 10.0 * viol * viol;
            }
        }

        ++evals;
        if (progressCb && !progressCb(evals, err)) cancelled = true;
        return err;
    };

    // Initial simplex around current parameters
    std::vector<double> x0(dim);
    for (int k = 0; k < dim; ++k) {
        double v = std::clamp(parts[vars[k].partIdx].params[vars[k].paramIdx].value, vars[k].minV, vars[k].maxV);
        x0[k] = vars[k].isLog ? std::log(std::max(1e-12, v)) : v;
    }

    std::vector<std::vector<double>> simplex(dim + 1, x0);
    std::vector<double> fvals(dim + 1);
    fvals[0] = evaluateVec(simplex[0]);
    for (int i = 1; i <= dim && !cancelled && evals < cfg.maxEvaluations; ++i) {
        double step = vars[i - 1].isLog ? 0.25 : std::max(0.05, std::abs(x0[i - 1]) * 0.15);
        simplex[i][i - 1] += step;
        fvals[i] = evaluateVec(simplex[i]);
    }

    // Nelder-Mead iterations
    while (!cancelled && evals < cfg.maxEvaluations) {
        std::vector<int> order(dim + 1);
        std::iota(order.begin(), order.end(), 0);
        std::sort(order.begin(), order.end(), [&](int a, int b) { return fvals[a] < fvals[b]; });

        if (fvals[order[0]] < 1e-5) break;

        // Centroid of best dim vertices
        std::vector<double> cent(dim, 0.0);
        for (int i = 0; i < dim; ++i) {
            for (int k = 0; k < dim; ++k) cent[k] += simplex[order[i]][k];
        }
        for (int k = 0; k < dim; ++k) cent[k] /= dim;

        const int worst = order[dim];
        const int secondWorst = order[dim - 1];
        const int best = order[0];

        auto reflect = [&](double alpha) {
            std::vector<double> xr(dim);
            for (int k = 0; k < dim; ++k) xr[k] = cent[k] + alpha * (cent[k] - simplex[worst][k]);
            return xr;
        };

        auto xr = reflect(1.0);
        double fr = evaluateVec(xr);
        if (cancelled || evals >= cfg.maxEvaluations) break;

        if (fr < fvals[best]) {
            auto xe = reflect(2.0);
            double fe = evaluateVec(xe);
            if (fe < fr) { simplex[worst] = xe; fvals[worst] = fe; }
            else { simplex[worst] = xr; fvals[worst] = fr; }
        } else if (fr < fvals[secondWorst]) {
            simplex[worst] = xr; fvals[worst] = fr;
        } else {
            bool shrink = false;
            if (fr < fvals[worst]) {
                auto xc = reflect(0.5);
                double fc = evaluateVec(xc);
                if (fc <= fr) { simplex[worst] = xc; fvals[worst] = fc; }
                else shrink = true;
            } else {
                auto xic = reflect(-0.5);
                double fic = evaluateVec(xic);
                if (fic < fvals[worst]) { simplex[worst] = xic; fvals[worst] = fic; }
                else shrink = true;
            }
            if (shrink) {
                for (int i = 1; i <= dim && !cancelled && evals < cfg.maxEvaluations; ++i) {
                    int idx = order[i];
                    for (int k = 0; k < dim; ++k) simplex[idx][k] = simplex[best][k] + 0.5 * (simplex[idx][k] - simplex[best][k]);
                    fvals[idx] = evaluateVec(simplex[idx]);
                }
            }
        }
    }

    int bestIdx = static_cast<int>(std::distance(fvals.begin(), std::min_element(fvals.begin(), fvals.end())));
    for (int k = 0; k < dim; ++k) {
        const auto& vr = vars[k];
        double val = vr.isLog ? std::exp(simplex[bestIdx][k]) : simplex[bestIdx][k];
        val = std::clamp(val, vr.minV, vr.maxV);
        if (cfg.snapAfter) {
            auto pt = parts[vr.partIdx].type;
            if ((pt == PartType::Resistor || pt == PartType::Capacitor || pt == PartType::Inductor) && vr.paramIdx == 0) {
                val = std::clamp(snapEValue(val, cfg.snap), vr.minV, vr.maxV);
            }
        }
        parts[vr.partIdx].params[vr.paramIdx].value = val;
    }
    return fvals[bestIdx];
}

} // namespace vtx
