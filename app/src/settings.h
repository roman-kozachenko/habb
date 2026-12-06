/*
 * Settings: persisted app state outside the QML/C++ object tree.
 * - credentials (url/token) in the app data directory, owner-only
 *   permissions (C15) — nothing is bundled into the .bar (C14)
 * - a tiny key:value file for UI flags (status bar visibility, TLS
 *   verification, assist pipeline) that survives restarts
 *
 * Extracted from the top of habb.cpp (review §6): same file formats, same
 * paths, same atomic-write behavior.
 */
#ifndef SETTINGS_H
#define SETTINGS_H

#include <QString>

namespace Settings {

// --- credentials -----------------------------------------------------------

// The login flow persists the credentials here (the app's data directory,
// survives updates).
QString credsPath();

// Reads "url: <value>" / "token: <value>" lines. False when the file is
// missing or incomplete.
bool loadCreds(QString *url, QString *token);

// C15: atomically, owner-only permissions (the file holds the token).
void saveCreds(const QString &url, const QString &token);

void dropCreds();

// --- key:value flags -------------------------------------------------------

QString value(const QString &key);
void setValue(const QString &key, const QString &value);

} // namespace Settings

#endif // SETTINGS_H
