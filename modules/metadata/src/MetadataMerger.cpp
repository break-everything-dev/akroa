// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/metadata/MetadataMerger.h>

#include "Logging.h"

#include <QMap>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <functional>

using namespace Qt::StringLiterals;

namespace dogear::metadata {

namespace {

using normalize::PersonName;

// Research §6.5 field thresholds.
constexpr double AcceptThreshold = 0.70;
constexpr double KeepThreshold = 0.40;
constexpr double ConflictRatio = 0.80;
// §6.6 rule 4: a series pattern inside a title is the weakest series signal.
constexpr double TitlePatternSeriesWeight = 0.45;
constexpr double SplitNarratorWeight = 0.50;
constexpr double ChapterListConfidence = 0.90;
constexpr double FileBoundaryConfidence = 0.60;
constexpr qint64 ChapterOverrunToleranceMs = 2000;

struct Vote {
    QString key; ///< Normalised value; equal keys support each other.
    QString text;
    QStringList items;
    SeriesMembership series;
    int number = 0;
    double weight = 0.0;
    MetadataSource source = MetadataSource::Inferred;
    EvidenceKind kind = EvidenceKind::PathPattern;
    int family = 0;
    int order = 0; ///< Position in the deterministic evidence order.
    bool fromTitlePattern = false;
};

struct Outcome {
    bool accepted = false;
    Vote best;
    double confidence = 0.0;
    MetadataSource source = MetadataSource::Inferred;
    bool uncertain = false;
    bool conflicted = false;
    QList<EvidenceKind> kinds; ///< Kinds supporting the winner.
};

struct Group {
    QString key;
    QMap<int, double> familyMax;
    Vote best;
    bool hasBest = false;
    MetadataSource source = MetadataSource::Inferred;
    double confidence = 0.0;
    QList<EvidenceKind> kinds;
};

bool strongerVote(const Vote &a, const Vote &b)
{
    if (a.weight != b.weight)
        return a.weight > b.weight;
    if (a.source != b.source)
        return int(a.source) < int(b.source);
    return a.order < b.order;
}

/// Groups equal values, combines families (1 − Π(1 − w)) and ranks groups:
/// accepted before not accepted, then stronger source, confidence, key.
Outcome decide(const QList<Vote> &votes)
{
    QMap<QString, Group> groups;
    for (const Vote &v : votes) {
        if (v.weight <= 0.0 || v.key.isEmpty())
            continue;
        Group &g = groups[v.key];
        g.key = v.key;
        double &familyWeight = g.familyMax[v.family];
        familyWeight = std::max(familyWeight, std::min(v.weight, 1.0));
        if (!g.hasBest || strongerVote(v, g.best)) {
            g.best = v;
            g.hasBest = true;
        }
        g.source = std::min(g.source, v.source,
                            [](MetadataSource a, MetadataSource b) { return int(a) < int(b); });
        if (!g.kinds.contains(v.kind))
            g.kinds.append(v.kind);
    }
    QList<Group> ranked;
    for (Group g : std::as_const(groups)) {
        double miss = 1.0;
        for (const double w : std::as_const(g.familyMax))
            miss *= 1.0 - w;
        g.confidence = 1.0 - miss;
        ranked.append(g);
    }
    std::sort(ranked.begin(), ranked.end(), [](const Group &a, const Group &b) {
        const bool aAccepted = a.confidence >= AcceptThreshold;
        const bool bAccepted = b.confidence >= AcceptThreshold;
        if (aAccepted != bAccepted)
            return aAccepted;
        if (a.source != b.source)
            return int(a.source) < int(b.source);
        if (a.confidence != b.confidence)
            return a.confidence > b.confidence;
        return a.key < b.key;
    });

    Outcome out;
    if (ranked.isEmpty())
        return out;
    const Group &winner = ranked.first();
    out.best = winner.best;
    out.confidence = winner.confidence;
    out.source = winner.source;
    out.kinds = winner.kinds;
    out.accepted = winner.confidence >= KeepThreshold || winner.source == MetadataSource::User;
    out.uncertain = winner.confidence < AcceptThreshold;
    out.conflicted =
        ranked.size() > 1 && ranked.at(1).confidence >= ConflictRatio * winner.confidence;
    return out;
}

Vote voteFrom(const Evidence &e, int order, const QString &weightField)
{
    Vote v;
    v.weight = weightOf(e, weightField);
    v.source = e.source;
    v.kind = e.kind;
    v.family = familyOf(e.kind);
    v.order = order;
    return v;
}

QStringList normalizedPeople(const QStringList &raw, bool dropProducers)
{
    QStringList out;
    QSet<QString> seen;
    for (const QString &value : raw) {
        for (const PersonName &p : normalize::splitPeople(value)) {
            const QString key = normalize::personKey(p.name);
            if (seen.contains(key) || (dropProducers && normalize::isProducerName(p.name)))
                continue;
            seen.insert(key);
            out.append(p.name);
        }
    }
    return out;
}

QString peopleKey(const QStringList &names)
{
    QStringList keys;
    for (const QString &name : names)
        keys.append(normalize::personKey(name));
    keys.sort();
    return keys.join(u'|');
}

QStringList cleanGenres(const QStringList &raw)
{
    QStringList out;
    for (const QString &value : raw) {
        for (const QString &g : normalize::splitGenres(value)) {
            if (!normalize::isMediaKindGenre(g) && !out.contains(g, Qt::CaseInsensitive))
                out.append(g);
        }
    }
    return out;
}

QString listKey(const QStringList &items)
{
    QStringList keys;
    for (const QString &item : items)
        keys.append(normalize::simplify(item).toCaseFolded());
    keys.sort();
    return keys.join(u'|');
}

QString sequenceKey(const QString &sequence)
{
    return normalize::normalizeSequence(sequence).toCaseFolded();
}

/// A stable order for evidence, so input order never changes the result.
QString evidenceSortKey(const Evidence &e)
{
    QStringList parts{QString::number(int(e.source)),
                      QString::number(int(e.kind)),
                      e.locator,
                      e.title,
                      e.subtitle,
                      e.authors.join(u'|'),
                      e.narrators.join(u'|'),
                      QString::number(e.year),
                      e.publisher,
                      e.language,
                      e.description.left(64)};
    for (const SeriesMembership &s : e.series)
        parts.append(s.name + u'#' + s.sequence);
    return parts.join(QChar(0x1F));
}

bool isDiscLabel(const QString &title)
{
    static const QRegularExpression disc(uR"(^(?:disc|disk|cd|part)\s*\d{1,3}$)"_s,
                                         QRegularExpression::CaseInsensitiveOption);
    return disc.match(normalize::simplify(title)).hasMatch();
}

bool isPathKind(EvidenceKind kind)
{
    return kind == EvidenceKind::PathLayout || kind == EvidenceKind::PathPattern;
}

/// §6.6 rules 2 and 3, applied to the evidence before voting.
void applyTagVersusPathRules(QList<Evidence> &evidence)
{
    for (Evidence &tag : evidence) {
        if (tag.kind != EvidenceKind::TagGeneric)
            continue;
        for (const Evidence &path : std::as_const(evidence)) {
            if (!isPathKind(path.kind))
                continue;
            // Rule 2: album artist lists the folder author plus others.
            const QStringList pathAuthors = normalizedPeople(path.authors, true);
            const QStringList tagAuthors = normalizedPeople(tag.authors, false);
            QSet<QString> pathKeys;
            for (const QString &a : pathAuthors)
                pathKeys.insert(normalize::personKey(a));
            QStringList kept;
            QStringList extra;
            for (const QString &a : tagAuthors)
                (pathKeys.contains(normalize::personKey(a)) ? kept : extra).append(a);
            if (!pathKeys.isEmpty() && kept.size() == pathKeys.size() && !extra.isEmpty()) {
                tag.authors = kept;
                if (tag.narrators.isEmpty()) {
                    tag.narrators = extra;
                    tag.fieldWeights.insert(QString(field::Narrators), SplitNarratorWeight);
                }
            }
            // Rule 3: the album is a disc label or a truncated prefix of the folder title.
            if (!tag.title.isEmpty() && !path.title.isEmpty()) {
                const QString t = normalize::titleKey(tag.title);
                const QString p = normalize::titleKey(path.title);
                const bool truncated =
                    p.size() > t.size() && p.startsWith(t) && p.at(t.size()) != u' ';
                if (truncated || isDiscLabel(tag.title))
                    tag.title.clear();
            }
        }
    }
}

class Merger
{
public:
    explicit Merger(const MergeInput &input)
        : m_input(input)
        , m_evidence(input.evidence)
    {
        std::stable_sort(m_evidence.begin(), m_evidence.end(),
                         [](const Evidence &a, const Evidence &b) {
                             return evidenceSortKey(a) < evidenceSortKey(b);
                         });
        applyTagVersusPathRules(m_evidence);
        for (const FieldProvenance &p : input.currentProvenance)
            m_current.insert(p.field, p);
        m_result.book = input.current;
        if (input.durationMs > 0)
            m_result.book.durationMs = input.durationMs;
    }

