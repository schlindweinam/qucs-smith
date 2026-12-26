/*
 * qucssmith.cpp — Main window implementation.
 */
#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "qucssmith.h"
#include "smithchartwidget.h"
#include "responseplotwidget.h"
#include "project_io.h"

#include <QApplication>
#include <QMenuBar>
#include <QStatusBar>
#include <QFileDialog>
#include <QMessageBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QSplitter>
#include <QHeaderView>
#include <QTabWidget>
#include <QScrollArea>
#include <QLabel>
#include <QPushButton>
#include <QToolButton>
#include <QPixmap>
#include <QPainter>
#include <QClipboard>
#include <QTimer>
#include <QProcess>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QSettings>
#include <QTextStream>
#include <QEventLoop>

// ---- Global settings (minimal) --------------------------------------
tQucsSettings QucsSettings;

// ---- Constructor ----------------------------------------------------

QucsSmith::QucsSmith(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle("Qucs-Smith — Impedance Matching Tool");
    setMinimumSize(1100, 740);

    // Initialise model defaults
    m_model.setZ0(50.0);
    m_model.setFreq(2e9);
    m_model.setZs(rf::Cplx(50.0, 0.0));
    m_model.setZL(rf::Cplx(20.0, -15.0));

    buildMenuBar();

    // ---- Smith chart ------------------------------------------------
    m_smithChart = new SmithChartWidget;
    m_smithChart->setModel(&m_model);
    connect(m_smithChart, &SmithChartWidget::hoverImpedance,
            this, &QucsSmith::slotHoverImpedance);
    connect(m_smithChart, &SmithChartWidget::dotDragged,
            this, &QucsSmith::slotDotDragged);
    connect(m_smithChart, &SmithChartWidget::dragEnded,
            this, [this]{ recompute(); });
    connect(m_smithChart, &SmithChartWidget::mouseLeft,
            this, &QucsSmith::refreshStatusBar);

    // Deferred sweep timer — fires in the next event-loop iteration, AFTER
    // all mouse events and their side-effects have been fully processed.
    // This avoids the "update() swallowed by Qt internal table refresh"
    // issue that occurs when recompute() is called synchronously inside
    // a mouse-event handler chain.
    m_sweepTimer = new QTimer(this);
    m_sweepTimer->setSingleShot(true);
    connect(m_sweepTimer, &QTimer::timeout, this, [this]{ updateResponsePlot(); });

    // ---- Top row: left panel | smith chart | right panel -----------
    // All three widgets share the same row height, so the Smith chart
    // is exactly as tall as the left-panel group boxes.
    auto *topSplitter = new QSplitter(Qt::Horizontal);
    topSplitter->addWidget(buildLeftPanel());
    topSplitter->addWidget(m_smithChart);
    topSplitter->addWidget(buildRightPanel());
    topSplitter->setStretchFactor(0, 0); // left panel: fixed width
    topSplitter->setStretchFactor(1, 1); // smith chart: fills remaining space
    topSplitter->setStretchFactor(2, 0); // right panel: fixed width

    // ---- Bottom row: left tabs | right tabs ------------------------
    auto *leftTabs = new QTabWidget;
    leftTabs->addTab(buildNetworkTab(),   "Network");
    leftTabs->addTab(buildAutoMatchTab(), "Auto Match");

    auto *rightTabs = new QTabWidget;
    m_responsePlot = new ResponsePlotWidget;
    rightTabs->addTab(m_responsePlot,     "Response");
    rightTabs->addTab(buildExportTab(),   "Export");

    auto *bottomSplitter = new QSplitter(Qt::Horizontal);
    bottomSplitter->addWidget(leftTabs);
    bottomSplitter->addWidget(rightTabs);
    bottomSplitter->setStretchFactor(0, 1);
    bottomSplitter->setStretchFactor(1, 1);

    // ---- Outer vertical splitter: top row / bottom row -------------
    auto *outerSplitter = new QSplitter(Qt::Vertical, this);
    outerSplitter->addWidget(topSplitter);
    outerSplitter->addWidget(bottomSplitter);
    outerSplitter->setStretchFactor(0, 3); // top (smith chart area): most space
    outerSplitter->setStretchFactor(1, 1); // bottom (tabs): less space

    setCentralWidget(outerSplitter);
    buildStatusBar();

    recompute();
}

// ---- Menu bar -------------------------------------------------------

void QucsSmith::buildMenuBar() {
    auto *fileMenu = menuBar()->addMenu(tr("&File"));
    auto *actNew   = fileMenu->addAction(tr("&New"),           this, &QucsSmith::slotNew);
    auto *actOpen  = fileMenu->addAction(tr("&Open…"),         this, &QucsSmith::slotOpen);
    auto *actSave  = fileMenu->addAction(tr("&Save"),          this, &QucsSmith::slotSave);
    auto *actSaveAs= fileMenu->addAction(tr("Save &As…"),      this, &QucsSmith::slotSaveAs);
    fileMenu->addSeparator();
    fileMenu->addAction(tr("Export &Report…"),  this, &QucsSmith::slotExportReport);
    fileMenu->addSeparator();
    fileMenu->addAction(tr("&Quit"),  qApp, &QApplication::quit);
    actNew->setShortcut(QKeySequence::New);
    actOpen->setShortcut(QKeySequence::Open);
    actSave->setShortcut(QKeySequence::Save);
    actSaveAs->setShortcut(QKeySequence::SaveAs);

    auto *helpMenu = menuBar()->addMenu(tr("&Help"));
    helpMenu->addAction(tr("&About"), this, &QucsSmith::slotAbout);
}

// ---- Status bar -----------------------------------------------------

void QucsSmith::buildStatusBar() {
    m_lblStatus = new QLabel("Ready");
    m_lblStatus->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    statusBar()->addWidget(m_lblStatus, 1);
}

// ---- Left panel -----------------------------------------------------

QWidget *QucsSmith::buildLeftPanel() {
    auto *panel = new QWidget;
    panel->setMaximumWidth(270);
    auto *vbox = new QVBoxLayout(panel);
    vbox->setSpacing(6);

    // ---- Reference + ports ---
    auto *grpSetup = new QGroupBox("Design Parameters");
    auto *form = new QFormLayout(grpSetup);
    form->setSpacing(4);

    m_spZ0 = new QDoubleSpinBox; m_spZ0->setRange(1, 1e6); m_spZ0->setValue(50); m_spZ0->setSuffix(" Ω");
    form->addRow("Z₀:", m_spZ0);

    m_spZsR = new QDoubleSpinBox; m_spZsR->setRange(-1e6,1e6); m_spZsR->setValue(50);  m_spZsR->setSuffix(" Ω");
    m_spZsX = new QDoubleSpinBox; m_spZsX->setRange(-1e6,1e6); m_spZsX->setValue(0);   m_spZsX->setSuffix(" Ω");
    form->addRow("Zs* (R):", m_spZsR);
    form->addRow("Zs* (jX):", m_spZsX);

    m_spZLR = new QDoubleSpinBox; m_spZLR->setRange(-1e6,1e6); m_spZLR->setValue(20);  m_spZLR->setSuffix(" Ω");
    m_spZLX = new QDoubleSpinBox; m_spZLX->setRange(-1e6,1e6); m_spZLX->setValue(-15); m_spZLX->setSuffix(" Ω");
    form->addRow("ZL (R):", m_spZLR);
    form->addRow("ZL (jX):", m_spZLX);

    // Design frequency
    auto *freqRow = new QHBoxLayout;
    m_spFreq = new QDoubleSpinBox; m_spFreq->setRange(1e-3, 1e6); m_spFreq->setValue(2.0); m_spFreq->setDecimals(4);
    m_spFreq->setMinimumWidth(110);
    m_cbFreqUnit = new QComboBox;
    m_cbFreqUnit->addItems({"Hz", "kHz", "MHz", "GHz"});
    m_cbFreqUnit->setCurrentIndex(3); // GHz
    freqRow->addWidget(m_spFreq);
    freqRow->addWidget(m_cbFreqUnit);
    form->addRow("f₀:", freqRow);
    vbox->addWidget(grpSetup);

    // ---- Sweep settings ---
    auto *grpSweep = new QGroupBox("Frequency Sweep");
    auto *svbox = new QVBoxLayout(grpSweep);
    m_chkSweep = new QCheckBox("Enable sweep"); svbox->addWidget(m_chkSweep);

    auto *sweepForm = new QFormLayout;
    sweepForm->setSpacing(3);

    auto *startRow = new QHBoxLayout;
    m_spFstart = new QDoubleSpinBox; m_spFstart->setRange(1e-3,1e6); m_spFstart->setValue(0.5); m_spFstart->setDecimals(3);
    m_cbSweepUnit = new QComboBox;
    m_cbSweepUnit->addItems({"Hz", "kHz", "MHz", "GHz"});
    m_cbSweepUnit->setCurrentIndex(3);
    startRow->addWidget(m_spFstart); startRow->addWidget(m_cbSweepUnit);
    sweepForm->addRow("Start:", startRow);

    m_spFstop = new QDoubleSpinBox; m_spFstop->setRange(1e-3,1e6); m_spFstop->setValue(4.0); m_spFstop->setDecimals(3);
    sweepForm->addRow("Stop:", m_spFstop);

    m_spFpts = new QSpinBox; m_spFpts->setRange(11,10001); m_spFpts->setValue(201);
    sweepForm->addRow("Points:", m_spFpts);

    svbox->addLayout(sweepForm);
    m_spFstart->setEnabled(false); m_spFstop->setEnabled(false);
    m_spFpts->setEnabled(false);   m_cbSweepUnit->setEnabled(false);

    connect(m_chkSweep, &QCheckBox::toggled, this, &QucsSmith::slotSweepToggled);
    vbox->addWidget(grpSweep);

    // ---- Overlays ---
    auto *grpOv = new QGroupBox("Chart Overlays");
    auto *ovbox = new QVBoxLayout(grpOv);

    // VSWR row
    auto *vswrRow = new QHBoxLayout;
    m_chkVswr = new QCheckBox("VSWR circle:"); m_chkVswr->setChecked(false);
    m_spVswrVal = new QDoubleSpinBox;
    m_spVswrVal->setRange(1.01, 100.0); m_spVswrVal->setValue(2.0);
    m_spVswrVal->setSingleStep(0.5); m_spVswrVal->setDecimals(3);
    m_spVswrVal->setMinimumWidth(90); m_spVswrVal->setEnabled(false);
    vswrRow->addWidget(m_chkVswr); vswrRow->addWidget(m_spVswrVal);
    ovbox->addLayout(vswrRow);

    // Q row
    auto *qRow = new QHBoxLayout;
    m_chkQ = new QCheckBox("Q circle:");
    m_spQVal = new QDoubleSpinBox;
    m_spQVal->setRange(0.1, 100.0); m_spQVal->setValue(2.0);
    m_spQVal->setSingleStep(0.5); m_spQVal->setDecimals(3);
    m_spQVal->setMinimumWidth(90); m_spQVal->setEnabled(false);
    qRow->addWidget(m_chkQ); qRow->addWidget(m_spQVal);
    ovbox->addLayout(qRow);

    // Grid mode row
    auto *gridRow = new QHBoxLayout;
    gridRow->addWidget(new QLabel("Grid:"));
    m_cbGridMode = new QComboBox;
    m_cbGridMode->addItems({"Z (Impedance)", "Y (Admittance)", "Z + Y"});
    gridRow->addWidget(m_cbGridMode);
    ovbox->addLayout(gridRow);
    connect(m_cbGridMode, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int idx) {
        SmithChartWidget::GridMode mode;
        switch (idx) {
            case 1:  mode = SmithChartWidget::GridMode::Admittance; break;
            case 2:  mode = SmithChartWidget::GridMode::Both;        break;
            default: mode = SmithChartWidget::GridMode::Impedance;   break;
        }
        m_smithChart->setGridMode(mode);
    });

    connect(m_chkVswr, &QCheckBox::toggled, this, &QucsSmith::slotVswrToggled);
    connect(m_chkQ,    &QCheckBox::toggled, this, &QucsSmith::slotQToggled);
    connect(m_spVswrVal, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v){
        m_smithChart->setVswrValue(v);
    });
    connect(m_spQVal, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v){
        m_smithChart->setQValue(v);
    });
    vbox->addWidget(grpOv);

    vbox->addStretch();

    // Connect all input spinboxes
    auto onChanged = [this]{ slotInputChanged(); };
    connect(m_spZ0,  qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double){ slotInputChanged(); });
    connect(m_spZsR, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double){ slotInputChanged(); });
    connect(m_spZsX, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double){ slotInputChanged(); });
    connect(m_spZLR, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double){ slotInputChanged(); });
    connect(m_spZLX, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double){ slotInputChanged(); });
    connect(m_spFreq, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double){ slotInputChanged(); });
    connect(m_cbFreqUnit, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int){ slotInputChanged(); });
    connect(m_spFstart,qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double){ slotInputChanged(); });
    connect(m_spFstop, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double){ slotInputChanged(); });
    connect(m_spFpts,  qOverload<int>(&QSpinBox::valueChanged),          this, [this](int){ slotInputChanged(); });
    connect(m_cbSweepUnit, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int){ slotInputChanged(); });
    (void)onChanged;

    return panel;
}

