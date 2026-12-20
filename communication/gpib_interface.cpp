#include "gpib_interface.h"

#include <QElapsedTimer>
#include <QList>

namespace
{
// Serial communication baud rate.
const int prologixSerialBaudRate = 115200;

// Query the Prologix controller's firmware version.
const QByteArray prologixVersionCommand = QByteArrayLiteral("++ver\n");

// Set the GPIB address of the instrument.
const QString prologixAddressCommand = QStringLiteral("++addr %1\n");

// Instruct the controller to read data from the addressed instrument until EOI.
const QByteArray prologixReadCommand = QByteArrayLiteral("++read eoi\n");

// Return the addressed GPIB instrument to local (physical front-panel) control.
const QByteArray prologixLocalCommand = QByteArrayLiteral("++loc\n");

// Disable or enable saving configuration changes to non-volatile memory.
const QString prologixSaveConfigCommand = QStringLiteral("++savecfg %1\n");

// Set the controller mode (0: device, 1: controller).
const QString prologixModeCommand = QStringLiteral("++mode %1\n");

// Disable or enable automatic read-after-write.
const QString prologixAutoCommand = QStringLiteral("++auto %1\n");

// Disable or enable EOI assertion on the last byte sent to the instrument.
const QString prologixEoiCommand = QStringLiteral("++eoi %1\n");

// Set the GPIB message termination mode.
const QString prologixEosCommand = QStringLiteral("++eos %1\n");

// Disable or enable appending an EOT character to read responses.
const QString prologixEotEnableCommand = QStringLiteral("++eot_enable %1\n");

// Set the GPIB read timeout in milliseconds.
const QString prologixReadTimeoutCommand = QStringLiteral("++read_tmo_ms %1\n");

constexpr char ESC = '\x1B';

bool requiresEscape(char c)
{
    return c == '\r' || c == '\n' || c == ESC  || c == '+';
}

QByteArray encodeProgramMessage(const QByteArray& data)
{
    QByteArray encodedMessage;
    encodedMessage.reserve(data.size() * 2);
    for (int idx = 0; idx < data.size() - 1; ++idx) {
        char c = data.at(idx);
        if (requiresEscape(c)) {
            encodedMessage.append(ESC);
        }
        encodedMessage.append(c);
    }
    encodedMessage.append('\n');
    return encodedMessage;
}

qint64 originalBytesWritten(const QByteArray& data, qint64 encodedBytesWritten)
{
    qint64 encodedIdx = 0;
    qint64 originalCount = 0;
    for (int idx = 0; idx < data.size(); ++idx) {
        char c = data.at(idx);
        qint64 encodedSize = (idx != data.size() - 1 && requiresEscape(c)) ? 2 : 1;
        if (encodedIdx + encodedSize > encodedBytesWritten) {
            break;
        }

        encodedIdx += encodedSize;
        ++originalCount;
    }
    return originalCount;
}

}

void GPIBInterface::setEndpoint(const QString& portName, int gpibAddress)
{
    _portName = portName.trimmed();
    _gpibAddress = gpibAddress;
}


bool GPIBInterface::setConfig(const PrologixConfig& config, QString* errorMessage)
{
    if (_serialPort && _serialPort->isOpen()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral(
                "Cannot change configuration while the GPIB session is open.");
        }
        return false;
    }

    if (config.saveConfig < 0 || config.saveConfig > 1) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Save configuration must be 0 or 1.");
        }
        return false;
    }

    if (config.mode != 1) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Controller mode must be 1.");
        }
        return false;
    }

    if (config.autoRead != 0) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Automatic read must be disabled (0).");
        }
        return false;
    }

    if (config.eoi < 0 || config.eoi > 1) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("EOI must be 0 or 1.");
        }
        return false;
    }

    if (config.eos < 0 || config.eos > 3) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("EOS must be between 0 and 3.");
        }
        return false;
    }

    if (config.eotEnable < 0 || config.eotEnable > 1) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("EOT enable must be 0 or 1.");
        }
        return false;
    }

    if (config.readTimeoutMs < 1 || config.readTimeoutMs > 3000) {
        if (errorMessage) {
            *errorMessage = QStringLiteral(
                "Read timeout must be between 1 and 3000 ms.");
        }
        return false;
    }

    _config = config;

    if (errorMessage) {
        errorMessage->clear();
    }

    return true;
}


IoResult GPIBInterface::open(int timeoutMs)
{
    if (timeoutMs <= 0) {
        return failure(IoStatus::Error,
                       QStringLiteral("Connection timeout must be positive."));
    }

    if (_portName.isEmpty()) {
        return failure(IoStatus::Error,
                       QStringLiteral("Serial port name cannot be empty."));
    }

    if (_gpibAddress < 0 || _gpibAddress > 30) {
        return failure(IoStatus::Error,
                       QStringLiteral("GPIB address must be between 0 and 30"));
    }

    cleanup();

    _serialPort = std::make_unique<SerialPort>();
    IoResult result = _serialPort->open(_portName, prologixSerialBaudRate);

    if (result.status != IoStatus::Success) {
        cleanup();
        return result;
    }

    QElapsedTimer timer;
    timer.start();

    result = _serialPort->write(prologixVersionCommand, timeoutMs, timer);
    if (result.status != IoStatus::Success) {
        cleanup();
        return result;
    }

    QByteArray version;
    bool newlineReceived = false;
    while (version.size() < 256) {
        result = _serialPort->read(1, timeoutMs, timer);
        if (result.status != IoStatus::Success) {
            cleanup();
            return result;
        }

        if (result.data == QByteArrayLiteral("\n")) {
            newlineReceived = true;
            break;
        }

        version.append(result.data);
    }

    if (!newlineReceived) {
        cleanup();
        return failure(IoStatus::Error,
                       QStringLiteral("Prologix version response is too long."));
    }

    if (!version.trimmed().contains("Prologix GPIB-USB Controller")) {
        cleanup();
        return failure(IoStatus::Error,
                       QStringLiteral("Serial device is not a Prologix GPIB-USB controller: %1")
                            .arg(QString::fromLatin1(version.trimmed())));
    }

    result = configureController(timeoutMs, timer);

    if (result.status != IoStatus::Success) {
        cleanup();
        return result;
    }

    _readStarted = false;
    result.bytesTransferred = 0;
    return result;
}

