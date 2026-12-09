/**************************************************************************
** This file is part of LiteIDE
**
** Copyright (c) 2011-2017 LiteIDE. All rights reserved.
**
** This library is free software; you can redistribute it and/or
** modify it under the terms of the GNU Lesser General Public
** License as published by the Free Software Foundation; either
** version 2.1 of the License, or (at your option) any later version.
**
** This library is distributed in the hope that it will be useful,
** but WITHOUT ANY WARRANTY; without even the implied warranty of
** MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
** Lesser General Public License for more details.
**
** In addition, as a special exception,  that plugins developed for LiteIDE,
** are allowed to remain closed sourced and can be distributed under any license .
** These rights are included in the file LGPL_EXCEPTION.txt in this package.
**
**************************************************************************/
// Module: dlvclient.h
// Creator: visualfc <visualfc@gmail.com>

#ifndef DLVCLIENT_H
#define DLVCLIENT_H

#include <QObject>
#include <QScopedPointer>
#include "qjsonrpc/src/qjsonrpcsocket.h"
#include "dlvtypes.h"

class DlvClient : public QObject
{
    Q_OBJECT
public:
    DlvClient(QObject *parent);
    bool Connect(const QString &service);
    bool Detach() const;
    DebuggerState GetState() const;
    VariablePointer EvalVariable(const EvalScope &scope, const QString &expr, const LoadConfig &cfg) const;
    QList<Variable> ListLocalVariables(const EvalScope &scope, const LoadConfig &cfg) const;
    QList<Register> ListRegisters(int threadID, bool includeFp) const;
    QList<Variable> ListFunctionArgs(const EvalScope &scope, const LoadConfig &cfg) const;
    QList<Goroutine> ListGoroutines() const;
    QList<Stackframe> Stacktrace(int goroutineId, int depth, const LoadConfig &cfg) const;
    QList<AsmInstruction> DisassemblePC(const EvalScope &scope,quint64 pc, AssemblyFlavour flavour) const;
protected:
    bool callBlocked(const QString &method, const JsonDataIn *in, JsonDataOut *out) const;
protected:
    QScopedPointer<QJsonRpcSocket> m_dlv;
};

#endif // DLVCLIENT_H