// ---- Right panel (palette + property editor) ------------------------

QWidget *QucsSmith::buildRightPanel() {
    auto *panel = new QWidget;
    panel->setMaximumWidth(270);
    auto *vbox = new QVBoxLayout(panel);
    vbox->setSpacing(4);

    // ---- Element icon painter ----------------------------------------
    // Replicates the exact Qucs schematic drawing primitives.
    // Coordinate system matches Qucs component files (scale=1 px/unit, cx=36, cy varies).
    auto makeElemIcon = [](rf::ElemType type) -> QIcon {
        const int W = 72, H = 56;
        QPixmap pm(W, H);
        pm.fill(Qt::black);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(Qt::NoBrush);

        QPen pen2(Qt::white, 2.0);
        QPen pen4(Qt::white, 4.0);
        const double cx = 36.0; // horizontal centre = Qucs x=0

        // 1px white border so each button cell is clearly framed
        p.setPen(QPen(Qt::white, 1));
        p.drawRect(0, 0, W-1, H-1);

        // GND bars centred at (px, py)
        auto gnd = [&](double px, double py) {
            p.setPen(pen2);
            p.drawLine(QPointF(px-9, py),   QPointF(px+9, py));
            p.drawLine(QPointF(px-6, py+4), QPointF(px+6, py+4));
            p.drawLine(QPointF(px-3, py+8), QPointF(px+3, py+8));
        };

        switch (type) {

            // ---- Series L ------------------------------------------------
            // Qucs: Arc(-18,-6,12,12,0,180°) × 3, Lines (-30,0)→(-18,0), (18,0)→(30,0)
            case rf::ElemType::SeriesL: {
                const double wy = 30.0;          // wire y
                p.setPen(pen2);
                p.drawLine(QPointF(cx-30, wy), QPointF(cx-18, wy)); // left port wire
                p.drawLine(QPointF(cx+18, wy), QPointF(cx+30, wy)); // right port wire
                for (int qx : {-18, -6, 6})     // three upper-semicircle bumps
                    p.drawArc(QRectF(cx+qx, wy-6, 12, 12), 0, 180*16);
                break;
            }

            // ---- Series C ------------------------------------------------
            // Qucs: Lines(-30,0)→(-4,0),(4,0)→(30,0); thick plates at x=±4, y=±11
            case rf::ElemType::SeriesC: {
                const double wy = 28.0;
                p.setPen(pen2);
                p.drawLine(QPointF(cx-30, wy), QPointF(cx-4, wy));
                p.drawLine(QPointF(cx+4,  wy), QPointF(cx+30, wy));
                p.setPen(pen4);
                p.drawLine(QPointF(cx-4, wy-11), QPointF(cx-4, wy+11)); // left plate
                p.drawLine(QPointF(cx+4, wy-11), QPointF(cx+4, wy+11)); // right plate
                break;
            }

            // ---- Shunt L -------------------------------------------------
            // Junction dot + rotated inductor hanging down (bumps face right)
            case rf::ElemType::ShuntL: {
                const double yM = 8.0;
                p.setPen(pen2);
                // Filled junction dot at connection point
                p.setBrush(Qt::white);
                p.drawEllipse(QPointF(cx, yM), 3.5, 3.5);
                p.setBrush(Qt::NoBrush);
                // Wire from dot down to first arc
                p.drawLine(QPointF(cx, yM+3.5), QPointF(cx, yM+5));
                // 2 right-facing bumps
                for (int i = 0; i < 2; ++i)
                    p.drawArc(QRectF(cx-6, yM+5+i*12, 12, 12), 90*16, -180*16);
                p.drawLine(QPointF(cx, yM+29), QPointF(cx, yM+33));
                gnd(cx, yM+33);
                break;
            }

            // ---- Shunt C -------------------------------------------------
            // Junction dot + capacitor hanging down (horizontal plates)
            case rf::ElemType::ShuntC: {
                const double yM = 6.0;
                p.setPen(pen2);
                // Filled junction dot
                p.setBrush(Qt::white);
                p.drawEllipse(QPointF(cx, yM), 3.5, 3.5);
                p.setBrush(Qt::NoBrush);
                // Wire from dot to top plate
                p.drawLine(QPointF(cx, yM+3.5), QPointF(cx, yM+14));
                p.setPen(pen4);
                p.drawLine(QPointF(cx-11, yM+14), QPointF(cx+11, yM+14)); // top plate
                p.drawLine(QPointF(cx-11, yM+21), QPointF(cx+11, yM+21)); // bottom plate
                p.setPen(pen2);
                p.drawLine(QPointF(cx, yM+21), QPointF(cx, yM+26));
                gnd(cx, yM+26);
                break;
            }

            // ---- T-Line --------------------------------------------------
            // Qucs MLIN (msline.cpp) parallelogram: port wires + 4-sided body
            case rf::ElemType::TLine: {
                const double sy = 26.0; // vertical centre
                p.setPen(pen2);
                // Port wires
                p.drawLine(QPointF(cx-30, sy), QPointF(cx-18, sy));
                p.drawLine(QPointF(cx+18, sy), QPointF(cx+30, sy));
                // Parallelogram body (exact msline.cpp coordinates)
                p.drawLine(QPointF(cx-13, sy-8), QPointF(cx+23, sy-8)); // top edge
                p.drawLine(QPointF(cx-23, sy+8), QPointF(cx+13, sy+8)); // bottom edge
                p.drawLine(QPointF(cx-13, sy-8), QPointF(cx-23, sy+8)); // left diagonal
                p.drawLine(QPointF(cx+23, sy-8), QPointF(cx+13, sy+8)); // right diagonal
                break;
            }

            // ---- Open Stub -----------------------------------------------
            // Junction dot + vertical MLIN parallelogram body + open end
            case rf::ElemType::OpenStub: {
                const double yDot = 8.0;
                const double byt  = 14.0;  // body top
                const double byb  = 42.0;  // body bottom
                const double bw   = 7.0;   // body half-width
                const double sl   = 3.0;   // parallelogram slant
                p.setPen(pen2);
                // Filled junction dot
                p.setBrush(Qt::white);
                p.drawEllipse(QPointF(cx, yDot), 3.5, 3.5);
                p.setBrush(Qt::NoBrush);
                // Wire from dot to body top
                p.drawLine(QPointF(cx, yDot+3.5), QPointF(cx, byt));
                // Vertical MLIN parallelogram
                p.drawLine(QPointF(cx-bw, byt),      QPointF(cx+bw, byt+sl));  // top edge
                p.drawLine(QPointF(cx-bw, byt),      QPointF(cx-bw, byb));     // left wall
                p.drawLine(QPointF(cx+bw, byt+sl),   QPointF(cx+bw, byb+sl));  // right wall
                p.drawLine(QPointF(cx-bw, byb),      QPointF(cx+bw, byb+sl));  // bottom (open)
                break;
            }

            // ---- Short Stub ----------------------------------------------
            // Junction dot + vertical MLIN parallelogram body + GND at bottom
            case rf::ElemType::ShortStub: {
                const double yDot = 8.0;
                const double byt  = 14.0;
                const double byb  = 38.0;  // shorter to leave room for GND
                const double bw   = 7.0;
                const double sl   = 3.0;
                p.setPen(pen2);
                // Filled junction dot
                p.setBrush(Qt::white);
                p.drawEllipse(QPointF(cx, yDot), 3.5, 3.5);
                p.setBrush(Qt::NoBrush);
                // Wire from dot to body top
                p.drawLine(QPointF(cx, yDot+3.5), QPointF(cx, byt));
                // Vertical MLIN parallelogram
                p.drawLine(QPointF(cx-bw, byt),      QPointF(cx+bw, byt+sl));
                p.drawLine(QPointF(cx-bw, byt),      QPointF(cx-bw, byb));
                p.drawLine(QPointF(cx+bw, byt+sl),   QPointF(cx+bw, byb+sl));
                p.drawLine(QPointF(cx-bw, byb),      QPointF(cx+bw, byb+sl));
                // Short-circuit: wire to GND
                p.drawLine(QPointF(cx, byb+sl), QPointF(cx, byb+sl+4));
                gnd(cx, byb+sl+4);
                break;
            }

            // ---- Series S2P ---------------------------------------------
            case rf::ElemType::SeriesS2P: {
                const double y = 28.0;
                p.setPen(pen2);
                // Left wire
                p.drawLine(QPointF(0, y), QPointF(16, y));
                // S2P box
                p.setBrush(QColor(40, 70, 110));
                p.drawRect(QRectF(16, y - 11, 40, 22));
                p.setBrush(Qt::NoBrush);
                // Right wire
                p.drawLine(QPointF(56, y), QPointF(72, y));
                // Label
                p.setPen(QColor(180, 210, 255));
                QFont f = p.font(); f.setPixelSize(10); f.setBold(true); p.setFont(f);
                p.drawText(QRectF(16, y - 11, 40, 22), Qt::AlignCenter, "S2P");
                break;
            }

            // ---- Shunt S2P ----------------------------------------------
            case rf::ElemType::ShuntS2P: {
                const double cx2 = 36.0;
                p.setPen(pen2);
                // Junction dot on horizontal wire
                p.setBrush(Qt::white);
                p.drawEllipse(QPointF(cx2, 8.0), 3.5, 3.5);
                p.setBrush(Qt::NoBrush);
                // Wire from dot down to box
                p.drawLine(QPointF(cx2, 11.5), QPointF(cx2, 18.0));
                // S2P box
                p.setBrush(QColor(40, 70, 110));
                p.drawRect(QRectF(cx2 - 16, 18.0, 32, 22));
                p.setBrush(Qt::NoBrush);
                // Label
                p.setPen(QColor(180, 210, 255));
                QFont f = p.font(); f.setPixelSize(10); f.setBold(true); p.setFont(f);
                p.drawText(QRectF(cx2 - 16, 18.0, 32, 22), Qt::AlignCenter, "S2P");
                break;
            }

            default: break;
        }
        p.end();
        return QIcon(pm);
    };

    // Button factory: QToolButton with icon above and label below
    auto makeBtn = [&makeElemIcon](rf::ElemType type, const QString &txt) {
        auto *b = new QToolButton;
        b->setIcon(makeElemIcon(type));
        b->setText(txt);
        b->setIconSize(QSize(72, 56));
        b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        b->setFixedHeight(82);
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        return b;
    };

    // Palette
    auto *grpPal = new QGroupBox("Add Element");
    auto *palGrid = new QGridLayout(grpPal);
    palGrid->setSpacing(4);

    auto *btnSL  = makeBtn(rf::ElemType::SeriesL,    "Series L");    palGrid->addWidget(btnSL,  0,0);
    auto *btnSC  = makeBtn(rf::ElemType::SeriesC,    "Series C");    palGrid->addWidget(btnSC,  0,1);
    auto *btnHL  = makeBtn(rf::ElemType::ShuntL,     "Shunt L");     palGrid->addWidget(btnHL,  1,0);
    auto *btnHC  = makeBtn(rf::ElemType::ShuntC,     "Shunt C");     palGrid->addWidget(btnHC,  1,1);
    auto *btnTL  = makeBtn(rf::ElemType::TLine,      "T-Line");      palGrid->addWidget(btnTL,  2,0);
    auto *btnOS  = makeBtn(rf::ElemType::OpenStub,   "Open Stub");   palGrid->addWidget(btnOS,  2,1);
    auto *btnSS  = makeBtn(rf::ElemType::ShortStub,  "Short Stub");  palGrid->addWidget(btnSS,  3,0);
    auto *btnS2S = makeBtn(rf::ElemType::SeriesS2P,  "Series S2P");  palGrid->addWidget(btnS2S, 4,0);
    auto *btnS2H = makeBtn(rf::ElemType::ShuntS2P,   "Shunt S2P");   palGrid->addWidget(btnS2H, 4,1);
    connect(btnSL,  &QToolButton::clicked, this, &QucsSmith::slotAddSeriesL);
    connect(btnSC,  &QToolButton::clicked, this, &QucsSmith::slotAddSeriesC);
    connect(btnHL,  &QToolButton::clicked, this, &QucsSmith::slotAddShuntL);
    connect(btnHC,  &QToolButton::clicked, this, &QucsSmith::slotAddShuntC);
    connect(btnTL,  &QToolButton::clicked, this, &QucsSmith::slotAddTLine);
    connect(btnOS,  &QToolButton::clicked, this, &QucsSmith::slotAddOpenStub);
    connect(btnSS,  &QToolButton::clicked, this, &QucsSmith::slotAddShortStub);
    connect(btnS2S, &QToolButton::clicked, this, &QucsSmith::slotAddSeriesS2P);
    connect(btnS2H, &QToolButton::clicked, this, &QucsSmith::slotAddShuntS2P);
    vbox->addWidget(grpPal);

    // Element reorder / delete
    auto *grpAct = new QGroupBox("Edit selection");
    auto *actBox = new QHBoxLayout(grpAct);
    auto *btnUp  = new QPushButton("↑ Up");   btnUp->setFixedHeight(26);
    auto *btnDn  = new QPushButton("↓ Down"); btnDn->setFixedHeight(26);
    auto *btnDel = new QPushButton("Delete"); btnDel->setFixedHeight(26);
    actBox->addWidget(btnUp); actBox->addWidget(btnDn); actBox->addWidget(btnDel);
    connect(btnUp,  &QPushButton::clicked, this, &QucsSmith::slotMoveUp);
    connect(btnDn,  &QPushButton::clicked, this, &QucsSmith::slotMoveDown);
    connect(btnDel, &QPushButton::clicked, this, &QucsSmith::slotDeleteSelected);
    vbox->addWidget(grpAct);

    // Reset network
    auto *btnReset = new QPushButton("Reset Network");
    btnReset->setFixedHeight(28);
    btnReset->setToolTip("Remove all elements from the matching network");
    connect(btnReset, &QPushButton::clicked, this, &QucsSmith::slotResetNetwork);
    vbox->addWidget(btnReset);

    // Property editor
    m_propGroup = new QGroupBox("Element Properties");
    m_propForm  = new QFormLayout(m_propGroup);
    m_propForm->setSpacing(4);

    m_propTypeLabel = new QLabel("—");
    m_propForm->addRow("Type:", m_propTypeLabel);

    // Value row — wrapped in QWidget so setRowVisible(widget*) works
    m_propValue    = new QDoubleSpinBox; m_propValue->setRange(1e-30, 1e30); m_propValue->setDecimals(4);
    m_propValueUnit = new QLabel;
    m_propValueWidget = new QWidget;
    auto *valHBox = new QHBoxLayout(m_propValueWidget);
    valHBox->setContentsMargins(0, 0, 0, 0);
    valHBox->addWidget(m_propValue);
    valHBox->addWidget(m_propValueUnit);
    m_propForm->addRow("Value:", m_propValueWidget);

    m_propZt    = new QDoubleSpinBox; m_propZt->setRange(1,1e6); m_propZt->setValue(50); m_propZt->setSuffix(" Ω");
    m_propForm->addRow("Zc:", m_propZt);

    m_propElLen = new QDoubleSpinBox; m_propElLen->setRange(0.1,359.9); m_propElLen->setValue(45); m_propElLen->setSuffix(" °");
    m_propForm->addRow("El. length:", m_propElLen);

    m_propEnabled = new QCheckBox("Enabled"); m_propEnabled->setChecked(true);
    m_propForm->addRow(m_propEnabled);

    // S2P file row (hidden by default — shown only for SeriesS2P / ShuntS2P)
    m_propFileWidget = new QWidget;
    auto *fileHBox = new QHBoxLayout(m_propFileWidget);
    fileHBox->setContentsMargins(0, 0, 0, 0);
    m_propFilePath  = new QLineEdit;
    m_propFilePath->setReadOnly(true);
    m_propFilePath->setPlaceholderText("No file — click Browse…");
    m_propBrowseBtn = new QPushButton("Browse…");
    m_propBrowseBtn->setFixedWidth(65);
    fileHBox->addWidget(m_propFilePath);
    fileHBox->addWidget(m_propBrowseBtn);
    m_propForm->addRow("File:", m_propFileWidget);
    m_propForm->setRowVisible(m_propFileWidget, false);  // hidden until S2P selected

    m_propGroup->setEnabled(false);
    vbox->addWidget(m_propGroup);
    vbox->addStretch();

    // Connect property editor changes
    connect(m_propValue,  qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) {
        if (!m_propUpdating && m_selectedRow >= 0) { applyPropertyEditorToRow(m_selectedRow); }
    });
    connect(m_propZt, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) {
        if (!m_propUpdating && m_selectedRow >= 0) { applyPropertyEditorToRow(m_selectedRow); }
    });
    connect(m_propElLen, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) {
        if (!m_propUpdating && m_selectedRow >= 0) { applyPropertyEditorToRow(m_selectedRow); }
    });
    connect(m_propEnabled, &QCheckBox::toggled, this, [this](bool) {
        if (!m_propUpdating && m_selectedRow >= 0) { applyPropertyEditorToRow(m_selectedRow); }
    });
    connect(m_propBrowseBtn, &QPushButton::clicked, this, &QucsSmith::slotBrowseS2PFile);

    return panel;
}

