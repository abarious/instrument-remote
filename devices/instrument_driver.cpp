#include "instrument_driver.h"
#include "common/common.h"
#include "communication/io_result.h"
#include "communication/instrument_interface.h"

#include <QElapsedTimer>

InstrumentDriver::InstrumentDriver(
    std::unique_ptr<InstrumentInterface> instInterface, QObject *parent)
    : QObject(parent), _instInterface(std::move(instInterface))
{
    Q_ASSERT(_instInterface);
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
            return; // Remain Disconnecting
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

    if (_connectionState == ConnectionState::Disconnected) {
        return;
    }

    if (_connectionState != ConnectionState::Connected &&
        _connectionState != ConnectionState::Disconnecting) {
        emit sigError(IoStatus::Error, QStringLiteral("Device cannot disconncet in its current state."));
        return;
    }

    setConnectionState(ConnectionState::Disconnecting);

    IoResult result = _instInterface->close(timeoutMs);
    if (result.status != IoStatus::Success) {
        emit sigError(result.status, result.errorMessage);
        return;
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


IoResult InstrumentDriver::communicate(
    const QByteArray& command, QByteArray* response, int maxReplyBytes,
    int timeoutMs, QElapsedTimer& timer, int expectedRelpyLines)
{
    if (response != nullptr) {
        response->clear();
    }

    if (command.isEmpty() || command.contains('\r') || command.contains('\n')) {
        return failure(IoStatus::Error, QStringLiteral(""));
    }

    const int writeTimeoutMs = remainingTime(timer, timeoutMs);
    if (writeTimeoutMs <= 0) {
        return failure(IoStatus::Timeout, QStringLiteral(""));
    }

    const QByteArray message = command + '\n';
    IoResult result = _instInterface->write(message, writeTimeoutMs);
    if (result.status != IoStatus::Success || result.bytesTransferred != message.size()) {

    }
}

IoResult InstrumentDriver::performCommunication(
    const QByteArray& command, QByteArray* response,int timeoutMs, int responseMaxSize)
{
    QElapsedTimer timer;
    timer.start();

    IoResult result = communicate(command, response, responseMaxSize, timeoutMs, timer);

    if (result.status != IoStatus::Success) {
        return result;
    }

    return checkErrors(command, timeoutMs, timer);
}


IoResult InstrumentDriver::sendCommand(const QByteArray& command, int timeoutMs)
{
    return performCommunication(command, nullptr, 0, timeoutMs);
}

IoResult InstrumentDriver::queryLine(const QByteArray& command, QByteArray& response, int timeoutMs)
{
    return performCommunication(command, &response, 256, timeoutMs);
}
