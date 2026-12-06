#include "reader.h"
#include "document.h"

#include <QFutureWatcher>
#include <QtConcurrent>
#include <QFileInfo>
#include <QJsonArray>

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

QVariantList Reader::blocks() const {
    QVariantList list;
    for (const auto &block : m_piece.blocks)
        list.append(QVariantMap{{"kind", block.kind}, {"text", block.text}, {"page", block.page}});
    return list;
}

// Every paragraph that holds a passage you keep, here or anywhere else.
QVariantList Reader::kept() const {
    QVariantList list;
    for (int i = 0; i < m_piece.blocks.size(); ++i)
        for (const auto &passage : m_passages)
            if (m_piece.blocks[i].text.contains(passage.left(60))) {
                list.append(i);
                break;
            }
    return list;
}

const Reader::Entry *Reader::current() const {
    if (m_index < 0) return nullptr;
    if (m_index < m_opened.size()) return &m_opened[m_index];
    const qsizetype at = m_index - m_opened.size();
    return at < m_nightstand.size() ? &m_nightstand[at] : nullptr;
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

void Reader::setCursor(int cursor) {
    cursor = qBound(0, cursor, qMax(0, int(m_piece.blocks.size() + m_added.size()) - 1));
    if (cursor == m_cursor) return;
    m_cursor = cursor;
    emit cursorChanged();
}

void Reader::nightstandFrom(const QJsonObject &reply) {
    const QString shown = m_shown;
    m_nightstand.clear();
    for (const auto &row : Model::nightstandRows(reply))
        if (find(row.id) < 0)
            m_nightstand.append({row.id, row.id, {}, row});
    emit rowsChanged();
    // A reload keeps the piece open where it now stands.
    if (const int at = find(shown); at >= 0 && at != m_index) {
        m_index = at;
        emit pieceChanged();
    } else if (shown.isEmpty() && current()) {
        load();
    }
}

void Reader::start() {
    readWall();
    nightstandFrom(m_library->cached("nightstand"));
    if (!m_transport->connected())
        return setLine(m_opened.isEmpty() ? tr("Connect from the Noeis mark on the bar first.") : QString());
    m_library->flush();
    m_transport->send("GET", "/api/library/collection?scope=later&limit=40", {}, [this](int status, const QJsonObject &reply) {
        if (status != 200) {
            if (m_nightstand.isEmpty()) setLine(Model::problem(status, reply));
            return;
        }
        m_library->cache("nightstand", reply);
        nightstandFrom(reply);
        if (m_nightstand.isEmpty() && m_opened.isEmpty())
            setLine(tr("Your nightstand is empty. A link saved from the Noeis panel waits here."));
        prefetch(0);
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

// Each piece on the nightstand is fetched once in the background, so tonight
// it opens without the network.
void Reader::prefetch(int from) {
    for (int i = from; i < m_nightstand.size(); ++i) {
        const QString id = m_nightstand[i].article;
        if (!m_library->cached("article:" + id).isEmpty())
            continue;
        return m_transport->send("GET", "/articles/" + QUrl::toPercentEncoding(id), {}, [this, id, i](int status, const QJsonObject &reply) {
            if (status != 200) return;
            m_library->cache("article:" + id, reply);
            prefetch(i + 1);
        });
    }
}

void Reader::openFile(const QString &path) {
    if (!Document::readable(path))
        return setLine(tr("Noeis opens EPUB, PDF and Markdown files."));
    const QString sha = Document::sha256(path);
    const QString key = "file:" + sha;
    if (find(key) < 0) {
        m_opened.prepend({key, m_library->articleForFile(sha), path, {key, QFileInfo(path).completeBaseName(), tr("On this desktop"), 0}});
        emit rowsChanged();
    }
    select(find(key));
    if (current()->article.isEmpty())
        upload(sha, path);
}

void Reader::openPiece(const QString &article, const QString &passage) {
    if (find(article) < 0) {
        m_opened.prepend({article, article, {}, {article, tr("Opening…"), {}, 0}});
        emit rowsChanged();
    }
    select(find(article), passage);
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
        if (m_shown == "file:" + sha) ask(m_seq, article);
    });
}

void Reader::select(int index, const QString &passage) {
    if (index < 0 || index >= entries().size()) return;
    stopHere();
    m_index = index;
    m_passage = passage;
    load();
}

void Reader::load() {
    const Entry *entry = current();
    if (!entry) return;
    const int seq = ++m_seq;
    m_shown = entry->key;
    m_piece = {};
    m_passages.clear();
    setAdded({});
    m_cursor = 0;
    setLine({});
    // A book is read off the window's thread: a long PDF takes a while.
    if (!entry->file.isEmpty()) {
        emit pieceChanged();
        setLine(tr("Opening…"));
        auto *reading = new QFutureWatcher<Document::Read>(this);
        connect(reading, &QFutureWatcherBase::finished, this, [this, reading, seq] {
            reading->deleteLater();
            if (seq != m_seq) return;
            const auto read = reading->result();
            show(read.piece, {});
            if (!read.problem.isEmpty()) setLine(read.problem);
            else if (m_line == tr("Opening…")) setLine({});
            resume(seq);
            if (const Entry *entry = current(); !entry->article.isEmpty()) ask(seq, entry->article);
        });
        reading->setFuture(QtConcurrent::run(Document::read, entry->file));
        return;
    }
    const QString id = entry->article;
    const QJsonObject copy = m_library->cached("article:" + id);
    if (!copy.isEmpty()) {
        show(Model::pieceFrom(copy), copy);
        resume(seq, copy);
    } else {
        emit pieceChanged();
        setLine(tr("Opening…"));
    }
    m_transport->send("GET", "/articles/" + QUrl::toPercentEncoding(id), {}, [this, seq, id, copy](int status, const QJsonObject &reply) {
        if (seq != m_seq) return;
        if (status != 200)
            return setLine(copy.isEmpty() ? Model::problem(status, reply) : status ? Model::problem(status, reply)
                                          : tr("Offline: the copy kept on this desktop."));
        m_library->cache("article:" + id, reply);
        const int cursor = m_cursor;
        show(Model::pieceFrom(reply), reply);
        setLine({});
        if (copy.isEmpty() || !m_passage.isEmpty()) resume(seq, reply);
        else setCursor(cursor);
    });
    ask(seq, id);
}

void Reader::show(const Model::Piece &piece, const QJsonObject &article) {
    m_piece = piece;
    // A piece opened by its id alone is named once it is read.
    for (auto &entry : m_opened)
        if (entry.key == m_shown && entry.file.isEmpty()) {
            entry.row.title = piece.title;
            entry.row.detail = piece.byline;
            emit rowsChanged();
        }
    m_passages.clear();
    for (const auto &value : article.value("highlights").toArray())
        if (const QString text = Model::clip(value.toObject().value("text").toString(), Model::BlockChars); text.size() >= Model::PassageChars)
            m_passages.append(text);
    m_cursor = 0;
    emit pieceChanged();
    emit cursorChanged();
    emit keptChanged();
}

// The passage asked for, else where you stopped: Noeis's place when it has one (you may have read on
// since, elsewhere), else this desktop's.
void Reader::resume(int seq, const QJsonObject &article) {
    const Entry *entry = current();
    for (const auto &value : article.value("highlights").toArray())
        if (const auto mark = value.toObject(); !m_passage.isEmpty() && mark.value("_id").toString() == m_passage) {
            m_passage.clear();
            return setCursor(Model::cursorFor(m_piece.blocks, {{"anchor", QJsonObject{{"text", mark.value("text")}}}}));
        }
    setCursor(m_library->place(entry->key));
    if (entry->article.isEmpty() || !m_transport->connected()) return;
    m_transport->send("GET", "/api/articles/" + QUrl::toPercentEncoding(entry->article) + "/reading-state", {},
                      [this, seq](int status, const QJsonObject &reply) {
        const QJsonObject place = reply.value("readingState").toObject();
        if (seq == m_seq && status == 200 && !place.isEmpty())
            setCursor(Model::cursorFor(m_piece.blocks, place));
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
    m_library->ink(article, {{"key", inked.value("key")}, {"kind", inked.value("kind")}});
    inked["inked"] = true;
    QJsonArray added = m_added;
    added[at] = inked;
    m_library->cache("added:" + article, {{"added", added}});
    setAdded(added);
}

void Reader::strike() {
    const int at = connection();
    if (at < 0 || m_added[at].toObject().value("inked").toVariant().toBool()) return;
    const QJsonObject struck = m_added[at].toObject(), to = struck.value("to").toObject();
    const QString article = current()->article;
    m_library->strike(article, {{"key", struck.value("key")}, {"title", to.value("title")}, {"quote", to.value("quote")}});
    QJsonArray added = m_added;
    added.removeAt(at);
    m_library->cache("added:" + article, {{"added", added}});
    setAdded(added);
}

void Reader::step(int by) {
    if (m_piece.blocks.isEmpty()) return;
    setCursor(m_cursor + by);
    m_stopping.start();
}

void Reader::turn(int by) { select(qBound(0, m_index + by, int(entries().size()) - 1)); }

void Reader::stopHere() {
    m_stopping.stop();
    const Entry *entry = current();
    if (!entry || m_piece.blocks.isEmpty() || entry->key != m_shown) return;
    const int at = qMin(m_cursor, int(m_piece.blocks.size()) - 1);
    m_library->stop(entry->key, entry->article, Model::placeAt(m_piece.blocks, at), at);
}

void Reader::keep(const QString &note) {
    const Entry *entry = current();
    if (!entry || m_cursor >= m_piece.blocks.size()) return;
    const Model::Block &block = m_piece.blocks[m_cursor];
    if (block.text.size() < Model::PassageChars) return;
    QJsonObject passage{{"text", block.text}};
    if (const QString thought = note.trimmed(); !thought.isEmpty()) passage["note"] = thought.left(Model::BlockChars);
    if (block.page) passage["page"] = block.page;
    m_passages.append(block.text);
    emit keptChanged();
    setLine(note.trimmed().isEmpty() ? tr("Kept.") : tr("Kept, with your note."));
    m_library->keep(entry->key, entry->article, passage);
}

QString Reader::path() const {
    const Entry *entry = current();
    return connection() >= 0 ? Model::connectionPath(m_added[connection()].toObject())
         : entry && !entry->article.isEmpty() ? Model::articlePath(entry->article) : QString();
}
