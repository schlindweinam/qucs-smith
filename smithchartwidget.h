/*
 * smithchartwidget.h — Interactive Smith chart QWidget.
 */
#pragma once
#include "rf_core.h"
#include "network_model.h"

#include <QWidget>
#include <QPointF>
#include <QColor>
#include <vector>

class SmithChartWidget : public QWidget {
    Q_OBJECT
public:
    explicit SmithChartWidget(QWidget *parent = nullptr);

    void setModel(const rf::NetworkModel *model) { m_model = model; }

    // Display toggles
    void setShowVswr(bool v)      { m_showVswr = v; update(); }
    void setShowQCircles(bool v)  { m_showQ    = v; update(); }
    void setVswrValue(double v)   { m_vswrValue = v; update(); }
    void setQValue(double v)      { m_qValue    = v; update(); }
    void setNormalized(bool v)    { m_normalized = v; update(); }
    void setShowAdmittance(bool v){ m_admittance = v; update(); }

    // Grid display mode
    enum class GridMode { Impedance, Admittance, Both };
    void setGridMode(GridMode m)  { m_gridMode = m; update(); }

    // Rebuild chart from current model (call after any model change)
    void refresh();

    // Read-only access to cached path Z for external use (e.g. slotDotDragged)
    size_t   pathZCount()    const { return m_pathZ.size(); }
    rf::Cplx pathZAt(int i)  const { return m_pathZ.at(static_cast<size_t>(i)); }

signals:
    void hoverImpedance(rf::Cplx Z_unnorm);
    // emitted during drag: element index (0-based) being modified + new endpoint Z
    void dotDragged(int elemIndex, rf::Cplx newEndZ);
    // emitted once when the user releases the mouse after a drag
    void dragEnded();
    // emitted when the mouse leaves the widget
    void mouseLeft();

protected:
    // Force the widget to always be square (height == width)
    bool hasHeightForWidth() const override { return true; }
    int  heightForWidth(int w) const override { return w; }

    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;
    void resizeEvent(QResizeEvent *) override;

private:
    const rf::NetworkModel *m_model = nullptr;

    bool     m_showVswr   = false;
    bool     m_showQ      = false;
    bool     m_normalized = true;
    bool     m_admittance = false;
    double   m_vswrValue  = 2.0;
    double   m_qValue     = 2.0;
    GridMode m_gridMode   = GridMode::Impedance;

    // Geometry helpers
    QPointF  m_center;
    double   m_radius  = 1.0;

    QPointF  gammaToPixel(rf::Cplx gamma) const;
    rf::Cplx pixelToGamma(QPointF px)    const;

    // Drawing helpers
    void drawBackground(QPainter &p)    const;
    void drawConstRCircles(QPainter &p) const;
    void drawConstXArcs(QPainter &p)    const;
    void drawConstGCircles(QPainter &p) const; // admittance grid
    void drawConstBArcs(QPainter &p)    const; // admittance grid
    void drawVswrCircles(QPainter &p)   const;
    void drawQCircles(QPainter &p)      const;
    void drawPath(QPainter &p)          const;
    void drawMarkers(QPainter &p)       const;

    // Hit-test: returns intermediate dot index (1 .. N-1) or -1
    int hitTestDot(QPointF px) const;

    // Constraint projection helpers
    // Given cursor gamma, project onto the arc for element[elemIdx]
    // and return the constrained endpoint Z (or ZL if invalid).
    rf::Cplx projectToArc(rf::Cplx gammaCursor, int elemIdx) const;

    // Invert a constrained endpoint Z back to a new element value
    bool invertToValue(rf::MatchElement &elem, rf::Cplx Z_start, rf::Cplx Z_end) const;

    std::vector<rf::Cplx> m_pathGamma; // cached Γ at each step boundary
    std::vector<rf::Cplx> m_pathZ;     // raw impedance at each step boundary
    rf::Cplx m_gammaHover;

    // Drag state
    int  m_draggedDot = -1;   // index into m_pathGamma (1..N-1)
    bool m_isDragging = false;
};
