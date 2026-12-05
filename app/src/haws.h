#ifndef HAWS_H
#define HAWS_H

/*
 * HaWs: a minimal Home Assistant WebSocket client for the layout fetch
 * (lovelace/dashboards/list + lovelace/config). QtCore/QtNetwork only, so it
 * also compiles on the host for the build-time tests of the frame codec.
 */
#include <QObject>
#include <QSslSocket>
#include <QTimer>
#include <QByteArray>
#include <QString>

class HaWs : public QObject
{
    Q_OBJECT

public:
    explicit HaWs(QObject *parent = 0);

    // url: the HA base url (https://host[:port]); connects to /api/websocket
    void start(const QString &url, const QString &token);
    void sendText(const QString &text);
    void stop();

    // exposed for the host tests
    static QByteArray handshake(const QString &host, const QString &path,
                                const QByteArray &key);
    static quint32 nextMask();
    static QString wsUrl(const QString &baseUrl);

signals:
    void opened();
    void message(const QString &json);
    void failed(const QString &error);
    void closed();

private slots:
    void onEncrypted();
    void onReadyRead();
    void onSocketError(QAbstractSocket::SocketError code);
    void onTimeout();

private:
    bool consumeHandshake();
    void fail(const QString &error);

    QSslSocket m_socket;
    QTimer m_timeout;
    QByteArray m_read;   // raw stream buffer
    QByteArray m_message; // assembling a fragmented text message
    bool m_upgraded;
};

#endif
