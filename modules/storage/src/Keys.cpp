// SPDX-License-Identifier: GPL-3.0-or-later
#include "Keys.h"

#include <QStringList>

namespace dogear::storage::detail {

QString nameKey(const QString &text)
{
    const QString decomposed = text.normalized(QString::NormalizationForm_KD);
    QString key;
    key.reserve(decomposed.size());
    for (const QChar character : decomposed) {
        if (character.category() != QChar::Mark_NonSpacing)
            key.append(character);
    }
    return key.toCaseFolded().simplified();
}

QString likeEscaped(const QString &key)
{
    QString escaped;
    escaped.reserve(key.size());
    for (const QChar character : key) {
        if (character == u'\\' || character == u'%' || character == u'_')
            escaped.append(u'\\');
        escaped.append(character);
    }
    return escaped;
}

QString placeholders(qsizetype count)
{
    QStringList marks;
    marks.reserve(count);
    for (qsizetype i = 0; i < count; ++i)
        marks.append(QStringLiteral("?"));
    return marks.join(QStringLiteral(", "));
}

} // namespace dogear::storage::detail
