#include "SchematicCanvas.h"
#include "Theme.h"
#include "dsp/ExprEval.h"
#include "dsp/FilterMath.h"
#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QKeyEvent>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace vtx {

namespace {
double paramVal(const SchematicPart& p, const QString& name, double def = 0.0) {
    for (const auto& pm : p.params) {
        if (pm.name.compare(name, Qt::CaseInsensitive) == 0) return pm.value;
    }
    return def;
}
} // namespace

SchematicCanvas::SchematicCanvas(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumHeight(200);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void SchematicCanvas::setProject(ProjectData* proj, const AppOptions* opts, const CircuitResult* circuit) {
    proj_ = proj;
    opts_ = opts;
    circuit_ = circuit;
    selected_.clear();
    topSelectedIdx_ = -1;
    undoStack_.clear();
    redoStack_.clear();
    zoomFit();
    update();
}

void SchematicCanvas::refresh() {
    update();
}

void SchematicCanvas::setPlacementTool(std::optional<PartType> type, bool rotated) {
    placingType_ = type;
    placingRotated_ = rotated;
    drawingWire_ = (type.has_value() && *type == PartType::Wire);
    wireChain_.clear();
    setCursor(type.has_value() ? Qt::CrossCursor : Qt::ArrowCursor);
    update();
}

void SchematicCanvas::cancelPlacement() {
    placingType_.reset();
    drawingWire_ = false;
    wireChain_.clear();
    setCursor(Qt::ArrowCursor);
    emit placementEnded();
    update();
}

void SchematicCanvas::insertLibraryParts(const std::vector<SchematicPart>& parts, const LibraryBlock& block) {
    if (!proj_) return;
    pushUndoSnapshot();
    auto& v = proj_->variants[proj_->activeVariant];
    v.blocks.push_back(block);
    selected_.clear();
    for (auto p : parts) {
        p.id = nextPartId();
        p.guid = block.guid;
        v.parts.push_back(std::move(p));
        selected_.insert(static_cast<int>(v.parts.size()) - 1);
    }
    topSelectedIdx_ = v.parts.empty() ? -1 : static_cast<int>(v.parts.size()) - 1;
    emit selectionChanged(topSelectedIdx_);
    emit schematicModified();
    zoomFit();
}

void SchematicCanvas::zoomOneToOne() {
    unitPx_ = 10.0;
    panOffset_ = QPointF(20.0, 20.0);
    update();
}

void SchematicCanvas::zoomFit() {
    if (!proj_) return;
    const auto& parts = proj_->variants[proj_->activeVariant].parts;
    if (parts.empty()) {
        zoomOneToOne();
        return;
    }
    double minX = 1e9, minY = 1e9, maxX = -1e9, maxY = -1e9;
    for (const auto& p : parts) {
        QRectF b = partBoundsGrid(p);
        minX = std::min(minX, b.left());
        minY = std::min(minY, b.top());
        maxX = std::max(maxX, b.right());
        maxY = std::max(maxY, b.bottom());
    }
    double gw = std::max(10.0, maxX - minX + 6.0);
    double gh = std::max(10.0, maxY - minY + 6.0);
    double sx = (width() - 24.0) / gw;
    double sy = (height() - 24.0) / gh;
    unitPx_ = std::clamp(std::min(sx, sy), 7.0, 16.0);
    panOffset_.setX((width() - (minX + maxX) * unitPx_) * 0.5);
    panOffset_.setY((height() - (minY + maxY) * unitPx_) * 0.5);
    update();
}

void SchematicCanvas::setZoomScale(double pxPerUnit) {
    unitPx_ = std::clamp(pxPerUnit, 7.0, 30.0);
    update();
}

std::vector<int> SchematicCanvas::selectedIndices() const {
    return std::vector<int>(selected_.begin(), selected_.end());
}

void SchematicCanvas::pushUndoSnapshot() {
    if (!proj_) return;
    undoStack_.push_back(proj_->variants[proj_->activeVariant]);
    if (undoStack_.size() > 20) undoStack_.erase(undoStack_.begin());
    redoStack_.clear();
}

void SchematicCanvas::undo() {
    if (!proj_ || undoStack_.empty()) return;
    redoStack_.push_back(proj_->variants[proj_->activeVariant]);
    proj_->variants[proj_->activeVariant] = undoStack_.back();
    undoStack_.pop_back();
    selected_.clear();
    topSelectedIdx_ = -1;
    emit selectionChanged(-1);
    emit schematicModified();
    update();
}

void SchematicCanvas::redo() {
    if (!proj_ || redoStack_.empty()) return;
    undoStack_.push_back(proj_->variants[proj_->activeVariant]);
    proj_->variants[proj_->activeVariant] = redoStack_.back();
    redoStack_.pop_back();
    selected_.clear();
    topSelectedIdx_ = -1;
    emit selectionChanged(-1);
    emit schematicModified();
    update();
}

QPointF SchematicCanvas::gridToScreen(int gx, int gy) const {
    return QPointF(panOffset_.x() + gx * unitPx_, panOffset_.y() + gy * unitPx_);
}

GridPoint SchematicCanvas::screenToGrid(const QPointF& pt) const {
    return {
        static_cast<int>(std::llround((pt.x() - panOffset_.x()) / unitPx_)),
        static_cast<int>(std::llround((pt.y() - panOffset_.y()) / unitPx_))
    };
}

QRectF SchematicCanvas::partBoundsGrid(const SchematicPart& p) const {
    if (p.type == PartType::Wire && p.wires.size() >= 2) {
        double x0 = std::min(p.wires[0].x, p.wires[1].x);
        double y0 = std::min(p.wires[0].y, p.wires[1].y);
        double x1 = std::max(p.wires[0].x, p.wires[1].x);
        double y1 = std::max(p.wires[0].y, p.wires[1].y);
        return QRectF(x0 - 0.6, y0 - 0.6, std::max(1.2, x1 - x0 + 1.2), std::max(1.2, y1 - y0 + 1.2));
    }
    if (p.type == PartType::Ground) return QRectF(p.cenX - 1.2, p.cenY - 1.2, 2.4, 2.4);
    if (p.type == PartType::Driver || p.type == PartType::Generator) return QRectF(p.cenX - 2.5, p.cenY - 3.2, 5.0, 6.4);
    if (p.rotated) return QRectF(p.cenX - 1.6, p.cenY - 3.2, 3.2, 6.4);
    return QRectF(p.cenX - 3.2, p.cenY - 1.8, 6.4, 3.6);
}

int SchematicCanvas::hitTestPart(const QPointF& screenPt) const {
    if (!proj_) return -1;
    const auto& parts = proj_->variants[proj_->activeVariant].parts;
    double gx = (screenPt.x() - panOffset_.x()) / unitPx_;
    double gy = (screenPt.y() - panOffset_.y()) / unitPx_;
    // Prefer non-wire parts over wires
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = static_cast<int>(parts.size()) - 1; i >= 0; --i) {
            bool isWire = (parts[i].type == PartType::Wire);
            if ((pass == 0 && isWire) || (pass == 1 && !isWire)) continue;
            if (partBoundsGrid(parts[i]).contains(gx, gy)) return i;
        }
    }
    return -1;
}

