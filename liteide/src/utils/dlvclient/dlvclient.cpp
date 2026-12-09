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
// Module: dlvclient.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "dlvclient.h"
#include <QTcpSocket>
#include <QHostAddress>
#include <QUrl>
#include <QDebug>

//lite_memory_check_begin
#if defined(WIN32) && defined(_MSC_VER) &&  defined(_DEBUG)
     #define _CRTDBG_MAP_ALLOC
     #include <stdlib.h>
     #include <crtdbg.h>
     #define DEBUG_NEW new( _NORMAL_BLOCK, __FILE__, __LINE__ )
     #define new DEBUG_NEW
#endif
//lite_memory_check_end

DlvClient::DlvClient(QObject *parent) : QObject(parent)
{
}

bool DlvClient::Connect(const QString &service)
{
    QUrl serviceUrl = QUrl::fromUserInput(service);
    QHostAddress serviceAddress(serviceUrl.host());
    QTcpSocket *tcpSocket = new QTcpSocket(this);
    int servicePort = serviceUrl.port() ? serviceUrl.port() : 5555;
    tcpSocket->connectToHost(serviceAddress, servicePort);
    if (!tcpSocket->waitForConnected(5000)) {
        qDebug("could not connect to host at %s:%d", serviceUrl.host().toLocal8Bit().data(),
               servicePort);
        return false;
    }
    m_dlv.reset(new QJsonRpcSocket(tcpSocket,this));
    return true;
}

bool DlvClient::Detach() const
{
    DetachIn in;
    in.Kill = true;
    DetachOut out;
    return callBlocked("Detach",&in,&out);
}

VariablePointer DlvClient::EvalVariable(const EvalScope &scope, const QString &expr, const LoadConfig &cfg) const
{
    EvalIn in;
    in.Scope = scope;
    in.Expr = expr;
    in.Cfg = cfg;
    EvalOut out;
    callBlocked("Eval",&in,&out);
    return out.pVariable;
}

DebuggerState DlvClient::GetState() const
{
    StateIn in;
    StateOut out;
    callBlocked("State",&in,&out);
    return out.State;
}

QList<Variable> DlvClient::ListLocalVariables(const EvalScope &scope, const LoadConfig &cfg) const
{
    ListLocalVarsIn in;
    in.Scope = scope;
    in.Cfg = cfg;
    ListLocalVarsOut out;
    callBlocked("ListLocalVars",&in,&out);
    return out.Variables;
}

QList<Register> DlvClient::ListRegisters(int threadID, bool includeFp) const
{
    ListRegistersIn in;
    in.ThreadID = threadID;
    in.IncludeFp = includeFp;
    ListRegistersOut out;
    callBlocked("ListRegisters",&in,&out);
    return out.Regs;
}

QList<Variable> DlvClient::ListFunctionArgs(const EvalScope &scope, const LoadConfig &cfg) const
{
    ListFunctionArgsIn in;
    in.Scope = scope;
    in.Cfg = cfg;
    ListFunctionArgsOut out;
    callBlocked("ListFunctionArgs",&in,&out);
    return out.Variables;
}

QList<Goroutine> DlvClient::ListGoroutines() const
{
    ListGoroutinesIn in;
    ListGoroutinesOut out;
    callBlocked("ListGoroutines",&in,&out);
    return out.Goroutines;
}

QList<Stackframe> DlvClient::Stacktrace(int goroutineId, int depth, const LoadConfig &cfg) const
{
    StacktraceIn in;
    in.Id = goroutineId;
    in.Depth = depth;
    in.Full = true;
    in.Cfg = cfg;
    StacktraceOut out;
    callBlocked("Stacktrace",&in,&out);
    return out.Locations;
}

QList<AsmInstruction> DlvClient::DisassemblePC(const EvalScope &scope, quint64 pc, AssemblyFlavour flavour) const
{
    DisassembleIn in;
    in.Scope = scope;
    in.StartPC = pc;
    in.EndPC = 0;
    in.Flavour = flavour;
    DisassembleOut out;
    callBlocked("Disassemble",&in,&out);
    return out.Disassemble;
}

bool DlvClient::callBlocked(const QString &method, const JsonDataIn *in, JsonDataOut *out) const
{
    QVariantMap param;
    in->toMap(param);
    QJsonRpcMessage request = QJsonRpcMessage::createRequest("RPCServer."+method, QJsonValue::fromVariant(param));

    constexpr int rpcTimeoutMs = 5000;
    QJsonRpcMessage response = m_dlv->sendMessageBlocking(request, rpcTimeoutMs);
    if (response.type() == QJsonRpcMessage::Error) {
        //qDebug("error(%d): %s", response.errorCode(), response.errorMessage().toLocal8Bit().data());//
        return false;
    }
    out->fromMap(response.result().toVariant().toMap());
    return true;
}
