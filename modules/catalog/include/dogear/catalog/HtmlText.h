// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

namespace dogear::catalog {

/// Plain text from a catalogue's HTML snippet (LibriVox descriptions):
/// tags dropped, script/style content dropped, entities decoded, block tags
/// and <br> become line breaks, runs of blank lines become one paragraph
/// break, spaces collapsed. Not a sanitiser for rendering HTML: the result is
/// meant to be shown as plain text.
[[nodiscard]] QString htmlToPlainText(const QString &html);

} // namespace dogear::catalog
