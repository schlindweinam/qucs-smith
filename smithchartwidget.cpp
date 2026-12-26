/*
 * smithchartwidget.cpp — Custom QPainter Smith chart.
 *
 * Design decisions:
 *   • Pure QPainter — no external charting libraries.
 *   • The chart lives in the Γ-plane (reflection coefficient).
 *     Every normalized load z maps to Γ = (z-1)/(z+1), which maps to
 *     a pixel position on the unit disc.
 *   • Constant-R circles: center ((R/(R+1)), 0), radius 1/(R+1).
 *   • Constant-X arcs:    center (1, 1/X),     radius 1/|X|.
 */
#include "smithchartwidget.h"

#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <cmath>

static constexpr double PI = 3.14159265358979323846;

// Dark-theme palette colours
static const QColor kBg        { 18,  18,  22};
static const QColor kRim       { 90, 130, 160};
static const QColor kGridR     {50,  90, 130};
static const QColor kGridX     {60, 120,  70};
static const QColor kGridG     {150, 90,  30};  // admittance G circles
static const QColor kGridB     {140,120,  40};  // admittance B arcs
static const QColor kVswr      {160, 80,  80};
static const QColor kQLbl      {150, 140, 200};
static const QColor kLabelR    {100, 160, 210};
static const QColor kLabelX    { 90, 175, 100};
static const QColor kLabelG    {210, 140,  70};  // admittance labels
static const QColor kLabelB    {190, 170,  60};  // admittance labels
static const QColor kPathStart {230,  80,  80};
static const QColor kPathEnd   { 60, 200,  90};
static const QColor kCenter    {200, 200, 200};

SmithChartWidget::SmithChartWidget(QWidget *parent) : QWidget(parent) {
    setMinimumSize(320, 320);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMouseTracking(true);
    // Solid dark background filled by drawBackground
    setAutoFillBackground(false);
}

void SmithChartWidget::refresh() {
    if (!m_model) {
        m_pathGamma.clear();
        m_pathZ.clear();
        update();
        return;
    }
    auto steps = m_model->computeSteps(m_model->freq());
    m_pathGamma.clear();
    m_pathZ.clear();
    m_pathGamma.reserve(steps.size());
    m_pathZ.reserve(steps.size());
    double Z0 = m_model->Z0();
    for (auto &Z : steps) {
        m_pathZ.push_back(Z);
        rf::Cplx z_norm = rf::normalize(Z, Z0);
        m_pathGamma.push_back(rf::reflect(z_norm));
    }
    update();
}

// ---- Geometry -------------------------------------------------------

void SmithChartWidget::resizeEvent(QResizeEvent *) {
    double side = std::min(width(), height()) - 20.0;
    m_radius = side / 2.0;
    m_center = QPointF(width() / 2.0, height() / 2.0);
}

QPointF SmithChartWidget::gammaToPixel(rf::Cplx g) const {
    return QPointF(m_center.x() + g.real() * m_radius,
                   m_center.y() - g.imag() * m_radius);
}

rf::Cplx SmithChartWidget::pixelToGamma(QPointF px) const {
    return rf::Cplx((px.x() - m_center.x()) / m_radius,
                    -(px.y() - m_center.y()) / m_radius);
}

// ---- Mouse ----------------------------------------------------------

static constexpr double HIT_RADIUS_PX = 10.0;

int SmithChartWidget::hitTestDot(QPointF px) const {
    // All dots except ZL (index 0) are normally draggable: intermediates + Zin (last).
    // S2P elements are not tunable — their endpoint dot is not draggable.
    int n = static_cast<int>(m_pathGamma.size());
    if (n < 2 || !m_model) return -1;
    // Iterate in reverse so Zin (last) takes priority on overlap
    for (int i = n - 1; i >= 1; --i) {
        // Dot i corresponds to the endpoint of element[i-1]
        if (m_model && (i - 1) < static_cast<int>(m_model->elements().size())) {
            const auto &e = m_model->elements()[i - 1];
            if (e.type == rf::ElemType::SeriesS2P || e.type == rf::ElemType::ShuntS2P)
                continue;  // S2P elements cannot be tuned by dragging
        }
        QPointF dp = gammaToPixel(m_pathGamma[static_cast<size_t>(i)]);
        double dx = px.x() - dp.x(), dy = px.y() - dp.y();
        if (std::hypot(dx, dy) <= HIT_RADIUS_PX)
            return i;
    }
    return -1;
}

