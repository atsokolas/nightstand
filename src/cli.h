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
//   nightstand recall --json <words>                 the passages you keep that share the most with them
//   nightstand gather                                tonight's five minutes, made ready; 1 when there is nothing
//   nightstand skill install                         the agent skill, into ~/.claude/skills
namespace Cli {

bool handles(const QStringList &arguments);
int run(const QStringList &arguments, Transport &transport, Library &library, QTextStream &out, QTextStream &err);

}
