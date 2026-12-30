// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QtContainerFwd>

class QString;
struct Command;

QVector<Command> globalShortcutCommands();

#ifdef COPYQ_GLOBAL_SHORTCUTS
bool isDefaultToggleShortcut(const Command &command);
#endif

QString pasteAsPlainTextScript(const QString &what);
