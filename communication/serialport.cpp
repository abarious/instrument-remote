#include "serialport.h"

IoResult SerialPort::open(const QString& portName, int baudRate)
{
    if (portName.isEmpty()) {
        return failure(IoStatus::Error,
                       QStringLiteral("Serial port name cannot be empty."));
    }

    if (baudRate <= 0) {
        return failure(IoStatus::Error,
                       QStringLiteral("Baud rate must be positive."));
    }

    if (_serialPort && _serialPort->isOpen()) {
        return failure(IoStatus::Error,
                       QStringLiteral("Serial port is already open."));
    }

    _serialPort = std::make_unique<QSerialPort>(portName);

    if (!_serialPort->setBaudRate(baudRate) ||
        !_serialPort->setDataBits(QSerialPort::Data8) ||
        !_serialPort->setParity(QSerialPort::NoParity) ||
        !_serialPort->setStopBits(QSerialPort::OneStop) ||
        !_serialPort->setFlowControl(QSerialPort::NoFlowControl)) {

        IoResult result = serialFailure(QStringLiteral("Serial configuration"));
        _serialPort.reset();
        return result;
    }

    if (!_serialPort->open(QIODevice::ReadWrite)) {
        IoResult result = serialFailure(QStringLiteral("Serial port opening"));
        _serialPort.reset();
        return result;
    }

    if (!_serialPort->clear(QSerialPort::AllDirections)) {
        IoResult result = serialFailure(QStringLiteral("Serial buffer clearing"));
        _serialPort.reset();
        return result;
    }

    return success();
}


IoResult SerialPort::close() {

    if (_serialPort) {
        _serialPort->close();
        _serialPort.reset();
    }

    return success();
}

IoResult SerialPort::write(const QByteArray& data, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    return write(data, timeoutMs, timer);
}

IoResult SerialPort::write(const QByteArray& data, int timeoutMs, QElapsedTimer& timer)
{
    if (timeoutMs <= 0) {
        return failure(IoStatus::Error,
                       QStringLiteral("Write timeout must be positive."));
    }

    if (!_serialPort || !_serialPort->isOpen()) {
        return failure(IoStatus::ConnectionLost,
                       QStringLiteral("Serial port is not open"));
    }

    if (data.isEmpty()) {
        return success();
    }

    if (!timer.isValid()) {
        return failure(IoStatus::Error,
                       QStringLiteral("Elapsed timer has not been started."));
    }

    IoResult result;
    qint64 acceptedBytes = 0;
    while (acceptedBytes < data.size() || _serialPort->bytesToWrite() > 0) {
        if (acceptedBytes < data.size()) {
            const char* remainingData = data.constData() + acceptedBytes;
            const qint64 remainingBytes = data.size() - acceptedBytes;
            const qint64 bytesAccepted = _serialPort->write(remainingData, remainingBytes);

            if (bytesAccepted < 0) {
                result = serialFailure(QStringLiteral("Serial write"),
                                       acceptedBytes - _serialPort->bytesToWrite());
                _serialPort->close(); // or close();?
                return result;
            }

            if (bytesAccepted == 0) {
                result.status = IoStatus::Error;
                result.bytesTransferred = acceptedBytes;
                result.errorMessage = QStringLiteral("Serial write accepted no data.");
                _serialPort->close();
                return result;
            }

            acceptedBytes += bytesAccepted;
        }

        const int remainingMs = timeoutMs - static_cast<int>(timer.elapsed());
        if (remainingMs <= 0) {
            result.status = IoStatus::Timeout;
            result.bytesTransferred = qMax<qint64>(0, acceptedBytes - _serialPort->bytesToWrite());
            result.errorMessage = QStringLiteral("Serial write timed out.");
            _serialPort->close(); // or close();?
            return result;
        }

        if (!_serialPort->waitForBytesWritten(remainingMs)) {
            result = serialFailure(QStringLiteral("Serial write"),
                                   acceptedBytes - _serialPort->bytesToWrite());
            _serialPort->close(); // or close();?
            return result;
        }

    }

    result.status = IoStatus::Success;
    result.bytesTransferred = acceptedBytes;
    return result;
}

IoResult SerialPort::read(qint64 maxBytes, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    return read(maxBytes, timeoutMs, timer);
}

IoResult SerialPort::read(qint64 maxBytes, int timeoutMs, QElapsedTimer& timer)
{
    if (timeoutMs <= 0) {
        return failure(IoStatus::Error,
                       QStringLiteral("Read time out must be positive."));
    }

    if (maxBytes <= 0) {
        return failure(IoStatus::Error,
                       QStringLiteral("Read size must be positive."));
    }

    if (!timer.isValid()) {
        return failure(IoStatus::Error,
                       QStringLiteral("Elapsed timer has not been started."));
    }

    if (!isOpen()) {
        return failure(IoStatus::ConnectionLost,
                       QStringLiteral("Serial port is not open."));
    }

    const int remainingMs = timeoutMs - static_cast<int>(timer.elapsed());
    if (remainingMs <= 0) {
        return failure(IoStatus::Timeout,
                       QStringLiteral("Serial read timed out."));
    }

    if (_serialPort->bytesAvailable() == 0 &&
        !_serialPort->waitForReadyRead(remainingMs)) {

        if (!_serialPort->isOpen()) {
            return failure(IoStatus::ConnectionLost,
                           QStringLiteral("Serial port is no longer open"));
        }
        if (_serialPort->error() == QSerialPort::NoError) {
            return failure(IoStatus::Timeout,
                           QStringLiteral("Serial read timed out."));
        }
        return serialFailure(QStringLiteral("Serial read"));
    }

    IoResult result;
    result.data = _serialPort->read(maxBytes);
    if (result.data.isEmpty()) {
        if (!_serialPort->isOpen()) {
            return failure(IoStatus::ConnectionLost,
                           QStringLiteral("Serial port is no longer open"));
        }

        if (_serialPort->error() != QSerialPort::NoError) {
            return serialFailure(QStringLiteral("Serial read"));
        }

        return failure(IoStatus::Error,
                       QStringLiteral("Serial read returned no data."));
    }

    result.status = IoStatus::Success;
    result.bytesTransferred = result.data.size();
    return result;
}

bool SerialPort::isOpen() const {
    return _serialPort && _serialPort->isOpen();
}

IoResult SerialPort::serialFailure(const QString& operation, qint64 bytesTransferred)
{
    IoResult result;
    result.bytesTransferred = qMax<qint64>(0, bytesTransferred);

    if (!_serialPort) {
        return failure(IoStatus::ConnectionLost,
                       QStringLiteral("%1 failed: Serial port is not available.")
                            .arg(operation));
    }

    if (_serialPort->error() == QSerialPort::TimeoutError) {
        result.status = IoStatus::Timeout;
    } else if (_serialPort->error() == QSerialPort::ResourceError ||
               _serialPort->error() == QSerialPort::DeviceNotFoundError ||
               _serialPort->error() == QSerialPort::NotOpenError) {
        result.status = IoStatus::ConnectionLost;
    } else {
        result.status = IoStatus::Error;
    }

    result.errorMessage = QStringLiteral("%1 failed: %2")
                                .arg(operation, _serialPort->errorString());

    return result;
}
