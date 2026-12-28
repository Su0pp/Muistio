#pragma once

#include <QChar>
#include <QStringList>

// HTML in Markdown, as READMEs use it: centred paragraphs, images with a width,
// badges, <br>, <details>, tables. It's turned into Markdown before rendering;
// Qt's own reader takes tags without an end (<img>) as still open and drops
// everything after them.
namespace HtmlTags {

// in the result, a paragraph's alignment; the renderer applies and removes them
constexpr QChar AlignCenter(0xE010), AlignRight(0xE011);
constexpr QChar LineBreak(0xE006);

// an image's width goes in its title: "w=96" or "w=50%"
QStringList toMarkdown(const QStringList &lines);

} // namespace HtmlTags
