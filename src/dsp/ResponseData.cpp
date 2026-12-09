#include "ResponseData.h"
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTextStream>
#include <algorithm>
#include <cmath>

namespace vtx {

namespace {
constexpr double kDegToRad = M_PI / 180.0;
constexpr double kRadToDeg = 180.0 / M_PI;
constexpr double kTwoPi = 2.0 * M_PI;

double wrapDeg(double deg) {
    while (deg > 180.0) deg -= 360.0;
    while (deg <= -180.0) deg += 360.0;
    return deg;
}

double wrapDeg360(double deg) {
    double d = std::fmod(deg, 360.0);
    if (d > 180.0) d -= 360.0;
    if (d < -180.0) d += 360.0;
    return d;
}
} // namespace

bool ResponseData::parseFile(const QString& filePath, bool isImpedance, MeasuredResponse& outResp) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;

    outResp = MeasuredResponse{};
    outResp.filePath = filePath;
    outResp.fileName = QFileInfo(filePath).fileName();

    QTextStream ts(&f);
    while (!ts.atEnd()) {
        QString line = ts.readLine().trimmed();
        if (line.isEmpty()) continue;
        QChar first = line[0];
        if (first == '#' || first == '*' || first == ';' || first == '/' || first.isLetter()) continue;

        // Decimal separator heuristic per VituixCAD manual:
        // Comma is decimal separator if line has no period; otherwise field separator.
        if (!line.contains('.')) {
            line.replace(',', '.');
        } else {
            line.replace(',', ' ');
        }
        line.replace(';', ' ');
        line.replace('\t', ' ');

        QStringList parts = line.split(' ', Qt::SkipEmptyParts);
        if (parts.size() < 2) continue;

        bool ok0 = false, ok1 = false, ok2 = true;
        double freq = parts[0].toDouble(&ok0);
        double mag = parts[1].toDouble(&ok1);
        double phase = 0.0;
        if (parts.size() >= 3) {
            phase = parts[2].toDouble(&ok2);
            if (!ok2) phase = 0.0;
        }
        if (!ok0 || !ok1 || freq <= 0.0) continue;
        if (isImpedance && mag <= 0.0) mag = 0.001;

        outResp.rawFreqs.push_back(freq);
        outResp.rawMag.push_back(mag);
        outResp.rawPhase.push_back(phase);
    }

    if (outResp.rawFreqs.size() < 2) return false;
    outResp.gridComplex = interpolateToGrid(outResp, isImpedance);
    return true;
}

bool ResponseData::parseKlippelMultiColumn(const QString& filePath, bool vertical, std::vector<MeasuredResponse>& outList) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;

    QTextStream ts(&f);
    QStringList headerCols;
    std::vector<double> angles;
    std::vector<double> freqs;
    std::vector<std::vector<double>> cols;

    while (!ts.atEnd()) {
        QString line = ts.readLine().trimmed();
        if (line.isEmpty()) continue;
        QStringList parts = line.split(QRegularExpression("[\\t; ]+"), Qt::SkipEmptyParts);
        if (parts.size() < 3) continue;

        bool okFirst = false;
        double f0 = parts[0].toDouble(&okFirst);
        if (!okFirst) {
            // Possibly header line containing angle numbers
            std::vector<double> candAngles;
            for (int i = 1; i < parts.size(); ++i) {
                QString p = parts[i];
                p.remove("deg", Qt::CaseInsensitive);
                bool okA = false;
                double a = p.toDouble(&okA);
                if (okA) candAngles.push_back(a);
            }
            if (candAngles.size() >= 2 && candAngles.size() == static_cast<size_t>(parts.size() - 1)) {
                angles = candAngles;
            }
            continue;
        }
        if (angles.empty()) return false;
        if (parts.size() - 1 < static_cast<int>(angles.size())) continue;
        freqs.push_back(f0);
        if (cols.empty()) cols.resize(angles.size());
        for (size_t i = 0; i < angles.size(); ++i) {
            bool okV = false;
            double v = parts[static_cast<int>(i + 1)].toDouble(&okV);
            cols[i].push_back(okV ? v : 0.0);
        }
    }

    if (freqs.size() < 2 || angles.empty()) return false;
    outList.clear();
    QString baseName = QFileInfo(filePath).completeBaseName();
    for (size_t i = 0; i < angles.size(); ++i) {
        MeasuredResponse r;
        r.filePath = filePath;
        double a = wrapDeg360(angles[i]);
        r.isHorizontal = !vertical;
        r.horAngle = vertical ? 0.0 : a;
        r.verAngle = vertical ? a : 0.0;
        r.fileName = QString("%1 %2 %3").arg(baseName, vertical ? "ver" : "hor").arg(a);
        r.rawFreqs = freqs;
        r.rawMag = cols[i];
        r.rawPhase.assign(freqs.size(), 0.0);
        r.gridComplex = interpolateToGrid(r, false);
        outList.push_back(std::move(r));
    }
    return true;
}