    MergeResult run()
    {
        resolveText(field::Title, &Book::title, [](const Evidence &e) { return e.title; });
        resolveText(field::Subtitle, &Book::subtitle, [](const Evidence &e) { return e.subtitle; });
        resolveText(field::Description, &Book::description,
                    [](const Evidence &e) { return e.description.trimmed(); });
        resolveText(field::Publisher, &Book::publisher,
                    [](const Evidence &e) { return normalize::simplify(e.publisher); });
        resolveText(field::Language, &Book::language, [](const Evidence &e) {
            const QString code = normalize::languageCode(e.language);
            return code.isEmpty() ? normalize::simplify(e.language) : code;
        });
        resolveYear();
        resolvePeople();
        resolveSeries();
        resolveTags();
        resolveIds();
        resolveChapters();
        finish();
        return m_result;
    }

private:
    bool isLocked(const QString &field) const
    {
        const auto it = m_current.constFind(field);
        return it != m_current.constEnd() && it->locked;
    }

    /// Keeps the stored value when it is locked, or when it came from a
    /// stronger source than the new winner (OB-16).
    bool keepsCurrent(const QString &field, const Outcome &o) const
    {
        const auto it = m_current.constFind(field);
        if (it == m_current.constEnd())
            return false;
        if (it->locked)
            return true;
        return !o.accepted
            || (int(it->source) < int(o.source) && it->confidence >= AcceptThreshold);
    }