rf::Cplx SmithChartWidget::projectToArc(rf::Cplx gammaCursor, int elemIdx) const {
    // elemIdx: 0-based element index (the element whose end-point is dot elemIdx+1 in pathZ)
    rf::Cplx Z_start = m_pathZ[static_cast<size_t>(elemIdx)];
    double   Z0      = m_model->Z0();
    rf::Cplx z_cur   = rf::z_from_gamma(gammaCursor) * Z0; // physical Z under cursor

    const auto &e = m_model->elements()[elemIdx];
    rf::Cplx Z_proj;

    bool isSeries = (e.type == rf::ElemType::SeriesL ||
                     e.type == rf::ElemType::SeriesC ||
                     e.type == rf::ElemType::SeriesR);
    bool isShunt  = (e.type == rf::ElemType::ShuntL  ||
                     e.type == rf::ElemType::ShuntC  ||
                     e.type == rf::ElemType::ShuntR  ||
                     e.type == rf::ElemType::OpenStub ||
                     e.type == rf::ElemType::ShortStub);

    if (isSeries) {
        // Constrain to constant-R circle: keep Re(Z_start), vary Im
        Z_proj = rf::Cplx(Z_start.real(), z_cur.imag());
    } else if (isShunt) {
        // Constrain to constant-G circle: keep Re(1/Z_start), vary Im(Y)
        if (std::abs(Z_start) < 1e-20) return Z_start;
        rf::Cplx Y_start = 1.0 / Z_start;
        rf::Cplx Y_cur   = (std::abs(z_cur) < 1e-20) ? rf::Cplx(1e10, 0) : 1.0 / z_cur;
        rf::Cplx Y_proj  = rf::Cplx(Y_start.real(), Y_cur.imag());
        if (std::abs(Y_proj) < 1e-20) return Z_start;
        Z_proj = 1.0 / Y_proj;
    } else {
        // T-line / stub: constrain to |Γ| circle = |Γ_start|
        double mag_start = std::abs(m_pathGamma[static_cast<size_t>(elemIdx)]);
        double mag_cur   = std::abs(gammaCursor);
        if (mag_cur < 1e-10) return Z_start;
        // scale cursor Γ to |Γ_start|
        rf::Cplx g_proj = gammaCursor * (mag_start / mag_cur);
        Z_proj = rf::z_from_gamma(g_proj) * Z0;
    }

    // Clamp result: Re(Z) must be >= 0 to stay inside unit disc
    if (Z_proj.real() < 0.0)
        Z_proj = rf::Cplx(0.0, Z_proj.imag());

    return Z_proj;
}

