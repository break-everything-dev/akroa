// SPDX-License-Identifier: GPL-3.0-or-later
// LibriVox-like sample catalogue for the mock backend. The works are in the
// public domain; readers, sizes and summaries are invented.
.pragma library

function hm(h, m) { return (h * 60 + m) * 60000 }

// Link kinds, matching LinkKind's order in the contract.
var Wikipedia = 0, Wikidata = 1, LibriVox = 10, ProjectGutenberg = 12

var authors = {
    austen: { name: "Jane Austen", wiki: "Jane_Austen", personId: 1 },
    dickens: { name: "Charles Dickens", wiki: "Charles_Dickens", personId: 2 },
    doyle: { name: "Arthur Conan Doyle", wiki: "Arthur_Conan_Doyle", personId: 3 },
    montgomery: { name: "L. M. Montgomery", wiki: "Lucy_Maud_Montgomery", personId: 4 },
    baum: { name: "L. Frank Baum", wiki: "L._Frank_Baum", personId: 5 },
    wells: { name: "H. G. Wells", wiki: "H._G._Wells", personId: 6 },
    verne: { name: "Jules Verne", wiki: "Jules_Verne", personId: 7 },
    stevenson: { name: "Robert Louis Stevenson", wiki: "Robert_Louis_Stevenson", personId: 0 },
    carroll: { name: "Lewis Carroll", wiki: "Lewis_Carroll", personId: 0 },
    burnett: { name: "Frances Hodgson Burnett", wiki: "Frances_Hodgson_Burnett", personId: 0 },
    melville: { name: "Herman Melville", wiki: "Herman_Melville", personId: 0 },
    cbronte: { name: "Charlotte Brontë", wiki: "Charlotte_Bront%C3%AB", personId: 0 },
    ebronte: { name: "Emily Brontë", wiki: "Emily_Bront%C3%AB", personId: 0 },
    tolstoy: { name: "Лев Толстой", wiki: "Leo_Tolstoy", personId: 10 }
}

var group = ["Elinor Vance", "Thomas Reed", "Clara Whitlock", "Owen Marsh", "Ruth Calloway", "Samuel Ashby"]

// key, title, author keys, readers, language, year, duration, MB, genres,
// sections (count or titles), days since added, popularity, cover, series [name, seq], summary
var raw = [
    ["pride-and-prejudice", "Pride and Prejudice", ["austen"], ["Elinor Vance"], "English", 1813, hm(11, 35), 318, ["Romance", "Classics"], 61, 400, 1, "pride-and-prejudice", null,
     "Elizabeth Bennet and Mr Darcy, and how wrong a first impression can be."],
    ["sense-and-sensibility", "Sense and Sensibility", ["austen"], ["Margaret Hale"], "English", 1811, hm(12, 2), 331, ["Romance", "Classics"], 50, 120, 6, "", null,
     "Two sisters, one ruled by her head and one by her heart, in love and out of money."],
    ["northanger-abbey", "Northanger Abbey", ["austen"], group, "English", 1817, hm(7, 40), 211, ["Romance", "Gothic"], 31, 9, 19, "", null,
     "A young reader of gothic novels visits an abbey and imagines the worst."],
    ["oliver-twist", "Oliver Twist", ["dickens"], group, "English", 1838, hm(15, 58), 438, ["Classics"], 53, 60, 4, "", null,
     "An orphan in London falls among thieves."],
    ["david-copperfield", "David Copperfield", ["dickens"], ["Thomas Reed"], "English", 1850, hm(36, 12), 995, ["Classics"], 64, 200, 9, "", null,
     "Dickens's favourite of his novels: a life told from childhood."],
    ["return-of-sherlock-holmes", "The Return of Sherlock Holmes", ["doyle"], ["Arthur Penrose"], "English", 1905, hm(11, 4), 412, ["Mystery", "Short stories"], 13, 14, 3, "", null,
     "Holmes is back, and London's criminals notice."],
    ["valley-of-fear", "The Valley of Fear", ["doyle"], ["Owen Marsh"], "English", 1915, hm(6, 21), 175, ["Mystery"], 15, 3, 12, "", null,
     "A coded message, a murder in a moated manor, and a story from America."],
    ["dorothy-and-the-wizard", "Dorothy and the Wizard in Oz", ["baum"], ["Ruth Calloway"], "English", 1908, hm(4, 32), 124, ["Children", "Fantasy"], 20, 5, 15, "", ["Oz", 4],
     "An earthquake drops Dorothy, her cousin and a horse into a glass city underground."],
    ["road-to-oz", "The Road to Oz", ["baum"], ["Ruth Calloway"], "English", 1909, hm(4, 5), 112, ["Children", "Fantasy"], 24, 40, 22, "", ["Oz", 5],
     "Dorothy meets the Shaggy Man and takes a winding road back to Oz."],
    ["rainbow-valley", "Rainbow Valley", ["montgomery"], ["Clara Whitlock"], "English", 1919, hm(8, 14), 226, ["Children", "Classics"], 35, 70, 25, "", null,
     "Anne's children and the minister's children share a secret valley."],
    ["island-of-doctor-moreau", "The Island of Doctor Moreau", ["wells"], ["Samuel Ashby"], "English", 1896, hm(4, 50), 133, ["Science fiction", "Gothic"], 22, 2, 8, "", null,
     "A shipwrecked man reaches an island where a surgeon reshapes animals."],
    ["invisible-man", "The Invisible Man", ["wells"], ["Samuel Ashby"], "English", 1897, hm(5, 1), 139, ["Science fiction"], 28, 80, 7, "", null,
     "A stranger wrapped in bandages arrives at a village inn in winter."],
    ["journey-to-the-centre", "A Journey to the Centre of the Earth", ["verne"], group, "English", 1864, hm(8, 37), 237, ["Adventure", "Science fiction"], 45, 150, 10, "", null,
     "A professor, his nephew and a guide climb down an Icelandic volcano."],
    ["treasure-island", "Treasure Island", ["stevenson"], ["Owen Marsh"], "English", 1883, hm(7, 2), 194, ["Adventure", "Children"], 34, 1, 2, "", null,
     "Jim Hawkins, a map, and a one-legged ship's cook."],
    ["jekyll-and-hyde", "Strange Case of Dr Jekyll and Mr Hyde", ["stevenson"], ["Thomas Reed"], "English", 1886, hm(2, 38), 73, ["Gothic", "Mystery"], 10, 30, 5, "", null,
     "A London lawyer investigates the link between his respected friend and a brutal stranger."],
    ["alice-in-wonderland", "Alice's Adventures in Wonderland", ["carroll"], ["Clara Whitlock"], "English", 1865, hm(2, 54), 80, ["Children", "Fantasy"], 12, 300, 11, "", null,
     "Alice follows a white rabbit down a hole."],
    ["secret-garden", "The Secret Garden", ["burnett"], ["Margaret Hale"], "English", 1911, hm(8, 31), 235, ["Children", "Classics"], 27, 7, 13, "", null,
     "A lonely girl in a Yorkshire manor finds a locked garden and brings it back to life."],
    ["moby-dick", "Moby Dick", ["melville"], group, "English", 1851, hm(24, 50), 684, ["Adventure", "Classics"], 135, 500, 16, "", null,
     "Captain Ahab pursues the white whale."],
    ["jane-eyre", "Jane Eyre", ["cbronte"], ["Elinor Vance"], "English", 1847, hm(19, 7), 527, ["Romance", "Gothic", "Classics"], 38, 11, 14, "", null,
     "An orphan becomes a governess at Thornfield Hall and keeps her independence."],
    ["wuthering-heights", "Wuthering Heights", ["ebronte"], ["Margaret Hale"], "English", 1847, hm(12, 33), 345, ["Romance", "Gothic"], 34, 90, 17, "", null,
     "A love that outlasts its lovers on the Yorkshire moors."],
    ["war-and-peace-ru", "Война и мир", ["tolstoy"], group, "Русский", 1869, hm(61, 40), -1, ["Classics"], 361, 4, 30, "", null,
     "Роман о русском обществе в эпоху наполеоновских войн."],
    ["time-machine", "The Time Machine", ["wells"], ["Samuel Ashby"], "English", 1895, hm(3, 22), 92, ["Science fiction"], 12, 600, 18, "time-machine", null,
     "A Victorian inventor travels to the year 802,701."],
    ["christmas-carol-dramatic", "A Christmas Carol (dramatic reading)", ["dickens"], group, "English", 1843, hm(3, 12), 88, ["Classics", "Holiday"], 5, 8, 20, "christmas-carol", null,
     "A full-cast reading of Scrooge's night with three spirits."]
]