bool SchematicCanvas::isTerminalConnected(const SchematicPart& p, size_t wireIdx) const {
    if (!proj_ || wireIdx >= p.wires.size()) return false;
    const GridPoint& gp = p.wires[wireIdx];
    const auto& parts = proj_->variants[proj_->activeVariant].parts;
    for (const auto& other : parts) {
        if (&other == &p) continue;
        for (const auto& ow : other.wires) {
            if (ow == gp) return true;
        }
        // Also check if gp lies along another straight wire segment
        if (other.type == PartType::Wire && other.wires.size() >= 2) {
            auto a = other.wires[0], b = other.wires[1];
            if (a.x == b.x && gp.x == a.x && gp.y >= std::min(a.y, b.y) && gp.y <= std::max(a.y, b.y)) return true;
            if (a.y == b.y && gp.y == a.y && gp.x >= std::min(a.x, b.x) && gp.x <= std::max(a.x, b.x)) return true;
        }
    }
    return false;
}

int SchematicCanvas::nextPartId() {
    int maxId = 0;
    if (proj_) {
        for (const auto& p : proj_->variants[proj_->activeVariant].parts) maxId = std::max(maxId, p.id);
    }
    return maxId + 1;
}

QString SchematicCanvas::formatParamLabel(const SchematicPart& p, const QString& name) const {
    for (const auto& pm : p.params) {
        if (pm.name.compare(name, Qt::CaseInsensitive) == 0) {
            QString u = showUnits_ ? pm.unit : "";
            return ExprEval::formatMetric(pm.value) + u;
        }
    }
    return "";
}

void SchematicCanvas::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const auto& th = Theme::colors();
    painter.fillRect(rect(), th.schematicBg);

    if (showGrid_) {
        painter.setPen(QPen(th.gridMinor, 1.0));
        int gx0 = static_cast<int>(std::floor(-panOffset_.x() / unitPx_)) - 1;
        int gy0 = static_cast<int>(std::floor(-panOffset_.y() / unitPx_)) - 1;
        int gx1 = gx0 + static_cast<int>(std::ceil(width() / unitPx_)) + 3;
        int gy1 = gy0 + static_cast<int>(std::ceil(height() / unitPx_)) + 3;
        for (int gx = gx0; gx <= gx1; ++gx) {
            for (int gy = gy0; gy <= gy1; ++gy) {
                painter.drawPoint(gridToScreen(gx, gy));
            }
        }
    }

    if (!proj_) return;
    const auto& parts = proj_->variants[proj_->activeVariant].parts;

    QFont f = painter.font();
    f.setFamily(opts_ ? opts_->crossoverFont : "Arial");
    f.setPointSizeF(std::max(8.0, unitPx_ * 0.95));
    painter.setFont(f);

    // Count junctions (3+ wires meeting at a grid point)
    std::map<std::pair<int, int>, int> ptCount;
    for (const auto& p : parts) {
        for (const auto& w : p.wires) ptCount[{w.x, w.y}]++;
    }

    for (int i = 0; i < static_cast<int>(parts.size()); ++i) {
        bool isTop = (i == topSelectedIdx_);
        bool isSel = selected_.count(i) > 0;
        drawPart(painter, parts[i], isTop, isSel, false);
    }

    // Draw junction dots
    painter.setPen(Qt::NoPen);
    painter.setBrush(th.text);
    for (const auto& [pt, cnt] : ptCount) {
        if (cnt >= 3) {
            painter.drawEllipse(gridToScreen(pt.first, pt.second), unitPx_ * 0.22, unitPx_ * 0.22);
        }
    }

    // Node numbers if enabled
    if (showNodes_ && circuit_ && circuit_->valid) {
        QFont nf = f;
        nf.setPointSizeF(8.0);
        painter.setFont(nf);
        painter.setPen(Qt::darkBlue);
        for (const auto& [pt, nid] : circuit_->nodeAtPoint) {
            QPointF sp = gridToScreen(pt.first, pt.second);
            painter.drawText(sp + QPointF(3, -3), QString::number(nid));
        }
    }

    // Wire preview while drawing
    if (drawingWire_ && !wireChain_.empty()) {
        painter.setPen(QPen(Qt::darkGreen, 1.8, Qt::DashLine));
        for (size_t k = 0; k + 1 < wireChain_.size(); ++k) {
            painter.drawLine(gridToScreen(wireChain_[k]), gridToScreen(wireChain_[k + 1]));
        }
        painter.drawLine(gridToScreen(wireChain_.back()), gridToScreen(hoverGrid_));
    } else if (placingType_.has_value() && !drawingWire_) {
        SchematicPart ghost;
        ghost.type = *placingType_;
        ghost.cenX = hoverGrid_.x;
        ghost.cenY = hoverGrid_.y;
        ghost.rotated = placingRotated_;
        FilterMath::initDefaultPart(ghost);
        drawPart(painter, ghost, false, false, true);
    }

    // Rubberband box
    if (rubberBanding_) {
        painter.setPen(QPen(th.selection, 1.0, Qt::DashLine));
        painter.setBrush(QColor(0, 120, 215, 35));
        painter.drawRect(QRect(rubberStart_, rubberEnd_).normalized());
    }
}

