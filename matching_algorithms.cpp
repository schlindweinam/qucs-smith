/*
 * matching_algorithms.cpp — Automatic matching synthesis.
 *
 * L-match theory — four topologies, all algebraically derived:
 *
 * HP-A (R_tgt > RL): series element on load side, shunt element on source side.
 *   X_s = ±sqrt(RL*(R_tgt-RL)) - XL        (always real — no discriminant)
 *   B_p = (XL + X_s) / (RL * R_tgt)
 *   B>0 → Shunt-C (capacitive), B<0 → Shunt-L (inductive)
 *
 * LP-A (R_tgt > RL): shunt element on load side, series element on source side.
 *   Requires |ZL|² ≥ RL*R_tgt; computed numerically via apply_shunt.
 *
 * HP-B (RL > R_tgt): shunt element on load side, series element on source side.
 *   B_p = ±sqrt(RL/R_tgt - 1) / RL ; then cancel residual X numerically.
 *
 * Resonance (RL ≈ R_tgt ±30%): single element to cancel load reactance — not exported.
 *
 * Pi-match: two back-to-back L-sections; Rint = R_high/(1+Q²) — not exported (unreliable for complex ZL).
 *
 * Reference: Pozar, "Microwave Engineering", 4th ed., §5.1.
 */
#include "matching_algorithms.h"
#include <cmath>
#include <functional>