function sections(spec, durationMs, readers) {
    const titles = []
    if (typeof spec === "number") {
        for (let i = 1; i <= spec; ++i) titles.push("Chapter " + i)
    } else {
        for (let i = 0; i < spec.length; ++i) titles.push(spec[i])
    }
    const out = []
    let left = durationMs
    for (let i = 0; i < titles.length; ++i) {
        const d = i === titles.length - 1 ? left : Math.round(durationMs / titles.length * (0.75 + ((i * 7) % 5) / 8))
        left -= d
        out.push({ index: i, title: titles[i], durationMs: Math.max(60000, d), reader: readers[i % readers.length] })
    }
    return out
}

function entries(coverBase) {
    const now = Date.now()
    return raw.map(function (r) {
        return {
            key: r[0], title: r[1],
            authors: r[2].map(function (k) {
                const a = authors[k]
                return { name: a.name, authorKey: k, personId: a.personId,
                         links: [{ kind: Wikipedia, url: "https://en.wikipedia.org/wiki/" + a.wiki, label: "Wikipedia" }] }
            }),
            readers: r[3], language: r[4], year: r[5], durationMs: r[6], sizeBytes: r[7] < 0 ? -1 : r[7] * 1048576,
            genres: r[8], sections: sections(r[9], r[6], r[3]),
            addedAt: new Date(now - r[10] * 86400000), popularity: r[11],
            coverUrl: r[12] ? coverBase + r[12] + ".jpg" : "",
            seriesName: r[13] ? r[13][0] : "", seriesSequence: r[13] ? r[13][1] : 0,
            summary: r[14],
            links: [
                { kind: Wikipedia, url: "https://en.wikipedia.org/wiki/" + r[1].replace(/ /g, "_"), label: "Wikipedia" },
                { kind: ProjectGutenberg, url: "https://www.gutenberg.org/ebooks/search/?query=" + encodeURIComponent(r[1]), label: "Read the text (Project Gutenberg)" },
                { kind: LibriVox, url: "https://librivox.org/search?q=" + encodeURIComponent(r[1]), label: "LibriVox catalogue page" }
            ]
        }
    })
}

function fold(s) {
    return String(s).normalize("NFD").replace(/[̀-ͯ]/g, "").toLowerCase()
}

// LibriVox-style matching: the start of the title (ignoring a leading
// article) or the start of an author's surname.
function matches(e, query) {
    const q = fold(query).trim()
    if (q === "") return true
    const title = fold(e.title)
    if (title.startsWith(q) || title.replace(/^(the|a|an) /, "").startsWith(q)) return true
    return e.authors.some(function (a) { return fold(a.name.split(" ").pop()).startsWith(q) })
}
