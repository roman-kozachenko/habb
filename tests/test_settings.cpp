/*
 * Host tests for Settings (the extraction of the creds store and the
 * key:value flags file out of habb.cpp). Runs with HOME pointed at a temp
 * directory so the real files are never touched.
 */
#include <QDir>
#include <QFile>
#include <QString>
#include <QStringList>
#include <QDateTime>
#include <QtGlobal>
#include <cstdio>

#include "settings.h"

static int g_failed = 0;

static void check(const char *what, bool ok, const char *detail = "")
{
    std::printf("  %s %s%s%s\n", ok ? " ok " : "FAIL", what,
                ok ? "" : "  [", detail);
    if (!ok)
        ++g_failed;
}

int main()
{
    // isolate HOME: Settings derives both files from it
    const QString home = QDir::tempPath() + "/habb-settings-test-"
            + QString::number(QDateTime::currentMSecsSinceEpoch());
    QDir().mkpath(home);
    qputenv("HOME", home.toUtf8());

    std::printf("== Settings creds ==\n");

    QString url, token;
    check("loadCreds: no file -> false", !Settings::loadCreds(&url, &token));

    Settings::saveCreds("https://ha.example", "tok-123");
    url = token = QString();
    check("loadCreds: roundtrip", Settings::loadCreds(&url, &token)
          && url == "https://ha.example" && token == "tok-123");

    // C15: the token file must be owner-only
    QFile f(Settings::credsPath());
    QFile::Permissions perms = f.permissions();
    check("creds file: owner-only permissions",
          (perms & QFile::ReadOwner) && (perms & QFile::WriteOwner)
          && !(perms & QFile::ReadGroup) && !(perms & QFile::ReadOther));

    Settings::dropCreds();
    check("dropCreds removes the file", !QFile::exists(Settings::credsPath()));

    std::printf("== Settings flags ==\n");

    check("value: missing key -> empty", Settings::value("nope").isEmpty());
    Settings::setValue("statusbar", "on");
    check("value: set + read back", Settings::value("statusbar") == "on");
    Settings::setValue("verifyTls", "off");
    check("value: second key kept", Settings::value("statusbar") == "on"
          && Settings::value("verifyTls") == "off");
    Settings::setValue("statusbar", "off");
    check("value: replace keeps others", Settings::value("statusbar") == "off"
          && Settings::value("verifyTls") == "off");

    // a value containing colons/spaces survives the round trip
    Settings::setValue("pipeline", "a b:c");
    check("value: colon in value", Settings::value("pipeline") == "a b:c");

    // Qt 4.8 QDir has no removeRecursively; leave the temp dir behind
    std::printf("%s\n", g_failed ? "SETTINGS TESTS FAILED" : "settings tests ok");
    return g_failed ? 1 : 0;
}