bool SmithChartWidget::invertToValue(rf::MatchElement &elem,
                                     rf::Cplx Z_start, rf::Cplx Z_end) const {
    double freq = m_model->freq();
    double omega = 2.0 * PI * freq;

    switch (elem.type) {
        case rf::ElemType::SeriesL: {
            double X = Z_end.imag() - Z_start.imag();
            if (omega < 1e-30 || X < 1e-30) return false;
            elem.value = X / omega;
            return true;
        }
        case rf::ElemType::SeriesC: {
            double X = Z_end.imag() - Z_start.imag();
            if (omega < 1e-30 || X >= 0.0) return false;
            elem.value = -1.0 / (omega * X);
            return true;
        }
        case rf::ElemType::SeriesR: {
            double R = Z_end.real() - Z_start.real();
            if (R < 1e-30) return false;
            elem.value = R;
            return true;
        }
        case rf::ElemType::ShuntL: {
            if (std::abs(Z_start) < 1e-20 || std::abs(Z_end) < 1e-20) return false;
            double B  = (1.0 / Z_end).imag() - (1.0 / Z_start).imag(); // ΔB = -1/(ωL)
            if (omega < 1e-30 || B >= 0.0) return false;
            elem.value = -1.0 / (omega * B);
            return true;
        }
        case rf::ElemType::ShuntC: {
            if (std::abs(Z_start) < 1e-20 || std::abs(Z_end) < 1e-20) return false;
            double B  = (1.0 / Z_end).imag() - (1.0 / Z_start).imag(); // ΔB = ωC
            if (omega < 1e-30 || B < 1e-30) return false;
            elem.value = B / omega;
            return true;
        }
        case rf::ElemType::ShuntR: {
            if (std::abs(Z_start) < 1e-20 || std::abs(Z_end) < 1e-20) return false;
            double G  = (1.0 / Z_end).real() - (1.0 / Z_start).real();
            if (G < 1e-30) return false;
            elem.value = 1.0 / G;
            return true;
        }
        case rf::ElemType::TLine: {
            // Series TL: tan(θ) = j·Zt·(Zend-Zstart)/(Zstart·Zend - Zt²)
            double Zt = elem.Zt;
            rf::Cplx num = rf::Cplx(0,1) * Zt * (Z_end - Z_start);
            rf::Cplx den = Z_start * Z_end - Zt * Zt;
            if (std::abs(den) < 1e-20) return false;
            rf::Cplx tanT = num / den;
            double theta = std::atan(tanT.real()); // real theta for lossless TL
            if (theta < 0.0) theta += PI;
            double deg = theta * 180.0 / PI;
            if (deg < 0.1 || deg > 179.9) return false;
            elem.elec_len_deg = deg;
            return true;
        }
        case rf::ElemType::OpenStub: {
            // Open stub (shunt): B_stub = tan(θ)/Zt  →  tan(θ) = Zt·ΔB
            if (std::abs(Z_start) < 1e-20 || std::abs(Z_end) < 1e-20) return false;
            double dB = (1.0/Z_end - 1.0/Z_start).imag();
            double tanT = elem.Zt * dB;
            double theta = std::atan(tanT);
            if (theta < 0.0) theta += PI;
            double deg = theta * 180.0 / PI;
            if (deg < 0.1) deg = 0.5;
            if (deg > 179.9) deg = 179.5;
            elem.elec_len_deg = deg;
            return true;
        }
        case rf::ElemType::ShortStub: {
            // Short stub (shunt): B_stub = -1/(Zt·tan(θ))  →  tan(θ) = -1/(Zt·ΔB)
            if (std::abs(Z_start) < 1e-20 || std::abs(Z_end) < 1e-20) return false;
            double dB = (1.0/Z_end - 1.0/Z_start).imag();
            if (std::abs(dB) < 1e-30) return false;
            double tanT = -1.0 / (elem.Zt * dB);
            double theta = std::atan(tanT);
            if (theta < 0.0) theta += PI;
            double deg = theta * 180.0 / PI;
            if (deg < 0.1) deg = 0.5;
            if (deg > 179.9) deg = 179.5;
            elem.elec_len_deg = deg;
            return true;
        }
        case rf::ElemType::SeriesS2P:
        case rf::ElemType::ShuntS2P:
            return false;  // S2P elements are not tunable by dragging
    }
    return false;
}

void SmithChartWidget::mousePressEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton) { QWidget::mousePressEvent(e); return; }
    if (!m_model) { QWidget::mousePressEvent(e); return; }

    int hit = hitTestDot(e->position());
    if (hit >= 0) {
        m_draggedDot = hit;
        m_isDragging = true;
        setCursor(Qt::SizeAllCursor);
        e->accept();
    } else {
        QWidget::mousePressEvent(e);
    }
}

void SmithChartWidget::mouseMoveEvent(QMouseEvent *e) {
    if (!m_model) return;
    QPointF pos = e->position();
    rf::Cplx g = pixelToGamma(pos);

    if (m_isDragging && m_draggedDot >= 1) {
        int elemIdx = m_draggedDot - 1; // element index (0-based)
        if (elemIdx < m_model->elements().size() &&
            static_cast<size_t>(m_draggedDot) < m_pathZ.size())
        {
            // Clamp cursor into unit disc
            if (std::abs(g) > 0.999) g = g / std::abs(g) * 0.999;

            rf::Cplx Z_constrained = projectToArc(g, elemIdx);
            rf::Cplx Z_start       = m_pathZ[static_cast<size_t>(elemIdx)];

            rf::MatchElement testElem = m_model->elements()[elemIdx];
            if (invertToValue(testElem, Z_start, Z_constrained)) {
                emit dotDragged(elemIdx, Z_constrained);
            }
        }
        e->accept();
        return;
    }

    // Normal hover: update cursor based on whether near a dot
    int hit = hitTestDot(pos);
    setCursor(hit >= 0 ? Qt::SizeAllCursor : Qt::ArrowCursor);

    if (std::abs(g) > 1.0) { QWidget::mouseMoveEvent(e); return; }

    rf::Cplx z_norm = rf::z_from_gamma(g);
    rf::Cplx Z_phys = z_norm * m_model->Z0();
    m_gammaHover = g;

    emit hoverImpedance(Z_phys);
    update();
    QWidget::mouseMoveEvent(e);
}

void SmithChartWidget::leaveEvent(QEvent *e) {
    m_gammaHover = rf::Cplx(0, 0);
    emit mouseLeft();
    update();
    QWidget::leaveEvent(e);
}

void SmithChartWidget::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton && m_isDragging) {
        m_isDragging = false;
        m_draggedDot = -1;
        setCursor(Qt::ArrowCursor);
        refresh();      // snap dots to final model state
        emit dragEnded(); // tell host to do a final full recompute
        e->accept();
    } else {
        QWidget::mouseReleaseEvent(e);
    }
}

