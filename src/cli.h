#pragma once

#include <QStringList>

// Non-GUI commands for agents and scripts. The first argument chooses the
// command; `--json` is accepted anywhere.
namespace Cli {

bool isCommand(const QString &command);
int run(const QStringList &arguments);

} // namespace Cli