void SchematicCanvas::drawPart(QPainter& painter, const SchematicPart& p, bool isTopSel, bool isSel, bool isGhost) const {
    const auto& th = Theme::colors();
    double s = unitPx_;

    // Highlight background if optimize parameter active
    bool anyOpt = false;
    for (const auto& pm : p.params) if (pm.optimize) anyOpt = true;
    if (anyOpt && !isGhost) {
        QRectF br = partBoundsGrid(p);
        QRectF sr(gridToScreen(br.left(), br.top()), gridToScreen(br.right(), br.bottom()));
        painter.fillRect(sr, th.optimizeFill);
    }

    QColor stroke = th.text;
    if (isGhost) stroke = QColor(120, 120, 120, 160);
    else if (p.open) stroke = QColor(160, 160, 160, 140);
    if (isTopSel) stroke = th.selection;
    else if (isSel) stroke = th.selection.lighter(135);

    double lw = isTopSel ? 2.2 : 1.5;
    painter.setPen(QPen(stroke, lw));
    painter.setBrush(Qt::NoBrush);

    QPointF c = gridToScreen(p.cenX, p.cenY);

    if (p.type == PartType::Wire && p.wires.size() >= 2) {
        painter.drawLine(gridToScreen(p.wires[0]), gridToScreen(p.wires[1]));
    } else if (p.type == PartType::Ground && !p.wires.empty()) {
        QPointF t = gridToScreen(p.wires[0]);
        painter.drawLine(t, t + QPointF(0, s * 0.7));
        QPolygonF tri;
        tri << (t + QPointF(-s * 0.9, s * 0.7)) << (t + QPointF(s * 0.9, s * 0.7)) << (t + QPointF(0, s * 1.7));
        painter.drawPolygon(tri);
    } else if (p.type == PartType::Generator && p.wires.size() >= 2) {
        QPointF t0 = gridToScreen(p.wires[0]);
        QPointF t1 = gridToScreen(p.wires[1]);
        painter.drawLine(t0, c - QPointF(0, s * 1.3));
        painter.drawLine(t1, c + QPointF(0, s * 1.3));
        painter.drawEllipse(c, s * 1.3, s * 1.3);
        painter.drawText(QRectF(c.x() - s * 1.2, c.y() - s * 0.9, s * 2.4, s * 1.8), Qt::AlignCenter, "~");
        painter.setPen(th.subText);
        painter.drawText(c + QPointF(s * 1.6, 0), QString("%1V").arg(paramVal(p, "Eg", 2.83)));
    } else if (p.type == PartType::Resistor && p.wires.size() >= 2) {
        QPointF t0 = gridToScreen(p.wires[0]);
        QPointF t1 = gridToScreen(p.wires[1]);
        if (p.rotated) {
            painter.drawLine(t0, c + QPointF(0, s * 1.6));
            painter.drawLine(t1, c - QPointF(0, s * 1.6));
            painter.drawRect(QRectF(c.x() - s * 0.65, c.y() - s * 1.6, s * 1.3, s * 3.2));
        } else {
            painter.drawLine(t0, c - QPointF(s * 1.6, 0));
            painter.drawLine(t1, c + QPointF(s * 1.6, 0));
            painter.drawRect(QRectF(c.x() - s * 1.6, c.y() - s * 0.65, s * 3.2, s * 1.3));
        }
        QString lbl = formatParamLabel(p, "R");
        if (showParts_ && !p.partId.isEmpty()) lbl += " " + p.partId;
        if (p.rotated) {
            painter.save();
            painter.translate(c + QPointF(-s * 1.15, 0));
            painter.rotate(-90);
            painter.drawText(QRectF(-s * 2.0, -s * 0.7, s * 4.0, s * 1.4), Qt::AlignCenter, lbl);
            painter.restore();
        } else {
            painter.drawText(c + QPointF(-s * 1.5, -s * 1.1), lbl);
        }
    } else if (p.type == PartType::Capacitor && p.wires.size() >= 2) {
        QPointF t0 = gridToScreen(p.wires[0]);
        QPointF t1 = gridToScreen(p.wires[1]);
        if (p.rotated) {
            painter.drawLine(t0, c + QPointF(0, s * 0.35));
            painter.drawLine(t1, c - QPointF(0, s * 0.35));
            painter.drawLine(c + QPointF(-s * 1.0, -s * 0.35), c + QPointF(s * 1.0, -s * 0.35));
            painter.drawLine(c + QPointF(-s * 1.0, s * 0.35), c + QPointF(s * 1.0, s * 0.35));
        } else {
            painter.drawLine(t0, c - QPointF(s * 0.35, 0));
            painter.drawLine(t1, c + QPointF(s * 0.35, 0));
            painter.drawLine(c + QPointF(-s * 0.35, -s * 1.0), c + QPointF(-s * 0.35, s * 1.0));
            painter.drawLine(c + QPointF(s * 0.35, -s * 1.0), c + QPointF(s * 0.35, s * 1.0));
        }
        QString lbl = formatParamLabel(p, "C");
        if (showParts_ && !p.partId.isEmpty()) lbl += " " + p.partId;
        if (p.rotated) {
            painter.save();
            painter.translate(c + QPointF(-s * 1.4, 0));
            painter.rotate(-90);
            painter.drawText(QRectF(-s * 2.0, -s * 0.7, s * 4.0, s * 1.4), Qt::AlignCenter, lbl);
            painter.restore();
        } else {
            painter.drawText(c + QPointF(-s * 1.5, -s * 1.3), lbl);
        }
    } else if (p.type == PartType::Inductor && p.wires.size() >= 2) {
        QPointF t0 = gridToScreen(p.wires[0]);
        QPointF t1 = gridToScreen(p.wires[1]);
        if (p.rotated) {
            painter.drawLine(t0, c + QPointF(0, s * 1.6));
            painter.drawLine(t1, c - QPointF(0, s * 1.6));
            for (int k = 0; k < 4; ++k) {
                double y0 = c.y() - s * 1.6 + k * s * 0.8;
                painter.drawArc(QRectF(c.x() - s * 0.45, y0, s * 0.9, s * 0.8), 90 * 16, -180 * 16);
            }
        } else {
            painter.drawLine(t0, c - QPointF(s * 1.6, 0));
            painter.drawLine(t1, c + QPointF(s * 1.6, 0));
            for (int k = 0; k < 4; ++k) {
                double x0 = c.x() - s * 1.6 + k * s * 0.8;
                painter.drawArc(QRectF(x0, c.y() - s * 0.45, s * 0.8, s * 0.9), 0, 180 * 16);
            }
        }
        QString lbl = formatParamLabel(p, "L");
        if (showParts_ && !p.partId.isEmpty()) lbl += " " + p.partId;
        if (p.rotated) {
            painter.save();
            painter.translate(c + QPointF(s * 1.0, 0));
            painter.rotate(-90);
            painter.drawText(QRectF(-s * 2.0, -s * 0.7, s * 4.0, s * 1.4), Qt::AlignCenter, lbl);
            painter.restore();
        } else {
            painter.drawText(c + QPointF(-s * 1.5, -s * 1.0), lbl);
        }
    } else if (p.type == PartType::Driver && p.wires.size() >= 2) {
        QPointF t0 = gridToScreen(p.wires[0]);
        QPointF t1 = gridToScreen(p.wires[1]);
        painter.drawLine(t0, c + QPointF(-s, -s * 1.0));
        painter.drawLine(t1, c + QPointF(-s, s * 1.0));
        painter.drawRect(QRectF(c.x() - s * 1.4, c.y() - s * 1.0, s * 1.0, s * 2.0));
        QPolygonF cone;
        cone << (c + QPointF(-s * 0.4, -s * 1.0)) << (c + QPointF(s * 1.2, -s * 2.2))
             << (c + QPointF(s * 1.2, s * 2.2)) << (c + QPointF(-s * 0.4, s * 1.0));
        painter.drawPolygon(cone);
        painter.drawText(c + QPointF(-s * 2.1, -s * 1.3), p.inverted ? "-" : "+");
        painter.drawText(c + QPointF(-s * 2.1, s * 2.1), p.inverted ? "+" : "-");

        QColor drvCol = th.text;
        if (proj_) {
            for (const auto& dm : proj_->drivers) {
                if (dm.name == p.modelName) { drvCol = dm.traceColor; break; }
            }
        }
        painter.setPen(drvCol);
        QString dlbl = (p.partId.isEmpty() ? "" : p.partId + " ") + p.modelName;
        if (p.muted) dlbl += " [MUTE]";
        painter.drawText(c + QPointF(s * 1.8, -s * 0.6), dlbl);
        painter.drawText(c + QPointF(s * 1.8, s * 0.6),
                         QString("X %1 Y %2 Z %3").arg(paramVal(p, "X")).arg(paramVal(p, "Y")).arg(paramVal(p, "Z")));
    } else if (p.type == PartType::Text) {
        painter.drawText(c, p.commentText);
    } else if (p.type == PartType::OpAmp && p.wires.size() >= 3) {
        QPolygonF tri;
        tri << (c + QPointF(-s * 1.6, -s * 2.2)) << (c + QPointF(s * 2.0, 0)) << (c + QPointF(-s * 1.6, s * 2.2));
        painter.drawPolygon(tri);
        painter.drawLine(gridToScreen(p.wires[0]), c + QPointF(-s * 1.6, -s * 1.3));
        painter.drawLine(gridToScreen(p.wires[1]), c + QPointF(-s * 1.6, s * 1.3));
        painter.drawLine(c + QPointF(s * 2.0, 0), gridToScreen(p.wires[2]));
        painter.drawText(c + QPointF(-s * 1.2, -s * 0.9), "+");
        painter.drawText(c + QPointF(-s * 1.2, s * 1.5), "-");
    } else {
        // 4-terminal Active / Buffer / Transformer / Biquad block
        QRectF box(c.x() - s * 2.2, c.y() - s * 1.4, s * 4.4, s * 2.8);
        painter.setBrush(th.chartBg);
        painter.drawRect(box);
        for (size_t wi = 0; wi < p.wires.size(); ++wi) {
            QPointF tp = gridToScreen(p.wires[wi]);
            double bx = (tp.x() < c.x()) ? box.left() : box.right();
            painter.drawLine(tp, QPointF(bx, tp.y()));
        }
        QString tag = "ACT";
        switch (p.type) {
            case PartType::ActiveLowPass: tag = "LP"; break;
            case PartType::ActiveHighPass: tag = "HP"; break;
            case PartType::ActivePeakNotch: tag = "EQ"; break;
            case PartType::ActiveShelvingLP: tag = "SLP"; break;
            case PartType::ActiveShelvingHP: tag = "SHP"; break;
            case PartType::ActiveAllPass: tag = "AP"; break;
            case PartType::ActiveLinkwitzTransform: tag = "LT"; break;
            case PartType::ActiveSlope: tag = "SLP"; break;
            case PartType::Buffer: tag = p.inverted ? "-BUF" : "BUF"; break;
            case PartType::Biquad: tag = "BiQ"; break;
            case PartType::TransferFunction: tag = "G(f)"; break;
            case PartType::Transformer: tag = "TR"; break;
            default: break;
        }
        if (FilterMath::isLinearPhaseShape(p.shape)) tag += " FIR";
        painter.drawText(box, Qt::AlignCenter, tag);
        if (!p.params.empty()) {
            QString sub = formatParamLabel(p, p.params[0].name);
            painter.drawText(c + QPointF(-s * 2.0, -s * 1.7), sub);
        }
    }

    // Shorted indicator: thick black line over component body
    if (p.shorted && p.wires.size() >= 2) {
        painter.setPen(QPen(th.text, 3.0));
        painter.drawLine(gridToScreen(p.wires[0]), gridToScreen(p.wires[1]));
    }

    // Unconnected terminal red dot indicator (per manual line 916)
    if (!isGhost && p.type != PartType::Wire && p.type != PartType::Text) {
        for (size_t wi = 0; wi < p.wires.size(); ++wi) {
            if (!isTerminalConnected(p, wi)) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(Qt::red);
                painter.drawEllipse(gridToScreen(p.wires[wi]), s * 0.24, s * 0.24);
            }
        }
    }
}

