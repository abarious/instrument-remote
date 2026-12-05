#ifndef IO_RESULT_H
#define IO_RESULT_H

#include <QMetaType>

enum class IoStatus
{
    Success,
    Timeout,
    ConnectionLost,
    Error
};

Q_DECLARE_METATYPE(IoStatus)

struct IoResult
{
    IoStatus status = IoStatus::Error;
    qint64 bytesTransferred = 0;
    QByteArray data;
    QString errorMessage;
};

Q_DECLARE_METATYPE(IoResult)

inline IoResult failure(IoStatus status, const QString& message)
{
    IoResult result;
    result.status = status;
    result.errorMessage = message;
    return result;
}

inline IoResult success()
{
    IoResult result;
    result.status = IoStatus::Success;
    return result;
}

#endif // IO_RESULT_H
