#include "reader.h"
#include "document.h"
#include "import.h"

#include <QFutureWatcher>
#include <QtConcurrent>
#include <QFileInfo>
#include <QJsonArray>
#include <QTextBoundaryFinder>
#include <QUrlQuery>
#include <algorithm>

constexpr int ViewsSecs = 60 * 60;
// Two words of five letters or more in common is a passage touching a view.
constexpr int TellingChars = 5;
constexpr int TouchingWords = 2;

Reader::Reader(Transport *transport, Library *library, FilePicker *picker, QObject *parent)
    : QObject(parent), m_transport(transport), m_library(library), m_picker(picker) {
    if (m_picker) {
        connect(m_picker, &FilePicker::selected, this, [this](const QUrl &url) { openFile(url.toLocalFile()); });
        connect(m_picker, &FilePicker::failed, this, &Reader::setLine);
    }
    // A place is written a moment after you settle on a paragraph, not on every step.
    m_stopping.setSingleShot(true);
    m_stopping.setInterval(1500);
    connect(&m_stopping, &QTimer::timeout, this, &Reader::stopHere);
    connect(m_library, &Library::stuck, this, [this](int status, const QJsonObject &reply) {
        setLine(status ? Model::problem(status, reply) : tr("Kept here. It goes to Noeis once Noeis can be reached."));
    });
}

QVariantList Reader::rows() const {
    QVariantList list;
    for (const auto &entry : entries())
        list.append(entry.row.toMap());
    return list;
}

// A page is numbered at the paragraph it begins with.
QVariantList Reader::blocks() const {
    QVariantList list;
    int page = 0;
    for (const auto &block : m_piece.blocks) {
        list.append(QVariantMap{{"kind", block.kind}, {"image", block.image}, {"shape", block.shape}, {"page", block.page == page ? 0 : block.page}});
        page = block.page;
    }
    return list;
}

// Every paragraph that holds a passage you keep, here or anywhere else.
QVariantList Reader::kept() const {
    QVariantList at;
    for (int i = 0; i < m_piece.blocks.size(); ++i)
        if (m_kept.contains(i) || m_local.contains(i)) at.append(i);
    return at;
}

QString Reader::html(int block) const {
    return block < 0 || block >= length() ? QString() : Model::marked(m_piece.blocks[block], m_kept.value(block) + m_local.value(block));
}

double Reader::through(int block, double part) const {
    if (block < 0 || block >= length() || m_text.text.isEmpty()) return 0;
    return (m_text.starts[block] + part * m_piece.blocks[block].text.size()) / m_text.text.size();
}

int Reader::blockAt(double through) const {
    return qMax(0, m_text.paragraph(qsizetype(through * m_text.text.size())));
}

const Reader::Entry *Reader::current() const {
    if (m_index < 0) return nullptr;
    if (m_index < m_opened.size()) return &m_opened[m_index];
    const qsizetype at = m_index - m_opened.size();
    return at < m_reading.size() ? &m_reading[at] : nullptr;
}

int Reader::find(const QString &key) const {
    const auto all = entries();
    for (int i = 0; i < all.size(); ++i)
        if (all[i].key == key)
            return i;
    return -1;
}

void Reader::setLine(const QString &line) {
    if (line == m_line) return;
    m_line = line;
    emit lineChanged();
}

void Reader::setNoting(bool value) {
    if (m_noting == value) return;
    // Pin the paragraph while writing, including against late resume replies.
    if (value) m_moved = true;
    m_noting = value;
    emit notingChanged();
}

void Reader::setCursor(int cursor) {
    cursor = qBound(0, cursor, qMax(0, int(m_piece.blocks.size() + m_added.size()) - 1));
    if (cursor == m_cursor) return;
    m_cursor = cursor;
    emit cursorChanged();
    pick(0, 0);
    askView(-1);
}

void Reader::pick(int from, int to) {
    const Model::Span picked{from, to};
    if (picked == m_picked) return;
    m_picked = picked;
    emit pickedChanged();
}

