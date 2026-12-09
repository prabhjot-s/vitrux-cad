#pragma once

#include <QString>
#include <map>

namespace vtx {

// Mathematical & logical expression evaluator matching VituixCAD Library block rules
class ExprEval {
public:
    static bool evaluate(const QString& expr, const std::map<QString, double>& vars, double& outVal);
    // Parses numeric string with optional metric prefix: p, n, u, m, k, M, G, T
    static bool parseMetricNumber(const QString& text, double& outVal);
    static QString formatMetric(double value, int sigDigits = 3);
};

} // namespace vtx
