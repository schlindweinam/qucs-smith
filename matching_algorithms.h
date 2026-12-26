/*
 * matching_algorithms.h — Automatic matching network synthesis.
 */
#pragma once
#include "rf_core.h"
#include "network_model.h"
#include <QList>
#include <QString>

namespace rf {

struct MatchSolution {
    QString   name;          // e.g. "L-match LP (shunt-C + series-L)"
    QString   description;   // short note on topology
    NetworkModel network;    // fully configured network
    double    rl_dB;         // predicted return loss at design freq
    double    vswr_val;
    double    bandwidth_hz;  // estimated 10-dB RL bandwidth (0 if not computed)
    bool      valid = false;
    QString   warning;       // e.g. "C < 0 — solution invalid for these impedances"
};

class MatchingAlgorithms {
public:
    /// Generate all applicable matching solutions between
    /// ZL (load to match) and Z0 (target reference impedance).
    /// Pass user_Q > 0 to inject that Q as an additional Pi-match candidate
    /// (e.g. from the Q-circle overlay value set by the user).
    static QList<MatchSolution> generateAll(const NetworkModel &base,
                                             double user_Q = 0.0);

private:
    static QList<MatchSolution> lmatch(const NetworkModel &base,
                                        double user_Q = 0.0);
    static MatchSolution        qwTransformer(const NetworkModel &base);
    static QList<MatchSolution> singleStub(const NetworkModel &base);

    static double estimateBandwidth(const NetworkModel &net, double rl_threshold_dB = 10.0);
};

} // namespace rf
