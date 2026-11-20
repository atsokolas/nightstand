#pragma once

#include "library.h"
#include "transport.h"

#include <QStringList>
#include <QTextStream>

// nightstand without a window, for you in a terminal and for agents: each
// command exits 0 when it did what it says and 1 when it could not, with the
// reason on stderr, and takes --json for an answer a program can read.
//
//   nightstand next [--json]                         what waits on top of the nightstand
//   nightstand keep <article> --text … [--note …] [--page N] [--json]
//   nightstand skill install                         the agent skill, into ~/.claude/skills
namespace Cli {

bool handles(const QString &command);
int run(const QStringList &arguments, Transport &transport, Library &library, QTextStream &out, QTextStream &err);

}
