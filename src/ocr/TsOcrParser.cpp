#include "TsOcrParser.h"
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <map>

namespace vtx::ocr {

namespace {

constexpr double kRho0 = 1.204;
constexpr double kC0 = 344.0;
constexpr double kTwoPi = 2.0 * M_PI;

QString normalizeText(const QString& in) {
    QString s = in;
    s.replace(QChar(0x00B2), QStringLiteral("2"));
    s.replace(QChar(0x00B3), QStringLiteral("3"));
    s.replace(QChar(0x2070), QStringLiteral("0"));
    s.replace(QChar(0x00B9), QStringLiteral("1"));
    s.replace(QChar(0x2074), QStringLiteral("4"));
    s.replace(QChar(0x2075), QStringLiteral("5"));
    s.replace(QChar(0x2076), QStringLiteral("6"));
    s.replace(QChar(0x2077), QStringLiteral("7"));
    s.replace(QChar(0x2078), QStringLiteral("8"));
    s.replace(QChar(0x2079), QStringLiteral("9"));
    s.replace(QChar(0x207B), QStringLiteral("-"));
    s.replace(QChar(0x00B5), QStringLiteral("u"));
    s.replace(QChar(0x03BC), QStringLiteral("u"));
    s.replace(QChar(0x03B7), QStringLiteral("eta"));
    s.replace(QChar(0x00D7), QStringLiteral("x"));
    s.replace(QChar(0x00B7), QStringLiteral("*"));
    s.replace(QChar(0x22C5), QStringLiteral("*"));
    s.replace(QChar(0x2013), QStringLiteral("-"));
    s.replace(QChar(0x2014), QStringLiteral("-"));
    s.replace(QChar(0x2212), QStringLiteral("-"));
    s.replace(QChar(0x03A9), QStringLiteral(" ohm "));
    s.replace(QChar(0x2126), QStringLiteral(" ohm "));
    s.replace(QStringLiteral("+/-"), QStringLiteral(" "));
    s.replace(QChar(0x00B1), QStringLiteral(" "));
    s.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
    return s.trimmed();
}

QString stripTestConditions(const QString& in, bool* saw283V = nullptr, bool* saw1W = nullptr) {
    QString s = in;
    if (saw283V) *saw283V = s.contains(QRegularExpression(QStringLiteral("2[.,]83\\s*v"), QRegularExpression::CaseInsensitiveOption));
    if (saw1W) *saw1W = s.contains(QRegularExpression(QStringLiteral("\\b1\\s*w\\s*/\\s*1\\s*m\\b"), QRegularExpression::CaseInsensitiveOption));

    s.replace(QRegularExpression(QStringLiteral("\\(?\\b2[.,]83\\s*v\\s*(?:[/,@]\\s*1\\s*m)?\\)?"), QRegularExpression::CaseInsensitiveOption), QStringLiteral(" "));
    s.replace(QRegularExpression(QStringLiteral("\\(?\\b1\\s*w\\s*(?:/|@|,)\\s*1\\s*m\\b\\)?"), QRegularExpression::CaseInsensitiveOption), QStringLiteral(" "));
    s.replace(QRegularExpression(QStringLiteral("@\\s*\\d+(?:[.,]\\d+)?\\s*(?:k?hz|khz|hz|w|v)\\b"), QRegularExpression::CaseInsensitiveOption), QStringLiteral(" "));
    s.replace(QRegularExpression(QStringLiteral("\\(\\s*\\d+(?:[.,]\\d+)?\\s*(?:k?hz|khz|hz|w|v)\\s*\\)"), QRegularExpression::CaseInsensitiveOption), QStringLiteral(" "));
    s.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
    return s.trimmed();
}

enum class SpecKind {
    None = 0,
    Znom, Fs, Pe, PePeak, SPL, USPL, Re, Le, BL, Xmax,
    Cms, Qms, Qes, Qts, Rms, Mms, Mmd, Sd, Vas, Dia, Dd, Z1k
};

struct SpecRule {
    SpecKind kind;
    QRegularExpression regex;
    int priority;
};

const std::vector<SpecRule>& specRules() {
    static const std::vector<SpecRule> rules = []() {
        std::vector<SpecRule> r;
        auto add = [&](SpecKind k, const QString& pat, int prio = 10) {
            r.push_back({k, QRegularExpression(pat, QRegularExpression::CaseInsensitiveOption), prio});
        };

        add(SpecKind::Fs, QStringLiteral("(?:^|[^a-z0-9])(?:free[- ]?air\\s+resonan(?:t|ce)\\s+freq(?:uency)?|resonan(?:t|ce)\\s+freq(?:uency)?)(?:\\s*\\(?fs\\)?)?(?=$|[^a-z0-9])"), 30);
        add(SpecKind::Qts, QStringLiteral("(?:^|[^a-z0-9])(?:total\\s+speaker\\s+q|total\\s+q(?:\\s+factor)?|total\\s+damping)(?:\\s*\\(?qts\\)?)?(?=$|[^a-z0-9])"), 30);
        add(SpecKind::Qes, QStringLiteral("(?:^|[^a-z0-9])(?:electrical\\s+q(?:\\s+factor)?|electrical\\s+damping)(?:\\s*\\(?qes\\)?)?(?=$|[^a-z0-9])"), 30);
        add(SpecKind::Qms, QStringLiteral("(?:^|[^a-z0-9])(?:mechanical\\s+q(?:\\s+factor)?|mechanical\\s+damping)(?:\\s*\\(?qms\\)?)?(?=$|[^a-z0-9])"), 30);
        add(SpecKind::Vas, QStringLiteral("(?:^|[^a-z0-9])(?:equivalent\\s+(?:compliance\\s+)?(?:air\\s+)?volume|compliance\\s+equivalent\\s+volume|air\\s+volume\\s+of\\s+suspension|equivalent\\s+compliance)(?:\\s*\\(?vas\\)?)?(?=$|[^a-z0-9])"), 30);
        add(SpecKind::Sd, QStringLiteral("(?:^|[^a-z0-9])(?:effective\\s+(?:piston|radiating)\\s+area|diaphragm\\s+area|cone\\s+area|surface\\s+area|piston\\s+area)(?:\\s*\\(?sd\\)?)?(?=$|[^a-z0-9])"), 30);
        add(SpecKind::Mms, QStringLiteral("(?:^|[^a-z0-9])(?:(?:effective|total)\\s+)?moving\\s+mass(?:\\s*\\(?mms\\)?)?(?=$|[^a-z0-9])"), 30);
        add(SpecKind::Mmd, QStringLiteral("(?:^|[^a-z0-9])(?:diaphragm|cone)\\s+mass(?:\\s*\\(?mmd\\)?)?(?=$|[^a-z0-9])"), 25);
        add(SpecKind::Cms, QStringLiteral("(?:^|[^a-z0-9])(?:mechanical|suspension)\\s+compliance(?:\\s*\\(?cms\\)?)?(?=$|[^a-z0-9])"), 30);
        add(SpecKind::Rms, QStringLiteral("(?:^|[^a-z0-9])(?:mechanical\\s+(?:resistance|damping\\s+resistance)|suspension\\s+(?:loss|resistance))(?=$|[^a-z0-9])"), 30);
        add(SpecKind::BL, QStringLiteral("(?:^|[^a-z0-9])(?:force\\s+factor|bl\\s+product|motor\\s+strength)(?:\\s*\\(?bl\\)?)?(?=$|[^a-z0-9])"), 30);
        add(SpecKind::Re, QStringLiteral("(?:^|[^a-z0-9])(?:dc\\s+(?:voice\\s+coil\\s+)?resistance|d\\.c\\.\\s+resistance|voice\\s+coil\\s+(?:dc\\s+)?resistance|coil\\s+resistance)(?:\\s*\\(?re\\)?)?(?=$|[^a-z0-9])"), 30);
        add(SpecKind::Le, QStringLiteral("(?:^|[^a-z0-9])(?:voice\\s+coil\\s+inductance|coil\\s+inductance|inductance)(?:\\s*\\(?le\\)?)?(?=$|[^a-z0-9])"), 30);
        add(SpecKind::Znom, QStringLiteral("(?:^|[^a-z0-9])(?:nominal\\s+impedance|rated\\s+impedance)(?:\\s*\\(?z(?:nom)?\\)?)?(?=$|[^a-z0-9])"), 30);
        add(SpecKind::Xmax, QStringLiteral("(?:^|[^a-z0-9])(?:max(?:imum)?\\s+linear\\s+excursion|linear\\s+excursion|max(?:imum)?\\s+excursion)(?:\\s*\\(?xmax\\)?)?(?=$|[^a-z0-9])"), 30);
        add(SpecKind::PePeak, QStringLiteral("(?:^|[^a-z0-9])(?:peak\\s+power|program\\s+power|music\\s+power|max(?:imum)?\\s+(?:program|music|peak)\\s+power)(?=$|[^a-z0-9])"), 28);
        add(SpecKind::Pe, QStringLiteral("(?:^|[^a-z0-9])(?:power\\s+handling(?:\\s*\\(?rms\\)?)?|continuous\\s+(?:power|rms)(?:\\s+handling)?|rms\\s+power(?:\\s+handling)?|nominal\\s+power|rated\\s+power|thermal\\s+power|aes\\s+power|max\\s+power)(?=$|[^a-z0-9])"), 29);
        add(SpecKind::USPL, QStringLiteral("(?:^|[^a-z0-9])(?:uspl|u_spl)(?=$|[^a-z0-9])"), 31);
        add(SpecKind::SPL, QStringLiteral("(?:^|[^a-z0-9])(?:characteristic\\s+sensitivity|sensitivity|sound\\s+pressure\\s+level|spl)(?=$|[^a-z0-9])"), 25);
        add(SpecKind::Dd, QStringLiteral("(?:^|[^a-z0-9])(?:effective\\s+(?:piston|cone)\\s+diameter|piston\\s+diameter|cone\\s+diameter)(?:\\s*\\(?dd\\)?)?(?=$|[^a-z0-9])"), 30);
        add(SpecKind::Dia, QStringLiteral("(?:^|[^a-z0-9])(?:nominal\\s+diameter|overall\\s+diameter|outer\\s+diameter|speaker\\s+diameter|driver\\s+diameter)(?:\\s*\\(?dia\\)?)?(?=$|[^a-z0-9])"), 30);

        add(SpecKind::Fs, QStringLiteral("(?:^|[^a-z0-9_])(?:fs|f_s|f0)(?=$|[^a-z0-9_])"), 15);
        add(SpecKind::Qts, QStringLiteral("(?:^|[^a-z0-9_])(?:qts|q_ts)(?=$|[^a-z0-9_])"), 16);
        add(SpecKind::Qes, QStringLiteral("(?:^|[^a-z0-9_])(?:qes|q_es)(?=$|[^a-z0-9_])"), 16);
        add(SpecKind::Qms, QStringLiteral("(?:^|[^a-z0-9_])(?:qms|q_ms)(?=$|[^a-z0-9_])"), 16);
        add(SpecKind::Vas, QStringLiteral("(?:^|[^a-z0-9_])(?:vas|v_as)(?=$|[^a-z0-9_])"), 16);
        add(SpecKind::Sd, QStringLiteral("(?:^|[^a-z0-9_])(?:sd|s_d)(?=$|[^a-z0-9_])"), 14);
        add(SpecKind::Mms, QStringLiteral("(?:^|[^a-z0-9_])(?:mms|m_ms)(?=$|[^a-z0-9_])"), 16);
        add(SpecKind::Mmd, QStringLiteral("(?:^|[^a-z0-9_])(?:mmd|m_md)(?=$|[^a-z0-9_])"), 14);
        add(SpecKind::Cms, QStringLiteral("(?:^|[^a-z0-9_])(?:cms|c_ms)(?=$|[^a-z0-9_])"), 16);
        add(SpecKind::Rms, QStringLiteral("(?:^|[^a-z0-9_])(?:rms|r_ms)(?=$|[^a-z0-9_])"), 10);
        add(SpecKind::BL, QStringLiteral("(?:^|[^a-z0-9_])(?:bl|b\\s*\\*\\s*l|bxl)(?=$|[^a-z0-9_])"), 15);
        add(SpecKind::Re, QStringLiteral("(?:^|[^a-z0-9_])(?:re|r_e|rdc|r_dc|dcr)(?=$|[^a-z0-9_])"), 14);
        add(SpecKind::Le, QStringLiteral("(?:^|[^a-z0-9_])(?:le|l_e|l1k)(?=$|[^a-z0-9_])"), 14);
        add(SpecKind::Z1k, QStringLiteral("(?:^|[^a-z0-9_])(?:z1k|z_1k)(?=$|[^a-z0-9_])"), 15);
        add(SpecKind::Znom, QStringLiteral("(?:^|[^a-z0-9_])(?:znom|z_nom|zn|impedance)(?=$|[^a-z0-9_])"), 14);
        add(SpecKind::Xmax, QStringLiteral("(?:^|[^a-z0-9_])(?:xmax|x_max|x-max)(?=$|[^a-z0-9_])"), 16);
        add(SpecKind::Pe, QStringLiteral("(?:^|[^a-z0-9_])(?:pe|p_e|pmax)(?=$|[^a-z0-9_])"), 13);
        add(SpecKind::Dd, QStringLiteral("(?:^|[^a-z0-9_])(?:dd|d_d)(?=$|[^a-z0-9_])"), 14);
        add(SpecKind::Dia, QStringLiteral("(?:^|[^a-z0-9_])(?:dia)(?=$|[^a-z0-9_])"), 14);
        return r;
    }();
    return rules;
}

struct RuleMatch {
    SpecKind kind = SpecKind::None;
    int start = -1;
    int end = -1;
    int priority = 0;
};

std::vector<RuleMatch> findSpecMatches(const QString& text) {
    std::vector<RuleMatch> all;
    for (const auto& rule : specRules()) {
        auto it = rule.regex.globalMatch(text);
        while (it.hasNext()) {
            auto m = it.next();
            int s = m.capturedStart();
            int e = m.capturedEnd();
            while (s < e && !text[s].isLetterOrNumber()) ++s;
            if (s >= e) continue;

            if (rule.kind == SpecKind::SPL) {
                QString matched = text.mid(s, e - s).toLower();
                QString before = text.left(s).toLower();
                if (matched == QStringLiteral("spl") && before.contains(QRegularExpression(QStringLiteral("\\bdb\\s*$")))) continue;
            }
            if (rule.kind == SpecKind::Rms) {
                QString before = text.left(s).toLower();
                QString after = text.mid(e).toLower();
                if (before.contains(QRegularExpression(QStringLiteral("(?:\\bw|\\bwatt|\\bwatts|power|handling|rating)\\s*$"))) ||
                    after.contains(QRegularExpression(QStringLiteral("^\\s*(?:power|handling|watts?|w\\b)")))) {
                    continue;
                }
            }
            all.push_back({rule.kind, s, e, rule.priority});
        }
    }

    std::sort(all.begin(), all.end(), [](const RuleMatch& a, const RuleMatch& b) {
        if (a.priority != b.priority) return a.priority > b.priority;
        if ((a.end - a.start) != (b.end - b.start)) return (a.end - a.start) > (b.end - b.start);
        return a.start < b.start;
    });

    std::vector<RuleMatch> chosen;
    for (const auto& cand : all) {
        bool overlaps = false;
        for (const auto& c : chosen) {
            if (!(cand.end <= c.start || cand.start >= c.end)) { overlaps = true; break; }
        }
        if (!overlaps) chosen.push_back(cand);
    }
    std::sort(chosen.begin(), chosen.end(), [](const RuleMatch& a, const RuleMatch& b) { return a.start < b.start; });
    return chosen;
}

double parseFlexibleNumber(const QString& numStr, bool* ok = nullptr) {
    if (ok) *ok = false;
    QString s = numStr.trimmed();
    if (s.isEmpty()) return 0.0;

    QRegularExpression sciRe(QStringLiteral("^([+-]?\\d+(?:[.,]\\d+)?)\\s*[x*]\\s*10\\s*\\^?\\s*([+-]?\\d+)$"),
                             QRegularExpression::CaseInsensitiveOption);
    auto sm = sciRe.match(s);
    if (sm.hasMatch()) {
        bool okM = false, okE = false;
        double mant = parseFlexibleNumber(sm.captured(1), &okM);
        int exp = sm.captured(2).toInt(&okE);
        if (okM && okE) {
            double v = mant * std::pow(10.0, exp);
            if (std::isfinite(v)) { if (ok) *ok = true; return v; }
        }
    }

    int dot = s.lastIndexOf('.');
    int comma = s.lastIndexOf(',');
    if (dot >= 0 && comma >= 0) {
        if (dot > comma) s.remove(',');
        else { s.remove('.'); s.replace(',', '.'); }
    } else if (comma >= 0) {
        int count = s.count(',');
        QString after = s.mid(comma + 1);
        QString before = s.left(comma);
        if (count == 1 && (after.size() != 3 || before == QStringLiteral("0") || before == QStringLiteral("+0") || before == QStringLiteral("-0"))) {
            s.replace(',', '.');
        } else {
            s.remove(',');
        }
    }

    bool good = false;
    double v = s.toDouble(&good);
    if (good && std::isfinite(v)) { if (ok) *ok = true; return v; }
    return 0.0;
}

struct ValueToken {
    double number = 0.0;
    QString rawNumber;
    QString unit;
    bool found = false;
};

ValueToken extractFirstNumberAndUnit(const QString& segment) {
    ValueToken out;
    static const QRegularExpression numRe(
        QStringLiteral("(?:^|[^a-z0-9.])([+-]?(?:\\d+(?:[.,]\\d+)*|[.,]\\d+)(?:\\s*[x*]\\s*10\\s*\\^?\\s*[+-]?\\d+|e[+-]?\\d+)?)"
                       "(?:\\s*(sq\\.?\\s*(?:cm|mm|in|ft|m)|cu\\.?\\s*(?:ft|in|cm|m)|[a-z0-9\\^\\*]+\\s*/\\s*[a-z0-9]+|[a-z0-9\\^/\"]+))?"),
        QRegularExpression::CaseInsensitiveOption);

    auto m = numRe.match(segment);
    if (!m.hasMatch()) return out;

    bool ok = false;
    double v = parseFlexibleNumber(m.captured(1), &ok);
    if (!ok) return out;

    out.found = true;
    out.number = v;
    out.rawNumber = m.captured(1).trimmed();
    out.unit = m.captured(2).trimmed().toLower();
    out.unit.remove('.');
    out.unit.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
    return out;
}

QString compactUnit(QString u) {
    u = u.toLower().trimmed();
    u.remove('.');
    u.remove('^');
    u.remove(' ');
    return u;
}

struct RowCell {
    QString raw;
    QString norm;
    double x = 0.0;
    double width = 0.0;
    double cx() const { return x + width * 0.5; }
};

struct VisualRow {
    double y = 0.0;
    double height = 0.0;
    std::vector<RowCell> cells;
    QString joinedText() const {
        QString out;
        for (const auto& c : cells) {
            if (!out.isEmpty()) out += QStringLiteral("  ");
            out += c.raw;
        }
        return out;
    }
};

std::vector<VisualRow> buildVisualRows(const std::vector<OcrLine>& lines) {
    std::vector<OcrLine> sorted = lines;
    std::sort(sorted.begin(), sorted.end(), [](const OcrLine& a, const OcrLine& b) {
        return (a.y + a.height * 0.5) < (b.y + b.height * 0.5);
    });

    std::vector<VisualRow> rows;
    for (const auto& l : sorted) {
        if (l.text.trimmed().isEmpty()) continue;
        double cy = l.y + l.height * 0.5;
        bool placed = false;
        for (auto& row : rows) {
            double rcy = row.y + row.height * 0.5;
            double tol = std::max(0.008, 0.55 * std::max(row.height, l.height));
            if (std::abs(cy - rcy) <= tol) {
                row.cells.push_back({l.text.trimmed(), normalizeText(l.text), l.x, l.width});
                row.height = std::max(row.height, l.height);
                placed = true;
                break;
            }
        }
        if (!placed) {
            VisualRow row;
            row.y = l.y;
            row.height = l.height;
            row.cells.push_back({l.text.trimmed(), normalizeText(l.text), l.x, l.width});
            rows.push_back(std::move(row));
        }
    }

    for (auto& row : rows) {
        std::sort(row.cells.begin(), row.cells.end(), [](const RowCell& a, const RowCell& b) { return a.x < b.x; });
    }
    std::sort(rows.begin(), rows.end(), [](const VisualRow& a, const VisualRow& b) { return a.y < b.y; });
    return rows;
}

bool looksLikeGenericHeader(const QString& text) {
    QString low = text.toLower();
    static const QStringList kSkip = {
        QStringLiteral("thiele"), QStringLiteral("small"), QStringLiteral("parameter"),
        QStringLiteral("specification"), QStringLiteral("datasheet"), QStringLiteral("data sheet"),
        QStringLiteral("technical"), QStringLiteral("electrical"), QStringLiteral("mechanical"),
        QStringLiteral("driver"), QStringLiteral("features"), QStringLiteral("overview"),
        QStringLiteral("summary"), QStringLiteral("ts "), QStringLiteral("t/s ")
    };
    for (const auto& k : kSkip) if (low.contains(k)) return true;
    return false;
}

} // namespace

QString ParseResult::suggestedName(const QString& fallback) const {
    QString b = driver.manufacturer.trimmed();
    QString m = driver.model.trimmed();
    if (!b.isEmpty() && !m.isEmpty()) return m.startsWith(b, Qt::CaseInsensitive) ? m : (b + " " + m);
    if (!m.isEmpty()) return m;
    if (!b.isEmpty()) return b;
    return fallback;
}

void fillTsUnknowns(TSDriver& d, std::array<TsStatus, static_cast<int>(TsParam::Count)>& status) {
    auto st = [&](TsParam p) -> TsStatus& { return status[static_cast<int>(p)]; };
    auto isCalc = [&](TsParam p) { return st(p) == TsStatus::Calculated; };
    auto clearIfCalc = [&](TsParam p, double& field) { if (isCalc(p)) { field = 0.0; st(p) = TsStatus::None; } };

    clearIfCalc(TsParam::Qts, d.Qts);
    clearIfCalc(TsParam::Qes, d.Qes);
    clearIfCalc(TsParam::Qms, d.Qms);
    clearIfCalc(TsParam::Vas, d.Vas);
    clearIfCalc(TsParam::Cms, d.Cms);
    clearIfCalc(TsParam::Mms, d.Mms);
    clearIfCalc(TsParam::Rms, d.Rms);
    clearIfCalc(TsParam::BL, d.BL);
    clearIfCalc(TsParam::Fs, d.fs);
    clearIfCalc(TsParam::Sd, d.Sd);
    clearIfCalc(TsParam::Re, d.Re);
    clearIfCalc(TsParam::Z1k, d.Z1k);
    clearIfCalc(TsParam::SizeIn, d.sizeIn);

    for (int iter = 0; iter < 12; ++iter) {
        bool changed = false;

        if (d.Qts <= 0.0 && d.Qms > 0.0 && d.Qes > 0.0) {
            d.Qts = (d.Qes * d.Qms) / (d.Qes + d.Qms); st(TsParam::Qts) = TsStatus::Calculated; changed = true;
        }
        if (d.Qes <= 0.0 && d.Qts > 0.0 && d.Qms > d.Qts) {
            d.Qes = (d.Qts * d.Qms) / (d.Qms - d.Qts); st(TsParam::Qes) = TsStatus::Calculated; changed = true;
        }
        if (d.Qms <= 0.0 && d.Qts > 0.0 && d.Qes > d.Qts) {
            d.Qms = (d.Qts * d.Qes) / (d.Qes - d.Qts); st(TsParam::Qms) = TsStatus::Calculated; changed = true;
        }

        // Convert to SI cleanly for coupled formulas:
        double sdM2 = d.Sd * 1e-4;
        double vasM3 = d.Vas * 1e-3;
        double cmsM_N = d.Cms * 1e-3;
        double mmsKg = d.Mms * 1e-3;
        double rhoC2 = kRho0 * kC0 * kC0;

        if (d.Vas <= 0.0 && d.Cms > 0.0 && d.Sd > 0.0) {
            d.Vas = (rhoC2 * sdM2 * sdM2 * cmsM_N) * 1000.0;
            st(TsParam::Vas) = TsStatus::Calculated; changed = true;
        }
        if (d.Cms <= 0.0 && d.Vas > 0.0 && d.Sd > 0.0) {
            d.Cms = (vasM3 / (rhoC2 * sdM2 * sdM2)) * 1000.0;
            st(TsParam::Cms) = TsStatus::Calculated; changed = true;
        }
        if (d.Cms <= 0.0 && d.fs > 0.0 && d.Mms > 0.0) {
            d.Cms = (1.0 / (std::pow(kTwoPi * d.fs, 2) * mmsKg)) * 1000.0;
            st(TsParam::Cms) = TsStatus::Calculated; changed = true;
        }
        if (d.Mms <= 0.0 && d.fs > 0.0 && d.Cms > 0.0) {
            d.Mms = (1.0 / (std::pow(kTwoPi * d.fs, 2) * cmsM_N)) * 1000.0;
            st(TsParam::Mms) = TsStatus::Calculated; changed = true;
        }
        if (d.fs <= 0.0 && d.Mms > 0.0 && d.Cms > 0.0) {
            d.fs = 1.0 / (kTwoPi * std::sqrt(mmsKg * cmsM_N));
            st(TsParam::Fs) = TsStatus::Calculated; changed = true;
        }
        if (d.Sd <= 0.0 && d.Vas > 0.0 && d.Cms > 0.0) {
            d.Sd = std::sqrt(vasM3 / (rhoC2 * cmsM_N)) * 1e4;
            st(TsParam::Sd) = TsStatus::Calculated; changed = true;
        }

        // Refresh SI locals
        sdM2 = d.Sd * 1e-4;
        mmsKg = d.Mms * 1e-3;
        vasM3 = d.Vas * 1e-3;

        if (d.Rms <= 0.0 && d.fs > 0.0 && d.Mms > 0.0 && d.Qms > 0.0) {
            d.Rms = (kTwoPi * d.fs * mmsKg) / d.Qms;
            st(TsParam::Rms) = TsStatus::Calculated; changed = true;
        }
        if (d.Qms <= 0.0 && d.fs > 0.0 && d.Mms > 0.0 && d.Rms > 0.0) {
            d.Qms = (kTwoPi * d.fs * mmsKg) / d.Rms;
            st(TsParam::Qms) = TsStatus::Calculated; changed = true;
        }
        if (d.BL <= 0.0 && d.fs > 0.0 && d.Mms > 0.0 && d.Re > 0.0 && d.Qes > 0.0) {
            d.BL = std::sqrt((kTwoPi * d.fs * mmsKg * d.Re) / d.Qes);
            st(TsParam::BL) = TsStatus::Calculated; changed = true;
        }
        if (d.BL <= 0.0 && d.Re > 0.0 && d.Sd > 0.0 && d.fs > 0.0 && d.Qes > 0.0 && d.Vas > 0.0) {
            d.BL = std::sqrt((sdM2 * sdM2 * kC0 * kC0 * d.Re * kRho0) / (kTwoPi * d.fs * d.Qes * vasM3));
            st(TsParam::BL) = TsStatus::Calculated; changed = true;
        }
        if (d.Qes <= 0.0 && d.fs > 0.0 && d.Mms > 0.0 && d.Re > 0.0 && d.BL > 0.0) {
            d.Qes = (kTwoPi * d.fs * mmsKg * d.Re) / (d.BL * d.BL);
            st(TsParam::Qes) = TsStatus::Calculated; changed = true;
        }
        if (d.Z1k <= 0.0 && d.Re > 0.0) {
            double xl = kTwoPi * 1000.0 * (std::max(0.0, d.Le) * 1e-3);
            d.Z1k = std::hypot(d.Re, xl);
            st(TsParam::Z1k) = TsStatus::Calculated; changed = true;
        }
        if (d.sizeIn <= 0.0 && d.Sd > 0.0) {
            // Estimate nominal frame inches cleanly from piston diameter
            double pistonIn = 2.0 * std::sqrt(d.Sd / M_PI) / 2.54;
            d.sizeIn = std::round(pistonIn * 1.2 * 2.0) * 0.5;
            st(TsParam::SizeIn) = TsStatus::Calculated; changed = true;
        }

        if (!changed) break;
    }

    if (d.fs > 0.0 && d.fs < 32.0 && d.sizeIn >= 10.0) d.type = QStringLiteral("SW");
    else if (d.fs > 300.0) d.type = QStringLiteral("T");
    else if (d.fs > 85.0 && d.sizeIn > 0.0 && d.sizeIn <= 6.5) d.type = QStringLiteral("M");
    else d.type = QStringLiteral("W");
}

ParseResult parseTSParameters(const std::vector<OcrLine>& lines, const QString& sourceNameHint) {
    ParseResult res;
    res.driver = TSDriver{};
    res.driver.manufacturer.clear();
    res.driver.model.clear();
    res.driver.type = QStringLiteral("W");
    res.driver.status = QStringLiteral("OCR");
    res.driver.sizeIn = 0.0;
    res.driver.Re = 0.0;
    res.driver.fs = 0.0;
    res.driver.Qms = 0.0;
    res.driver.Qes = 0.0;
    res.driver.Qts = 0.0;
    res.driver.Rms = 0.0;
    res.driver.Mms = 0.0;
    res.driver.Cms = 0.0;
    res.driver.Vas = 0.0;
    res.driver.Sd = 0.0;
    res.driver.BL = 0.0;
    res.driver.Pmax = 0.0;
    res.driver.Xmax = 0.0;
    res.driver.Beta = 0.0;
    res.driver.Z1k = 0.0;
    res.driver.Le = 0.0;

    std::vector<VisualRow> rows = buildVisualRows(lines);
    QStringList rawLines;
    for (const auto& r : rows) rawLines << r.joinedText();
    res.rawOcrText = rawLines.join(QChar('\n'));

    struct Candidate { double val = 0.0; int priority = -1; };
    std::map<SpecKind, Candidate> found;

    auto recordCandidate = [&](SpecKind kind, int prio, double rawVal, const QString& rawUnit) {
        if (rawVal <= 0.0) return;
        QString u = compactUnit(rawUnit);
        double conv = rawVal;
        int effPrio = prio;

        auto accept = [&](SpecKind k, double v, double mn, double mx) {
            if (v < mn || v > mx) return;
            auto it = found.find(k);
            if (it == found.end() || effPrio > it->second.priority) found[k] = {v, effPrio};
        };

        switch (kind) {
        case SpecKind::Fs:
            if (u == "khz") conv *= 1000.0;
            accept(SpecKind::Fs, conv, 5.0, 25000.0);
            break;
        case SpecKind::Znom:
            if (u == "khz" || u == "hz" || u == "mm" || u == "w") return;
            accept(SpecKind::Znom, conv, 0.5, 128.0);
            break;
        case SpecKind::Re:
            if (u == "khz" || u == "hz" || u == "mm" || u == "mh" || u == "w") return;
            accept(SpecKind::Re, conv, 0.2, 128.0);
            break;
        case SpecKind::Qms:
            accept(SpecKind::Qms, conv, 0.2, 50.0);
            break;
        case SpecKind::Qes:
            accept(SpecKind::Qes, conv, 0.03, 10.0);
            break;
        case SpecKind::Qts:
            accept(SpecKind::Qts, conv, 0.03, 10.0);
            break;
        case SpecKind::Vas:
            // Convert everything to Liters
            if (u == "m3") conv = rawVal * 1000.0;
            else if (u == "ft3" || u == "cuft" || u == "cf" || u == "ft") conv = rawVal * 28.3168466;
            else if (u == "in3" || u == "cuin" || u == "in") conv = rawVal * 0.016387064;
            else if (u == "cm3" || u == "cc" || u == "ml") conv = rawVal * 0.001;
            else if (u != "l" && u != "liter" && u != "liters" && u != "litre" && u != "litres" && u != "dm3") {
                if (rawVal < 0.02) conv = rawVal * 1000.0; // m^3
            }
            accept(SpecKind::Vas, conv, 0.01, 10000.0);
            break;
        case SpecKind::Sd:
            // Convert everything to cm^2
            if (u == "m2" || u == "sqm") conv = rawVal * 1e4;
            else if (u == "mm2" || u == "sqmm" || u == "mm") conv = rawVal * 0.01;
            else if (u == "in2" || u == "sqin" || u == "in") conv = rawVal * 6.4516;
            else if (u == "ft2" || u == "sqft" || u == "ft") conv = rawVal * 929.0304;
            else if (u != "cm2" && u != "sqcm" && u != "cm") {
                if (rawVal <= 2.0) conv = rawVal * 1e4; // m^2
            }
            accept(SpecKind::Sd, conv, 1.0, 10000.0);
            break;
        case SpecKind::Mms:
        case SpecKind::Mmd:
            if (kind == SpecKind::Mmd) effPrio -= 5;
            // Convert to grams
            if (u == "kg") conv = rawVal * 1000.0;
            else if (u == "mg") conv = rawVal * 0.001;
            else if (u == "oz") conv = rawVal * 28.3495;
            else if (u != "g" && u != "gr" && u != "gram" && u != "grams" && u != "gm") {
                if (rawVal < 0.3) conv = rawVal * 1000.0;
            }
            accept(SpecKind::Mms, conv, 0.01, 5000.0);
            break;
        case SpecKind::Cms:
            // Convert to mm/N
            if (u == "m/n") conv = rawVal * 1000.0;
            else if (u == "um/n" || u == "umn" || u == "micron/n") conv = rawVal * 0.001;
            else if (u == "cm/n") conv = rawVal * 10.0;
            else if (u != "mm/n" && u != "mmn") {
                if (rawVal >= 20.0) conv = rawVal * 0.001; // um/N
                else if (rawVal < 0.02) conv = rawVal * 1000.0; // m/N
            }
            accept(SpecKind::Cms, conv, 0.001, 50.0);
            break;
        case SpecKind::Rms:
            if (u == "w" || u == "watt" || u == "watts" || u == "kw") return;
            accept(SpecKind::Rms, conv, 0.01, 200.0);
            break;
        case SpecKind::BL:
            accept(SpecKind::BL, conv, 0.1, 150.0);
            break;
        case SpecKind::Le:
            // Convert to mH
            if (u == "h" || u == "henry") conv = rawVal * 1000.0;
            else if (u == "uh") conv = rawVal * 0.001;
            else if (u != "mh") {
                if (rawVal < 0.03) conv = rawVal * 1000.0;
            }
            accept(SpecKind::Le, conv, 0.001, 100.0);
            break;
        case SpecKind::Xmax:
            // Convert to mm
            if (u == "m") conv = rawVal * 1000.0;
            else if (u == "cm") conv = rawVal * 10.0;
            else if (u == "in" || u == "\"" || u == "inch" || u == "inches") conv = rawVal * 25.4;
            else if (u != "mm" && rawVal < 0.15) conv = rawVal * 1000.0;
            accept(SpecKind::Xmax, conv, 0.1, 250.0);
            break;
        case SpecKind::Pe:
        case SpecKind::PePeak:
            if (kind == SpecKind::PePeak) effPrio -= 10;
            if (u == "kw") conv = rawVal * 1000.0;
            else if (!u.isEmpty() && u != "w" && u != "watt" && u != "watts" && u != "rms" && u != "aes") return;
            accept(SpecKind::Pe, conv, 1.0, 25000.0);
            break;
        case SpecKind::SPL:
        case SpecKind::USPL:
            if (!u.isEmpty() && u != "db" && u != "dbspl") return;
            accept(kind, conv, 50.0, 150.0);
            break;
        case SpecKind::Dia:
            // Convert to inches
            if (u == "mm") conv = rawVal / 25.4;
            else if (u == "cm") conv = rawVal / 2.54;
            else if (u == "m") conv = rawVal / 0.0254;
            else if (u != "in" && u != "\"" && u != "inch" && u != "inches" && rawVal > 24.0) conv = rawVal / 25.4;
            accept(SpecKind::Dia, conv, 0.5, 36.0);
            break;
        case SpecKind::Dd:
            // Convert to cm for Sd = pi * (Dd/2)^2
            if (u == "mm") conv = rawVal * 0.1;
            else if (u == "m") conv = rawVal * 100.0;
            else if (u == "in" || u == "\"" || u == "inch" || u == "inches") conv = rawVal * 2.54;
            else if (u != "cm" && rawVal > 60.0) conv = rawVal * 0.1;
            accept(SpecKind::Dd, conv, 0.5, 100.0);
            break;
        case SpecKind::Z1k:
            accept(SpecKind::Z1k, conv, 0.5, 500.0);
            break;
        default:
            break;
        }
    };

    int firstSpecRowIdx = -1;
    QString brand, model, manufacturer;

    for (size_t ri = 0; ri < rows.size(); ++ri) {
        QString normRow = normalizeText(rows[ri].joinedText());
        auto grabMeta = [&](const QString& key, QString& dst) {
            if (!dst.isEmpty()) return;
            QRegularExpression re(QStringLiteral("(?:^|\\b)%1\\s*[:=]\\s*(.+)$").arg(key), QRegularExpression::CaseInsensitiveOption);
            auto m = re.match(normRow);
            if (m.hasMatch()) dst = m.captured(1).trimmed();
        };
        grabMeta(QStringLiteral("manufacturer"), manufacturer);
        grabMeta(QStringLiteral("brand"), brand);
        grabMeta(QStringLiteral("model"), model);
        grabMeta(QStringLiteral("part\\s*(?:#|no\\.?|number)"), model);
    }

    std::vector<std::vector<bool>> rowCellConsumed(rows.size());
    struct UnmatchedLabel { size_t ri = 0; size_t ci = 0; SpecKind kind = SpecKind::None; int priority = 0; };
    std::vector<UnmatchedLabel> unmatchedLabels;

    for (size_t ri = 0; ri < rows.size(); ++ri) {
        const auto& row = rows[ri];
        auto& cellConsumed = rowCellConsumed[ri];
        cellConsumed.assign(row.cells.size(), false);
        bool rowHadSpec = false;

        for (size_t ci = 0; ci < row.cells.size(); ++ci) {
            if (cellConsumed[ci]) continue;
            bool saw283 = false, saw1W = false;
            QString cleaned = stripTestConditions(row.cells[ci].norm, &saw283, &saw1W);
            auto matches = findSpecMatches(cleaned);
            if (matches.empty()) continue;

            rowHadSpec = true;
            if (firstSpecRowIdx < 0) firstSpecRowIdx = int(ri);

            for (size_t mi = 0; mi < matches.size(); ++mi) {
                const auto& m = matches[mi];
                SpecKind kind = m.kind;
                if (kind == SpecKind::SPL && saw283 && !saw1W) kind = SpecKind::USPL;

                int sliceEnd = (mi + 1 < matches.size()) ? matches[mi + 1].start : cleaned.length();
                ValueToken tok = extractFirstNumberAndUnit(cleaned.mid(m.end, sliceEnd - m.end).trimmed());
                if (tok.found) {
                    if (tok.unit.isEmpty() && mi + 1 == matches.size() && ci + 1 < row.cells.size()) {
                        QString nextCell = stripTestConditions(row.cells[ci + 1].norm);
                        if (findSpecMatches(nextCell).empty() && !extractFirstNumberAndUnit(nextCell).found) {
                            tok.unit = nextCell;
                            cellConsumed[ci + 1] = true;
                        }
                    }
                    recordCandidate(kind, m.priority + 10, tok.number, tok.unit);
                    cellConsumed[ci] = true;
                    continue;
                }

                bool matchedOnRow = false;
                if (mi + 1 == matches.size()) {
                    for (size_t ni = ci + 1; ni < row.cells.size(); ++ni) {
                        bool n283 = false, n1w = false;
                        QString nextNorm = stripTestConditions(row.cells[ni].norm, &n283, &n1w);
                        if (n283 && !n1w && kind == SpecKind::SPL) kind = SpecKind::USPL;
                        if (nextNorm == QStringLiteral("=") || nextNorm == QStringLiteral(":")) continue;

                        auto nextMatches = findSpecMatches(nextNorm);
                        if (!nextMatches.empty()) {
                            if (nextMatches.size() == 1 && nextMatches[0].kind == kind && !extractFirstNumberAndUnit(nextNorm).found) {
                                cellConsumed[ni] = true;
                                continue;
                            }
                            if (nextMatches.size() == 1 && nextMatches[0].kind == kind) {
                                ValueToken ntok = extractFirstNumberAndUnit(nextNorm.mid(nextMatches[0].end));
                                if (ntok.found) {
                                    recordCandidate(kind, m.priority + 10, ntok.number, ntok.unit);
                                    cellConsumed[ni] = true;
                                    matchedOnRow = true;
                                }
                            }
                            break;
                        }

                        ValueToken ntok = extractFirstNumberAndUnit(nextNorm);
                        if (ntok.found) {
                            if (ntok.unit.isEmpty() && ni + 1 < row.cells.size()) {
                                QString unitCand = stripTestConditions(row.cells[ni + 1].norm);
                                if (findSpecMatches(unitCand).empty() && !extractFirstNumberAndUnit(unitCand).found) {
                                    ntok.unit = unitCand;
                                    cellConsumed[ni + 1] = true;
                                }
                            }
                            recordCandidate(kind, m.priority + 10, ntok.number, ntok.unit);
                            cellConsumed[ni] = true;
                            matchedOnRow = true;
                            break;
                        }
                    }
                }
                if (!matchedOnRow && mi + 1 == matches.size()) {
                    cellConsumed[ci] = true;
                    unmatchedLabels.push_back({ri, ci, kind, m.priority + 5});
                }
            }
        }

        if (!rowHadSpec) {
            bool saw283 = false, saw1W = false;
            QString joined = stripTestConditions(normalizeText(row.joinedText()), &saw283, &saw1W);
            auto matches = findSpecMatches(joined);
            if (!matches.empty()) {
                if (firstSpecRowIdx < 0) firstSpecRowIdx = int(ri);
                for (size_t mi = 0; mi < matches.size(); ++mi) {
                    SpecKind kind = matches[mi].kind;
                    if (kind == SpecKind::SPL && saw283 && !saw1W) kind = SpecKind::USPL;
                    int sliceEnd = (mi + 1 < matches.size()) ? matches[mi + 1].start : joined.length();
                    ValueToken tok = extractFirstNumberAndUnit(joined.mid(matches[mi].end, sliceEnd - matches[mi].end));
                    if (tok.found) recordCandidate(kind, matches[mi].priority, tok.number, tok.unit);
                }
            }
        }
    }

    // Stacked header-over-value rows
    for (size_t ri = 0; ri + 1 < rows.size(); ++ri) {
        const auto& top = rows[ri];
        const auto& bot = rows[ri + 1];
        if (top.cells.size() < 2 || bot.cells.empty()) continue;

        bool topHasOnlyLabels = true;
        std::vector<std::pair<size_t, SpecKind>> topLabels;
        for (size_t ci = 0; ci < top.cells.size(); ++ci) {
            bool saw283 = false, saw1W = false;
            QString c = stripTestConditions(top.cells[ci].norm, &saw283, &saw1W);
            auto ms = findSpecMatches(c);
            if (ms.size() == 1 && !extractFirstNumberAndUnit(c).found) {
                SpecKind k = ms[0].kind;
                if (k == SpecKind::SPL && saw283 && !saw1W) k = SpecKind::USPL;
                topLabels.push_back({ci, k});
            } else if (extractFirstNumberAndUnit(c).found) {
                topHasOnlyLabels = false;
                break;
            }
        }
        if (!topHasOnlyLabels || topLabels.size() < 2) continue;

        for (const auto& [ci, kind] : topLabels) {
            double lcx = top.cells[ci].cx();
            double bestDist = 0.18;
            int bestIdx = -1;
            for (size_t bi = 0; bi < bot.cells.size(); ++bi) {
                if (!findSpecMatches(bot.cells[bi].norm).empty()) continue;
                double d = std::abs(bot.cells[bi].cx() - lcx);
                if (d < bestDist) { bestDist = d; bestIdx = int(bi); }
            }
            if (bestIdx >= 0) {
                ValueToken tok = extractFirstNumberAndUnit(bot.cells[size_t(bestIdx)].norm);
                if (tok.found) {
                    recordCandidate(kind, 18, tok.number, tok.unit);
                    rowCellConsumed[ri + 1][size_t(bestIdx)] = true;
                }
            }
        }
    }

    // Tall cells with value on immediate neighbor row
    for (const auto& ul : unmatchedLabels) {
        const auto& lRow = rows[ul.ri];
        const auto& lCell = lRow.cells[ul.ci];
        double lcy = lRow.y + lRow.height * 0.5;
        double maxDy = std::max(0.06, 2.5 * lRow.height);

        for (int delta : {1, -1}) {
            int nrInt = int(ul.ri) + delta;
            if (nrInt < 0 || nrInt >= int(rows.size())) continue;
            size_t nr = size_t(nrInt);
            const auto& vRow = rows[nr];
            double vcy = vRow.y + vRow.height * 0.5;
            if (std::abs(vcy - lcy) > maxDy) continue;

            bool neighborHasLabel = false;
            for (const auto& c : vRow.cells) {
                if (!findSpecMatches(stripTestConditions(c.norm)).empty()) { neighborHasLabel = true; break; }
            }
            if (neighborHasLabel) continue;

            for (size_t vi = 0; vi < vRow.cells.size(); ++vi) {
                if (rowCellConsumed[nr][vi]) continue;
                const auto& vc = vRow.cells[vi];
                if (vc.x + vc.width < lCell.x + lCell.width * 0.5) continue;
                ValueToken tok = extractFirstNumberAndUnit(stripTestConditions(vc.norm));
                if (tok.found) {
                    recordCandidate(ul.kind, ul.priority + (tok.unit.isEmpty() ? 0 : 3), tok.number, tok.unit);
                    rowCellConsumed[nr][vi] = true;
                    break;
                }
            }
        }
    }

    if (brand.isEmpty() && model.isEmpty()) {
        int limit = (firstSpecRowIdx > 0) ? std::min(firstSpecRowIdx, 4) : std::min(int(rows.size()), 3);
        for (int ri = 0; ri < limit; ++ri) {
            QString cand = rows[size_t(ri)].joinedText().trimmed();
            if (cand.size() < 3 || cand.size() > 80) continue;
            if (looksLikeGenericHeader(cand)) continue;
            if (!findSpecMatches(normalizeText(cand)).empty()) continue;
            if (cand.contains(QRegularExpression(QStringLiteral("^\\d+(?:[.,]\\d+)?\\s*(?:hz|ohm|w|db|mm)?$"),
                                                 QRegularExpression::CaseInsensitiveOption))) continue;
            int sp = cand.indexOf(' ');
            if (sp > 0) { brand = cand.left(sp).trimmed(); model = cand.mid(sp + 1).trimmed(); }
            else model = cand;
            break;
        }
    }

    if (brand.isEmpty() && model.isEmpty() && !sourceNameHint.trimmed().isEmpty()) {
        QString clean = sourceNameHint.trimmed();
        int sp = clean.indexOf(' ');
        if (sp > 0) { brand = clean.left(sp).trimmed(); model = clean.mid(sp + 1).trimmed(); }
        else model = clean;
    }

    TSDriver& d = res.driver;
    d.manufacturer = !manufacturer.isEmpty() ? manufacturer : brand;
    d.model = model;
    if (d.manufacturer.isEmpty()) d.manufacturer = QStringLiteral("OCR");
    if (d.model.isEmpty()) d.model = QStringLiteral("Imported Driver");

    auto assign = [&](TsParam p, double& field, double v) {
        field = v;
        res.status[static_cast<int>(p)] = TsStatus::Entered;
    };

    if (found.count(SpecKind::Dia)) assign(TsParam::SizeIn, d.sizeIn, found[SpecKind::Dia].val);
    if (found.count(SpecKind::Re)) assign(TsParam::Re, d.Re, found[SpecKind::Re].val);
    if (found.count(SpecKind::Fs)) assign(TsParam::Fs, d.fs, found[SpecKind::Fs].val);
    if (found.count(SpecKind::Qms)) assign(TsParam::Qms, d.Qms, found[SpecKind::Qms].val);
    if (found.count(SpecKind::Qes)) assign(TsParam::Qes, d.Qes, found[SpecKind::Qes].val);
    if (found.count(SpecKind::Qts)) assign(TsParam::Qts, d.Qts, found[SpecKind::Qts].val);
    if (found.count(SpecKind::Rms)) assign(TsParam::Rms, d.Rms, found[SpecKind::Rms].val);
    if (found.count(SpecKind::Mms)) assign(TsParam::Mms, d.Mms, found[SpecKind::Mms].val);
    if (found.count(SpecKind::Cms)) assign(TsParam::Cms, d.Cms, found[SpecKind::Cms].val);
    if (found.count(SpecKind::Vas)) assign(TsParam::Vas, d.Vas, found[SpecKind::Vas].val);
    if (found.count(SpecKind::Sd)) assign(TsParam::Sd, d.Sd, found[SpecKind::Sd].val);
    else if (found.count(SpecKind::Dd)) {
        double ddCm = found[SpecKind::Dd].val;
        assign(TsParam::Sd, d.Sd, M_PI * std::pow(ddCm * 0.5, 2));
    }
    if (found.count(SpecKind::BL)) assign(TsParam::BL, d.BL, found[SpecKind::BL].val);
    if (found.count(SpecKind::Pe)) assign(TsParam::Pmax, d.Pmax, found[SpecKind::Pe].val);
    if (found.count(SpecKind::Xmax)) assign(TsParam::Xmax, d.Xmax, found[SpecKind::Xmax].val);
    if (found.count(SpecKind::Le)) assign(TsParam::Le, d.Le, found[SpecKind::Le].val);
    if (found.count(SpecKind::Z1k)) assign(TsParam::Z1k, d.Z1k, found[SpecKind::Z1k].val);

    if (found.count(SpecKind::SPL)) res.spl1W = found[SpecKind::SPL].val;
    if (found.count(SpecKind::USPL)) res.spl283V = found[SpecKind::USPL].val;
    if (found.count(SpecKind::Znom)) res.zNom = found[SpecKind::Znom].val;

    fillTsUnknowns(d, res.status);

    if (d.fs <= 0.0) res.warnings << QStringLiteral("Missing Fs (resonant frequency).");
    if (d.Vas <= 0.0) res.warnings << QStringLiteral("Missing Vas (equivalent volume).");
    if (d.Qts <= 0.0) res.warnings << QStringLiteral("Missing Qts (or Qes + Qms).");

    return res;
}

ParseResult parseTSParametersFromText(const QString& text, const QString& sourceNameHint) {
    std::vector<OcrLine> lines;
    const QStringList raw = text.split(QRegularExpression(QStringLiteral("\r?\n")));
    int n = std::max(1, int(raw.size()));
    for (int i = 0; i < raw.size(); ++i) {
        QString t = raw[i].trimmed();
        if (t.isEmpty()) continue;
        OcrLine l;
        l.text = t;
        l.x = 0.05;
        l.y = double(i) / double(n);
        l.width = 0.9;
        l.height = 0.8 / double(n);
        l.confidence = 1.0f;
        lines.push_back(std::move(l));
    }
    return parseTSParameters(lines, sourceNameHint);
}

} // namespace vtx::ocr