// Each sentence of the paragraph in turn, then the first again.
void Reader::pickSentence() {
    if (m_noting || m_cursor >= m_piece.blocks.size()) return;
    const QString &text = m_piece.blocks[m_cursor].text;
    if (text.isEmpty()) return;
    QTextBoundaryFinder sentence(QTextBoundaryFinder::Sentence, text);
    int from = m_picked.to;
    while (from < text.size() && text[from].isSpace()) ++from;
    if (from >= text.size()) from = 0;
    sentence.setPosition(from);
    int to = int(sentence.toNextBoundary());
    if (to < 0) to = int(text.size());
    while (to > from && text[to - 1].isSpace()) --to;
    pick(from, to);
}

QString Reader::seek(const QString &words, int by) {
    if (words.trimmed().isEmpty() || m_noting) {
        pick(0, 0);
        return {};
    }
    struct Place { int block, at; };
    QList<Place> places;
    for (int i = 0; i < m_piece.blocks.size(); ++i)
        for (qsizetype at = -1; (at = m_piece.blocks[i].text.indexOf(words, at + 1, Qt::CaseInsensitive)) >= 0;)
            places.append({i, int(at)});
    const int many = int(places.size());
    if (!many) {
        pick(0, 0);
        return QStringLiteral("0");
    }
    // The first at or after where you are, then on from the one you are at.
    int now = int(std::partition_point(places.cbegin(), places.cend(), [this](const Place &place) {
        return place.block < m_cursor || (place.block == m_cursor && place.at < m_picked.from);
    }) - places.cbegin());
    const bool here = now < many && places[now].block == m_cursor && places[now].at == m_picked.from && m_picked.to;
    now = (now + (by > 0 && !here ? 0 : by) + many) % many;
    moveTo(places[now].block);
    pick(places[now].at, places[now].at + int(words.size()));
    return QStringLiteral("%1 / %2").arg(now + 1).arg(many);
}

void Reader::readingFrom(const QJsonObject &reply) {
    const QString shown = m_shown;
    const auto rows = Model::readingRows(reply);
    // A direct open can arrive before the list. Restore that article to its ordered slot.
    QSet<QString> queued;
    for (const auto &row : rows) queued.insert(row.id);
    if (const Entry *open = current(); open && open->key == shown && !queued.contains(shown)
        && m_index >= m_opened.size() && !open->article.isEmpty())
        m_opened.prepend(*open);
    m_opened.removeIf([&](const Entry &entry) { return queued.contains(entry.key); });
    m_reading.clear();
    for (const auto &row : rows)
        m_reading.append({row.id, row.webPath.isEmpty() ? row.id : QString(), {}, row});
    emit rowsChanged();
    // A reload keeps the piece open where it now stands.
    const int at = find(shown);
    if (at < 0 && !m_reading.isEmpty()) {
        m_index = 0;
        load();
    } else if (at >= 0 && at != m_index) {
        m_index = at;
        emit pieceChanged();
    }
}

void Reader::start() {
    readWall();
    if (!m_transport->connected()) return;
    m_library->share();
    readingFrom(m_library->cached("reading"));
    refreshReading();
}

void Reader::refreshReading() {
    if (!m_transport->connected()) return;
    m_library->flush();
    const int seq = ++m_readingSeq;
    m_transport->send("GET", Model::ReadingPath, {}, [this, seq](int status, const QJsonObject &reply) {
        if (seq != m_readingSeq) return;
        if (status != 200) {
            if (m_reading.isEmpty()) setLine(Model::problem(status, reply));
            return;
        }
        m_library->cache("reading", reply);
        if (m_noting) return;
        readingFrom(reply);
        if (m_reading.isEmpty() && m_opened.isEmpty())
            setLine(tr("Your reading list is empty. Choose an article in your Inbox."));
        prefetch(0, seq);
    });
}

void Reader::readWall() {
    setWall(m_library->cached("ui-settings"));
    if (!m_transport->connected()) return;
    m_transport->send("GET", "/api/ui-settings", {}, [this](int status, const QJsonObject &reply) {
        if (status != 200) return;
        m_library->cache("ui-settings", reply);
        setWall(reply);
    });
}

void Reader::setWall(const QJsonObject &settings) {
    const QString wall = settings.value("backdrop").toString();
    if (wall == m_wall) return;
    m_wall = wall;
    emit wallChanged();
}