// ---- Network tab ----------------------------------------------------

QWidget *QucsSmith::buildNetworkTab() {
    m_networkTable = new QTableWidget(0, 5);
    m_networkTable->setHorizontalHeaderLabels({"#","Type","Value","Zc (Ω)","El.len (°)"});
    m_networkTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_networkTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_networkTable->setEditTriggers(QAbstractItemView::DoubleClicked);
    m_networkTable->verticalHeader()->setVisible(false);
    m_networkTable->setAlternatingRowColors(true);

    connect(m_networkTable, &QTableWidget::itemSelectionChanged,
            this, &QucsSmith::slotNetworkSelectionChanged);
    connect(m_networkTable, &QTableWidget::itemChanged,
            this, &QucsSmith::slotNetworkItemChanged);

    return m_networkTable;
}

// ---- Auto match tab -------------------------------------------------

QWidget *QucsSmith::buildAutoMatchTab() {
    auto *w    = new QWidget;
    auto *vbox = new QVBoxLayout(w);

    auto *btnGen = new QPushButton("Generate Solutions");
    btnGen->setFixedHeight(30);
    connect(btnGen, &QPushButton::clicked, this, &QucsSmith::slotGenerateSolutions);
    vbox->addWidget(btnGen);

    m_solutionTable = new QTableWidget(0, 5);
    m_solutionTable->setHorizontalHeaderLabels({"Topology","RL (dB)","VSWR","BW (MHz)","Notes"});
    m_solutionTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_solutionTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_solutionTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_solutionTable->setAlternatingRowColors(true);
    connect(m_solutionTable, &QTableWidget::cellClicked,
            this, &QucsSmith::slotSolutionSelected);
    vbox->addWidget(m_solutionTable);

    auto *btnApply = new QPushButton("Apply Selected Solution to Network");
    btnApply->setFixedHeight(28);
    connect(btnApply, &QPushButton::clicked, this, &QucsSmith::slotApplySolution);
    vbox->addWidget(btnApply);

    return w;
}

// ---- Export tab -----------------------------------------------------

QWidget *QucsSmith::buildExportTab() {
    auto *w    = new QWidget;
    auto *vbox = new QVBoxLayout(w);
    vbox->addWidget(new QLabel("Export the current design:"));

    auto *btnCopy = new QPushButton("Copy Network to Clipboard (Qucs-S)");
    btnCopy->setFixedHeight(30);
    btnCopy->setToolTip("Copy matching network as Qucs-S schematic — paste directly in Qucs-S (Ctrl+V)");
    connect(btnCopy, &QPushButton::clicked, this, &QucsSmith::slotCopyToClipboard);
    vbox->addWidget(btnCopy);

    auto *btnCopyFull = new QPushButton("Copy Full Schematic (Ports + SP + Plot)");
    btnCopyFull->setFixedHeight(30);
    btnCopyFull->setToolTip("Copy complete Qucs-S schematic with Pac ports, S-parameter simulation and Cartesian plot");
    connect(btnCopyFull, &QPushButton::clicked, this, &QucsSmith::slotCopyToClipboardFull);
    vbox->addWidget(btnCopyFull);

    auto *btnSave = new QPushButton("Save Project (JSON)…");
    connect(btnSave, &QPushButton::clicked, this, &QucsSmith::slotSaveAs);
    vbox->addWidget(btnSave);

    auto *btnRep = new QPushButton("Export Markdown Report…");
    connect(btnRep, &QPushButton::clicked, this, &QucsSmith::slotExportReport);
    vbox->addWidget(btnRep);
    vbox->addStretch();
    return w;
}

// ---- Helpers --------------------------------------------------------

double QucsSmith::freqUnitFactor(QComboBox *cb) const {
    switch (cb->currentIndex()) {
        case 0: return 1.0;
        case 1: return 1e3;
        case 2: return 1e6;
        case 3: return 1e9;
    }
    return 1e9;
}

double QucsSmith::designFreqHz() const {
    return m_spFreq->value() * freqUnitFactor(m_cbFreqUnit);
}

