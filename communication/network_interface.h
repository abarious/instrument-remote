#ifndef NETWORK_INTERFACE_H
#define NETWORK_INTERFACE_H

#include "instrument_interface.h"

#include <QTcpSocket>
#include <memory>

class NetworkInterface : InstrumentInterface
{
public:
    void setEndpoint(const QString& host, qint16 port);

    IoResult open(int timeoutMs) override;
    IoResult close(int timeoutMs) override;
    IoResult write(const QByteArray& data, int timeoutMs) override;
    IoResult read(qint64 maxBytes, int timeoutMs) override;

private:
    IoResult socketFailure(const QString& operation, qint64 bytesTransferred = 0);

    QString _host;
    qint16  _port = 5025;
    std::unique_ptr<QTcpSocket> _socket;
};

#endif // NETWORK_INTERFACE_H
