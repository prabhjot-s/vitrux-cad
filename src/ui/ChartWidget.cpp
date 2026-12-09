#include "ChartWidget.h"
#include "Theme.h"
#include "dsp/FrequencyGrid.h"
#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace vtx {

namespace {
constexpr double kDegToRad = M_PI / 180.0;

QString formatFreqTick(double f) {
    if (f >= 1000.0) {
        double k = f / 1000.0;
        if (std::abs(k - std::round(k)) < 0.05) return QString::number(static_cast<int>(std::round(k))) + "k";
        return QString::number(k, 'f', 1) + "k";
    }
    if (std::abs(f - 20.0) < 0.1) return "20Hz";
    return QString::number(static_cast<int>(std::round(f)));
}
} // namespace

ChartWidget::ChartWidget(ChartKind kind, QWidget* parent)
    : QWidget(parent), kind_(kind) {
    setMouseTracking(true);
    setMinimumSize(180, 130);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    optsSnap_ = AppOptions{};
    projSnap_ = ProjectData::createDefault();
    resetDefaultTraceStyles();
}

void ChartWidget::setKind(ChartKind k) {
    kind_ = k;
    styleOverrides_.clear();
    resetDefaultTraceStyles();
    rebuildSeries();
    computeAutoRanges();
    update();
}

void ChartWidget::resetDefaultTraceStyles() {
    styleOverrides_.clear();
    if (kind_ == ChartKind::SPL) {
        splShowNormalPhase_ = true;
        splShowMinPhase_ = false;
        splShowExcessPhase_ = false;
    } else if (kind_ == ChartKind::GDPhase) {
        gdShowNormalGd_ = true;
        gdShowExcessGd_ = false;
        gdShowNormalPhase_ = true;
    } else if (kind_ == ChartKind::PowerDI) {
        ctaMode_ = CtaViewMode::Basic;
        ctaShowPIR_ = true;
    }
    rebuildSeries();
    update();
}

TraceStyle ChartWidget::styleForKey(const QString& key, const QString& defDesc, QColor defCol,
                                    int defW, DashStyleType defDash, bool defShow) const {
    auto it = styleOverrides_.find(key);
    if (it != styleOverrides_.end()) return it->second;
    TraceStyle ts;
    ts.key = key;
    ts.description = defDesc;
    ts.color = defCol;
    ts.lineWidth = defW;
    ts.dashStyle = defDash;
    ts.show = defShow;
    return ts;
}

void ChartWidget::updateData(const ProjectData& proj, const AppOptions& opts, const SimulationResult& sim,
                             int selectedActivePartIdx) {
    projSnap_ = proj;
    optsSnap_ = opts;
    simSnap_ = sim;
    selectedPartIdx_ = selectedActivePartIdx;
    manualSpan_ = proj.splSpan > 0 ? proj.splSpan : opts.splSpan;
    rebuildSeries();
    computeAutoRanges();
    update();
}

void ChartWidget::adjustYMax(double delta) {
    customYMax_ = true;
    manualYMax_ += delta;
    computeAutoRanges();
    update();
}

void ChartWidget::adjustYSpan(double newSpan) {
    manualSpan_ = std::clamp(newSpan, 10.0, 120.0);
    computeAutoRanges();
    update();
}

