#include "network_interface.h"
#include "qstringliteral.h"

#include <QElapsedTimer>

void NetworkInterface::setEndpoint(const QString& host, qint16 port)
{
    _host = host.trimmed();
    _port = port;
}

IoResult NetworkInterface::open(int timeoutMs)
{
    if (timeoutMs <= 0) {
        return failure(IoStatus::Error,
                       QStringLiteral("Connection timeout must be positive."));
    }

    if (_host.isEmpty() || _port <= 0) {
        return failure(IoStatus::Error,
                       QStringLiteral("Invalid Tcp host or port"));
    }

    if (_socket) {
        _socket->abort();
        _socket.reset();
    }

    _socket = std::make_unique<QTcpSocket>();
    _socket->connectToHost(_host, _port);
    if (!_socket->waitForConnected(timeoutMs)) {
        IoResult result = socketFailure(QStringLiteral("TCP connection"));
        _socket->abort();
        _socket.reset();
        return result;
    }

    return success();
}

IoResult NetworkInterface::close(int timeoutMs)
{
    if (timeoutMs <= 0) {
        return failure(IoStatus::Error,
                       QStringLiteral("Disconnection timeout must be positive."));
    }

    if (_socket) {

        if (_socket->state() == QAbstractSocket::ConnectedState) {
            _socket->disconnectFromHost();
            if (_socket->state() != QAbstractSocket::UnconnectedState) {
                _socket->waitForDisconnected(timeoutMs);
            }
        }

        if (_socket->state() != QAbstractSocket::UnconnectedState) {
            _socket->abort();
        }

        _socket.reset();
    }

    return success();
}

IoResult NetworkInterface::write(const QByteArray& data, int timeoutMs)
{
    if (timeoutMs <= 0) {
        return failure(IoStatus::Error,
                       QStringLiteral("Write timeout must be positive."));
    }

    if (!_socket || _socket->state() != QAbstractSocket::ConnectedState) {
        return failure(IoStatus::ConnectionLost,
                       QStringLiteral("TCP Connection is not open."));
    }

    if (data.isEmpty()) {
        return success();
    }

    IoResult result;
    qint64 acceptedBytes = 0;
    QElapsedTimer timer;

    timer.start();
    while (acceptedBytes < data.size() || _socket->bytesToWrite() > 0) {
        if (acceptedBytes < data.size()) {
            const char* remainingData = data.constData() + acceptedBytes;
            const qint64 remainingBytes = data.size() - acceptedBytes;
            const qint64 bytesAccepted = _socket->write(remainingData, remainingBytes);

            if (bytesAccepted < 0) {
                result = socketFailure(QStringLiteral("TCP write"),
                                       acceptedBytes - _socket->bytesToWrite());
                _socket->abort();
                return result;
            }

            if (bytesAccepted == 0) {
                result.status = IoStatus::Error;
                result.bytesTransferred = acceptedBytes;
                result.errorMessage = QStringLiteral("TCP write accepted no data.");
                _socket->abort();
                return result;
            }

            acceptedBytes += bytesAccepted;
        }

        const int remainingMs = timeoutMs - static_cast<int>(timer.elapsed());
        if (remainingMs <= 0) {
            result.status = IoStatus::Timeout;
            result.bytesTransferred = qMax<qint64>(0, acceptedBytes - _socket->bytesToWrite());
            result.errorMessage = QStringLiteral("TCP write timed out.");
            _socket->abort();
            return result;
        }

        if (!_socket->waitForBytesWritten(remainingMs)) {
            result = socketFailure(QStringLiteral("TCP write"),
                                   acceptedBytes - _socket->bytesToWrite());
            _socket->abort();
            return result;
        }
    }

    result.status = IoStatus::Success;
    result.bytesTransferred = acceptedBytes;
    return result;
}

IoResult NetworkInterface::read(qint64 maxBytes, int timeoutMs)
{
    if (timeoutMs <= 0) {
        return failure(IoStatus::Error,
                       QStringLiteral("Read timeout must be positive."));
    }

    if (maxBytes <= 0) {
        return failure(IoStatus::Error,
                       QStringLiteral("Read size must be positive."));
    }

    if (!_socket) {
        return failure(IoStatus::ConnectionLost,
                       QStringLiteral("TCP connection is not open."));
    }

    if (_socket->bytesAvailable() == 0 &&
        _socket->state() != QAbstractSocket::ConnectedState) {
        return failure(IoStatus::ConnectionLost,
                       QStringLiteral("TCP connection is not open."));
    }

    if (_socket->bytesAvailable() == 0 && !_socket->waitForReadyRead(timeoutMs)) {
        return socketFailure(QStringLiteral("TCP Read"));
    }

    IoResult result;

    // TCP does not preserve message boundaries, so this may be only a fragment.
    result.data = _socket->read(maxBytes);
    if (result.data.isEmpty()) {
        return socketFailure(QStringLiteral("TCP Read"));
    }

    result.status = IoStatus::Success;
    result.bytesTransferred = result.data.size();
    return result;
}


IoResult NetworkInterface::socketFailure(const QString& operation, qint64 bytesTransferred)
{
    IoResult result;
    result.bytesTransferred = qMax<qint64>(0, bytesTransferred);

    if (!_socket) {
        return failure(IoStatus::ConnectionLost,
                       QStringLiteral("%1 failed: TCP socket is not available.")
                           .arg(operation));
    }

    if (_socket->error() == QAbstractSocket::SocketTimeoutError) {
        result.status = IoStatus::Timeout;
    } else if (_socket->state() == QAbstractSocket::UnconnectedState ||
               _socket->error() == QAbstractSocket::RemoteHostClosedError ||
               _socket->error() == QAbstractSocket::ConnectionRefusedError) {
        result.status = IoStatus::ConnectionLost;
    } else {
        result.status = IoStatus::Error;
    }

    result.errorMessage = QStringLiteral("%1 failed: %2")
                              .arg(operation, _socket->errorString());
    return result;
}
