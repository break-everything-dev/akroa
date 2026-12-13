// SPDX-License-Identifier: GPL-3.0-or-later
// Public-domain sample library for the mock backend. Titles and authors are
// real public-domain works; narrators, descriptions and durations are
// invented for the mock.
.pragma library

function hm(h, m) { return (h * 60 + m) * 60000 }

var people = [
    { id: 1, name: "Jane Austen", birth: 1775, death: 1817 },
    { id: 2, name: "Charles Dickens", birth: 1812, death: 1870 },
    { id: 3, name: "Arthur Conan Doyle", birth: 1859, death: 1930 },
    { id: 4, name: "L. M. Montgomery", birth: 1874, death: 1942 },
    { id: 5, name: "L. Frank Baum", birth: 1856, death: 1919 },
    { id: 6, name: "H. G. Wells", birth: 1866, death: 1946 },
    { id: 7, name: "Jules Verne", birth: 1828, death: 1905 },
    { id: 8, name: "Mary Shelley", birth: 1797, death: 1851 },
    { id: 9, name: "Bram Stoker", birth: 1847, death: 1912 },
    { id: 10, name: "Лев Толстой", birth: 1828, death: 1910 },
    { id: 11, name: "مؤلف مجهول", birth: 0, death: 0 },
    { id: 12, name: "夏目漱石", birth: 1867, death: 1916 },
    { id: 13, name: "Alexandre Dumas", birth: 1802, death: 1870 },
    { id: 14, name: "Louisa May Alcott", birth: 1832, death: 1888 },
    { id: 101, name: "Elinor Vance" }, { id: 102, name: "Margaret Hale" },
    { id: 103, name: "Thomas Reed" }, { id: 104, name: "Arthur Penrose" },
    { id: 105, name: "Clara Whitlock" }, { id: 106, name: "Owen Marsh" },
    { id: 107, name: "Ruth Calloway" }, { id: 108, name: "Samuel Ashby" }
]

var series = [
    { id: 1, name: "Sherlock Holmes" },
    { id: 2, name: "Anne of Green Gables" },
    { id: 3, name: "Oz" }
]

var holmesAdventures = [
    "A Scandal in Bohemia", "The Red-Headed League", "A Case of Identity",
    "The Boscombe Valley Mystery", "The Five Orange Pips", "The Man with the Twisted Lip",
    "The Adventure of the Blue Carbuncle", "The Adventure of the Speckled Band",
    "The Adventure of the Engineer's Thumb", "The Adventure of the Noble Bachelor",
    "The Adventure of the Beryl Coronet", "The Adventure of the Copper Beeches"
]
var carolStaves = [
    "Stave One: Marley's Ghost", "Stave Two: The First of the Three Spirits",
    "Stave Three: The Second of the Three Spirits", "Stave Four: The Last of the Spirits",
    "Stave Five: The End of It"
]
var roman = ["I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X", "XI", "XII",
             "XIII", "XIV", "XV", "XVI"]

