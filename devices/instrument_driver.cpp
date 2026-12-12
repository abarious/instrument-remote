#include "instrument_driver.h"
#include "common/common.h"
#include "communication/io_result.h"
#include "communication/instrument_interface.h"

#include <QElapsedTimer>
#include <QTimer>

InstrumentDriver::InstrumentDriver(
    std::unique_ptr<InstrumentInterface> instInterface, QObject *parent)
    : QObject(parent), _instInterface(std::move(instInterface))
{
    Q_ASSERT(_instInterface);

    _reconnectTimer = new QTimer(this);
    _reconnectTimer->setSingleShot(true);

    connect(_reconnectTimer, &QTimer::timeout, this, &InstrumentDriver::attemptReconnect);
}


InstrumentDriver::~InstrumentDriver() = default;

ConnectionState InstrumentDriver::connectionState() const
{
    return _connectionState;
}


void InstrumentDriver::connectToInstrument(int timeoutMs)
{
    if (timeoutMs <= 0) {
        emit sigError(IoStatus::Error, QStringLiteral("Connection timeout must be positive."));
        return;
    }

    if (_connectionState != ConnectionState::Disconnected) {
        emit sigError(IoStatus::Error, QStringLiteral("Device is not disconnected."));
        return;
    }

    // Enable automatic reconnection for this connection session.
    _autoReconnectEnabled = true;
    _reconnectTimer->stop();

    setConnectionState(ConnectionState::Connecting);

    IoResult result = _instInterface->open(timeoutMs);
    if (result.status != IoStatus::Success) {
        emit sigError(result.status, result.errorMessage);
        setConnectionState(ConnectionState::Disconnected);
        return;
    }

    result = initialize(timeoutMs);
    if (result.status != IoStatus::Success) {
        emit sigError(result.status, result.errorMessage);
        setConnectionState(ConnectionState::Disconnecting);

        IoResult closeResult = _instInterface->close(timeoutMs);
        if (closeResult.status != IoStatus::Success) {
            emit sigError(closeResult.status, closeResult.errorMessage);
            // return; // Remain Disconnecting
        }

        setConnectionState(ConnectionState::Disconnected);
        return;
    }

    setConnectionState(ConnectionState::Connected);
}

void InstrumentDriver::disconnectFromInstrument(int timeoutMs)
{
    if (timeoutMs <= 0) {
        emit sigError(IoStatus::Error, QStringLiteral("Disconnection timeout must be positive."));
        return;
    }

    if (_connectionState == ConnectionState::Connecting ||
        _connectionState == ConnectionState::Disconnecting) {
        emit sigError(IoStatus::Error, QStringLiteral("Device cannot disconncet in its current state."));
        return;
    }

    // Disable automatic reconnection after a manual disconnection
    _autoReconnectEnabled = false;
    _reconnectTimer->stop();

    if (_connectionState == ConnectionState::Disconnected) {
        return;
    }

    setConnectionState(ConnectionState::Disconnecting);

    IoResult result = _instInterface->close(timeoutMs);
    if (result.status != IoStatus::Success) {
        emit sigError(result.status, result.errorMessage);
    }
    setConnectionState(ConnectionState::Disconnected);
}

InstrumentInterface* InstrumentDriver::instrumentInterface() const
{
    return _instInterface.get();
}

void InstrumentDriver::setConnectionState(ConnectionState state)
{
    if (_connectionState == state) {
        return;
    }

    _connectionState = state;
    emit sigConnectionStateChanged(state);
}


IoResult InstrumentDriver::checkInstrumentErrors(
    int timeoutMs, QElapsedTimer& timer)
{
    const int maxErrors = 20;
    QStringList errors;

    for (int count = 0; count <= maxErrors; ++count) {

        QByteArray response;

        IoResult result = communicate(
            errorQueryCommand(), &response, 256, timeoutMs, timer);

        if (result.status != IoStatus::Success) {
            return result;
        }

        const int separator = response.indexOf(',');

        bool validNumber = false;
        const int errorNumber =
            response.left(separator).trimmed().toInt(&validNumber);

        const QString description =
            QString::fromLatin1(response.mid(separator + 1).trimmed());

        if (separator <= 0 || !validNumber ||
            (errorNumber != 0 && description.isEmpty())) {

            return failure(
                IoStatus::Error,
                QStringLiteral("Invalid instrument error response: %1")
                    .arg(QString::fromLatin1(response)));
        }

        // Zero means that the error queue is empty.
        if (errorNumber == 0) {

            if (errors.isEmpty()) {
                return success();
            }

            return failure(
                IoStatus::Error,
                QStringLiteral("Instrument errors: %1")
                    .arg(errors.join(QStringLiteral("; "))));
        }

        errors.append(QStringLiteral("%1: %2")
                          .arg(errorNumber)
                          .arg(description));
    }

    return failure(
        IoStatus::Error,
        QStringLiteral("Instrument error queue exceeded %1 entries: %2")
            .arg(maxErrors)
            .arg(errors.join(QStringLiteral("; "))));
}