void SchematicCanvas::movePartAndTerminals(SchematicPart& p, int dx, int dy, bool stretchAttached) {
    if (!proj_) return;
    auto oldWires = p.wires;
    p.cenX += dx;
    p.cenY += dy;
    for (auto& w : p.wires) {
        w.x += dx;
        w.y += dy;
    }
    if (stretchAttached) {
        auto& parts = proj_->variants[proj_->activeVariant].parts;
        for (size_t wi = 0; wi < oldWires.size() && wi < p.wires.size(); ++wi) {
            for (auto& other : parts) {
                if (&other == &p || other.type != PartType::Wire) continue;
                for (auto& ow : other.wires) {
                    if (ow == oldWires[wi]) ow = p.wires[wi];
                }
            }
        }
    }
}

void SchematicCanvas::mousePressEvent(QMouseEvent* event) {
    if (!proj_) return;
    setFocus();
    GridPoint gp = screenToGrid(event->pos());

    if (event->button() == Qt::MiddleButton || (event->button() == Qt::LeftButton && (event->modifiers() & Qt::AltModifier))) {
        panning_ = true;
        panLastPos_ = event->pos();
        return;
    }

    if (event->button() == Qt::RightButton) {
        if (drawingWire_) {
            drawingWire_ = false;
            wireChain_.clear();
            placingType_.reset();
            setCursor(Qt::ArrowCursor);
            emit placementEnded();
            update();
            return;
        }
        if (placingType_.has_value()) {
            cancelPlacement();
            return;
        }
    }

    if (event->button() == Qt::LeftButton) {
        if (drawingWire_) {
            wireChain_.push_back(gp);
            if (wireChain_.size() >= 2) {
                pushUndoSnapshot();
                SchematicPart w;
                w.id = nextPartId();
                w.type = PartType::Wire;
                w.wires = {wireChain_[wireChain_.size() - 2], wireChain_.back()};
                w.cenX = (w.wires[0].x + w.wires[1].x) / 2;
                w.cenY = (w.wires[0].y + w.wires[1].y) / 2;
                proj_->variants[proj_->activeVariant].parts.push_back(w);
                emit schematicModified();
            }
            update();
            return;
        }

        if (placingType_.has_value()) {
            pushUndoSnapshot();
            SchematicPart np;
            np.id = nextPartId();
            np.type = *placingType_;
            np.cenX = gp.x;
            np.cenY = gp.y;
            np.rotated = placingRotated_;
            if (np.type == PartType::Driver && !proj_->drivers.empty()) {
                np.modelName = proj_->drivers[0].name;
            }
            FilterMath::initDefaultPart(np);
            auto& parts = proj_->variants[proj_->activeVariant].parts;
            parts.push_back(np);
            selected_.clear();
            topSelectedIdx_ = static_cast<int>(parts.size()) - 1;
            selected_.insert(topSelectedIdx_);
            emit selectionChanged(topSelectedIdx_);
            emit schematicModified();
            cancelPlacement();
            return;
        }

        int hit = hitTestPart(event->pos());
        bool multi = event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier);
        if (hit >= 0) {
            if (multi) {
                if (selected_.count(hit)) selected_.erase(hit);
                else { selected_.insert(hit); topSelectedIdx_ = hit; }
            } else {
                if (!selected_.count(hit)) {
                    selected_.clear();
                    selected_.insert(hit);
                }
                topSelectedIdx_ = hit;
            }
            draggingParts_ = true;
            dragLastGrid_ = gp;
            pushUndoSnapshot();
            emit selectionChanged(topSelectedIdx_);
            update();
        } else {
            if (!multi) {
                selected_.clear();
                topSelectedIdx_ = -1;
                emit selectionChanged(-1);
            }
            rubberBanding_ = true;
            rubberStart_ = event->pos();
            rubberEnd_ = event->pos();
            update();
        }
    }
}

