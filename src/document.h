#pragma once

#include "model.h"

// A book or document on this machine, read into the same blocks as a piece
// from Noeis: an EPUB's chapters in spine order, a PDF's pages (each block
// knowing its page), Markdown or plain text by its paragraphs. An empty
// piece with `problem` set says why it could not be read.
namespace Document {

struct Read {
    Model::Piece piece;
    QString problem;
};

bool readable(const QString &path);
Read read(const QString &path);
QString sha256(const QString &path);

Model::Blocks markdownBlocks(const QString &text);
Model::Blocks pdfPageBlocks(const QString &text, int page);

}