IoResult InstrumentDriver::communicate(
    const QByteArray& command, QByteArray* response, int maxReplyBytes,
    int timeoutMs, QElapsedTimer& timer, int expectedReplyLines)
{

    if (response != nullptr) {
        response->clear();
    }

    // Validate communication parameters.
    if (timeoutMs <= 0 ||
        (response != nullptr &&
         (maxReplyBytes <= 0 || expectedReplyLines <= 0))) {
        return failure(IoStatus::Error, QStringLiteral("Invalid communication parameters."));
    }


    if (command.isEmpty() || command.contains('\r') || command.contains('\n')) {
        return failure(IoStatus::Error, QStringLiteral("")); /// TODO: write a message
    }

    const int writeTimeoutMs = remainingTime(timer, timeoutMs);
    if (writeTimeoutMs <= 0) {
        return failure(IoStatus::Timeout, QStringLiteral("Write timed out."));
    }

    const QByteArray message = command + '\n';
    IoResult result = _instInterface->write(message, writeTimeoutMs);
    if (result.status != IoStatus::Success || result.bytesTransferred != message.size()) {
        invalidateStream();
        if (result.status != IoStatus::Success) {
            return result;
        }
        return failure(IoStatus::Error, QStringLiteral("Message was only partly written"));
    }

    if (response == nullptr) {
        return success();
    }

    while (true) {
        const int readTimeoutMs = remainingTime(timer, timeoutMs);

        if (readTimeoutMs <= 0) {
            invalidateStream();
            return failure(IoStatus::Timeout, QStringLiteral("Reply timed out."));
        }

        const int remainingBytes = 1 + maxReplyBytes - response->size();
        result = _instInterface->read(remainingBytes , readTimeoutMs);

        if (result.status != IoStatus::Success) {
            invalidateStream();
            return result;
        }

        // if (result.data.isEmpty()) {
        //     invalidateStream();
        //     return failure(IoStatus::Error, QStringLiteral("No response data received."));
        // }

        response->append(result.data);
        if (response->size() > maxReplyBytes) {
            invalidateStream();
            return failure(IoStatus::Error, QStringLiteral("Reply exceeds maximum allowed size."));
        }

        if (response->size() == maxReplyBytes && !response->endsWith('\n')) {
            invalidateStream();
            return failure(IoStatus::Error,
                           QStringLiteral("Reply reached maximum size without a terminator."));
        }

        const int receivedLines = response->count('\n');
        if (receivedLines < expectedReplyLines) {
            continue;
        }
        if (receivedLines != expectedReplyLines || !response->endsWith('\n')) {
            invalidateStream();
            return failure(IoStatus::Error, QStringLiteral("Reply contains extra data."));
        }

        response->chop(1);
        if (response->endsWith('\r')) {
            response->chop(1);
        }

        QByteArray printableResponse = *response;
        printableResponse.replace("\r\n", "\n");
        printableResponse.replace('\n', ' ');

        if (!isAsciiLine(printableResponse)) {
            invalidateStream();
            return failure(IoStatus::Error, QStringLiteral("Reply is not printable ASCII."));
        }
        return success();
    }
}

IoResult InstrumentDriver::performCommunication(
    const QByteArray& command, QByteArray* response, int maxReplyBytes, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();

    IoResult result = communicate(command, response, maxReplyBytes, timeoutMs, timer);

    if (result.status != IoStatus::Success) {
        return result;
    }

    return checkInstrumentErrors(command, timeoutMs, timer);
}

void InstrumentDriver::invalidateStream()
{
    if (_connectionState != ConnectionState::Connected) {
        return;
    }

    setConnectionState(ConnectionState::Disconnecting);
    const IoResult result = _instInterface->close(1000);

    if (result.status != IoStatus::Success) {
        emit sigError(result.status, result.errorMessage);
    }

    setConnectionState(ConnectionState::Disconnected);

    scheduleReconnect();
}

void InstrumentDriver::scheduleReconnect()
{
    if (!_autoReconnectEnabled) {
        return;
    }

    if (_connectionState != ConnectionState::Disconnected) {
        return;
    }

    if (!_reconnectTimer->isActive()) {
        _reconnectTimer->start(2000);
    }
}

void InstrumentDriver::attemptReconnect()
{
    if (!_autoReconnectEnabled) {
        return;
    }

    if (_connectionState != ConnectionState::Disconnected) {
        return;
    }

    connectToInstrument(5000);

    scheduleReconnect();
}

IoResult InstrumentDriver::sendCommand(const QByteArray& command, int timeoutMs)
{
    return performCommunication(command, nullptr, 0, timeoutMs);
}

IoResult InstrumentDriver::queryLine(const QByteArray& command, QByteArray& response, int timeoutMs)
{
    return performCommunication(command, &response, 256, timeoutMs);
}
