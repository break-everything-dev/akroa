// SPDX-License-Identifier: MIT
#include "BackupService.h"

#include "AppBackend.h"
#include "AppContext.h"
#include "Logging.h"
#include "SettingsStore.h"

#include <akroa/core/ports/Clock.h>
#include <akroa/core/ports/FileAccess.h>
#include <akroa/platform/DocumentExport.h>
#include <akroa/storage/AppStateRepository.h>
#include <akroa/storage/Database.h>

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QThread>

#include <chrono>

using namespace Qt::StringLiterals;

namespace akroa::app {

namespace {

constexpr QLatin1StringView SettingsKey{"backup.settings"};
constexpr QLatin1StringView DatabaseName{"akroa.sqlite"};
constexpr QLatin1StringView SqliteHeader{"SQLite format 3"};
constexpr QLatin1StringView StampFormat{"yyyyMMdd-HHmmss"};
constexpr QLatin1StringView WeeklyPrefix{"akroa-weekly-"};
constexpr QLatin1StringView BeforeRestorePrefix{"before-restore-"};
constexpr int BeforeRestoreCopies = 2;
constexpr int DaysBetweenBackups = 7;
constexpr qint64 CopyChunkBytes = 1024 * 1024;
constexpr std::chrono::hours WeeklyCheckInterval{6};

QString backupsDirectory(const QString &dataDirectory)
{
    return QDir(dataDirectory).filePath(u"backups"_s);
}

QString restoreDirectory(const QString &dataDirectory)
{
    return QDir(dataDirectory).filePath(u"restore"_s);
}

void removeDatabaseFiles(const QString &file)
{
    for (const QLatin1StringView suffix : {""_L1, "-wal"_L1, "-shm"_L1})
        QFile::remove(file + suffix);
}

/// Newest first; the names carry the time.
QStringList copiesNamed(const QString &directory, QLatin1StringView prefix)
{
    return QDir(directory).entryList({prefix + u"*.sqlite"_s}, QDir::Files,
                                     QDir::Name | QDir::Reversed);
}

void keepNewest(const QString &directory, QLatin1StringView prefix, int count)
{
    const QStringList copies = copiesNamed(directory, prefix);
    for (const QString &old : copies.mid(count))
        QFile::remove(QDir(directory).filePath(old));
}

Result<void> copyBytes(QIODevice &from, QIODevice &to)
{
    while (!from.atEnd()) {
        const QByteArray chunk = from.read(CopyChunkBytes);
        if (chunk.isEmpty())
            return makeError(ErrorCode::Io, from.errorString());
        if (to.write(chunk) != chunk.size())
            return makeError(ErrorCode::Io, to.errorString());
    }
    return ok();
}

/// A snapshot of @p database with the settings inside, as the new @p file.
Result<void> writeSnapshot(const storage::Database &database, const QByteArray &settings,
                           const QString &file)
{
    removeDatabaseFiles(file);
    if (auto written = database.snapshotTo(file); !written)
        return written;
    storage::DatabaseConfig config;
    config.filePath = file;
    config.startupCheck = storage::IntegrityCheck::None; // snapshotTo() has just checked it
    auto copy = storage::Database::open(config);
    if (!copy)
        return copy.error();
    if (auto stored = storage::AppStateRepository(*copy.value())
                          .set(SettingsKey, QString::fromUtf8(settings));
        !stored)
        return stored;
    return copy.value()->checkpoint(); // everything in the one file
}

Result<QString> copyToFile(const QString &source, const QString &target)
{
    QFile from(source);
    QSaveFile to(target); // the old file stays until the new one is complete
    if (!from.open(QIODevice::ReadOnly))
        return makeError(ErrorCode::Io, from.errorString());
    if (!to.open(QIODevice::WriteOnly))
        return makeError(ErrorCode::PermissionDenied, to.errorString());
    if (auto copied = copyBytes(from, to); !copied)
        return copied.error();
    if (!to.commit())
        return makeError(ErrorCode::Io, to.errorString());
    return QDir::toNativeSeparators(target);
}

Result<QString> copyToDocument(const QString &source, const QUrl &folder, const QString &name)
{
    QFile from(source);
    if (!from.open(QIODevice::ReadOnly))
        return makeError(ErrorCode::Io, from.errorString());
    auto created = platform::DocumentExport::create(folder, name, u"application/vnd.sqlite3"_s);
    if (!created)
        return created.error();
    const Result<void> copied = copyBytes(from, *created.value().device);
    created.value().device->close();
    if (!copied) {
        (void)platform::DocumentExport::removeCreated(created.value().url);
        return copied.error();
    }
    return name;
}

Result<QString> stage(const FileAccess &files, const QUrl &source, const QString &directory)
{
    QDir(directory).removeRecursively();
    if (!QDir().mkpath(directory))
        return makeError(ErrorCode::Io, u"cannot create the restore directory"_s);
    const QString incoming = QDir(directory).filePath(u"incoming.sqlite"_s);
    {
        auto from = files.openRead(source);
        if (!from)
            return from.error();
        QFile to(incoming);
        if (!to.open(QIODevice::WriteOnly))
            return makeError(ErrorCode::Io, to.errorString());
        const QByteArray header = from.value()->read(SqliteHeader.size());
        if (header != QByteArrayView(SqliteHeader.data(), SqliteHeader.size()))
            return makeError(ErrorCode::Corrupt, u"not a backup file"_s);
        if (to.write(header) != header.size())
            return makeError(ErrorCode::Io, to.errorString());
        if (auto copied = copyBytes(*from.value(), to); !copied)
            return copied.error();
    }
    // Opening the copy checks that it is Akroa's and healthy, and brings an
    // older one up to date.
    storage::DatabaseConfig config;
    config.filePath = incoming;
    config.startupCheck = storage::IntegrityCheck::Full;
    auto database = storage::Database::open(config);
    if (!database)
        return database.error();
    if (auto done = database.value()->checkpoint(); !done)
        return done.error();
    database.value().reset();
    if (!QFile::rename(incoming, QDir(directory).filePath(DatabaseName)))
        return makeError(ErrorCode::Io, u"cannot keep the checked copy"_s);
    return QString();
}

} // namespace

BackupService::BackupService(AppContext &context, QObject *parent)
    : QObject(parent)
    , m_context(context)
{
    connect(&context.settings(), &SettingsStore::changed, this, [this](const QString &key) {
        if (key == "data/scheduledBackup"_L1)
            runWeekly();
    });
    m_weekly.setInterval(WeeklyCheckInterval);
    connect(&m_weekly, &QTimer::timeout, this, &BackupService::runWeekly);
    m_weekly.start();
    QTimer::singleShot(0, this, &BackupService::runWeekly);
}

BackupService::~BackupService()
{
    if (m_worker) {
        m_worker->wait();
        delete m_worker;
    }
}

QString BackupService::suggestedName() const
{
    return u"akroa-backup-%1.sqlite"_s.arg(m_context.clock().nowUtc().toString(StampFormat));
}

QByteArray BackupService::settingsJson() const
{
    return QJsonDocument(QJsonObject::fromVariantMap(m_context.settings().changedValues()))
        .toJson(QJsonDocument::Compact);
}

void BackupService::start(std::function<Result<QString>()> work, Done done)
{
    if (m_worker) {
        done(makeError(ErrorCode::Conflict, u"a backup is being written or read"_s));
        return;
    }
    auto outcome = std::make_shared<std::optional<Result<QString>>>();
    m_worker = QThread::create([work = std::move(work), outcome]() { *outcome = work(); });
    m_worker->setObjectName(u"akroa-backup"_s);
    connect(m_worker, &QThread::finished, this, [this, outcome, done = std::move(done)]() {
        m_worker->wait();
        delete m_worker;
        m_worker = nullptr;
        done(outcome->value_or(makeError(ErrorCode::Unknown, u"the backup job did not run"_s)));
    });
    m_worker->start();
}

void BackupService::writeTo(const QUrl &target, Done done)
{
    const bool toDocuments = platform::DocumentExport::canExportTo(target);
    if (!toDocuments && !target.isLocalFile()) {
        done(makeError(ErrorCode::InvalidArgument, u"not a place for a file"_s));
        return;
    }
    const storage::Database *database = &m_context.database();
    const QString snapshot = QDir(m_context.dataDirectory()).filePath(u"backup.part"_s);
    start(
        [database, settings = settingsJson(), snapshot, target, toDocuments,
         name = suggestedName()]() -> Result<QString> {
            Result<QString> written = QString();
            if (auto made = writeSnapshot(*database, settings, snapshot); !made)
                written = made.error();
            else
                written = toDocuments ? copyToDocument(snapshot, target, name)
                                      : copyToFile(snapshot, target.toLocalFile());
            removeDatabaseFiles(snapshot);
            return written;
        },
        std::move(done));
}

void BackupService::stageRestore(const QUrl &source, Done done)
{
    const FileAccess *files = &m_context.files();
    const QString directory = restoreDirectory(m_context.dataDirectory());
    start(
        [files, source, directory]() -> Result<QString> {
            Result<QString> staged = stage(*files, source, directory);
            if (!staged)
                QDir(directory).removeRecursively();
            return staged;
        },
        std::move(done));
}

Result<bool> BackupService::applyStagedRestore(const QString &dataDirectory, const Clock &clock)
{
    const QString directory = restoreDirectory(dataDirectory);
    const QString staged = QDir(directory).filePath(DatabaseName);
    if (!QFile::exists(staged))
        return false;
    const QString live = QDir(dataDirectory).filePath(DatabaseName);
    const QString backups = backupsDirectory(dataDirectory);
    const QString kept = QDir(backups).filePath(
        BeforeRestorePrefix + clock.nowUtc().toString(StampFormat) + u".sqlite"_s);
    bool saved = !QFile::exists(live);
    if (!saved && QDir().mkpath(backups)) {
        storage::DatabaseConfig config;
        config.filePath = live;
        config.startupCheck = storage::IntegrityCheck::None;
        if (auto old = storage::Database::open(config))
            saved = old.value()->snapshotTo(kept).ok();
        if (!saved) // unreadable or from a newer Akroa: keep it as it is
            saved = !QFile::exists(live) || QFile::copy(live, kept);
    }
    if (!saved)
        return makeError(ErrorCode::Io, u"the current database could not be kept"_s);
    removeDatabaseFiles(live);
    if (!QFile::rename(staged, live)) {
        QFile::copy(kept, live);
        return makeError(ErrorCode::Io, u"the backup could not be put in place"_s);
    }
    QDir(directory).removeRecursively();
    keepNewest(backups, BeforeRestorePrefix, BeforeRestoreCopies);
    qCInfo(lcApp) << "A backup was restored";
    return true;
}

void BackupService::applyRestoredSettings(storage::AppStateRepository &state,
                                          SettingsStore &settings)
{
    const auto stored = state.value(SettingsKey);
    if (!stored || !stored.value())
        return;
    settings.resetAll();
    const QVariantMap values =
        QJsonDocument::fromJson(stored.value()->toString().toUtf8()).object().toVariantMap();
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        if (auto set = settings.setValue(it.key(), it.value()); !set)
            qCInfo(lcApp) << "Not restored:" << set.error().message;
    }
    (void)state.remove(SettingsKey);
}