// Each piece in Reading is fetched once in the background, so tonight
// it opens without the network.
void Reader::prefetch(int from, int seq) {
    for (int i = from; i < m_reading.size(); ++i) {
        const QString id = m_reading[i].article;
        if (id.isEmpty() || id == m_shown || !m_library->cached("article:" + id).isEmpty())
            continue;
        return m_transport->send("GET", "/articles/" + QUrl::toPercentEncoding(id), {}, [this, id, i, seq](int status, const QJsonObject &reply) {
            if (seq != m_readingSeq || status != 200) return;
            m_library->cache("article:" + id, reply);
            prefetch(i + 1, seq);
        });
    }
}

void Reader::openFile(const QString &path) {
    if (m_noting) return;
    if (Import::readable(path)) return bringIn(path);
    if (!Document::readable(path))
        return setLine(tr("Noeis opens EPUB, PDF and Markdown files."));
    const QString sha = Document::sha256(path);
    const QString key = "file:" + sha;
    if (find(key) < 0) {
        stopHere();
        m_opened.prepend({key, m_library->articleForFile(sha), path, {key, QFileInfo(path).completeBaseName(), tr("On this desktop"), 0, {}}});
        emit rowsChanged();
    }
    select(find(key));
    if (current()->article.isEmpty())
        upload(sha, path);
}

// A folder of notes takes a while to read.
void Reader::bringIn(const QString &path) {
    setLine(tr("Opening…"));
    auto *reading = new QFutureWatcher<Import::Read>(this);
    connect(reading, &QFutureWatcherBase::finished, this, [this, reading] {
        reading->deleteLater();
        const auto read = reading->result();
        const int many = m_library->hold(read.passages, read.source);
        setLine(read.passages.isEmpty() ? tr("Nothing to keep was found there.") : tr("Brought in: %1").arg(QLocale().toString(many)));
        m_library->share();
    });
    reading->setFuture(QtConcurrent::run(Import::read, path));
}

void Reader::borrow(bool lent) {
    m_library->hold(lent ? Import::read(Import::Shelf).passages : QJsonArray(), Library::Lent);
    emit borrowedChanged();
}

void Reader::shut() {
    stopHere();
    m_index = -1;
    ++m_seq;
    m_shown.clear();
    m_marks = {};
    m_local.clear();
    m_place = {};
    setAdded({});
    show({});
    setLine({});
}

bool Reader::openPiece(const QString &article, const QString &passage) {
    if (m_noting || !m_transport->connected()) return false;
    if (find(article) < 0) {
        stopHere();
        m_opened.prepend({article, article, {}, {article, tr("Opening…"), {}, 0, {}}});
        emit rowsChanged();
    }
    select(find(article), passage);
    return true;
}

void Reader::choose() {
    if (m_picker) m_picker->open();
}

void Reader::upload(const QString &sha, const QString &file) {
    if (!m_transport->connected()) return;
    m_transport->upload(file, [this, sha](int status, const QJsonObject &reply) {
        const QString article = Model::importedArticle(reply);
        if (status != 200 || article.isEmpty())
            return setLine(status != 200 ? Model::problem(status, reply)
                                         : tr("Noeis did not take this file in. What you keep from it stays here."));
        m_library->fileIsArticle(sha, article);
        if (const int at = find("file:" + sha); at >= 0)
            m_opened[at].article = article;
        setLine(tr("In your Library."));
        if (m_shown == "file:" + sha && !m_piece.blocks.isEmpty()) {
            resume(m_seq, article);
            ask(m_seq, article);
        }
    });
}

void Reader::select(int index, const QString &passage) {
    if (m_noting || index < 0 || index >= m_opened.size() + m_reading.size()) return;
    stopHere();
    const auto &row = index < m_opened.size() ? m_opened[index].row : m_reading[index - m_opened.size()].row;
    if (!row.webPath.isEmpty()) return emit visit(row.webPath);
    m_index = index;
    m_passage = passage;
    load();
}

void Reader::open(int index) {
    const Entry entry = entries().value(index);
    if (entry.file.isEmpty() && !entry.article.isEmpty()) emit visit(Model::articlePath(entry.article));
    else select(index);
}

