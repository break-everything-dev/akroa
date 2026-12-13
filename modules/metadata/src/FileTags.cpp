// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/metadata/FileTags.h>

namespace dogear::metadata {

int FileTags::preferredPictureIndex() const
{
    for (qsizetype i = 0; i < pictures.size(); ++i) {
        if (pictures.at(i).pictureType == EmbeddedPicture::FrontCover)
            return int(i);
    }
    for (qsizetype i = 0; i < pictures.size(); ++i) {
        const int type = pictures.at(i).pictureType;
        if (type == EmbeddedPicture::Other || type == EmbeddedPicture::Untyped)
            return int(i);
    }
    return pictures.isEmpty() ? -1 : 0;
}

QStringList FileTags::rawValues(const QString &key) const
{
    QStringList out;
    for (const RawTag &tag : raw) {
        if (tag.key.compare(key, Qt::CaseInsensitive) == 0)
            out.append(tag.value);
    }
    return out;
}

} // namespace dogear::metadata