void QucsSmith::addElement(rf::ElemType type) {
    rf::MatchElement e;
    e.type = type;
    switch (type) {
        case rf::ElemType::SeriesL:
        case rf::ElemType::ShuntL:   e.value = 4.7e-9;  break;
        case rf::ElemType::SeriesC:
        case rf::ElemType::ShuntC:   e.value = 1.0e-12; break;
        default:                     e.value = 0.0; e.Zt = 50.0; e.elec_len_deg = 45.0; break;
    }
    m_model.addElement(e);
    m_modified = true;
    recompute();
    // Select new row
    m_networkTable->selectRow(m_networkTable->rowCount() - 1);
}

// ---- Response plot update (sweep only, no full recompute) -----------

void QucsSmith::updateResponsePlot() {
    if (!m_chkSweep->isChecked()) {
        m_responsePlot->setSweepData({});
        return;
    }
    double fs = m_spFstart->value() * freqUnitFactor(m_cbSweepUnit);
    double fe = m_spFstop->value()  * freqUnitFactor(m_cbSweepUnit);
    int    n  = m_spFpts->value();
    if (fe > fs && n >= 2) {
        m_responsePlot->setSweepData(sweepWithQucsator(fs, fe, n));
        m_responsePlot->setDesignFreq(m_model.freq());
    }
}

// ---- QucsatorRF sweep -----------------------------------------------

// Find a Qucs-S program: $envVar, then next to this one (the Qucs-S bin
// folder), then PATH, then the default Windows install. Empty if none.
static QString findQucsProgram(const QString &name, const char *envVar)
{
    const QString fromEnv = qEnvironmentVariable(envVar);
    if (!fromEnv.isEmpty() && QFileInfo(fromEnv).isExecutable())
        return fromEnv;

    QString found = QStandardPaths::findExecutable(
        name, {QCoreApplication::applicationDirPath()});
    if (found.isEmpty())
        found = QStandardPaths::findExecutable(name);
#ifdef Q_OS_WIN
    if (found.isEmpty())
        found = QStandardPaths::findExecutable(
            name, {qEnvironmentVariable("ProgramFiles") + "/Qucs-S/bin"});
#endif
    return found;
}

// Qucs-S only pastes a schematic whose header carries its own exact version,
// so ask the installed one. Falls back to the version this tool was built as.
static QString hostQucsVersion()
{
    const QString exe = findQucsProgram("qucs-s", "QUCS_S");
    if (!exe.isEmpty()) {
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(exe, {"-v"});
        if (p.waitForFinished(5000)) {
            static const QRegularExpression re("\\d+\\.\\d+\\.\\d+");
            const auto m = re.match(QString::fromUtf8(p.readAll()));
            if (m.hasMatch())
                return m.captured(0);
        } else {
            p.kill();
            p.waitForFinished(1000);
        }
    }
    return PACKAGE_VERSION;
}

// The simulator Qucs-S is set to decides how the plot gets its dB traces:
// QucsatorRF names results S[1,1] (Eqn), Ngspice names them s_1_1 (NutmegEq).
static bool hostUsesQucsator()
{
    const int simQucsator = 0x08; // spicecompat::simQucsator
    return QSettings("qucs", "qucs_s").value("DefaultSimulator").toInt()
           == simQucsator;
}

std::vector<rf::SweepPoint> QucsSmith::sweepWithQucsator(double fs, double fe, int n)
{
    const QString EXE = findQucsProgram("qucsator_rf", "QUCSATOR_RF");

    auto analytical = [&]() { return m_model.sweep(fs, fe, n); };

    if (EXE.isEmpty()) {
        qDebug("qucsator_rf not found, using analytical sweep");
        return analytical();
    }

    // S2P elements can't be expressed in qucsator netlists here —
    // fall back to analytical (which uses the real S2P data via ABCD matrices).
    for (const auto &el : m_model.elements()) {
        if (el.type == rf::ElemType::SeriesS2P || el.type == rf::ElemType::ShuntS2P) {
            qDebug("S2P elements present, using analytical sweep");
            return analytical();
        }
    }

    const double c        = 2.99792458e8;
    const double Z0       = m_model.Z0();
    const rf::Cplx ZL     = m_model.ZL();
    const double f_design = m_model.freq() > 0 ? m_model.freq() : 1e9;
    const auto  &elems    = m_model.elements();
    const double twoPi    = 2.0 * 3.14159265358979323846;

    // ---- Build netlist ------------------------------------------------
    QString    netlist;
    QTextStream ts(&netlist);

    // Port 1 — reference impedance Z0
    ts << QString("Pac:P1 _net0 gnd Num=\"1\" Z=\"%1 Ohm\" P=\"0 dBm\" f=\"%2 Hz\" Temp=\"26.85\"\n")
           .arg(Z0, 0, 'g', 12)
           .arg(f_design, 0, 'g', 12);

    // Elements — iterate REVERSE so element[N-1] (source side) is placed first in netlist
    int mainNode = 0;
    int compCnt  = 0;
    for (int i = elems.size() - 1; i >= 0; --i) {
        const auto &e = elems[i];
        if (!e.enabled) continue;
        ++compCnt;

        switch (e.type) {
        case rf::ElemType::SeriesL:
            ts << QString("L:L%1 _net%2 _net%3 L=\"%4\"\n")
                   .arg(compCnt).arg(mainNode).arg(mainNode+1)
                   .arg(e.value, 0, 'g', 12);
            ++mainNode;
            break;
        case rf::ElemType::SeriesC:
            ts << QString("C:C%1 _net%2 _net%3 C=\"%4\"\n")
                   .arg(compCnt).arg(mainNode).arg(mainNode+1)
                   .arg(e.value, 0, 'g', 12);
            ++mainNode;
            break;
        case rf::ElemType::SeriesR:
            ts << QString("R:R%1 _net%2 _net%3 R=\"%4 Ohm\"\n")
                   .arg(compCnt).arg(mainNode).arg(mainNode+1)
                   .arg(e.value, 0, 'g', 12);
            ++mainNode;
            break;
        case rf::ElemType::ShuntL:
            ts << QString("L:L%1 _net%2 gnd L=\"%3\"\n")
                   .arg(compCnt).arg(mainNode)
                   .arg(e.value, 0, 'g', 12);
            break;
        case rf::ElemType::ShuntC:
            ts << QString("C:C%1 _net%2 gnd C=\"%3\"\n")
                   .arg(compCnt).arg(mainNode)
                   .arg(e.value, 0, 'g', 12);
            break;
        case rf::ElemType::ShuntR:
            ts << QString("R:R%1 _net%2 gnd R=\"%3 Ohm\"\n")
                   .arg(compCnt).arg(mainNode)
                   .arg(e.value, 0, 'g', 12);
            break;
        case rf::ElemType::TLine: {
            double L_m = (e.elec_len_deg / 360.0) * c / f_design;
            ts << QString("TLIN:TL%1 _net%2 _net%3 Z=\"%4 Ohm\" L=\"%5\"\n")
                   .arg(compCnt).arg(mainNode).arg(mainNode+1)
                   .arg(e.Zt, 0, 'g', 12)
                   .arg(L_m, 0, 'g', 12);
            ++mainNode;
            break;
        }
        case rf::ElemType::OpenStub: {
            // Shunt open stub — far end is a floating (open-circuit) node
            double L_m = (e.elec_len_deg / 360.0) * c / f_design;
            ts << QString("TLIN:TL%1 _net%2 _oc%1 Z=\"%3 Ohm\" L=\"%4\"\n")
                   .arg(compCnt).arg(mainNode)
                   .arg(e.Zt, 0, 'g', 12)
                   .arg(L_m, 0, 'g', 12);
            break;
        }
        case rf::ElemType::ShortStub: {
            // Shunt short stub — far end tied to gnd
            double L_m = (e.elec_len_deg / 360.0) * c / f_design;
            ts << QString("TLIN:TL%1 _net%2 gnd Z=\"%3 Ohm\" L=\"%4\"\n")
                   .arg(compCnt).arg(mainNode)
                   .arg(e.Zt, 0, 'g', 12)
                   .arg(L_m, 0, 'g', 12);
            break;
        }
        case rf::ElemType::SeriesS2P:
        case rf::ElemType::ShuntS2P:
            // S2P elements were screened out above; should not reach here.
            break;
        }
    }

    // Complex ZL: decompose into real termination + series reactive element
    double ZL_re = ZL.real();
    double ZL_im = ZL.imag();
    if (ZL_re <= 0.0) ZL_re = 1.0;   // guard against non-physical load

    int loadNode = mainNode;
    if (std::abs(ZL_im) > 1e-15) {
        int nextNode = mainNode + 1;
        if (ZL_im > 0.0) {
            double L_val = ZL_im / (twoPi * f_design);
            ts << QString("L:Lzl _net%1 _net%2 L=\"%3\"\n")
                   .arg(mainNode).arg(nextNode)
                   .arg(L_val, 0, 'g', 12);
        } else {
            double C_val = -1.0 / (twoPi * f_design * ZL_im);
            ts << QString("C:Czl _net%1 _net%2 C=\"%3\"\n")
                   .arg(mainNode).arg(nextNode)
                   .arg(C_val, 0, 'g', 12);
        }
        loadNode = nextNode;
    }

    // Port 2 — load termination
    ts << QString("Pac:P2 _net%1 gnd Num=\"2\" Z=\"%2 Ohm\" P=\"0 dBm\" f=\"%3 Hz\" Temp=\"26.85\"\n")
           .arg(loadNode)
           .arg(ZL_re, 0, 'g', 12)
           .arg(f_design, 0, 'g', 12);

    // S-parameter sweep
    ts << QString(".SP:SP1 Type=\"lin\" Start=\"%1 Hz\" Stop=\"%2 Hz\" Points=\"%3\"\n")
           .arg(fs, 0, 'g', 12)
           .arg(fe, 0, 'g', 12)
           .arg(n);

    // ---- Write temp netlist -------------------------------------------
    QString netPath = QDir::tempPath() + "/qucssmith_sweep.net";
    QString datPath = QDir::tempPath() + "/qucssmith_sweep.dat";

    {
        QFile nf(netPath);
        if (!nf.open(QIODevice::WriteOnly | QIODevice::Text)) {
            qDebug("Cannot write temp netlist, using analytical");
            return analytical();
        }
        nf.write(netlist.toUtf8());
    }

    // ---- Run qucsator_rf ---------------------------------------------
    QStringList args;
    args << "-i" << netPath << "-o" << datPath;
    if (QProcess::execute(EXE, args) != 0) {
        qDebug("qucsator_rf returned non-zero, using analytical");
        return analytical();
    }

    // ---- Parse output dataset ----------------------------------------
    QFile df(datPath);
    if (!df.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qDebug("Cannot read qucsator output, using analytical");
        return analytical();
    }
    QString dat = QString::fromUtf8(df.readAll());
    df.close();

    // Frequency vector
    std::vector<double> freqs;
    {
        int p = dat.indexOf("<indep frequency");
        int q = dat.indexOf("</indep>", p);
        if (p < 0 || q < 0) return analytical();
        QStringList lines = dat.mid(p, q - p).split('\n', Qt::SkipEmptyParts);
        for (int li = 1; li < lines.size(); ++li) {
            bool ok;
            double f = lines[li].trimmed().toDouble(&ok);
            if (ok) freqs.push_back(f);
        }
    }

    // S[1,1] complex vector — format: ±real±jimag  (e.g. "-3.79e-01+j2.66e-01")
    std::vector<std::complex<double>> s11vals;
    {
        int p = dat.indexOf("<dep S[1,1]");
        int q = dat.indexOf("</dep>", p);
        if (p < 0 || q < 0) return analytical();
        QStringList lines = dat.mid(p, q - p).split('\n', Qt::SkipEmptyParts);

        for (int li = 1; li < lines.size(); ++li) {
            QString t = lines[li].trimmed();
            if (t.isEmpty() || t.startsWith('<')) continue;

            int jPos = t.indexOf('j');
            if (jPos < 1) {
                // Purely real (e.g. "0.0" when imaginary part is zero)
                s11vals.push_back({t.toDouble(), 0.0});
            } else {
                double sign = (t[jPos - 1] == '-') ? -1.0 : +1.0;
                double re   = t.left(jPos - 1).toDouble();
                double im   = sign * t.mid(jPos + 1).toDouble();
                s11vals.push_back({re, im});
            }
        }
    }

    if (freqs.empty() || freqs.size() != s11vals.size())
        return analytical();

    // ---- Build SweepPoint vector -------------------------------------
    std::vector<rf::SweepPoint> result;
    result.reserve(freqs.size());
    for (size_t k = 0; k < freqs.size(); ++k) {
        rf::Cplx gamma(s11vals[k].real(), s11vals[k].imag());
        double mag  = std::abs(gamma);
        double rl   = (mag < 1e-30) ? 100.0 : 20.0 * std::log10(1.0 / mag);
        double vswr = (1.0 - mag < 1e-10) ? 999.0 : (1.0 + mag) / (1.0 - mag);

        rf::SweepPoint sp;
        sp.freq_Hz  = freqs[k];
        sp.gamma    = gamma;
        sp.rl_dB    = rl;
        sp.vswr_val = vswr;
        sp.Z_in     = rf::Cplx(0, 0);  // not needed for response plot
        result.push_back(sp);
    }
    return result;
}