// id, title, subtitle, author ids, narrator ids, series [id, seq], cover, duration,
// progress (0..1), status (0 not started, 1 in progress, 2 finished), available,
// added (days ago), last played (days ago, -1 never), times finished, chapters,
// language, year, genres, description
var raw = [
    [1, "Pride and Prejudice", "", [1], [101], null, "pride-and-prejudice", hm(11, 35), 0.42, 1, true, 40, 1, 0, 61, "English", 1813, ["Romance", "Classics"],
     "Elizabeth Bennet meets the proud Mr Darcy, and both have to learn how wrong a first impression can be."],
    [2, "Emma", "", [1], [102], null, "emma", hm(16, 4), 0, 0, true, 38, -1, 0, 55, "English", 1815, ["Romance", "Classics"],
     "A clever young woman arranges the love lives of her neighbours, with little success and much comedy."],
    [3, "Persuasion", "", [1], [101], null, "persuasion", hm(8, 21), 1, 2, true, 60, 20, 1, 24, "English", 1817, ["Romance", "Classics"],
     "Eight years after being persuaded to refuse him, Anne Elliot meets Captain Wentworth again."],
    [4, "A Tale of Two Cities", "", [2], [103], null, "tale-of-two-cities", hm(13, 31), 0.12, 1, true, 30, 6, 0, 45, "English", 1859, ["Historical fiction", "Classics"],
     "London and Paris in the years of the French Revolution, and a sacrifice that ties them together."],
    [5, "Great Expectations", "", [2], [103], null, "great-expectations", hm(18, 15), 0, 0, true, 29, -1, 0, 59, "English", 1861, ["Classics"],
     "The orphan Pip receives a fortune from an unknown benefactor and learns what it costs."],
    [6, "A Christmas Carol", "", [2], [104], null, "christmas-carol", hm(3, 1), 1, 2, true, 90, 300, 2, carolStaves, "English", 1843, ["Classics", "Holiday"],
     "On Christmas Eve, the miser Ebenezer Scrooge is visited by three spirits."],
    [7, "The Adventures of Sherlock Holmes", "", [3], [104], [1, 3], "adventures-of-sherlock-holmes", hm(10, 22), 0.64, 1, true, 5, 0, 0, holmesAdventures, "English", 1892, ["Mystery", "Short stories"],
     "Twelve cases of the consulting detective, told by his friend Dr Watson."],
    [8, "A Study in Scarlet", "", [3], [104], [1, 1], "study-in-scarlet", hm(4, 43), 1, 2, true, 50, 25, 1, 14, "English", 1887, ["Mystery"],
     "Dr Watson meets Sherlock Holmes, and a murder in Brixton leads back to Utah."],
    [9, "The Sign of the Four", "", [3], [104], [1, 2], "sign-of-the-four", hm(4, 28), 1, 2, true, 50, 9, 1, 12, "English", 1890, ["Mystery"],
     "A woman receives a pearl every year from an unknown sender, until a letter asks to meet her."],
    [10, "The Memoirs of Sherlock Holmes", "", [3], [105], [1, 4], "", hm(9, 5), 0, 0, true, 50, -1, 0, 11, "English", 1894, ["Mystery", "Short stories"],
     "Eleven more cases, ending at the Reichenbach Falls."],
    [11, "The Hound of the Baskervilles", "", [3], [105], [1, 5], "hound-of-the-baskervilles", hm(6, 33), 0, 0, true, 50, -1, 0, 15, "English", 1902, ["Mystery"],
     "A legend of a spectral hound haunts the Baskerville family on the moors of Devon."],
    [12, "Anne of Green Gables", "", [4], [106], [2, 1], "anne-of-green-gables", hm(10, 52), 1, 2, true, 70, 15, 1, 38, "English", 1908, ["Children", "Classics"],
     "An orphan girl with a big imagination is sent by mistake to an elderly brother and sister on Prince Edward Island."],
    [13, "Anne of Avonlea", "", [4], [106], [2, 2], "anne-of-avonlea", hm(9, 11), 0, 0, true, 70, -1, 0, 30, "English", 1909, ["Children", "Classics"],
     "Anne, now sixteen, becomes the teacher at the Avonlea school."],
    [14, "Anne of the Island", "", [4], [106], [2, 3], "", hm(8, 48), 0, 0, true, 70, -1, 0, 41, "English", 1915, ["Children", "Classics"],
     "Anne leaves for college in Kingsport."],
    [15, "The Wonderful Wizard of Oz", "", [5], [107], [3, 1], "wonderful-wizard-of-oz", hm(3, 56), 1, 2, true, 80, 45, 1, 24, "English", 1900, ["Children", "Fantasy"],
     "A cyclone carries Dorothy from Kansas to the magical land of Oz."],
    [16, "The Marvelous Land of Oz", "", [5], [107], [3, 2], "marvelous-land-of-oz", hm(4, 48), 0, 0, true, 3, -1, 0, 24, "English", 1904, ["Children", "Fantasy"],
     "The boy Tip escapes from the witch Mombi with a pumpkin-headed friend."],
    [17, "Ozma of Oz", "", [5], [107], [3, 3], "", hm(3, 38), 0, 0, false, 80, -1, 0, 21, "English", 1907, ["Children", "Fantasy"],
     "Dorothy is washed overboard and lands in the Land of Ev."],
    [18, "The Time Machine", "", [6], [108], null, "time-machine", hm(3, 22), 0.8, 1, true, 20, 3, 0, roman.slice(0, 12), "English", 1895, ["Science fiction"],
     "A Victorian inventor travels to the year 802,701 and finds humanity divided in two."],
    [19, "The War of the Worlds", "", [6], [108], null, "war-of-the-worlds", hm(6, 46), 0, 0, true, 20, -1, 0, 27, "English", 1898, ["Science fiction"],
     "Cylinders fall on the English countryside, and the Martians inside are not friendly."],
    [20, "Twenty Thousand Leagues Under the Seas", "An Underwater Tour of the World", [7], [103], null, "twenty-thousand-leagues", hm(14, 50), 0.05, 1, true, 2, 12, 0, 47, "English", 1870, ["Adventure", "Science fiction"],
     "Professor Aronnax and his companions are taken aboard the submarine Nautilus by the mysterious Captain Nemo."],
    [21, "Around the World in Eighty Days", "", [7], [103], null, "around-the-world", hm(6, 58), 0, 0, true, 21, -1, 0, 37, "English", 1872, ["Adventure"],
     "Phileas Fogg bets his fortune that he can circle the globe in eighty days."],
    [22, "Frankenstein", "or, The Modern Prometheus", [8], [102], null, "frankenstein", hm(8, 33), 0, 0, true, 14, -1, 0, 28, "English", 1818, ["Gothic", "Science fiction"],
     "Victor Frankenstein builds a living being and abandons it."],
    [23, "Dracula", "", [9], [105], null, "dracula", hm(15, 28), 0.31, 1, false, 100, 30, 0, 27, "English", 1897, ["Gothic", "Horror"],
     "Jonathan Harker travels to Transylvania to help a count buy a house in England."],
    [24, "Анна Каренина", "", [10], [], null, "", hm(35, 10), 0, 0, true, 10, -1, 0, 16, "Русский", 1878, ["Классика"],
     "Роман о любви, семье и обществе в России девятнадцатого века."],
    [25, "ألف ليلة وليلة", "", [11], [], null, "", hm(12, 4), 0, 0, true, 9, -1, 0, 16, "العربية", 0, ["حكايات"],
     "حكايات شهرزاد التي ترويها كل ليلة للملك شهريار."],
    [26, "吾輩は猫である", "", [12], [], null, "", hm(13, 20), 0, 0, true, 8, -1, 0, 11, "日本語", 1906, ["古典"],
     "名前のない猫が、主人の家と人間たちを観察する。"],
    [27, "The Count of Monte Cristo", "", [13], [101], null, "", hm(52, 10), 0.23, 1, true, 25, 2, 0, 117, "English", 1844, ["Adventure", "Classics"],
     "Wrongly imprisoned for fourteen years, Edmond Dantès escapes and plans his revenge."],
    [28, "Little Women", "", [14], [102], null, "", hm(19, 4), 0, 0, true, 1, -1, 0, 47, "English", 1868, ["Classics"],
     "The four March sisters grow up in Massachusetts during the American Civil War."]
]

