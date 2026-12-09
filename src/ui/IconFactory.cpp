#include "IconFactory.h"
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <cmath>

namespace vtx {

QIcon IconFactory::icon(const QString& name, int size) {
    const int dpr = 2;
    QPixmap pm(size * dpr, size * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const double s = size;
    const double m = s * 0.16;

    if (name == "add_green") {
        p.setPen(QPen(QColor(35, 130, 80), 1.2));
        p.setBrush(QColor(82, 185, 130));
        p.drawEllipse(QRectF(2, 2, s - 4, s - 4));
        p.setPen(QPen(Qt::white, 2.4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(s / 2, 5), QPointF(s / 2, s - 5));
        p.drawLine(QPointF(5, s / 2), QPointF(s - 5, s / 2));
    } else if (name == "remove_teal") {
        p.setPen(QPen(QColor(35, 130, 120), 1.2));
        p.setBrush(QColor(90, 195, 175));
        p.drawEllipse(QRectF(2, 2, s - 4, s - 4));
        p.setPen(QPen(Qt::white, 2.4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(5, s / 2), QPointF(s - 5, s / 2));
    } else if (name == "delete_red") {
        p.setPen(QPen(QColor(210, 35, 35), 2.8, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(4, 4), QPointF(s - 4, s - 4));
        p.drawLine(QPointF(s - 4, 4), QPointF(4, s - 4));
    } else if (name == "color_wheel") {
        QConicalGradient grad(QPointF(s / 2, s / 2), 0);
        grad.setColorAt(0.0, Qt::red);
        grad.setColorAt(0.17, Qt::yellow);
        grad.setColorAt(0.33, Qt::green);
        grad.setColorAt(0.5, Qt::cyan);
        grad.setColorAt(0.67, Qt::blue);
        grad.setColorAt(0.83, Qt::magenta);
        grad.setColorAt(1.0, Qt::red);
        p.setPen(QPen(QColor(110, 110, 110), 1.0));
        p.setBrush(grad);
        p.drawEllipse(QRectF(2.5, 2.5, s - 5, s - 5));
        p.setBrush(Qt::white);
        p.drawEllipse(QRectF(s * 0.36, s * 0.36, s * 0.28, s * 0.28));
    } else if (name == "open_folder") {
        p.setPen(QPen(QColor(170, 130, 30), 1.1));
        p.setBrush(QColor(248, 215, 110));
        QPainterPath path;
        path.moveTo(2, 5);
        path.lineTo(7, 5);
        path.lineTo(9, 7);
        path.lineTo(s - 3, 7);
        path.lineTo(s - 3, s - 4);
        path.lineTo(2, s - 4);
        path.closeSubpath();
        p.drawPath(path);
        p.setBrush(QColor(255, 232, 145));
        p.drawPolygon(QPolygonF({{2, s - 4}, {4.5, 8.5}, {s - 1.5, 8.5}, {s - 3, s - 4}}));
    } else if (name == "arrow_up" || name == "arrow_down") {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(50, 50, 55));
        if (name == "arrow_up") {
            p.drawPolygon(QPolygonF({{s / 2, 5}, {s - 5, s - 5}, {5, s - 5}}));
        } else {
            p.drawPolygon(QPolygonF({{5, 5}, {s - 5, 5}, {s / 2, s - 5}}));
        }
    } else if (name == "scale_expand") {
        p.setPen(QPen(QColor(50, 50, 55), 1.2));
        p.setBrush(QColor(80, 90, 105));
        p.drawPolygon(QPolygonF({{s / 2, 2}, {s - 5, 7}, {5, 7}}));
        p.drawPolygon(QPolygonF({{5, s - 7}, {s - 5, s - 7}, {s / 2, s - 2}}));
    } else if (name == "scale_compress") {
        p.setPen(QPen(QColor(50, 50, 55), 1.2));
        p.setBrush(QColor(80, 90, 105));
        p.drawPolygon(QPolygonF({{5, 3}, {s - 5, 3}, {s / 2, 8}}));
        p.drawPolygon(QPolygonF({{s / 2, s - 8}, {s - 5, s - 3}, {5, s - 3}}));
    } else if (name == "active_lp") {
        p.setPen(QPen(Qt::red, 1.8));
        QPainterPath path;
        path.moveTo(m, s * 0.32);
        path.lineTo(s * 0.52, s * 0.32);
        path.quadTo(s * 0.65, s * 0.32, s - m, s - m);
        p.drawPath(path);
    } else if (name == "active_hp") {
        p.setPen(QPen(Qt::blue, 1.8));
        QPainterPath path;
        path.moveTo(m, s - m);
        path.quadTo(s * 0.35, s * 0.32, s * 0.48, s * 0.32);
        path.lineTo(s - m, s * 0.32);
        p.drawPath(path);
    } else if (name == "active_peq") {
        p.setPen(QPen(Qt::red, 1.7));
        QPainterPath path;
        path.moveTo(m, s * 0.65);
        path.cubicTo(s * 0.35, s * 0.65, s * 0.35, s * 0.25, s * 0.5, s * 0.25);
        path.cubicTo(s * 0.65, s * 0.25, s * 0.65, s * 0.65, s - m, s * 0.65);
        p.drawPath(path);
    } else if (name == "shelv_lp") {
        p.setPen(QPen(Qt::red, 1.7));
        QPainterPath path;
        path.moveTo(m, s * 0.3);
        path.lineTo(s * 0.4, s * 0.3);
        path.lineTo(s * 0.6, s * 0.72);
        path.lineTo(s - m, s * 0.72);
        p.drawPath(path);
    } else if (name == "shelv_hp") {
        p.setPen(QPen(Qt::red, 1.7));
        QPainterPath path;
        path.moveTo(m, s * 0.72);
        path.lineTo(s * 0.4, s * 0.72);
        path.lineTo(s * 0.6, s * 0.3);
        path.lineTo(s - m, s * 0.3);
        p.drawPath(path);
    } else if (name == "allpass") {
        p.setPen(QPen(Qt::blue, 1.7));
        p.drawLine(QPointF(m, s * 0.35), QPointF(s * 0.45, s * 0.35));
        p.drawLine(QPointF(s * 0.45, s * 0.35), QPointF(s * 0.55, s * 0.75));
        p.drawLine(QPointF(s * 0.55, s * 0.75), QPointF(s - m, s * 0.75));
    } else if (name == "linkwitz") {
        p.setPen(QPen(QColor(0, 140, 0), 1.7));
        QPainterPath path;
        path.moveTo(m, s * 0.72);
        path.cubicTo(s * 0.38, s * 0.72, s * 0.38, s * 0.28, s * 0.5, s * 0.28);
        path.cubicTo(s * 0.62, s * 0.28, s * 0.62, s * 0.72, s - m, s * 0.72);
        p.drawPath(path);
    } else if (name == "slope") {
        p.setPen(QPen(Qt::red, 1.7));
        p.drawLine(QPointF(m, s * 0.3), QPointF(s - m, s * 0.72));
    } else if (name == "buffer") {
        p.setPen(QPen(Qt::black, 1.6));
        p.drawPolygon(QPolygonF({{s * 0.28, s * 0.22}, {s * 0.76, s * 0.5}, {s * 0.28, s * 0.78}}));
    } else if (name == "opamp") {
        p.setPen(QPen(Qt::black, 1.5));
        p.drawPolygon(QPolygonF({{s * 0.3, s * 0.2}, {s * 0.76, s * 0.5}, {s * 0.3, s * 0.8}}));
        p.drawLine(QPointF(2, s * 0.35), QPointF(s * 0.3, s * 0.35));
        p.drawLine(QPointF(2, s * 0.65), QPointF(s * 0.3, s * 0.65));
        p.drawLine(QPointF(s * 0.76, s * 0.5), QPointF(s - 2, s * 0.5));
    } else if (name == "capacitor") {
        p.setPen(QPen(Qt::black, 1.6));
        p.drawLine(QPointF(2, s / 2), QPointF(s * 0.42, s / 2));
        p.drawLine(QPointF(s * 0.58, s / 2), QPointF(s - 2, s / 2));
        p.drawLine(QPointF(s * 0.42, s * 0.22), QPointF(s * 0.42, s * 0.78));
        p.drawLine(QPointF(s * 0.58, s * 0.22), QPointF(s * 0.58, s * 0.78));
    } else if (name == "resistor") {
        p.setPen(QPen(Qt::black, 1.5));
        p.drawLine(QPointF(2, s / 2), QPointF(s * 0.24, s / 2));
        p.drawRect(QRectF(s * 0.24, s * 0.34, s * 0.52, s * 0.32));
        p.drawLine(QPointF(s * 0.76, s / 2), QPointF(s - 2, s / 2));
    } else if (name == "inductor") {
        p.setPen(QPen(Qt::black, 1.5));
        p.drawLine(QPointF(2, s * 0.58), QPointF(s * 0.18, s * 0.58));
        for (int i = 0; i < 3; ++i) {
            double x0 = s * 0.18 + i * s * 0.21;
            p.drawArc(QRectF(x0, s * 0.34, s * 0.21, s * 0.48), 0, 180 * 16);
        }
        p.drawLine(QPointF(s * 0.81, s * 0.58), QPointF(s - 2, s * 0.58));
    } else if (name == "transformer") {
        p.setPen(QPen(Qt::black, 1.4));
        p.drawEllipse(QRectF(s * 0.2, s * 0.26, s * 0.36, s * 0.48));
        p.drawEllipse(QRectF(s * 0.44, s * 0.26, s * 0.36, s * 0.48));
    } else if (name == "driver") {
        p.setPen(QPen(Qt::black, 1.5));
        p.drawRect(QRectF(s * 0.24, s * 0.34, s * 0.22, s * 0.32));
        p.drawPolygon(QPolygonF({{s * 0.46, s * 0.34}, {s * 0.76, s * 0.18}, {s * 0.76, s * 0.82}, {s * 0.46, s * 0.66}}));
    } else if (name == "ground") {
        p.setPen(QPen(Qt::black, 1.5));
        p.drawLine(QPointF(s / 2, s * 0.16), QPointF(s / 2, s * 0.48));
        p.drawPolygon(QPolygonF({{s * 0.24, s * 0.48}, {s * 0.76, s * 0.48}, {s / 2, s * 0.84}}));
    } else if (name == "wire") {
        p.setPen(QPen(Qt::black, 1.6));
        p.drawLine(QPointF(s * 0.22, s / 2), QPointF(s * 0.78, s / 2));
        p.setBrush(Qt::black);
        p.drawEllipse(QPointF(s * 0.22, s / 2), 2.0, 2.0);
        p.drawEllipse(QPointF(s * 0.78, s / 2), 2.0, 2.0);
    } else if (name == "cancel") {
        p.setPen(QPen(QColor(20, 60, 120), 2.0));
        p.drawLine(QPointF(5, 5), QPointF(s - 5, s - 5));
        p.drawLine(QPointF(s - 5, 5), QPointF(5, s - 5));
    }

    return QIcon(pm);
}

} // namespace vtx
