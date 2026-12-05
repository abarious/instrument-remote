#ifndef INSTRUMENT_INTERFACE_H
#define INSTRUMENT_INTERFACE_H

#include "communication/io_result.h"
#include <QByteArray>

class InstrumentInterface
{
public:
    virtual ~InstrumentInterface() = default;

    virtual IoResult open(int timeoutMs) = 0;
    virtual IoResult close(int timeoutMs) = 0;
    virtual IoResult write(const QByteArray& data, int timeoutMs) = 0;
    virtual IoResult read(qint64 maxBytes, int timeoutMs) = 0;

    virtual IoResult beginTransaction(int timeoutMs)
    {
        Q_UNUSED(timeoutMs);
        IoResult result;
        result.status = IoStatus::Success;
        return result;
    }

    virtual void endTransaction()
    {
    }

};

#endif // INSTRUMENT_INTERFACE_H