function personName(id) {
    for (let i = 0; i < people.length; ++i) {
        if (people[i].id === id)
            return people[i].name
    }
    return ""
}

function seriesName(id) {
    for (let i = 0; i < series.length; ++i) {
        if (series[i].id === id)
            return series[i].name
    }
    return ""
}

// Deterministic chapter layout: titles and durations that add up to the book.
function chapterList(spec, durationMs) {
    let titles = []
    if (typeof spec === "number") {
        for (let i = 1; i <= spec; ++i)
            titles.push("Chapter " + i)
    } else {
        titles = spec.map(function (t) { return roman.indexOf(t) >= 0 ? "Chapter " + t : t })
    }
    let weights = titles.map(function (t, i) { return 0.7 + ((i * 37) % 11) / 16 })
    const total = weights.reduce(function (a, b) { return a + b }, 0)
    let start = 0
    return titles.map(function (t, i) {
        const d = i === titles.length - 1 ? durationMs - start : Math.round(durationMs * weights[i] / total)
        const c = { title: t, startMs: start, durationMs: d }
        start += d
        return c
    })
}

// A fresh, mutable copy of the sample library. coverBase is the URL of the
// mock's covers/ directory.
function books(coverBase) {
    const now = Date.now()
    const day = 86400000
    return raw.map(function (r) {
        const chapters = chapterList(r[14], r[7])
        const b = {
            id: r[0], title: r[1], subtitle: r[2],
            authorIds: r[3], authors: r[3].map(personName).join(", "),
            narratorIds: r[4], narrators: r[4].map(personName).join(", "),
            seriesId: r[5] ? r[5][0] : 0, seriesName: r[5] ? seriesName(r[5][0]) : "",
            seriesSequence: r[5] ? r[5][1] : 0,
            coverUrl: r[6] ? coverBase + r[6] + ".jpg" : "", originalCoverUrl: r[6] ? coverBase + r[6] + ".jpg" : "",
            durationMs: r[7], positionMs: Math.round(r[7] * (r[9] === 2 ? 0 : r[8])),
            status: r[9], available: r[10], removed: false,
            addedAt: new Date(now - r[11] * day),
            lastPlayedAt: r[12] >= 0 ? new Date(now - r[12] * day - r[0] * 60000) : new Date(0),
            timesFinished: r[13], chapters: chapters,
            language: r[15], year: r[16], genres: r[17], description: r[18],
            speed: 1.0, sourceKind: r[0] % 5 === 0 ? 1 : (r[0] % 7 === 0 ? 2 : 0),
            isDownload: r[0] === 16 || r[0] === 20,
            bookmarks: [], tags: r[17].map(function (g, i) { return { tagId: r[0] * 10 + i, kind: "genre", name: g } }),
            rootId: r[0] >= 24 && r[0] <= 26 ? 2 : 1
        }
        const files = chapters.length
        b.formatText = ["MP3 \u00b7 " + files + " files", "ZIP archive \u00b7 " + files + " MP3 files", "M4B \u00b7 1 file", "Stream"][b.sourceKind]
        b.locationHint = (b.rootId === 2 ? "Archive drive/" : "Audiobooks/") + b.authors.split(", ")[0] + (b.sourceKind === 1 ? "/" + b.title + ".zip" : "")
        b.sizeBytes = Math.round(b.durationMs / 1000 * 8000)
        if (b.status === 2)
            b.positionMs = b.durationMs
        if (b.id === 7) {
            // Inside "The Speckled Band", with two bookmarks.
            const band = chapters[7]
            b.positionMs = band.startMs + Math.round(band.durationMs * 0.37)
            b.bookmarks = [
                { bookmarkId: 1, positionMs: chapters[0].startMs + 754000, note: "Irene Adler's photograph", createdAt: new Date(now - 4 * day), chapterTitle: chapters[0].title, isAutomatic: false },
                { bookmarkId: 2, positionMs: band.startMs + 120000, note: "", createdAt: new Date(now - day), chapterTitle: band.title, isAutomatic: true }
            ]
        }
        return b
    })
}