void ChartWidget::rebuildSeries() {
    series_.clear();
    const auto& grid = FrequencyGrid::instance();
    const auto& freqs = grid.freqs();
    const auto& th = Theme::colors();
    if (!simSnap_.valid) return;

    auto add = [&](const QString& key, const QString& desc, const std::vector<double>& vals,
                   QColor defCol, int defW, DashStyleType defDash, bool defShow, bool rightAxis = false) {
        auto st = styleForKey(key, desc, defCol, defW, defDash, defShow);
        PlottedSeries ps;
        ps.key = key;
        ps.description = st.description;
        ps.color = st.color;
        ps.lineWidth = st.lineWidth;
        ps.dashStyle = st.dashStyle;
        ps.show = st.show;
        ps.useRightAxis = rightAxis;
        ps.freqs = freqs;
        ps.values = vals;
        series_.push_back(std::move(ps));
    };

    if (kind_ == ChartKind::SPL) {
        add("PhaseM", "Minimum phase", simSnap_.minPhaseDeg, QColor(0, 255, 0), 1, DashStyleType::Solid, splShowMinPhase_, true);
        add("PhaseX", "Excess phase", simSnap_.excessPhaseDeg, QColor(70, 130, 180), 1, DashStyleType::Solid, splShowExcessPhase_, true);
        add("PhaseN", "Normal phase", simSnap_.normalPhaseDeg, Qt::gray, 1, DashStyleType::Solid, splShowNormalPhase_, true);
        for (const auto& dr : simSnap_.driverResults) {
            if (!dr.hidden) {
                add("D_" + dr.label, "D " + dr.label + " magnitude", dr.splDb, dr.color, dr.width, dr.dash, true, false);
            }
        }
        add("LW", "Listening Window", simSnap_.cta.listeningWindow, QColor(154, 205, 50), 2, DashStyleType::Solid, false, false);
        add("ONref", "On-axis", simSnap_.totalSplDb, th.onAxisLine, 2, DashStyleType::Solid, true, false);

        // Target curve
        std::vector<double> targ(grid.size());
        double lf0 = std::log2(std::max(5.0, projSnap_.target.splStartHz));
        double lf1 = std::log2(std::max(10.0, projSnap_.target.splEndHz));
        for (int i = 0; i < grid.size(); ++i) {
            double t = (std::abs(lf1 - lf0) > 1e-6) ? (std::log2(freqs[i]) - lf0) / (lf1 - lf0) : 0.0;
            targ[i] = projSnap_.target.splStartDb + t * (projSnap_.target.splEndDb - projSnap_.target.splStartDb);
        }
        add("Target", "Target", targ, Qt::magenta, 1, DashStyleType::Solid, projSnap_.target.showSplTarget, false);
    } else if (kind_ == ChartKind::GDPhase) {
        add("GDAlarm", "GD audibility alarm", simSnap_.gdAlarmMs, Qt::red, 1, DashStyleType::Dash, true, false);
        add("GDWarn", "GD audibility warning", simSnap_.gdWarnMs, QColor(255, 165, 0), 1, DashStyleType::Dash, true, false);
        add("PhaseN", "Normal phase", simSnap_.normalPhaseDeg, Qt::gray, 1, DashStyleType::Solid, gdShowNormalPhase_, true);
        for (const auto& dr : simSnap_.driverResults) {
            if (!dr.hidden) {
                add("DPha_" + dr.label, "D " + dr.label + " phase", dr.phaseDeg, dr.color, dr.width, dr.dash, true, true);
            }
        }
        add("GDX", "Excess group delay", simSnap_.excessGdMs, QColor(70, 130, 180), 2, DashStyleType::Solid, gdShowExcessGd_, false);
        add("GDN", "Normal group delay", simSnap_.normalGdMs, th.onAxisLine, 2, DashStyleType::Solid, gdShowNormalGd_, false);
    } else if (kind_ == ChartKind::PowerDI) {
        bool basic = (ctaMode_ == CtaViewMode::Basic);
        bool erOnly = (ctaMode_ == CtaViewMode::EarlyReflections);
        bool reflTot = (ctaMode_ == CtaViewMode::ReflectionTotals);
        auto normVec = [&](std::vector<double> v) {
            if (!ctaNormalized_) return v;
            for (size_t i = 0; i < v.size() && i < simSnap_.cta.onAxis.size(); ++i) v[i] -= simSnap_.cta.onAxis[i];
            return v;
        };

        if (erOnly) {
            add("ERfloor", "Floor Bounce", normVec(simSnap_.cta.floorBounce), QColor(30, 144, 255), 2, DashStyleType::Solid, true, false);
            add("ERceil", "Ceiling Bounce", normVec(simSnap_.cta.ceilingBounce), QColor(139, 69, 19), 2, DashStyleType::Solid, true, false);
            add("ERfront", "Front Wall Bounce", normVec(simSnap_.cta.frontWallBounce), QColor(218, 112, 214), 2, DashStyleType::Solid, true, false);
            add("ERside", "Side Wall Bounce", normVec(simSnap_.cta.sideWallBounce), QColor(255, 69, 0), 2, DashStyleType::Solid, true, false);
            add("ERrear", "Rear Wall Bounce", normVec(simSnap_.cta.rearWallBounce), QColor(0, 128, 0), 2, DashStyleType::Solid, true, false);
            add("ER", "Early Reflections", normVec(simSnap_.cta.earlyReflections), Qt::cyan, 2, DashStyleType::Solid, true, false);
        } else {
            if (reflTot) {
                add("ERver", "Vertical Reflections", normVec(simSnap_.cta.verReflections), QColor(184, 134, 11), 2, DashStyleType::Solid, true, false);
                add("ERDIver", "Vertical Reflections DI", simSnap_.cta.verReflectionsDI, QColor(128, 128, 0), 2, DashStyleType::Solid, true, true);
                add("ERhor", "Horizontal Reflections", normVec(simSnap_.cta.horReflections), QColor(0, 139, 139), 2, DashStyleType::Solid, true, false);
                add("ERDIhor", "Horizontal Reflections DI", simSnap_.cta.horReflectionsDI, QColor(128, 0, 128), 2, DashStyleType::Solid, true, true);
            }
            add("ER", "Early Reflections", normVec(simSnap_.cta.earlyReflections), QColor(0, 190, 200), 2, DashStyleType::Solid, basic, false);
            add("ERDI", "Early Reflections DI", simSnap_.cta.erdi, QColor(250, 128, 114), 2, DashStyleType::Solid, basic, true);
            add("SP", "Sound Power", normVec(simSnap_.cta.soundPower), Qt::blue, 2, DashStyleType::Solid, true, false);
            add("SPDI", "Sound Power DI", simSnap_.cta.spdi, Qt::red, 2, DashStyleType::Solid, true, true);
            if (simSnap_.cta.hasRoomReflections) {
                add("Room", "Room reflections (-10dB)", simSnap_.cta.roomReflectedSpl, QColor(255, 140, 0), 2, DashStyleType::Solid, true, false);
            } else if (ctaShowPIR_) {
                add("PIR", "Predicted In-Room", normVec(simSnap_.cta.predictedInRoom), QColor(255, 140, 0), 2, DashStyleType::Solid, true, false);
            }
            add("LW", "Listening Window", normVec(simSnap_.cta.listeningWindow), QColor(154, 205, 50), 2, DashStyleType::Solid, true, false);
            add("ONref", "On-axis", normVec(simSnap_.cta.onAxis), th.onAxisLine, 2, DashStyleType::Solid, true, false);
        }
    } else if (kind_ == ChartKind::Filter) {
        for (const auto& dr : simSnap_.driverResults) {
            if (!dr.hidden) {
                add("F_" + dr.label, "Filter " + dr.label, dr.filterDb, dr.color, dr.width, dr.dash, true, false);
            }
        }
        auto it = simSnap_.circuit.activePartTransfer.find(selectedPartIdx_);
        if (it != simSnap_.circuit.activePartTransfer.end()) {
            std::vector<double> magDb(grid.size()), phaDeg(grid.size());
            for (int i = 0; i < grid.size(); ++i) {
                magDb[i] = 20.0 * std::log10(std::max(1e-12, std::abs(it->second[i])));
                phaDeg[i] = std::arg(it->second[i]) * 180.0 / M_PI;
            }
            add("SelBlockMag", "Selected block mag", magDb, th.selection, 2, DashStyleType::Solid, true, false);
            add("SelBlockPha", "Selected block phase", phaDeg, th.selection, 1, DashStyleType::Dash, true, true);
        }
    } else if (kind_ == ChartKind::Impedance) {
        add("EPDR", "EPDR", simSnap_.epdrOhm, QColor(148, 0, 211), 1, DashStyleType::Solid, true, false);
        add("Phase", "Impedance phase", simSnap_.genZPhaseDeg, Qt::gray, 1, DashStyleType::Solid, true, true);
        add("Impedance", "Generator load Z", simSnap_.genZMag, th.onAxisLine, 2, DashStyleType::Solid, true, false);
    }

    // Append user/saved overlays for this chart
    QString cid = "SPL";
    if (kind_ == ChartKind::GDPhase) cid = "GDPhase";
    else if (kind_ == ChartKind::PowerDI) cid = "PowerDI";
    else if (kind_ == ChartKind::Filter) cid = "Filter";
    else if (kind_ == ChartKind::Impedance) cid = "Impedance";
    else if (kind_ == ChartKind::Directivity) cid = "Directivity";

    for (const auto& ov : projSnap_.overlays) {
        if (ov.chartId != cid) continue;
        PlottedSeries ps;
        ps.key = "OVL_" + ov.description;
        ps.description = ov.description;
        ps.show = ov.show;
        ps.isOverlay = true;
        ps.useRightAxis = ov.useRightAxis;
        ps.color = ov.color;
        ps.lineWidth = ov.lineWidth;
        ps.dashStyle = ov.dashStyle;
        ps.freqs = ov.freqs;
        ps.values = ov.useRightAxis && ov.hasRight ? ov.yRight : ov.yLeft;
        series_.push_back(std::move(ps));
    }
}