// ---- Paint ----------------------------------------------------------

void SmithChartWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    double side = std::min(width(), height()) - 20.0;
    m_radius = side / 2.0;
    m_center = QPointF(width() / 2.0, height() / 2.0);

    drawBackground(p);
    bool showZ = (m_gridMode == GridMode::Impedance || m_gridMode == GridMode::Both);
    bool showY = (m_gridMode == GridMode::Admittance || m_gridMode == GridMode::Both);
    if (showZ) { drawConstRCircles(p); drawConstXArcs(p); }
    if (showY) { drawConstGCircles(p); drawConstBArcs(p); }
    if (m_showVswr) drawVswrCircles(p);
    if (m_showQ)    drawQCircles(p);
    drawPath(p);
    drawMarkers(p);
}

void SmithChartWidget::drawBackground(QPainter &p) const {
    // Whole widget background
    p.fillRect(rect(), QColor(12, 12, 16));

    // Outer unit circle (clipping disc + rim)
    double R = m_radius;
    p.setPen(QPen(kRim, 1.8));
    p.setBrush(kBg);
    p.drawEllipse(m_center, R, R);

    // Horizontal axis
    p.setPen(QPen(kRim.darker(130), 0.8));
    p.drawLine(QPointF(m_center.x() - R, m_center.y()),
               QPointF(m_center.x() + R, m_center.y()));
}

void SmithChartWidget::drawConstRCircles(QPainter &p) const {
    // Constant-R circles: center = (R/(R+1), 0) in Γ-plane, radius = 1/(R+1)
    static const double R_vals[] = { 0.0, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0 };
    p.setBrush(Qt::NoBrush);

    QPainterPath clipPath;
    clipPath.addEllipse(m_center, m_radius, m_radius);

    for (double R : R_vals) {
        double cx_gamma = R / (R + 1.0);
        double rad_gamma = 1.0 / (R + 1.0);

        QPointF center_px(m_center.x() + cx_gamma * m_radius, m_center.y());
        double  rad_px = rad_gamma * m_radius;

        p.save();
        p.setClipPath(clipPath);
        QColor col = (R == 1.0) ? kGridR.lighter(160) : kGridR;
        p.setPen(QPen(col, R == 1.0 ? 1.2 : 0.8));
        p.drawEllipse(center_px, rad_px, rad_px);
        p.restore();

        // Label
        if (R > 0.0) {
            QPointF labelPt(m_center.x() + (cx_gamma - rad_gamma) * m_radius - 2, m_center.y() - 4);
            p.setPen(kLabelR);
            p.setFont(QFont("Arial", 7));
            p.drawText(labelPt, QString::number(R));
        }
    }
}

void SmithChartWidget::drawConstXArcs(QPainter &p) const {
    // Constant-X arcs: center = (1, 1/X) in Γ-plane, radius = 1/|X|
    static const double X_vals[] = { 0.2, 0.5, 1.0, 2.0, 5.0 };

    QPainterPath clipPath;
    clipPath.addEllipse(m_center, m_radius, m_radius);

    for (double X : X_vals) {
        for (int sign : {1, -1}) {
            double Xv = sign * X;
            double cx_gamma = 1.0;
            double cy_gamma = 1.0 / Xv;
            double rad_gamma = std::abs(1.0 / Xv);

            QPointF center_px(m_center.x() + cx_gamma * m_radius,
                               m_center.y() - cy_gamma * m_radius);
            double  rad_px = rad_gamma * m_radius;

            p.save();
            p.setClipPath(clipPath);
            QColor col = (X == 1.0) ? kGridX.lighter(160) : kGridX;
            p.setPen(QPen(col, X == 1.0 ? 1.2 : 0.8));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(center_px, rad_px, rad_px);
            p.restore();
        }
    }

    // Reactance axis labels at the rim
    p.setPen(kLabelX);
    p.setFont(QFont("Arial", 7));
    for (double X : X_vals) {
        for (int sign : {1, -1}) {
            double Xv = sign * X;
            // label where this X-arc meets the rim (R→∞): Γ → 1, but label
            // at a useful mid-arc point — use small R to place label
            rf::Cplx z_mid(0.05, Xv);
            rf::Cplx g_mid = rf::reflect(z_mid);
            QPointF pt = gammaToPixel(g_mid);
            double offY = sign > 0 ? -9.0 : 9.0;
            p.drawText(pt + QPointF(-8, offY),
                       QString("%1j%2").arg(sign > 0 ? "+" : "-").arg(X));
        }
    }
}