IoResult GPIBInterface::close(int timeoutMs)
{
    IoResult result = success();

    if (timeoutMs <= 0) {
        result = failure(IoStatus::Error,
                         QStringLiteral("Disconnection timeout must be positive."));
    }
    else if (_serialPort && _serialPort->isOpen()) {
        QElapsedTimer timer;
        timer.start();

        result = _serialPort->write(prologixLocalCommand, timeoutMs, timer);
        if (result.status != IoStatus::Success) {
            result.errorMessage =
                QStringLiteral("Failed to return instrument to local control: %1")
                    .arg(result.errorMessage);
        }
    }

    cleanup();
    return result;
}

IoResult GPIBInterface::write(const QByteArray& data, int timeoutMs)
{
    if (timeoutMs <= 0) {
        return failure(IoStatus::Error,
                       QStringLiteral("Write timeout must be positive."));
    }

    if (!_serialPort || !_serialPort->isOpen()) {
        return failure(IoStatus::ConnectionLost,
                       QStringLiteral("GPIB session is not open."));
    }

    if (data.isEmpty()) {
        return success();
    }

    if (!data.endsWith('\n')) {
        return failure(IoStatus::Error,
                       QStringLiteral("Prologix requires one LF-terminated program message."));
    }

    QElapsedTimer timer;
    timer.start();
    IoResult result = _serialPort->write(encodeProgramMessage(data), timeoutMs, timer);
    result.bytesTransferred = originalBytesWritten(data, result.bytesTransferred);

    if (result.status != IoStatus::Success) {
        cleanup();
        return result;
    }

    _readStarted = false;
    return result;
}

IoResult GPIBInterface::read(qint64 maxBytes, int timeoutMs)
{
    if (timeoutMs <= 0) {
        return failure(IoStatus::Error,
                       QStringLiteral("Read timeout must be positive."));
    }

    if (maxBytes <= 0) {
        return failure(IoStatus::Error,
                       QStringLiteral("Read size must be positive."));
    }

    if (!_serialPort || !_serialPort->isOpen()) {
        return failure(IoStatus::ConnectionLost,
                       QStringLiteral("GPIB session is not open."));
    }

    QElapsedTimer timer;
    timer.start();

    while (true) {
        if (!_readStarted) {
            IoResult result = _serialPort->write(prologixReadCommand, timeoutMs, timer);
            if (result.status != IoStatus::Success) {
                cleanup();
                return result;
            }
            _readStarted = true;
        }

        const int remainingMs = timeoutMs - static_cast<int>(timer.elapsed());
        if (remainingMs <= 0) {
            cleanup();
            return failure(IoStatus::Timeout,
                           QStringLiteral("Prologix serial read timed out."));
        }

        int readDeadlineMs = static_cast<int>(timer.elapsed()) + _config.readTimeoutMs + 100;
        readDeadlineMs = qMin(timeoutMs, readDeadlineMs);

        IoResult result = _serialPort->read(maxBytes, readDeadlineMs, timer);
        if (result.status == IoStatus::Timeout) {
            const int remainingMs2 = timeoutMs - static_cast<int>(timer.elapsed());
            if (remainingMs2 > 0) {
                _readStarted = false;
                continue;
            }

            cleanup();
            return failure(IoStatus::Timeout,
                           QStringLiteral("Prologix serial read timed out."));
        }
        if (result.status != IoStatus::Success) {
            cleanup();
        }
        return result;

    }
}

void GPIBInterface::cleanup()
{
    if (_serialPort) {
        _serialPort->close();
        _serialPort.reset();
    }

    _readStarted = false;
}

IoResult GPIBInterface::configureController(int timeoutMs, QElapsedTimer& timer)
{
    const QList<QByteArray> configCommands{
        prologixSaveConfigCommand.arg(_config.saveConfig).toLatin1(),
        prologixModeCommand.arg(_config.mode).toLatin1(),
        prologixAddressCommand.arg(_gpibAddress).toLatin1(),
        prologixAutoCommand.arg(_config.autoRead).toLatin1(),
        prologixEoiCommand.arg(_config.eoi).toLatin1(),
        prologixEosCommand.arg(_config.eos).toLatin1(),
        prologixEotEnableCommand.arg(_config.eotEnable).toLatin1(),
        prologixReadTimeoutCommand.arg(_config.readTimeoutMs).toLatin1()
    };

    for (const QByteArray& command : configCommands) {
        IoResult result = _serialPort->write(command, timeoutMs, timer);
        if (result.status != IoStatus::Success) {
            return result;
        }
    }

    return success();
}