void ChartWidget::computeAutoRanges() {
    y2Min_ = -180.0;
    y2Max_ = 180.0;

    if (kind_ == ChartKind::SPL || kind_ == ChartKind::PowerDI || kind_ == ChartKind::Directivity) {
        double span = (manualSpan_ > 0) ? manualSpan_ : optsSnap_.splSpan;
        double ymax = 90.0;
        if (!projSnap_.splMaxAuto && kind_ != ChartKind::PowerDI) {
            ymax = projSnap_.splMaxManual;
        } else if (customYMax_) {
            ymax = manualYMax_;
        } else if (kind_ == ChartKind::Directivity && projSnap_.dirNormalized) {
            ymax = 8.0;
            span = std::max(span, 48.0);
        } else if (kind_ == ChartKind::PowerDI && ctaNormalized_) {
            ymax = 10.0;
        } else if (simSnap_.valid && !simSnap_.totalSplDb.empty()) {
            const auto& grid = FrequencyGrid::instance();
            int i0 = grid.nearestIndex(optsSnap_.xMin);
            int i1 = grid.nearestIndex(optsSnap_.xMax);
            double peak = -200.0;
            for (int i = i0; i <= i1; ++i) peak = std::max(peak, simSnap_.totalSplDb[i]);
            ymax = std::ceil((peak + 2.0) / 5.0) * 5.0;
            if (!std::isfinite(ymax)) ymax = 90.0;
        }
        yMax_ = ymax;
        yMin_ = ymax - span;

        if (kind_ == ChartKind::PowerDI) {
            // Right Y2 axis for Directivity Index shares span, with max = span - 5
            double majorStep = (span >= 60) ? 10.0 : 5.0;
            y2Max_ = span - majorStep;
            y2Min_ = y2Max_ - span;
        }
    } else if (kind_ == ChartKind::GDPhase) {
        double span = optsSnap_.gdSpan > 0 ? optsSnap_.gdSpan : 16.0;
        yMax_ = customYMax_ ? manualYMax_ : std::ceil(span * 0.75);
        yMin_ = yMax_ - span;
    } else if (kind_ == ChartKind::Filter) {
        yMax_ = customYMax_ ? manualYMax_ : optsSnap_.gainMax;
        yMin_ = yMax_ - optsSnap_.gainSpan;
    } else if (kind_ == ChartKind::Impedance) {
        yMax_ = customYMax_ ? manualYMax_ : optsSnap_.impMax;
        yMin_ = 0.0;
    }
}

QRect ChartWidget::plotRect() const {
    return QRect(44, 22, std::max(40, width() - 88), std::max(40, height() - 44));
}

double ChartWidget::freqToX(double f, const QRect& r) const {
    double f0 = std::max(5.0, optsSnap_.xMin);
    double f1 = std::max(f0 * 1.1, optsSnap_.xMax);
    double t = (std::log10(std::clamp(f, f0, f1)) - std::log10(f0)) / (std::log10(f1) - std::log10(f0));
    return r.left() + t * r.width();
}

double ChartWidget::xToFreq(double x, const QRect& r) const {
    double f0 = std::max(5.0, optsSnap_.xMin);
    double f1 = std::max(f0 * 1.1, optsSnap_.xMax);
    double t = std::clamp((x - r.left()) / std::max(1, r.width()), 0.0, 1.0);
    return std::pow(10.0, std::log10(f0) + t * (std::log10(f1) - std::log10(f0)));
}

double ChartWidget::valToY(double v, double vmin, double vmax, const QRect& r) const {
    double span = std::max(1e-6, vmax - vmin);
    double t = (v - vmin) / span;
    return r.bottom() - t * r.height();
}

double ChartWidget::yToVal(double y, double vmin, double vmax, const QRect& r) const {
    double t = (r.bottom() - y) / std::max(1, r.height());
    return vmin + t * (vmax - vmin);
}

Qt::PenStyle ChartWidget::toQtPen(DashStyleType d) const {
    switch (d) {
        case DashStyleType::Dash: return Qt::DashLine;
        case DashStyleType::DashDot: return Qt::DashDotLine;
        case DashStyleType::DashDotDot: return Qt::DashDotDotLine;
        case DashStyleType::Dot: return Qt::DotLine;
        default: return Qt::SolidLine;
    }
}

QColor ChartWidget::heatmapColor(double t, DirectivityPalette pal) const {
    t = std::clamp(t, 0.0, 1.0);
    if (pal == DirectivityPalette::Klippel) {
        // Dark blue -> cyan -> yellow -> orange -> dark red (no magenta)
        if (t < 0.25) {
            double u = t / 0.25;
            return QColor(0, static_cast<int>(u * 140), static_cast<int>(120 + u * 135));
        } else if (t < 0.5) {
            double u = (t - 0.25) / 0.25;
            return QColor(static_cast<int>(u * 180), static_cast<int>(140 + u * 115), static_cast<int>(255 * (1.0 - u)));
        } else if (t < 0.75) {
            double u = (t - 0.5) / 0.25;
            return QColor(static_cast<int>(180 + u * 75), static_cast<int>(255 - u * 120), 0);
        } else {
            double u = (t - 0.75) / 0.25;
            return QColor(static_cast<int>(255 - u * 100), static_cast<int>(135 * (1.0 - u)), 0);
        }
    }
    // Rainbow (VituixCAD classic: magenta -> blue -> cyan -> green -> yellow -> red)
    if (t < 0.2) {
        double u = t / 0.2;
        return QColor(static_cast<int>(255 * (1 - u)), 0, 255);
    } else if (t < 0.4) {
        double u = (t - 0.2) / 0.2;
        return QColor(0, static_cast<int>(255 * u), 255);
    } else if (t < 0.6) {
        double u = (t - 0.4) / 0.2;
        return QColor(0, 255, static_cast<int>(255 * (1 - u)));
    } else if (t < 0.8) {
        double u = (t - 0.6) / 0.2;
        return QColor(static_cast<int>(255 * u), 255, 0);
    } else {
        double u = (t - 0.8) / 0.2;
        return QColor(255, static_cast<int>(255 * (1 - u)), 0);
    }
}

void ChartWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    if (kind_ == ChartKind::Directivity) {
        paintDirectivityChart(p, rect(), false);
    } else {
        paintStandardChart(p, rect(), false, false);
    }
}

QPixmap ChartWidget::renderToPixmap(int width, int height, bool withLegend) const {
    QPixmap pm(width, height);
    pm.fill(Theme::colors().chartBg);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    if (kind_ == ChartKind::Directivity) {
        paintDirectivityChart(p, QRect(0, 0, width, height), true);
    } else {
        paintStandardChart(p, QRect(0, 0, width, height), true, withLegend);
    }
    return pm;
}

