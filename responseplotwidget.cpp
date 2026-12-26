/*
 * responseplotwidget.cpp — custom painter-based S11/VSWR plot.
 */
#include "responseplotwidget.h"

#include <QPainter>
#include <QPainterPath>
#include <QFontMetrics>
#include <cmath>
#include <algorithm>

ResponsePlotWidget::ResponsePlotWidget(QWidget *parent) : QWidget(parent) {
    setMinimumHeight(160);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    setBackgroundRole(QPalette::Base);
    setAutoFillBackground(true);
}

void ResponsePlotWidget::setSweepData(const std::vector<rf::SweepPoint> &data) {
    m_data = data;
    update();
}

// ---- Helpers --------------------------------------------------------

static QString freqLabel(double f) {
    if      (f >= 1e9) return QString("%1 GHz").arg(f/1e9, 0, 'f', 2);
    else if (f >= 1e6) return QString("%1 MHz").arg(f/1e6, 0, 'f', 2);
    else if (f >= 1e3) return QString("%1 kHz").arg(f/1e3, 0, 'f', 2);
    return QString("%1 Hz").arg(f, 0, 'f', 0);
}

void ResponsePlotWidget::drawGrid(QPainter &p, const QRectF &plot,
                                   double f_min, double f_max,
                                   double y_min, double y_max,
                                   const QString &ylabel,
                                   bool showXLabels) const
{
    const int NX = 5, NY = 5;

    // ---- Grid lines ----------------------------------------------------
    p.setPen(QPen(QColor(210, 210, 210), 0.7));
    p.setBrush(Qt::NoBrush);
    for (int i = 0; i <= NX; ++i) {
        double x = plot.left() + plot.width() * i / NX;
        p.drawLine(QPointF(x, plot.top()), QPointF(x, plot.bottom()));
    }
    for (int i = 0; i <= NY; ++i) {
        double y = plot.bottom() - plot.height() * i / NY;
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
    }

    // ---- Y-axis tick labels -------------------------------------------
    p.setFont(QFont("Arial", 9));
    for (int i = 0; i <= NY; ++i) {
        double y  = plot.bottom() - plot.height() * i / NY;
        double yv = y_min + (y_max - y_min) * i / NY;
        p.setPen(QColor(100, 100, 100));
        QString lbl = QString::number(yv, 'f', 1);
        QFontMetrics fm(p.font());
        p.drawText(QPointF(plot.left() - fm.horizontalAdvance(lbl) - 4, y + 4), lbl);
    }

    // ---- Y-axis title (rotated 90°, centred on the axis) ---------------
    {
        p.setFont(QFont("Arial", 9, QFont::Bold));
        QFontMetrics fm(p.font());
        p.setPen(QColor(60, 60, 60));
        p.save();
        // Place it just to the left of where tick labels end
        double cx = plot.left() - fm.horizontalAdvance("-50.0") - 4 - fm.height() - 2;
        double cy = plot.top() + plot.height() / 2.0;
        p.translate(cx, cy);
        p.rotate(-90);
        p.drawText(QPointF(-fm.horizontalAdvance(ylabel) / 2.0, fm.ascent() / 2.0), ylabel);
        p.restore();
    }

    // ---- X-axis tick labels (bottom subplot only) ---------------------
    if (showXLabels) {
        // Choose one unit for all ticks based on the sweep range
        double unitFactor;
        QString unitStr;
        if      (f_max >= 1e9) { unitFactor = 1e9;  unitStr = "GHz"; }
        else if (f_max >= 1e6) { unitFactor = 1e6;  unitStr = "MHz"; }
        else if (f_max >= 1e3) { unitFactor = 1e3;  unitStr = "kHz"; }
        else                   { unitFactor = 1.0;  unitStr = "Hz";  }

        p.setFont(QFont("Arial", 9));
        for (int i = 0; i <= NX; ++i) {
            double x  = plot.left() + plot.width() * i / NX;
            double fv = (f_min + (f_max - f_min) * i / NX) / unitFactor;
            QString lbl = QString::number(fv, 'f', 2);
            p.setPen(QColor(100, 100, 100));
            QFontMetrics fm(p.font());
            p.drawText(QPointF(x - fm.horizontalAdvance(lbl) / 2.0, plot.bottom() + 16), lbl);
        }
        // Unit label to the right of the last tick, same baseline
        p.setFont(QFont("Arial", 9, QFont::Bold));
        p.setPen(QColor(60, 60, 60));
        p.drawText(QPointF(plot.right() + 5, plot.bottom() + 16), unitStr);
    }

    // ---- Axes border (brush MUST be NoBrush or it floods the plot) -----
    p.setPen(QPen(QColor(80, 80, 80), 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawRect(plot);
}

void ResponsePlotWidget::drawCurve(QPainter &p, const QRectF &plot,
                                    double f_min, double f_max,
                                    double y_min, double y_max,
                                    const std::vector<std::pair<double,double>> &pts,
                                    QColor col) const
{
    if (pts.empty()) return;
    auto toPixel = [&](double f, double y) -> QPointF {
        double px = plot.left() + (f - f_min) / (f_max - f_min + 1e-30) * plot.width();
        double py = plot.bottom() - (y - y_min) / (y_max - y_min + 1e-30) * plot.height();
        return QPointF(px, py);
    };

    QPainterPath path;
    bool first = true;
    for (auto &[f, y] : pts) {
        double yc = std::max(y_min, std::min(y_max, y));
        QPointF pt = toPixel(f, yc);
        if (first) { path.moveTo(pt); first = false; }
        else        path.lineTo(pt);
    }
    p.setPen(QPen(col, 1.8));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
}

// ---- Paint ----------------------------------------------------------

void ResponsePlotWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    if (m_data.empty()) {
        p.setPen(Qt::gray);
        p.drawText(rect(), Qt::AlignCenter, "No sweep data — enable sweep in Setup");
        return;
    }

    double f_min = m_data.front().freq_Hz;
    double f_max = m_data.back().freq_Hz;

    // S11 (return loss, dB)
    std::vector<std::pair<double,double>> s11_pts, vswr_pts;
    double rl_min = 0.0, rl_max = 0.0;
    double vswr_min = 1.0, vswr_max = 1.0;
    for (auto &sp : m_data) {
        s11_pts.push_back({sp.freq_Hz, sp.rl_dB});
        vswr_pts.push_back({sp.freq_Hz, sp.vswr_val});
        rl_min = std::min(rl_min, sp.rl_dB);
        rl_max = std::max(rl_max, sp.rl_dB);
        vswr_max = std::max(vswr_max, sp.vswr_val);
    }
    rl_min = std::floor(rl_min / 5.0) * 5.0;
    rl_max = std::ceil(rl_max / 5.0) * 5.0 + 5.0;
    vswr_max = std::ceil(vswr_max);
    if (vswr_max < 5.0) vswr_max = 5.0;

    // Layout: two subplots stacked vertically
    // margin_l: room for rotated Y-title + tick labels (~56 px)
    // margin_r: room for unit label ("GHz") after last x-tick (~36 px)
    int margin_l = 60, margin_r = 36, margin_t = 22, margin_b = 38;
    int half = (height() - margin_t - margin_b) / 2;

    QRectF plotRL(margin_l, margin_t, width() - margin_l - margin_r, half - 6);
    QRectF plotVS(margin_l, margin_t + half + 6, width() - margin_l - margin_r, half - 6);

    // S11
    // Pre-compute BW shaded region using a FIXED absolute threshold.
    //
    // Using rl_peak − 3 as threshold causes the BW to change with the number
    // of sweep points, because the measured peak depends on whether a point
    // lands exactly at the match frequency.  A fixed threshold is completely
    // independent of sweep density.
    //
    // Threshold: RL ≥ 10 dB  ↔  |S11| ≤ −10 dB  ↔  VSWR ≤ 1.92
    // (the standard "10 dB return-loss bandwidth" used in RF design)
    static constexpr double BW_THRESH_DB = 10.0;

    double xBW_lo = -1.0, xBW_hi = -1.0;
    QString bwLabel;
    bool bwShaded = false;
    {
        // f_c: frequency at the RL peak (minimum reflection = best match)
        size_t peak_idx = 0;
        double rl_peak  = s11_pts[0].second;
        for (size_t i = 1; i < s11_pts.size(); ++i) {
            if (s11_pts[i].second > rl_peak) { rl_peak = s11_pts[i].second; peak_idx = i; }
        }
        double f_c = s11_pts[peak_idx].first;

        // Only compute BW when peak actually clears the 10 dB threshold
        if (rl_peak >= BW_THRESH_DB) {
            auto toX = [&](double f) {
                return plotRL.left() + (f - f_min) / (f_max - f_min + 1e-30) * plotRL.width();
            };

            // f_l: first 10 dB crossing to the LEFT of f_c (closest crossing)
            // If the sweep starts above the threshold, use f_min as the left edge.
            double f_lo = -1.0;
            bool   lo_exact = false;
            for (int i = (int)peak_idx; i > 0; --i) {
                double y0 = s11_pts[i-1].second, y1 = s11_pts[i].second;
                if (y0 < BW_THRESH_DB && y1 >= BW_THRESH_DB) {
                    double t = (BW_THRESH_DB - y0) / (y1 - y0 + 1e-60);
                    f_lo = s11_pts[i-1].first + t * (s11_pts[i].first - s11_pts[i-1].first);
                    lo_exact = true;
                    break;
                }
            }
            if (f_lo < 0.0 && s11_pts[0].second >= BW_THRESH_DB)
                f_lo = f_min; // left edge is at or beyond sweep start

            // f_h: first 10 dB crossing to the RIGHT of f_c (closest crossing)
            // If the sweep ends above the threshold, use f_max as the right edge.
            double f_hi = -1.0;
            bool   hi_exact = false;
            for (size_t i = peak_idx; i + 1 < s11_pts.size(); ++i) {
                double y0 = s11_pts[i].second, y1 = s11_pts[i+1].second;
                if (y0 >= BW_THRESH_DB && y1 < BW_THRESH_DB) {
                    double t = (BW_THRESH_DB - y0) / (y1 - y0 + 1e-60);
                    f_hi = s11_pts[i].first + t * (s11_pts[i+1].first - s11_pts[i].first);
                    hi_exact = true;
                    break;
                }
            }
            if (f_hi < 0.0 && s11_pts.back().second >= BW_THRESH_DB)
                f_hi = f_max; // right edge is at or beyond sweep end

            if (f_lo > 0.0 && f_hi > 0.0) {
                double bw = f_hi - f_lo;
                double q  = f_c / (bw + 1e-30);
                xBW_lo  = toX(f_lo);
                xBW_hi  = toX(f_hi);
                // Prefix ">" when one or both edges hit the sweep boundary
                QString prefix = (lo_exact && hi_exact) ? "" : ">";
                bwLabel = QString("%1BW=%2  Q=%3")
                              .arg(prefix)
                              .arg(freqLabel(bw))
                              .arg(q, 0, 'f', 1);
                bwShaded = true;
            }
        }
    }

    // Shaded BW band drawn BEFORE grid+curve so the curve sits on top.
    // IMPORTANT: reset brush to NoBrush immediately after — otherwise the
    // green brush leaks into drawGrid's p.drawRect(plot) border call and
    // floods the entire plot area with the fill colour.
    if (bwShaded) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 210, 90, 45));
        p.drawRect(QRectF(xBW_lo, plotRL.top(), xBW_hi - xBW_lo, plotRL.height()));
        p.setBrush(Qt::NoBrush);
    }

    // RL (dB) subplot — no X-axis labels: shared axis lives on the VSWR plot below
    drawGrid(p, plotRL, f_min, f_max, rl_min, rl_max, "RL (dB)", /*showXLabels=*/false);
    drawCurve(p, plotRL, f_min, f_max, rl_min, rl_max, s11_pts, QColor(50, 100, 220));

    // BW label with dark pill background — drawn on top of curve, no threshold line
    if (bwShaded) {
        const QColor bwColor(0, 220, 90);
        auto labelWithBg = [&](const QString &txt, double lx, double ly, int ptSize) {
            p.setFont(QFont("Arial", ptSize, QFont::Bold));
            QFontMetrics fm(p.font());
            double tw = fm.horizontalAdvance(txt);
            QRectF bg(lx - 3, ly - fm.ascent() - 1, tw + 6, fm.height() + 2);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(20, 20, 20, 200));
            p.drawRoundedRect(bg, 3, 3);
            p.setPen(bwColor);
            p.setBrush(Qt::NoBrush);
            p.drawText(QPointF(lx, ly), txt);
        };
        p.setFont(QFont("Arial", 10, QFont::Bold));
        QFontMetrics fm(p.font());
        double tw   = fm.horizontalAdvance(bwLabel);
        double xMid = (xBW_lo + xBW_hi) / 2.0;
        double bx   = std::max(plotRL.left() + 4.0,
                      std::min(plotRL.right() - tw - 4.0, xMid - tw / 2.0));
        double by   = plotRL.top() + fm.ascent() + 6;
        labelWithBg(bwLabel, bx, by, 10);
    }

    // Design frequency marker
    auto drawFMarker = [&](const QRectF &plot) {
        double fx = plot.left() + (m_designFreq - f_min) / (f_max - f_min + 1e-30) * plot.width();
        if (fx >= plot.left() && fx <= plot.right()) {
            p.setPen(QPen(QColor(200, 80, 80), 1.0, Qt::DashLine));
            p.drawLine(QPointF(fx, plot.top()), QPointF(fx, plot.bottom()));
        }
    };
    drawFMarker(plotRL);

    // VSWR
    drawGrid(p, plotVS, f_min, f_max, vswr_min, vswr_max, "VSWR");
    drawCurve(p, plotVS, f_min, f_max, vswr_min, vswr_max, vswr_pts, QColor(220, 120, 30));
    drawFMarker(plotVS);
}