void SchematicCanvas::mouseMoveEvent(QMouseEvent* event) {
    hoverGrid_ = screenToGrid(event->pos());
    if (panning_) {
        panOffset_ += (event->pos() - panLastPos_);
        panLastPos_ = event->pos();
        update();
        return;
    }
    if (draggingParts_ && proj_) {
        int dx = hoverGrid_.x - dragLastGrid_.x;
        int dy = hoverGrid_.y - dragLastGrid_.y;
        if (dx != 0 || dy != 0) {
            bool stretch = stretchWires_;
            if (event->modifiers() & (Qt::ShiftModifier | Qt::AltModifier)) stretch = !stretch;
            auto& parts = proj_->variants[proj_->activeVariant].parts;
            for (int idx : selected_) {
                if (idx >= 0 && idx < static_cast<int>(parts.size())) {
                    movePartAndTerminals(parts[idx], dx, dy, stretch && selected_.size() == 1);
                }
            }
            dragLastGrid_ = hoverGrid_;
            emit schematicModified();
            update();
        }
        return;
    }
    if (rubberBanding_) {
        rubberEnd_ = event->pos();
        update();
        return;
    }
    if (placingType_.has_value() || drawingWire_) {
        update();
    }
}

void SchematicCanvas::mouseReleaseEvent(QMouseEvent* event) {
    panning_ = false;
    draggingParts_ = false;
    if (rubberBanding_ && proj_) {
        rubberBanding_ = false;
        QRect r = QRect(rubberStart_, rubberEnd_).normalized();
        if (r.width() > 4 && r.height() > 4) {
            double gx0 = (r.left() - panOffset_.x()) / unitPx_;
            double gy0 = (r.top() - panOffset_.y()) / unitPx_;
            double gx1 = (r.right() - panOffset_.x()) / unitPx_;
            double gy1 = (r.bottom() - panOffset_.y()) / unitPx_;
            QRectF gr(gx0, gy0, gx1 - gx0, gy1 - gy0);
            const auto& parts = proj_->variants[proj_->activeVariant].parts;
            for (int i = 0; i < static_cast<int>(parts.size()); ++i) {
                if (gr.intersects(partBoundsGrid(parts[i]))) {
                    selected_.insert(i);
                    topSelectedIdx_ = i;
                }
            }
            emit selectionChanged(topSelectedIdx_);
        }
        update();
    }
    QWidget::mouseReleaseEvent(event);
}