void SmithChartWidget::drawConstGCircles(QPainter &p) const {
    // Admittance constant-G circles: center = (-G/(G+1), 0) in Γ, radius = 1/(G+1)
    static const double G_vals[] = { 0.0, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0 };
    p.setBrush(Qt::NoBrush);

    QPainterPath clipPath;
    clipPath.addEllipse(m_center, m_radius, m_radius);

    for (double G : G_vals) {
        double cx_gamma  = -G / (G + 1.0);
        double rad_gamma =  1.0 / (G + 1.0);

        QPointF center_px(m_center.x() + cx_gamma * m_radius, m_center.y());
        double  rad_px = rad_gamma * m_radius;

        p.save();
        p.setClipPath(clipPath);
        QColor col = (G == 1.0) ? kGridG.lighter(160) : kGridG;
        p.setPen(QPen(col, G == 1.0 ? 1.2 : 0.8));
        p.drawEllipse(center_px, rad_px, rad_px);
        p.restore();

        if (G > 0.0) {
            QPointF lp(m_center.x() + (cx_gamma + rad_gamma) * m_radius + 2, m_center.y() - 4);
            p.setPen(kLabelG);
            p.setFont(QFont("Arial", 7));
            p.drawText(lp, QString("g%1").arg(G));
        }
    }
}

void SmithChartWidget::drawConstBArcs(QPainter &p) const {
    // Admittance constant-B arcs: center = (-1, 1/B) in Γ, radius = 1/|B|
    static const double B_vals[] = { 0.2, 0.5, 1.0, 2.0, 5.0 };
    p.setBrush(Qt::NoBrush);

    QPainterPath clipPath;
    clipPath.addEllipse(m_center, m_radius, m_radius);

    for (double B : B_vals) {
        for (int sign : {1, -1}) {
            double Bv = sign * B;
            double cx_gamma  = -1.0;
            double cy_gamma  =  1.0 / Bv;
            double rad_gamma = std::abs(1.0 / Bv);

            QPointF center_px(m_center.x() + cx_gamma * m_radius,
                               m_center.y() - cy_gamma * m_radius);
            double rad_px = rad_gamma * m_radius;

            p.save();
            p.setClipPath(clipPath);
            QColor col = (B == 1.0) ? kGridB.lighter(160) : kGridB;
            p.setPen(QPen(col, B == 1.0 ? 1.2 : 0.8));
            p.drawEllipse(center_px, rad_px, rad_px);
            p.restore();
        }
    }

    // Labels
    p.setPen(kLabelB);
    p.setFont(QFont("Arial", 7));
    for (double B : B_vals) {
        for (int sign : {1, -1}) {
            double Bv = sign * B;
            rf::Cplx y_mid(0.05, Bv);
            rf::Cplx g_mid = (1.0 - y_mid) / (1.0 + y_mid);  // Γ_Y = (1-y)/(1+y)
            if (std::abs(g_mid) <= 1.0) {
                QPointF pt = gammaToPixel(g_mid);
                double offY = sign > 0 ? -9.0 : 9.0;
                p.drawText(pt + QPointF(-8, offY),
                           QString("%1jb%2").arg(sign>0?"+":"-").arg(B));
            }
        }
    }
}

void SmithChartWidget::drawVswrCircles(QPainter &p) const {
    // Single constant |Γ| circle at the user-specified VSWR value
    double sv = (m_vswrValue < 1.001) ? 1.001 : m_vswrValue;
    double mg = (sv - 1.0) / (sv + 1.0); // |Γ|
    double rad_px = mg * m_radius;

    QPainterPath clipPath;
    clipPath.addEllipse(m_center, m_radius, m_radius);

    p.save();
    p.setClipPath(clipPath);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(kVswr, 1.2, Qt::DashLine));
    p.drawEllipse(m_center, rad_px, rad_px);
    p.restore();

    // Label
    QPointF lp(m_center.x() + 2, m_center.y() - rad_px - 3);
    p.setPen(kVswr.lighter(140));
    p.setFont(QFont("Arial", 8, QFont::Bold));
    p.drawText(lp, QString("VSWR %1").arg(sv, 0, 'g', 3));
}

