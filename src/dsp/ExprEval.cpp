#include "ExprEval.h"
#include <cctype>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace vtx {

namespace {

class Parser {
public:
    Parser(const QString& s, const std::map<QString, double>& vars)
        : s_(s.trimmed()), vars_(vars), pos_(0) {}

    double parse() {
        double v = parseOr();
        skipWs();
        if (pos_ < s_.size()) throw std::runtime_error("Unexpected trailing input");
        return v;
    }

private:
    void skipWs() {
        while (pos_ < s_.size() && s_[pos_].isSpace()) ++pos_;
    }

    bool match(const QString& tok) {
        skipWs();
        if (s_.mid(pos_, tok.size()) == tok) {
            pos_ += tok.size();
            return true;
        }
        return false;
    }

    double parseOr() {
        double l = parseAnd();
        while (match("||")) {
            double r = parseAnd();
            l = (l != 0.0 || r != 0.0) ? 1.0 : 0.0;
        }
        return l;
    }

    double parseAnd() {
        double l = parseEq();
        while (match("&&")) {
            double r = parseEq();
            l = (l != 0.0 && r != 0.0) ? 1.0 : 0.0;
        }
        return l;
    }

    double parseEq() {
        double l = parseRel();
        for (;;) {
            if (match("==")) {
                l = (std::abs(l - parseRel()) < 1e-12) ? 1.0 : 0.0;
            } else if (match("!=")) {
                l = (std::abs(l - parseRel()) >= 1e-12) ? 1.0 : 0.0;
            } else break;
        }
        return l;
    }

    double parseRel() {
        double l = parseAdd();
        for (;;) {
            if (match(">=")) l = (l >= parseAdd()) ? 1.0 : 0.0;
            else if (match("<=")) l = (l <= parseAdd()) ? 1.0 : 0.0;
            else if (match(">")) l = (l > parseAdd()) ? 1.0 : 0.0;
            else if (match("<")) l = (l < parseAdd()) ? 1.0 : 0.0;
            else break;
        }
        return l;
    }

    double parseAdd() {
        double l = parseMul();
        for (;;) {
            if (match("+")) l += parseMul();
            else if (match("-")) l -= parseMul();
            else break;
        }
        return l;
    }

    double parseMul() {
        double l = parsePow();
        for (;;) {
            if (match("*")) l *= parsePow();
            else if (match("/")) l /= parsePow();
            else if (match("%")) l = std::fmod(l, parsePow());
            else break;
        }
        return l;
    }

    double parsePow() {
        double base = parseUnary();
        if (match("^")) {
            double exp = parsePow();
            return std::pow(base, exp);
        }
        return base;
    }

    double parseUnary() {
        if (match("+")) return parseUnary();
        if (match("-")) return -parseUnary();
        if (match("!")) return (parseUnary() == 0.0) ? 1.0 : 0.0;
        return parsePrimary();
    }

    double parsePrimary() {
        skipWs();
        if (match("(")) {
            double v = parseOr();
            if (!match(")")) throw std::runtime_error("Missing ')'");
            return v;
        }
        if (pos_ < s_.size() && (s_[pos_].isDigit() || s_[pos_] == '.')) {
            int start = pos_;
            while (pos_ < s_.size() && (s_[pos_].isDigit() || s_[pos_] == '.')) ++pos_;
            if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
                ++pos_;
                if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
                while (pos_ < s_.size() && s_[pos_].isDigit()) ++pos_;
            }
            bool ok = false;
            double v = s_.mid(start, pos_ - start).toDouble(&ok);
            if (!ok) throw std::runtime_error("Bad number");
            return v;
        }
        if (pos_ < s_.size() && (s_[pos_].isLetter() || s_[pos_] == '_')) {
            int start = pos_;
            while (pos_ < s_.size() && (s_[pos_].isLetterOrNumber() || s_[pos_] == '_')) ++pos_;
            QString ident = s_.mid(start, pos_ - start);
            QString lower = ident.toLower();
            if (match("(")) {
                double a = parseOr();
                if (!match(")")) throw std::runtime_error("Missing ')' in call");
                if (lower == "cos") return std::cos(a);
                if (lower == "sin") return std::sin(a);
                if (lower == "tan") return std::tan(a);
                if (lower == "acos") return std::acos(a);
                if (lower == "asin") return std::asin(a);
                if (lower == "atan") return std::atan(a);
                if (lower == "cosh") return std::cosh(a);
                if (lower == "sinh") return std::sinh(a);
                if (lower == "tanh") return std::tanh(a);
                if (lower == "cotan") return 1.0 / std::tan(a);
                if (lower == "acotan") return M_PI_2 - std::atan(a);
                if (lower == "exp") return std::exp(a);
                if (lower == "ln") return std::log(a);
                if (lower == "log") return std::log10(a);
                if (lower == "sqrt") return std::sqrt(a);
                if (lower == "round") return std::round(a);
                if (lower == "ceil") return std::ceil(a);
                if (lower == "floor") return std::floor(a);
                if (lower == "abs") return std::abs(a);
                throw std::runtime_error("Unknown function");
            }
            if (lower == "pi") return M_PI;
            if (lower == "euler") return std::exp(1.0);
            if (lower == "infinity") return std::numeric_limits<double>::infinity();
            if (lower == "true") return 1.0;
            if (lower == "false") return 0.0;
            auto it = vars_.find(ident);
            if (it != vars_.end()) return it->second;
            for (const auto& [k, val] : vars_) {
                if (k.compare(ident, Qt::CaseInsensitive) == 0) return val;
            }
            throw std::runtime_error("Unknown variable");
        }
        throw std::runtime_error("Unexpected char");
    }

    QString s_;
    const std::map<QString, double>& vars_;
    int pos_;
};

} // namespace

bool ExprEval::evaluate(const QString& expr, const std::map<QString, double>& vars, double& outVal) {
    QString trimmed = expr.trimmed();
    if (trimmed.isEmpty()) return false;
    try {
        Parser p(trimmed, vars);
        outVal = p.parse();
        return !std::isnan(outVal);
    } catch (...) {
        return false;
    }
}

bool ExprEval::parseMetricNumber(const QString& text, double& outVal) {
    QString s = text.trimmed();
    if (s.isEmpty()) return false;
    s.replace(',', '.');
    double mult = 1.0;
    QChar last = s.back();
    if (last == 'p') { mult = 1e-12; s.chop(1); }
    else if (last == 'n') { mult = 1e-9; s.chop(1); }
    else if (last == 'u' || last == QChar(0x00B5) || last == QChar(0x03BC)) { mult = 1e-6; s.chop(1); }
    else if (last == 'm') { mult = 1e-3; s.chop(1); }
    else if (last == 'k' || last == 'K') { mult = 1e3; s.chop(1); }
    else if (last == 'M') { mult = 1e6; s.chop(1); }
    else if (last == 'G') { mult = 1e9; s.chop(1); }
    else if (last == 'T') { mult = 1e12; s.chop(1); }

    bool ok = false;
    double v = s.trimmed().toDouble(&ok);
    if (!ok) return false;
    outVal = v * mult;
    return std::isfinite(outVal);
}

QString ExprEval::formatMetric(double value, int sigDigits) {
    if (!std::isfinite(value)) return "0";
    return QString::number(value, 'g', sigDigits);
}

} // namespace vtx
