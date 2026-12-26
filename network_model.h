/*
 * network_model.h — Matching network element chain and its computation.
 */

#pragma once
#include "rf_core.h"
#include <QString>
#include <QList>
#include <QMap>
#include <QJsonObject>
#include <QJsonArray>

namespace rf {

// ---- Element types --------------------------------------------------

enum class ElemType {
    SeriesL,
    SeriesC,
    SeriesR,
    ShuntL,
    ShuntC,
    ShuntR,
    TLine,       // series transmission-line section
    OpenStub,    // shunt open stub
    ShortStub,   // shunt short stub
    SeriesS2P,   // series 2-port from .s2p file (ABCD cascade)
    ShuntS2P     // shunt 2-port from .s2p file (port 2 terminated in ref Z0)
};

QString elemTypeName(ElemType t);
ElemType elemTypeFromName(const QString &s);

// ---- S2P / Touchstone file data -------------------------------------

struct S2PPoint {
    double freq_Hz = 0.0;
    Cplx S11{}, S21{}, S12{}, S22{};
};

struct S2PData {
    double ref_Z0 = 50.0;
    std::vector<S2PPoint> points;
    bool    valid    = false;
    QString errorMsg;
};

/// Parse a Touchstone .s2p file (RI / MA / DB formats, Hz/kHz/MHz/GHz).
/// Returns S2PData::valid = false on any error.
S2PData parseS2P(const QString &filepath);

// ---- Single matching element ----------------------------------------

struct MatchElement {
    ElemType type   = ElemType::SeriesL;
    double   value  = 1e-9;  // L in H, C in F, R in Ohm
    double   Zt     = 50.0;  // characteristic impedance for TL/stub (Ohm)
    double   elec_len_deg = 45.0; // electrical length @ design freq (deg)
    bool     enabled = true;
    int      id      = 0;    // unique within model
    QString  filepath;       // path to .s2p file (SeriesS2P / ShuntS2P only)

    QString  unitLabel() const; // e.g. "nH", "pF", "Ω", "°"
    double   displayValue() const; // value in display units
    QString  typeLabel() const;

    QJsonObject toJson() const;
    static MatchElement fromJson(const QJsonObject &o);
};

// ---- Network model --------------------------------------------------

class NetworkModel {
public:
    NetworkModel() = default;

    void setZ0(double z0)             { m_Z0 = z0; }
    void setFreq(double f)            { m_freq = f; }
    void setZs(Cplx zs)              { m_Zs = zs; }
    void setZL(Cplx zl)              { m_ZL = zl; }

    double Z0()   const { return m_Z0; }
    double freq() const { return m_freq; }
    Cplx   Zs()   const { return m_Zs; }
    Cplx   ZL()   const { return m_ZL; }

    const QList<MatchElement> &elements() const { return m_elems; }

    void addElement(const MatchElement &e);
    void removeElement(int index);
    void replaceElement(int index, const MatchElement &e);
    void moveElement(int from, int to);
    void clear();

    // ---- Computation ------------------------------------------------

    /// Compute impedances at each step in the chain at given frequency.
    /// Returns one Cplx per element boundary (index 0 = after ZL, last = Zin).
    std::vector<Cplx> computeSteps(double freq_Hz) const;

    /// Final input impedance at design frequency
    Cplx computeZin(double freq_Hz) const;

    /// Full sweep
    std::vector<SweepPoint> sweep(double f_start, double f_stop, int n) const;

    // ---- Serialization ----------------------------------------------

    QJsonObject toJson() const;
    void        fromJson(const QJsonObject &o);

    /// Invalidate cached S2P data for a given file path.
    void invalidateS2PCache(const QString &fp) { m_s2pCache.remove(fp); }

    /// Load (or return cached) S2P data for the given path.
    const S2PData &getS2PData(const QString &fp) const;

private:
    double m_Z0   = 50.0;
    double m_freq = 2e9;
    Cplx   m_Zs   = Cplx(50.0, 0.0);
    Cplx   m_ZL   = Cplx(20.0, -15.0);

    QList<MatchElement> m_elems;
    int m_nextId = 1;

    mutable QMap<QString, S2PData> m_s2pCache;

    Cplx applyElem(Cplx Z_cur, const MatchElement &e, double freq_Hz) const;
};

} // namespace rf
