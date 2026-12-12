// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/core/Text.h>

#include <algorithm>
#include <array>

namespace dogear::text {

QString formatClock(qint64 milliseconds)
{
    const qint64 totalSeconds = std::max<qint64>(0, milliseconds) / 1000;
    const qint64 hours = totalSeconds / 3600;
    const qint64 minutes = (totalSeconds % 3600) / 60;
    const qint64 seconds = totalSeconds % 60;

    if (hours > 0) {
        return QStringLiteral("%1:%2:%3")
            .arg(hours)
            .arg(minutes, 2, 10, QLatin1Char('0'))
            .arg(seconds, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2").arg(minutes).arg(seconds, 2, 10, QLatin1Char('0'));
}

QString sortKey(const QString &title)
{
    static constexpr std::array articles = {
        QLatin1StringView{"the "}, QLatin1StringView{"a "},   QLatin1StringView{"an "},
        QLatin1StringView{"le "},  QLatin1StringView{"la "},  QLatin1StringView{"les "},
        QLatin1StringView{"l'"},   QLatin1StringView{"der "}, QLatin1StringView{"die "},
        QLatin1StringView{"das "}, QLatin1StringView{"el "},  QLatin1StringView{"los "},
        QLatin1StringView{"las "}, QLatin1StringView{"il "},  QLatin1StringView{"lo "},
    };

    const QString folded = title.simplified().toCaseFolded();
    for (const QLatin1StringView article : articles) {
        if (folded.startsWith(article) && folded.size() > article.size())
            return folded.mid(article.size());
    }
    return folded;
}

int naturalCompare(const QString &left, const QString &right)
{
    // Hand-rolled rather than QCollator's numeric mode: the result must not
    // depend on the process locale (QCollator ignores numeric mode in the "C"
    // locale), because track order is derived from it.
    qsizetype i = 0;
    qsizetype j = 0;
    while (i < left.size() && j < right.size()) {
        if (left.at(i).isDigit() && right.at(j).isDigit()) {
            // Compare two runs of digits by numeric value without overflow:
            // ignore leading zeros, then the longer run is the larger number.
            while (i < left.size() && left.at(i).digitValue() == 0)
                ++i;
            while (j < right.size() && right.at(j).digitValue() == 0)
                ++j;
            qsizetype endLeft = i;
            qsizetype endRight = j;
            while (endLeft < left.size() && left.at(endLeft).isDigit())
                ++endLeft;
            while (endRight < right.size() && right.at(endRight).isDigit())
                ++endRight;

            const qsizetype lengthLeft = endLeft - i;
            const qsizetype lengthRight = endRight - j;
            if (lengthLeft != lengthRight)
                return lengthLeft < lengthRight ? -1 : 1;
            for (qsizetype k = 0; k < lengthLeft; ++k) {
                const int digitLeft = left.at(i + k).digitValue();
                const int digitRight = right.at(j + k).digitValue();
                if (digitLeft != digitRight)
                    return digitLeft < digitRight ? -1 : 1;
            }
            i = endLeft;
            j = endRight;
            continue;
        }

        const QChar foldedLeft = left.at(i).toCaseFolded();
        const QChar foldedRight = right.at(j).toCaseFolded();
        if (foldedLeft != foldedRight)
            return foldedLeft < foldedRight ? -1 : 1;
        ++i;
        ++j;
    }

    if (i < left.size())
        return 1;
    if (j < right.size())
        return -1;
    // Equal apart from case or zero padding: fall back to a plain comparison
    // so the order is total and stable ("01" sorts before "1").
    return left.compare(right);
}

void naturalSort(QStringList &names)
{
    std::sort(names.begin(), names.end(), [](const QString &left, const QString &right) {
        return naturalCompare(left, right) < 0;
    });
}

} // namespace dogear::text