void SchematicCanvas::wheelEvent(QWheelEvent* event) {
    if (event->modifiers() & Qt::ControlModifier) {
        double factor = (event->angleDelta().y() > 0) ? 1.1 : 0.9;
        setZoomScale(unitPx_ * factor);
        event->accept();
    } else {
        panOffset_ += QPointF(event->angleDelta().x() * 0.4, event->angleDelta().y() * 0.4);
        update();
        event->accept();
    }
}

void SchematicCanvas::keyPressEvent(QKeyEvent* event) {
    bool shift = event->modifiers() & Qt::ShiftModifier;
    int key = event->key();
    if (key == Qt::Key_Escape) { cancelPlacement(); return; }
    if ((key == Qt::Key_Return || key == Qt::Key_Space) && drawingWire_) { cancelPlacement(); return; }
    if (key == Qt::Key_Delete || key == Qt::Key_Backspace) { deleteSelected(); return; }
    if (!(event->modifiers() & (Qt::ControlModifier | Qt::MetaModifier))) {
        if (key == Qt::Key_C) { setPlacementTool(PartType::Capacitor, shift); return; }
        if (key == Qt::Key_L) { setPlacementTool(PartType::Inductor, shift); return; }
        if (key == Qt::Key_R) { setPlacementTool(PartType::Resistor, shift); return; }
        if (key == Qt::Key_M) { setPlacementTool(PartType::Transformer, false); return; }
        if (key == Qt::Key_W) { setPlacementTool(PartType::Wire, false); return; }
        if (key == Qt::Key_G) { setPlacementTool(PartType::Ground, false); return; }
        if (key == Qt::Key_T) { setPlacementTool(PartType::Text, shift); return; }
        if (key == Qt::Key_D) { setPlacementTool(PartType::Driver, false); return; }
    }
    if (proj_ && !selected_.empty()) {
        int dx = 0, dy = 0;
        if (key == Qt::Key_Left) dx = -1;
        else if (key == Qt::Key_Right) dx = 1;
        else if (key == Qt::Key_Up) dy = -1;
        else if (key == Qt::Key_Down) dy = 1;
        if (dx != 0 || dy != 0) {
            pushUndoSnapshot();
            auto& parts = proj_->variants[proj_->activeVariant].parts;
            for (int idx : selected_) {
                if (idx >= 0 && idx < static_cast<int>(parts.size())) {
                    movePartAndTerminals(parts[idx], dx, dy, false);
                }
            }
            emit schematicModified();
            update();
            return;
        }
    }
    QWidget::keyPressEvent(event);
}