void ChartWidget::paintStandardChart(QPainter& p, const QRect& fullRect, bool forExport, bool withLegend) const {
    const auto& th = Theme::colors();
    p.fillRect(fullRect, th.chartBg);

    int legendW = withLegend ? 130 : 0;
    QRect r(fullRect.left() + 44, fullRect.top() + 22,
            std::max(40, fullRect.width() - 88 - legendW), std::max(40, fullRect.height() - 44));

    // Title
    QString title;
    switch (kind_) {
        case ChartKind::SPL: title = "SPL"; break;
        case ChartKind::GDPhase: title = "GD & Phase"; break;
        case ChartKind::PowerDI: title = (ctaMode_ == CtaViewMode::EarlyReflections) ? "Early Reflections" : "Power & DI"; break;
        case ChartKind::Filter: title = "Filter"; break;
        case ChartKind::Impedance: title = "Impedance"; break;
        default: title = "Directivity"; break;
    }
    QFont titleFont = p.font();
    titleFont.setPointSize(11);
    p.setFont(titleFont);
    p.setPen(th.text);
    p.drawText(QRect(r.left(), fullRect.top() + 2, r.width(), 18), Qt::AlignCenter, title);

    // Log-frequency grid
    double f0 = std::max(5.0, optsSnap_.xMin);
    double f1 = std::max(f0 * 1.1, optsSnap_.xMax);
    auto mapX = [&](double f) {
        double t = (std::log10(std::clamp(f, f0, f1)) - std::log10(f0)) / (std::log10(f1) - std::log10(f0));
        return r.left() + t * r.width();
    };
    auto mapY = [&](double v, double vmin, double vmax) {
        return r.bottom() - ((v - vmin) / std::max(1e-6, vmax - vmin)) * r.height();
    };

    QFont axisFont = p.font();
    axisFont.setPointSize(9);
    p.setFont(axisFont);

    for (int dec = 0; dec <= 5; ++dec) {
        double base = std::pow(10.0, dec);
        for (int mult = 1; mult <= 9; ++mult) {
            double f = base * mult;
            if (f < f0 * 0.999 || f > f1 * 1.001) continue;
            double x = mapX(f);
            bool major = (mult == 1 || mult == 2 || mult == 5);
            p.setPen(QPen(major ? th.gridMajor : th.gridMinor, 1.0));
            p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
            if (major && f >= f0 && f <= f1) {
                p.setPen(th.text);
                p.drawText(QRectF(x - 20, r.bottom() + 2, 40, 14), Qt::AlignCenter, formatFreqTick(f));
            }
        }
    }

    // Horizontal Y grid
    double ySpan = yMax_ - yMin_;
    double yStep = (ySpan >= 60.0) ? 10.0 : ((ySpan >= 25.0) ? 5.0 : 2.0);
    if (kind_ == ChartKind::GDPhase) yStep = (ySpan >= 24.0) ? 5.0 : 2.0;
    if (kind_ == ChartKind::Impedance) yStep = (yMax_ >= 50.0) ? 10.0 : 5.0;
    double yMinor = yStep / 5.0;

    for (double v = std::ceil(yMin_ / yMinor) * yMinor; v <= yMax_ + 1e-6; v += yMinor) {
        double y = mapY(v, yMin_, yMax_);
        bool isMajor = std::abs(std::fmod(std::abs(v), yStep)) < 1e-4 ||
                       std::abs(std::fmod(std::abs(v), yStep) - yStep) < 1e-4;
        p.setPen(QPen(isMajor ? th.gridMajor : th.gridMinor, 1.0));
        p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        if (isMajor) {
            p.setPen(th.text);
            p.drawText(QRectF(fullRect.left() + 2, y - 7, 38, 14), Qt::AlignRight | Qt::AlignVCenter,
                       QString::number(static_cast<int>(std::llround(v))));
        }
    }

    // Left & Right Axis units
    QString y1Unit = (kind_ == ChartKind::GDPhase) ? "ms" : (kind_ == ChartKind::Impedance ? "ohm" : "dB");
    QString y2Unit = (kind_ == ChartKind::PowerDI) ? "dB" : "deg";
    p.setPen(th.text);
    p.drawText(QRectF(fullRect.left() + 4, fullRect.top() + 4, 38, 14), Qt::AlignRight, y1Unit);
    if (kind_ != ChartKind::Filter || selectedPartIdx_ >= 0) {
        p.drawText(QRectF(r.right() + 4, fullRect.top() + 4, 38, 14), Qt::AlignLeft, y2Unit);
    }

    // Right Y2 labels
    if (kind_ == ChartKind::PowerDI) {
        double diStep = (ySpan >= 60.0) ? 10.0 : 5.0;
        for (double v = std::ceil(y2Min_ / diStep) * diStep; v <= y2Max_ + 1e-6; v += diStep) {
            double y = mapY(v, y2Min_, y2Max_);
            p.drawText(QRectF(r.right() + 4, y - 7, 38, 14), Qt::AlignLeft | Qt::AlignVCenter,
                       QString::number(static_cast<int>(std::llround(v))));
        }
    } else if (kind_ == ChartKind::SPL || kind_ == ChartKind::GDPhase || kind_ == ChartKind::Impedance ||
               (kind_ == ChartKind::Filter && selectedPartIdx_ >= 0)) {
        for (int deg = -180; deg <= 180; deg += 45) {
            double y = mapY(deg, -180.0, 180.0);
            p.drawText(QRectF(r.right() + 4, y - 7, 38, 14), Qt::AlignLeft | Qt::AlignVCenter,
                       QString::number(deg));
        }
    }

    // Border box
    p.setPen(QPen(th.text, 1.0));
    p.drawRect(r);

    // Plot curves clipped to r
    p.save();
    p.setClipRect(r);

    // CTA-2034 Slope target zones
    if (kind_ == ChartKind::PowerDI && ctaShowSlopeZones_) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(180, 220, 255, 55));
        double x100 = mapX(100.0), x16k = mapX(16000.0);
        double yTop = mapY(yMax_ - 3.0, yMin_, yMax_);
        double yBot = mapY(yMax_ - 12.0, yMin_, yMax_);
        p.drawRect(QRectF(x100, yTop, x16k - x100, yBot - yTop));
    }

    for (size_t si = 0; si < series_.size(); ++si) {
        const auto& s = series_[si];
        if (!s.show || s.freqs.size() < 2 || s.values.size() != s.freqs.size()) continue;
        int w = (static_cast<int>(si) == selectedSeriesIdx_) ? s.lineWidth + 1 : s.lineWidth;
        p.setPen(QPen(s.color, w, toQtPen(s.dashStyle)));

        QPainterPath path;
        bool started = false;
        double prevY = 0.0;
        double vmin = s.useRightAxis ? y2Min_ : yMin_;
        double vmax = s.useRightAxis ? y2Max_ : yMax_;
        for (size_t i = 0; i < s.freqs.size(); ++i) {
            double f = s.freqs[i];
            if (f < f0 * 0.9 || f > f1 * 1.1) continue;
            double val = s.values[i];
            if (!std::isfinite(val)) { started = false; continue; }
            double x = mapX(f);
            double y = mapY(val, vmin, vmax);
            // Break phase wrap vertical jumps on degree axes
            if (started && s.useRightAxis && kind_ != ChartKind::PowerDI && std::abs(val - prevY) > 180.0) {
                started = false;
            }
            if (!started) {
                path.moveTo(x, y);
                started = true;
            } else {
                path.lineTo(x, y);
            }
            prevY = val;
        }
        p.drawPath(path);
    }

    // CTA-2034 Data labels
    if (kind_ == ChartKind::PowerDI && ctaShowDataLabels_ && simSnap_.valid) {
        QString txt = QString("ON: %1 dB/oct, SM %2\nLW: %3 dB/oct, SM %4\nPIR: %5 dB/oct, SM %6\nSP: %7 dB/oct, SM %8")
                          .arg(simSnap_.cta.onSlope, 0, 'f', 2).arg(simSnap_.cta.onSM, 0, 'f', 2)
                          .arg(simSnap_.cta.lwSlope, 0, 'f', 2).arg(simSnap_.cta.lwSM, 0, 'f', 2)
                          .arg(simSnap_.cta.pirSlope, 0, 'f', 2).arg(simSnap_.cta.pirSM, 0, 'f', 2)
                          .arg(simSnap_.cta.spSlope, 0, 'f', 2).arg(simSnap_.cta.spSM, 0, 'f', 2);
        p.setPen(th.text);
        p.drawText(r.adjusted(6, 4, -6, -4), Qt::AlignLeft | Qt::AlignTop, txt);
    }

    // Hover crosshair & readout
    if (!forExport && hovering_ && r.contains(hoverPos_)) {
        p.setPen(QPen(QColor(120, 120, 120, 160), 1.0, Qt::DotLine));
        p.drawLine(hoverPos_.x(), r.top(), hoverPos_.x(), r.bottom());
        p.drawLine(r.left(), hoverPos_.y(), r.right(), hoverPos_.y());
        double fh = xToFreq(hoverPos_.x(), r);
        double yh = yToVal(hoverPos_.y(), yMin_, yMax_, r);
        QString label = QString("%1 Hz, %2 %3").arg(std::llround(fh)).arg(yh, 0, 'f', 1).arg(y1Unit);
        QRect box(std::min(hoverPos_.x() + 8, r.right() - 120), std::max(r.top() + 4, hoverPos_.y() - 20), 116, 16);
        p.fillRect(box, QColor(255, 255, 235, 230));
        p.setPen(Qt::black);
        p.drawRect(box);
        p.drawText(box, Qt::AlignCenter, label);
    }
    p.restore();

    // Legend for exported single image
    if (withLegend) {
        int lx = r.right() + 48;
        int ly = r.top() + 4;
        for (const auto& s : series_) {
            if (!s.show) continue;
            p.setPen(QPen(s.color, s.lineWidth, toQtPen(s.dashStyle)));
            p.drawLine(lx, ly + 6, lx + 16, ly + 6);
            p.setPen(th.text);
            p.drawText(QRect(lx + 20, ly, 105, 14), Qt::AlignLeft | Qt::AlignVCenter, s.description);
            ly += 16;
            if (ly > r.bottom() - 14) break;
        }
    }
}