// ---- Recompute ------------------------------------------------------

void QucsSmith::recompute() {
    // Re-entrancy guard: processEvents() inside the sweep call could
    // theoretically cause a nested recompute().  Skip it.
    if (m_recomputeActive) return;
    m_recomputeActive = true;

    // Update model from UI
    m_model.setZ0(m_spZ0->value());
    m_model.setFreq(designFreqHz());
    m_model.setZs(rf::Cplx(m_spZsR->value(), m_spZsX->value()));
    m_model.setZL(rf::Cplx(m_spZLR->value(), m_spZLX->value()));

    // Refresh Smith chart
    m_smithChart->refresh();

    // Always keep network table in sync
    refreshNetworkTable();

    refreshStatusBar();
    updateWindowTitle();

    if (m_chkSweep->isChecked()) {
        // Flush pending paints (Smith chart, table) before running qucsator so
        // the user sees the Smith chart update while qucsator runs (~50 ms).
        QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        updateResponsePlot();
    } else {
        m_responsePlot->setSweepData({});
    }

    m_recomputeActive = false;
}

void QucsSmith::refreshNetworkTable() {
    m_tableUpdating = true;
    const auto &elems = m_model.elements();
    m_networkTable->setRowCount(elems.size());
    for (int i = 0; i < elems.size(); ++i) {
        const auto &e = elems[i];
        auto makeItem = [](const QString &s) {
            auto *it = new QTableWidgetItem(s);
            it->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
            return it;
        };
        bool isS2P = (e.type == rf::ElemType::SeriesS2P || e.type == rf::ElemType::ShuntS2P);
        m_networkTable->setItem(i, 0, makeItem(QString::number(i+1)));
        m_networkTable->setItem(i, 1, makeItem(e.typeLabel()));
        if (isS2P) {
            QString fn = e.filepath.isEmpty() ? "(no file)"
                                              : QFileInfo(e.filepath).fileName();
            m_networkTable->setItem(i, 2, makeItem(fn));
            m_networkTable->setItem(i, 3, makeItem("—"));
            m_networkTable->setItem(i, 4, makeItem("—"));
        } else {
            m_networkTable->setItem(i, 2, makeItem(QString("%1 %2").arg(e.displayValue(), 0,'g',4).arg(e.unitLabel())));
            m_networkTable->setItem(i, 3, makeItem(QString::number(e.Zt)));
            m_networkTable->setItem(i, 4, makeItem(QString::number(e.elec_len_deg)));
        }
        if (!e.enabled) {
            for (int c = 0; c < 5; ++c)
                if (m_networkTable->item(i, c))
                    m_networkTable->item(i, c)->setForeground(Qt::gray);
        }
    }
    m_tableUpdating = false;
}

void QucsSmith::refreshStatusBar() {
    rf::Cplx Z_in  = m_model.computeZin(m_model.freq());
    rf::Cplx z_n   = rf::normalize(Z_in, m_model.Z0());
    rf::Cplx gamma = rf::reflect(z_n);
    double   rl    = rf::return_loss_db(gamma);
    double   sv    = rf::vswr(gamma);

    m_lblStatus->setText(
        QString("Zin = %1%2%3j Ω  |  RL = %4 dB  |  VSWR = %5  |  Γ = %6∠%7°")
            .arg(Z_in.real(), 0,'f',2)
            .arg(Z_in.imag() >= 0 ? "+" : "-")
            .arg(std::abs(Z_in.imag()), 0,'f',2)
            .arg(rl, 0,'f',1)
            .arg(sv, 0,'f',2)
            .arg(std::abs(gamma), 0,'f',3)
            .arg(std::arg(gamma) * 180.0 / rf::PI, 0,'f',1)
    );
}

void QucsSmith::updateWindowTitle() {
    QString title = "Qucs-Smith";
    if (!m_filePath.isEmpty())
        title += " — " + QFileInfo(m_filePath).fileName();
    if (m_modified) title += " *";
    setWindowTitle(title);
}

// ---- Property editor ------------------------------------------------

void QucsSmith::populatePropertyEditor(int row) {
    m_propUpdating = true;
    const auto &elems = m_model.elements();
    if (row < 0 || row >= elems.size()) {
        m_propGroup->setEnabled(false);
        m_propTypeLabel->setText("—");
        m_propUpdating = false;
        return;
    }
    const auto &e = elems[row];
    m_propGroup->setEnabled(true);
    m_propTypeLabel->setText(e.typeLabel());

    bool isS2P = (e.type == rf::ElemType::SeriesS2P || e.type == rf::ElemType::ShuntS2P);
    bool isTL  = (e.type == rf::ElemType::TLine ||
                  e.type == rf::ElemType::OpenStub ||
                  e.type == rf::ElemType::ShortStub);

    // Show value / Zc / El.len rows only for non-S2P elements
    m_propForm->setRowVisible(m_propValueWidget, !isS2P);
    m_propForm->setRowVisible(m_propZt,          !isS2P);
    m_propForm->setRowVisible(m_propElLen,        !isS2P);
    // Show file row only for S2P elements
    m_propForm->setRowVisible(m_propFileWidget,   isS2P);

    if (!isS2P) {
        m_propValue->setValue(e.displayValue());
        m_propValueUnit->setText(e.unitLabel());
        m_propZt->setValue(e.Zt);
        m_propElLen->setValue(e.elec_len_deg);
        m_propZt->setEnabled(isTL);
        m_propElLen->setEnabled(isTL);
        m_propValue->setEnabled(!isTL);
    } else {
        m_propFilePath->setText(e.filepath);
        // Validate: warn if f0 is outside the S2P frequency range
        if (!e.filepath.isEmpty()) {
            const rf::S2PData &sd = m_model.getS2PData(e.filepath);
            if (sd.valid && !sd.points.empty()) {
                double fMin = sd.points.front().freq_Hz;
                double fMax = sd.points.back().freq_Hz;
                double f0   = m_model.freq();
                if (f0 < fMin || f0 > fMax) {
                    m_propFilePath->setStyleSheet("QLineEdit { color: orange; }");
                    m_propFilePath->setToolTip(
                        QString("Warning: design frequency %1 GHz is outside S2P range [%2, %3] GHz")
                            .arg(f0 / 1e9, 0, 'f', 3)
                            .arg(fMin / 1e9, 0, 'f', 3)
                            .arg(fMax / 1e9, 0, 'f', 3));
                } else {
                    m_propFilePath->setStyleSheet("");
                    m_propFilePath->setToolTip(
                        QString("S2P: %1 pts, %2–%3 GHz, ref Z0=%4 Ω")
                            .arg(sd.points.size())
                            .arg(fMin / 1e9, 0, 'f', 3)
                            .arg(fMax / 1e9, 0, 'f', 3)
                            .arg(sd.ref_Z0, 0, 'f', 1));
                }
            } else if (!sd.valid) {
                m_propFilePath->setStyleSheet("QLineEdit { color: red; }");
                m_propFilePath->setToolTip("Error: " + sd.errorMsg);
            }
        } else {
            m_propFilePath->setStyleSheet("");
            m_propFilePath->setToolTip("");
        }
    }
    m_propEnabled->setChecked(e.enabled);

    m_propUpdating = false;
}

void QucsSmith::applyPropertyEditorToRow(int row) {
    auto elems = m_model.elements();
    if (row < 0 || row >= elems.size()) return;
    rf::MatchElement e = elems[row];

    bool isS2P = (e.type == rf::ElemType::SeriesS2P || e.type == rf::ElemType::ShuntS2P);
    if (isS2P) {
        e.filepath = m_propFilePath->text();
    } else {
        // Convert display value back to SI
        switch (e.type) {
            case rf::ElemType::SeriesL:
            case rf::ElemType::ShuntL:   e.value = m_propValue->value() * 1e-9;  break;
            case rf::ElemType::SeriesC:
            case rf::ElemType::ShuntC:   e.value = m_propValue->value() * 1e-12; break;
            default:                     e.value = m_propValue->value();          break;
        }
        e.Zt           = m_propZt->value();
        e.elec_len_deg = m_propElLen->value();
    }
    e.enabled = m_propEnabled->isChecked();

    m_model.replaceElement(row, e);
    m_modified = true;
    recompute();
    populatePropertyEditor(row);
}

// ---- Slots — inputs -------------------------------------------------

void QucsSmith::slotInputChanged() {
    m_modified = true;
    recompute();
}

void QucsSmith::slotSweepToggled(bool on) {
    m_spFstart->setEnabled(on); m_spFstop->setEnabled(on);
    m_spFpts->setEnabled(on);   m_cbSweepUnit->setEnabled(on);
    recompute();
}

void QucsSmith::slotVswrToggled(bool v) {
    m_spVswrVal->setEnabled(v);
    m_smithChart->setShowVswr(v);
}
void QucsSmith::slotQToggled(bool v) {
    m_spQVal->setEnabled(v);
    m_smithChart->setShowQCircles(v);
}

// ---- Slots — palette ------------------------------------------------

void QucsSmith::slotAddSeriesL()    { addElement(rf::ElemType::SeriesL); }
void QucsSmith::slotAddSeriesC()    { addElement(rf::ElemType::SeriesC); }
void QucsSmith::slotAddShuntL()     { addElement(rf::ElemType::ShuntL); }
void QucsSmith::slotAddShuntC()     { addElement(rf::ElemType::ShuntC); }
void QucsSmith::slotAddTLine()      { addElement(rf::ElemType::TLine); }
void QucsSmith::slotAddOpenStub()   { addElement(rf::ElemType::OpenStub); }
void QucsSmith::slotAddShortStub()  { addElement(rf::ElemType::ShortStub); }
void QucsSmith::slotAddSeriesS2P()  { addElement(rf::ElemType::SeriesS2P); }
void QucsSmith::slotAddShuntS2P()   { addElement(rf::ElemType::ShuntS2P); }

