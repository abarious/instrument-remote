#ifndef COMMON_H
#define COMMON_H

#include <QElapsedTimer>

inline int remainingTime(const QElapsedTimer& timer, int timeoutMs)
{
    return timeoutMs - static_cast<int>(timer.elapsed());
}

#endif // COMMON_H