    /// Records the outcome; false when the current value stays.
    bool adopt(const QString &field, const Outcome &o)
    {
        if (keepsCurrent(field, o)) {
            m_result.provenance.append(m_current.value(field));
            return false;
        }
        if (!o.accepted)
            return false;
        m_result.provenance.append(FieldProvenance{field, o.source, o.confidence, false});
        if (o.uncertain)
            m_result.uncertain.append(field);
        // Differing free-text descriptions are normal, not a conflict to review.
        if (o.conflicted && field != field::Description)
            m_result.conflicted.append(field);
        return true;
    }

    void resolveText(QLatin1StringView field, QString Book::*member,
                     const std::function<QString(const Evidence &)> &valueOf)
    {
        QList<Vote> votes;
        for (qsizetype i = 0; i < m_evidence.size(); ++i) {
            const Evidence &e = m_evidence.at(i);
            QString text = valueOf(e);
            if (field == field::Title || field == field::Subtitle) {
                const normalize::CleanTitle clean = normalize::cleanTitle(text);
                text = clean.title;
                if (field == field::Title && !clean.series.isEmpty())
                    m_titleSeries.append({clean.series, clean.sequence, e.confidence, e, int(i)});
            }
            if (text.isEmpty() || normalize::isPlaceholder(text))
                continue;
            Vote v = voteFrom(e, int(i), QString(field));
            v.text = text;
            v.key = field == field::Title ? normalize::titleKey(text)
                                          : normalize::simplify(text).toCaseFolded();
            votes.append(v);
        }
        const Outcome o = decide(votes);
        if (adopt(QString(field), o))
            m_result.book.*member = o.best.text;
    }

    void resolveYear()
    {
        QList<Vote> votes;
        for (qsizetype i = 0; i < m_evidence.size(); ++i) {
            const Evidence &e = m_evidence.at(i);
            if (e.year <= 0)
                continue;
            Vote v = voteFrom(e, int(i), QString(field::Year));
            v.number = e.year;
            v.key = QString::number(e.year);
            votes.append(v);
        }
        const Outcome o = decide(votes);
        if (adopt(QString(field::Year), o))
            m_result.book.year = o.best.number;
    }

