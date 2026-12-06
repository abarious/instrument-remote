#ifndef INSTRUMENT_DRIVER_H
#define INSTRUMENT_DRIVER_H

#include <QMetaType>
#include <QObject>
#include <memory>

class InstrumentInterface;
enum class IoStatus;
struct IoResult;
class QElapsedTimer;
class QTimer;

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
    virtual void refreshSettings();

signals:
    void sigConnectionStateChanged(ConnectionState state);
    void sigError(IoStatus status, const QString& message);
    void sigIdentityReady(const QString& identity);
    // void sigSettingsReady(const & settings);
    void sigRequestFinished();

protected:
    InstrumentInterface* instrumentInterface() const;
    void setConnectionState(ConnectionState state);

protected:
    virtual IoResult initialize(int timeoutMs);
    virtual IoResult sendCommand(const QByteArray& command, int timeoutMs);
    virtual IoResult queryLine(const QByteArray& command, QByteArray& response, int timeoutMs);

private:
    virtual IoResult checkErrors(
        const QByteArray& command,
        int timeoutMs,
        QElapsedTimer& timer);

    virtual IoResult communicate(
        const QByteArray& command,
        QByteArray* response,
        int maxReplyBytes,
        int timeoutMs,
        QElapsedTimer& timer,
        int expectedReplyLines=1);

    virtual IoResult performCommunication(
        const QByteArray& command,
        QByteArray* response,
        int maxReplyBytes,
        int timeoutMs);

private:
    virtual void invalidateStream();
    void scheduleReconnect();

private slots:
    void attemptReconnect();

private:
    std::unique_ptr<InstrumentInterface> _instInterface;
    ConnectionState _connectionState = ConnectionState::Disconnected;

    QTimer* _reconnectTimer = nullptr;
    bool    _autoReconnectEnabled = true;
};

#endif // INSTRUMENT_DRIVER_H