void SchematicCanvas::selectAll() {
    if (!proj_) return;
    selected_.clear();
    const auto& parts = proj_->variants[proj_->activeVariant].parts;
    for (int i = 0; i < static_cast<int>(parts.size()); ++i) selected_.insert(i);
    topSelectedIdx_ = parts.empty() ? -1 : static_cast<int>(parts.size()) - 1;
    emit selectionChanged(topSelectedIdx_);
    update();
}

void SchematicCanvas::deleteSelected() {
    if (!proj_ || selected_.empty()) return;
    auto& parts = proj_->variants[proj_->activeVariant].parts;
    int genTotal = 0, genSel = 0;
    for (int i = 0; i < static_cast<int>(parts.size()); ++i) {
        if (parts[i].type == PartType::Generator) {
            ++genTotal;
            if (selected_.count(i)) ++genSel;
        }
    }
    if (genTotal - genSel < 1) {
        QMessageBox::information(this, "VituixCAD", "Crossover must contain at least one Generator.");
        return;
    }
    pushUndoSnapshot();
    std::vector<int> desc(selected_.rbegin(), selected_.rend());
    for (int idx : desc) {
        if (idx >= 0 && idx < static_cast<int>(parts.size())) parts.erase(parts.begin() + idx);
    }
    selected_.clear();
    topSelectedIdx_ = -1;
    emit selectionChanged(-1);
    emit schematicModified();
    update();
}

void SchematicCanvas::copySelected() {
    if (!proj_) return;
    clipboard_.clear();
    const auto& parts = proj_->variants[proj_->activeVariant].parts;
    for (int idx : selected_) {
        if (idx >= 0 && idx < static_cast<int>(parts.size()) && parts[idx].type != PartType::Generator) {
            clipboard_.push_back(parts[idx]);
        }
    }
}

void SchematicCanvas::cutSelected() {
    copySelected();
    deleteSelected();
}

void SchematicCanvas::pasteAtCursor() {
    if (!proj_ || clipboard_.empty()) return;
    pushUndoSnapshot();
    auto& parts = proj_->variants[proj_->activeVariant].parts;
    selected_.clear();
    for (auto p : clipboard_) {
        p.id = nextPartId();
        p.cenX += 3;
        p.cenY += 3;
        for (auto& w : p.wires) { w.x += 3; w.y += 3; }
        parts.push_back(p);
        selected_.insert(static_cast<int>(parts.size()) - 1);
    }
    topSelectedIdx_ = static_cast<int>(parts.size()) - 1;
    emit selectionChanged(topSelectedIdx_);
    emit schematicModified();
    update();
}

void SchematicCanvas::toggleOpenSelected() {
    if (!proj_ || selected_.empty()) return;
    pushUndoSnapshot();
    auto& parts = proj_->variants[proj_->activeVariant].parts;
    for (int i : selected_) if (i >= 0 && i < static_cast<int>(parts.size())) parts[i].open = !parts[i].open;
    emit schematicModified();
    update();
}

void SchematicCanvas::toggleShortSelected() {
    if (!proj_ || selected_.empty()) return;
    pushUndoSnapshot();
    auto& parts = proj_->variants[proj_->activeVariant].parts;
    for (int i : selected_) if (i >= 0 && i < static_cast<int>(parts.size())) parts[i].shorted = !parts[i].shorted;
    emit schematicModified();
    update();
}

void SchematicCanvas::toggleInvertSelected() {
    if (!proj_ || selected_.empty()) return;
    pushUndoSnapshot();
    auto& parts = proj_->variants[proj_->activeVariant].parts;
    for (int i : selected_) if (i >= 0 && i < static_cast<int>(parts.size())) parts[i].inverted = !parts[i].inverted;
    emit schematicModified();
    update();
}

void SchematicCanvas::toggleMuteSelected() {
    if (!proj_ || selected_.empty()) return;
    pushUndoSnapshot();
    auto& parts = proj_->variants[proj_->activeVariant].parts;
    for (int i : selected_) if (i >= 0 && i < static_cast<int>(parts.size())) parts[i].muted = !parts[i].muted;
    emit schematicModified();
    update();
}

