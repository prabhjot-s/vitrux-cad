#include "DiffractionSim.h"
#include <QFile>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <algorithm>
#include <cmath>

namespace vtx {

namespace {
constexpr double kTwoPi = 2.0 * M_PI;
constexpr double kDegToRad = M_PI / 180.0;
constexpr double kC0Mm = 344000.0;
using cpx = std::complex<double>;

double j1Bessel(double x) {
    // 1st-order Bessel function J1(x) via std::cyl_bessel_j (C++17) or series/asymptotic
    double ax = std::abs(x);
    if (ax < 1e-8) return 0.0;
    if (ax < 8.0) {
        double y = x * x;
        double ans1 = x * (72362614232.0 + y * (-7895059235.0 + y * (242396853.1 +
                      y * (-2972611.439 + y * (15704.48260 + y * (-30.16036606))))));
        double ans2 = 144725228442.0 + y * (2300535178.0 + y * (18583304.74 +
                      y * (99447.43394 + y * (376.9991397 + y * 1.0))));
        return ans1 / ans2;
    }
    double z = 8.0 / ax;
    double y = z * z;
    double xx = ax - 2.356194491;
    double ans1 = 1.0 + y * (0.183105e-2 + y * (-0.3516396496e-4 + y * (0.2457520174e-5 + y * (-0.240337019e-6))));
    double ans2 = 0.04687499995 + y * (-0.2002690873e-3 + y * (0.8449199096e-5 + y * (-0.88228987e-6 + y * 0.105787412e-6)));
    double ans = std::sqrt(0.636619772 / ax) * (std::cos(xx) * ans1 - z * std::sin(xx) * ans2);
    return (x < 0.0) ? -ans : ans;
}

double raySegmentDist(QPointF o, double dx, double dy, QPointF a, QPointF b) {
    double sx = b.x() - a.x();
    double sy = b.y() - a.y();
    double denom = dx * sy - dy * sx;
    if (std::abs(denom) < 1e-9) return 1e9;
    double qx = a.x() - o.x();
    double qy = a.y() - o.y();
    double t = (qx * sy - qy * sx) / denom;
    double u = (qx * dy - qy * dx) / denom;
    if (t > 0.5 && u >= -1e-6 && u <= 1.0 + 1e-6) return t;
    return 1e9;
}
} // namespace

void DiffractionSim::initDefaultBaffle(DiffractionConfig& cfg) {
    cfg.corners.clear();
    int nc = std::clamp(cfg.cornerCount, 3, 36);
    if (nc == 4) {
        cfg.corners = {{0, 0}, {cfg.widthMm, 0}, {cfg.widthMm, cfg.heightMm}, {0, cfg.heightMm}};
    } else {
        double rx = cfg.widthMm * 0.5;
        double ry = cfg.heightMm * 0.5;
        for (int i = 0; i < nc; ++i) {
            double ang = (kTwoPi * i) / nc - M_PI / 4.0;
            cfg.corners.emplace_back(rx + rx * std::cos(ang), ry + ry * std::sin(ang));
        }
    }
    cfg.drivers.clear();
    int nd = std::clamp(cfg.drvCount, 1, 50);
    double cx = cfg.widthMm * 0.5;
    double cy = cfg.heightMm * 0.35;
    double startY = cy - 0.5 * (nd - 1) * cfg.drvStepMm;
    for (int i = 0; i < nd; ++i) {
        cfg.drivers.emplace_back(cx, startY + i * cfg.drvStepMm);
    }
    cfg.micPos = cfg.drivers.empty() ? QPointF(cx, cy) : cfg.drivers[0];
}

DiffractionResult DiffractionSim::simulate(const DiffractionConfig& cfg, double horOverrideDeg, double verOverrideDeg) {
    DiffractionResult res;
    if (cfg.corners.size() < 3 || cfg.drivers.empty()) return res;

    const auto& g = FrequencyGrid::instance();
    const int nFreq = g.size();
    res.spectrum.resize(nFreq);
    res.magDb.resize(nFreq);
    res.phaseDeg.resize(nFreq);

    double horDeg = (horOverrideDeg < 1e8) ? horOverrideDeg : cfg.angleHorDeg;
    double verDeg = (verOverrideDeg < 1e8) ? verOverrideDeg : cfg.angleVerDeg;
    double dist = std::max(100.0, cfg.axisDistMm);
    double az = horDeg * kDegToRad;
    double el = verDeg * kDegToRad;

    // Mic 3D position relative to micPos on baffle (z = 0 plane, mic at z = +dist)
    double mx = cfg.micPos.x() + dist * std::cos(el) * std::sin(az);
    double my = cfg.micPos.y() + dist * std::sin(el);
    double mz = dist * std::cos(el) * std::cos(az);

    // Precompute 72 ray edge distances for each driver
    const int nRays = 72;
    struct EdgeRay { double dEdge; double dMic; QPointF edgePt; };
    std::vector<std::vector<EdgeRay>> drvRays(cfg.drivers.size());

    for (size_t di = 0; di < cfg.drivers.size(); ++di) {
        QPointF dc = cfg.drivers[di];
        drvRays[di].reserve(nRays);
        for (int ri = 0; ri < nRays; ++ri) {
            double ang = (kTwoPi * ri) / nRays;
            double dx = std::cos(ang);
            double dy = std::sin(ang);
            double bestD = 1e9;
            for (size_t ci = 0; ci < cfg.corners.size(); ++ci) {
                QPointF a = cfg.corners[ci];
                QPointF b = cfg.corners[(ci + 1) % cfg.corners.size()];
                bestD = std::min(bestD, raySegmentDist(dc, dx, dy, a, b));
            }
            if (bestD > 1e6) bestD = std::max(cfg.widthMm, cfg.heightMm) * 0.5;
            QPointF ep(dc.x() + bestD * dx, dc.y() + bestD * dy);
            double dMic = std::sqrt(std::pow(mx - ep.x(), 2) + std::pow(my - ep.y(), 2) + mz * mz);
            drvRays[di].push_back({bestD, dMic, ep});
        }
    }

    double radiusMm = cfg.circularDriver ? (cfg.drvWidthMm * 0.5) : std::sqrt(cfg.drvWidthMm * cfg.drvHeightMm / M_PI);
    double edgeRad = std::max(0.0, cfg.edgeRadiusMm);

    for (int fk = 0; fk < nFreq; ++fk) {
        double f = g.freq(fk);
        double k = kTwoPi * f / kC0Mm;
        double lambda = kC0Mm / f;
        cpx sumTotal(0.0, 0.0);

        for (size_t di = 0; di < cfg.drivers.size(); ++di) {
            QPointF dc = cfg.drivers[di];
            double vx = mx - dc.x();
            double vy = my - dc.y();
            double vz = mz;
            double dDirect = std::sqrt(vx * vx + vy * vy + vz * vz);
            double theta = std::acos(std::clamp(vz / std::max(1.0, dDirect), -1.0, 1.0));

            // Piston directivity
            double dirMag = 1.0;
            if (cfg.circularDriver) {
                double arg = k * radiusMm * std::sin(theta);
                dirMag = (std::abs(arg) < 1e-4) ? 1.0 : std::abs(2.0 * j1Bessel(arg) / arg);
            } else {
                double ax = k * (cfg.drvWidthMm * 0.5) * (vx / std::max(1.0, dDirect));
                double ay = k * (cfg.drvHeightMm * 0.5) * (vy / std::max(1.0, dDirect));
                double sx = (std::abs(ax) < 1e-4) ? 1.0 : std::sin(ax) / ax;
                double sy = (std::abs(ay) < 1e-4) ? 1.0 : std::sin(ay) / ay;
                dirMag = std::abs(sx * sy);
            }

            if (cfg.waveguideOn && f > cfg.wgCutoffHz) {
                double oct = std::log2(f / std::max(10.0, cfg.wgCutoffHz));
                double attDb = cfg.wgSlopeDbOct * oct * (std::min(90.0, theta * 180.0 / M_PI) / 90.0);
                dirMag *= std::pow(10.0, attDb / 20.0);
            }

            // Direct wave (0 dB reference at dist; half-space = 1.0, full-space diffraction adds secondary edge wave)
            // Classic Vanderkooy / Olson: 2pi = 1.0 (+6dB wrt 4pi), at LF diffraction cancels to 0.5 (0dB 4pi)
            cpx direct = (dist / std::max(1.0, dDirect)) * dirMag * std::polar(1.0, -k * (dDirect - dist));

            // Edge diffraction integral over 72 rays
            cpx edgeSum(0.0, 0.0);
            double edgeSmooth = cfg.idealEdge ? 1.0 : (1.0 / (1.0 + 0.35 * (edgeRad / std::max(1.0, lambda))));
            for (const auto& er : drvRays[di]) {
                double pathDiff = (er.dEdge + er.dMic) - dDirect;
                double dRatio = dDirect / std::max(1.0, er.dEdge + er.dMic);
                // Weight per ray: -0.5 / nRays at LF, tapering as edge distance > wavelength
                double kaEdge = k * radiusMm * 0.25;
                double radAtten = 1.0 / (1.0 + kaEdge * kaEdge * 0.35);
                edgeSum += (-0.5 / nRays) * edgeSmooth * radAtten * dRatio * std::polar(1.0, -k * pathDiff);
            }

            cpx drvField = direct + edgeSum;
            if (cfg.openBaffle) {
                // Dipole front-to-back cancellation across baffle path
                double avgPath = 0.0;
                for (const auto& er : drvRays[di]) avgPath += er.dEdge;
                avgPath /= nRays;
                drvField *= (1.0 - std::polar(0.95, -k * (2.0 * avgPath)));
            }
            sumTotal += drvField;
        }

        sumTotal /= static_cast<double>(cfg.drivers.size());

        // Floor / Wall reflections
        if (cfg.floorOn || cfg.wallOn) {
            cpx base = sumTotal;
            double absLin = std::pow(10.0, -cfg.absorptionDb / 20.0);
            if (cfg.floorOn) {
                double dy = 2.0 * std::abs(cfg.floorYMm - cfg.micPos.y());
                double path = std::hypot(dist, dy);
                sumTotal += base * absLin * (dist / path) * std::polar(1.0, -k * (path - dist));
            }
            if (cfg.wallOn) {
                double dx = 2.0 * std::abs(cfg.wallXMm - cfg.micPos.x());
                double path = std::hypot(dist, dx);
                sumTotal += base * absLin * (dist / path) * std::polar(1.0, -k * (path - dist));
            }
        }

        if (cfg.fullSpace && cfg.hasHalfSpace && cfg.halfSpaceResp.gridComplex.size() == static_cast<size_t>(nFreq)) {
            sumTotal *= cfg.halfSpaceResp.gridComplex[fk];
        } else if (!cfg.fullSpace) {
            // Normalize cabinet impact so LF 4pi = 0 dB and HF 2pi = +6 dB (matching diffraction_tool.png)
            sumTotal *= 2.0;
        }

        res.spectrum[fk] = sumTotal;
        res.magDb[fk] = 20.0 * std::log10(std::max(1e-12, std::abs(sumTotal)));
        res.phaseDeg[fk] = std::arg(sumTotal) * 180.0 / M_PI;
    }

    res.valid = true;
    return res;
}

bool DiffractionSim::saveVxb(const QString& path, const DiffractionConfig& cfg) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    QXmlStreamWriter w(&f);
    w.setAutoFormatting(true);
    w.writeStartDocument();
    w.writeStartElement("BAFFLE");
    w.writeTextElement("Width", QString::number(cfg.widthMm));
    w.writeTextElement("Height", QString::number(cfg.heightMm));
    w.writeTextElement("EdgeRadius", QString::number(cfg.edgeRadiusMm));
    w.writeTextElement("IdealEdge", cfg.idealEdge ? "True" : "False");
    w.writeTextElement("OpenBaffle", cfg.openBaffle ? "True" : "False");
    w.writeTextElement("MicX", QString::number(cfg.micPos.x()));
    w.writeTextElement("MicY", QString::number(cfg.micPos.y()));
    for (const auto& c : cfg.corners) {
        w.writeStartElement("CORNER");
        w.writeTextElement("X", QString::number(c.x()));
        w.writeTextElement("Y", QString::number(c.y()));
        w.writeEndElement();
    }
    for (const auto& d : cfg.drivers) {
        w.writeStartElement("DRIVER");
        w.writeTextElement("X", QString::number(d.x()));
        w.writeTextElement("Y", QString::number(d.y()));
        w.writeEndElement();
    }
    w.writeEndElement();
    w.writeEndDocument();
    return true;
}