void Reader::load() {
    const Entry *entry = current();
    if (!entry) return;
    const int seq = ++m_seq;
    m_shown = entry->key;
    askView(-1);
    readViews();
    m_piece = {};
    m_marks = {};
    m_kept.clear();
    m_local.clear();
    m_place = {};
    m_moved = m_dirty = false;
    setAdded({});
    m_cursor = 0;
    pick(0, 0);
    setLine({});
    if (!entry->row.webPath.isEmpty()) {
        show({entry->row.title, entry->row.detail, {}});
        return setLine("O  ·  " + tr("Open it on noeis.io"));
    }
    // A book is read off the window's thread: a long PDF takes a while.
    if (!entry->file.isEmpty()) {
        m_marks = m_library->held(entry->key);
        emit pieceChanged();
        setLine(tr("Opening…"));
        auto *reading = new QFutureWatcher<Document::Read>(this);
        connect(reading, &QFutureWatcherBase::finished, this, [this, reading, seq] {
            reading->deleteLater();
            if (seq != m_seq) return;
            const auto read = reading->result();
            show(read.piece);
            if (!read.problem.isEmpty()) setLine(read.problem);
            else if (m_line == tr("Opening…")) setLine({});
            if (const Entry *entry = current(); entry && !entry->article.isEmpty()) {
                resume(seq, entry->article);
                ask(seq, entry->article);
            }
        });
        reading->setFuture(QtConcurrent::run(Document::read, entry->file));
        return;
    }
    const QString id = entry->article;
    const QJsonObject copy = m_library->cached("article:" + id);
    m_marks = copy.value("highlights").toArray(); // Older desktop copies embedded the marks.
    if (!copy.isEmpty()) {
        show(Model::pieceFrom(copy));
    } else {
        emit pieceChanged();
        setLine(tr("Opening…"));
    }
    m_transport->send("GET", "/articles/" + QUrl::toPercentEncoding(id), {}, [this, seq, id, copy](int status, const QJsonObject &reply) {
        if (seq != m_seq) return;
        if (status != 200)
            return setLine(copy.isEmpty() ? Model::problem(status, reply) : status ? Model::problem(status, reply)
                                          : tr("Offline: the copy kept on this desktop."));
        // The copy shown is still the piece.
        if (reply == copy) return;
        m_library->cache("article:" + id, reply);
        // A refreshed body is for next time once the reader has started.
        if (m_moved || !m_local.isEmpty()) return;
        if (m_marks.isEmpty() && reply.contains("highlights")) m_marks = reply.value("highlights").toArray();
        show(Model::pieceFrom(reply));
        setLine({});
    });
    resume(seq, id);
    ask(seq, id);
}

void Reader::show(const Model::Piece &piece) {
    m_piece = piece;
    m_text = Model::Snapshot(piece.blocks);
    m_words = int(m_text.text.count(' ')) + !m_text.text.isEmpty();
    // A piece opened by its id alone is named once it is read.
    for (auto &entry : m_opened)
        if (entry.key == m_shown && entry.file.isEmpty()) {
            entry.row.title = piece.title;
            entry.row.detail = piece.byline;
            emit rowsChanged();
        }
    m_cursor = 0;
    emit pieceChanged();
    emit cursorChanged();
    setCursor(m_place.isEmpty() ? m_library->place(m_shown) : Model::cursorFor(m_piece.blocks, m_place));
    applyMarks();
}

// Body and marks may arrive in either order. A named passage outranks a
// saved place, and neither may take the reader back after a manual step.
void Reader::applyMarks() {
    m_kept.clear();
    if (!m_piece.blocks.isEmpty()) {
        for (const auto &value : m_marks) {
            const auto mark = value.toObject();
            auto anchor = mark.value("anchor").toObject();
            if (anchor.value("text").toString().isEmpty()) anchor["text"] = mark.value("text");
            const auto spans = m_text.spans(anchor);
            if (spans.isEmpty()) continue;
            for (auto span = spans.cbegin(); span != spans.cend(); ++span) m_kept[span.key()].append(span.value());
            if (!m_moved && !m_passage.isEmpty() && mark.value("_id").toString() == m_passage)
                setCursor(spans.firstKey());
        }
    }
    emit keptChanged();
}

