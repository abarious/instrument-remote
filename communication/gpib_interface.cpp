#include "gpib_interface.h"

#include <QElapsedTimer>
#include <QList>

namespace
{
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
    IoResult result = _serialPort->open(_portName, 115200);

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
