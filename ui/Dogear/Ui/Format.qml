// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick

// Presentation formatting for times and speeds.
QtObject {
    // 0:42, 12:05, 3:04:09
    function clock(ms: real): string {
        const s = Math.max(0, Math.floor(ms / 1000))
        const h = Math.floor(s / 3600)
        const m = Math.floor((s % 3600) / 60)
        const sec = String(s % 60).padStart(2, "0")
        return h > 0 ? h + ":" + String(m).padStart(2, "0") + ":" + sec : m + ":" + sec
    }
    // +1:23 or −0:45
    function signedClock(ms: real): string {
        return (ms < 0 ? "−" : "+") + clock(Math.abs(ms))
    }
    // 3 h 12 min, 45 min, < 1 min
    function shortDuration(ms: real): string {
        const total = Math.round(ms / 60000)
        if (total < 1)
            return qsTr("< 1 min")
        const h = Math.floor(total / 60)
        const m = total % 60
        if (h === 0)
            return qsTr("%1 min").arg(m)
        if (m === 0)
            return qsTr("%1 h").arg(h)
        return qsTr("%1 h %2 min").arg(h).arg(m)
    }
    function left(ms: real): string {
        return qsTr("%1 left").arg(shortDuration(ms))
    }
    // "2 hours 14 minutes", for assistive technology.
    function spoken(ms: real): string {
        const total = Math.round(ms / 60000)
        const h = Math.floor(total / 60)
        const m = total % 60
        const hours = plural(h, qsTr("%1 hour"), qsTr("%1 hours"))
        const minutes = plural(m, qsTr("%1 minute"), qsTr("%1 minutes"))
        if (h === 0)
            return minutes
        return m === 0 ? hours : hours + " " + minutes
    }
    // 1×, 1.5×, 1.25×
    function speed(v: real): string {
        return Number(v).toFixed(2).replace(/\.?0+$/, "") + "×"
    }
    // Picks the singular or plural English form; translations override both.
    function plural(n: int, singular: string, pluralForm: string): string {
        return (n === 1 ? singular : pluralForm).arg(n)
    }
    function seconds(ms: real): string {
        return String(Math.round(ms / 1000))
    }
}