bool DiffractionSim::loadVxb(const QString& path, DiffractionConfig& cfg) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
    QXmlStreamReader r(&f);
    std::vector<QPointF> corners, drvs;
    while (!r.atEnd()) {
        r.readNext();
        if (!r.isStartElement()) continue;
        QString n = r.name().toString();
        if (n == "Width") cfg.widthMm = r.readElementText().toDouble();
        else if (n == "Height") cfg.heightMm = r.readElementText().toDouble();
        else if (n == "EdgeRadius") cfg.edgeRadiusMm = r.readElementText().toDouble();
        else if (n == "IdealEdge") cfg.idealEdge = (r.readElementText() == "True");
        else if (n == "OpenBaffle") cfg.openBaffle = (r.readElementText() == "True");
        else if (n == "MicX") cfg.micPos.setX(r.readElementText().toDouble());
        else if (n == "MicY") cfg.micPos.setY(r.readElementText().toDouble());
        else if (n == "CORNER") {
            double x = 0, y = 0;
            while (!(r.isEndElement() && r.name() == u"CORNER") && !r.atEnd()) {
                r.readNext();
                if (!r.isStartElement()) continue;
                if (r.name() == u"X") x = r.readElementText().toDouble();
                else if (r.name() == u"Y") y = r.readElementText().toDouble();
            }
            corners.emplace_back(x, y);
        } else if (n == "DRIVER") {
            double x = 0, y = 0;
            while (!(r.isEndElement() && r.name() == u"DRIVER") && !r.atEnd()) {
                r.readNext();
                if (!r.isStartElement()) continue;
                if (r.name() == u"X") x = r.readElementText().toDouble();
                else if (r.name() == u"Y") y = r.readElementText().toDouble();
            }
            drvs.emplace_back(x, y);
        }
    }
    if (corners.size() >= 3) cfg.corners = corners;
    if (!drvs.empty()) cfg.drivers = drvs;
    return true;
}

} // namespace vtx
