#include "haapi.h"

#include "dashboard.h" // Dash::jsonBody (C3)

#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QTimer>
#include <QDebug>

HaApi::HaApi(QObject *parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
    , m_verifyTls(false) // C2 default: trust-any until Settings says otherwise
{
}

void HaApi::configure(const QString &baseUrl, const QString &token)
{
    m_baseUrl = baseUrl;
    m_token = token;
}

void HaApi::setVerifyTls(bool on)
{
    m_verifyTls = on;
}

void HaApi::sslIgnore(QNetworkReply *reply)
{
    // C2: trust-any is the default (the phone's OpenSSL 1.0 may not have the
    // modern chain); the Settings toggle switches real verification on.
    if (!m_verifyTls)
        reply->ignoreSslErrors();
}

// C6: abort the reply after ms of silence; the receiver's finished handler
// sees a normal error reply (OperationCanceledError).
void HaApi::attach(QNetworkReply *reply, QObject *receiver, const char *slot,
                   int timeoutMs)
{
    QTimer *timer = new QTimer(reply);
    timer->setSingleShot(true);
    QObject::connect(timer, SIGNAL(timeout()), reply, SLOT(abort()));
    timer->start(timeoutMs);
    sslIgnore(reply);
    QObject::connect(reply, SIGNAL(finished()), receiver, slot);
}

QNetworkReply *HaApi::get(const QString &path, QObject *receiver,
                          const char *slot, int timeoutMs)
{
    qDebug() << "habb: get" << (m_baseUrl + path);
    QNetworkRequest request(QUrl(m_baseUrl + path));
    request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    QNetworkReply *reply = m_nam->get(request);
    attach(reply, receiver, slot, timeoutMs);
    return reply;
}

QNetworkReply *HaApi::post(const QString &path, const QByteArray &body,
                           QObject *receiver, const char *slot, int timeoutMs)
{
    qDebug() << "habb: post" << (m_baseUrl + path);
    QNetworkRequest request(QUrl(m_baseUrl + path));
    request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    request.setRawHeader("Content-Type", "application/json");
    QNetworkReply *reply = m_nam->post(request, body);
    attach(reply, receiver, slot, timeoutMs);
    return reply;
}

QNetworkReply *HaApi::del(const QString &path, QObject *receiver,
                          const char *slot, int timeoutMs)
{
    qDebug() << "habb: delete" << (m_baseUrl + path);
    QNetworkRequest request(QUrl(m_baseUrl + path));
    request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    QNetworkReply *reply = m_nam->sendCustomRequest(request, "DELETE");
    attach(reply, receiver, slot, timeoutMs);
    return reply;
}

void HaApi::callService(const QString &domain, const QString &service,
                        const QVariantMap &payload, QObject *receiver,
                        const char *slot, int timeoutMs)
{
    // C3: the body is always serialized through Dash::jsonBody — hand-built
    // .arg() JSON breaks on quotes/backslashes/newlines in values.
    post(QLatin1String("/api/services/") + domain + QLatin1Char('/') + service,
         Dash::jsonBody(payload), receiver, slot, timeoutMs);
}

QNetworkReply *HaApi::probe(const QString &baseUrl, const QString &token,
                            QObject *receiver, const char *slot, int timeoutMs)
{
    qDebug() << "habb: probe" << (baseUrl + QLatin1String("/api/"));
    QNetworkRequest request(QUrl(baseUrl + QLatin1String("/api/")));
    request.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    QNetworkReply *reply = m_nam->get(request);
    attach(reply, receiver, slot, timeoutMs);
    return reply;
}