bool ResponseData::parseAngleFromFilename(const QString& fileName, const AppOptions& opts,
                                          double& outHorDeg, double& outVerDeg, bool& outIsHor) {
    QString base = QFileInfo(fileName).completeBaseName();
    outHorDeg = 0.0;
    outVerDeg = 0.0;
    outIsHor = true;

    if (opts.angleSyntax == AngleFileSyntax::Generic2D) {
        bool isVer = false;
        if (!opts.keywordVer.isEmpty() && base.contains(opts.keywordVer, Qt::CaseInsensitive)) {
            isVer = true;
        }
        if (!opts.keywordHor.isEmpty() && base.contains(opts.keywordHor, Qt::CaseInsensitive)) {
            if (!isVer) isVer = false;
        }
        outIsHor = !isVer;

        QRegularExpression rx("([+-]?\\d+(?:\\.\\d+)?)");
        auto it = rx.globalMatch(base);
        QList<double> nums;
        while (it.hasNext()) {
            auto m = it.next();
            bool ok = false;
            double v = m.captured(1).toDouble(&ok);
            if (ok) nums.append(v);
        }
        if (nums.isEmpty()) return false;
        double rawAngle = opts.searchFromEnd ? nums.last() : nums.first();
        double mult = (opts.angleMultiplier != 0.0) ? opts.angleMultiplier : 1.0;
        double deg = wrapDeg360(rawAngle / mult);
        if (outIsHor) outHorDeg = deg;
        else outVerDeg = deg;
        return true;
    }

    // 3D Balloon formats: CLIO 3D, EASE 3D, VACS 3D, MF 3D, MF 2D
    double phi = 0.0, theta = 0.0;
    bool parsed = false;
    if (opts.angleSyntax == AngleFileSyntax::CLIO3D) {
        QRegularExpression rx("([+-]?\\d+)\\s+([+-]?\\d+)$");
        auto m = rx.match(base);
        if (m.hasMatch()) {
            phi = m.captured(1).toDouble() / 100.0;
            theta = m.captured(2).toDouble() / 100.0;
            parsed = true;
        }
    } else if (opts.angleSyntax == AngleFileSyntax::EASE3D) {
        QRegularExpression rx("IR(\\d{3})(\\d{3})", QRegularExpression::CaseInsensitiveOption);
        auto m = rx.match(base);
        if (m.hasMatch()) {
            phi = m.captured(1).toDouble();
            theta = m.captured(2).toDouble();
            parsed = true;
        }
    } else if (opts.angleSyntax == AngleFileSyntax::VACS3D) {
        QRegularExpression rx("Phi([+-]?\\d+)Theta([+-]?\\d+)", QRegularExpression::CaseInsensitiveOption);
        auto m = rx.match(base);
        if (m.hasMatch()) {
            phi = m.captured(1).toDouble();
            theta = m.captured(2).toDouble();
            parsed = true;
        }
    } else if (opts.angleSyntax == AngleFileSyntax::MF3D || opts.angleSyntax == AngleFileSyntax::MF2D) {
        QRegularExpression rx("V([+-]?\\d+)H([+-]?\\d+)", QRegularExpression::CaseInsensitiveOption);
        auto m = rx.match(base);
        if (m.hasMatch()) {
            double v = m.captured(1).toDouble();
            double h = m.captured(2).toDouble();
            if (opts.angleSyntax == AngleFileSyntax::MF2D) {
                if (std::abs(v) < 1e-6) { phi = 0.0; theta = h; parsed = true; }
                else if (std::abs(h) < 1e-6) { phi = 90.0; theta = v; parsed = true; }
            } else {
                phi = v;
                theta = h;
                parsed = true;
            }
        }
    }

    if (!parsed) return false;
    if (opts.swapPlanes) phi += 90.0;
    phi = wrapDeg360(phi);
    if (std::abs(std::abs(phi) - 180.0) < 1.0) {
        phi = 0.0;
        theta = -theta;
    } else if (std::abs(phi + 90.0) < 1.0) {
        phi = 90.0;
        theta = -theta;
    } else if (std::abs(phi - 270.0) < 1.0) {
        phi = 90.0;
        theta = -theta;
    }
    theta = wrapDeg360(theta);
    if (std::abs(phi) < 1.0) {
        outIsHor = true;
        outHorDeg = theta;
        outVerDeg = 0.0;
        return true;
    }
    if (std::abs(phi - 90.0) < 1.0) {
        outIsHor = false;
        outHorDeg = 0.0;
        outVerDeg = theta;
        return true;
    }
    return false;
}

