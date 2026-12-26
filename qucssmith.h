/*
 * qucssmith.h — Main window for the Qucs-Smith impedance matching tool.
 */
#pragma once

#include "network_model.h"
#include "matching_algorithms.h"

#include <QMainWindow>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QFormLayout>
#include <QTableWidget>
#include <QPushButton>
#include <QGroupBox>
#include <QSplitter>
#include <QTabWidget>
#include <QSpinBox>
#include <QTimer>

class SmithChartWidget;
class ResponsePlotWidget;

// ---- Settings (minimal, consistent with other qucs-s tools) ---------
struct tQucsSettings {
    int     x = 0, y = 0;
    QFont   font;
    QString LangDir;
    QString Language;
};
extern struct tQucsSettings QucsSettings;

// ---- Main window ----------------------------------------------------

class QucsSmith : public QMainWindow {
    Q_OBJECT
public:
    explicit QucsSmith(QWidget *parent = nullptr);
    ~QucsSmith() override = default;

private slots:
    // Input changes
    void slotInputChanged();
    void slotSweepToggled(bool);

    // Element palette
    void slotAddSeriesL();
    void slotAddSeriesC();
    void slotAddShuntL();
    void slotAddShuntC();
    void slotAddTLine();
    void slotAddOpenStub();
    void slotAddShortStub();
    void slotAddSeriesS2P();
    void slotAddShuntS2P();
    void slotBrowseS2PFile();
    void slotDeleteSelected();
    void slotMoveUp();
    void slotMoveDown();

    // Network table
    void slotNetworkSelectionChanged();
    void slotNetworkItemChanged(QTableWidgetItem *item);

    // Overlays
    void slotVswrToggled(bool);
    void slotQToggled(bool);

    // Auto match
    void slotGenerateSolutions();
    void slotSolutionSelected(int row, int col);
    void slotApplySolution();

    // File
    void slotNew();
    void slotOpen();
    void slotSave();
    void slotSaveAs();
    void slotExportReport();
    void slotAbout();

    // Status
    void slotHoverImpedance(rf::Cplx Z);

    // Draggable dot feedback
    void slotDotDragged(int elemIdx, rf::Cplx newEndZ);

    // Clipboard
    void slotCopyToClipboard();
    void slotCopyToClipboardFull();

    // Reset
    void slotResetNetwork();

private:
    // ---- Core model --------------------------------------------------
    rf::NetworkModel m_model;
    QString          m_filePath;
    bool             m_modified = false;

    // ---- UI building -------------------------------------------------
    QWidget        *buildLeftPanel();
    QWidget        *buildRightPanel();
    QWidget        *buildNetworkTab();
    QWidget        *buildAutoMatchTab();
    QWidget        *buildExportTab();
    void            buildMenuBar();
    void            buildStatusBar();

    // ---- Recompute & refresh -----------------------------------------
    void recompute();
    void refreshNetworkTable();
    void refreshStatusBar();
    void updateWindowTitle();
    void updateResponsePlot(); // sweep + setSweepData, no full recompute

    QTimer *m_sweepTimer = nullptr;   // kept for legacy; recompute() drives updates directly
    bool    m_recomputeActive = false; // re-entrancy guard for recompute()

    // ---- Left panel widgets ------------------------------------------
    QDoubleSpinBox *m_spZ0;
    QDoubleSpinBox *m_spZsR, *m_spZsX;
    QDoubleSpinBox *m_spZLR, *m_spZLX;
    QDoubleSpinBox *m_spFreq;
    QComboBox      *m_cbFreqUnit;
    QCheckBox      *m_chkSweep;
    QDoubleSpinBox *m_spFstart, *m_spFstop;
    QSpinBox       *m_spFpts;
    QComboBox      *m_cbSweepUnit;
    QCheckBox      *m_chkVswr, *m_chkQ;
    QDoubleSpinBox *m_spVswrVal;
    QDoubleSpinBox *m_spQVal;
    QComboBox      *m_cbGridMode;

    // ---- Chart and plots ---------------------------------------------
    SmithChartWidget    *m_smithChart;
    ResponsePlotWidget  *m_responsePlot;

    // ---- Network table -----------------------------------------------
    QTableWidget *m_networkTable;
    bool          m_tableUpdating = false;

    // ---- Right panel — element property editor -----------------------
    QGroupBox      *m_propGroup;
    QFormLayout    *m_propForm = nullptr;
    QLabel         *m_propTypeLabel;
    QWidget        *m_propValueWidget = nullptr;  // container for value row
    QDoubleSpinBox *m_propValue;
    QLabel         *m_propValueUnit;
    QDoubleSpinBox *m_propZt;
    QDoubleSpinBox *m_propElLen;
    QCheckBox      *m_propEnabled;
    QWidget        *m_propFileWidget = nullptr;   // container for S2P file row
    QLineEdit      *m_propFilePath = nullptr;
    QPushButton    *m_propBrowseBtn = nullptr;
    int             m_selectedRow = -1;
    bool            m_propUpdating = false;

    // ---- Auto match --------------------------------------------------
    QTableWidget             *m_solutionTable;
    QList<rf::MatchSolution>  m_solutions;
    int                       m_selectedSolution = -1;

    // ---- Status bar labels -------------------------------------------
    QLabel *m_lblStatus;

    // ---- Helpers -----------------------------------------------------
    double designFreqHz() const;
    double freqUnitFactor(QComboBox *cb) const;
    void   addElement(rf::ElemType type);
    void   applyPropertyEditorToRow(int row);
    void   populatePropertyEditor(int row);
    std::vector<rf::SweepPoint> sweepWithQucsator(double fs, double fe, int n);
};