void ChartWidget::paintDirectivityChart(QPainter& p, const QRect& fullRect, bool forExport) const {
    const auto& th = Theme::colors();
    p.fillRect(fullRect, th.chartBg);

    QRect r(fullRect.left() + 44, fullRect.top() + 22,
            std::max(40, fullRect.width() - 88), std::max(40, fullRect.height() - 44));

    QString plane = projSnap_.dirVertical ? "ver" : "hor";
    QString title = QString("Directivity (%1)").arg(plane);
    if (projSnap_.dirMode == DirectivityChartMode::Waterfall && projSnap_.dirNegativeFront) {
        title = QString("Directivity (%1, neg front)").arg(plane);
    }
    QFont tf = p.font();
    tf.setPointSize(11);
    p.setFont(tf);
    p.setPen(th.text);
    p.drawText(QRect(r.left(), fullRect.top() + 2, r.width(), 18), Qt::AlignCenter, title);

    QFont af = p.font();
    af.setPointSize(9);
    p.setFont(af);

    const auto& dd = projSnap_.dirVertical ? simSnap_.dirVer : simSnap_.dirHor;
    if (!simSnap_.valid || dd.anglesDeg.empty()) {
        p.drawRect(r);
        return;
    }

    double f0 = std::max(5.0, optsSnap_.xMin);
    double f1 = std::max(f0 * 1.1, optsSnap_.xMax);
    const auto& freqs = FrequencyGrid::instance().freqs();

    // Filter visible angles if ±90 or ±45 checked
    std::vector<int> visIdx;
    double limit = projSnap_.dirEighthSpace45 ? 45.0 : (projSnap_.dirHalfSpace90 ? 90.0 : 180.0);
    for (int i = 0; i < static_cast<int>(dd.anglesDeg.size()); ++i) {
        if (std::abs(dd.anglesDeg[i]) <= limit + 0.1) visIdx.push_back(i);
    }
    if (visIdx.empty()) return;

    auto mapX = [&](double f) {
        double t = (std::log10(std::clamp(f, f0, f1)) - std::log10(f0)) / (std::log10(f1) - std::log10(f0));
        return r.left() + t * r.width();
    };

    if (projSnap_.dirMode == DirectivityChartMode::PolarMap) {
        // Heatmap: X = freq, Y = angle (-limit..+limit)
        double minA = dd.anglesDeg[visIdx.front()];
        double maxA = dd.anglesDeg[visIdx.back()];
        if (maxA <= minA) maxA = minA + 10.0;

        int i0 = FrequencyGrid::instance().nearestIndex(f0);
        int i1 = FrequencyGrid::instance().nearestIndex(f1);

        QImage img(std::max(1, r.width()), std::max(1, r.height()), QImage::Format_RGB32);
        for (int py = 0; py < img.height(); ++py) {
            double fracY = 1.0 - static_cast<double>(py) / std::max(1, img.height() - 1);
            double ang = minA + fracY * (maxA - minA);
            // Nearest/interpolated angle row
            int aLo = 0;
            while (aLo + 1 < static_cast<int>(visIdx.size()) && dd.anglesDeg[visIdx[aLo + 1]] < ang) ++aLo;
            int aHi = std::min(aLo + 1, static_cast<int>(visIdx.size()) - 1);
            double aSpan = dd.anglesDeg[visIdx[aHi]] - dd.anglesDeg[visIdx[aLo]];
            double at = (aSpan > 1e-6) ? (ang - dd.anglesDeg[visIdx[aLo]]) / aSpan : 0.0;

            QRgb* scan = reinterpret_cast<QRgb*>(img.scanLine(py));
            for (int px = 0; px < img.width(); ++px) {
                double f = std::pow(10.0, std::log10(f0) + (static_cast<double>(px) / std::max(1, img.width() - 1)) *
                                                              (std::log10(f1) - std::log10(f0)));
                double pos = FrequencyGrid::instance().continuousIndex(f);
                int fLo = std::clamp(static_cast<int>(std::floor(pos)), i0, i1);
                int fHi = std::min(fLo + 1, i1);
                double ft = pos - fLo;
                double v0 = dd.magDb[visIdx[aLo]][fLo] * (1.0 - ft) + dd.magDb[visIdx[aLo]][fHi] * ft;
                double v1 = dd.magDb[visIdx[aHi]][fLo] * (1.0 - ft) + dd.magDb[visIdx[aHi]][fHi] * ft;
                double val = v0 * (1.0 - at) + v1 * at;
                double norm = (val - yMin_) / std::max(1.0, yMax_ - yMin_);
                scan[px] = heatmapColor(norm, projSnap_.dirPalette).rgb();
            }
        }
        p.drawImage(r, img);

        // Optional contour lines
        if (projSnap_.dirContour && projSnap_.dirContourStep > 0) {
            p.save();
            p.setClipRect(r);
            p.setPen(QPen(QColor(80, 80, 80, 140), 0.8));
            double cStep = projSnap_.dirContourStep;
            for (int ai = 0; ai + 1 < static_cast<int>(visIdx.size()); ++ai) {
                double yA = r.bottom() - ((dd.anglesDeg[visIdx[ai]] - minA) / (maxA - minA)) * r.height();
                for (int fi = i0; fi < i1; ++fi) {
                    double v = dd.magDb[visIdx[ai]][fi];
                    double vn = dd.magDb[visIdx[ai]][fi + 1];
                    int b0 = static_cast<int>(std::floor(v / cStep));
                    int b1 = static_cast<int>(std::floor(vn / cStep));
                    if (b0 != b1) {
                        double x = mapX(freqs[fi]);
                        p.drawPoint(QPointF(x, yA));
                    }
                }
            }
            p.restore();
        }

        // Color scale bar on the left
        QRect bar(fullRect.left() + 20, r.top(), 14, r.height());
        for (int py = 0; py < bar.height(); ++py) {
            double norm = 1.0 - static_cast<double>(py) / std::max(1, bar.height() - 1);
            p.setPen(heatmapColor(norm, projSnap_.dirPalette));
            p.drawLine(bar.left(), bar.top() + py, bar.right(), bar.top() + py);
        }
        p.setPen(th.text);
        p.drawRect(bar);
        double stepDb = (yMax_ - yMin_ >= 40) ? 8.0 : 5.0;
        for (double v = yMin_; v <= yMax_ + 0.1; v += stepDb) {
            double y = bar.bottom() - ((v - yMin_) / std::max(1.0, yMax_ - yMin_)) * bar.height();
            p.drawText(QRectF(fullRect.left(), y - 7, 18, 14), Qt::AlignRight | Qt::AlignVCenter,
                       QString::number(static_cast<int>(std::llround(v))));
        }
        p.drawText(QRectF(fullRect.left() + 2, fullRect.top() + 4, 34, 14), Qt::AlignCenter, "dB");

        // Angle scale on the right
        for (double a = minA; a <= maxA + 0.1; a += (maxA > 90 ? 45.0 : 30.0)) {
            double y = r.bottom() - ((a - minA) / (maxA - minA)) * r.height();
            p.drawText(QRectF(r.right() + 4, y - 7, 36, 14), Qt::AlignLeft | Qt::AlignVCenter,
                       QString::number(static_cast<int>(std::llround(a))));
        }
        p.drawText(QRectF(r.right() + 4, fullRect.top() + 4, 36, 14), Qt::AlignLeft, "deg");

        // Grid overlay
        for (int dec = 0; dec <= 5; ++dec) {
            double base = std::pow(10.0, dec);
            for (int mult : {1, 2, 5}) {
                double f = base * mult;
                if (f < f0 || f > f1) continue;
                double x = mapX(f);
                p.setPen(QPen(QColor(0, 0, 0, 50), 0.8));
                p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
                p.setPen(th.text);
                p.drawText(QRectF(x - 20, r.bottom() + 2, 40, 14), Qt::AlignCenter, formatFreqTick(f));
            }
        }
        p.setPen(th.text);
        p.drawRect(r);
    } else if (projSnap_.dirMode == DirectivityChartMode::Waterfall) {
        // Oblique 3D Waterfall matching directivity_waterfall.png
        int nA = static_cast<int>(visIdx.size());
        double shiftX = std::min(60.0, r.width() * 0.14) * dirDepth_;
        double shiftY = std::min(40.0, r.height() * 0.16) * dirDepth_;
        QRect frontR(r.left(), r.top() + static_cast<int>(shiftY), r.width() - static_cast<int>(shiftX),
                     r.height() - static_cast<int>(shiftY));

        // Draw back-to-front (painter's algorithm)
        for (int k = nA - 1; k >= 0; --k) {
            int idx = projSnap_.dirNegativeFront ? (nA - 1 - k) : k;
            int ai = visIdx[idx];
            double frac = (nA > 1) ? static_cast<double>(k) / (nA - 1) : 0.0; // 0 = front, 1 = back
            double dx = frac * shiftX;
            double dy = -frac * shiftY;

            QPolygonF poly;
            double xStart = frontR.left() + dx;
            double xEnd = frontR.right() + dx;
            double baseY = frontR.bottom() + dy;
            poly << QPointF(xStart, baseY);

            int i0 = FrequencyGrid::instance().nearestIndex(f0);
            int i1 = FrequencyGrid::instance().nearestIndex(f1);
            for (int fi = i0; fi <= i1; ++fi) {
                double t = (std::log10(std::clamp(freqs[fi], f0, f1)) - std::log10(f0)) / (std::log10(f1) - std::log10(f0));
                double px = frontR.left() + t * frontR.width() + dx;
                double val = dd.magDb[ai][fi];
                double py = frontR.bottom() - ((val - yMin_) / std::max(1.0, yMax_ - yMin_)) * frontR.height() + dy;
                py = std::clamp(py, static_cast<double>(r.top()), baseY);
                poly << QPointF(px, py);
            }
            poly << QPointF(xEnd, baseY);

            QColor col = heatmapColor(1.0 - frac, projSnap_.dirPalette);
            bool isRef = std::abs(dd.anglesDeg[ai]) < 0.5;
            p.setBrush(col);
            p.setPen(QPen(isRef ? QColor(255, 80, 20) : col.darker(125), isRef ? 2.0 : 0.8));
            p.drawPolygon(poly);
        }

        // Front X ticks and Left Y ticks
        p.setPen(th.text);
        p.drawLine(frontR.topLeft(), frontR.bottomLeft());
        p.drawLine(frontR.bottomLeft(), frontR.bottomRight());
        double yStep = (yMax_ - yMin_ >= 50) ? 10.0 : 5.0;
        for (double v = std::ceil(yMin_ / yStep) * yStep; v <= yMax_ + 0.1; v += yStep) {
            double y = frontR.bottom() - ((v - yMin_) / std::max(1.0, yMax_ - yMin_)) * frontR.height();
            p.drawText(QRectF(fullRect.left() + 2, y - 7, 38, 14), Qt::AlignRight | Qt::AlignVCenter,
                       QString::number(static_cast<int>(std::llround(v))));
        }
        p.drawText(QRectF(fullRect.left() + 4, fullRect.top() + 4, 38, 14), Qt::AlignRight, "dB");
        for (int dec = 0; dec <= 5; ++dec) {
            double base = std::pow(10.0, dec);
            for (int mult : {1, 2, 5}) {
                double f = base * mult;
                if (f < f0 || f > f1) continue;
                double t = (std::log10(f) - std::log10(f0)) / (std::log10(f1) - std::log10(f0));
                double x = frontR.left() + t * frontR.width();
                p.drawText(QRectF(x - 20, frontR.bottom() + 2, 40, 14), Qt::AlignCenter, formatFreqTick(f));
            }
        }
    } else if (projSnap_.dirMode == DirectivityChartMode::PolarChart) {
        // Circular Polar plot at projSnap_.dirPolarFreqHz
        int fk = FrequencyGrid::instance().nearestIndex(projSnap_.dirPolarFreqHz);
        QPointF center(r.center());
        double radius = std::min(r.width(), r.height()) * 0.44;
        p.setPen(QPen(th.gridMajor, 1.0));
        for (int ring = 1; ring <= 4; ++ring) {
            double rad = radius * ring / 4.0;
            p.drawEllipse(center, rad, rad);
        }
        for (int deg = 0; deg < 360; deg += 30) {
            double rad = deg * kDegToRad;
            p.drawLine(center, center + QPointF(radius * std::sin(rad), -radius * std::cos(rad)));
        }
        QPolygonF poly;
        for (int ai : visIdx) {
            double a = dd.anglesDeg[ai] * kDegToRad;
            double norm = std::clamp((dd.magDb[ai][fk] - yMin_) / std::max(1.0, yMax_ - yMin_), 0.0, 1.0);
            double rad = norm * radius;
            poly << (center + QPointF(rad * std::sin(a), -rad * std::cos(a)));
        }
        p.setPen(QPen(Qt::blue, 2.0));
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(poly);
        p.setPen(th.text);
        p.drawText(r.adjusted(4, 4, -4, -4), Qt::AlignTop | Qt::AlignLeft,
                   QString("%1 Hz").arg(std::llround(freqs[fk])));
    } else {
        // Line or Surface fallback -> Line plot of all angles
        p.setPen(th.text);
        p.drawRect(r);
        p.save();
        p.setClipRect(r);
        int nA = static_cast<int>(visIdx.size());
        for (int k = 0; k < nA; ++k) {
            int ai = visIdx[k];
            bool isRef = std::abs(dd.anglesDeg[ai]) < 0.5;
            bool isHov = (k == dirHoverAngleIdx_);
            QColor col = heatmapColor(static_cast<double>(k) / std::max(1, nA - 1), projSnap_.dirPalette);
            if (isRef) col = th.onAxisLine;
            p.setPen(QPen(col, (isRef || isHov) ? 2.2 : 1.0));
            QPainterPath path;
            bool started = false;
            for (int fi = 0; fi < static_cast<int>(freqs.size()); ++fi) {
                if (freqs[fi] < f0 || freqs[fi] > f1) continue;
                double x = mapX(freqs[fi]);
                double y = r.bottom() - ((dd.magDb[ai][fi] - yMin_) / std::max(1.0, yMax_ - yMin_)) * r.height();
                if (!started) { path.moveTo(x, y); started = true; }
                else path.lineTo(x, y);
            }
            p.drawPath(path);
        }
        p.restore();
    }

    if (!forExport && hovering_ && r.contains(hoverPos_)) {
        p.setPen(QPen(QColor(100, 100, 100, 140), 1.0, Qt::DotLine));
        p.drawLine(hoverPos_.x(), r.top(), hoverPos_.x(), r.bottom());
    }
}