    Outcome decidePeople(QLatin1StringView field, QStringList Evidence::*member, bool dropProducers)
    {
        QList<Vote> votes;
        for (qsizetype i = 0; i < m_evidence.size(); ++i) {
            const Evidence &e = m_evidence.at(i);
            const QStringList names = normalizedPeople(e.*member, dropProducers);
            if (names.isEmpty())
                continue;
            Vote v = voteFrom(e, int(i), QString(field));
            v.items = names;
            v.key = peopleKey(names);
            votes.append(v);
        }
        return decide(votes);
    }

    void resolvePeople()
    {
        struct RoleField {
            QLatin1StringView field;
            QStringList Evidence::*member;
            ContributorRole role;
        };
        const RoleField roles[] = {
            {field::Authors, &Evidence::authors, ContributorRole::Author},
            {field::Narrators, &Evidence::narrators, ContributorRole::Narrator},
            {field::Translators, &Evidence::translators, ContributorRole::Translator},
        };
        QMap<ContributorRole, QStringList> names;
        QMap<ContributorRole, Outcome> outcomes;
        for (const RoleField &r : roles) {
            const Outcome o = decidePeople(r.field, r.member, r.role == ContributorRole::Author);
            outcomes.insert(r.role, o);
            names.insert(r.role, m_input.current.namesWithRole(r.role));
            if (adopt(QString(r.field), o))
                names.insert(r.role, o.best.items);
        }

        // §6.6 rule 5: the same single person as author and narrator is kept
        // only when a dedicated narrator source says so.
        const QStringList authors = names.value(ContributorRole::Author);
        const QStringList narrators = names.value(ContributorRole::Narrator);
        const Outcome &narratorOutcome = outcomes[ContributorRole::Narrator];
        const bool dedicated = std::any_of(
            narratorOutcome.kinds.cbegin(), narratorOutcome.kinds.cend(), [](EvidenceKind k) {
                return k != EvidenceKind::TagGeneric && !isPathKind(k)
                    && k != EvidenceKind::FfMetadata;
            });
        if (authors.size() == 1 && narrators.size() == 1 && !isLocked(QString(field::Narrators))
            && normalize::personKey(authors.first()) == normalize::personKey(narrators.first())
            && !dedicated) {
            names.insert(ContributorRole::Narrator, {});
            m_result.provenance.removeIf(
                [](const FieldProvenance &p) { return p.field == field::Narrators; });
        }

        QList<Contributor> contributors;
        for (const Contributor &c : std::as_const(m_input.current.contributors)) {
            if (c.role != ContributorRole::Author && c.role != ContributorRole::Narrator
                && c.role != ContributorRole::Translator)
                contributors.append(c);
        }
        for (const RoleField &r : roles) {
            for (const QString &name : names.value(r.role)) {
                Contributor c;
                c.name = name;
                c.role = r.role;
                // Keep the stored person id when the same person stays.
                for (const Contributor &old : std::as_const(m_input.current.contributors)) {
                    if (old.role == r.role
                        && normalize::personKey(old.name) == normalize::personKey(name))
                        c.personId = old.personId;
                }
                contributors.append(c);
            }
        }
        m_result.book.contributors = contributors;
        for (const Contributor &c : std::as_const(contributors))
            m_result.people.append(PersonName{c.name, normalize::sortNameFor(c.name), c.role});
    }

