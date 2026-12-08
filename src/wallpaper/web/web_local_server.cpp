#include "wallpaper/web/web_local_server.h"

#include <QAbstractSocket>
#include <QDir>
#include <QFileInfo>
#include <QHostAddress>
#include <QTcpSocket>
#include <algorithm>

#include "wallpaper/web/web_renderer_shared.h"

namespace web_renderer {

namespace {

enum class RangeResult { None, Ok, Invalid };

// Parses a single-range "bytes=" Range header; a missing or multi-range header serves the whole file.
RangeResult parseRange(const QString& header, qint64 size, qint64& start, qint64& length) {
    QString value = header.trimmed();
    if (!value.startsWith(QStringLiteral("bytes="), Qt::CaseInsensitive)) return RangeResult::None;
    value = value.mid(6).trimmed();
    if (value.contains(',')) return RangeResult::None;

    const int dash = value.indexOf('-');
    if (dash < 0) return RangeResult::None;
    const QString left = value.left(dash).trimmed();
    const QString right = value.mid(dash + 1).trimmed();
    bool ok = false;
    qint64 end = size - 1;
    if (left.isEmpty()) {
        const qint64 suffix = right.toLongLong(&ok);
        if (!ok) return RangeResult::None;
        start = std::max<qint64>(0, size - suffix);
    } else {
        start = left.toLongLong(&ok);
        if (!ok) return RangeResult::None;
        if (!right.isEmpty()) {
            end = right.toLongLong(&ok);
            if (!ok) return RangeResult::None;
        }
    }
    if (size == 0 || start < 0 || start >= size || end < start) return RangeResult::Invalid;
    end = std::min(end, size - 1);
    length = end - start + 1;
    return RangeResult::Ok;
}

QString rangeHeaderValue(const QByteArray& header) {
    const QList<QByteArray> lines = header.split('\n');
    for (const QByteArray& line : lines) {
        const QByteArray trimmed = line.trimmed();
        if (trimmed.left(6).toLower() == "range:") return QString::fromUtf8(trimmed.mid(6));
    }
    return {};
}

}  // namespace

LocalFileServer::LocalFileServer(std::string root) : root_(std::move(root)) {
    QObject::connect(&server_, &QTcpServer::newConnection, [this]() { onNewConnection(); });
}

bool LocalFileServer::start() {
    if (server_.listen(QHostAddress::LocalHost, 0)) return true;
    error_ = server_.errorString();
    return false;
}

uint16_t LocalFileServer::port() const {
    return static_cast<uint16_t>(server_.serverPort());
}

void LocalFileServer::onNewConnection() {
    while (server_.hasPendingConnections()) {
        QTcpSocket* socket = server_.nextPendingConnection();
        sessions_.try_emplace(socket);
        QObject::connect(socket, &QTcpSocket::readyRead, [this, socket]() { onReadyRead(socket); });
        QObject::connect(socket, &QTcpSocket::bytesWritten, [this, socket](qint64) { pump(socket); });
        QObject::connect(socket, &QTcpSocket::disconnected, [this, socket]() {
            sessions_.erase(socket);
            socket->deleteLater();
        });
        QObject::connect(socket, &QAbstractSocket::errorOccurred,
                         [socket](QAbstractSocket::SocketError) { socket->disconnectFromHost(); });
    }
}

void LocalFileServer::onReadyRead(QTcpSocket* socket) {
    const auto it = sessions_.find(socket);
    if (it == sessions_.end() || it->second.responded) return;
    it->second.buffer += socket->readAll();
    if (it->second.buffer.size() > 64 * 1024) {
        writeError(socket, 431, "Request Header Fields Too Large");
        return;
    }
    const int end = it->second.buffer.indexOf("\r\n\r\n");
    if (end < 0) return;
    respond(socket, it->second.buffer.left(end));
}

void LocalFileServer::respond(QTcpSocket* socket, const QByteArray& header) {
    const auto it = sessions_.find(socket);
    if (it == sessions_.end()) return;
    Session& session = it->second;

    const QList<QByteArray> first_line = header.split('\n').first().trimmed().split(' ');
    if (first_line.size() < 2) {
        writeError(socket, 400, "Bad Request");
        return;
    }
    const QByteArray method = first_line[0];
    if (method != "GET" && method != "HEAD") {
        writeError(socket, 405, "Method Not Allowed");
        return;
    }

    QString target = QString::fromUtf8(first_line[1]);
    if (target.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive)) {
        const int slash = target.indexOf('/', 7);
        target = slash < 0 ? QStringLiteral("/") : target.mid(slash);
    }
    const std::optional<std::string> resolved = resolveServedPath(root_, target.toStdString());
    if (!resolved) {
        writeError(socket, 403, "Forbidden");
        return;
    }