void ChartWidget::mouseMoveEvent(QMouseEvent* event) {
    hoverPos_ = event->pos();
    hovering_ = true;
    if (draggingDir_ && kind_ == ChartKind::Directivity) {
        QPoint d = event->pos() - lastDragPos_;
        lastDragPos_ = event->pos();
        dirDepth_ = std::clamp(dirDepth_ - d.y() * 0.005, 0.3, 2.5);
        dirSurfAzim_ = std::clamp(dirSurfAzim_ + d.x() * 0.5, 10.0, 170.0);
        dirSurfElev_ = std::clamp(dirSurfElev_ + d.y() * 0.5, 10.0, 170.0);
    } else if (draggingTargetEnd_ != 0 && kind_ == ChartKind::SPL) {
        QRect r = plotRect();
        double hz = xToFreq(event->pos().x(), r);
        double db = yToVal(event->pos().y(), yMin_, yMax_, r);
        emit targetLineDragged(kind_, draggingTargetEnd_ == 1, hz, db);
    }
    update();
}

void ChartWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        if (kind_ == ChartKind::Directivity) {
            draggingDir_ = true;
            lastDragPos_ = event->pos();
        } else if (kind_ == ChartKind::SPL && projSnap_.target.showSplTarget &&
                   (event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier))) {
            QRect r = plotRect();
            double x0 = freqToX(projSnap_.target.splStartHz, r);
            double x1 = freqToX(projSnap_.target.splEndHz, r);
            draggingTargetEnd_ = (std::abs(event->pos().x() - x0) <= std::abs(event->pos().x() - x1)) ? 1 : 2;
        }
    }
    QWidget::mousePressEvent(event);
}

