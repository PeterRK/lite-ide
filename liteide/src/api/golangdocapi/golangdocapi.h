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
// Module: golangdocapi.h
// Creator: visualfc <visualfc@gmail.com>

#ifndef GOLANGDOCAPI_H
#define GOLANGDOCAPI_H

#include "liteapi/liteapi.h"

namespace LiteApi {

class IGolangDoc : public IObject
{
    Q_OBJECT
public:
    IGolangDoc(QObject *parent) : IObject(parent) {}
public slots:
    // A pdoc URL contains a Go import path or an absolute package directory.
    virtual void openUrl(const QUrl &url, const QVariant &addin = QVariant()) = 0;
    virtual void activeBrowser() = 0;
};

inline IGolangDoc *getGolangDoc(LiteApi::IApplication *app)
{
    return LiteApi::findExtensionObject<IGolangDoc*>(app,"LiteApi.IGolangDoc");
}

}

#endif //GOLANGDOCAPI_H