void QucsSmith::slotBrowseS2PFile() {
    if (m_selectedRow < 0) return;
    const auto &elems = m_model.elements();
    if (m_selectedRow >= elems.size()) return;
    const auto &e = elems[m_selectedRow];
    if (e.type != rf::ElemType::SeriesS2P && e.type != rf::ElemType::ShuntS2P) return;

    QString startDir = e.filepath.isEmpty()
                     ? QDir::homePath()
                     : QFileInfo(e.filepath).absolutePath();

    QString path = QFileDialog::getOpenFileName(
        this,
        tr("Select S2P (Touchstone) file"),
        startDir,
        tr("Touchstone S2P (*.s2p *.S2P);;All files (*.*)"));

    if (path.isEmpty()) return;

    // Validate: must have at least one data point and cover f0
    rf::S2PData sd = rf::parseS2P(path);
    if (!sd.valid) {
        QMessageBox::warning(this, tr("S2P Load Error"),
            tr("Could not parse the S2P file:\n%1").arg(sd.errorMsg));
        return;
    }
    if (sd.points.size() < 2) {
        QMessageBox::warning(this, tr("S2P Load Error"),
            tr("File contains fewer than 2 data points."));
        return;
    }

    double fMin = sd.points.front().freq_Hz;
    double fMax = sd.points.back().freq_Hz;
    double f0   = m_model.freq();
    if (f0 < fMin || f0 > fMax) {
        int ret = QMessageBox::warning(this, tr("Frequency Out of Range"),
            tr("The design frequency %1 GHz is outside the S2P file range [%2, %3] GHz.\n"
               "The S-parameters will be extrapolated (clamped to the boundary).\n\n"
               "Load anyway?")
                .arg(f0  / 1e9, 0,'f',3)
                .arg(fMin / 1e9, 0,'f',3)
                .arg(fMax / 1e9, 0,'f',3),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (ret != QMessageBox::Yes) return;
    }

    // Invalidate any cached version and apply to element
    m_model.invalidateS2PCache(path);
    rf::MatchElement ne = elems[m_selectedRow];
    ne.filepath = path;
    m_model.replaceElement(m_selectedRow, ne);
    m_modified = true;
    recompute();
    populatePropertyEditor(m_selectedRow);
}

void QucsSmith::slotDeleteSelected() {
    if (m_selectedRow < 0) return;
    m_model.removeElement(m_selectedRow);
    m_selectedRow = -1;
    m_modified = true;
    refreshNetworkTable();
    populatePropertyEditor(-1);
    recompute();
}

void QucsSmith::slotResetNetwork() {
    m_model.clear();
    m_selectedRow = -1;
    m_propGroup->setEnabled(false);
    m_modified = true;
    refreshNetworkTable();
    recompute();
}

void QucsSmith::slotMoveUp() {
    if (m_selectedRow <= 0) return;
    m_model.moveElement(m_selectedRow, m_selectedRow - 1);
    m_selectedRow--;
    m_modified = true;
    refreshNetworkTable();
    m_networkTable->selectRow(m_selectedRow);
    recompute();
}

void QucsSmith::slotMoveDown() {
    if (m_selectedRow < 0 || m_selectedRow >= m_model.elements().size() - 1) return;
    m_model.moveElement(m_selectedRow, m_selectedRow + 1);
    m_selectedRow++;
    m_modified = true;
    refreshNetworkTable();
    m_networkTable->selectRow(m_selectedRow);
    recompute();
}

// ---- Slots — network table ------------------------------------------

void QucsSmith::slotNetworkSelectionChanged() {
    if (m_tableUpdating) return;
    auto rows = m_networkTable->selectedItems();
    m_selectedRow = rows.isEmpty() ? -1 : m_networkTable->row(rows.first());
    populatePropertyEditor(m_selectedRow);
}

void QucsSmith::slotNetworkItemChanged(QTableWidgetItem *) {
    // Value edits in the table are forwarded through the property editor only.
}

// ---- Slots — Auto match ---------------------------------------------

void QucsSmith::slotGenerateSolutions() {
    // Pass the Q-circle value when the Q overlay is active, so Pi-match
    // synthesis targets the user's desired Q in addition to the defaults.
    double userQ = (m_chkQ->isChecked()) ? m_spQVal->value() : 0.0;
    m_solutions = rf::MatchingAlgorithms::generateAll(m_model, userQ);
    m_solutionTable->setRowCount(m_solutions.size());
    for (int i = 0; i < m_solutions.size(); ++i) {
        const auto &sol = m_solutions[i];
        auto setCell = [&](int col, const QString &txt) {
            auto *it = new QTableWidgetItem(txt);
            it->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
            if (!sol.valid) it->setForeground(Qt::gray);
            m_solutionTable->setItem(i, col, it);
        };
        setCell(0, sol.name);
        setCell(1, QString("%1").arg(sol.rl_dB, 0,'f',1));
        setCell(2, QString("%1").arg(sol.vswr_val, 0,'f',2));
        setCell(3, sol.bandwidth_hz > 0 ? QString("%1").arg(sol.bandwidth_hz/1e6,'f',1) : "—");
        setCell(4, sol.warning.isEmpty() ? sol.description : sol.warning);
    }
}

void QucsSmith::slotSolutionSelected(int row, int) {
    m_selectedSolution = row;
}

void QucsSmith::slotApplySolution() {
    if (m_selectedSolution < 0 || m_selectedSolution >= m_solutions.size()) return;
    const auto &sol = m_solutions[m_selectedSolution];
    if (!sol.valid) {
        QMessageBox::warning(this, "Invalid solution", "This solution is not valid for the current impedances.");
        return;
    }
    m_model.clear();
    for (const auto &e : sol.network.elements())
        m_model.addElement(e);
    m_modified = true;
    refreshNetworkTable();
    recompute();
}

// ---- Slots — hover --------------------------------------------------

void QucsSmith::slotHoverImpedance(rf::Cplx Z) {
    rf::Cplx z_n = rf::normalize(Z, m_model.Z0());
    rf::Cplx g   = rf::reflect(z_n);
    m_lblStatus->setText(
        QString("Hover: Z = %1%2%3j Ω  |  RL = %4 dB  |  VSWR = %5  |  Γ = %6∠%7°")
            .arg(Z.real(), 0,'f',2)
            .arg(Z.imag() >= 0 ? "+" : "-")
            .arg(std::abs(Z.imag()), 0,'f',2)
            .arg(rf::return_loss_db(g), 0,'f',1)
            .arg(rf::vswr(g), 0,'f',2)
            .arg(std::abs(g), 0,'f',3)
            .arg(std::arg(g) * 180.0 / 3.14159, 0,'f',1));
}

// ---- Slot: draggable dot moved --------------------------------------

void QucsSmith::slotDotDragged(int elemIdx, rf::Cplx newEndZ) {
    const auto &elems = m_model.elements();
    if (elemIdx < 0 || elemIdx >= elems.size()) return;
    if (static_cast<size_t>(elemIdx) >= m_smithChart->pathZCount()) return;

    rf::Cplx Z_start = m_smithChart->pathZAt(elemIdx); // Z before element
    rf::MatchElement e = elems[elemIdx];
    double freq  = m_model.freq();
    double omega = 2.0 * 3.14159265358979323846 * freq;

    bool valid = false;
    switch (e.type) {
        case rf::ElemType::SeriesL: {
            double X = newEndZ.imag() - Z_start.imag();
            if (omega > 1e-30 && X > 1e-30) { e.value = X / omega; valid = true; }
            break;
        }
        case rf::ElemType::SeriesC: {
            double X = newEndZ.imag() - Z_start.imag();
            if (omega > 1e-30 && X < 0.0) { e.value = -1.0 / (omega * X); valid = true; }
            break;
        }
        case rf::ElemType::SeriesR: {
            double R = newEndZ.real() - Z_start.real();
            if (R > 1e-30) { e.value = R; valid = true; }
            break;
        }
        case rf::ElemType::ShuntL: {
            if (std::abs(Z_start) > 1e-20 && std::abs(newEndZ) > 1e-20) {
                double B = (1.0/newEndZ).imag() - (1.0/Z_start).imag();
                if (omega > 1e-30 && B < 0.0) { e.value = -1.0/(omega*B); valid = true; }
            }
            break;
        }
        case rf::ElemType::ShuntC: {
            if (std::abs(Z_start) > 1e-20 && std::abs(newEndZ) > 1e-20) {
                double B = (1.0/newEndZ).imag() - (1.0/Z_start).imag();
                if (omega > 1e-30 && B > 1e-30) { e.value = B/omega; valid = true; }
            }
            break;
        }
        case rf::ElemType::ShuntR: {
            if (std::abs(Z_start) > 1e-20 && std::abs(newEndZ) > 1e-20) {
                double G = (1.0/newEndZ).real() - (1.0/Z_start).real();
                if (G > 1e-30) { e.value = 1.0/G; valid = true; }
            }
            break;
        }
        case rf::ElemType::TLine: {
            double Zt = e.Zt;
            using C = std::complex<double>;
            C num = C(0,1) * Zt * (newEndZ - Z_start);
            C den = Z_start * newEndZ - C(Zt*Zt);
            if (std::abs(den) > 1e-20) {
                double theta = std::atan((num/den).real());
                if (theta < 0) theta += 3.14159265358979323846;
                double deg = theta * 180.0 / 3.14159265358979323846;
                if (deg >= 0.1 && deg <= 179.9) { e.elec_len_deg = deg; valid = true; }
            }
            break;
        }
        case rf::ElemType::OpenStub: {
            // Open stub (shunt): B = tan(θ)/Zt  →  tan(θ) = Zt·ΔB
            if (std::abs(Z_start) > 1e-20 && std::abs(newEndZ) > 1e-20) {
                double dB = (1.0/newEndZ - 1.0/Z_start).imag();
                double tanT = e.Zt * dB;
                double theta = std::atan(tanT);
                if (theta < 0.0) theta += 3.14159265358979323846;
                double deg = theta * 180.0 / 3.14159265358979323846;
                if (deg >= 0.1 && deg <= 179.9) { e.elec_len_deg = deg; valid = true; }
            }
            break;
        }
        case rf::ElemType::ShortStub: {
            // Short stub (shunt): B = -1/(Zt·tan(θ))  →  tan(θ) = -1/(Zt·ΔB)
            if (std::abs(Z_start) > 1e-20 && std::abs(newEndZ) > 1e-20) {
                double dB = (1.0/newEndZ - 1.0/Z_start).imag();
                if (std::abs(dB) > 1e-30) {
                    double tanT = -1.0 / (e.Zt * dB);
                    double theta = std::atan(tanT);
                    if (theta < 0.0) theta += 3.14159265358979323846;
                    double deg = theta * 180.0 / 3.14159265358979323846;
                    if (deg >= 0.1 && deg <= 179.9) { e.elec_len_deg = deg; valid = true; }
                }
            }
            break;
        }
        case rf::ElemType::SeriesS2P:
        case rf::ElemType::ShuntS2P:
            break;  // S2P elements are filtered out by hitTestDot — should not reach here
    }

    if (!valid) return;

    m_model.replaceElement(elemIdx, e);
    m_modified = true;
    m_smithChart->refresh();
    refreshNetworkTable();

    // refreshNetworkTable() fires itemSelectionChanged which resets m_selectedRow
    // to -1. Restore it so that subsequent direct edits in the property editor
    // still reach applyPropertyEditorToRow() via the valueChanged lambda.
    m_networkTable->blockSignals(true);
    m_networkTable->selectRow(elemIdx);
    m_networkTable->blockSignals(false);
    m_selectedRow = elemIdx;

    populatePropertyEditor(elemIdx);
    refreshStatusBar();
    updateWindowTitle();
    // Response plot is updated by dragEnded → recompute() → m_sweepTimer.
    // Do NOT call updateResponsePlot() here — it would spawn qucsator on
    // every mouseMoveEvent, blocking the UI thread and preventing repaints.
}

// ---- Shared layout helpers used by both copy slots ------------------

namespace {

// Value formatters
static QString _fmtL(double H) {
    if (H >= 1e-3) return QString("%1 mH").arg(H*1e3, 0,'g',4);
    if (H >= 1e-6) return QString("%1 uH").arg(H*1e6, 0,'g',4);
    if (H >= 1e-9) return QString("%1 nH").arg(H*1e9, 0,'g',4);
    return QString("%1 pH").arg(H*1e12, 0,'g',4);
}
static QString _fmtC(double F) {
    if (F >= 1e-6)  return QString("%1 uF").arg(F*1e6,  0,'g',4);
    if (F >= 1e-9)  return QString("%1 nF").arg(F*1e9,  0,'g',4);
    if (F >= 1e-12) return QString("%1 pF").arg(F*1e12, 0,'g',4);
    return QString("%1 fF").arg(F*1e15, 0,'g',4);
}
static QString _fmtR(double R) {
    if (R >= 1e6) return QString("%1 MOhm").arg(R*1e-6, 0,'g',4);
    if (R >= 1e3) return QString("%1 kOhm").arg(R*1e-3, 0,'g',4);
    return QString("%1 Ohm").arg(R, 0,'g',4);
}
static QString _fmtZ(double R) {
    if (R >= 1e3) return QString("%1 kOhm").arg(R*1e-3, 0,'g',4);
    return QString("%1 Ohm").arg(R, 0,'g',4);
}
static QString _fmtFreqSP(double f) {
    if (f >= 1e9) return QString("%1 GHz").arg(f/1e9, 0,'f',3);
    if (f >= 1e6) return QString("%1 MHz").arg(f/1e6, 0,'f',3);
    if (f >= 1e3) return QString("%1 kHz").arg(f/1e3, 0,'f',3);
    return QString("%1 Hz").arg(f, 0,'f',0);
}

// Build component+wire lists from elements.
// Elements are stored ZL→Zs; iterate reversed so left=source in schematic.
// Returns: firstNodeX (leftmost main-line x), lastNodeX (rightmost main-line x).
struct SchematicBits {
    QStringList comps, wires;
    int firstNodeX = -1;
    int lastNodeX  = -1;
};

static SchematicBits buildNetworkBits(const QList<rf::MatchElement> &elems, double freq_hz)
{
    const int Y_MAIN  = 200;
    const int Y_SH_C  = 280;
    const int Y_GND   = 310;
    const int X_START = 100;
    const int STEP_LC = 60;
    const int STEP_TL = 80;

    auto physLen_mm = [&](double deg) -> double {
        if (freq_hz < 1.0) return 0.0;
        return (deg / 360.0) * (2.998e8 / freq_hz) * 1000.0;
    };

    SchematicBits sb;
    int cx    = X_START;
    int prevX = -1;
    int L_n = 0, C_n = 0, R_n = 0, T_n = 0;

    // Iterate ZL→Zs reversed to place source (Port1) on the left
    for (int i = static_cast<int>(elems.size()) - 1; i >= 0; --i) {
        const auto &e = elems[i];
        if (!e.enabled) continue;

        const bool isSeries = (e.type == rf::ElemType::SeriesL ||
                               e.type == rf::ElemType::SeriesC ||
                               e.type == rf::ElemType::SeriesR ||
                               e.type == rf::ElemType::TLine);
        const bool isShunt  = (e.type == rf::ElemType::ShuntL  ||
                               e.type == rf::ElemType::ShuntC  ||
                               e.type == rf::ElemType::ShuntR);
        const bool isStub   = (e.type == rf::ElemType::OpenStub ||
                               e.type == rf::ElemType::ShortStub);

        const int step = (e.type == rf::ElemType::TLine ||
                          e.type == rf::ElemType::OpenStub ||
                          e.type == rf::ElemType::ShortStub) ? STEP_TL : STEP_LC;

        // Track leftmost network node (first element encountered)
        if (sb.firstNodeX < 0)
            sb.firstNodeX = isSeries ? (cx - 30) : cx;

        if (isSeries) {
            // Wire from previous main-line endpoint to this component's left port
            if (prevX >= 0 && prevX < cx - 30)
                sb.wires += QString("<%1 %2 %3 %4 \"\" 0 0 0 \"\">")
                    .arg(prevX).arg(Y_MAIN).arg(cx - 30).arg(Y_MAIN);

            switch (e.type) {
                case rf::ElemType::SeriesL:
                    sb.comps += QString("<L L%1 1 %2 %3 -26 10 0 0 \"%4\" 1 \"\" 0>")
                        .arg(++L_n).arg(cx).arg(Y_MAIN).arg(_fmtL(e.value));
                    break;
                case rf::ElemType::SeriesC:
                    sb.comps += QString("<C C%1 1 %2 %3 -26 10 0 0 \"%4\" 1 \"\" 0 \"neutral\" 0>")
                        .arg(++C_n).arg(cx).arg(Y_MAIN).arg(_fmtC(e.value));
                    break;
                case rf::ElemType::SeriesR:
                    sb.comps += QString("<R R%1 1 %2 %3 -26 10 0 0 \"%4\" 1 \"26.85\" 0 \"0.0\" 0 \"0.0\" 0 \"26.85\" 0 \"european\" 0>")
                        .arg(++R_n).arg(cx).arg(Y_MAIN).arg(_fmtR(e.value));
                    break;
                case rf::ElemType::TLine:
                    sb.comps += QString("<TLIN Line%1 1 %2 %3 -26 20 0 0 \"%4\" 1 \"%5 mm\" 1 \"0 dB\" 0 \"26.85\" 0>")
                        .arg(++T_n).arg(cx).arg(Y_MAIN)
                        .arg(_fmtZ(e.Zt)).arg(physLen_mm(e.elec_len_deg), 0,'f',4);
                    break;
                default: break;
            }
            prevX = cx + 30;
            cx   += step;

        } else if (isShunt || isStub) {
            // Extend main line to this shunt junction if there's a gap
            if (prevX >= 0 && prevX < cx)
                sb.wires += QString("<%1 %2 %3 %4 \"\" 0 0 0 \"\">")
                    .arg(prevX).arg(Y_MAIN).arg(cx).arg(Y_MAIN);
            prevX = cx;

            switch (e.type) {
                case rf::ElemType::ShuntL:
                    sb.comps += QString("<L L%1 1 %2 %3 10 17 0 1 \"%4\" 1 \"\" 0>")
                        .arg(++L_n).arg(cx).arg(Y_SH_C).arg(_fmtL(e.value));
                    sb.comps += QString("<GND * 1 %1 %2 0 0 0 0>").arg(cx).arg(Y_GND);
                    break;
                case rf::ElemType::ShuntC:
                    sb.comps += QString("<C C%1 1 %2 %3 10 17 0 1 \"%4\" 1 \"\" 0 \"neutral\" 0>")
                        .arg(++C_n).arg(cx).arg(Y_SH_C).arg(_fmtC(e.value));
                    sb.comps += QString("<GND * 1 %1 %2 0 0 0 0>").arg(cx).arg(Y_GND);
                    break;
                case rf::ElemType::ShuntR:
                    sb.comps += QString("<R R%1 1 %2 %3 10 17 0 1 \"%4\" 1 \"26.85\" 0 \"0.0\" 0 \"0.0\" 0 \"26.85\" 0 \"european\" 0>")
                        .arg(++R_n).arg(cx).arg(Y_SH_C).arg(_fmtR(e.value));
                    sb.comps += QString("<GND * 1 %1 %2 0 0 0 0>").arg(cx).arg(Y_GND);
                    break;
                case rf::ElemType::OpenStub:
                    sb.comps += QString("<TLIN Line%1 1 %2 %3 10 17 0 1 \"%4\" 1 \"%5 mm\" 1 \"0 dB\" 0 \"26.85\" 0>")
                        .arg(++T_n).arg(cx).arg(Y_SH_C)
                        .arg(_fmtZ(e.Zt)).arg(physLen_mm(e.elec_len_deg), 0,'f',4);
                    // port 2 (bottom) floating = open termination
                    break;
                case rf::ElemType::ShortStub:
                    sb.comps += QString("<TLIN Line%1 1 %2 %3 10 17 0 1 \"%4\" 1 \"%5 mm\" 1 \"0 dB\" 0 \"26.85\" 0>")
                        .arg(++T_n).arg(cx).arg(Y_SH_C)
                        .arg(_fmtZ(e.Zt)).arg(physLen_mm(e.elec_len_deg), 0,'f',4);
                    sb.comps += QString("<GND * 1 %1 %2 0 0 0 0>").arg(cx).arg(Y_GND);
                    break;
                default: break;
            }
            // Vertical wire: main line down to shunt top port
            sb.wires += QString("<%1 %2 %3 %4 \"\" 0 0 0 \"\">")
                .arg(cx).arg(Y_MAIN).arg(cx).arg(Y_SH_C - 30);
            cx += STEP_LC;
        }
    }

    // Fallback if network is empty
    if (sb.firstNodeX < 0) sb.firstNodeX = X_START - 30;
    // Empty network: both ports meet at one node.
    sb.lastNodeX = (prevX > 0) ? prevX : sb.firstNodeX;
    return sb;
}

} // anonymous namespace

// ---- Slot: copy network to clipboard --------------------------------

void QucsSmith::slotCopyToClipboard() {
    const auto &elems = m_model.elements();
    if (elems.isEmpty()) {
        m_lblStatus->setText("No elements to copy.");
        QTimer::singleShot(2000, this, [this]{ refreshStatusBar(); });
        return;
    }

    SchematicBits sb = buildNetworkBits(elems, m_model.freq());

    QString out;
    out += "<Qucs Schematic " + hostQucsVersion() + ">\n";
    out += "<Components>\n";
    for (const auto &c : sb.comps) out += "  " + c + "\n";
    out += "</Components>\n";
    out += "<Wires>\n";
    for (const auto &w : sb.wires) out += "  " + w + "\n";
    out += "</Wires>\n";
    out += "<Diagrams>\n</Diagrams>\n";
    out += "<Paintings>\n</Paintings>\n";

    QApplication::clipboard()->setText(out);
    m_lblStatus->setText(
        QString("Copied %1 elements as Qucs schematic.").arg(elems.size()));
    QTimer::singleShot(3000, this, [this]{ refreshStatusBar(); });
}

// ---- Slot: copy full schematic (with ports, SP sim, diagram) --------

void QucsSmith::slotCopyToClipboardFull() {
    const auto &elems = m_model.elements();

    SchematicBits sb = buildNetworkBits(elems, m_model.freq());

    // ---- Sweep parameters -------------------------------------------
    bool sweepOk = m_chkSweep->isChecked()
                   && (m_spFstop->value() > m_spFstart->value());
    double fStart, fStop;
    int    nPts;
    if (sweepOk) {
        fStart = m_spFstart->value() * freqUnitFactor(m_cbSweepUnit);
        fStop  = m_spFstop->value()  * freqUnitFactor(m_cbSweepUnit);
        nPts   = m_spFpts->value();
    } else {
        double f0 = m_model.freq();
        fStart = f0 * 0.5;
        fStop  = f0 * 2.0;
        nPts   = 201;
    }

    const int Y_MAIN = 200;

    // ---- Pac P1 — source side ------------------------------------------
    // rotation=3 (270° CW): RF pin points UP at (p1cx, Y_MAIN), component
    // body hangs 30 units below the main line at (p1cx, Y_MAIN+30).
    // Place 120 units left of the first network node for clear separation.
    const int p1cx = sb.firstNodeX - 120;
    const double zsR = m_model.Zs().real() > 0.1 ? m_model.Zs().real() : 50.0;
    sb.comps += QString("<Pac P1 1 %1 %2 -36 18 0 3 \"1\" 1 \"%3 Ohm\" 1 \"0 dBm\" 0 \"%4\" 0 \"26.85\" 0 \"true\" 0>")
        .arg(p1cx).arg(Y_MAIN + 30)   // centre 30 below main line
        .arg(zsR, 0,'f',1)
        .arg(_fmtFreqSP(m_model.freq()));
    // GND stub: from Pac GND pin (cy+30 = Y_MAIN+60) → GND symbol
    sb.wires += QString("<%1 %2 %3 %4 \"\" 0 0 0 \"\">")
        .arg(p1cx).arg(Y_MAIN + 60).arg(p1cx).arg(Y_MAIN + 50);
    sb.comps += QString("<GND * 1 %1 %2 0 0 0 0>").arg(p1cx).arg(Y_MAIN + 50);
    // Wire: P1 RF pin (p1cx, Y_MAIN) → first network node
    sb.wires += QString("<%1 %2 %3 %4 \"\" 0 0 0 \"\">")
        .arg(p1cx).arg(Y_MAIN).arg(sb.firstNodeX).arg(Y_MAIN);

    // ---- Load reactance ------------------------------------------------
    // A Pac port is purely resistive, so Im(ZL) becomes a series L or C
    // (its value at f0) in front of P2, as in the sweep netlist.
    int loadX = sb.lastNodeX;
    const double xl = m_model.ZL().imag();
    const double w0 = 2.0 * 3.14159265358979323846 * m_model.freq();
    if (std::abs(xl) > 1e-12 && w0 > 0.0) {
        const int cx = loadX + 90;
        sb.wires += QString("<%1 %2 %3 %4 \"\" 0 0 0 \"\">")
            .arg(loadX).arg(Y_MAIN).arg(cx - 30).arg(Y_MAIN);
        if (xl > 0.0)
            sb.comps += QString("<L LZL 1 %1 %2 -26 10 0 0 \"%3\" 1 \"\" 0>")
                .arg(cx).arg(Y_MAIN).arg(_fmtL(xl / w0));
        else
            sb.comps += QString("<C CZL 1 %1 %2 -26 10 0 0 \"%3\" 1 \"\" 0 \"neutral\" 0>")
                .arg(cx).arg(Y_MAIN).arg(_fmtC(-1.0 / (w0 * xl)));
        loadX = cx + 30;
    }

    // ---- Pac P2 — load side --------------------------------------------
    const int p2cx = loadX + 120;
    const double zlR = m_model.ZL().real() > 0.1 ? m_model.ZL().real() : 50.0;
    sb.comps += QString("<Pac P2 1 %1 %2 -36 18 0 3 \"2\" 1 \"%3 Ohm\" 1 \"0 dBm\" 0 \"%4\" 0 \"26.85\" 0 \"true\" 0>")
        .arg(p2cx).arg(Y_MAIN + 30)
        .arg(zlR, 0,'f',1)
        .arg(_fmtFreqSP(m_model.freq()));
    // GND stub for P2
    sb.wires += QString("<%1 %2 %3 %4 \"\" 0 0 0 \"\">")
        .arg(p2cx).arg(Y_MAIN + 60).arg(p2cx).arg(Y_MAIN + 50);
    sb.comps += QString("<GND * 1 %1 %2 0 0 0 0>").arg(p2cx).arg(Y_MAIN + 50);
    // Wire: last network node → P2 RF pin (p2cx, Y_MAIN)
    sb.wires += QString("<%1 %2 %3 %4 \"\" 0 0 0 \"\">")
        .arg(loadX).arg(Y_MAIN).arg(p2cx).arg(Y_MAIN);

    // ---- .SP simulation component -----------------------------------
    // Model is ".SP" (dot prefix).  Properties: Type Start Stop Points Noise
    // NoiseIP NoiseOP saveCVs saveAll MixedMode  (10 params, sp_sim.cpp)
    const int spx = (p1cx + p2cx) / 2;
    const int spy = Y_MAIN + 120;
    sb.comps += QString(
        "<.SP SP1 1 %1 %2 -26 13 0 0"
        " \"lin\" 1 \"%3\" 1 \"%4\" 1 \"%5\" 1"
        " \"no\" 0 \"1\" 0 \"2\" 0 \"no\" 0 \"no\" 0 \"no\" 0>")
        .arg(spx).arg(spy)
        .arg(_fmtFreqSP(fStart))
        .arg(_fmtFreqSP(fStop))
        .arg(nPts);

    // ---- dB equations for the plot ----------------------------------
    const bool qucsator = hostUsesQucsator();
    sb.comps += (qucsator
        ? QString("<Eqn Eqn1 1 %1 %2 -28 15 0 0 \"dBS11=dB(S[1,1])\" 1"
                  " \"dBS21=dB(S[2,1])\" 1 \"yes\" 0>")
        : QString("<NutmegEq NutmegEq1 1 %1 %2 -30 18 0 0 \"sp\" 1"
                  " \"dbS11=db(S_1_1)\" 1 \"dbS21=db(S_2_1)\" 1>"))
        .arg(spx + 200).arg(spy);

    // ---- Assemble schematic text ------------------------------------
    // Clipboard paste parser (pasteFromClipboard in schematic_file.cpp) only
    // accepts: <Components>, <Wires>, <Diagrams>, <Paintings>.
    // Any other block (<Properties>, <Symbol>, etc.) causes "Unknown field!" error.
    QString out;
    out += "<Qucs Schematic " + hostQucsVersion() + ">\n";
    out += "<Components>\n";
    for (const auto &c : sb.comps) out += "  " + c + "\n";
    out += "</Components>\n";
    out += "<Wires>\n";
    for (const auto &w : sb.wires) out += "  " + w + "\n";
    out += "</Wires>\n";

    // ---- Rect diagram: S11 and S21 in dB ----------------------------
    // Format exactly matches Diagram::save() in diagram.cpp:
    // <Rect cx cy w h flags color style xyzlog xAuto xMin xStep xMax
    //       yAuto yMin yStep yMax zAuto zMin zStep zMax
    //       rotX rotY rotZ engNot yUnits zUnits "xLabel" "yLabel" "zLabel">
    //   \t<"varname" color thick precision numMode style yAxisNo>
    //   </Rect>
    const int diagx = spx;
    const int diagy = spy + 460;   // clear of the SP block text
    out += "<Diagrams>\n";
    out += QString("  <Rect %1 %2 400 300 1 #c0c0c0 1 00 1 0 0.5 1 1 -50 10 5 1 -1 1 1 315 0 225 0 0 0 \"\" \"\" \"\">\n")
        .arg(diagx).arg(diagy);
    // Graph names must match dataset variables exactly (see equations above)
    out += QString("\t<\"%1\" #0000ff 0 3 0 0 0>\n")
        .arg(qucsator ? "dBS11" : "ngspice/ac.dbs11");
    out += QString("\t<\"%1\" #ff0000 0 3 0 0 0>\n")
        .arg(qucsator ? "dBS21" : "ngspice/ac.dbs21");
    out += "  </Rect>\n";
    out += "</Diagrams>\n";
    out += "<Paintings>\n</Paintings>\n";

    QApplication::clipboard()->setText(out);
    m_lblStatus->setText("Copied! Open Qucs-S → File > New Schematic → Ctrl+V to paste (use a FRESH schematic for correct port numbering).");
    QTimer::singleShot(5000, this, [this]{ refreshStatusBar(); });
}

// ---- File slots -----------------------------------------------------

void QucsSmith::slotNew() {
    if (m_modified) {
        auto btn = QMessageBox::question(this, "New project",
            "Discard unsaved changes?",
            QMessageBox::Yes | QMessageBox::No);
        if (btn != QMessageBox::Yes) return;
    }
    m_model = rf::NetworkModel();
    m_filePath.clear();
    m_modified = false;
    m_spZ0->setValue(50);
    m_spZsR->setValue(50); m_spZsX->setValue(0);
    m_spZLR->setValue(20); m_spZLX->setValue(-15);
    m_spFreq->setValue(2); m_cbFreqUnit->setCurrentIndex(3);
    refreshNetworkTable();
    recompute();
}

void QucsSmith::slotOpen() {
    QString path = QFileDialog::getOpenFileName(this, "Open project",
        QString(), "Qucs Smith project (*.qsmith);;JSON (*.json);;All files (*)");
    if (path.isEmpty()) return;
    rf::NetworkModel tmp;
    QString err = ProjectIO::loadJson(tmp, path);
    if (!err.isEmpty()) { QMessageBox::critical(this, "Open failed", err); return; }
    m_model    = tmp;
    m_filePath = path;
    m_modified = false;
    // Sync UI from model
    m_spZ0->setValue(m_model.Z0());
    m_spZLR->setValue(m_model.ZL().real());
    m_spZLX->setValue(m_model.ZL().imag());
    m_spZsR->setValue(m_model.Zs().real());
    m_spZsX->setValue(m_model.Zs().imag());
    // Frequency — express in GHz
    m_cbFreqUnit->setCurrentIndex(3);
    m_spFreq->setValue(m_model.freq() / 1e9);
    refreshNetworkTable();
    recompute();
}

void QucsSmith::slotSave() {
    if (m_filePath.isEmpty()) { slotSaveAs(); return; }
    QString err = ProjectIO::saveJson(m_model, m_filePath);
    if (!err.isEmpty()) { QMessageBox::critical(this, "Save failed", err); return; }
    m_modified = false;
    updateWindowTitle();
}

void QucsSmith::slotSaveAs() {
    QString path = QFileDialog::getSaveFileName(this, "Save project",
        m_filePath.isEmpty() ? "untitled.qsmith" : m_filePath,
        "Qucs Smith project (*.qsmith);;JSON (*.json);;All files (*)");
    if (path.isEmpty()) return;
    m_filePath = path;
    slotSave();
}

void QucsSmith::slotExportReport() {
    QString path = QFileDialog::getSaveFileName(this, "Export Report",
        "report.md", "Markdown (*.md);;All files (*)");
    if (path.isEmpty()) return;
    QString err = ProjectIO::exportMarkdown(m_model, path);
    if (!err.isEmpty()) QMessageBox::critical(this, "Export failed", err);
    else QMessageBox::information(this, "Report exported",
        QString("Report saved to:\n%1").arg(path));
}

void QucsSmith::slotAbout() {
    QMessageBox::about(this, "About Qucs-Smith",
        "<b>Qucs-Smith</b> — RF Impedance Matching Tool<br><br>"
        "Companion tool for Qucs-S.<br>"
        "Interactive Smith chart with lumped-element and "
        "distributed-element matching network synthesis.<br><br>"
        "Licensed under the GNU GPL v2.");
}
