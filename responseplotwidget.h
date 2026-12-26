/*
 * responseplotwidget.h — S11(dB) and VSWR vs frequency plot widget.
 */
#pragma once
#include "rf_core.h"
#include <QWidget>
#include <vector>

class ResponsePlotWidget : public QWidget {
    Q_OBJECT
public:
    explicit ResponsePlotWidget(QWidget *parent = nullptr);

    void setSweepData(const std::vector<rf::SweepPoint> &data);
    void setDesignFreq(double f) { m_designFreq = f; update(); }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    std::vector<rf::SweepPoint> m_data;
    double m_designFreq = 2e9;

    void drawGrid(QPainter &p, const QRectF &plot, double f_min, double f_max,
                  double y_min, double y_max, const QString &ylabel,
                  bool showXLabels = true) const;
    void drawCurve(QPainter &p, const QRectF &plot,
                   double f_min, double f_max, double y_min, double y_max,
                   const std::vector<std::pair<double,double>> &pts,
                   QColor col) const;
};