void Reader::resume(int seq, const QString &article) {
    const auto key = "highlights:" + article;
    const auto cached = m_library->cached(key);
    if (cached.value("items").isArray()) {
        m_marks = cached.value("items").toArray();
        applyMarks();
    }
    if (!m_transport->connected()) return;
    const QString path = "/api/articles/" + QUrl::toPercentEncoding(article);
    m_transport->send("GET", path + "/highlights", {}, [this, seq, key](int status, const QJsonObject &reply) {
        if (seq != m_seq || status != 200 || !reply.value("items").isArray()) return;
        m_library->cache(key, reply);
        m_marks = reply.value("items").toArray();
        applyMarks();
    });
    if (!m_passage.isEmpty()) return;
    m_transport->send("GET", path + "/reading-state", {}, [this, seq](int status, const QJsonObject &reply) {
        if (seq != m_seq || status != 200 || m_moved || !m_local.isEmpty()) return;
        m_place = reply.value("readingState").toObject();
        if (!m_place.isEmpty() && !m_piece.blocks.isEmpty())
            setCursor(Model::cursorFor(m_piece.blocks, m_place));
    });
}

// What the piece added, from the copy kept here at once, then from Noeis.
void Reader::ask(int seq, const QString &article) {
    setAdded(m_library->cached("added:" + article).value("added").toArray());
    if (!m_transport->connected()) return;
    m_transport->send("GET", "/api/added/" + QUrl::toPercentEncoding(article), {}, [this, seq, article](int status, const QJsonObject &reply) {
        if (status != 200) return;
        m_library->cache("added:" + article, reply);
        if (seq == m_seq) setAdded(reply.value("added").toArray());
    });
}

void Reader::setAdded(const QJsonArray &added) {
    if (added == m_added) return;
    m_added = added;
    emit addedChanged();
    setCursor(m_cursor);
}

// The connection you are on, or -1 among the paragraphs.
int Reader::connection() const {
    const int at = m_cursor - int(m_piece.blocks.size());
    return at >= 0 && at < m_added.size() ? at : -1;
}

void Reader::ink() {
    const int at = connection();
    if (at < 0 || m_added[at].toObject().value("inked").toVariant().toBool()) return;
    QJsonObject inked = m_added[at].toObject();
    const QString article = current()->article;
    m_library->ink(article, inked);
    inked["inked"] = true;
    QJsonArray added = m_added;
    added[at] = inked;
    m_library->cache("added:" + article, {{"added", added}});
    setAdded(added);
}

void Reader::strike() {
    const int at = connection();
    if (at < 0 || m_added[at].toObject().value("inked").toVariant().toBool()) return;
    const QString article = current()->article;
    m_library->strike(article, m_added[at].toObject());
    QJsonArray added = m_added;
    added.removeAt(at);
    m_library->cache("added:" + article, {{"added", added}});
    setAdded(added);
}

// The views you hold, from the copy kept here, then from Noeis when it is old.
void Reader::readViews() {
    m_views = m_library->cached("views").value("view").toArray();
    if (!m_transport->connected() || m_library->age("views") < ViewsSecs) return;
    m_transport->send("GET", "/api/brief", {}, [this](int status, const QJsonObject &reply) {
        if (status != 200) return;
        m_library->cache("views", {{"view", reply.value("view")}});
        if (m_asking < 0) m_views = reply.value("view").toArray();
    });
}

void Reader::askView(int view) {
    if (view == m_asking) return;
    m_asking = view;
    emit viewChanged();
}

void Reader::nextView() {
    if (!m_views.isEmpty() && !current()->article.isEmpty() && m_local.contains(m_cursor)) askView((m_asking + 1) % int(m_views.size()));
}

// Kept as the connection it is, from the piece to the view.
void Reader::bear(bool supports) {
    if (m_asking < 0) return;
    m_library->ink(current()->article, {{"key", "wiki_page:" + m_views[m_asking].toObject().value("id").toString()}, {"kind", supports ? "answers" : "argues"}});
    askView(-1);
}

QJsonObject Reader::desk() const { return m_library->cached("desk"); }

