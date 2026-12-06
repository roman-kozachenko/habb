#include "haws.h"
#include "ws-framing.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QUrl>

static const int HandshakeTimeoutMs = 15000;

HaWs::HaWs(QObject *parent)
    : QObject(parent)
    , m_upgraded(false)
{
    connect(&m_socket, SIGNAL(encrypted()), this, SLOT(onEncrypted()));
    connect(&m_socket, SIGNAL(readyRead()), this, SLOT(onReadyRead()));
    connect(&m_socket, SIGNAL(error(QAbstractSocket::SocketError)),
            this, SLOT(onSocketError(QAbstractSocket::SocketError)));
    connect(&m_socket, SIGNAL(disconnected()), this, SIGNAL(closed()));
    m_timeout.setSingleShot(true);
    connect(&m_timeout, SIGNAL(timeout()), this, SLOT(onTimeout()));
    connect(&m_timeout, SIGNAL(timeout()), this, SIGNAL(closed()));
}

quint32 HaWs::nextMask()
{
    quint32 v = static_cast<quint32>(qrand()) << 16;
    v |= static_cast<quint32>(qrand()) & 0xffff;
    return v;
}

QByteArray HaWs::handshake(const QString &host, const QString &path,
                           const QByteArray &key)
{
    QByteArray h;
    h += "GET " + path.toUtf8() + " HTTP/1.1\r\n";
    h += "Host: " + host.toUtf8() + "\r\n";
    h += "Upgrade: websocket\r\n";
    h += "Connection: Upgrade\r\n";
    h += "Sec-WebSocket-Key: " + key + "\r\n";
    h += "Sec-WebSocket-Version: 13\r\n";
    h += "User-Agent: habb\r\n\r\n";
    return h;
}

void HaWs::start(const QString &urlIn, const QString &token)
{
    Q_UNUSED(token); // the caller speaks auth over the message() signal
    m_read.clear();
    m_message.clear();
    m_upgraded = false;

    const QUrl url(wsUrl(urlIn));
    const int port = url.port(443);
    qDebug() << "habb: ws start host=" << url.host() << "port=" << port
             << "url=" << url.toString();
    m_timeout.start(HandshakeTimeoutMs);
    m_socket.connectToHostEncrypted(url.host(), port);
}

// the ws url derived from the base url: https://host -> wss://host/api/websocket
QString HaWs::wsUrl(const QString &baseUrl)
{
    QString u = baseUrl;
    u.replace(QLatin1String("https://"), QLatin1String("wss://"));
    u.replace(QLatin1String("http://"), QLatin1String("ws://"));
    while (u.endsWith(QLatin1Char('/')))
        u.chop(1);
    u += QLatin1String("/api/websocket");
    return u;
}

void HaWs::stop()
{
    m_timeout.stop();
    if (m_socket.state() == QAbstractSocket::UnconnectedState)
        return;
    m_socket.abort();
}

void HaWs::onTimeout()
{
    if (!m_upgraded)
        fail(QLatin1String("websocket timeout"));
}

void HaWs::onEncrypted()
{
    // RFC 6455 accept key, though we do not verify it: TLS already
    // authenticates the server for our purposes. The key must be base64 of
    // exactly 16 bytes; anything else is rejected by some proxies with 400.
    quint32 words[4];
    for (int i = 0; i < 4; ++i)
        words[i] = nextMask();
    const QByteArray key = WsFraming::clientKey(words[0], words[1], words[2], words[3]);
    m_socket.write(handshake(m_socket.peerName(), QLatin1String("/api/websocket"),
                             key.toBase64()));
}

void HaWs::onSocketError(QAbstractSocket::SocketError code)
{
    Q_UNUSED(code);
    if (m_socket.state() == QAbstractSocket::UnconnectedState && !m_upgraded)
        fail(m_socket.errorString());
}

void HaWs::fail(const QString &error)
{
    m_timeout.stop();
    emit failed(error);
}

bool HaWs::consumeHandshake()
{
    const int headerEnd = m_read.indexOf("\r\n\r\n");
    if (headerEnd < 0)
        return false;
    const QByteArray head = m_read.left(headerEnd);
    m_read.remove(0, headerEnd + 4);
    if (!head.contains(" 101")) {
        fail(QString::fromLatin1("websocket handshake failed: %1")
             .arg(QString::fromLatin1(head.left(64))));
        return false;
    }
    m_upgraded = true;
    emit opened();
    return true;
}

void HaWs::onReadyRead()
{
    m_read += m_socket.readAll();
    if (!m_upgraded && !consumeHandshake())
        return;

    int opcode;
    QByteArray payload;
    while (WsFraming::takeServerFrame(&m_read, &opcode, &payload)) {
        switch (opcode) {
        case WsFraming::OpPing:
            m_socket.write(WsFraming::clientFrame(payload, nextMask()));
            break;
        case WsFraming::OpClose:
            stop();
            emit closed();
            return;
        case WsFraming::OpText:
        case WsFraming::OpBinary:
            m_message = payload; // HA messages fit one frame
            emit message(QString::fromUtf8(m_message));
            break;
        case WsFraming::OpContinuation:
            m_message += payload;
            emit message(QString::fromUtf8(m_message));
            break;
        default:
            break;
        }
    }
}

void HaWs::sendText(const QString &text)
{
    if (m_socket.state() != QAbstractSocket::ConnectedState)
        return;
    m_socket.write(WsFraming::clientFrame(text.toUtf8(), nextMask()));
}