namespace rf {

using std::sqrt;
using std::abs;

// ---- Helpers --------------------------------------------------------

static double estimateBW(const NetworkModel &net, double threshold_dB) {
    double f0 = net.freq();
    // Sweep ±50% around f0
    auto pts = net.sweep(f0 * 0.5, f0 * 1.5, 201);
    double bw = 0.0;
    for (size_t i = 1; i < pts.size(); ++i) {
        if (pts[i].rl_dB >= threshold_dB && pts[i-1].rl_dB >= threshold_dB)
            bw += pts[i].freq_Hz - pts[i-1].freq_Hz;
    }
    return bw;
}

static MatchSolution makeSolution(const QString &name, const QString &desc,
                                   const NetworkModel &base,
                                   const QList<MatchElement> &elems) {
    MatchSolution sol;
    sol.name        = name;
    sol.description = desc;
    sol.network     = base;
    sol.network.clear();
    for (const auto &e : elems)
        sol.network.addElement(e);

    Cplx Z_in  = sol.network.computeZin(sol.network.freq());
    Cplx z_n   = normalize(Z_in, sol.network.Z0());
    Cplx gamma = reflect(z_n);
    sol.rl_dB   = return_loss_db(gamma);
    sol.vswr_val = vswr(gamma);
    sol.valid    = (sol.rl_dB >= 0.0);

    if (sol.valid)
        sol.bandwidth_hz = estimateBW(sol.network, 10.0);

    return sol;
}

// ---- L-match --------------------------------------------------------
//
// Conventions:
//   R_tgt = effective source/reference resistance (Zs.real() if set, else Z0)
//   Elements run load → source in elems list
//   Susceptance sign: B > 0 → capacitive (ShuntC), B < 0 → inductive (ShuntL)

static MatchElement makeShuntFromB(double B, double omega)
{
    MatchElement e;
    if (B > 1e-30)  { e.type = ElemType::ShuntC; e.value = B / omega; }
    else            { e.type = ElemType::ShuntL; e.value = -1.0 / (omega * B); }
    return e;
}

static MatchElement makeSeriesFromX(double X, double omega)
{
    MatchElement e;
    if (X > 1e-30)  { e.type = ElemType::SeriesL; e.value = X / omega; }
    else            { e.type = ElemType::SeriesC; e.value = -1.0 / (omega * X); }
    return e;
}

QList<MatchSolution> MatchingAlgorithms::lmatch(const NetworkModel &base,
                                                  double user_Q)
{
    QList<MatchSolution> results;

    const double Z0    = base.Z0();
    const double f0    = base.freq();
    const Cplx   ZL    = base.ZL();
    const double RL    = ZL.real();
    const double XL    = ZL.imag();
    const double omega = 2.0 * PI * f0;

    if (RL <= 0.0) return results;

    // R_tgt: use Zs.real() when it differs from Z0 (MPT matching)
    const Cplx   Zs    = base.Zs();
    const double R_tgt = (Zs.real() > 1.0) ? Zs.real() : Z0;
    const double X_src = Zs.imag();  // source reactance to cancel on source side

    // Helper: prepend a series element to cancel source reactance (if non-zero)
    auto cancelSourceX = [&](QList<MatchElement> &elems) {
        if (std::abs(X_src) < 1.0e-9) return;
        double Xc = -X_src;
        if (std::abs(Xc) < 1e-30) return;
        elems.prepend(makeSeriesFromX(Xc, omega));
    };

    // Helper: append solution with label
    auto addSol = [&](const QString &name, const QString &desc,
                      QList<MatchElement> elems) {
        cancelSourceX(elems);
        results.append(makeSolution(name, desc, base, elems));
    };

    // =================================================================
    // HP-A: R_tgt > RL
    //   Series element on load side, shunt element on source side.
    //   X_s = ±sqrt(RL*(R_tgt-RL)) - XL   (always real)
    //   B_p = (XL + X_s) / (RL * R_tgt)
    // =================================================================
    if (R_tgt > RL + 1e-6) {
        const double sqA = sqrt(RL * (R_tgt - RL));
        for (int sign : {-1, +1}) {
            double X_s = sign * sqA - XL;
            if (std::abs(X_s) < 1e-30) continue;
            double B_p = (XL + X_s) / (RL * R_tgt);
            if (std::abs(B_p) < 1e-30) continue;

            QList<MatchElement> elems;
            elems.append(makeSeriesFromX(X_s, omega));
            elems.append(makeShuntFromB(B_p, omega));

            QString t = QString("HP-A%1 (Series-%2 + Shunt-%3)")
                .arg(sign > 0 ? "+" : "-")
                .arg(elems[0].type == ElemType::SeriesL ? "L" : "C")
                .arg(elems[1].type == ElemType::ShuntL  ? "L" : "C");
            addSol("L-match " + t,
                   QString("RL=%1\u03a9 < Rs=%2\u03a9").arg(RL,0,'f',1).arg(R_tgt,0,'f',1),
                   elems);
        }

        // LP-A: shunt on load side, series on source side.
        // Valid only when disc = RL*(|ZL|² - RL*R_tgt) ≥ 0.
        double disc = RL * (RL * RL + XL * XL - RL * R_tgt);
        if (disc >= 0.0) {
            for (int sign : {-1, +1}) {
                double B_p = (XL + sign * sqrt(disc / RL)) / (RL * RL + XL * XL);
                if (std::abs(B_p) < 1e-30) continue;
                // Compute residual series element numerically
                Cplx Z_sh = apply_shunt(ZL, Cplx(0.0, 1.0 / B_p));
                double X_s = -Z_sh.imag();
                if (std::abs(X_s) < 1e-30) continue;

                QList<MatchElement> elems;
                elems.append(makeShuntFromB(B_p, omega));
                elems.append(makeSeriesFromX(X_s, omega));

                QString t = QString("LP-A%1 (Shunt-%2 + Series-%3)")
                    .arg(sign > 0 ? "+" : "-")
                    .arg(elems[0].type == ElemType::ShuntL ? "L" : "C")
                    .arg(elems[1].type == ElemType::SeriesL ? "L" : "C");
                addSol("L-match " + t,
                       QString("RL=%1\u03a9 < Rs=%2\u03a9 (LP)").arg(RL,0,'f',1).arg(R_tgt,0,'f',1),
                       elems);
            }
        }
    }

    // =================================================================
    // HP-B: RL > R_tgt
    //   Shunt element on load side, series element toward source.
    //   B_p = ±sqrt(RL/R_tgt - 1) / RL
    //   Series element = cancel residual X numerically.
    // =================================================================
    if (RL > R_tgt + 1e-6) {
        const double Qb = sqrt(RL / R_tgt - 1.0);
        for (int sign : {-1, +1}) {
            double B_p = sign * Qb / RL;
            if (std::abs(B_p) < 1e-30) continue;
            Cplx Z_sh = apply_shunt(ZL, Cplx(0.0, 1.0 / B_p));
            double X_s = -Z_sh.imag();

            QList<MatchElement> elems;
            elems.append(makeShuntFromB(B_p, omega));
            if (std::abs(X_s) > 1e-30)
                elems.append(makeSeriesFromX(X_s, omega));

            int n = elems.size();
            QString t = (n == 2)
                ? QString("HP-B%1 (Shunt-%2 + Series-%3)")
                      .arg(sign > 0 ? "+" : "-")
                      .arg(elems[0].type == ElemType::ShuntL ? "L" : "C")
                      .arg(elems[1].type == ElemType::SeriesL ? "L" : "C")
                : QString("HP-B%1 (Shunt-%2 only)")
                      .arg(sign > 0 ? "+" : "-")
                      .arg(elems[0].type == ElemType::ShuntL ? "L" : "C");
            addSol("L-match " + t,
                   QString("RL=%1\u03a9 > Rs=%2\u03a9, Q\u2248%3")
                       .arg(RL,0,'f',1).arg(R_tgt,0,'f',1).arg(Qb,0,'f',2),
                   elems);
        }
    }

    // =================================================================
    // Pi-match: two back-to-back L-sections through virtual Rint.
    //
    // For complex ZL the standard B_r = Q_r/RL formula is wrong because
    // a shunt susceptance cannot change Re(Y_load) — it is fixed by ZL:
    //   G_int = Re(1/ZL) = RL/|ZL|²
    //   Rint_eff = 1/G_int = |ZL|²/RL  (max achievable Rint from load shunt)
    //
    // Correct B_r: solve Re(1/(1/ZL + jB_r)) = Rint
    //   → (B_L + B_r)² = G_int*(1/Rint - G_int)   where B_L = Im(1/ZL)
    //   → B_r = ±sqrt(disc_r) - B_L
    //
    // Left section (Rint → R_tgt, HP-A since R_tgt > Rint):
    //   Series X_s = ±sqrt(Rint*(R_tgt-Rint))   [combined with X_mid]
    //   Shunt  B_p = X_s / (Rint * R_tgt)
    // =================================================================
    {
        const double mag2     = RL*RL + XL*XL;
        const double G_int    = (mag2 > 1e-30) ? RL / mag2 : 0.0;
        const double B_L      = (mag2 > 1e-30) ? -XL / mag2 : 0.0;
        const double Rint_eff = (G_int > 1e-30) ? 1.0 / G_int : 1e30;
        const double R_high_pi = std::max(R_tgt, Rint_eff);

        QList<double> pi_Q_vals = {0.5, 1.0, 2.0, 3.0};
        if (user_Q > 0.1 && !pi_Q_vals.contains(user_Q))
            pi_Q_vals.append(user_Q);
        std::sort(pi_Q_vals.begin(), pi_Q_vals.end());

        for (double Q_pi : pi_Q_vals) {
            double Rint = R_high_pi / (1.0 + Q_pi * Q_pi);
            if (Rint <= 0.0 || Rint >= R_tgt) continue;

            // Right-section feasibility: requires Rint ≤ Rint_eff
            double disc_r = G_int * (1.0/Rint - G_int);
            if (disc_r < 0.0) continue;

            // Left section series arm: X_s = ±sqrt(Rint*(R_tgt-Rint))
            double sqL = sqrt(Rint * (R_tgt - Rint));

            MatchSolution best;
            best.valid = false; best.rl_dB = -999.0;

            for (int sign_r : {+1, -1}) {
                double B_r = sign_r * sqrt(disc_r) - B_L;
                if (std::abs(B_r) < 1e-30) continue;

                // Actual intermediate Z after load-side shunt
                Cplx Y_int = 1.0/ZL + Cplx(0.0, B_r);
                if (std::abs(Y_int) < 1e-30) continue;
                Cplx  Z_int_c  = 1.0 / Y_int;
                double X_mid_v = -Z_int_c.imag(); // cancel residual imaginary

                for (int sign_l : {+1, -1}) {
                    double X_s     = sign_l * sqL;
                    double B_p     = X_s / (Rint * R_tgt);
                    double X_total = X_mid_v + X_s;  // combined middle series

                    QList<MatchElement> elems;
                    elems.append(makeShuntFromB(B_r, omega));
                    if (std::abs(X_total) > 1e-30)
                        elems.append(makeSeriesFromX(X_total, omega));
                    elems.append(makeShuntFromB(B_p, omega));
                    cancelSourceX(elems);

                    auto sol = makeSolution(
                        QString("Pi Q=%1").arg(Q_pi, 0, 'f', 1),
                        QString("Rint=%1\u03a9").arg(Rint, 0, 'f', 1),
                        base, elems);

                    if (sol.valid && sol.rl_dB > best.rl_dB)
                        best = sol;
                }
            }

            if (best.valid) results.append(best);
        }
    }

    return results;
}

// ---- Quarter-wave transformer ---------------------------------------

MatchSolution MatchingAlgorithms::qwTransformer(const NetworkModel &base) {
    double Z0    = base.Z0();
    double f0    = base.freq();
    double omega = 2.0 * PI * f0;
    Cplx   ZL    = base.ZL();
    double RL    = ZL.real();
    double XL    = ZL.imag();

    MatchSolution sol;
    if (RL <= 0.0) {
        sol.valid   = false;
        sol.warning = "QW transformer requires RL > 0.";
        return sol;
    }

    QList<MatchElement> elems;

    // For complex loads, cancel XL first with a series element
    if (std::abs(XL) > RL * 0.01) {
        MatchElement cancel;
        if (XL > 0.0) { cancel.type = ElemType::SeriesC; cancel.value = 1.0 / (omega * XL); }
        else          { cancel.type = ElemType::SeriesL; cancel.value = -XL / omega; }
        elems.append(cancel);
    }

    double Zt = sqrt(Z0 * RL);
    MatchElement tl;
    tl.type = ElemType::TLine; tl.Zt = Zt; tl.elec_len_deg = 90.0;
    elems.append(tl);

    QString desc = QString("Zt=%1\u03a9, 90°%2")
        .arg(Zt, 0, 'f', 2)
        .arg(elems.size() > 1 ? " + resonance" : "");

    return makeSolution("Quarter-wave TL", desc, base, elems);
}

// ---- Single-stub matching -------------------------------------------

QList<MatchSolution> MatchingAlgorithms::singleStub(const NetworkModel &base) {
    QList<MatchSolution> results;

    double Z0 = base.Z0();
    double f0 = base.freq();
    Cplx   ZL = base.ZL();

    // Normalised load
    Cplx yL = Z0 / ZL; // normalised load admittance
    double gL = yL.real(), bL = yL.imag();

    if (gL <= 0.0) return results;

    // Two solutions (d1, d2) for distance from load to stub junction
    // At junction, Re(Y_in) = 1/Z0 (normalised = 1).
    // Using equations from Pozar 5.3:
    //   t = tan(βd)
    //   t^2*(gL-1) + 2*bL*t + (gL - gL^2 - bL^2) = 0
    // Correct quadratic from Pozar §5.3: (gL-gL²-bL²)·t² + 2bL·t + (gL-1) = 0
    double a = gL - gL * gL - bL * bL;
    double b = 2.0 * bL;
    double c_coeff = gL - 1.0;

    double disc = b * b - 4.0 * a * c_coeff;
    QList<double> t_vals;

    if (std::abs(a) < 1e-10) {
        if (std::abs(b) > 1e-10) t_vals.append(-c_coeff / b);
    } else if (disc >= 0.0) {
        t_vals.append((-b + sqrt(disc)) / (2.0 * a));
        t_vals.append((-b - sqrt(disc)) / (2.0 * a));
    }

    // Best solution per stub type — gives exactly 1 open-stub + 1 short-stub result
    MatchSolution best_open, best_short;
    best_open.valid  = false;  best_open.rl_dB  = -999.0;
    best_short.valid = false;  best_short.rl_dB = -999.0;

    for (double t : t_vals) {
        double d_deg = std::atan(t) * 180.0 / PI;
        if (d_deg < 0.0) d_deg += 180.0;

        Cplx Z_at_junc = apply_tline(ZL, Z0, d_deg, f0, f0);
        Cplx Y_at_junc = 1.0 / Z_at_junc;
        double B_stub_needed = -Y_at_junc.imag();

        for (int stub_type : {0, 1}) {
            double l_deg;
            if (stub_type == 0) {
                double x = Z0 * B_stub_needed;
                l_deg = std::atan(x) * 180.0 / PI;
                if (l_deg < 0.0) l_deg += 180.0;
            } else {
                if (std::abs(B_stub_needed) < 1e-30) continue;
                double x = -1.0 / (Z0 * B_stub_needed);
                l_deg = std::atan(x) * 180.0 / PI;
                if (l_deg < 0.0) l_deg += 180.0;
            }

            QList<MatchElement> elems;
            { MatchElement e; e.type = ElemType::TLine;
              e.Zt = Z0; e.elec_len_deg = d_deg; elems.append(e); }
            { MatchElement e;
              e.type = (stub_type == 0) ? ElemType::OpenStub : ElemType::ShortStub;
              e.Zt = Z0; e.elec_len_deg = l_deg; elems.append(e); }

            QString name = QString("Stub-%1 (d=%2°, l=%3°)")
                .arg(stub_type == 0 ? "open" : "short")
                .arg(d_deg, 0, 'f', 1).arg(l_deg, 0, 'f', 1);

            auto sol = makeSolution(name,
                QString("TL d=%1°, %2 stub l=%3°")
                    .arg(d_deg, 0, 'f', 1)
                    .arg(stub_type == 0 ? "open" : "short")
                    .arg(l_deg, 0, 'f', 1),
                base, elems);

            if (stub_type == 0) { if (sol.rl_dB > best_open.rl_dB)  best_open  = sol; }
            else                { if (sol.rl_dB > best_short.rl_dB) best_short = sol; }
        }
    }

    if (best_open.valid)  results.append(best_open);
    if (best_short.valid) results.append(best_short);
    return results;
}

// ---- Public API -----------------------------------------------------

QList<MatchSolution> MatchingAlgorithms::generateAll(const NetworkModel &base,
                                                       double user_Q) {
    QList<MatchSolution> all;
    all += lmatch(base, user_Q);

    auto qw = qwTransformer(base);
    if (qw.valid) all.append(qw);

    all += singleStub(base);

    // Sort: best RL (highest dB) first; invalid solutions go to the end
    std::stable_sort(all.begin(), all.end(), [](const MatchSolution &a, const MatchSolution &b) {
        if (a.valid != b.valid) return a.valid > b.valid;
        return a.rl_dB > b.rl_dB;
    });

    return all;
}

double MatchingAlgorithms::estimateBandwidth(const NetworkModel &net, double rl_threshold_dB) {
    return estimateBW(net, rl_threshold_dB);
}

} // namespace rf
