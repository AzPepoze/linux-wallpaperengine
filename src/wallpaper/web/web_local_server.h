#ifndef WEB_LOCAL_SERVER_H
#define WEB_LOCAL_SERVER_H

#include <QByteArray>
#include <QFile>
#include <QString>
#include <QTcpServer>
#include <map>
#include <string>

class QTcpSocket;

namespace web_renderer {

// Minimal static file server for one wallpaper directory, bound to 127.0.0.1 on an ephemeral
// port. Serves request paths under the root (see resolveServedPath) so the document loads over
// http instead of file://, where History.replaceState is denied on a file origin.
class LocalFileServer {
   public:
    explicit LocalFileServer(std::string root);

    bool start();
    uint16_t port() const;
    const QString& errorString() const {
        return error_;
    }

   private:
    struct Session {
        QFile file;
        QByteArray buffer;
        qint64 remaining = 0;
        bool responded = false;
        bool head_only = false;
    };

    void onNewConnection();
    void onReadyRead(QTcpSocket* socket);
    void respond(QTcpSocket* socket, const QByteArray& header);
    void pump(QTcpSocket* socket);
    void writeError(QTcpSocket* socket, int code, const char* reason, const QString& extra_headers = {});

    std::string root_;
    QTcpServer server_;
    QString error_;
    std::map<QTcpSocket*, Session> sessions_;
};

}  // namespace web_renderer

#endif  // WEB_LOCAL_SERVER_H
