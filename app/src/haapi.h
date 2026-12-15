/*
 * HaApi: the REST side of the Home Assistant connection (review §6).
 * Owns the QNetworkAccessManager, the TLS policy (C2), the request timeout
 * (C6) and the POST body serialization rule (C3 is applied by the callers
 * through Dash::jsonBody). Slots named by `member` run on `receiver`.
 *
 * Extracted from HaClient: same endpoints, same headers, same timeouts —
 * behavior preserved.
 */
#ifndef HAAPI_H
#define HAAPI_H

#include <QObject>
#include <QString>
#include <QVariantMap>

class QNetworkAccessManager;
class QNetworkReply;

class HaApi : public QObject
{
    Q_OBJECT

public:
    explicit HaApi(QObject *parent = 0);

    // base URL + token for the authenticated calls (after login or creds load)
    void configure(const QString &baseUrl, const QString &token);
    void setVerifyTls(bool on);

    // GET <baseUrl><path> with the stored token; finished() → receiver/slot
    QNetworkReply *get(const QString &path, QObject *receiver,
                       const char *slot, int timeoutMs);

    // POST <baseUrl><path> with the stored token
    QNetworkReply *post(const QString &path, const QByteArray &body,
                        QObject *receiver, const char *slot, int timeoutMs);

    // DELETE <baseUrl><path> with the stored token (e.g. removing a config
    // entry: DELETE /api/config/config_entries/entry/<entry_id>)
    QNetworkReply *del(const QString &path, QObject *receiver,
                       const char *slot, int timeoutMs);

    // POST /api/services/<domain>/<service> (C3: body via Dash::jsonBody)
    void callService(const QString &domain, const QString &service,
                     const QVariantMap &payload, QObject *receiver,
                     const char *slot, int timeoutMs);

    // GET with explicitly given credentials — the login probe ("GET /api/",
    // 200 means the pair works). Does not touch the configured token.
    QNetworkReply *probe(const QString &baseUrl, const QString &token,
                         QObject *receiver, const char *slot, int timeoutMs);

private:
    void attach(QNetworkReply *reply, QObject *receiver, const char *slot,
                int timeoutMs);
    void sslIgnore(QNetworkReply *reply);

    QNetworkAccessManager *m_nam;
    QString m_baseUrl;
    QString m_token;
    bool m_verifyTls;
};

#endif // HAAPI_H