void SmithChartWidget::drawQCircles(QPainter &p) const {
    // Single constant-Q arc pair (±Q) at the user-specified Q value
    double Q = (m_qValue < 0.01) ? 0.01 : m_qValue;
    p.setBrush(Qt::NoBrush);

    QPainterPath clipPath;
    clipPath.addEllipse(m_center, m_radius, m_radius);

    for (int sign : {1, -1}) {
        QPainterPath arc;
        bool first = true;
        for (int i = 0; i <= 300; ++i) {
            double R = 0.005 + 9.995 * i / 300.0;
            double X = sign * Q * R;
            rf::Cplx z(R, X);
            rf::Cplx g = rf::reflect(z);
            if (std::abs(g) > 1.0) continue;
            QPointF pt = gammaToPixel(g);
            if (first) { arc.moveTo(pt); first = false; }
            else        arc.lineTo(pt);
        }
        p.save();
        p.setClipPath(clipPath);
        p.setPen(QPen(kQLbl, 1.1, Qt::DotLine));
        p.drawPath(arc);
        p.restore();
    }

    // Label at roughly R=0.5
    rf::Cplx z_lbl(0.5, Q * 0.5);
    rf::Cplx g_lbl = rf::reflect(z_lbl);
    if (std::abs(g_lbl) <= 1.0) {
        QPointF pt = gammaToPixel(g_lbl);
        p.setPen(kQLbl.lighter(130));
        p.setFont(QFont("Arial", 8, QFont::Bold));
        p.drawText(pt + QPointF(2, -3), QString("Q=%1").arg(Q, 0, 'g', 3));
    }
}

// Helper: apply one element (partial) to a starting impedance.
static rf::Cplx applyPartial(rf::Cplx Z_start,
                              const rf::MatchElement &partial,
                              double freq, double freq_ref) {
    switch (partial.type) {
        case rf::ElemType::SeriesL:   return rf::apply_series(Z_start, rf::z_inductor(partial.value, freq));
        case rf::ElemType::SeriesC:   return rf::apply_series(Z_start, rf::z_capacitor(partial.value, freq));
        case rf::ElemType::SeriesR:   return rf::apply_series(Z_start, rf::z_resistor(partial.value));
        case rf::ElemType::ShuntL:    return rf::apply_shunt(Z_start, rf::z_inductor(partial.value, freq));
        case rf::ElemType::ShuntC:    return rf::apply_shunt(Z_start, rf::z_capacitor(partial.value, freq));
        case rf::ElemType::ShuntR:    return rf::apply_shunt(Z_start, rf::z_resistor(partial.value));
        case rf::ElemType::TLine:     return rf::apply_tline(Z_start, partial.Zt, partial.elec_len_deg, freq, freq_ref);
        case rf::ElemType::OpenStub:  return rf::apply_shunt(Z_start, rf::z_open_stub(partial.Zt, partial.elec_len_deg, freq, freq_ref));
        case rf::ElemType::ShortStub: return rf::apply_shunt(Z_start, rf::z_short_stub(partial.Zt, partial.elec_len_deg, freq, freq_ref));
        case rf::ElemType::SeriesS2P:
        case rf::ElemType::ShuntS2P:  return Z_start;  // S2P: no interpolation arc
    }
    return Z_start;
}