void SchematicCanvas::rotateSelected() {
    if (!proj_ || selected_.empty()) return;
    pushUndoSnapshot();
    auto& parts = proj_->variants[proj_->activeVariant].parts;
    for (int i : selected_) {
        if (i < 0 || i >= static_cast<int>(parts.size())) continue;
        auto& p = parts[i];
        if (p.type == PartType::Resistor || p.type == PartType::Capacitor || p.type == PartType::Inductor) {
            p.rotated = !p.rotated;
            p.wires = p.rotated ? std::vector<GridPoint>{{p.cenX, p.cenY + 3}, {p.cenX, p.cenY - 3}}
                                : std::vector<GridPoint>{{p.cenX - 3, p.cenY}, {p.cenX + 3, p.cenY}};
        }
    }
    emit schematicModified();
    update();
}

void SchematicCanvas::toggleHideTracesSelected() {
    if (!proj_ || selected_.empty()) return;
    auto& parts = proj_->variants[proj_->activeVariant].parts;
    for (int i : selected_) if (i >= 0 && i < static_cast<int>(parts.size())) parts[i].hideTraces = !parts[i].hideTraces;
    emit schematicModified();
    update();
}

void SchematicCanvas::toggleRawResponseSelected() {
    if (!proj_ || selected_.empty()) return;
    auto& parts = proj_->variants[proj_->activeVariant].parts;
    for (int i : selected_) if (i >= 0 && i < static_cast<int>(parts.size())) parts[i].rawResponse = !parts[i].rawResponse;
    emit schematicModified();
    update();
}

void SchematicCanvas::setOptimizeSelected(int mode) {
    if (!proj_ || selected_.empty()) return;
    auto& parts = proj_->variants[proj_->activeVariant].parts;
    for (int i : selected_) {
        if (i < 0 || i >= static_cast<int>(parts.size()) || parts[i].params.empty()) continue;
        bool& opt = parts[i].params[0].optimize;
        if (mode > 0) opt = true;
        else if (mode == 0) opt = false;
        else opt = !opt;
    }
    emit selectionChanged(topSelectedIdx_);
    update();
}

QPixmap SchematicCanvas::renderSchematicPixmap() const {
    QPixmap pm(size());
    pm.fill(Theme::colors().schematicBg);
    const_cast<SchematicCanvas*>(this)->render(&pm);
    return pm;
}

void SchematicCanvas::contextMenuEvent(QContextMenuEvent* event) {
    QMenu m(this);
    if (topSelectedIdx_ >= 0 && proj_ && topSelectedIdx_ < static_cast<int>(proj_->variants[proj_->activeVariant].parts.size())) {
        QString guid = proj_->variants[proj_->activeVariant].parts[topSelectedIdx_].guid;
        if (!guid.isEmpty()) {
            m.addAction("Tune block...", this, [this, guid]() { emit tuneBlockRequested(guid); });
        }
    }
    m.addAction("Pan to center", this, [this]() { zoomFit(); });
    m.addAction("Undo", QKeySequence::Undo, this, &SchematicCanvas::undo);
    m.addAction("Redo", QKeySequence::Redo, this, &SchematicCanvas::redo);
    m.addSeparator();
    m.addAction("Select all", QKeySequence::SelectAll, this, &SchematicCanvas::selectAll);
    m.addAction("Cut", QKeySequence::Cut, this, &SchematicCanvas::cutSelected);
    m.addAction("Copy", QKeySequence::Copy, this, &SchematicCanvas::copySelected);
    m.addAction("Copy Biquad coeffs", this, [this]() { emit biquadCopyRequested(); });
    m.addAction("Paste", QKeySequence::Paste, this, &SchematicCanvas::pasteAtCursor);
    m.addAction("Delete", QKeySequence::Delete, this, &SchematicCanvas::deleteSelected);
    m.addSeparator();
    m.addAction("Open", this, &SchematicCanvas::toggleOpenSelected);
    m.addAction("Short", this, &SchematicCanvas::toggleShortSelected);
    m.addAction("Invert", this, &SchematicCanvas::toggleInvertSelected);
    m.addAction("Mute", this, &SchematicCanvas::toggleMuteSelected);
    m.addAction("Rotate", this, &SchematicCanvas::rotateSelected);
    m.addAction("Hide traces", this, &SchematicCanvas::toggleHideTracesSelected);
    m.addAction("Raw response", this, &SchematicCanvas::toggleRawResponseSelected);
    m.addSeparator();
    m.addAction("Optimize On", this, [this]() { setOptimizeSelected(1); });
    m.addAction("Optimize Toggle", this, [this]() { setOptimizeSelected(-1); });
    m.addAction("Optimize Off", this, [this]() { setOptimizeSelected(0); });
    m.addSeparator();
    m.addAction("Driver layout...", this, [this]() { emit driverLayoutRequested(); });
    m.addSeparator();
    m.addAction("Copy image", this, [this]() { QApplication::clipboard()->setPixmap(renderSchematicPixmap()); });
    m.addAction("Export image...", this, [this]() {
        QString fn = QFileDialog::getSaveFileName(this, "Export Schematic", "", "PNG (*.png)");
        if (!fn.isEmpty()) renderSchematicPixmap().save(fn, "PNG");
    });
    m.exec(event->globalPos());
}

} // namespace vtx
