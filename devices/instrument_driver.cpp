#include "instrument_driver.h"
// include instrument interface header file

InstrumentDriver::InstrumentDriver(
    std::unique_ptr<InstrumentInterface> instInterface, QObject *parent)
    : QObject(parent), _instInterface(std::move(instInterface))
{
}


InstrumentDriver::~InstrumentDriver() = default;

ConnectionState InstrumentDriver::connectionState() const
{
    return _connectionState;
}

enum class IoStatus
{
    Success,
    Timeout,
    ConnectionLost,
    Error
};


void InstrumentDriver::connectToInstrument(int timeoutMs)
{
    if (timeoutMs <= 0) {
        emit sigError(IoStatus::Error, "Connection timeout must be positive.");
        return;
    }

    if (_connectionState != ConnectionState::Disconnected) {
        emit sigError(IoStatus::Error, "Device is not disconnected.");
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
        emit sigError(IoStatus::Error, QStringLiteral("Device cannot disconnet in its current state."));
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