void ChartWidget::mouseReleaseEvent(QMouseEvent* event) {
    draggingDir_ = false;
    draggingTargetEnd_ = 0;
    QWidget::mouseReleaseEvent(event);
}

void ChartWidget::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        emit doubleClickedZoom(kind_);
    }
}

void ChartWidget::wheelEvent(QWheelEvent* event) {
    int delta = event->angleDelta().y();
    if (delta == 0) return;
    double step = (delta > 0) ? 5.0 : -5.0;
    if (event->modifiers() & Qt::ControlModifier) {
        adjustYSpan(manualSpan_ - step);
    } else {
        adjustYMax(step);
    }
    event->accept();
}

void ChartWidget::leaveEvent(QEvent*) {
    hovering_ = false;
    update();
}

void ChartWidget::contextMenuEvent(QContextMenuEvent* event) {
    QMenu m(this);
    m.addAction("Traces...", this, [this]() { emit tracesRequested(kind_); });
    m.addAction("Save as overlay", this, [this]() { emit saveOverlayRequested(kind_); });
    auto* openOvl = m.addMenu("Open overlay...");
    openOvl->addAction("Left Y axis", this, [this]() { emit openOverlayRequested(kind_, false); });
    openOvl->addAction("Right Y axis", this, [this]() { emit openOverlayRequested(kind_, true); });
    m.addSeparator();

    if (kind_ == ChartKind::SPL) {
        auto* aNorm = m.addAction("Show Normal phase");
        aNorm->setCheckable(true); aNorm->setChecked(splShowNormalPhase_);
        connect(aNorm, &QAction::toggled, this, [this](bool on) { splShowNormalPhase_ = on; rebuildSeries(); update(); });

        auto* aMin = m.addAction("Show Minimum phase");
        aMin->setCheckable(true); aMin->setChecked(splShowMinPhase_);
        connect(aMin, &QAction::toggled, this, [this](bool on) { splShowMinPhase_ = on; rebuildSeries(); update(); });

        auto* aEx = m.addAction("Show Excess phase");
        aEx->setCheckable(true); aEx->setChecked(splShowExcessPhase_);
        connect(aEx, &QAction::toggled, this, [this](bool on) { splShowExcessPhase_ = on; rebuildSeries(); update(); });
        m.addSeparator();
    } else if (kind_ == ChartKind::GDPhase) {
        auto* aGd = m.addAction("Show Normal group delay");
        aGd->setCheckable(true); aGd->setChecked(gdShowNormalGd_);
        connect(aGd, &QAction::toggled, this, [this](bool on) { gdShowNormalGd_ = on; rebuildSeries(); update(); });

        auto* aEx = m.addAction("Show Excess group delay");
        aEx->setCheckable(true); aEx->setChecked(gdShowExcessGd_);
        connect(aEx, &QAction::toggled, this, [this](bool on) { gdShowExcessGd_ = on; rebuildSeries(); update(); });

        auto* aPh = m.addAction("Show Normal phase");
        aPh->setCheckable(true); aPh->setChecked(gdShowNormalPhase_);
        connect(aPh, &QAction::toggled, this, [this](bool on) { gdShowNormalPhase_ = on; rebuildSeries(); update(); });
        m.addSeparator();
    } else if (kind_ == ChartKind::PowerDI) {
        auto* aBasic = m.addAction("Show Basic");
        aBasic->setCheckable(true); aBasic->setChecked(ctaMode_ == CtaViewMode::Basic);
        connect(aBasic, &QAction::triggered, this, [this]() { ctaMode_ = CtaViewMode::Basic; rebuildSeries(); update(); });

        auto* aER = m.addAction("Show Early Reflections");
        aER->setCheckable(true); aER->setChecked(ctaMode_ == CtaViewMode::EarlyReflections);
        connect(aER, &QAction::triggered, this, [this]() { ctaMode_ = CtaViewMode::EarlyReflections; rebuildSeries(); update(); });

        auto* aRT = m.addAction("Show Reflection totals");
        aRT->setCheckable(true); aRT->setChecked(ctaMode_ == CtaViewMode::ReflectionTotals);
        connect(aRT, &QAction::triggered, this, [this]() { ctaMode_ = CtaViewMode::ReflectionTotals; rebuildSeries(); update(); });

        auto* aDL = m.addAction("Show Data labels");
        aDL->setCheckable(true); aDL->setChecked(ctaShowDataLabels_);
        connect(aDL, &QAction::toggled, this, [this](bool on) { ctaShowDataLabels_ = on; update(); });

        auto* aSZ = m.addAction("Show Slope target zones");
        aSZ->setCheckable(true); aSZ->setChecked(ctaShowSlopeZones_);
        connect(aSZ, &QAction::toggled, this, [this](bool on) { ctaShowSlopeZones_ = on; update(); });

        auto* aNorm = m.addAction("Normalized");
        aNorm->setCheckable(true); aNorm->setChecked(ctaNormalized_);
        connect(aNorm, &QAction::toggled, this, [this](bool on) { ctaNormalized_ = on; rebuildSeries(); computeAutoRanges(); update(); });
        m.addSeparator();
    } else if (kind_ == ChartKind::Directivity) {
        auto addMode = [&](const QString& label, DirectivityChartMode mode) {
            auto* a = m.addAction(label);
            a->setCheckable(true);
            a->setChecked(projSnap_.dirMode == mode);
            connect(a, &QAction::triggered, this, [this, mode]() {
                projSnap_.dirMode = mode;
                emit directivityModeChanged();
                update();
            });
        };
        addMode("Line chart", DirectivityChartMode::Line);
        addMode("Waterfall", DirectivityChartMode::Waterfall);
        addMode("Polar map", DirectivityChartMode::PolarMap);
        addMode("Polar chart", DirectivityChartMode::PolarChart);
        m.addSeparator();
        auto* aHor = m.addAction("Horizontal plane");
        aHor->setCheckable(true); aHor->setChecked(!projSnap_.dirVertical);
        connect(aHor, &QAction::triggered, this, [this]() { projSnap_.dirVertical = false; emit directivityModeChanged(); update(); });
        auto* aVer = m.addAction("Vertical plane");
        aVer->setCheckable(true); aVer->setChecked(projSnap_.dirVertical);
        connect(aVer, &QAction::triggered, this, [this]() { projSnap_.dirVertical = true; emit directivityModeChanged(); update(); });
        auto* aPal = m.addAction("Klippel palette");
        aPal->setCheckable(true); aPal->setChecked(projSnap_.dirPalette == DirectivityPalette::Klippel);
        connect(aPal, &QAction::toggled, this, [this](bool on) {
            projSnap_.dirPalette = on ? DirectivityPalette::Klippel : DirectivityPalette::Rainbow;
            emit directivityModeChanged();
            update();
        });
        m.addSeparator();
    } else if (kind_ == ChartKind::Impedance) {
        m.addAction("Switch to Directivity (2nd)", this, [this]() { emit switchImpedanceDirectivity(true); });
        m.addSeparator();
    }

    m.addAction("Copy image", this, [this]() {
        QApplication::clipboard()->setPixmap(renderToPixmap(optsSnap_.singleExportW, optsSnap_.singleExportH, true));
    });
    m.addAction("Copy six-pack", this, [this]() { emit copySixPackRequested(); });
    m.addAction("Export image...", this, [this]() {
        QString fn = QFileDialog::getSaveFileName(this, "Export Chart Image", "", "PNG Image (*.png)");
        if (!fn.isEmpty()) renderToPixmap(optsSnap_.singleExportW, optsSnap_.singleExportH, true).save(fn, "PNG");
    });
    m.addAction("Export all images...", this, [this]() { emit exportAllImagesRequested(); });
    m.addAction("Export six-pack...", this, [this]() { emit exportSixPackRequested(); });
    m.exec(event->globalPos());
}

} // namespace vtx
