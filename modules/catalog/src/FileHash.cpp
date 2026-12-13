// SPDX-License-Identifier: GPL-3.0-or-later
#include "FileHash.h"

#include <QFile>

namespace dogear::catalog {

using namespace Qt::StringLiterals;

Result<QByteArray> hashFileHex(const QString &path, QCryptographicHash::Algorithm algorithm,
                               const std::atomic_bool *stop)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return makeError(ErrorCode::Io, u"cannot read the file to verify it"_s);
    QCryptographicHash hash(algorithm);
    while (!file.atEnd()) {
        if (stop && stop->load())
            return makeError(ErrorCode::Cancelled, u"cancelled"_s);
        const QByteArray chunk = file.read(FileChunkBytes);
        if (chunk.isEmpty() && file.error() != QFileDevice::NoError)
            return makeError(ErrorCode::Io, u"reading the file failed"_s);
        hash.addData(chunk);
    }
    return hash.result().toHex();
}

} // namespace dogear::catalog
