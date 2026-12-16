#ifndef SERIALPORT_H
#define SERIALPORT_H

#include "io_result.h"

#include <QtSerialPort>
#include <memory>

class SerialPort
{
public:
    IoResult open(const QString& portName, int baudRate);
    IoResult close();

    IoResult write(const QByteArray& data, int timeoutMs);
    IoResult write(const QByteArray& data, int timeoutMs, QElapsedTimer& timer);

    IoResult read(qint64 maxBytes, int timeoutMs);
    IoResult read(qint64 maxBytes, int timeoutMs, QElapsedTimer& timer);

    bool isOpen() const;

private:
    IoResult serialFailure(const QString& operation, qint64 bytesTransferred = 0);

private:
    std::unique_ptr<QSerialPort> _serialPort;
};

#endif // SERIALPORT_H