// A question's page is named by its question, a note's by its title.
void Reader::setDesk(const QString &path, const QString &beside, bool laid) {
    QJsonObject desk = this->desk();
    const bool same = desk.value("path") == path;
    desk = {{"path", path}, {"beside", beside}, {"laid", laid}, {"asks", same ? desk.value("asks") : QJsonValue("")}};
    m_library->cache("desk", desk);
    if (!laid || !desk.value("asks").toString().isEmpty()) return;
    const QUrlQuery named(QUrl(path).query());
    const QString question = named.queryItemValue("questionId"), note = named.queryItemValue("entryId");
    if (question.isEmpty() && note.isEmpty()) return;
    m_transport->send("GET", question.isEmpty() ? "/api/notebook/" + note : "/api/questions/" + question, {}, [this, path](int status, const QJsonObject &reply) {
        QJsonObject now = this->desk();
        if (status != 200 || now.value("path") != path) return;
        now["asks"] = reply.contains("text") ? reply.value("text") : reply.value("title");
        m_library->cache("desk", now);
    });
}

bool Reader::next() {
    if (m_reading.isEmpty()) return false;
    open(int(m_opened.size()));
    return true;
}

void Reader::step(int by) { moveTo(m_cursor + by); }

void Reader::moveTo(int cursor) {
    if (m_noting || m_piece.blocks.isEmpty()) return;
    const int before = m_cursor;
    setCursor(cursor);
    if (m_cursor == before) return;
    m_moved = m_dirty = true;
    m_stopping.start();
}

void Reader::turn(int by) { select(qBound(0, m_index + by, int(entries().size()) - 1)); }

void Reader::stopHere() {
    m_stopping.stop();
    const Entry *entry = current();
    if (!m_dirty || !entry || m_piece.blocks.isEmpty() || entry->key != m_shown) return;
    m_dirty = false;
    const int at = qMin(m_cursor, int(m_piece.blocks.size()) - 1);
    m_library->stop(entry->key, entry->article, Model::placeAt(m_piece.blocks, at), at);
}

void Reader::keep(const QString &note) {
    const Entry *entry = current();
    if (!entry || m_cursor >= m_piece.blocks.size()) return;
    const Model::Block &block = m_piece.blocks[m_cursor];
    const QString text = m_picked.of(block.text);
    if (text.size() < Model::PassageChars) return;
    QJsonObject passage{{"text", text}};
    if (const QString thought = note.trimmed(); !thought.isEmpty()) passage["note"] = thought.left(Model::BlockChars);
    if (block.page) passage["page"] = block.page;
    passage["anchor"] = Model::placeAt(m_piece.blocks, m_cursor, m_picked).value("anchor");
    m_local[m_cursor].append(m_picked.to ? m_picked : Model::Span{0, int(block.text.size())});
    pick(0, 0);
    emit keptChanged();
    setLine(note.trimmed().isEmpty() ? tr("Kept.") : tr("Kept, with your note."));
    if (m_library->alone()) passage["file"] = entry->file;
    m_library->keep(entry->key, entry->article, passage, m_piece.title);

    // Asked only when the passage seems to touch a view; `nextView` asks anyway.
    askView(-1);
    const QStringList said = Model::stems(text);
    const auto shares = [&](const QJsonValue &view) {
        const auto stems = Model::stems(view.toObject().value("held").toString());
        return std::count_if(stems.cbegin(), stems.cend(), [&](const auto &stem) { return stem.size() >= TellingChars && said.contains(stem); });
    };
    QList<QJsonValue> views(m_views.cbegin(), m_views.cend());
    std::stable_sort(views.begin(), views.end(), [&](const auto &a, const auto &b) { return shares(a) > shares(b); });
    m_views = {};
    for (const auto &view : std::as_const(views)) m_views.append(view);
    if (!m_views.isEmpty() && shares(m_views[0]) >= TouchingWords) nextView();
}

QString Reader::path() const {
    const Entry *entry = current();
    return connection() >= 0 ? Model::connectionPath(m_added[connection()].toObject())
         : entry && !entry->row.webPath.isEmpty() ? entry->row.webPath
         : entry && !entry->article.isEmpty() ? Model::articlePath(entry->article) : QString();
}
