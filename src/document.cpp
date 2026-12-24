#include "document.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPdfDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <QXmlStreamReader>
#include <QtConcurrent>

namespace Document {

static QString tr(const char *text) { return QCoreApplication::translate("Document", text); }

// The kinds Noeis opens, by extension, and how each is read.
static QString kindOf(const QString &path) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == "epub") return "epub";
    if (suffix == "pdf") return "pdf";
    if (suffix == "md" || suffix == "markdown" || suffix == "txt") return "text";
    return {};
}

bool readable(const QString &path) { return !kindOf(path).isEmpty() && QFileInfo(path).isFile(); }

QString sha256(const QString &path) {
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    return file.open(QIODevice::ReadOnly) && hash.addData(&file) ? hash.result().toHex() : QString();
}

// Markdown's own marks become the window's kinds; everything else is a paragraph.
Model::Blocks markdownBlocks(const QString &text) {
    static const QRegularExpression blank(R"(\n\s*\n)"), heading(R"(^#{1,6}\s+)"), quote(R"(^>\s?)"),
        item(R"(^([-*+]|\d+[.)])\s+)");
    Model::Blocks blocks;
    for (const QString &part : QString(text).replace("\r\n", "\n").split(blank)) {
        const QString line = part.trimmed();
        const char *kind = heading.match(line).hasMatch() ? "heading" : quote.match(line).hasMatch() ? "quote"
                         : item.match(line).hasMatch() ? "item" : "paragraph";
        const QString shown = Model::clip(QString(line).remove(heading).remove(quote).remove(item), Model::BlockChars);
        if (!shown.isEmpty())
            blocks.append({kind, shown});
    }
    return Model::capped(blocks);
}

// A PDF page's text comes a line at a time; a blank line, or a line that
// ends a sentence well short of the page's width, ends a paragraph.
Model::Blocks pdfPageBlocks(const QString &text, int page) {
    Model::Blocks blocks;
    QString paragraph;
    const QStringList lines = QString(text).replace("\r\n", "\n").split('\n');
    qsizetype widest = 0;
    for (const auto &line : lines)
        widest = qMax(widest, line.trimmed().size());
    auto close = [&] {
        if (const QString shown = Model::clip(paragraph, Model::BlockChars); !shown.isEmpty())
            blocks.append({"paragraph", shown, page});
        paragraph.clear();
    };
    for (const auto &raw : lines) {
        const QString line = raw.trimmed();
        if (line.isEmpty()) { close(); continue; }
        // A word broken across lines is joined again.
        if (paragraph.endsWith('-'))
            paragraph.chop(1);
        else if (!paragraph.isEmpty())
            paragraph += ' ';
        paragraph += line;
        if (QStringLiteral(".?!:”\"").contains(line.back()) && line.size() < widest * 0.8)
            close();
    }
    close();
    return blocks;
}

static Read failed(const QString &problem) { return {{}, problem}; }

static Read readText(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return failed(tr("That file could not be read."));
    const QString text = QString::fromUtf8(file.read(64 * 1024 * 1024));
    const Model::Blocks blocks = markdownBlocks(text);
    const bool titled = !blocks.isEmpty() && blocks.first().kind == "heading";
    return {{titled ? blocks.first().text : QFileInfo(path).completeBaseName(), {},
             titled ? blocks.mid(1) : blocks}, {}};
}

static Read readPdf(const QString &path) {
    QPdfDocument pdf;
    if (pdf.load(path) != QPdfDocument::Error::None)
        return failed(tr("That file could not be read."));
    Model::Blocks blocks;
    for (int page = 0; page < pdf.pageCount() && blocks.size() < Model::MaxBlocks; ++page)
        blocks += pdfPageBlocks(pdf.getAllText(page).text(), page + 1);
    const QString title = Model::clip(pdf.metaData(QPdfDocument::MetaDataField::Title).toString(), Model::TitleChars);
    const QString author = Model::clip(pdf.metaData(QPdfDocument::MetaDataField::Author).toString(), Model::TitleChars);
    if (blocks.isEmpty())
        return failed(tr("That file has no text to read."));
    return {{title.isEmpty() ? QFileInfo(path).completeBaseName() : title, author, Model::capped(blocks)}, {}};
}

// An EPUB is a zip; bsdtar hands over one member at a time, never unpacking
// anything to disk, and a member is held to a size a chapter can be.
static QByteArray member(const QString &epub, const QString &name) {
    QProcess tar;
    tar.start(QStandardPaths::findExecutable("bsdtar"), {"-xOf", epub, "--", name});
    if (!tar.waitForFinished(15000) || tar.exitCode() != 0)
        return {};
    return tar.readAllStandardOutput().left(Model::ReplyBytes);
}

static Read readEpub(const QString &path) {
    if (QStandardPaths::findExecutable("bsdtar").isEmpty())
        return failed(tr("Reading an EPUB needs bsdtar (libarchive)."));
    QString opf;
    for (QXmlStreamReader xml(member(path, "META-INF/container.xml")); !xml.atEnd();)
        if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == u"rootfile")
            opf = xml.attributes().value("full-path").toString();
    if (opf.isEmpty())
        return failed(tr("That file could not be read."));

    const QString base = opf.contains('/') ? opf.section('/', 0, -2) + "/" : QString();
    QHash<QString, QString> manifest;
    QStringList spine;
    QString title, author;
    for (QXmlStreamReader xml(member(path, opf)); !xml.atEnd();) {
        if (xml.readNext() != QXmlStreamReader::StartElement)
            continue;
        const auto at = xml.attributes();
        if (xml.name() == u"item")
            manifest.insert(at.value("id").toString(), at.value("href").toString());
        else if (xml.name() == u"itemref")
            spine.append(at.value("idref").toString());
        else if (xml.name() == u"title" && title.isEmpty())
            title = Model::clip(xml.readElementText(QXmlStreamReader::IncludeChildElements), Model::TitleChars);
        else if (xml.name() == u"creator" && author.isEmpty())
            author = Model::clip(xml.readElementText(QXmlStreamReader::IncludeChildElements), Model::TitleChars);
    }

    QStringList chapters;
    for (const auto &id : spine)
        if (const QString href = manifest.value(id); !href.isEmpty() && !href.contains(".."))
            chapters.append(QDir::cleanPath(base + QUrl::fromPercentEncoding(href.toUtf8())));
    // Every chapter is its own bsdtar, so they are read side by side, and joined in order.
    const auto blocks = QtConcurrent::blockingMappedReduced<Model::Blocks>(chapters,
        std::function([&path](const QString &chapter) { return Model::blocksOf(QString::fromUtf8(member(path, chapter))); }),
        [](Model::Blocks &all, const Model::Blocks &chapter) { all += chapter; }, QtConcurrent::OrderedReduce);
    if (blocks.isEmpty())
        return failed(tr("That file has no text to read."));
    return {{title.isEmpty() ? QFileInfo(path).completeBaseName() : title, author, Model::capped(blocks)}, {}};
}

Read read(const QString &path) {
    const QString kind = kindOf(path);
    if (kind == "epub") return readEpub(path);
    if (kind == "pdf") return readPdf(path);
    if (kind == "text") return readText(path);
    return failed(tr("Noeis opens EPUB, PDF and Markdown files."));
}

}
