#pragma once

#include "dsp/AcousticEngine.h"
#include "dsp/ProjectModels.h"
#include <QWidget>
#include <vector>

namespace vtx {

enum class ChartKind {
    SPL = 0,
    GDPhase,
    PowerDI,
    Filter,
    Directivity,
    Impedance
};

struct PlottedSeries {
    QString key;
    QString description;
    bool show = true;
    bool isOverlay = false;
    bool useRightAxis = false;
    QColor color = Qt::black;
    int lineWidth = 1;
    DashStyleType dashStyle = DashStyleType::Solid;
    std::vector<double> freqs;
    std::vector<double> values;
};

class ChartWidget : public QWidget {
    Q_OBJECT
public:
    explicit ChartWidget(ChartKind kind, QWidget* parent = nullptr);

    ChartKind kind() const { return kind_; }
    void setKind(ChartKind k);

    void updateData(const ProjectData& proj, const AppOptions& opts, const SimulationResult& sim,
                    int selectedActivePartIdx = -1);

    std::vector<PlottedSeries>& series() { return series_; }
    const std::vector<PlottedSeries>& series() const { return series_; }
    void resetDefaultTraceStyles();

    // Scale overrides (modified by mouse wheel or Options)
    void adjustYMax(double delta);
    void adjustYSpan(double newSpan);

    // Export / copy image
    QPixmap renderToPixmap(int width, int height, bool withLegend = true) const;

signals:
    void doubleClickedZoom(ChartKind kind);
    void tracesRequested(ChartKind kind);
    void saveOverlayRequested(ChartKind kind);
    void openOverlayRequested(ChartKind kind, bool rightAxis);
    void copySixPackRequested();
    void exportSixPackRequested();
    void exportAllImagesRequested();
    void directivityModeChanged();
    void targetLineDragged(ChartKind kind, bool startPoint, double newHz, double newDb);
    void switchImpedanceDirectivity(bool showDirectivity);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    ChartKind kind_;
    ProjectData projSnap_;
    AppOptions optsSnap_;
    SimulationResult simSnap_;
    int selectedPartIdx_ = -1;

    std::vector<PlottedSeries> series_;
    std::map<QString, TraceStyle> styleOverrides_;

    // Computed Y ranges
    double yMin_ = 50.0, yMax_ = 90.0;
    double y2Min_ = -180.0, y2Max_ = 180.0;
    bool customYMax_ = false;
    double manualYMax_ = 90.0;
    double manualSpan_ = 40.0;

    // CTA-2034 display toggles
    enum class CtaViewMode { Basic = 0, EarlyReflections, ReflectionTotals };
    CtaViewMode ctaMode_ = CtaViewMode::Basic;
    bool ctaShowPIR_ = true;
    bool ctaShowSlopeZones_ = false;
    bool ctaShowDataLabels_ = false;
    bool ctaNormalized_ = false;

    // GD&Phase toggles
    bool gdShowNormalGd_ = true;
    bool gdShowExcessGd_ = false;
    bool gdShowNormalPhase_ = true;
    bool gdNormalized_ = false;

    // SPL toggles
    bool splShowMinPhase_ = false;
    bool splShowExcessPhase_ = false;
    bool splShowNormalPhase_ = true;

    // Directivity interactive state
    int dirHoverAngleIdx_ = -1;
    bool dirLockAngle_ = false;
    double dirSurfAzim_ = 38.0;
    double dirSurfElev_ = 30.0;
    double dirDepth_ = 1.0;
    bool draggingDir_ = false;
    QPoint lastDragPos_;

    // Target dragging
    int draggingTargetEnd_ = 0; // 0=none, 1=start, 2=end

    // Hover readout
    QPoint hoverPos_;
    bool hovering_ = false;
    int selectedSeriesIdx_ = -1;

    QRect plotRect() const;
    double freqToX(double f, const QRect& r) const;
    double xToFreq(double x, const QRect& r) const;
    double valToY(double v, double vmin, double vmax, const QRect& r) const;
    double yToVal(double y, double vmin, double vmax, const QRect& r) const;

    void rebuildSeries();
    void computeAutoRanges();
    void paintStandardChart(QPainter& p, const QRect& fullRect, bool forExport, bool withLegend) const;
    void paintDirectivityChart(QPainter& p, const QRect& fullRect, bool forExport) const;
    QColor heatmapColor(double normVal, DirectivityPalette pal) const;
    Qt::PenStyle toQtPen(DashStyleType d) const;
    TraceStyle styleForKey(const QString& key, const QString& defDesc, QColor defCol,
                           int defW, DashStyleType defDash, bool defShow) const;
};

} // namespace vtx