ComplexSpectrum ResponseData::makeFlatSpl(double splDb) {
    double mag = std::pow(10.0, splDb / 20.0);
    return ComplexSpectrum(FrequencyGrid::kNumPoints, std::complex<double>(mag, 0.0));
}

ComplexSpectrum ResponseData::makeFlatImpedance(double zOhm) {
    return ComplexSpectrum(FrequencyGrid::kNumPoints, std::complex<double>(std::max(0.01, zOhm), 0.0));
}

ComplexSpectrum ResponseData::interpolateToGrid(const MeasuredResponse& resp, bool isImpedance) {
    const auto& grid = FrequencyGrid::instance();
    ComplexSpectrum out(grid.size(), std::complex<double>(1.0, 0.0));
    if (resp.rawFreqs.empty()) return out;

    // Sort indices by frequency just in case
    std::vector<size_t> idx(resp.rawFreqs.size());
    for (size_t i = 0; i < idx.size(); ++i) idx[i] = i;
    std::sort(idx.begin(), idx.end(), [&](size_t a, size_t b) {
        return resp.rawFreqs[a] < resp.rawFreqs[b];
    });

    std::vector<double> f(idx.size()), mag(idx.size()), phaUnwrapped(idx.size());
    for (size_t i = 0; i < idx.size(); ++i) {
        f[i] = resp.rawFreqs[idx[i]];
        mag[i] = isImpedance ? resp.rawMag[idx[i]] : std::pow(10.0, resp.rawMag[idx[i]] / 20.0);
        double p = resp.rawPhase[idx[i]] * kDegToRad;
        if (i > 0) {
            double dp = p - phaUnwrapped[i - 1];
            while (dp > M_PI) { p -= kTwoPi; dp -= kTwoPi; }
            while (dp < -M_PI) { p += kTwoPi; dp += kTwoPi; }
        }
        phaUnwrapped[i] = p;
    }

    for (int k = 0; k < grid.size(); ++k) {
        double fk = grid.freq(k);
        if (fk <= f.front()) {
            out[k] = std::polar(mag.front(), phaUnwrapped.front());
        } else if (fk >= f.back()) {
            out[k] = std::polar(mag.back(), phaUnwrapped.back());
        } else {
            auto it = std::lower_bound(f.begin(), f.end(), fk);
            size_t i1 = static_cast<size_t>(std::distance(f.begin(), it));
            size_t i0 = (i1 > 0) ? i1 - 1 : 0;
            double lf0 = std::log(f[i0]);
            double lf1 = std::log(f[i1]);
            double t = (lf1 > lf0) ? (std::log(fk) - lf0) / (lf1 - lf0) : 0.0;
            double m = mag[i0] * (1.0 - t) + mag[i1] * t;
            double ph = phaUnwrapped[i0] * (1.0 - t) + phaUnwrapped[i1] * t;
            out[k] = std::polar(m, ph);
        }
    }
    return out;
}

