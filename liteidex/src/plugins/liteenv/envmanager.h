/**************************************************************************
** This file is part of LiteIDE
**
** Copyright (c) 2011-2019 LiteIDE. All rights reserved.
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
// Module: envmanager.h
// Creator: visualfc <visualfc@gmail.com>

#ifndef ENVMANAGER_H
#define ENVMANAGER_H

#include "liteenvapi/liteenvapi.h"

class Process;
class GoEnvManager;

class Env : public LiteApi::IEnv
{
    Q_OBJECT
public:
    Env(LiteApi::IApplication *app, QObject *parent);
    QProcessEnvironment &environment() override;
    QMap<QString, QString> goEnvMap() const override;
    void reload() override;

private:
    void updateEnvironment();
    void finished(int code, QProcess::ExitStatus status);

    LiteApi::IApplication *m_app;
    Process *m_query;
    QProcessEnvironment m_env;
    QMap<QString, QString> m_goEnv;
};

class EnvManager : public LiteApi::IEnvManager
{
    Q_OBJECT
public:
    explicit EnvManager(QObject *parent = nullptr);
    bool initWithApp(LiteApi::IApplication *app) override;
    LiteApi::IEnv *currentEnv() const override;
    QProcessEnvironment currentEnvironment() const override;
    void reloadCurrentEnv() override;

private:
    void notifyChanged();

    Env *m_env;
    GoEnvManager *m_goEnvManager;
};

#endif // ENVMANAGER_H