void SmithChartWidget::drawPath(QPainter &p) const {
    if (!m_model || m_pathZ.size() < 2) return;

    const auto &elems   = m_model->elements();
    const double Z0     = m_model->Z0();
    const double freq   = m_model->freq();
    constexpr int STEPS = 60; // interpolation steps per segment

    for (int seg = 0; seg < static_cast<int>(elems.size()); ++seg) {
        if (seg + 1 >= static_cast<int>(m_pathZ.size())) break;
        const rf::MatchElement &e = elems[seg];
        if (!e.enabled) continue;

        // Z at the *start* of this segment is stored in m_pathZ[seg]
        const rf::Cplx Z_start = m_pathZ[static_cast<size_t>(seg)];

        // Build a polyline in Γ-plane by sweeping element value from 0 → full
        QPainterPath path;
        path.moveTo(gammaToPixel(m_pathGamma[static_cast<size_t>(seg)]));

        if (e.type == rf::ElemType::OpenStub || e.type == rf::ElemType::ShortStub) {
            // Stubs add a shunt susceptance: the Γ-locus is exactly the
            // constant-conductance circle through Z_start.  Draw it as a true
            // circular arc (QPainterPath::arcTo) so the curve is always smooth
            // with no apparent "direction reversal" when crossing the real axis.
            //
            // gammaToPixel: px.x = cx + Re(Γ)·r,  px.y = cy − Im(Γ)·r
            //   → the Y-flip means Qt's CCW angle convention matches the
            //     standard mathematical CCW convention in the Γ-plane exactly.
            //
            // Constant-conductance circle in Γ-plane:
            //   centre  = (−g/(g+1),  0),   radius = 1/(g+1)
            //   where g = Re(1/z_norm) = G·Z0

            rf::Cplx z_norm = rf::normalize(Z_start, Z0);
            double g_norm = 0.0;
            if (std::abs(z_norm) > 1e-30) {
                rf::Cplx y_norm = 1.0 / z_norm;
                g_norm = std::max(0.0, y_norm.real());
            }
            double   denom = g_norm + 1.0;
            rf::Cplx c_g(-g_norm / denom, 0.0);   // circle centre in Γ-plane
            double   r_g = 1.0 / denom;            // circle radius in Γ-plane

            rf::Cplx gstart = m_pathGamma[static_cast<size_t>(seg)];
            rf::Cplx gend   = m_pathGamma[static_cast<size_t>(seg + 1)];

            // Angles on the circle (degrees, CCW from +x, matching Γ-plane math)
            double phi_s = std::arg(gstart - c_g) * 180.0 / PI;
            double phi_e = std::arg(gend   - c_g) * 180.0 / PI;

            // Direction: inductive stub → B more negative → CCW (positive sweep)
            //            capacitive stub → B more positive → CW (negative sweep)
            // Short stub: inductive for θ ≤ 90°, capacitive for θ > 90°
            // Open  stub: capacitive for θ ≤ 90°, inductive for θ > 90°
            // Short stub is always drawn CCW (counterclockwise) — its susceptance
            // crosses zero at θ=90° which would otherwise flip the direction.
            // Open stub is CW for θ<90° and CCW for θ≥90° (standard behaviour).
            // Short stub: always CCW; open stub: always CW.
            // Both stubs cross susceptance=0 at θ=90° which would otherwise
            // flip the arc direction — forcing fixed directions avoids that.
            bool inductive = (e.type == rf::ElemType::ShortStub);

            double sweep = phi_e - phi_s;
            if (inductive) {
                if (sweep <= 0.0) sweep += 360.0;   // CCW: keep positive
            } else {
                if (sweep >= 0.0) sweep -= 360.0;   // CW: keep negative
            }

            // Map the circle to pixel space and draw
            QPointF ctr_px  = gammaToPixel(c_g);
            QPointF edge_px = gammaToPixel(c_g + rf::Cplx(r_g, 0.0));
            double  r_px    = std::hypot(edge_px.x() - ctr_px.x(),
                                         edge_px.y() - ctr_px.y());
            QRectF rect(ctr_px.x() - r_px, ctr_px.y() - r_px,
                        2.0 * r_px,        2.0 * r_px);
            path.arcTo(rect, phi_s, sweep);

        } else {
        for (int k = 1; k <= STEPS; ++k) {
            double t = static_cast<double>(k) / STEPS;
            rf::MatchElement partial = e;
            rf::Cplx Z_pt;
            bool Z_computed = false;

            switch (e.type) {
                case rf::ElemType::SeriesL:
                    partial.value = e.value * t;        // Z_L grows 0 → full
                    break;
                case rf::ElemType::SeriesC:
                    partial.value = e.value / t;        // X_C shrinks ∞ → full
                    break;
                case rf::ElemType::ShuntC:
                    partial.value = e.value * t;        // B_C grows 0 → full
                    break;
                case rf::ElemType::ShuntL:
                    partial.value = e.value / t;        // B_L shrinks ∞ → full
                    break;
                case rf::ElemType::TLine: {
                    // cos/sin form — no tan(θ) singularity, correct for any Zt.
                    // Zin = Zt·(ZL·cos(θt)+j·Zt·sin(θt))/(Zt·cos(θt)+j·ZL·sin(θt))
                    double theta_t = e.elec_len_deg * PI / 180.0 * t;
                    double c = std::cos(theta_t), s = std::sin(theta_t);
                    rf::Cplx num = Z_start * c + rf::Cplx(0.0, e.Zt * s);
                    rf::Cplx den = rf::Cplx(e.Zt * c, 0.0) + rf::Cplx(0.0, s) * Z_start;
                    Z_pt = (std::abs(den) > 1e-30) ? e.Zt * num / den : Z_start;
                    Z_computed = true;
                    break;
                }
                default:
                    partial.value = e.value * t;        // resistors: linear
                    break;
            }

            if (!Z_computed)
                Z_pt = applyPartial(Z_start, partial, freq, freq);

            rf::Cplx g_pt = rf::reflect(rf::normalize(Z_pt, Z0));
            if (std::isfinite(g_pt.real()) && std::isfinite(g_pt.imag()))
                path.lineTo(gammaToPixel(g_pt));
        }
        } // end else (non-stub elements)

        // Colour gradient: red for first segment, progress to green
        double t_seg = static_cast<double>(seg + 1) / elems.size();
        int r = static_cast<int>(kPathStart.red()   * (1-t_seg) + kPathEnd.red()   * t_seg);
        int g2= static_cast<int>(kPathStart.green() * (1-t_seg) + kPathEnd.green() * t_seg);
        int b = static_cast<int>(kPathStart.blue()  * (1-t_seg) + kPathEnd.blue()  * t_seg);
        QColor col(r, g2, b);
        p.setPen(QPen(col, 2.2));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);

        // Arrow near end of segment
        if (path.elementCount() >= 2) {
            int n = path.elementCount();
            QPointF p1(path.elementAt(n - 1).x, path.elementAt(n - 1).y);
            QPointF p0(path.elementAt(n - 2).x, path.elementAt(n - 2).y);
            QPointF dir = p1 - p0;
            double len = std::hypot(dir.x(), dir.y());
            if (len > 4.0) {
                dir /= len;
                QPointF perp(-dir.y(), dir.x());
                QPointF tip = p1;
                QPointF a1 = tip - dir * 7.0 + perp * 4.0;
                QPointF a2 = tip - dir * 7.0 - perp * 4.0;
                p.setPen(QPen(col.lighter(130), 1.5));
                p.drawLine(tip, a1);
                p.drawLine(tip, a2);
            }
        }
    }
}