ComplexSpectrum ResponseData::applySmoothing(const ComplexSpectrum& spec, SmoothingType smoothing) {
    if (smoothing == SmoothingType::None || spec.empty()) return spec;
    double oct = 1.0 / 6.0;
    switch (smoothing) {
        case SmoothingType::Oct24: oct = 1.0 / 24.0; break;
        case SmoothingType::Oct12: oct = 1.0 / 12.0; break;
        case SmoothingType::Oct6:  oct = 1.0 / 6.0; break;
        case SmoothingType::Oct3:  oct = 1.0 / 3.0; break;
        case SmoothingType::Oct2:  oct = 1.0 / 2.0; break;
        default: return spec;
    }

    int halfWin = static_cast<int>(std::round(0.5 * oct * FrequencyGrid::kPointsPerOctave));
    if (halfWin < 1) return spec;

    int n = static_cast<int>(spec.size());
    std::vector<double> logMag(n);
    for (int i = 0; i < n; ++i) {
        logMag[i] = 20.0 * std::log10(std::max(1e-12, std::abs(spec[i])));
    }
    std::vector<double> unwrapped = unwrapPhaseRad(spec);

    ComplexSpectrum out(n);
    for (int i = 0; i < n; ++i) {
        int lo = std::max(0, i - halfWin);
        int hi = std::min(n - 1, i + halfWin);
        double wSum = 0.0, mSum = 0.0, pSum = 0.0;
        for (int j = lo; j <= hi; ++j) {
            // Raised cosine (Hann-like) smoothing window
            double d = static_cast<double>(j - i) / (halfWin + 1);
            double w = 0.5 * (1.0 + std::cos(M_PI * d));
            mSum += w * logMag[j];
            pSum += w * unwrapped[j];
            wSum += w;
        }
        double mDb = (wSum > 0.0) ? (mSum / wSum) : logMag[i];
        double ph = (wSum > 0.0) ? (pSum / wSum) : unwrapped[i];
        out[i] = std::polar(std::pow(10.0, mDb / 20.0), ph);
    }
    return out;
}

void ResponseData::fft(std::vector<std::complex<double>>& data, bool inverse) {
    const size_t n = data.size();
    if (n <= 1) return;

    // Bit-reversal permutation
    size_t j = 0;
    for (size_t i = 1; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(data[i], data[j]);
    }

    for (size_t len = 2; len <= n; len <<= 1) {
        double ang = kTwoPi / static_cast<double>(len) * (inverse ? 1.0 : -1.0);
        std::complex<double> wlen(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> w(1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k) {
                auto u = data[i + k];
                auto v = data[i + k + len / 2] * w;
                data[i + k] = u + v;
                data[i + k + len / 2] = u - v;
                w *= wlen;
            }
        }
    }

    if (inverse) {
        for (auto& x : data) x /= static_cast<double>(n);
    }
}

