/*
 * rf_core.h — Pure RF mathematics, no Qt dependencies.
 *
 * All impedances in Ohm, frequencies in Hz, angles in radians.
 * Uses std::complex<double> throughout.
 */

#pragma once
#include <complex>
#include <vector>
#include <cmath>

namespace rf {

using Cplx = std::complex<double>;

static constexpr double PI = 3.14159265358979323846;

// ---- Fundamental conversions ----------------------------------------

/// Normalize Z to z = Z / Z0
inline Cplx normalize(Cplx Z, double Z0) { return Z / Z0; }

/// Reflection coefficient  Γ = (z - 1) / (z + 1)
inline Cplx reflect(Cplx z) { return (z - 1.0) / (z + 1.0); }

/// Impedance from reflection coefficient  z = (1 + Γ) / (1 - Γ)
inline Cplx z_from_gamma(Cplx gamma) { return (1.0 + gamma) / (1.0 - gamma); }

/// VSWR from |Γ|  (saturated at 999 for |Γ| → 1)
inline double vswr(Cplx gamma) {
    double mg = std::abs(gamma);
    if (mg >= 1.0 - 1e-9) return 999.0;
    return (1.0 + mg) / (1.0 - mg);
}

/// Return loss in dB  RL = -20·log10(|Γ|)  (positive value = good match)
inline double return_loss_db(Cplx gamma) {
    double mg = std::abs(gamma);
    if (mg < 1e-15) return 200.0; // perfect match → ~∞ dB
    return -20.0 * std::log10(mg);
}

// ---- Element impedances ---------------------------------------------

/// Inductor impedance  ZL = j·ω·L
inline Cplx z_inductor(double L_H, double freq_Hz) {
    return Cplx(0.0, 2.0 * PI * freq_Hz * L_H);
}

/// Capacitor impedance  ZC = 1 / (j·ω·C)
inline Cplx z_capacitor(double C_F, double freq_Hz) {
    double w = 2.0 * PI * freq_Hz;
    if (w < 1e-30) return Cplx(1e30, 0.0);
    return Cplx(0.0, -1.0 / (w * C_F));
}

/// Resistor impedance
inline Cplx z_resistor(double R_Ohm) { return Cplx(R_Ohm, 0.0); }

// ---- Network transformations ----------------------------------------

/// Apply a series element: Z_new = Z_old + Z_elem
inline Cplx apply_series(Cplx Z_old, Cplx Z_elem) {
    return Z_old + Z_elem;
}

/// Apply a shunt element: Y_new = Y_old + Y_elem, Z_new = 1 / Y_new
inline Cplx apply_shunt(Cplx Z_old, Cplx Z_elem) {
    if (std::abs(Z_elem) < 1e-30) return Cplx(0.0, 0.0);
    Cplx Y_old = (std::abs(Z_old) < 1e-30) ? Cplx(1e30, 0.0) : 1.0 / Z_old;
    Cplx Y_elem = 1.0 / Z_elem;
    Cplx Y_new = Y_old + Y_elem;
    if (std::abs(Y_new) < 1e-30) return Cplx(1e30, 0.0);
    return 1.0 / Y_new;
}

/// Transmission-line input impedance
///   Zin = Zt * (ZL + j*Zt*tan(βl)) / (Zt + j*ZL*tan(βl))
/// elec_len_deg: electrical length in degrees at the design frequency
/// If freq_Hz == freq_ref_Hz the electrical length equals elec_len_deg;
/// otherwise it scales proportionally (TEM line, no dispersion).
inline Cplx apply_tline(Cplx Z_load, double Zt, double elec_len_deg,
                         double freq_Hz, double freq_ref_Hz) {
    double theta_rad = elec_len_deg * PI / 180.0;
    if (freq_ref_Hz > 0.0)
        theta_rad *= freq_Hz / freq_ref_Hz;
    double tanT = std::tan(theta_rad);
    Cplx num = Z_load + Cplx(0.0, Zt * tanT);
    Cplx den = Cplx(Zt, 0.0) + Cplx(0.0, tanT) * Z_load;
    if (std::abs(den) < 1e-30) return Cplx(1e30, 0.0);
    return Zt * num / den;
}

/// Open stub input impedance (shunt): Zstub = -j*Zt/tan(βl)
inline Cplx z_open_stub(double Zt, double elec_len_deg,
                          double freq_Hz, double freq_ref_Hz) {
    double theta = elec_len_deg * PI / 180.0;
    if (freq_ref_Hz > 0.0) theta *= freq_Hz / freq_ref_Hz;
    double t = std::tan(theta);
    if (std::abs(t) < 1e-15) return Cplx(1e30, 0.0);
    return Cplx(0.0, -Zt / t);
}

/// Short stub input impedance (shunt): Zstub = j*Zt*tan(βl)
inline Cplx z_short_stub(double Zt, double elec_len_deg,
                           double freq_Hz, double freq_ref_Hz) {
    double theta = elec_len_deg * PI / 180.0;
    if (freq_ref_Hz > 0.0) theta *= freq_Hz / freq_ref_Hz;
    return Cplx(0.0, Zt * std::tan(theta));
}

// ---- Sweep result ---------------------------------------------------

struct SweepPoint {
    double freq_Hz;
    Cplx Z_in;     // input impedance after full network
    Cplx gamma;    // reflection coefficient
    double rl_dB;  // return loss (positive = better match)
    double vswr_val;
};

} // namespace rf
