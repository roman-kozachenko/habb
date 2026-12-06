#ifndef WS_FRAMING_H
#define WS_FRAMING_H

/*
 * Minimal RFC 6455 frame codec, header-only and free of sockets, so the host
 * tests can exercise it without a network (tests/test_dashboard.cpp).
 * Client frames are always masked; server frames are unmasked.
 */
#include <QByteArray>

namespace WsFraming {

enum Opcode {
    OpContinuation = 0x0,
    OpText = 0x1,
    OpBinary = 0x2,
    OpClose = 0x8,
    OpPing = 0x9,
    OpPong = 0xA
};

// Append one masked client frame for payload to *out.
inline void appendClientFrame(QByteArray *out, const QByteArray &payload,
                              const QByteArray &mask)
{
    out->append(static_cast<char>(0x80 | OpText)); // FIN + text
    const int n = payload.size();
    if (n < 126) {
        out->append(static_cast<char>(0x80 | n));
    } else if (n < 65536) {
        out->append(static_cast<char>(0x80 | 126));
        out->append(static_cast<char>((n >> 8) & 0xff));
        out->append(static_cast<char>(n & 0xff));
    } else {
        out->append(static_cast<char>(0x80 | 127));
        for (int shift = 56; shift >= 0; shift -= 8)
            out->append(static_cast<char>((n >> shift) & 0xff));
    }
    out->append(mask, 4);
    for (int i = 0; i < n; ++i)
        out->append(payload.at(i) ^ mask.at(i % 4));
}

inline QByteArray clientFrame(const QByteArray &payload, quint32 maskValue)
{
    QByteArray mask(4, 0);
    mask[0] = static_cast<char>((maskValue >> 24) & 0xff);
    mask[1] = static_cast<char>((maskValue >> 16) & 0xff);
    mask[2] = static_cast<char>((maskValue >> 8) & 0xff);
    mask[3] = static_cast<char>(maskValue & 0xff);
    QByteArray out;
    appendClientFrame(&out, payload, mask);
    return out;
}

// Extract one complete frame from *buf. Returns false when buf holds less
// than one frame (buf is left untouched). On success *opcode is the frame
// opcode and *payload its unmasked content; buf is drained past the frame.
inline bool takeServerFrame(QByteArray *buf, int *opcode, QByteArray *payload)
{
    if (buf->size() < 2)
        return false;
    const unsigned char b0 = static_cast<unsigned char>(buf->at(0));
    const unsigned char b1 = static_cast<unsigned char>(buf->at(1));
    const bool masked = (b1 & 0x80) != 0;
    quint64 len = b1 & 0x7f;
    int header = 2;
    if (len == 126) {
        if (buf->size() < header + 2)
            return false;
        len = ((static_cast<unsigned char>(buf->at(2))) << 8)
              | static_cast<unsigned char>(buf->at(3));
        header += 2;
    } else if (len == 127) {
        if (buf->size() < header + 8)
            return false;
        len = 0;
        for (int i = 0; i < 8; ++i)
            len = (len << 8) | static_cast<unsigned char>(buf->at(2 + i));
        header += 8;
    }
    if (masked)
        header += 4;
    if (buf->size() < header + static_cast<int>(len))
        return false;

    *opcode = b0 & 0x0f;
    payload->clear();
    for (quint64 i = 0; i < len; ++i) {
        char c = buf->at(header + static_cast<int>(i));
        if (masked)
            c = static_cast<char>(c ^ buf->at(header - 4 + static_cast<int>(i % 4)));
        payload->append(c);
    }
    buf->remove(0, header + static_cast<int>(len));
    return true;
}

// Sec-WebSocket-Key payload: exactly 16 bytes assembled from four 32-bit
// words. RFC 6455 requires the header to carry base64 of 16 bytes; proxies
// (e.g. Cloudflare) reply 400 to anything else.
inline QByteArray clientKey(quint32 w0, quint32 w1, quint32 w2, quint32 w3)
{
    const quint32 words[4] = { w0, w1, w2, w3 };
    QByteArray key(16, 0);
    for (int i = 0; i < 4; ++i) {
        key[4 * i + 0] = static_cast<char>((words[i] >> 24) & 0xff);
        key[4 * i + 1] = static_cast<char>((words[i] >> 16) & 0xff);
        key[4 * i + 2] = static_cast<char>((words[i] >> 8) & 0xff);
        key[4 * i + 3] = static_cast<char>(words[i] & 0xff);
    }
    return key;
}

} // namespace WsFraming

#endif
