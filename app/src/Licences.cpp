// SPDX-License-Identifier: MIT
#include "Licences.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QVariantMap>

using namespace Qt::StringLiterals;

namespace akroa::app {

namespace {

const QString Folder = QStringLiteral(":/akroa/licences/");
/// A line at least this long was ended by the margin, not by its author.
constexpr int FullLine = 55;

QByteArray read(const QString &fileName)
{
    QFile file(Folder + fileName);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

QVariantList Licences::components(const QString &platform)
{
    QVariantList list;
    const QJsonArray all = QJsonDocument::fromJson(read(u"components.json"_s))
                               .object()
                               .value("components"_L1)
                               .toArray();
    for (const QJsonValue &value : all) {
        const QJsonObject component = value.toObject();
        const QJsonArray platforms = component.value("platforms"_L1).toArray();
        if (platforms.isEmpty() || platforms.contains(platform))
            list.append(component.toVariantMap());
    }
    return list;
}

QStringList Licences::text(const QString &fileName)
{
    QStringList paragraphs;
    // Names come from components.json; nothing else may be read this way.
    if (fileName.contains(u'/'))
        return paragraphs;
    static const QRegularExpression blankLines(u"\\n[ \\t]*\\n\\s*?(?=\\S|[ \\t]+\\S)"_s);
    const QStringList parts =
        QString::fromUtf8(read(fileName)).split(blankLines, Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        const QString paragraph = joinLines(part);
        if (!paragraph.isEmpty())
            paragraphs.append(paragraph);
    }
    return paragraphs;
}

QString Licences::joinLines(const QString &paragraph)
{
    static const QRegularExpression listItem(
        u"^([-*•]|\\(?[0-9a-zA-Z]{1,3}[.)]|Copyright|\\(c\\)|©)(\\s|$)"_s,
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rule(u"^[=\\-*_]{8,}$"_s);
    QString joined;
    qsizetype previousLength = 0;
    const QStringList lines = paragraph.split(u'\n');
    for (const QString &raw : lines) {
        const QString line = raw.simplified();
        if (line.isEmpty() || rule.match(line).hasMatch())
            continue;
        if (!joined.isEmpty()) {
            const bool continues = previousLength >= FullLine && !listItem.match(line).hasMatch();
            joined += continues ? u' ' : u'\n';
        }
        joined += line;
        previousLength = raw.trimmed().size();
    }
    return joined;
}

} // namespace akroa::app
