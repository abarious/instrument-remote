#ifndef GPIB_INTERFACE_H
#define GPIB_INTERFACE_H

#include "instrument_interface.h"
#include "serialport.h"
#include <memory>

struct PrologixConfig
{
    int saveConfig = 0;
    int mode = 1;
    int autoRead = 0;
    int eoi = 1;
    int eos = 2;
    int eotEnable = 0;
    int readTimeoutMs = 3000;
};

class GPIBInterface : public InstrumentInterface
{
public:
    void setEndpoint(const QString& portName, int gpibAddress);
    bool setConfig(const PrologixConfig& config, QString* errorMessage = nullptr);

public:
    IoResult open(int timeoutMs) override;
    IoResult close(int timeoutMs) override;
    IoResult write(const QByteArray& data, int timeoutMs) override;
    IoResult read(qint64 maxBytes, int timeoutMs) override;

private:
    void cleanup();
    IoResult configureController(int timeoutMs, QElapsedTimer& timer);

private:
    bool _readStarted = false;
    int _gpibAddress = -1;
    QString _portName;
    PrologixConfig _config;
    std::unique_ptr<SerialPort> _serialPort;
};

#endif // GPIB_INTERFACE_H
