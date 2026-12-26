#include <QJsonArray>
#include <QLocalServer>
#include <QLocalSocket>
#include <QPainter>
#include <QPdfWriter>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QtTest>

#include "cli.h"
#include "document.h"
#include "evening.h"
#include "filepicker.h"
#include "import.h"
#include "instance.h"
#include "key.h"
#include "library.h"
#include "model.h"
#include "noeis.h"
#include "reader.h"
#include "recall.h"
#include "sky.h"
#include "theme.h"
#include "translator.h"

// Noeis as the tests want it: each path answers what `answers` holds (or 404),
// a beat later, as the network would; every request is written down.
class FakeNoeis : public Transport {
public:
    struct Sent { QString method, path; QJsonObject body; };
    bool online = true, signedIn = true;
    QHash<QString, QPair<int, QJsonObject>> answers;
    QList<Sent> sent;
    QByteArray uploaded;

    bool connected() const override { return signedIn; }
    void send(const QString &method, const QString &path, const QJsonObject &body, Done done) override {
        sent.append({method, path, body});
        const auto answer = online ? answers.value(method + " " + path, {404, {{"error", "Not found."}}}) : qMakePair(0, QJsonObject());
        QTimer::singleShot(0, this, [done, answer] { done(answer.first, answer.second); });
    }
    void upload(const QString &path, Done done) override {
        QFile file(path);
        if (file.open(QIODevice::ReadOnly)) uploaded = file.readAll();
        send("POST", "/api/import/files", {}, done);
    }
    int count(const QString &method, const QString &path) const {
        return std::count_if(sent.begin(), sent.end(), [&](const Sent &s) { return s.method == method && s.path == path; });
    }
};

static QJsonObject article(const QString &title, const QStringList &paragraphs) {
    QString html;
    for (const auto &p : paragraphs) html += "<p>" + p + "</p>";
    return {{"title", title}, {"siteName", "Essays"}, {"content", html}};
}

static const QStringList Essay{"The first paragraph sets the table.", "The second asks for patience.",
                               "The third is the one worth keeping.", "The fourth ends it."};

class NightstandTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    // ---- The decisions, as the plugin's Model.js makes them.
    void blocksReadLikeThePlugin() {
        const auto blocks = Model::blocksOf(
            "<h2>On <em>slow</em> reading</h2><p>First &amp; best.<br>Still first.</p>"
            "<blockquote><p>Read less.</p></blockquote><ul><li>One</li><li>Two</li></ul><script>x()</script><div>Loose text</div>");
        QStringList seen;
        for (const auto &b : blocks) seen << b.kind + ":" + b.text;
        QCOMPARE(seen, QStringList({"heading:On slow reading", "paragraph:First & best.", "paragraph:Still first.",
                                    "quote:Read less.", "item:One", "item:Two", "paragraph:Loose text"}));
        QCOMPARE(Model::blocksOf("<p>It <strong>matters</strong>, <a href=\"#\">so</a>.</p>")[0].text, QString("It matters, so."));
        QCOMPARE(Model::blocksOf("A pasted line.\n\nAnother.").size(), 2);
        const auto markup = Model::blocksOf("<p>Look<img src=\"https://example.com/x.png\">here</p><p>&lt;img src=x&gt;</p>");
        QStringList around;
        for (const auto &b : markup) around << b.kind + ":" + b.text;
        QCOMPARE(around, QStringList({"paragraph:Look", "image:", "paragraph:here", "paragraph:<img src=x>"}));
        QCOMPARE(markup[1].image, QString("https://example.com/x.png"));
    }

    // Links and emphasis stand on the same characters as the text, which is what
    // a passage is measured by; nothing else a page says gets through.
    void linksAndEmphasisStayOnTheirWords() {
        const auto blocks = Model::blocksOf("<p>It <strong>matters </strong> to <em>us, <a class=\"x\" href=\"https://e.com/?a=1&amp;b=2\" onclick=\"x()\">so</a></em> &lt;b&gt;.</p>"
                                            "<p><i>One<br>two</i> <a href=\"javascript:x()\">three</a><!-- <b>no</b> --></p>");
        QCOMPARE(blocks[0].html, QString("It <strong>matters </strong>to <em>us, <a href=\"https://e.com/?a=1&amp;b=2\">so</a></em> &lt;b&gt;."));
        QCOMPARE(blocks[1].html, QString("<i>One</i>"));
        QCOMPARE(blocks[2].html, QString("<i>two</i> three"));
        for (const auto &block : blocks) {
            QTextDocument shown;
            shown.setHtml("<p style='white-space: pre-wrap'>" + block.html + "</p>");
            QCOMPARE(shown.toRawText(), block.text);
        }
    }

    // A kept passage is inked where it stands, across emphasis and paragraphs.
    void keptWordsAreInked() {
        const auto blocks = Model::blocksOf("<p>One <em>two &amp; three</em> four.</p><p>Five six.</p>");
        const Model::Snapshot snapshot(blocks);
        const auto spans = snapshot.spans({{"text", "& three four. Five"}});
        QCOMPARE(spans.keys(), QList<int>({0, 1}));
        QCOMPARE(Model::marked(blocks[0], {spans[0]}),
                 QString("One <em>two <span class=\"kept\">&amp; three</span></em><span class=\"kept\"> four.</span>"));
        QCOMPARE(Model::marked(blocks[1], {spans[1]}), QString("<span class=\"kept\">Five</span> six."));
        QVERIFY(snapshot.spans({{"text", "nowhere"}}).isEmpty());
    }

    // An image is a stop of its own that moves no other place.
    void imagesTakeNoRoomInTheText() {
        const auto blocks = Model::blocksOf("<p>Before.</p><figure><img src='http://e.com/a.png' alt='A chart' width='800' height='400'><figcaption>Its caption</figcaption></figure>"
                                            "<img src='https://e.com/face.png' width='32'><img src='data:image/png;base64,AA'><blockquote><p>Said.</p><p>Said again.</p></blockquote>");
        QStringList kinds;
        for (const auto &block : blocks) kinds << block.kind;
        QCOMPARE(kinds, QStringList({"paragraph", "image", "caption", "quote", "quote"}));
        QCOMPARE(blocks[1].image, QString("https://e.com/a.png"));
        QCOMPARE(blocks[1].html, QString("A chart"));
        QCOMPARE(blocks[1].shape, 0.5);
        const Model::Snapshot snapshot(blocks);
        QCOMPARE(snapshot.text, QString("Before. Its caption Said. Said again."));
        QCOMPARE(Model::cursorFor(blocks, Model::placeAt(blocks, 2)), 2);
        QCOMPARE(Model::cursorFor(blocks, Model::placeAt(blocks, 1)), 0);
    }

    void textIsClippedAndQuiet() {
        const QString loud = Model::clip(QString("On\u202e Slow\u0007 Reading\n") + QString("very ").repeated(200), Model::TitleChars);
        QVERIFY(loud.startsWith("On Slow Reading very"));
        QVERIFY(loud.size() <= Model::TitleChars + 1 && loud.endsWith("…"));
        QString many;
        for (int i = 0; i < Model::MaxBlocks + 5; ++i) many += "<p>x</p>";
        QCOMPARE(Model::blocksOf(many).size(), Model::MaxBlocks);
        QVERIFY(Model::problem(500, {{"error", QString("<b>x</b>\u0007").repeated(100)}}).size() <= Model::TitleChars + 1);
    }

    void onlyHttpsLeavesTheMachine() {
        QCOMPARE(Model::httpsOr("https://staging.noeis.io/", Model::Api), QString("https://staging.noeis.io"));
        for (const char *url : {"http://example.com", "javascript:alert(1)", "file:///etc/passwd", "https://", "https://a b", ""})
            QCOMPARE(Model::httpsOr(url, Model::Api), Model::Api);
    }

    void readingRowsAndProblems() {
        const auto rows = Model::readingRows({{"items", QJsonArray{
            QJsonObject{{"_id", "a1"}, {"title", "The slow web"}, {"siteName", "Stratechery"}, {"minutes", 40}},
            QJsonObject{{"_id", "a2"}, {"title", ""}, {"author", "Robin Sloan"}, {"minutes", 6}}}}});
        QCOMPARE(rows.size(), 2);
        QCOMPARE(rows[1].title, QString("Untitled"));
        QCOMPARE(rows[1].detail, QString("Robin Sloan"));
        QVERIFY(Model::readingRows({}).isEmpty());
        QVERIFY(Model::problem(0).contains("could not be reached"));
        QVERIFY(Model::problem(401).contains("Connect from the Noeis mark"));
        QCOMPARE(Model::problem(500, {{"error", "Failed."}}), QString("Failed."));
    }

    // A place round-trips, and the web's own anchors (a sentence inside a
    // paragraph, or a passage running past one) find their paragraph.
    void placesAreFoundAgain() {
        const auto blocks = Model::pieceFrom(article("A", Essay)).blocks;
        const QJsonObject place = Model::placeAt(blocks, 2);
        QCOMPARE(place["anchor"].toObject()["prefix"].toString(), Essay[0] + " " + Essay[1] + " ");
        QCOMPARE(place["anchor"].toObject()["suffix"].toString(), " " + Essay[3]);
        QCOMPARE(place["anchor"].toObject()["startOffsetApprox"].toInt(), int(Essay[0].size() + Essay[1].size() + 2));
        QCOMPARE(place["ratio"].toDouble(), double(Essay[0].size() + Essay[1].size() + 2) / Essay.join(" ").size());
        QCOMPARE(Model::cursorFor(blocks, place), 2);
        QCOMPARE(Model::cursorFor(blocks, {{"anchor", QJsonObject{{"text", "asks for patience"}}}, {"ratio", 0.0}}), 1);
        QCOMPARE(Model::cursorFor(blocks, {{"anchor", QJsonObject{{"text", Essay[3] + " And more after."}}}}), 3);
        QCOMPARE(Model::cursorFor(blocks, {{"anchor", QJsonObject{{"text", "nowhere"}}}, {"ratio", 1.0}}), 3);
    }

    void placesUseCharacterOffsetsAndContext() {
        const auto blocks = Model::blocksOf("Opening words.\n\nRepeated.\n\nA different lead.\n\nRepeated.\n\nEnd.");
        const auto saved = Model::placeAt(blocks, 3);
        QCOMPARE(Model::cursorFor(blocks, saved), 3);
        QCOMPARE(Model::cursorFor(blocks, {{"anchor", QJsonObject{{"text", "Repeated."}, {"prefix", "lead. "}}}}), 3);
        QCOMPARE(Model::cursorFor(blocks, {{"anchor", QJsonObject{{"text", "Repeated."},
            {"startOffsetApprox", saved["anchor"].toObject()["startOffsetApprox"]}}}}), 3);
        const auto longFirst = Model::blocksOf(QString(1800, 'x') + " tail.\n\nShort.\n\nEnd.");
        QCOMPARE(Model::cursorFor(longFirst, {{"ratio", 0.8}}), 0);
        const auto anchor = Model::placeAt(longFirst, 0)["anchor"].toObject();
        QCOMPARE(anchor["text"].toString().size(), 1600);
        QCOMPARE(anchor["suffix"].toString(), QString(80, 'x'));
    }

    // ---- The theme and the language.
    void themeWearsThePalette() {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/theme");
        write(dir.path() + "/theme/colors.toml", "accent = \"#112233\"\nbackground = \"#FFFFFF\"\nforeground = \"#000000\"\nlighter_background = \"#eeeeee\"\n");
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.background(), QString("#ffffff"));
        QCOMPARE(theme.selection(), QString("#eeeeee"));
        QCOMPARE(theme.accentForeground(), QString("white"));
        QCOMPARE(theme.fragment(), QString("omarchy-colors&window=clear&background=ffffff&foreground=000000&accent=112233"));
        write(dir.path() + "/theme/colors.toml", "accent = \"#7aa2f7\"\n");
        QTRY_COMPARE(theme.background(), QString("#1a1b26"));
        QVERIFY(!theme.light());
        write(dir.path() + "/theme/colors.toml", "bg = #EEF0F5  # paper\ncolor7 = \"#222222\"\ncolor1 = '#aa0000'\n");
        QTRY_COMPARE(theme.background(), QString("#eef0f5"));                  // by an older theme's names, bare or not
        QCOMPARE(theme.accent(), QString("#222222"));
        QVERIFY(theme.light() && theme.fragment().contains("&color1=aa0000"));
    }

    // `omarchy display text size` is followed, over what the theme says.
    void textFollowsTheDesktopsSize() {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/theme");
        write(dir.path() + "/theme/shell.toml", "[bar]\nbase-size = 40\n\n[font]\nfamily = \"x\"\nbase-size = 15\n");
        Theme theme(dir.path());
        QCOMPARE(theme.textScale(), 1.25);
        write(dir.path() + "/shell.toml", "[font]\nbase-size = 18\n");
        QTRY_COMPARE(theme.textScale(), 1.5);
    }

    // Corners are asked of Hyprland at first, and again only when it says it reloaded.
    void cornersFollowHyprland() {
        QTemporaryDir dir;
        QLocalServer answers, events;
        int asked = 0, rounding = 6;
        connect(&answers, &QLocalServer::newConnection, this, [&] {
            auto *one = answers.nextPendingConnection();
            connect(one, &QLocalSocket::readyRead, one, [&, one] {
                ++asked;
                one->write(QStringLiteral("{\"option\": \"decoration:rounding\", \"int\": %1, \"set\": true}").arg(rounding).toUtf8());
                one->disconnectFromServer();
            });
        });
        QVERIFY(answers.listen(dir.path() + "/.socket.sock") && events.listen(dir.path() + "/.socket2.sock"));
        Theme theme(dir.path(), nullptr, dir.path());
        QTRY_COMPARE(theme.radius(), 6);
        QTRY_VERIFY(events.hasPendingConnections());
        auto *said = events.nextPendingConnection();
        rounding = 0;
        said->write("windowtitle>>5\nconfigrel");
        said->flush();
        QTest::qWait(150);
        const int before = asked;
        said->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 0);
        QCOMPARE(asked, before + 1);
        rounding = 4;
        said->disconnectFromServer();                                          // it comes back, and asks what it missed
        QTRY_COMPARE_WITH_TIMEOUT(theme.radius(), 4, 5000);
    }

    void theWallpaperFollowsTheBackground() {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/theme/backgrounds");
        write(dir.path() + "/theme/backgrounds/road.webp", "");
        write(dir.path() + "/theme/backgrounds/lake.webp", "");
        Theme theme(dir.path());
        QCOMPARE(theme.wallpaper(), QString());
        QFile::link(dir.path() + "/theme/backgrounds/road.webp", dir.path() + "/background");
        QTRY_COMPARE(theme.wallpaper(), QUrl::fromLocalFile(dir.path() + "/theme/backgrounds/road.webp").toString());
        QFile::remove(dir.path() + "/background");
        QFile::link(dir.path() + "/theme/backgrounds/lake.webp", dir.path() + "/background");
        QTRY_COMPARE(theme.wallpaper(), QUrl::fromLocalFile(dir.path() + "/theme/backgrounds/lake.webp").toString());
    }

    // A painted sky is the one outside: dark before a winter sunrise, whatever
    // the clock would guess, and snowing when it snows.
    void theSkyIsTheOneOutside() {
        const auto reading = [](const char *code) {
            return QJsonObject{{"current_condition", QJsonArray{QJsonObject{{"weatherCode", code}}}},
                {"weather", QJsonArray{QJsonObject{{"astronomy", QJsonArray{QJsonObject{{"sunrise", "07:22 AM"}, {"sunset", "04:21 PM"}}}}}}}};
        };
        const auto at = [](int hour, int minute) { return QDateTime(QDate(2026, 12, 24), QTime(hour, minute)); };
        QCOMPARE(Sky::at(at(5, 48), reading("227")).light, QString("night"));
        QCOMPARE(Sky::at(at(5, 48), reading("227")).weather, QString("snow"));
        QCOMPARE(Sky::at(at(7, 0), reading("113")).light, QString("golden"));
        QCOMPARE(Sky::at(at(12, 0), reading("122")).light, QString("day"));
        QCOMPARE(Sky::at(at(16, 0), reading("113")).light, QString("golden"));
        QCOMPARE(Sky::at(at(18, 0), reading("113")).light, QString("night"));
        QCOMPARE(Sky::at(at(12, 0)).light, QString("day"));      // nobody has said: by the clock
        QCOMPARE(Sky::at(at(12, 0)).weather, QString());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        write(dir.path() + "/language", "pt-BR\n");
        write(dir.path() + "/pt.json", R"({"Kept.": "Guardado."})");
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Reader", "Kept."), QString("Guardado."));
        QVERIFY(translator.translate("Reader", "Opening…").isNull());
    }

    // ---- The outbox.
    void theOutboxWaitsForNoeis() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        noeis.online = false;
        noeis.answers["POST /articles/a1/highlights"] = {200, {{"highlight", QJsonObject{}}}};
        noeis.answers["PUT /api/articles/a1/reading-state"] = {200, {}};
        Library library(&noeis, dir.path());
        QSignalSpy stuck(&library, &Library::stuck);
        library.keep("a1", "a1", {{"text", "Worth keeping."}});
        QTRY_COMPARE(stuck.size(), 1);
        QCOMPARE(stuck[0][0].toInt(), 0);
        library.stop("a1", "a1", {{"ratio", 0.5}}, 3);
        library.stop("a1", "a1", {{"ratio", 0.6}}, 4);
        QCOMPARE(library.waiting(), 2);          // the keep, and only the latest place
        QCOMPARE(library.place("a1"), 4);

        QTRY_COMPARE(stuck.size(), 2);           // the place tried too, and stopped
        noeis.online = true;
        library.flush();
        QTRY_COMPARE(library.waiting(), 0);
        // Oldest first: the passage, then the latest place.
        QCOMPARE(noeis.sent[noeis.sent.size() - 2].method, QString("POST"));
        QCOMPARE(noeis.sent.last().body["ratio"].toDouble(), 0.6);
    }

    void aRefusedPassageDoesNotHoldTheRestBack() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        noeis.answers["POST /articles/a1/highlights"] = {422, {{"error", "Highlight text is required."}}};
        noeis.answers["POST /articles/a2/highlights"] = {200, {}};
        Library library(&noeis, dir.path());
        QSignalSpy stuck(&library, &Library::stuck);
        library.keep("a1", "a1", {{"text", "x"}});
        library.keep("a2", "a2", {{"text", "Worth keeping."}});
        QTRY_COMPARE(library.waiting(), 0);
        QCOMPARE(stuck.first()[0].toInt(), 422);

        noeis.answers["POST /articles/a1/highlights"] = {401, {}};
        library.keep("a1", "a1", {{"text", "Worth keeping."}});
        QTRY_COMPARE(stuck.size(), 2);
        QCOMPARE(library.waiting(), 1);          // a refused connection keeps it for later

        noeis.answers["POST /articles/a1/highlights"] = {403, {}};
        library.flush();
        QTRY_COMPARE(stuck.size(), 3);
        QCOMPARE(library.waiting(), 1);          // so does a permission the desktop does not hold yet
    }

    void aFilesKeepsWaitForItsUpload() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        noeis.answers["POST /articles/b9/highlights"] = {200, {}};
        Library library(&noeis, dir.path());
        library.keep("file:abc", "", {{"text", "From the book.", }, {"page", 3}});
        QTest::qWait(20);
        QCOMPARE(library.waiting(), 1);
        library.fileIsArticle("abc", "b9");
        QTRY_COMPARE(library.waiting(), 0);
        QCOMPARE(noeis.sent.last().body["page"].toInt(), 3);
        QCOMPARE(library.articleForFile("abc"), QString("b9"));
    }

    // ---- Books on this machine.
    void markdownReadsByParagraph() {
        const auto blocks = Document::markdownBlocks("# Title\n\nA paragraph\nover two lines.\n\n> A quote\n\n- an item\n");
        QCOMPARE(blocks.size(), 4);
        QCOMPARE(blocks[1].text, QString("A paragraph over two lines."));
        QCOMPARE(blocks[2].kind, QString("quote"));
        QCOMPARE(blocks[3].kind, QString("item"));
    }

    void pdfPagesBecomeParagraphs() {
        const auto joined = Document::pdfPageBlocks("A sentence broken over a line, with a hyph-\nenated word that runs on.\nShort.\n\nNext one.", 7);
        QCOMPARE(joined.size(), 3);
        QCOMPARE(joined[0].text, QString("A sentence broken over a line, with a hyphenated word that runs on."));
        QCOMPARE(joined[2].page, 7);

        QTemporaryDir dir;
        const QString path = dir.path() + "/essay.pdf";
        {
            QPdfWriter pdf(path);
            pdf.setTitle("A Made-Up Essay");
            QPainter painter(&pdf);
            painter.setFont(QFont("sans", 12));
            painter.drawText(QRect(0, 0, 8000, 400), "The first page holds this sentence.");
            pdf.newPage();
            painter.drawText(QRect(0, 0, 8000, 400), "The second page holds another.");
        }
        const auto read = Document::read(path);
        QVERIFY2(read.problem.isEmpty(), qPrintable(read.problem));
        QCOMPARE(read.piece.title, QString("A Made-Up Essay"));
        QCOMPARE(read.piece.blocks.size(), 2);
        QCOMPARE(read.piece.blocks[1].page, 2);
        QVERIFY(read.piece.blocks[1].text.contains("second page"));

        // The window reads it on a worker into the same blocks.
        FakeNoeis noeis;
        noeis.signedIn = false;
        Library library(&noeis, dir.path() + "/data");
        Reader reader(&noeis, &library);
        reader.openFile(path);
        QTRY_COMPARE(reader.blocks().size(), 2);
        QCOMPARE(reader.blocks()[1].toMap()["page"].toInt(), 2);
    }

    void epubReadsInSpineOrder() {
        QTemporaryDir dir;
        const QString root = dir.path() + "/book";
        QDir().mkpath(root + "/META-INF");
        QDir().mkpath(root + "/OEBPS");
        write(root + "/mimetype", "application/epub+zip");
        write(root + "/META-INF/container.xml", "<?xml version='1.0'?><container xmlns='urn:oasis:names:tc:opendocument:xmlns:container' version='1.0'><rootfiles><rootfile full-path='OEBPS/content.opf' media-type='application/oebps-package+xml'/></rootfiles></container>");
        write(root + "/OEBPS/content.opf", "<?xml version='1.0'?><package xmlns='http://www.idpf.org/2007/opf' version='3.0'><metadata xmlns:dc='http://purl.org/dc/elements/1.1/'><dc:title>A Made-Up Book</dc:title><dc:creator>A. Writer</dc:creator></metadata><manifest><item id='one' href='one.xhtml' media-type='application/xhtml+xml'/><item id='two' href='two%20b.xhtml' media-type='application/xhtml+xml'/></manifest><spine><itemref idref='two'/><itemref idref='one'/></spine></package>");
        write(root + "/OEBPS/one.xhtml", "<html><body><h1>Chapter Two</h1><p>Later.</p></body></html>");
        write(root + "/OEBPS/two b.xhtml", "<html><body><h1>Chapter One</h1><p>First, in spine order.</p></body></html>");
        QProcess zip;
        zip.setWorkingDirectory(root);
        zip.start("bsdtar", {"--format", "zip", "-cf", dir.path() + "/book.epub", "mimetype", "META-INF", "OEBPS"});
        QVERIFY(zip.waitForFinished() && zip.exitCode() == 0);
        const auto read = Document::read(dir.path() + "/book.epub");
        QVERIFY2(read.problem.isEmpty(), qPrintable(read.problem));
        QCOMPARE(read.piece.title, QString("A Made-Up Book"));
        QCOMPARE(read.piece.byline, QString("A. Writer"));
        QCOMPARE(read.piece.blocks.first().text, QString("Chapter One"));
        QCOMPARE(read.piece.blocks.last().text, QString("Later."));
    }

    // ---- The window's work, end to end against a fake Noeis.
    void readingOrderAndRooms() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        noeis.answers["GET /api/library/reading/desktop"] = {200, {{"items", QJsonArray{
            QJsonObject{{"_id", "a1"}, {"section", "reading"}, {"title", "Essay"}, {"author", "Jane"}, {"ratio", 0.3}},
            QJsonObject{{"_id", "w1"}, {"section", "next"}, {"kind", "writer"}},
            QJsonObject{{"_id", "b1"}, {"section", "next"}, {"kind", "book"}}}}}};
        noeis.answers["GET /articles/a1"] = {200, article("Essay", Essay)};
        Library library(&noeis, dir.path());
        Reader reader(&noeis, &library);
        QSignalSpy visits(&reader, &Reader::visit);
        reader.start();
        QTRY_COMPARE(reader.rows().size(), 3);
        QCOMPARE(reader.rows()[0].toMap()["detail"].toString(), QString("Reading now  ·  Jane"));
        QVERIFY(reader.rows()[0].toMap()["started"].toBool());
        reader.select(1);
        reader.select(2);
        QCOMPARE(visits.size(), 2);
        QCOMPARE(visits[0][0].toString(), QString("/library/writers/w1?open=next"));
        QCOMPARE(visits[1][0].toString(), QString("/books/b1"));
        QCOMPARE(noeis.count("GET", "/articles/a1"), 1);
        QCOMPARE(noeis.count("GET", "/articles/w1"), 0);
        QCOMPARE(noeis.count("GET", "/articles/b1"), 0);
        noeis.answers["GET /api/library/reading/desktop"] = {200, {{"items", QJsonArray{
            QJsonObject{{"_id", "b1"}, {"section", "reading"}, {"kind", "book"}},
            QJsonObject{{"_id", "a1"}, {"section", "next"}, {"title", "Essay"}}}}}};
        reader.refreshReading();
        QTRY_COMPARE(reader.index(), 1);
        QCOMPARE(reader.rows().size(), 2);
        QCOMPARE(reader.rows()[0].toMap()["id"].toString(), QString("b1"));
        QCOMPARE(reader.path(), Model::articlePath("a1"));
    }

    void readingResumesAndKeeps() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        noeis.answers["GET /api/library/reading/desktop"] = {200, {{"items", QJsonArray{
            QJsonObject{{"_id", "a1"}, {"title", "On Patience"}, {"minutes", 6}},
            QJsonObject{{"_id", "a2"}, {"title", "Another"}, {"minutes", 9}}}}}};
        noeis.answers["GET /articles/a1"] = {200, article("On Patience", Essay)};
        noeis.answers["GET /api/articles/a1/highlights"] = {200, Noeis::decode(R"([{"_id":"h1","text":"The first paragraph sets the table."}])")};
        noeis.answers["GET /articles/a2"] = {200, article("Another", {"Only paragraph."})};
        noeis.answers["GET /api/articles/a1/reading-state"] = {200, {{"readingState", QJsonObject{
            {"anchor", QJsonObject{{"text", "asks for patience"}}}, {"ratio", 0.3}}}}};
        noeis.answers["PUT /api/articles/a1/reading-state"] = {200, {}};
        noeis.answers["POST /articles/a1/highlights"] = {200, {}};
        Library library(&noeis, dir.path());
        Reader reader(&noeis, &library);

        reader.start();
        QTRY_COMPARE(reader.title(), QString("On Patience"));
        QTRY_COMPARE(reader.cursor(), 1);                        // where the web stopped
        QTRY_COMPARE(reader.kept(), QVariantList{QVariant(0)});              // a passage already kept
        QTRY_VERIFY(!library.cached("article:a2").isEmpty());    // tonight's reading, ahead of time

        reader.step(1);
        reader.keep("The one.");
        QCOMPARE(reader.kept(), QVariantList({0, 2}));
        QTRY_COMPARE(noeis.count("POST", "/articles/a1/highlights"), 1);
        const auto kept = std::find_if(noeis.sent.begin(), noeis.sent.end(), [](const auto &s) { return s.method == "POST"; });
        QCOMPARE(kept->body["text"].toString(), Essay[2]);
        QCOMPARE(kept->body["note"].toString(), QString("The one."));

        reader.turn(1);                                          // turning writes the place down
        QTRY_COMPARE(noeis.count("PUT", "/api/articles/a1/reading-state"), 1);
        QCOMPARE(library.place("a1"), 2);
        QTRY_COMPARE(reader.title(), QString("Another"));

        noeis.online = false;                                    // offline, the copy kept here opens
        reader.turn(-1);
        QCOMPARE(reader.title(), QString("On Patience"));
        QCOMPARE(reader.cursor(), 2);
        QTRY_VERIFY(reader.line().startsWith("Offline"));
    }

    // Everything kept answers from this desktop, the rarer the shared words the better.
    void recallFindsWhatYouKeep() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        QJsonArray items;
        for (int i = 0; i < 40; ++i)
            items.append(QJsonObject{{"_id", QString::number(i)}, {"articleId", "a"}, {"articleTitle", "Filler"}, {"text", QStringLiteral("The people said plain thing%1.").arg(i)}});
        items.append(QJsonObject{{"_id", "p"}, {"articleId", "a7"}, {"articleTitle", "On Patience"}, {"createdAt", "2025-03-04T12:00:00Z"}, {"text", "Investors who wait let compounding work."}});
        items.append(QJsonObject{{"_id", "q"}, {"articleId", "a8"}, {"articleTitle", ""}, {"text", "Compounding needs quiet people."}});
        noeis.answers["GET /api/highlights/all"] = {200, {{"items", items}}};
        Library library(&noeis, dir.path());
        const auto ids = [](const Recall &recall) {
            QStringList ids;
            for (const auto &one : recall.found()) ids << one.toMap().value("id").toString();
            return ids;
        };
        Recall recall(&noeis, &library);
        recall.ask("compounding");
        QTRY_VERIFY(recall.ready());
        QCOMPARE(ids(recall), QStringList({"q", "p"}));                       // asked before they came, answered when they did
        recall.ask("The people investing patiently in compounding");
        QCOMPARE(ids(recall).first(), QString("p"));                          // investing finds investors
        QCOMPARE(Recall::quote(recall.found().value(0).toMap()), QString("“Investors who wait let compounding work.” — On Patience"));
        recall.ask("comp");                                                   // a word half typed
        QCOMPARE(ids(recall).size(), 2);
        recall.ask("nowhere");
        QVERIFY(ids(recall).isEmpty());
        recall.ask("");
        QVERIFY(ids(recall).isEmpty());

        noeis.online = false;                                                 // the copy is fresh: nothing is asked, and it answers
        Recall offline(&noeis, &library);
        offline.ask("compounding");
        QCOMPARE(ids(offline).size(), 2);
        QCOMPARE(noeis.count("GET", "/api/highlights/all"), 1);
    }

    // While a question is on your desk, what you keep answers it unasked, and leans to it.
    void recallLeansToTheDesk() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        QJsonArray items;
        for (int i = 0; i < 40; ++i) items.append(QJsonObject{{"_id", QString::number(i)}, {"text", QStringLiteral("Plain thing%1.").arg(i)}});
        items.append(QJsonObject{{"_id", "p"}, {"text", "Compounding needs quiet."}});
        items.append(QJsonObject{{"_id", "q"}, {"text", "Compounding needs founders."}});
        noeis.answers["GET /api/highlights/all"] = {200, {{"items", items}}};
        noeis.answers["GET /api/questions/q1"] = {200, {{"text", "Do founders matter?"}}};
        Library library(&noeis, dir.path());
        Reader reader(&noeis, &library);
        const auto first = [&](const QString &words) {
            Recall recall(&noeis, &library);
            recall.renew();
            recall.ask(words);
            return recall.found().value(0).toMap().value("id").toString();
        };
        QCOMPARE(first("compounding"), QString("p"));
        reader.setDesk("/think?tab=questions&questionId=q1", "", true);
        QTRY_COMPARE(reader.desk().value("asks").toString(), QString("Do founders matter?"));
        QCOMPARE(first("compounding"), QString("q"));
        QCOMPARE(first(""), QString("q"));
        reader.setDesk("/think?tab=questions&questionId=q1", "/library", false);       // put away
        QCOMPARE(first(""), QString());
        QCOMPARE(reader.desk().value("beside").toString(), QString("/library"));
        reader.setDesk("/think?tab=questions&questionId=q1", "", true);                // and back, already known
        QCOMPARE(noeis.count("GET", "/api/questions/q1"), 1);
    }

    // Words from any app become a source, and the passage waits for its name.
    void wordsFromAnyAppAreKeptWithWhy() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        noeis.online = false;
        noeis.answers["POST /api/import/text"] = {201, {{"article", QJsonObject{{"_id", "n1"}}}}};
        noeis.answers["POST /articles/n1/highlights"] = {200, {}};
        Library library(&noeis, dir.path());
        library.cache(Library::Passages, {{"items", QJsonArray()}});
        library.jot("Wait for the fat pitch.", "Same as the farm.", "Letters");
        QCOMPARE(library.settle(), 0);
        QCOMPARE(library.waiting(), 2);
        const QString once = noeis.sent.first().body["captureId"].toString();
        noeis.online = true;
        QCOMPARE(library.settle(), -1);
        QCOMPARE(library.waiting(), 0);
        const auto &jot = noeis.sent[noeis.sent.size() - 2], &keep = noeis.sent.last();
        QCOMPARE(jot.body["captureId"].toString(), once);                     // sent again, it is the same source
        QCOMPARE(jot.body["title"].toString(), QString("Letters"));
        QCOMPARE(keep.path, QString("/articles/n1/highlights"));
        QCOMPARE(keep.body, QJsonObject({{"text", "Wait for the fat pitch."}, {"note", "Same as the farm."}}));
        QVERIFY(library.age(Library::Passages) > 1000);                       // the copy is no longer all you keep

        noeis.answers["POST /api/import/text"] = {400, {}};
        library.jot("x", "", "");
        QCOMPARE(library.settle(), 400);
        QCOMPARE(library.waiting(), 0);                                       // refused, it leaves nothing behind
        library.keep("file:abc", "", {{"text", "From a book still uploading."}});
        QCOMPARE(library.settle(), -1);                                       // which is not waited for
    }

    void aWindowIsNamedWithoutItsApp() {
        const auto shown = [](const char *title, const char *app) { return Model::shownIn({{"title", title}, {"class", app}}); };
        QCOMPARE(shown("On Patience - Essays - Chromium", "chromium"), QString("On Patience - Essays"));
        QCOMPARE(shown("On Patience — Mozilla Firefox", "org.mozilla.firefox"), QString("On Patience"));
        QCOMPARE(shown("Notes - Draft", "foot"), QString("Notes - Draft"));
        QCOMPARE(shown("", ""), QString());
    }

    // One old passage near what you keep now, a connection from each piece, each met once.
    void anEveningEnds() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        QJsonArray items;
        for (int i = 0; i < 40; ++i)
            items.append(QJsonObject{{"_id", QString::number(i)}, {"articleId", "a0"}, {"createdAt", "2020-01-01T00:00:00Z"}, {"text", QStringLiteral("Plain filler sentence about thing%1 and nothing much.").arg(i)}});
        const QString old = "Investors who wait let compounding do nearly all of the work.";
        items.append(QJsonObject{{"_id", "old"}, {"articleId", "a7"}, {"articleTitle", "On Patience"}, {"createdAt", "2021-03-04T12:00:00Z"}, {"text", old}});
        items.append(QJsonObject{{"_id", "new"}, {"articleId", "a8"}, {"articleTitle", "Lately"}, {"createdAt", now}, {"text", "Compounding rewards investors who can wait it out quietly."}});
        noeis.answers["GET /api/highlights/all"] = {200, {{"items", items}}};
        const auto to = [](const QString &quote) { return QJsonObject{{"title", "T"}, {"quote", quote}}; };
        noeis.answers["GET /api/added/a8"] = {200, {{"added", QJsonArray{
            QJsonObject{{"key", "highlight:1"}, {"kind", "echo"}, {"to", to("Agrees.")}},
            QJsonObject{{"key", "highlight:2"}, {"kind", "argues"}, {"to", to("Disagrees.")}},
            QJsonObject{{"key", "highlight:3"}, {"kind", "argues"}, {"inked", "x"}, {"to", to("Settled.")}}}}}};
        for (const char *path : {"/articles/a7/highlights", "/api/added/a8/ink", "/api/added/a8/strike"})
            noeis.answers["POST " + QString(path)] = {200, {}};
        Library library(&noeis, dir.path());
        const auto gather = [&] {
            QString out, err;
            QTextStream o(&out), e(&err);
            return Cli::run({"nightstand", "gather"}, noeis, library, o, e);
        };
        QCOMPARE(gather(), 0);

        Evening evening(&library);
        QCOMPARE(evening.left(), 2);
        QCOMPARE(evening.card()["text"].toString(), old);
        evening.answer(true);
        library.settle();
        QCOMPARE(noeis.sent.last().path, QString("/articles/a7/highlights"));
        QCOMPARE(noeis.sent.last().body["text"].toString(), old);             // the Library knows it by its words
        QVERIFY(noeis.sent.last().body["note"].toString().startsWith("Still true · "));
        QCOMPARE(evening.card()["text"].toString(), QString("“Disagrees.”"));  // an argument first
        evening.answer(false);
        library.settle();
        QCOMPARE(noeis.sent.last().path, QString("/api/added/a8/strike"));
        QCOMPARE(noeis.sent.last().body, QJsonObject({{"key", "highlight:2"}, {"title", "T"}, {"quote", "Disagrees."}}));
        QVERIFY(evening.card().isEmpty());
        evening.answer(true);                                                 // nothing more to answer

        QCOMPARE(gather(), 0);                                                // tomorrow, what was not met
        Evening tomorrow(&library);
        QCOMPARE(tomorrow.left(), 1);
        QCOMPARE(tomorrow.card()["text"].toString(), QString("“Agrees.”"));
        tomorrow.pass();
        QCOMPARE(gather(), 1);
    }

    // A passage that touches a view asks which way, and the answer is the connection.
    void aKeptPassageMayBearOnAView() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        noeis.answers["GET /articles/a1"] = {200, article("On Patience", {"Patient investors outlast clever ones.", "Nothing here."})};
        noeis.answers["GET /api/brief"] = {200, {{"view", QJsonArray{
            QJsonObject{{"id", "v1"}, {"held", "Rates will fall."}}, QJsonObject{{"id", "v2"}, {"held", "Clever investors lose to patient ones."}}}}}};
        noeis.answers["POST /articles/a1/highlights"] = {200, {}};
        noeis.answers["POST /api/added/a1/ink"] = {200, {}};
        Library library(&noeis, dir.path());
        Reader reader(&noeis, &library);
        reader.openPiece("a1");
        QTRY_COMPARE(reader.length(), 2);
        QTRY_VERIFY(library.age("views") < 60);
        reader.nextView();
        QVERIFY(reader.view().isEmpty());                                     // nothing kept, nothing asked
        reader.keep();
        QCOMPARE(reader.view(), QString("Clever investors lose to patient ones."));
        reader.nextView();
        QCOMPARE(reader.view(), QString("Rates will fall."));
        reader.nextView();
        reader.bear(false);
        QVERIFY(reader.view().isEmpty());
        QTRY_COMPARE(noeis.count("POST", "/api/added/a1/ink"), 1);
        QCOMPARE(noeis.sent.last().body, QJsonObject({{"key", "wiki_page:v2"}, {"kind", "argues"}}));
        reader.moveTo(1);
        reader.keep();
        QVERIFY(reader.view().isEmpty());                                     // it touches none, so none is offered
        reader.nextView();
        QVERIFY(!reader.view().isEmpty());                                    // but can be asked for
        reader.moveTo(0);
        QVERIFY(reader.view().isEmpty());
    }

    // The desktop is hushed only where it was not, and put back as it was.
    void quietPutsBackOnlyWhatItChanged() {
        QTemporaryDir dir;
        const auto tool = [&](const QString &name, const QByteArray &body) {
            write(dir.path() + "/" + name, "#!/bin/bash\n" + body);
            QFile::setPermissions(dir.path() + "/" + name, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        };
        tool("omarchy-shell", "[[ $2 == isDnd ]] && cat $S/dnd; [[ $2 == setDnd ]] && echo $3 > $S/dnd; true\n");
        tool("omarchy-toggle-nightlight", "n=$(cat $S/night); [[ $1 == --status ]] && { echo \"{\\\"enabled\\\":$n}\"; exit; }; [[ $n == true ]] && echo false > $S/night || echo true > $S/night\n");
        const auto is = [&](const QString &name) { QFile file(dir.path() + "/" + name); return file.open(QIODevice::ReadOnly) ? QString(file.readAll().trimmed()) : QString(); };
        const auto quiet = [&](const QString &to) {
            QProcess run;
            auto env = QProcessEnvironment::systemEnvironment();
            env.insert("PATH", dir.path() + ":" + env.value("PATH"));
            env.insert("S", dir.path());
            env.insert("XDG_STATE_HOME", dir.path());
            run.setProcessEnvironment(env);
            run.start("bash", {QFINDTESTDATA("../src/quiet.sh"), to});
            QVERIFY(run.waitForFinished());
            QCOMPARE(run.exitCode(), 0);
        };
        for (const QString dnd : {"on", "off"})
            for (const QString night : {"true", "false"}) {
                write(dir.path() + "/dnd", dnd.toUtf8());
                write(dir.path() + "/night", night.toUtf8());
                quiet("off");                                                 // nothing to undo
                QCOMPARE(is("dnd") + is("night"), dnd + night);
                quiet("on");
                QCOMPARE(is("dnd") + is("night"), QString("ontrue"));
                quiet("on");                                                  // twice is once
                quiet("off");
                QCOMPARE(is("dnd") + is("night"), dnd + night);
            }
    }

    // From the list, a piece of Noeis's opens in its room and a file of yours here.
    void theListOpensPiecesInTheirRoom() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        noeis.online = false;
        Library library(&noeis, dir.path());
        Reader reader(&noeis, &library);
        QSignalSpy visits(&reader, &Reader::visit);
        write(dir.path() + "/mine.md", "One.\n\nTwo.\n");
        reader.openPiece("a1");
        reader.openFile(dir.path() + "/mine.md");
        QCOMPARE(reader.index(), 0);
        reader.open(1);
        QCOMPARE(visits.size(), 1);
        QCOMPARE(visits[0][0].toString(), Model::articlePath("a1"));
        QCOMPARE(reader.index(), 0);
        reader.open(0);
        QCOMPARE(visits.size(), 1);
    }

    // A copy that is still the piece is not drawn over itself, nor written again.
    void anUnchangedPieceIsShownOnce() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        noeis.answers["GET /articles/a1"] = {200, article("On Patience", Essay)};
        Library library(&noeis, dir.path());
        library.cache("article:a1", article("On Patience", Essay));
        Reader reader(&noeis, &library);
        QSignalSpy drawn(&reader, &Reader::pieceChanged);
        reader.openPiece("a1");
        QCOMPARE(reader.length(), 4);
        QTRY_COMPARE(noeis.count("GET", "/api/added/a1"), 1);
        QTest::qWait(20);
        QCOMPARE(drawn.size(), 1);
        noeis.answers["GET /articles/a1"] = {200, article("On Patience", Essay.mid(1))};
        reader.openPiece("a1");
        QTRY_COMPARE(reader.length(), 3);                        // a changed one is
    }

    // Words picked by sentence, by finding or by hand are what is kept, where they stand.
    void thePickedWordsAreKept() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        noeis.answers["GET /articles/a1"] = {200, article("On Patience", {"Wait. The second wait is longer.", "No.", "Then wait."})};
        noeis.answers["POST /articles/a1/highlights"] = {200, {}};
        Library library(&noeis, dir.path());
        Reader reader(&noeis, &library);
        reader.openPiece("a1");
        QTRY_COMPARE(reader.length(), 3);
        const auto picked = [&] { return qMakePair(reader.pickedFrom(), reader.pickedTo()); };
        reader.pickSentence();
        QCOMPARE(picked(), qMakePair(0, 5));
        reader.pickSentence();
        QCOMPARE(picked(), qMakePair(6, 32));
        reader.keep();
        QCOMPARE(picked(), qMakePair(0, 0));
        QTRY_COMPARE(noeis.count("POST", "/articles/a1/highlights"), 1);
        const auto kept = std::find_if(noeis.sent.begin(), noeis.sent.end(), [](const auto &s) { return s.method == "POST"; })->body;
        QCOMPARE(kept["text"].toString(), QString("The second wait is longer."));
        QCOMPARE(kept["anchor"].toObject()["prefix"].toString(), QString("Wait. "));
        QCOMPARE(kept["anchor"].toObject()["startOffsetApprox"].toInt(), 6);

        QCOMPARE(reader.seek("WAIT", 0), QString("1 / 3"));
        QCOMPARE(reader.seek("wait", 1), QString("2 / 3"));
        QCOMPARE(picked(), qMakePair(17, 21));
        QCOMPARE(reader.seek("wait", 1), QString("3 / 3"));
        QCOMPARE(reader.cursor(), 2);
        QCOMPARE(reader.seek("wait", 1), QString("1 / 3"));
        QCOMPARE(reader.seek("wait", -1), QString("3 / 3"));
        QCOMPARE(reader.seek("nowhere", 0), QString("0"));
        reader.pickSentence();
        reader.step(-1);
        QCOMPARE(picked(), qMakePair(0, 0));                     // another paragraph, nothing picked
    }

    // Scrolling to a paragraph writes the place down as stepping does, once.
    void scrollingKeepsYourPlace() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        noeis.answers["GET /api/library/reading/desktop"] = {200, {{"items", QJsonArray{QJsonObject{{"_id", "a1"}, {"title", "On Patience"}}}}}};
        noeis.answers["GET /articles/a1"] = {200, article("On Patience", Essay)};
        noeis.answers["PUT /api/articles/a1/reading-state"] = {200, {}};
        Library library(&noeis, dir.path());
        Reader reader(&noeis, &library);
        reader.start();
        QTRY_COMPARE(reader.blocks().size(), 4);

        reader.moveTo(0);
        reader.stopHere();
        QCOMPARE(library.place("a1"), -1);                       // staying put is not a move
        reader.moveTo(2);
        reader.moveTo(3);
        QTRY_COMPARE(noeis.count("PUT", "/api/articles/a1/reading-state"), 1);
        QCOMPARE(library.place("a1"), 3);
        reader.setNoting(true);
        reader.moveTo(0);
        QCOMPARE(reader.cursor(), 3);                            // a note stays with its paragraph
    }

    // The end of a piece: what it added is walked to after the last paragraph,
    // inked or struck through the outbox, and there offline too.
    void theEndingIsInkedOrStruck() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        auto connection = [](const char *kind, const char *key, const QJsonObject &to) {
            return QJsonObject{{"kind", kind}, {"key", key}, {"to", to}, {"inked", QJsonValue::Null}};
        };
        const QJsonObject echo = connection("echo", "highlight:h1", {{"type", "highlight"}, {"id", "h1"}, {"articleId", "a7"}, {"title", "On Waiting"}, {"quote", "Patience is\u202e a practice."}});
        QJsonObject argues = connection("argues", "wiki_page:w1", {{"type", "wiki_page"}, {"id", "w1"}, {"title", "Speed"}, {"quote", "Faster is better."}});
        argues["says"] = "Slow is better.";
        const QJsonObject answers = connection("answers", "question:q1", {{"type", "question"}, {"id", "q1"}, {"title", "Why wait?"}});
        noeis.answers["GET /api/library/reading/desktop"] = {200, {{"items", QJsonArray{QJsonObject{{"_id", "a1"}, {"title", "On Patience"}}}}}};
        noeis.answers["GET /articles/a1"] = {200, article("On Patience", Essay)};
        noeis.answers["GET /api/added/a1"] = {200, {{"added", QJsonArray{echo, argues, answers}}}};
        noeis.answers["PUT /api/articles/a1/reading-state"] = {200, {}};
        noeis.answers["POST /api/added/a1/ink"] = {200, {}};
        noeis.answers["POST /api/added/a1/strike"] = {200, {}};
        Library library(&noeis, dir.path());
        Reader reader(&noeis, &library);
        reader.start();
        QTRY_COMPARE(reader.added().size(), 3);
        QTRY_COMPARE(reader.blocks().size(), Essay.size());
        QCOMPARE(reader.added()[0].toMap()["text"].toString(), QString("“Patience is a practice.”"));
        QCOMPARE(reader.added()[1].toMap()["says"].toString(), QString("Slow is better."));
        QCOMPARE(reader.added()[2].toMap()["text"].toString(), QString("Why wait?"));
        QCOMPARE(Model::connectionPath(echo), QString("/library?articleId=a7&highlightId=h1"));
        QCOMPARE(Model::connectionPath(argues), QString("/wiki/workspace?page=w1"));
        QCOMPARE(Model::connectionPath(answers), QString("/think?tab=questions&questionId=q1"));

        reader.ink();                                            // among the paragraphs, nothing to ink
        QCOMPARE(noeis.count("POST", "/api/added/a1/ink"), 0);
        for (int i = 0; i < 4; ++i) reader.step(1);
        QCOMPARE(reader.cursor(), 4);
        reader.keep();                                           // nor a paragraph to keep at the end
        reader.ink();
        reader.ink();                                            // once is enough
        QTRY_COMPARE(noeis.count("POST", "/api/added/a1/ink"), 1);
        const auto inked = std::find_if(noeis.sent.begin(), noeis.sent.end(), [](const auto &s) { return s.method == "POST"; });
        QCOMPARE(inked->body, QJsonObject({{"key", "highlight:h1"}, {"kind", "echo"}}));
        reader.strike();                                         // what is inked is not struck
        reader.step(1);
        reader.strike();
        QTRY_COMPARE(noeis.count("POST", "/api/added/a1/strike"), 1);
        QCOMPARE(noeis.sent.last().body["key"].toString(), QString("wiki_page:w1"));
        QCOMPARE(reader.added().size(), 2);
        reader.stopHere();                                       // the end is the last paragraph's place
        QCOMPARE(library.place("a1"), 3);

        noeis.online = false;
        Reader later(&noeis, &library);
        later.start();
        QCOMPARE(later.added().size(), 2);
        QVERIFY(later.added()[0].toMap()["inked"].toBool());
    }

    // A piece named by the plugin opens at the passage named with it.
    void aPieceOpensAtItsPassage() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        QJsonObject piece = article("On Patience", Essay);
        piece["highlights"] = QJsonArray{QJsonObject{{"_id", "h3"}, {"text", Essay[2]}}};
        noeis.answers["GET /articles/a9"] = {200, piece};
        Library library(&noeis, dir.path());
        Reader reader(&noeis, &library);
        reader.openPiece("a9", "h3");
        QTRY_COMPARE(reader.title(), QString("On Patience"));
        QCOMPARE(reader.cursor(), 2);
        QCOMPARE(reader.rows()[0].toMap()["title"].toString(), QString("On Patience"));
        reader.openPiece("a9");
        QCOMPARE(reader.rows().size(), 1);
    }

    void separateMarksSurviveOfflineAndRespectSelection() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        noeis.answers["GET /articles/a9"] = {200, article("On Patience", {"Again.", "Pause.", "Again."})};
        const auto marks = Noeis::decode(R"([{"_id":"h3","text":"Again.","anchor":{"text":"Again.","prefix":"Pause. "}}])");
        noeis.answers["GET /api/articles/a9/highlights"] = {200, marks};
        Library library(&noeis, dir.path());
        Reader reader(&noeis, &library);
        reader.openPiece("a9", "h3");
        QTRY_COMPARE(reader.cursor(), 2);
        QCOMPARE(reader.kept(), QVariantList{QVariant(2)});
        QCOMPARE(noeis.count("GET", "/api/articles/a9/reading-state"), 0);
        reader.stopHere();
        QCOMPARE(noeis.count("PUT", "/api/articles/a9/reading-state"), 0);
        noeis.online = false;
        Reader offline(&noeis, &library);
        offline.openPiece("a9", "h3");
        QCOMPARE(offline.cursor(), 2);
        QTRY_VERIFY(offline.line().startsWith("Offline"));
        QCOMPARE(offline.kept(), QVariantList{QVariant(2)});
        QCOMPARE(Noeis::decode("[]").value("items"), QJsonValue(QJsonArray()));
        QVERIFY(!Noeis::decode("[").contains("items"));
    }

    void draftsStayOnTheirOriginalParagraph() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        Library library(&noeis, dir.path());
        library.cache("article:a9", article("Cached", Essay));
        noeis.answers["GET /articles/a9"] = {200, article("Fresh", Essay)};
        noeis.answers["GET /api/articles/a9/reading-state"] = {200, {{"readingState", QJsonObject{{"ratio", 1.0}}}}};
        Reader reader(&noeis, &library);
        reader.openPiece("a9");
        reader.setNoting(true);
        reader.openPiece("other");
        reader.step(1);
        QCoreApplication::processEvents();
        QCOMPARE(reader.title(), QString("Cached"));
        QCOMPARE(reader.cursor(), 0);
        reader.keep("The draft.");
        reader.setNoting(false);
        QCOMPARE(noeis.count("POST", "/articles/a9/highlights"), 1);
        QCOMPARE(noeis.sent.last().body["text"].toString(), Essay[0]);
        reader.openPiece("other");
        QCOMPARE(noeis.count("GET", "/articles/other"), 1);
    }

    void lateRepliesCannotUndoAStep() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        Library library(&noeis, dir.path());
        library.cache("article:a9", article("Cached", Essay));
        noeis.answers["GET /articles/a9"] = {200, article("Fresh", Essay)};
        noeis.answers["GET /api/articles/a9/highlights"] = {200, Noeis::decode(R"([{"_id":"h3","text":"The third is the one worth keeping."}])")};
        noeis.answers["GET /api/articles/a9/reading-state"] = {200, {{"readingState", QJsonObject{{"ratio", 1.0}}}}};
        Reader reader(&noeis, &library);
        reader.openPiece("a9", "h3");
        reader.step(1);
        QTRY_COMPARE(reader.kept(), QVariantList{QVariant(2)});
        QCOMPARE(reader.cursor(), 1);
        reader.openPiece("a9");
        reader.step(1);
        QTRY_COMPARE(noeis.count("GET", "/api/articles/a9/reading-state"), 1);
        QCoreApplication::processEvents();
        QCOMPARE(reader.cursor(), 2);
    }

    // A shelf is lent to try it with, and goes back when asked or once there is an account.
    void aShelfIsLentAndGivenBack() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        noeis.signedIn = false;
        QString out, err;
        QTextStream o(&out), e(&err);
        {
            Library library(&noeis, dir.path());
            QCOMPARE(Cli::run({"nightstand", "fortune"}, noeis, library, o, e), 0);
            QVERIFY2(out.startsWith("“") && out.contains("” — "), qPrintable(out));
            QVERIFY(library.held().isEmpty());
            Reader reader(&noeis, &library);
            QVERIFY(!reader.borrowed());
            reader.borrow(true);
            QVERIFY(reader.borrowed());
            Recall recall(&noeis, &library);
            recall.ask("I never notice how much time I lose.");
            QVERIFY(recall.found().size() >= 3);
            reader.borrow(false);
            QVERIFY(!reader.borrowed());
            reader.borrow(true);
        }
        noeis.signedIn = true;
        QVERIFY(Library(&noeis, dir.path()).held().isEmpty());
        QVERIFY(noeis.uploaded.isEmpty());
    }

    // Every language says everything the app says.
    void everyCatalogIsWhole() {
        QStringList said;
        const QDir src(QFINDTESTDATA("../src"));
        static const QRegularExpression call("(?:qsTr|\\btr|QT_TRANSLATE_NOOP)\\((?:\"Model\", )?\"((?:[^\"\\\\]|\\\\.)+)\"");
        for (const auto &name : src.entryList({"*.cpp", "*.qml"})) {
            QFile file(src.filePath(name));
            QVERIFY(file.open(QIODevice::ReadOnly));
            for (auto it = call.globalMatch(QString::fromUtf8(file.readAll())); it.hasNext();)
                said << it.next().captured(1);
        }
        QVERIFY(said.contains("Argues with") && said.contains("WHAT IT ADDED"));
        const QDir catalogs(src.filePath("i18n"));
        QCOMPARE(catalogs.entryList({"*.json"}).size(), 50);
        for (const auto &name : catalogs.entryList({"*.json"})) {
            if (name == "en.json") continue;
            QFile file(catalogs.filePath(name));
            QVERIFY(file.open(QIODevice::ReadOnly));
            const QJsonObject strings = QJsonDocument::fromJson(file.readAll()).object();
            for (const auto &text : said)
                QVERIFY2(strings.contains(text), qPrintable(name + ": " + text));
        }
    }

    // The window itself, from either side: its words are on it, and QML has no complaint.
    void theWindowOpensInEveryDirection_data() {
        QTest::addColumn<QString>("language");
        for (const char *code : {"en", "de", "ar"}) QTest::newRow(code) << code;
    }
    void theWindowOpensInEveryDirection() {
        QFETCH(QString, language);
        QTemporaryDir dir;
        write(dir.path() + "/language", language.toUtf8());
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        const auto back = qScopeGuard([] {
            QGuiApplication::setLayoutDirection(Qt::LeftToRight);
            QLocale::setDefault(QLocale::c());
        });
        FakeNoeis noeis;
        noeis.signedIn = false;
        Library library(&noeis, dir.path(), "local");
        Reader reader(&noeis, &library);
        Theme theme(dir.path());
        Sky sky;
        Key key;
        QQmlApplicationEngine engine;
        QStringList complaints;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &all) { for (const auto &one : all) complaints << one.toString(); });
        const QList<QPair<QString, QObject *>> given{{"translator", &translator}, {"theme", &theme}, {"sky", &sky}, {"reader", &reader}, {"library", &library}, {"key", &key}};
        for (const auto &[name, object] : given) engine.rootContext()->setContextProperty(name, object);
        engine.rootContext()->setContextProperty("nearby", QVariantList());
        engine.rootContext()->setContextProperty("site", QString("https://www.noeis.io"));
        engine.load(QUrl("qrc:/Main.qml"));
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
        QVERIFY(window && QTest::qWaitForWindowExposed(window));
        const QRectF page(0, 0, window->width(), window->height());
        for (const QString &words : {QCoreApplication::translate("Welcome", "Keep what you read, and find it again from any app."), QStringLiteral("Library")}) {
            QList<QQuickItem *> items{window->contentItem()};
            for (int i = 0; i < items.size(); ++i) items += items[i]->childItems();
            const auto said = std::find_if(items.begin(), items.end(), [&](QQuickItem *item) { return item->property("text").toString() == words; });
            QVERIFY2(said != items.end() && (*said)->isVisible(), qPrintable(words));
            const QRectF where = (*said)->mapRectToScene((*said)->boundingRect());
            QVERIFY2(where.width() > 20 && page.contains(where), qPrintable(words));
        }
        QCOMPARE(complaints, QStringList());
    }

    // A book Noeis already holds is that piece: what you keep goes to it.
    void aReuploadedBookKeepsToTheCopyAlreadyThere() {
        QCOMPARE(Model::importedArticle({{"articleIds", QJsonArray{"new"}}, {"heldArticleIds", QJsonArray{"held"}}}), QString("new"));
        QCOMPARE(Model::importedArticle({{"articleIds", QJsonArray{}}, {"heldArticleIds", QJsonArray{"held"}}}), QString("held"));
        QVERIFY(Model::importedArticle({}).isEmpty());

        QTemporaryDir dir;
        write(dir.path() + "/book.md", "# A Made-Up Book\n\nThe one paragraph worth keeping.\n");
        FakeNoeis noeis;
        noeis.answers["POST /api/import/files"] = {200, {{"articleIds", QJsonArray{}}, {"heldArticleIds", QJsonArray{"b7"}}}};
        noeis.answers["POST /articles/b7/highlights"] = {200, {}};
        Library library(&noeis, dir.path() + "/data");
        Reader reader(&noeis, &library);
        reader.openFile(dir.path() + "/book.md");
        QCOMPARE(reader.line(), QString("Opening…"));             // read off the window's thread
        QVERIFY(reader.blocks().isEmpty());
        QTRY_COMPARE(reader.line(), QString("In your Library."));
        QTRY_COMPARE(reader.title(), QString("A Made-Up Book"));
        reader.keep();
        QTRY_COMPARE(library.waiting(), 0);
        QCOMPARE(noeis.count("POST", "/articles/b7/highlights"), 1);
    }

    // Ctrl+O asks the desktop's chooser; what it picks opens, and a chooser
    // that cannot open says so.
    void theChooserOpensWhatItPicks() {
        struct Picker : FilePicker {
            QUrl pick;
            void open() override { pick.isEmpty() ? emit failed("No chooser here.") : emit selected(pick); }
        } picker;
        QTemporaryDir dir;
        write(dir.path() + "/note.md", "# A Made-Up Note\n\nOnly paragraph.\n");
        FakeNoeis noeis;
        noeis.signedIn = false;
        Library library(&noeis, dir.path() + "/data");
        Reader reader(&noeis, &library, &picker);
        reader.choose();
        QCOMPARE(reader.line(), QString("No chooser here."));
        picker.pick = QUrl::fromLocalFile(dir.path() + "/note.md");
        reader.choose();
        QTRY_COMPARE(reader.title(), QString("A Made-Up Note"));
    }

    // A second launch hands its files to the window that is up, and finds
    // no window when none listens.
    void roomsUseOnlyTheNumberKeys() {
        for (int n = 0; n <= 9; ++n)
            QCOMPARE(Instance::roomRequest({QString::number(n)}), "room:" + QString::number(n));
        for (const auto &bad : {"", "-1", "10", "/work", "1\n2", "https://example.com"})
            QVERIFY(Instance::roomRequest({bad}).isEmpty());
        QVERIFY(Instance::roomRequest({"1", "2"}).isEmpty());
        QVERIFY(Instance::roomRequest({}).isEmpty());
    }

    void aSecondLaunchHandsOff() {
        QTemporaryDir dir;
        const QString name = dir.path() + "/nightstand.sock";
        QVERIFY(!Instance::handOff({"/books/a.md"}, name));
        Instance window(name);
        QVERIFY(window.listen());
        QSignalSpy asked(&window, &Instance::asked);
        QVERIFY(Instance::handOff({"/books/a.md", Instance::Piece + "a1/h1"}, name));
        QTRY_COMPARE(asked.size(), 1);
        QCOMPARE(asked[0][0].toStringList(), QStringList({"/books/a.md", "piece:a1/h1"}));
        QVERIFY(Instance::handOff({Instance::roomRequest({"9"})}, name));
        QTRY_COMPARE(asked.size(), 2);
        QCOMPARE(asked[1][0].toStringList(), QStringList({"room:9"}));
        QVERIFY(Instance::handOff({}, name));      // just come forward
        QTRY_COMPARE(asked.size(), 3);
        QVERIFY(asked[2][0].toStringList().isEmpty());
        QCOMPARE(QFile::permissions(name) & (QFile::ReadOther | QFile::WriteOther | QFile::ReadGroup | QFile::WriteGroup),
                 QFile::Permissions());
    }

    void aReplacementConnectionCannotReadOrFlushTheOldStore() {
        QTemporaryDir dir;
        const auto before = qgetenv("XDG_CONFIG_HOME");
        auto restore = qScopeGuard([&] {
            if (before.isNull()) qunsetenv("XDG_CONFIG_HOME");
            else qputenv("XDG_CONFIG_HOME", before);
        });
        qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
        QDir().mkpath(dir.path() + "/noeis");
        Noeis local;
        QCOMPARE(local.cacheScope(), QString("local"));
        write(Noeis::sessionPath(), R"({"token":"first"})");
        Noeis first;
        QVERIFY(first.connected());
        Library older(&first, dir.filePath(first.cacheScope()));
        older.cache("reading", {{"title", "Private"}});
        QCOMPARE(Noeis().cacheScope(), first.cacheScope());
        write(Noeis::sessionPath(), R"({"token":"second"})");
        Noeis second;
        QVERIFY(!first.current());
        QVERIFY(!first.connected());
        QVERIFY(first.cacheScope() != second.cacheScope());
        Library newer(&second, dir.filePath(second.cacheScope()));
        QVERIFY(newer.cached("reading").isEmpty());
        older.keep("a1", "a1", {{"text", "Keep here"}});
        QCOMPARE(older.waiting(), 1);
        QCOMPARE(newer.waiting(), 0);
        int status = 0;
        first.send("POST", "/unused", {}, [&](int s, const QJsonObject &) { status = s; });
        QCOMPARE(status, 401);
    }

    // With no account, what you keep is found by the same key, in the words it
    // stands in and where it stands, and goes to Noeis once there is one.
    void withoutAnAccountWhatYouKeepIsFound() {
        QTemporaryDir dir;
        write(dir.filePath("book.md"), "# A book of mine\n\nThe first paragraph sets the table.\n\nThe second asks for patience.\n");
        FakeNoeis noeis;
        noeis.signedIn = false;
        {
            Library library(&noeis, dir.path(), "local");
            Reader reader(&noeis, &library);
            reader.openFile(dir.filePath("book.md"));
            QTRY_COMPARE(reader.length(), 2);
            reader.step(1);
            reader.keep();
            reader.keep("Why it matters.");
            library.jot("Wait for the fat pitch, and swing.", "", "Letters");
            QCOMPARE(library.waiting(), 0);
            QCOMPARE(reader.line(), QString("Kept, with your note."));
            Recall recall(&noeis, &library);
            QVERIFY(recall.ready());
            recall.ask("Asking for some patience");                             // few passages, so no word is a common one
            QCOMPARE(recall.found().size(), 1);
            const auto found = recall.found()[0].toMap();
            QCOMPARE(found["note"].toString(), QString("Why it matters."));     // kept twice, it is one passage
            QCOMPARE(found["file"].toString(), dir.filePath("book.md"));
            QCOMPARE(Recall::quote(recall.found().value(0).toMap()), QString("“The second asks for patience.” — A book of mine"));
            QVERIFY(noeis.sent.isEmpty());
        }
        {
            Library library(&noeis, dir.path(), "local");
            Reader reader(&noeis, &library);
            reader.openFile(dir.filePath("book.md"));
            QTRY_COMPARE(reader.kept(), QVariantList{1});                       // still marked where it stands
            reader.shut();
            QVERIFY(reader.index() < 0 && !reader.length() && reader.kept().isEmpty());
        }
        noeis.signedIn = true;
        Library library(&noeis, dir.path(), "account");
        const auto share = [&] { return Transport::awaited([&](Transport::Done done) { library.share(done); }).first; };
        library.hold({QJsonObject{{"text", "A thought of mine about pitches."}}}, Library::Notes + "/vault");
        noeis.answers["POST /api/import/files"] = {503, {}};
        QCOMPARE(share(), 503);
        QCOMPARE(library.held().size(), 3);                                     // not there yet, so still here
        noeis.answers["POST /api/import/files"] = {200, {{"format", "readwise"}}};
        QCOMPARE(share(), 200);
        QCOMPARE(library.held().size(), 1);                                     // your notes stay
        const auto many = noeis.sent.size();
        QCOMPARE(share(), 200);
        QCOMPARE(noeis.sent.size(), many);
        // What was sent reads back as what was kept.
        write(dir.filePath("sent.csv"), noeis.uploaded);
        const auto back = Import::read(dir.filePath("sent.csv")).passages;
        QCOMPARE(back.size(), 2);
        QCOMPARE(back[0].toObject()["note"].toString(), QString("Why it matters."));
        QCOMPARE(back[1].toObject()["text"].toString(), QString("Wait for the fat pitch, and swing."));
    }

    void whatYouKeptElsewhereComesIn() {
        QTemporaryDir dir;
        const auto path = [&](const char *name) { return dir.filePath(name); };
        write(path("My Clippings.txt"), "\xEF\xBB\xBFOrigin (Darwin, Charles)\r\n- Your Highlight on page 12 | Location 170-172 | Added on Sunday, March 3, 2019 10:01:02 PM\r\n\r\nThere is grandeur in this view of life.\r\n==========\r\n"
            "Origin (Darwin, Charles)\r\n- Your Note on page 12 | Location 172 | Added on Sunday, March 3, 2019 10:02:00 PM\r\n\r\nThe last line, read first.\r\n==========\r\n"
            "Origin (Darwin, Charles)\r\n- Your Highlight on page 40 | Location 610-611 | Added on Monday, March 4, 2019 8:00:00 AM\r\n\r\nNatural selection acts\r\n==========\r\n"
            "Origin (Darwin, Charles)\r\n- Your Highlight on page 40 | Location 610-613 | Added on Monday, March 4, 2019 8:00:30 AM\r\n\r\nNatural selection acts only by preservation.\r\n==========\r\n"
            "Origin (Darwin, Charles)\r\n- Your Bookmark on page 50 | Location 700 | Added on Monday, March 4, 2019 9:00:00 AM\r\n\r\n\r\n==========\r\n"
            "Meditations (Marcus Aurelius)\r\n- Highlight Loc. 1702-05 | Added on Tuesday, January 7, 2014, 07:15 AM\r\n\r\nThe impediment to action advances action.\r\n==========\r\n");
        auto read = Import::read(path("My Clippings.txt"));
        QCOMPARE(read.passages.size(), 3);
        const auto first = read.passages[0].toObject();
        QCOMPARE(first["articleTitle"].toString(), QString("Origin"));
        QCOMPARE(first["author"].toString(), QString("Darwin, Charles"));
        QCOMPARE(first["note"].toString(), QString("The last line, read first."));
        QVERIFY(first["createdAt"].toString().startsWith("2019-03-0"));
        QCOMPARE(read.passages[1].toObject()["text"].toString(), QString("Natural selection acts only by preservation."));
        QVERIFY(read.passages[2].toObject()["createdAt"].toString().startsWith("2014-01-0"));

        write(path("readwise-data.csv"), "Highlight,Book Title,Book Author,Note,Highlighted at\n\"He said \"\"wait\"\", twice,\nand waited.\",Letters,Buffett,Mine.,2020-01-01 10:00:00+00:00\n\n");
        read = Import::read(path("readwise-data.csv"));
        QCOMPARE(read.passages.size(), 1);
        QCOMPARE(read.passages[0].toObject()["text"].toString(), QString("He said \"wait\", twice, and waited."));
        QCOMPARE(read.passages[0].toObject()["createdAt"].toString(), QString("2020-01-01T10:00:00Z"));

        QDir(dir.path()).mkpath("vault/.obsidian");
        write(path("vault/.obsidian/hidden.md"), "This is hidden and nobody asked for it to be read at all.");
        write(path("vault/Slow.md"), "---\ntags: [x]\n---\n# Slow\n\nSlow reading is **not** a speed, it is a way of [[Walden|staying]].\n\n- Short\n- A [good essay](https://e.com) on attention and what it costs you\n");
        read = Import::read(path("vault"));
        QCOMPARE(read.passages.size(), 2);
        QCOMPARE(read.passages[0].toObject()["text"].toString(), QString("Slow reading is not a speed, it is a way of staying."));
        QCOMPARE(read.passages[1].toObject()["text"].toString(), QString("A good essay on attention and what it costs you"));

        FakeNoeis noeis;
        noeis.signedIn = false;
        Library library(&noeis, dir.path());
        QCOMPARE(library.hold(read.passages, read.source), 2);
        read.passages.removeAt(0);
        library.hold(read.passages, read.source);
        QCOMPARE(library.held().size(), 1);                                    // the folder as it now stands
        QVERIFY(!Import::readable(path("vault/Slow.md")));                     // which is a document, to be opened
        QString out, err;
        QTextStream o(&out), e(&err);
        QCOMPARE(Cli::run({"nightstand", "import", path("My Clippings.txt")}, noeis, library, o, e), 0);
        QCOMPARE(Cli::run({"nightstand", "import", path("My Clippings.txt")}, noeis, library, o, e), 0);
        QCOMPARE(library.held().size(), 4);                                    // and none of it twice
        QCOMPARE(Cli::run({"nightstand", "import", path("nowhere.csv")}, noeis, library, o, e), 1);
    }

    void theKeyIsSetOnceAndOnlyWhenFree() {
        QTemporaryDir dir;
        const auto before = qgetenv("XDG_CONFIG_HOME");
        auto restore = qScopeGuard([&] { before.isNull() ? qunsetenv("XDG_CONFIG_HOME") : qputenv("XDG_CONFIG_HOME", before); });
        qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
        const auto path = qgetenv("PATH");
        qputenv("PATH", "");                                                   // no hyprctl: this desktop is left alone
        auto back = qScopeGuard([&] { qputenv("PATH", path); });
        QDir().mkpath(dir.filePath("hypr"));
        Key key;
        QVERIFY(!key.free());                                                  // no bindings of Omarchy's to add to
        write(Key::path(), "o.bind(\"SUPER + ALT + M\", \"Music\", \"cliamp\")\n");
        QVERIFY(!key.free());
        write(Key::path(), "-- Yours");
        key.bind();
        key.bind();
        QVERIFY(key.set() && !key.free());
        QFile file(Key::path());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("-- Yours\no.bind(\"SUPER + ALT + M\", \"What you keep\", \"nightstand recall\")\n"));
    }

    void withoutAConnectionNothingIsAsked() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        noeis.signedIn = false;
        Library library(&noeis, dir.path());
        Reader reader(&noeis, &library);
        library.cache("reading", {{"items", QJsonArray{QJsonObject{{"_id", "old"}, {"title", "Old"}}}}});
        reader.start();
        reader.openPiece("old");
        QVERIFY(reader.rows().isEmpty());
        QVERIFY(noeis.sent.isEmpty());
    }

    void theWallIsKeptAndHungAgainWithoutTheNetwork() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        noeis.answers["GET /api/ui-settings"] = {200, {{"theme", "omarchy"}, {"backdrop", "desktop"}}};
        {
            Library library(&noeis, dir.path());
            Reader reader(&noeis, &library);
            reader.readWall();
            QTRY_COMPARE(reader.wall(), QString("desktop"));
        }
        noeis.online = false;
        Library library(&noeis, dir.path());
        Reader reader(&noeis, &library);
        reader.readWall();
        QCOMPARE(reader.wall(), QString("desktop"));
    }

    // ---- The commands.
    void commandsAnswerInJson() {
        QTemporaryDir dir;
        FakeNoeis noeis;
        noeis.answers["GET /api/library/reading/desktop"] = {200, {{"items", QJsonArray{
            QJsonObject{{"_id", "a1"}, {"title", "On Patience"}, {"minutes", 6}}}}}};
        noeis.answers["POST /articles/a1/highlights"] = {200, {}};
        Library library(&noeis, dir.path());
        auto run = [&](const QStringList &args, QString &out, QString &err) {
            QTextStream o(&out), e(&err);
            return Cli::run(QStringList{"nightstand"} + args, noeis, library, o, e);
        };
        QString out, err;
        QCOMPARE(run({"next", "--json"}, out, err), 0);
        QCOMPARE(QJsonDocument::fromJson(out.toUtf8()).object()["id"].toString(), QString("a1"));
        out.clear();
        QCOMPARE(run({"keep", "a1", "--text", "Worth keeping.", "--json"}, out, err), 0);
        QCOMPARE(out.trimmed(), QString(R"({"status":"kept"})"));
        out.clear();
        noeis.online = false;
        QCOMPARE(run({"keep", "a1", "--text", "Worth keeping, later.", "--json"}, out, err), 0);
        QCOMPARE(out.trimmed(), QString(R"({"status":"queued"})"));
        QCOMPARE(run({"keep", "a1", "--text", "x"}, out, err), 1);
        QCOMPARE(run({"recall", "--json", "patience"}, out, err), 1);         // no copy, and no way to make one
        noeis.online = true;
        noeis.answers["GET /api/highlights/all"] = {200, {{"items", QJsonArray{QJsonObject{{"_id", "h1"}, {"articleId", "a1"}, {"text", "Patience pays."}}}}}};
        out.clear();
        QCOMPARE(run({"recall", "--json", "on", "patience"}, out, err), 0);
        QVERIFY(out.contains("Patience pays.") && out.contains("articleId=a1&highlightId=h1"));
        QVERIFY(Cli::handles({"recall", "--json", "x"}) && !Cli::handles({"recall", "x"}));
        noeis.signedIn = false;
        QCOMPARE(run({"next"}, out, err), 1);
        QVERIFY(err.contains("Connect"));
        QVERIFY(Cli::handles({"--version"}) && Cli::handles({"--nonsense"}));  // never taken for a file to open
        QCOMPARE(run({"--version"}, out, err), 0);
        QCOMPARE(run({"--help"}, out, err), 0);
        QVERIFY(out.contains("Usage: nightstand"));
        QCOMPARE(run({"--nonsense"}, out, err), 1);
    }

    void theSkillInstalls() {
        QTemporaryDir home;
        const QByteArray was = qgetenv("HOME");
        qputenv("HOME", home.path().toUtf8());
        FakeNoeis noeis;
        Library library(&noeis, home.path() + "/data");
        QString out, err;
        QTextStream o(&out), e(&err);
        QCOMPARE(Cli::run({"nightstand", "skill", "install"}, noeis, library, o, e), 0);
        qputenv("HOME", was);
        QFile skill(home.path() + "/.claude/skills/nightstand/SKILL.md");
        QVERIFY(skill.open(QIODevice::ReadOnly) && skill.readAll().startsWith("---\nname: nightstand"));
    }

private:
    static void write(const QString &path, const QByteArray &contents) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(NightstandTests)
#include "nightstand_tests.moc"