    QString path = QString::fromStdString(*resolved);
    QFileInfo info(path);
    if (info.isDir()) {
        path += QStringLiteral("/index.html");
        info = QFileInfo(path);
    }
    if (!info.isFile()) {
        writeError(socket, 404, "Not Found");
        return;
    }

    // Textual ".." is normalized in resolveServedPath; refuse symlinks escaping the root too.
    const QString canon_root =
        QDir(root_.empty() ? QStringLiteral(".") : QString::fromStdString(root_)).canonicalPath();
    const QString canon_file = info.canonicalFilePath();
    if (!canon_root.isEmpty() && !canon_file.isEmpty() && canon_file != canon_root &&
        !canon_file.startsWith(canon_root + QLatin1Char('/'))) {
        writeError(socket, 403, "Forbidden");
        return;
    }

    session.file.setFileName(path);
    if (!session.file.open(QIODevice::ReadOnly)) {
        writeError(socket, 404, "Not Found");
        return;
    }

    const qint64 size = session.file.size();
    qint64 start = 0;
    qint64 length = size;
    int code = 200;
    const char* reason = "OK";
    QString extra;
    const RangeResult range = parseRange(rangeHeaderValue(header), size, start, length);
    if (range == RangeResult::Invalid) {
        session.file.close();
        writeError(socket, 416, "Range Not Satisfiable", QStringLiteral("Content-Range: bytes */%1\r\n").arg(size));
        return;
    }
    if (range == RangeResult::Ok) {
        code = 206;
        reason = "Partial Content";
        extra = QStringLiteral("Content-Range: bytes %1-%2/%3\r\n").arg(start).arg(start + length - 1).arg(size);
    }

    const QString headers = QStringLiteral(
                                "HTTP/1.1 %1 %2\r\n"
                                "Content-Type: %3\r\n"
                                "Content-Length: %4\r\n"
                                "%5"
                                "Accept-Ranges: bytes\r\n"
                                "Cache-Control: no-cache\r\n"
                                "Connection: close\r\n"
                                "\r\n")
                                .arg(code)
                                .arg(QLatin1String(reason))
                                .arg(QString::fromStdString(mimeTypeForPath(path.toStdString())))
                                .arg(length)
                                .arg(extra);
    session.responded = true;
    session.head_only = method == "HEAD";
    socket->write(headers.toUtf8());
    if (session.head_only) {
        session.file.close();
        socket->disconnectFromHost();
        return;
    }
    session.file.seek(start);
    session.remaining = length;
    pump(socket);
}

void LocalFileServer::pump(QTcpSocket* socket) {
    const auto it = sessions_.find(socket);
    if (it == sessions_.end() || !it->second.responded || it->second.head_only) return;
    Session& session = it->second;
    while (session.remaining > 0 && socket->bytesToWrite() < 1024 * 1024) {
        const QByteArray chunk = session.file.read(std::min<qint64>(session.remaining, 64 * 1024));
        if (chunk.isEmpty()) {
            session.remaining = 0;
            break;
        }
        socket->write(chunk);
        session.remaining -= chunk.size();
    }
    if (session.remaining == 0 && socket->bytesToWrite() == 0) {
        session.file.close();
        socket->disconnectFromHost();
    }
}

void LocalFileServer::writeError(QTcpSocket* socket, int code, const char* reason, const QString& extra_headers) {
    const auto it = sessions_.find(socket);
    if (it != sessions_.end()) it->second.responded = true;
    const QByteArray body = QByteArray(reason) + "\n";
    const QString headers = QStringLiteral(
                                "HTTP/1.1 %1 %2\r\n"
                                "Content-Type: text/plain; charset=utf-8\r\n"
                                "Content-Length: %3\r\n"
                                "%4"
                                "Connection: close\r\n"
                                "\r\n")
                                .arg(code)
                                .arg(QLatin1String(reason))
                                .arg(body.size())
                                .arg(extra_headers);
    socket->write(headers.toUtf8());
    socket->write(body);
    socket->disconnectFromHost();
}

}  // namespace web_renderer
