#ifndef INSTRUMENT_DRIVER_H
#define INSTRUMENT_DRIVER_H

#include <QMetaType>
#include <QObject>
#include <memory>

class InstrumentInterface;
enum class IoStatus;
struct IoResult;

enum class ConnectionState
{
    Disconnected,
    Connecting,
    Connected,
    Disconnecting
};

Q_DECLARE_METATYPE(ConnectionState)

class InstrumentDriver : public QObject
{
    Q_OBJECT

public:
    explicit InstrumentDriver(std::unique_ptr<InstrumentInterface> instInterface,
                        QObject *parent = nullptr);

    ~InstrumentDriver() override;

    ConnectionState connectionState() const;

public slots:
    void connectToInstrument(int timeoutMs);
    void disconnectFromInstrument(int timeoutMs);

signals:
    void sigConnectionStateChanged(ConnectionState state);
    void sigError(IoStatus status, const QString& message);

protected:
    InstrumentInterface* instrumentInterface() const;
    virtual IoResult initialize(int timeoutMs) = 0;
    virtual IoResult sendCommand(const QByteArray& command, int timeoutMs);
    void setConnectionState(ConnectionState state);

private:
    std::unique_ptr<InstrumentInterface> _instInterface;
    ConnectionState _connectionState = ConnectionState::Disconnected;

};

#endif // INSTRUMENT_DRIVER_H
