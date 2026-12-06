#include "settings.h"

#include <QDir>
#include <QFile>
#include <QStringList>

#include "dashboard.h" // Dash::writeFileAtomic

namespace Settings {

QString credsPath()
{
    return QDir::homePath() + QLatin1String("/.habb-creds");
}

bool loadCreds(QString *url, QString *token)
{
    QFile file(credsPath());
    if (!file.open(QIODevice::ReadOnly))
        return false;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.startsWith(QLatin1String("url:")))
            *url = line.mid(4).trimmed();
        else if (line.startsWith(QLatin1String("token:")))
            *token = line.mid(6).trimmed();
    }
    return !url->isEmpty() && !token->isEmpty();
}

void saveCreds(const QString &url, const QString &token)
{
    // C15: atomically, owner-only permissions (the file holds the token)
    Dash::writeFileAtomic(credsPath(),
                          QString::fromLatin1("url: %1\ntoken: %2\n")
                          .arg(url, token).toUtf8());
}

void dropCreds()
{
    QFile::remove(credsPath());
}

QString value(const QString &key)
{
    QFile file(QDir::homePath() + QLatin1String("/.habb-settings"));
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.startsWith(key + QLatin1Char(':')))
            return line.mid(key.length() + 1).trimmed();
    }
    return QString();
}

void setValue(const QString &key, const QString &value)
{
    // rewrite the file, replacing (or appending) the key line
    QStringList lines;
    QFile in(QDir::homePath() + QLatin1String("/.habb-settings"));
    if (in.open(QIODevice::ReadOnly)) {
        while (!in.atEnd())
            lines.append(QString::fromUtf8(in.readLine()).trimmed());
    }
    bool replaced = false;
    for (int i = 0; i < lines.size(); ++i) {
        if (lines.at(i).startsWith(key + QLatin1Char(':'))) {
            lines[i] = key + QLatin1Char(':') + value;
            replaced = true;
        }
    }
    if (!replaced)
        lines.append(key + QLatin1Char(':') + value);
    QByteArray data;
    for (int i = 0; i < lines.size(); ++i)
        data += (lines.at(i) + QLatin1Char('\n')).toUtf8();
    // atomic + 600: the file sits next to the token
    Dash::writeFileAtomic(QDir::homePath() + QLatin1String("/.habb-settings"),
                          data);
}

} // namespace Settings