void SmithChartWidget::drawMarkers(QPainter &p) const {
    // Helper: fixed circle dot (ZL – not draggable)
    auto drawFixedDot = [&](QPointF pt, QColor col, const QString &label) {
        p.setPen(QPen(col.lighter(140), 1.5));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(pt, 7.5, 7.5);
        p.setPen(QPen(col.darker(120), 1.0));
        p.setBrush(col);
        p.drawEllipse(pt, 5.0, 5.0);
        p.setFont(QFont("Arial", 8, QFont::Bold));
        p.setPen(QColor(0,0,0,160)); p.drawText(pt + QPointF(8, 5), label);
        p.setPen(Qt::white);         p.drawText(pt + QPointF(7, 4), label);
    };

    // Helper: draggable diamond dot (intermediates + Zin)
    auto drawDraggableDot = [&](QPointF pt, QColor col, const QString &label, bool active) {
        double s  = active ? 8.5 : 6.5;
        QPolygonF d;
        d << QPointF(pt.x(),     pt.y() - s)
          << QPointF(pt.x() + s, pt.y()    )
          << QPointF(pt.x(),     pt.y() + s)
          << QPointF(pt.x() - s, pt.y()    );
        p.setPen(QPen(col.darker(140), 1.3));
        p.setBrush(col);
        p.drawPolygon(d);
        p.setFont(QFont("Arial", 7, QFont::Bold));
        p.setPen(QColor(0,0,0,180)); p.drawText(pt + QPointF(9, 5), label);
        p.setPen(col.lighter(170));  p.drawText(pt + QPointF(8, 4), label);
    };

    int n = static_cast<int>(m_pathGamma.size());

    // ZL – fixed circle
    if (n >= 1) {
        drawFixedDot(gammaToPixel(m_pathGamma[0]), kPathStart, "ZL");
    } else if (m_model) {
        rf::Cplx g = rf::reflect(rf::normalize(m_model->ZL(), m_model->Z0()));
        if (std::abs(g) <= 1.0) drawFixedDot(gammaToPixel(g), kPathStart, "ZL");
    }

    // Intermediate draggable diamonds (index 1 .. n-2)
    for (int i = 1; i < n - 1; ++i) {
        QPointF pt  = gammaToPixel(m_pathGamma[static_cast<size_t>(i)]);
        bool active = (m_draggedDot == i) || (!m_isDragging && hitTestDot(pt) == i);
        QColor col  = active ? QColor(255, 220, 40) : QColor(200, 195, 90);
        drawDraggableDot(pt, col, QString::number(i), active);
    }

    // Zin – draggable diamond (green tones)
    if (n >= 2) {
        QPointF pt  = gammaToPixel(m_pathGamma[static_cast<size_t>(n - 1)]);
        bool active = (m_draggedDot == n - 1) || (!m_isDragging && hitTestDot(pt) == n - 1);
        QColor col  = active ? kPathEnd.lighter(150) : kPathEnd;
        drawDraggableDot(pt, col, "Zin", active);
    }

    // Center match point
    p.setPen(QPen(kCenter.darker(150), 1.0));
    p.setBrush(kCenter);
    p.drawEllipse(m_center, 3.5, 3.5);
}
