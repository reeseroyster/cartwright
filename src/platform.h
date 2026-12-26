// The few things Android does its own way: file access, finding an emulator,
// and the addresses its file picker returns. On Linux these are trivial.
#pragma once
#include <QString>
#include <QUrl>

namespace platform {
// Whether the app may read and write the shared storage where games live.
bool hasStorage();
// Opens the system screen where the user can allow that.
void askForStorage();
QString storageRoot();
// A picked file or folder as a path, or an empty string when it has none.
QString pathOf(const QUrl &url);
// Hands a finished game to an installed emulator. Empty when it worked.
QString openInEmulator(const QString &path, const QString &platform);
}