void BackupService::runWeekly()
{
    if (!m_context.settings().value(u"data/scheduledBackup"_s).toBool() || m_worker)
        return;
    const QString directory = backupsDirectory(m_context.dataDirectory());
    const QDateTime now = m_context.clock().nowUtc();
    const QString newest = copiesNamed(directory, WeeklyPrefix).value(0);
    QDateTime last =
        QDateTime::fromString(newest.mid(WeeklyPrefix.size(), StampFormat.size()), StampFormat);
    last.setTimeSpec(Qt::UTC);
    if (last.isValid() && last <= now && last.daysTo(now) < DaysBetweenBackups)
        return;
    const QString file =
        QDir(directory).filePath(WeeklyPrefix + now.toString(StampFormat) + u".sqlite"_s);
    const storage::Database *database = &m_context.database();
    start(
        [database, settings = settingsJson(), directory, file]() -> Result<QString> {
            if (!QDir().mkpath(directory))
                return makeError(ErrorCode::Io, u"cannot create the backup directory"_s);
            if (auto written = writeSnapshot(*database, settings, file); !written) {
                removeDatabaseFiles(file);
                return written.error();
            }
            keepNewest(directory, WeeklyPrefix, WeeklyCopies);
            return file;
        },
        [this](const Result<QString> &written) {
            if (written)
                return;
            qCWarning(lcApp) << "The weekly backup failed:" << written.error();
            m_context.appBackend()->post(qmlenums::NoticeKind::Warning,
                                         tr("The weekly backup could not be written."));
        });
}

} // namespace akroa::app