std::vector<double> ResponseData::extractMinimumPhaseRad(const std::vector<double>& magDb) {
    // Exact Bode gain-phase integral on uniform log-frequency grid (48 pts/oct):
    // phi(u0) = (1/pi) * integral( (d ln|H|/du) * ln(coth(|u - u0|/2)) du )
    int n = static_cast<int>(magDb.size());
    if (n < 2) return std::vector<double>(n, 0.0);

    const double du = std::log(2.0) / FrequencyGrid::kPointsPerOctave;
    const double dbToNp = std::log(10.0) / 20.0;

    // Extend log-magnitude linearly outside [0, n-1] by ~10 octaves (480 pts each side)
    // using the local boundary slope so high-freq/low-freq rolloff integrates accurately.
    const int pad = 480;
    const int total = n + 2 * pad;
    std::vector<double> lnMag(total);
    for (int i = 0; i < n; ++i) lnMag[pad + i] = magDb[i] * dbToNp;

    double slopeLow = (lnMag[pad + 1] - lnMag[pad]) / du;
    double slopeHigh = (lnMag[pad + n - 1] - lnMag[pad + n - 2]) / du;
    for (int k = 1; k <= pad; ++k) {
        lnMag[pad - k] = lnMag[pad] - k * du * slopeLow;
        lnMag[pad + n - 1 + k] = lnMag[pad + n - 1] + k * du * slopeHigh;
    }

    // Derivative d(ln|H|)/du on padded grid
    std::vector<double> deriv(total, 0.0);
    for (int i = 1; i < total - 1; ++i) {
        deriv[i] = (lnMag[i + 1] - lnMag[i - 1]) / (2.0 * du);
    }
    deriv[0] = slopeLow;
    deriv[total - 1] = slopeHigh;

    // Precompute Bode kernel K[d] = (1/pi) * ln(coth(|d*du|/2)) * du for d in [0..pad]
    std::vector<double> kernel(pad + 1, 0.0);
    // Analytic integral over [-du/2, +du/2] of ln(coth(|u|/2)) ~ du * (1 + ln(4/du))
    kernel[0] = du * (1.0 + std::log(4.0 / du));
    double kSum = kernel[0];
    for (int d = 1; d <= pad; ++d) {
        double u = d * du;
        double val = std::log(1.0 / std::tanh(u * 0.5)) * du;
        kernel[d] = val;
        kSum += 2.0 * val;
    }
    // Normalize exact integral sum to pi^2 / 2 so constant -1 slope yields exact -pi/2
    double norm = (M_PI * M_PI * 0.5) / kSum;
    for (double& v : kernel) v *= norm / M_PI;

    std::vector<double> phase(n, 0.0);
    for (int i = 0; i < n; ++i) {
        int c = pad + i;
        double acc = kernel[0] * deriv[c];
        for (int d = 1; d <= pad; ++d) {
            acc += kernel[d] * (deriv[c - d] + deriv[c + d]);
        }
        phase[i] = acc;
    }
    return phase;
}

ComplexSpectrum ResponseData::makeMinimumPhase(const ComplexSpectrum& spec) {
    int n = static_cast<int>(spec.size());
    if (n == 0) return {};
    std::vector<double> magDb(n);
    std::vector<double> magLin(n);
    for (int i = 0; i < n; ++i) {
        magLin[i] = std::abs(spec[i]);
        magDb[i] = 20.0 * std::log10(std::max(1e-12, magLin[i]));
    }
    auto ph = extractMinimumPhaseRad(magDb);
    ComplexSpectrum out(n);
    for (int i = 0; i < n; ++i) {
        out[i] = std::polar(magLin[i], ph[i]);
    }
    return out;
}

std::vector<double> ResponseData::unwrapPhaseRad(const ComplexSpectrum& spec) {
    int n = static_cast<int>(spec.size());
    std::vector<double> out(n, 0.0);
    for (int i = 0; i < n; ++i) {
        double p = std::arg(spec[i]);
        if (i > 0) {
            double dp = p - out[i - 1];
            while (dp > M_PI) { p -= kTwoPi; dp -= kTwoPi; }
            while (dp < -M_PI) { p += kTwoPi; dp += kTwoPi; }
        }
        out[i] = p;
    }
    return out;
}

std::vector<double> ResponseData::computeGroupDelayMs(const ComplexSpectrum& spec) {
    const auto& grid = FrequencyGrid::instance();
    int n = static_cast<int>(spec.size());
    std::vector<double> gd(n, 0.0);
    if (n < 2) return gd;
    auto ph = unwrapPhaseRad(spec);
    for (int i = 0; i < n; ++i) {
        int i0 = std::max(0, i - 1);
        int i1 = std::min(n - 1, i + 1);
        double dw = kTwoPi * (grid.freq(i1) - grid.freq(i0));
        double dph = ph[i1] - ph[i0];
        gd[i] = (dw > 0.0) ? (-dph / dw) * 1000.0 : 0.0;
    }
    return gd;
}

} // namespace vtx
