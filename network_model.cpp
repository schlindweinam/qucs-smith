/*
 * network_model.cpp
 */
#include "network_model.h"
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QRegularExpression>
#include <QJsonDocument>
#include <QString>
#include <algorithm>
#include <cmath>

namespace rf {

// ---- Helpers --------------------------------------------------------

QString elemTypeName(ElemType t) {
    switch (t) {
        case ElemType::SeriesL:    return "SeriesL";
        case ElemType::SeriesC:    return "SeriesC";
        case ElemType::SeriesR:    return "SeriesR";
        case ElemType::ShuntL:     return "ShuntL";
        case ElemType::ShuntC:     return "ShuntC";
        case ElemType::ShuntR:     return "ShuntR";
        case ElemType::TLine:      return "TLine";
        case ElemType::OpenStub:   return "OpenStub";
        case ElemType::ShortStub:  return "ShortStub";
        case ElemType::SeriesS2P:  return "SeriesS2P";
        case ElemType::ShuntS2P:   return "ShuntS2P";
    }
    return "SeriesL";
}

ElemType elemTypeFromName(const QString &s) {
    if (s == "SeriesC")   return ElemType::SeriesC;
    if (s == "SeriesR")   return ElemType::SeriesR;
    if (s == "ShuntL")    return ElemType::ShuntL;
    if (s == "ShuntC")    return ElemType::ShuntC;
    if (s == "ShuntR")    return ElemType::ShuntR;
    if (s == "TLine")     return ElemType::TLine;
    if (s == "OpenStub")  return ElemType::OpenStub;
    if (s == "ShortStub") return ElemType::ShortStub;
    if (s == "SeriesS2P") return ElemType::SeriesS2P;
    if (s == "ShuntS2P")  return ElemType::ShuntS2P;
    return ElemType::SeriesL;
}

// ---- MatchElement ---------------------------------------------------

QString MatchElement::typeLabel() const {
    switch (type) {
        case ElemType::SeriesL:    return "Series L";
        case ElemType::SeriesC:    return "Series C";
        case ElemType::SeriesR:    return "Series R";
        case ElemType::ShuntL:     return "Shunt L";
        case ElemType::ShuntC:     return "Shunt C";
        case ElemType::ShuntR:     return "Shunt R";
        case ElemType::TLine:      return "T-Line";
        case ElemType::OpenStub:   return "Open Stub";
        case ElemType::ShortStub:  return "Short Stub";
        case ElemType::SeriesS2P:  return "Series S2P";
        case ElemType::ShuntS2P:   return "Shunt S2P";
    }
    return "";
}

QString MatchElement::unitLabel() const {
    switch (type) {
        case ElemType::SeriesL:
        case ElemType::ShuntL:    return "nH";
        case ElemType::SeriesC:
        case ElemType::ShuntC:    return "pF";
        case ElemType::SeriesR:
        case ElemType::ShuntR:    return "Ω";
        case ElemType::TLine:
        case ElemType::OpenStub:
        case ElemType::ShortStub: return "°";  // electrical length
        case ElemType::SeriesS2P:
        case ElemType::ShuntS2P:  return "";
    }
    return "";
}

double MatchElement::displayValue() const {
    switch (type) {
        case ElemType::SeriesL:
        case ElemType::ShuntL:   return value * 1e9;   // H → nH
        case ElemType::SeriesC:
        case ElemType::ShuntC:   return value * 1e12;  // F → pF
        case ElemType::SeriesS2P:
        case ElemType::ShuntS2P: return 0.0;
        default:                 return value;
    }
}

QJsonObject MatchElement::toJson() const {
    QJsonObject o;
    o["type"]     = elemTypeName(type);
    o["value"]    = value;
    o["Zt"]       = Zt;
    o["elec_len"] = elec_len_deg;
    o["enabled"]  = enabled;
    o["id"]       = id;
    if (!filepath.isEmpty())
        o["filepath"] = filepath;
    return o;
}

MatchElement MatchElement::fromJson(const QJsonObject &o) {
    MatchElement e;
    e.type        = elemTypeFromName(o["type"].toString());
    e.value       = o["value"].toDouble(1e-9);
    e.Zt          = o["Zt"].toDouble(50.0);
    e.elec_len_deg = o["elec_len"].toDouble(45.0);
    e.enabled     = o["enabled"].toBool(true);
    e.id          = o["id"].toInt(0);
    e.filepath    = o["filepath"].toString();
    return e;
}

// ---- S2P / Touchstone parser ----------------------------------------

S2PData parseS2P(const QString &filepath) {
    S2PData data;
    QFile file(filepath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        data.errorMsg = "Cannot open: " + filepath;
        return data;
    }

    QTextStream in(&file);

    // Option line defaults
    double freqScale = 1e9;  // default: GHz
    enum class Fmt { RI, MA, DB } fmt = Fmt::RI;
    data.ref_Z0 = 50.0;

    static const QRegularExpression wsRe("\\s+");

    while (!in.atEnd()) {
        QString line = in.readLine().trimmed();

        // Strip inline comment
        int excl = line.indexOf('!');
        if (excl == 0) continue;           // full-line comment
        if (excl > 0)  line = line.left(excl).trimmed();
        if (line.isEmpty()) continue;

        // Option line: # [unit] S [RI|MA|DB] R [Z0]
        if (line.startsWith('#')) {
            QStringList toks = line.split(wsRe, Qt::SkipEmptyParts);
            for (int i = 1; i < toks.size(); ++i) {
                QString t = toks[i].toUpper();
                if      (t == "HZ")  freqScale = 1.0;
                else if (t == "KHZ") freqScale = 1e3;
                else if (t == "MHZ") freqScale = 1e6;
                else if (t == "GHZ") freqScale = 1e9;
                else if (t == "RI")  fmt = Fmt::RI;
                else if (t == "MA")  fmt = Fmt::MA;
                else if (t == "DB")  fmt = Fmt::DB;
                else if (t == "R" && i + 1 < toks.size()) {
                    data.ref_Z0 = toks[++i].toDouble();
                }
                // Ignore "S", "2", port count, etc.
            }
            continue;
        }

        // Data line: freq S11re S11im S21re S21im S12re S12im S22re S22im
        QStringList vals = line.split(wsRe, Qt::SkipEmptyParts);
        if (vals.size() < 9) continue;

        double freq = vals[0].toDouble() * freqScale;

        auto parseVal = [&](int idx) -> Cplx {
            double a = vals[idx].toDouble();
            double b = vals[idx + 1].toDouble();
            switch (fmt) {
                case Fmt::RI: return Cplx(a, b);
                case Fmt::MA: {
                    double ang = b * PI / 180.0;
                    return Cplx(a * std::cos(ang), a * std::sin(ang));
                }
                case Fmt::DB: {
                    double mag = std::pow(10.0, a / 20.0);
                    double ang = b * PI / 180.0;
                    return Cplx(mag * std::cos(ang), mag * std::sin(ang));
                }
            }
            return Cplx(0, 0);
        };

        S2PPoint pt;
        pt.freq_Hz = freq;
        pt.S11 = parseVal(1);
        pt.S21 = parseVal(3);
        pt.S12 = parseVal(5);
        pt.S22 = parseVal(7);
        data.points.push_back(pt);
    }

    if (data.points.empty()) {
        data.errorMsg = "No valid data points in file";
        return data;
    }

    // Sort ascending by frequency
    std::sort(data.points.begin(), data.points.end(),
              [](const S2PPoint &a, const S2PPoint &b) {
                  return a.freq_Hz < b.freq_Hz;
              });

    data.valid = true;
    return data;
}

// ---- S2P interpolation (file-scope helper) --------------------------

static S2PPoint interpolateS2P(const S2PData &d, double freq_Hz) {
    const auto &pts = d.points;
    if (pts.empty()) return {};
    if (freq_Hz <= pts.front().freq_Hz) return pts.front();
    if (freq_Hz >= pts.back().freq_Hz)  return pts.back();

    // Binary search for bracketing interval
    std::size_t lo = 0, hi = pts.size() - 1;
    while (hi - lo > 1) {
        std::size_t mid = (lo + hi) / 2;
        if (pts[mid].freq_Hz <= freq_Hz) lo = mid;
        else                             hi = mid;
    }

    double t = (freq_Hz - pts[lo].freq_Hz) / (pts[hi].freq_Hz - pts[lo].freq_Hz);
    S2PPoint r;
    r.freq_Hz = freq_Hz;
    r.S11 = pts[lo].S11 + t * (pts[hi].S11 - pts[lo].S11);
    r.S21 = pts[lo].S21 + t * (pts[hi].S21 - pts[lo].S21);
    r.S12 = pts[lo].S12 + t * (pts[hi].S12 - pts[lo].S12);
    r.S22 = pts[lo].S22 + t * (pts[hi].S22 - pts[lo].S22);
    return r;
}

// ---- NetworkModel ---------------------------------------------------

void NetworkModel::addElement(const MatchElement &e) {
    MatchElement ne = e;
    ne.id = m_nextId++;
    m_elems.append(ne);
}

void NetworkModel::removeElement(int index) {
    if (index >= 0 && index < m_elems.size())
        m_elems.removeAt(index);
}

void NetworkModel::replaceElement(int index, const MatchElement &e) {
    if (index >= 0 && index < m_elems.size()) {
        MatchElement ne = e;
        ne.id = m_elems[index].id; // preserve id
        m_elems[index] = ne;
    }
}

void NetworkModel::moveElement(int from, int to) {
    if (from < 0 || from >= m_elems.size()) return;
    if (to   < 0 || to   >= m_elems.size()) return;
    m_elems.move(from, to);
}

void NetworkModel::clear() {
    m_elems.clear();
}

const S2PData &NetworkModel::getS2PData(const QString &fp) const {
    auto it = m_s2pCache.find(fp);
    if (it == m_s2pCache.end()) {
        m_s2pCache[fp] = parseS2P(fp);
    }
    return m_s2pCache[fp];
}

Cplx NetworkModel::applyElem(Cplx Z_cur, const MatchElement &e, double freq_Hz) const {
    if (!e.enabled) return Z_cur;

    switch (e.type) {
        case ElemType::SeriesL:
            return apply_series(Z_cur, z_inductor(e.value, freq_Hz));
        case ElemType::SeriesC:
            return apply_series(Z_cur, z_capacitor(e.value, freq_Hz));
        case ElemType::SeriesR:
            return apply_series(Z_cur, z_resistor(e.value));
        case ElemType::ShuntL:
            return apply_shunt(Z_cur, z_inductor(e.value, freq_Hz));
        case ElemType::ShuntC:
            return apply_shunt(Z_cur, z_capacitor(e.value, freq_Hz));
        case ElemType::ShuntR:
            return apply_shunt(Z_cur, z_resistor(e.value));
        case ElemType::TLine:
            return apply_tline(Z_cur, e.Zt, e.elec_len_deg, freq_Hz, m_freq);
        case ElemType::OpenStub:
            return apply_shunt(Z_cur, z_open_stub(e.Zt, e.elec_len_deg, freq_Hz, m_freq));
        case ElemType::ShortStub:
            return apply_shunt(Z_cur, z_short_stub(e.Zt, e.elec_len_deg, freq_Hz, m_freq));

        case ElemType::SeriesS2P: {
            // Series 2-port: cascade via ABCD matrix  Zin = (A*ZL + B) / (C*ZL + D)
            // S → ABCD conversion (equal reference impedances Z0_ref, Pozar Table 4.2):
            //   det_S = S11*S22 - S12*S21
            //   A = (1 + S11 - S22 - det_S) / (2*S21)
            //   B = Z0r * (1 + S11 + S22 + det_S) / (2*S21)
            //   C = (1 - S11 - S22 + det_S) / (2*Z0r*S21)
            //   D = (1 - S11 + S22 - det_S) / (2*S21)
            if (e.filepath.isEmpty()) return Z_cur;
            const S2PData &sd = getS2PData(e.filepath);
            if (!sd.valid) return Z_cur;  // passthrough if file unloaded

            S2PPoint s   = interpolateS2P(sd, freq_Hz);
            Cplx det     = s.S11 * s.S22 - s.S12 * s.S21;
            Cplx two_s21 = 2.0 * s.S21;
            if (std::abs(two_s21) < 1e-30) return Z_cur;

            double Z0r = sd.ref_Z0;
            Cplx A = (1.0 + s.S11 - s.S22 - det) / two_s21;
            Cplx B = Z0r  * (1.0 + s.S11 + s.S22 + det) / two_s21;
            Cplx C = (1.0 - s.S11 - s.S22 + det) / (two_s21 * Z0r);
            Cplx D = (1.0 - s.S11 + s.S22 - det) / two_s21;

            Cplx denom = C * Z_cur + D;
            if (std::abs(denom) < 1e-30) return Cplx(1e30, 0);
            return (A * Z_cur + B) / denom;
        }

        case ElemType::ShuntS2P: {
            // Shunt 2-port: port 2 terminated in ref_Z0 → input Z = Z0*(1+S11)/(1-S11)
            if (e.filepath.isEmpty()) return Z_cur;
            const S2PData &sd = getS2PData(e.filepath);
            if (!sd.valid) return Z_cur;

            S2PPoint s    = interpolateS2P(sd, freq_Hz);
            Cplx denom    = 1.0 - s.S11;
            if (std::abs(denom) < 1e-30) return Z_cur;
            Cplx Z_shunt  = sd.ref_Z0 * (1.0 + s.S11) / denom;
            return apply_shunt(Z_cur, Z_shunt);
        }
    }
    return Z_cur;
}

std::vector<Cplx> NetworkModel::computeSteps(double freq_Hz) const {
    std::vector<Cplx> steps;
    steps.reserve(m_elems.size() + 1);

    Cplx Z = m_ZL;
    steps.push_back(Z); // starting point (load)

    for (const auto &e : m_elems) {
        Z = applyElem(Z, e, freq_Hz);
        steps.push_back(Z);
    }
    return steps;
}

Cplx NetworkModel::computeZin(double freq_Hz) const {
    auto steps = computeSteps(freq_Hz);
    return steps.empty() ? m_ZL : steps.back();
}

std::vector<SweepPoint> NetworkModel::sweep(double f_start, double f_stop, int n) const {
    std::vector<SweepPoint> result;
    if (n < 2) n = 2;
    result.reserve(n);

    for (int i = 0; i < n; ++i) {
        double f = f_start + (f_stop - f_start) * i / (n - 1);
        Cplx Z_in = computeZin(f);
        Cplx z_norm = normalize(Z_in, m_Z0);
        Cplx gam = reflect(z_norm);

        SweepPoint sp;
        sp.freq_Hz  = f;
        sp.Z_in     = Z_in;
        sp.gamma    = gam;
        sp.rl_dB    = return_loss_db(gam);
        sp.vswr_val = vswr(gam);
        result.push_back(sp);
    }
    return result;
}

// ---- JSON -----------------------------------------------------------

QJsonObject NetworkModel::toJson() const {
    QJsonObject o;
    o["z0"]     = m_Z0;
    o["freq"]   = m_freq;
    o["zs_re"]  = m_Zs.real();
    o["zs_im"]  = m_Zs.imag();
    o["zl_re"]  = m_ZL.real();
    o["zl_im"]  = m_ZL.imag();

    QJsonArray arr;
    for (const auto &e : m_elems)
        arr.append(e.toJson());
    o["elements"] = arr;
    return o;
}

void NetworkModel::fromJson(const QJsonObject &o) {
    m_Z0   = o["z0"].toDouble(50.0);
    m_freq = o["freq"].toDouble(2e9);
    m_Zs   = Cplx(o["zs_re"].toDouble(50.0), o["zs_im"].toDouble(0.0));
    m_ZL   = Cplx(o["zl_re"].toDouble(20.0),  o["zl_im"].toDouble(-15.0));

    m_elems.clear();
    m_nextId = 1;
    QJsonArray arr = o["elements"].toArray();
    for (const auto &v : arr) {
        MatchElement e = MatchElement::fromJson(v.toObject());
        e.id = m_nextId++;
        m_elems.append(e);
    }
}

} // namespace rf
