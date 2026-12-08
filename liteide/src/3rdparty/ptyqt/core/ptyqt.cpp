#include "ptyqt.h"

#ifdef Q_OS_WIN
#include "conptyprocess.h"
#else
#include "unixptyprocess.h"
#endif

IPtyProcess *PtyQt::createPtyProcess()
{
#ifdef Q_OS_WIN
    return new ConPtyProcess();
#else
    return new UnixPtyProcess();
#endif
}
