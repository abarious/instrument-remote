#ifndef COMMON_H
#define COMMON_H

#include <QElapsedTimer>
#include <QByteArray>

inline int remainingTime(const QElapsedTimer& timer, int timeoutMs)
{
    return timeoutMs - static_cast<int>(timer.elapsed());
}

inline bool isAsciiLine(const QByteArray& line)
{
    for (char character : line)
    {
        const unsigned char value = static_cast<unsigned char>(character);
        if (value < 32 || value > 126)
        {
            return false;
        }
    }
    return true;
}

#endif // COMMON_H
