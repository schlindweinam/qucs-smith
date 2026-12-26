/*
 * project_io.h — JSON save/load and markdown report export.
 */
#pragma once
#include "network_model.h"
#include <QString>

namespace ProjectIO {

/// Save model to a JSON file. Returns empty string on success, error message on failure.
QString saveJson(const rf::NetworkModel &model, const QString &filePath);

/// Load model from a JSON file. Returns empty string on success, error message on failure.
QString loadJson(rf::NetworkModel &model, const QString &filePath);

/// Export a markdown engineering report.
QString exportMarkdown(const rf::NetworkModel &model, const QString &filePath);

} // namespace ProjectIO