    void resolveSeries()
    {
        QList<Vote> names;
        QList<std::pair<Vote, SeriesMembership>> all;
        for (qsizetype i = 0; i < m_evidence.size(); ++i) {
            const Evidence &e = m_evidence.at(i);
            for (const SeriesMembership &s : e.series) {
                Vote v = voteFrom(e, int(i), QString(field::Series));
                v.series = s;
                v.series.sequence = normalize::normalizeSequence(s.sequence);
                all.append({v, s});
                if (s.name.trimmed().isEmpty())
                    continue;
                v.key = normalize::titleKey(s.name);
                v.text = normalize::simplify(s.name);
                names.append(v);
            }
        }
        for (const TitleSeries &t : std::as_const(m_titleSeries)) {
            if (baseWeight(t.evidence.kind, QString(field::Title)) <= 0.0)
                continue;
            Vote v = voteFrom(t.evidence, t.order, QString(field::Series));
            v.weight = TitlePatternSeriesWeight * std::clamp(t.confidence, 0.0, 1.0);
            v.fromTitlePattern = true;
            v.series.name = t.series;
            v.series.sequence = t.sequence;
            v.key = normalize::titleKey(t.series);
            v.text = t.series;
            names.append(v);
            all.append({v, v.series});
        }
        const Outcome o = decide(names);
        if (!adopt(QString(field::Series), o))
            return;

        // The position: votes from evidence naming the same series, or no series.
        QList<Vote> sequences;
        for (const auto &[vote, membership] : std::as_const(all)) {
            const bool sameSeries = membership.name.trimmed().isEmpty()
                || normalize::titleKey(membership.name) == o.best.key;
            if (!sameSeries || vote.series.sequence.isEmpty())
                continue;
            Vote v = vote;
            if (!v.fromTitlePattern)
                v.weight = weightOf(m_evidence.at(v.order), QString(SequenceWeightField));
            v.key = sequenceKey(v.series.sequence);
            v.text = v.series.sequence;
            sequences.append(v);
        }
        const Outcome sequence = decide(sequences);
        SeriesMembership membership;
        membership.name = o.best.text;
        if (sequence.accepted)
            membership.sequence = sequence.best.text;
        for (const SeriesMembership &old : std::as_const(m_input.current.series)) {
            if (normalize::titleKey(old.name) == o.best.key)
                membership.seriesId = old.seriesId;
        }
        m_result.book.series = {membership};
    }

    Outcome decideList(QLatin1StringView field, QStringList Evidence::*member)
    {
        QList<Vote> votes;
        for (qsizetype i = 0; i < m_evidence.size(); ++i) {
            const Evidence &e = m_evidence.at(i);
            const QStringList items = cleanGenres(e.*member);
            if (items.isEmpty())
                continue;
            Vote v = voteFrom(e, int(i), QString(field));
            v.items = items;
            v.key = listKey(items);
            votes.append(v);
        }
        return decide(votes);
    }

    void resolveTags()
    {
        const std::pair<TagKind, QLatin1StringView> kinds[] = {{TagKind::Genre, field::Genres},
                                                               {TagKind::Topic, field::Topics}};
        QList<Tag> tags;
        for (const auto &[kind, field] : kinds) {
            const Outcome o =
                decideList(field, kind == TagKind::Genre ? &Evidence::genres : &Evidence::topics);
            QList<Tag> current;
            for (const Tag &t : std::as_const(m_input.current.tags)) {
                if (t.kind == kind)
                    current.append(t);
            }
            if (!adopt(QString(field), o)) {
                tags += current;
                continue;
            }
            for (const QString &name : o.best.items) {
                Tag t;
                t.kind = kind;
                t.name = name;
                for (const Tag &old : std::as_const(current)) {
                    if (old.name.compare(name, Qt::CaseInsensitive) == 0)
                        t.id = old.id;
                }
                tags.append(t);
            }
        }
        for (const Tag &t : std::as_const(m_input.current.tags)) {
            if (t.kind != TagKind::Genre && t.kind != TagKind::Topic)
                tags.append(t);
        }
        m_result.book.tags = tags;
    }

