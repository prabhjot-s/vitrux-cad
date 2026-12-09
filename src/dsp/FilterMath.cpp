#include "FilterMath.h"
#include <algorithm>
#include <cmath>

namespace vtx {

namespace {
constexpr double kTwoPi = 2.0 * M_PI;
constexpr std::complex<double> kJ(0.0, 1.0);

double paramVal(const SchematicPart& p, const QString& name, double def = 0.0) {
    for (const auto& pm : p.params) {
        if (pm.name.compare(name, Qt::CaseInsensitive) == 0) return pm.value;
    }
    return def;
}

// Butterworth 1st/2nd order poles (normalized wc = 1)
std::vector<double> butterworthQs(int order) {
    std::vector<double> qs;
    int pairs = order / 2;
    for (int k = 1; k <= pairs; ++k) {
        double angle = M_PI * (2.0 * k + order - 1.0) / (2.0 * order);
        qs.push_back(-1.0 / (2.0 * std::cos(angle)));
    }
    return qs;
}

// Evaluate normalized analog prototype H(s) for Butterworth LP of given order
std::complex<double> evalButterworthLP(std::complex<double> s, int order) {
    std::complex<double> h(1.0, 0.0);
    if (order % 2 == 1) {
        h /= (s + 1.0);
    }
    for (double q : butterworthQs(order)) {
        h /= (s * s + s / q + 1.0);
    }
    return h;
}

// Linkwitz-Riley (even orders 2,4,6,8) = Butterworth(N/2)^2
std::complex<double> evalLinkwitzRileyLP(std::complex<double> s, int order) {
    int half = std::max(1, order / 2);
    auto b = evalButterworthLP(s, half);
    return b * b;
}

// Bessel polynomial coefficients a_k for orders 1..8 (denominator sum_{k=0}^n a_k s^k)
// Normalized either for -3dB at w=1 (levelNorm=true) or phase=-N*pi/4 at w=1 (levelNorm=false)
std::complex<double> evalBesselLP(std::complex<double> s, int order, bool levelNorm) {
    // Reverse Bessel polynomial coefficients b_k for s^k (k=0..order)
    static const double coeffs[9][9] = {
        {1},
        {1, 1},
        {3, 3, 1},
        {15, 15, 6, 1},
        {105, 105, 45, 10, 1},
        {945, 945, 420, 105, 15, 1},
        {10395, 10395, 4725, 1260, 210, 21, 1},
        {135135, 135135, 62370, 17325, 3150, 378, 28, 1},
        {2027025, 2027025, 945945, 270270, 51975, 6930, 630, 36, 1}
    };
    // -3.01dB cutoff frequency scaling w_3dB for unnormalized Bessel polynomial
    static const double w3db[9] = {1.0, 1.0, 1.361654, 1.755672, 2.113918, 2.427411, 2.703395, 2.951722, 3.179617};
    // Phase-normalized scaling: phase(w_ph) = -order * pi / 4
    static const double wPh[9] = {1.0, 1.0, 1.732051, 2.411, 3.090, 3.760, 4.430, 5.100, 5.770};

    int n = std::clamp(order, 1, 8);
    double scale = levelNorm ? w3db[n] : wPh[n];
    std::complex<double> sn = s * scale;
    std::complex<double> denom(0.0, 0.0);
    std::complex<double> sp(1.0, 0.0);
    for (int k = 0; k <= n; ++k) {
        denom += coeffs[n][k] * sp;
        sp *= sn;
    }
    return coeffs[n][0] / denom;
}

// Chebyshev 0.5 dB ripple LP
std::complex<double> evalChebyshevLP(std::complex<double> s, int order) {
    int n = std::clamp(order, 2, 8);
    constexpr double rippleDb = 0.5;
    double eps = std::sqrt(std::pow(10.0, rippleDb / 10.0) - 1.0);
    double mu = std::asinh(1.0 / eps) / n;
    std::complex<double> num(1.0, 0.0);
    std::complex<double> den(1.0, 0.0);
    for (int k = 1; k <= n; ++k) {
        double theta = M_PI * (2.0 * k - 1.0) / (2.0 * n);
        std::complex<double> pole(-std::sinh(mu) * std::sin(theta),
                                  std::cosh(mu) * std::cos(theta));
        den *= (s - pole);
        num *= (-pole);
    }
    if (n % 2 == 0) {
        num /= std::sqrt(1.0 + eps * eps);
    }
    return num / den;
}

BiquadCoeffs rbjLowPass(double fc, double Q, double fs) {
    double w0 = kTwoPi * std::min(fc, fs * 0.49) / fs;
    double cosw = std::cos(w0);
    double sinw = std::sin(w0);
    double alpha = sinw / (2.0 * std::max(0.05, Q));
    double a0 = 1.0 + alpha;
    return {
        ((1.0 - cosw) / 2.0) / a0,
        (1.0 - cosw) / a0,
        ((1.0 - cosw) / 2.0) / a0,
        1.0,
        (-2.0 * cosw) / a0,
        (1.0 - alpha) / a0
    };
}

BiquadCoeffs rbjHighPass(double fc, double Q, double fs) {
    double w0 = kTwoPi * std::min(fc, fs * 0.49) / fs;
    double cosw = std::cos(w0);
    double sinw = std::sin(w0);
    double alpha = sinw / (2.0 * std::max(0.05, Q));
    double a0 = 1.0 + alpha;
    return {
        ((1.0 + cosw) / 2.0) / a0,
        -(1.0 + cosw) / a0,
        ((1.0 + cosw) / 2.0) / a0,
        1.0,
        (-2.0 * cosw) / a0,
        (1.0 - alpha) / a0
    };
}

BiquadCoeffs firstOrderLP(double fc, double fs) {
    double k = std::tan(M_PI * std::min(fc, fs * 0.49) / fs);
    double a0 = 1.0 + k;
    return { k / a0, k / a0, 0.0, 1.0, (k - 1.0) / a0, 0.0 };
}

BiquadCoeffs firstOrderHP(double fc, double fs) {
    double k = std::tan(M_PI * std::min(fc, fs * 0.49) / fs);
    double a0 = 1.0 + k;
    return { 1.0 / a0, -1.0 / a0, 0.0, 1.0, (k - 1.0) / a0, 0.0 };
}

BiquadCoeffs rbjPeaking(double fc, double gainDb, double Q, double fs) {
    double A = std::pow(10.0, gainDb / 40.0);
    double w0 = kTwoPi * std::min(fc, fs * 0.49) / fs;
    double cosw = std::cos(w0);
    double sinw = std::sin(w0);
    double alpha = sinw / (2.0 * std::max(0.05, Q));
    double a0 = 1.0 + alpha / A;
    return {
        (1.0 + alpha * A) / a0,
        (-2.0 * cosw) / a0,
        (1.0 - alpha * A) / a0,
        1.0,
        (-2.0 * cosw) / a0,
        (1.0 - alpha / A) / a0
    };
}

BiquadCoeffs rbjLowShelf(double fc, double gainDb, double Q, double fs) {
    double A = std::pow(10.0, gainDb / 40.0);
    double w0 = kTwoPi * std::min(fc, fs * 0.49) / fs;
    double cosw = std::cos(w0);
    double sinw = std::sin(w0);
    double alpha = sinw / (2.0 * std::max(0.05, Q));
    double sa = 2.0 * std::sqrt(A) * alpha;
    double a0 = (A + 1.0) + (A - 1.0) * cosw + sa;
    return {
        (A * ((A + 1.0) - (A - 1.0) * cosw + sa)) / a0,
        (2.0 * A * ((A - 1.0) - (A + 1.0) * cosw)) / a0,
        (A * ((A + 1.0) - (A - 1.0) * cosw - sa)) / a0,
        1.0,
        (-2.0 * ((A - 1.0) + (A + 1.0) * cosw)) / a0,
        ((A + 1.0) + (A - 1.0) * cosw - sa) / a0
    };
}

BiquadCoeffs rbjHighShelf(double fc, double gainDb, double Q, double fs) {
    double A = std::pow(10.0, gainDb / 40.0);
    double w0 = kTwoPi * std::min(fc, fs * 0.49) / fs;
    double cosw = std::cos(w0);
    double sinw = std::sin(w0);
    double alpha = sinw / (2.0 * std::max(0.05, Q));
    double sa = 2.0 * std::sqrt(A) * alpha;
    double a0 = (A + 1.0) - (A - 1.0) * cosw + sa;
    return {
        (A * ((A + 1.0) + (A - 1.0) * cosw + sa)) / a0,
        (-2.0 * A * ((A - 1.0) + (A + 1.0) * cosw)) / a0,
        (A * ((A + 1.0) + (A - 1.0) * cosw - sa)) / a0,
        1.0,
        (2.0 * ((A - 1.0) - (A + 1.0) * cosw)) / a0,
        ((A + 1.0) - (A - 1.0) * cosw - sa) / a0
    };
}

BiquadCoeffs rbjAllPass2(double fc, double Q, double fs) {
    double w0 = kTwoPi * std::min(fc, fs * 0.49) / fs;
    double cosw = std::cos(w0);
    double sinw = std::sin(w0);
    double alpha = sinw / (2.0 * std::max(0.05, Q));
    double a0 = 1.0 + alpha;
    return {
        (1.0 - alpha) / a0,
        (-2.0 * cosw) / a0,
        (1.0 + alpha) / a0,
        1.0,
        (-2.0 * cosw) / a0,
        (1.0 - alpha) / a0
    };
}

BiquadCoeffs rbjAllPass1(double fc, double fs) {
    double k = std::tan(M_PI * std::min(fc, fs * 0.49) / fs);
    double c = (k - 1.0) / (k + 1.0);
    return { c, 1.0, 0.0, 1.0, c, 0.0 };
}

} // namespace

int FilterMath::effectiveSampleRate(DSPSystem sys, int userSampleRate) {
    switch (sys) {
        case DSPSystem::Analog: return 0;
        case DSPSystem::Generic:
        case DSPSystem::GenericNegA12: return userSampleRate;
        case DSPSystem::FourAudioPPA48k:
        case DSPSystem::HypexPSC48k:
        case DSPSystem::MiniDSP48k:
        case DSPSystem::PlatinSM48k:
        case DSPSystem::TAmp48k:
        case DSPSystem::TRacks48k:
        case DSPSystem::XilicaSolaro48k: return 48000;
        case DSPSystem::HypexFA192k: return 192000;
        default: return 96000;
    }
}

bool FilterMath::isNegA12(DSPSystem sys) {
    return sys == DSPSystem::MiniDSP48k || sys == DSPSystem::MiniDSP96k ||
           sys == DSPSystem::PlatinSM48k || sys == DSPSystem::GenericNegA12;
}

bool FilterMath::isPhaseNormalizedBessel(DSPSystem sys) {
    return sys == DSPSystem::Generic || sys == DSPSystem::GenericNegA12;
}

bool FilterMath::isLinearPhaseShape(const QString& shape) {
    return shape.contains("linear-phase", Qt::CaseInsensitive) ||
           shape.contains("phase linearization", Qt::CaseInsensitive) ||
           shape.contains("Brickwall", Qt::CaseInsensitive) ||
           shape.contains("Horbach-Keele", Qt::CaseInsensitive) ||
           shape.contains("Gain EQ", Qt::CaseInsensitive) ||
           shape.contains("Phase EQ", Qt::CaseInsensitive);
}

std::complex<double> FilterMath::evalBiquad(const BiquadCoeffs& bq, double f, double fs, bool negA12) {
    double w = kTwoPi * f / fs;
    std::complex<double> zm1 = std::polar(1.0, -w);
    std::complex<double> zm2 = zm1 * zm1;
    double a1 = negA12 ? -bq.a1 : bq.a1;
    double a2 = negA12 ? -bq.a2 : bq.a2;
    auto num = bq.b0 + bq.b1 * zm1 + bq.b2 * zm2;
    auto den = bq.a0 + a1 * zm1 + a2 * zm2;
    if (std::abs(den) < 1e-18) return {1.0, 0.0};
    return num / den;
}

ComplexSpectrum FilterMath::evaluatePartTransfer(const SchematicPart& part, const AppOptions& opts) {
    const auto& grid = FrequencyGrid::instance();
    ComplexSpectrum out(grid.size(), {1.0, 0.0});
    if (part.open) {
        std::fill(out.begin(), out.end(), std::complex<double>(1e-10, 0.0));
        return out;
    }
    if (part.shorted) {
        return out;
    }

    int fs = effectiveSampleRate(opts.dspSystem, opts.sampleRate);
    bool digital = (fs > 0) && !isLinearPhaseShape(part.shape);
    bool lp = (part.type == PartType::ActiveLowPass);
    bool hp = (part.type == PartType::ActiveHighPass);

    if (part.type == PartType::Buffer) {
        double gainLin = std::pow(10.0, paramVal(part, "A", 0.0) / 20.0);
        double dtSec = paramVal(part, "dt", 0.0) * 1e-6;
        double pol = part.inverted ? -1.0 : 1.0;
        for (int i = 0; i < grid.size(); ++i) {
            out[i] = pol * gainLin * std::polar(1.0, -kTwoPi * grid.freq(i) * dtSec);
        }
        return out;
    }

    if (part.type == PartType::Biquad) {
        int effFs = (fs > 0) ? fs : opts.sampleRate;
        BiquadCoeffs bq{
            paramVal(part, "b0", 1.0), paramVal(part, "b1", 0.0), paramVal(part, "b2", 0.0),
            paramVal(part, "a0", 1.0), paramVal(part, "a1", 0.0), paramVal(part, "a2", 0.0)
        };
        bool neg = isNegA12(opts.dspSystem);
        for (int i = 0; i < grid.size(); ++i) {
            out[i] = evalBiquad(bq, grid.freq(i), effFs, neg);
        }
        return out;
    }

    if (part.type == PartType::TransferFunction) {
        if (part.transferResponse.gridComplex.size() == static_cast<size_t>(grid.size())) {
            return part.transferResponse.gridComplex;
        }
        return out;
    }

    if (part.type == PartType::ActiveLinkwitzTransform) {
        double fo = std::max(1.0, paramVal(part, "fo", 50.0));
        double Qo = std::max(0.05, paramVal(part, "Qo", 0.5));
        double fp = std::max(1.0, paramVal(part, "fp", 30.0));
        double Qp = std::max(0.05, paramVal(part, "Qp", 0.71));
        for (int i = 0; i < grid.size(); ++i) {
            double f = grid.freq(i);
            std::complex<double> s0 = kJ * (f / fo);
            std::complex<double> sp = kJ * (f / fp);
            out[i] = (s0 * s0 + s0 / Qo + 1.0) / (sp * sp + sp / Qp + 1.0);
        }
        return out;
    }

    if (part.type == PartType::ActiveSlope) {
        double f0 = std::max(1.0, paramVal(part, "f", 1000.0));
        double S = paramVal(part, "S", -3.0);
        for (int i = 0; i < grid.size(); ++i) {
            double oct = std::log2(grid.freq(i) / f0);
            out[i] = {std::pow(10.0, (S * oct) / 20.0), 0.0};
        }
        return out;
    }

    if (lp || hp) {
        double fc = std::max(1.0, paramVal(part, "f", 1000.0));
        double Q = std::max(0.05, paramVal(part, "Q", 0.707));
        int order = std::max(1, part.order);
        QString sh = part.shape;
        bool linPhase = isLinearPhaseShape(sh);

        if (digital) {
            auto bqs = computeBiquads(part, opts);
            for (int i = 0; i < grid.size(); ++i) {
                std::complex<double> h(1.0, 0.0);
                for (const auto& bq : bqs) h *= evalBiquad(bq, grid.freq(i), fs, false);
                out[i] = h;
            }
            return out;
        }

        for (int i = 0; i < grid.size(); ++i) {
            double f = grid.freq(i);
            std::complex<double> s = lp ? (kJ * (f / fc)) : (kJ * (fc / f));
            std::complex<double> h(1.0, 0.0);

            if (sh.contains("Brickwall", Qt::CaseInsensitive)) {
                double m = lp ? ((f <= fc) ? 1.0 : 1e-8) : ((f >= fc) ? 1.0 : 1e-8);
                h = {m, 0.0};
            } else if (sh.contains("Horbach-Keele", Qt::CaseInsensitive)) {
                double R = std::clamp(paramVal(part, "R", 2.0), 1.05, 5.0);
                double f1 = lp ? fc : fc;
                // Smooth steep linear-phase approximation matching Horbach-Keele transition band R
                double x = std::log(f / f1) / std::log(R);
                double slope = lp ? -1.0 / (1.0 + std::exp(6.0 * x)) : 1.0 / (1.0 + std::exp(-6.0 * x));
                h = {std::max(1e-6, slope), 0.0};
            } else if (sh.contains("1st order", Qt::CaseInsensitive)) {
                h = 1.0 / (s + 1.0);
            } else if (sh.contains("2nd order", Qt::CaseInsensitive)) {
                h = 1.0 / (s * s + s / Q + 1.0);
            } else if (sh.contains("Linkwitz-Riley", Qt::CaseInsensitive)) {
                h = evalLinkwitzRileyLP(s, order);
            } else if (sh.contains("Bessel", Qt::CaseInsensitive)) {
                h = evalBesselLP(s, order, !isPhaseNormalizedBessel(opts.dspSystem));
            } else if (sh.contains("Chebyshev", Qt::CaseInsensitive)) {
                h = evalChebyshevLP(s, order);
            } else {
                h = evalButterworthLP(s, order);
            }
            if (linPhase) {
                h = {std::abs(h), 0.0};
            }
            out[i] = h;
        }
        return out;
    }

    if (part.type == PartType::ActiveShelvingLP || part.type == PartType::ActiveShelvingHP) {
        bool isLP = (part.type == PartType::ActiveShelvingLP);
        double fc = std::max(1.0, paramVal(part, "f", 1000.0));
        double A = paramVal(part, "A", 3.0);
        double Q = std::max(0.05, paramVal(part, "Q", 0.707));
        bool linPhase = isLinearPhaseShape(part.shape);
        bool ord1 = part.shape.contains("1st", Qt::CaseInsensitive);

        if (digital) {
            auto bq = isLP ? rbjLowShelf(fc, A, ord1 ? 0.5 : Q, fs)
                           : rbjHighShelf(fc, A, ord1 ? 0.5 : Q, fs);
            for (int i = 0; i < grid.size(); ++i) out[i] = evalBiquad(bq, grid.freq(i), fs, false);
            return out;
        }

        double K = std::pow(10.0, A / 20.0);
        double sqrtK = std::sqrt(K);
        for (int i = 0; i < grid.size(); ++i) {
            double f = grid.freq(i);
            std::complex<double> s = isLP ? (kJ * (f / fc)) : (kJ * (fc / f));
            std::complex<double> h;
            if (ord1) {
                h = (s + K) / (s + 1.0);
            } else {
                h = K * (s * s / K + s / (Q * sqrtK) + 1.0) / (s * s + s * sqrtK / Q + 1.0);
            }
            if (linPhase) h = {std::abs(h), 0.0};
            out[i] = h;
        }
        return out;
    }

    if (part.type == PartType::ActivePeakNotch) {
        double fc = std::max(1.0, paramVal(part, "f", 1000.0));
        double A = paramVal(part, "A", 0.0);
        double Q = std::max(0.05, paramVal(part, "Q", 1.0));
        QString sh = part.shape;
        if (sh.contains("Phase EQ", Qt::CaseInsensitive)) {
            double phRad = paramVal(part, "ph", 0.0) * M_PI / 180.0;
            for (int i = 0; i < grid.size(); ++i) {
                double u = std::log2(grid.freq(i) / fc) * Q;
                double w = std::exp(-u * u);
                out[i] = std::polar(1.0, phRad * w);
            }
            return out;
        }
        if (digital && sh.contains("Parametric", Qt::CaseInsensitive)) {
            auto bq = rbjPeaking(fc, A, Q, fs);
            for (int i = 0; i < grid.size(); ++i) out[i] = evalBiquad(bq, grid.freq(i), fs, false);
            return out;
        }
        double g = std::pow(10.0, A / 20.0);
        for (int i = 0; i < grid.size(); ++i) {
            double f = grid.freq(i);
            std::complex<double> s = kJ * (f / fc);
            std::complex<double> h(1.0, 0.0);
            if (sh.contains("Bandpass", Qt::CaseInsensitive)) {
                h = (s / Q) / (s * s + s / Q + 1.0);
            } else if (sh.contains("Bandstop", Qt::CaseInsensitive)) {
                h = (s * s + 1.0) / (s * s + s / Q + 1.0);
            } else {
                // Parametric EQ analog prototype
                double numQ = (g >= 1.0) ? (Q / g) : Q;
                double denQ = (g >= 1.0) ? Q : (Q * g);
                h = (s * s + s / numQ + 1.0) / (s * s + s / denQ + 1.0);
                if (sh.contains("Gain EQ", Qt::CaseInsensitive)) {
                    h = {std::abs(h), 0.0};
                }
            }
            out[i] = h;
        }
        return out;
    }

    if (part.type == PartType::ActiveAllPass) {
        double fc = std::max(1.0, paramVal(part, "f", 1000.0));
        double Q = std::max(0.05, paramVal(part, "Q", 0.707));
        QString sh = part.shape;
        int order = std::max(1, part.order);
        if (sh.contains("linearization", Qt::CaseInsensitive)) {
            // Cancels the minimum-phase response of the corresponding HP/LP filter
            SchematicPart dummy = part;
            dummy.type = PartType::ActiveHighPass;
            if (sh.contains("1st", Qt::CaseInsensitive)) dummy.shape = "1st order";
            else if (sh.contains("2nd", Qt::CaseInsensitive)) dummy.shape = "2nd order";
            else if (sh.contains("Linkwitz", Qt::CaseInsensitive)) dummy.shape = "Linkwitz-Riley";
            else if (sh.contains("Bessel", Qt::CaseInsensitive)) dummy.shape = "Bessel";
            else dummy.shape = "Butterworth";
            auto hMin = evaluatePartTransfer(dummy, opts);
            for (int i = 0; i < grid.size(); ++i) {
                out[i] = std::polar(1.0, -std::arg(hMin[i]));
            }
            return out;
        }
        if (digital) {
            auto bq = sh.contains("1st", Qt::CaseInsensitive) ? rbjAllPass1(fc, fs) : rbjAllPass2(fc, Q, fs);
            for (int i = 0; i < grid.size(); ++i) out[i] = evalBiquad(bq, grid.freq(i), fs, false);
            return out;
        }
        for (int i = 0; i < grid.size(); ++i) {
            std::complex<double> s = kJ * (grid.freq(i) / fc);
            if (sh.contains("1st", Qt::CaseInsensitive)) {
                out[i] = (1.0 - s) / (1.0 + s);
            } else {
                out[i] = (s * s - s / Q + 1.0) / (s * s + s / Q + 1.0);
            }
        }
        return out;
    }

    return out;
}

std::vector<BiquadCoeffs> FilterMath::computeBiquads(const SchematicPart& part, const AppOptions& opts) {
    int fs = effectiveSampleRate(opts.dspSystem, opts.sampleRate);
    if (fs <= 0) fs = opts.sampleRate;
    std::vector<BiquadCoeffs> stages;
    if (part.open || part.shorted || isLinearPhaseShape(part.shape)) return stages;

    if (part.type == PartType::Biquad) {
        stages.push_back({
            paramVal(part, "b0", 1.0), paramVal(part, "b1", 0.0), paramVal(part, "b2", 0.0),
            paramVal(part, "a0", 1.0), paramVal(part, "a1", 0.0), paramVal(part, "a2", 0.0)
        });
        return stages;
    }

    bool lp = (part.type == PartType::ActiveLowPass);
    bool hp = (part.type == PartType::ActiveHighPass);
    if (lp || hp) {
        double fc = std::max(1.0, paramVal(part, "f", 1000.0));
        double Q = std::max(0.05, paramVal(part, "Q", 0.707));
        int order = std::max(1, part.order);
        QString sh = part.shape;
        if (sh.contains("1st", Qt::CaseInsensitive)) {
            stages.push_back(lp ? firstOrderLP(fc, fs) : firstOrderHP(fc, fs));
        } else if (sh.contains("2nd", Qt::CaseInsensitive)) {
            stages.push_back(lp ? rbjLowPass(fc, Q, fs) : rbjHighPass(fc, Q, fs));
        } else if (sh.contains("Linkwitz-Riley", Qt::CaseInsensitive)) {
            int half = std::max(1, order / 2);
            if (half % 2 == 1) {
                stages.push_back(lp ? firstOrderLP(fc, fs) : firstOrderHP(fc, fs));
                stages.push_back(lp ? firstOrderLP(fc, fs) : firstOrderHP(fc, fs));
            }
            for (double bqQ : butterworthQs(half)) {
                stages.push_back(lp ? rbjLowPass(fc, bqQ, fs) : rbjHighPass(fc, bqQ, fs));
                stages.push_back(lp ? rbjLowPass(fc, bqQ, fs) : rbjHighPass(fc, bqQ, fs));
            }
        } else {
            // Butterworth / Bessel / Chebyshev fallback using Butterworth stage decomposition
            if (order % 2 == 1) stages.push_back(lp ? firstOrderLP(fc, fs) : firstOrderHP(fc, fs));
            for (double bqQ : butterworthQs(order)) {
                stages.push_back(lp ? rbjLowPass(fc, bqQ, fs) : rbjHighPass(fc, bqQ, fs));
            }
        }
    } else if (part.type == PartType::ActivePeakNotch && part.shape.contains("Parametric", Qt::CaseInsensitive)) {
        stages.push_back(rbjPeaking(paramVal(part, "f", 1000.0), paramVal(part, "A", 0.0), paramVal(part, "Q", 1.0), fs));
    } else if (part.type == PartType::ActiveShelvingLP) {
        stages.push_back(rbjLowShelf(paramVal(part, "f", 200.0), paramVal(part, "A", 3.0), paramVal(part, "Q", 0.707), fs));
    } else if (part.type == PartType::ActiveShelvingHP) {
        stages.push_back(rbjHighShelf(paramVal(part, "f", 2000.0), paramVal(part, "A", 3.0), paramVal(part, "Q", 0.707), fs));
    } else if (part.type == PartType::ActiveAllPass) {
        if (part.shape.contains("1st", Qt::CaseInsensitive)) stages.push_back(rbjAllPass1(paramVal(part, "f", 1000.0), fs));
        else stages.push_back(rbjAllPass2(paramVal(part, "f", 1000.0), paramVal(part, "Q", 0.707), fs));
    }
    return stages;
}

void FilterMath::initDefaultPart(SchematicPart& p) {
    p.params.clear();
    p.wires.clear();
    switch (p.type) {
        case PartType::Generator:
            p.params = {{"Eg", 2.83, "V", 0.01, 1000.0, false, ""}, {"Rg", 0.0, "Ω", 0.0, 1000.0, false, ""}};
            p.wires = {{p.cenX, p.cenY - 3}, {p.cenX, p.cenY + 3}};
            break;
        case PartType::Resistor:
            p.params = {{"R", 4.7, "Ω", 0.001, 1e6, false, ""}, {"Pow", 10.0, "W", 0.1, 1000.0, false, ""}};
            p.wires = p.rotated ? std::vector<GridPoint>{{p.cenX, p.cenY + 3}, {p.cenX, p.cenY - 3}}
                                : std::vector<GridPoint>{{p.cenX - 3, p.cenY}, {p.cenX + 3, p.cenY}};
            break;
        case PartType::Capacitor:
            p.params = {{"C", 10.0, "uF", 1e-4, 1e5, false, ""}, {"ESR", 0.01, "Ω", 0.0, 100.0, false, ""}};
            p.wires = p.rotated ? std::vector<GridPoint>{{p.cenX, p.cenY + 3}, {p.cenX, p.cenY - 3}}
                                : std::vector<GridPoint>{{p.cenX - 3, p.cenY}, {p.cenX + 3, p.cenY}};
            break;
        case PartType::Inductor:
            p.params = {
                {"L", 1.0, "mH", 1e-4, 1e5, false, ""},
                {"DCR", 0.2, "Ω", 0.0, 100.0, false, ""},
                {"Wire", 1.4, "mm", 0.1, 10.0, false, ""},
                {"Rpar", 1e6, "Ω", 1.0, 1e6, false, ""},
                {"Cpar", 0.0001, "uF", 1e-4, 100.0, false, ""}
            };
            p.wires = p.rotated ? std::vector<GridPoint>{{p.cenX, p.cenY + 3}, {p.cenX, p.cenY - 3}}
                                : std::vector<GridPoint>{{p.cenX - 3, p.cenY}, {p.cenX + 3, p.cenY}};
            break;
        case PartType::Transformer:
            p.params = {{"N", 1.0, "", 0.01, 100.0, false, ""}};
            p.wires = {{p.cenX - 3, p.cenY - 2}, {p.cenX - 3, p.cenY + 2}, {p.cenX + 3, p.cenY - 2}, {p.cenX + 3, p.cenY + 2}};
            break;
        case PartType::Driver:
            p.params = {
                {"X", 0.0, "mm", -2000.0, 2000.0, false, ""},
                {"Y", 0.0, "mm", -2000.0, 2000.0, false, ""},
                {"Z", 0.0, "mm", -2000.0, 2000.0, false, ""},
                {"R", 0.0, "deg", -180.0, 180.0, false, ""},
                {"T", 0.0, "deg", -180.0, 180.0, false, ""}
            };
            p.wires = {{p.cenX - 1, p.cenY - 3}, {p.cenX - 1, p.cenY + 3}};
            break;
        case PartType::Ground:
            p.wires = {{p.cenX, p.cenY - 1}};
            break;
        case PartType::OpAmp:
            p.params = {{"AOL", 100.0, "dB", 20.0, 160.0, false, ""}, {"GBP", 10.0, "MHz", 0.1, 1000.0, false, ""}};
            p.wires = {{p.cenX - 3, p.cenY - 2}, {p.cenX - 3, p.cenY + 2}, {p.cenX + 3, p.cenY}, {p.cenX + 1, p.cenY + 1}};
            break;
        case PartType::Buffer:
            p.params = {{"A", 0.0, "dB", -60.0, 60.0, false, ""}, {"dt", 0.0, "us", -50000.0, 50000.0, false, ""}};
            p.wires = {{p.cenX - 3, p.cenY - 1}, {p.cenX - 3, p.cenY + 1}, {p.cenX + 3, p.cenY - 1}, {p.cenX + 3, p.cenY + 1}};
            break;
        case PartType::ActiveLowPass:
        case PartType::ActiveHighPass:
            p.shape = "2nd order";
            p.order = 2;
            p.params = {{"f", 1000.0, "Hz", 5.0, 40000.0, false, ""}, {"Q", 0.707, "", 0.1, 10.0, false, ""}};
            p.wires = {{p.cenX - 3, p.cenY - 1}, {p.cenX - 3, p.cenY + 1}, {p.cenX + 3, p.cenY - 1}, {p.cenX + 3, p.cenY + 1}};
            break;
        case PartType::ActiveShelvingLP:
        case PartType::ActiveShelvingHP:
            p.shape = "2nd order";
            p.order = 2;
            p.params = {{"f", 500.0, "Hz", 5.0, 40000.0, false, ""}, {"A", 3.0, "dB", -30.0, 30.0, false, ""}, {"Q", 0.707, "", 0.1, 10.0, false, ""}};
            p.wires = {{p.cenX - 3, p.cenY - 1}, {p.cenX - 3, p.cenY + 1}, {p.cenX + 3, p.cenY - 1}, {p.cenX + 3, p.cenY + 1}};
            break;
        case PartType::ActivePeakNotch:
            p.shape = "Parametric EQ";
            p.params = {{"f", 1000.0, "Hz", 5.0, 40000.0, false, ""}, {"A", -3.0, "dB", -40.0, 40.0, false, ""}, {"Q", 2.0, "", 0.1, 50.0, false, ""}};
            p.wires = {{p.cenX - 3, p.cenY - 1}, {p.cenX - 3, p.cenY + 1}, {p.cenX + 3, p.cenY - 1}, {p.cenX + 3, p.cenY + 1}};
            break;
        case PartType::ActiveLinkwitzTransform:
            p.params = {
                {"fo", 50.0, "Hz", 5.0, 1000.0, false, ""}, {"Qo", 0.5, "", 0.1, 10.0, false, ""},
                {"fp", 30.0, "Hz", 5.0, 1000.0, false, ""}, {"Qp", 0.707, "", 0.1, 10.0, false, ""}
            };
            p.wires = {{p.cenX - 3, p.cenY - 1}, {p.cenX - 3, p.cenY + 1}, {p.cenX + 3, p.cenY - 1}, {p.cenX + 3, p.cenY + 1}};
            break;
        case PartType::ActiveAllPass:
            p.shape = "2nd order";
            p.order = 2;
            p.params = {{"f", 1000.0, "Hz", 5.0, 40000.0, false, ""}, {"Q", 0.707, "", 0.1, 10.0, false, ""}};
            p.wires = {{p.cenX - 3, p.cenY - 1}, {p.cenX - 3, p.cenY + 1}, {p.cenX + 3, p.cenY - 1}, {p.cenX + 3, p.cenY + 1}};
            break;
        case PartType::ActiveSlope:
            p.params = {{"f", 1000.0, "Hz", 5.0, 40000.0, false, ""}, {"S", -1.0, "dB/oct", -12.0, 12.0, false, ""}};
            p.wires = {{p.cenX - 3, p.cenY - 1}, {p.cenX - 3, p.cenY + 1}, {p.cenX + 3, p.cenY - 1}, {p.cenX + 3, p.cenY + 1}};
            break;
        case PartType::Biquad:
            p.params = {
                {"b0", 1.0, "", -100.0, 100.0, false, ""}, {"b1", 0.0, "", -100.0, 100.0, false, ""}, {"b2", 0.0, "", -100.0, 100.0, false, ""},
                {"a0", 1.0, "", -100.0, 100.0, false, ""}, {"a1", 0.0, "", -100.0, 100.0, false, ""}, {"a2", 0.0, "", -100.0, 100.0, false, ""}
            };
            p.wires = {{p.cenX - 3, p.cenY - 1}, {p.cenX - 3, p.cenY + 1}, {p.cenX + 3, p.cenY - 1}, {p.cenX + 3, p.cenY + 1}};
            break;
        case PartType::TransferFunction:
            p.wires = {{p.cenX - 3, p.cenY - 1}, {p.cenX - 3, p.cenY + 1}, {p.cenX + 3, p.cenY - 1}, {p.cenX + 3, p.cenY + 1}};
            break;
        case PartType::Wire:
            p.wires = {{p.cenX - 2, p.cenY}, {p.cenX + 2, p.cenY}};
            break;
        case PartType::Text:
            p.commentText = "Comment";
            break;
    }
}

QStringList FilterMath::shapesForPart(PartType type) {
    switch (type) {
        case PartType::ActiveLowPass:
        case PartType::ActiveHighPass:
            return {"1st order", "2nd order", "Linkwitz-Riley", "Bessel", "Butterworth", "Chebyshev 0.5dB",
                    "1st order linear-phase", "2nd order linear-phase", "Linkwitz-Riley linear-phase",
                    "Bessel linear-phase", "Butterworth linear-phase", "Horbach-Keele linear-phase", "Brickwall linear-phase"};
        case PartType::ActiveShelvingLP:
        case PartType::ActiveShelvingHP:
            return {"1st order", "2nd order", "1st order linear-phase", "2nd order linear-phase"};
        case PartType::ActivePeakNotch:
            return {"Parametric EQ", "Bandpass", "Bandstop", "Gain EQ", "Phase EQ"};
        case PartType::ActiveAllPass:
            return {"1st order", "2nd order", "1st order phase linearization", "2nd order phase linearization",
                    "Linkwitz-Riley phase linearization", "Bessel HP phase linearization", "Butterworth HP phase linearization"};
        default:
            return {};
    }
}

QList<int> FilterMath::ordersForShape(PartType type, const QString& shape) {
    if (type == PartType::ActiveAllPass && shape.contains("Linkwitz-Riley")) return {2, 4, 6, 8};
    if (shape.contains("1st")) return {1};
    if (shape.contains("2nd")) return {2};
    if (shape.contains("Linkwitz-Riley")) return {2, 4, 6, 8};
    if (shape.contains("Bessel") || shape.contains("Butterworth") || shape.contains("Chebyshev")) {
        return {2, 3, 4, 5, 6, 7, 8};
    }
    return {2};
}

} // namespace vtx