    void resolveIds()
    {
        const QString field = QString(field::ExternalIds);
        if (isLocked(field)) {
            m_result.provenance.append(m_current.value(field));
            return;
        }
        QSet<QString> schemes;
        for (const Evidence &e : std::as_const(m_evidence)) {
            for (auto it = e.externalIds.cbegin(); it != e.externalIds.cend(); ++it)
                schemes.insert(it.key());
        }
        QStringList sorted(schemes.cbegin(), schemes.cend());
        sorted.sort();
        bool any = false;
        FieldProvenance provenance{field, MetadataSource::Inferred, 1.0, false};
        for (const QString &scheme : std::as_const(sorted)) {
            QList<Vote> votes;
            for (qsizetype i = 0; i < m_evidence.size(); ++i) {
                const QString value = m_evidence.at(i).externalIds.value(scheme).trimmed();
                if (value.isEmpty())
                    continue;
                Vote v = voteFrom(m_evidence.at(i), int(i), field);
                v.text = value;
                v.key = value.toUpper();
                votes.append(v);
            }
            const Outcome o = decide(votes);
            if (!o.accepted)
                continue;
            m_result.book.externalIds.insert(scheme, o.best.text);
            provenance.source =
                std::min(provenance.source, o.source,
                         [](MetadataSource a, MetadataSource b) { return int(a) < int(b); });
            provenance.confidence = std::min(provenance.confidence, o.confidence);
            if (o.conflicted && !m_result.conflicted.contains(field))
                m_result.conflicted.append(field);
            any = true;
        }
        if (any)
            m_result.provenance.append(provenance);
        else if (m_current.contains(field))
            m_result.provenance.append(m_current.value(field));
    }

    static int chapterPriority(EvidenceKind kind)
    {
        switch (kind) {
        case EvidenceKind::User:
            return 0;
        case EvidenceKind::AbsJson:
            return 1;
        case EvidenceKind::CueSheet:
            return 2;
        case EvidenceKind::FfMetadata:
            return 3;
        case EvidenceKind::TagDedicated:
            return 4;
        case EvidenceKind::LibriVox:
            return 5;
        case EvidenceKind::TagGeneric:
            return 7;
        default:
            return 6;
        }
    }

    bool chaptersFit(const QList<Chapter> &chapters) const
    {
        if (chapters.isEmpty())
            return false;
        if (m_input.durationMs <= 0)
            return true;
        const qint64 lastStart = std::max_element(chapters.cbegin(), chapters.cend(),
                                                  [](const Chapter &a, const Chapter &b) {
                                                      return a.startMs < b.startMs;
                                                  })
                                     ->startMs;
        return lastStart < m_input.durationMs + ChapterOverrunToleranceMs;
    }

    void resolveChapters()
    {
        const QString field = QString(field::Chapters);
        if (isLocked(field)) {
            m_result.chapters = m_input.currentChapters;
            m_result.provenance.append(m_current.value(field));
            return;
        }
        const Evidence *best = nullptr;
        for (const Evidence &e : std::as_const(m_evidence)) {
            if (!chaptersFit(e.chapters))
                continue;
            if (!best || chapterPriority(e.kind) < chapterPriority(best->kind))
                best = &e;
        }
        if (!best) {
            m_result.chapters = m_input.currentChapters;
            if (m_current.contains(field))
                m_result.provenance.append(m_current.value(field));
            return;
        }
        QList<Chapter> chapters = best->chapters;
        normalize::finalizeChapters(chapters, m_input.durationMs);
        const bool boundaries =
            std::all_of(chapters.cbegin(), chapters.cend(),
                        [](const Chapter &c) { return c.source == ChapterSource::FileBoundary; });
        m_result.chapters = chapters;
        m_result.provenance.append(
            FieldProvenance{field, best->source,
                            boundaries ? FileBoundaryConfidence : ChapterListConfidence, false});
    }

    void finish()
    {
        std::sort(
            m_result.provenance.begin(), m_result.provenance.end(),
            [](const FieldProvenance &a, const FieldProvenance &b) { return a.field < b.field; });
        m_result.uncertain.sort();
        m_result.conflicted.sort();
        m_result.uncertain.removeDuplicates();
        m_result.conflicted.removeDuplicates();
        qCDebug(lcMetadata) << "Merged" << m_evidence.size() << "evidence items;"
                            << m_result.conflicted.size() << "conflicted fields";
    }

    struct TitleSeries {
        QString series;
        QString sequence;
        double confidence = 1.0;
        Evidence evidence;
        int order = 0;
    };

    const MergeInput &m_input;
    QList<Evidence> m_evidence;
    QMap<QString, FieldProvenance> m_current;
    QList<TitleSeries> m_titleSeries;
    MergeResult m_result;
};

} // namespace

MergeResult MetadataMerger::merge(const MergeInput &input)
{
    return Merger(input).run();
}

} // namespace dogear::metadata
