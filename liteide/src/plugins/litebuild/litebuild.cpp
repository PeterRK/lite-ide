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
// Module: litebuild.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "litebuild.h"
#include <cerrno>
#include "litebuild_global.h"
#include "buildmanager.h"
#include "liteapi/liteapi.h"
#include "liteapi/liteutil.h"
#include "liteapi/liteids.h"
#include "golangdocapi/golangdocapi.h"
#include "fileutil/fileutil.h"
#include "processex/processex.h"
#include "textoutput/textoutput.h"
#include "buildconfigdialog.h"
#include "litedebugapi/litedebugapi.h"
#include "liteeditorapi/liteeditorapi.h"
#include "qtc_texteditor/basetextdocumentlayout.h"
#include <QToolBar>
#include <QComboBox>
#include <QAction>
#include <QMenu>
#include <QDir>
#include <QFileInfo>
#include <QTextBlock>
#include "textcodec/textcodec.h"
#include <QProcessEnvironment>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QCheckBox>
#include <QToolButton>
#include <QTime>
#include <QRegularExpression>
#include <QDebug>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
//lite_memory_check_begin
#if defined(WIN32) && defined(_MSC_VER) &&  defined(_DEBUG)
     #define _CRTDBG_MAP_ALLOC
     #include <stdlib.h>
     #include <crtdbg.h>
     #define DEBUG_NEW new( _NORMAL_BLOCK, __FILE__, __LINE__ )
     #define new DEBUG_NEW
#endif
//lite_memory_check_end
/*
### liteide app info

    LITEIDE_BIN_DIR
    LITEIDE_RES_DIR

### build dir info

    BUILD_DIR_PATH
    BUILD_DIR_NAME
    BUILD_DIR_BASENAME

### editor file info

    EDITOR_FILE_PATH
    EDITOR_FILE_NAME
    EDITOR_FILE_BASENAME
    EDITOR_FILE_SUFFIX

### editor dir info

    EDITOR_DIR_PATH
    EDITOR_DIR_NAME
    EDITOR_DIR_BASENAME
*/

enum {
    INPUT_ACTION = 0,
    INPUT_COMMAND = 1
};

enum {
    ID_CODEC = 2,
    ID_INPUTTYPE = 6, //action - 0, command - 1
    ID_NAVIGATE = 7,
    ID_REGEXP = 8,
    ID_ACTIONID = 9,
    ID_TAKEALL = 10,
    ID_ACTIVATEOUTPUT_CHECK = 11
};

struct BuildBarInfo {
    BuildBarInfo() : build(0), buildMenu(0)
    {
    }
    ~BuildBarInfo()
    {
        if (buildMenu) {
            buildMenu->deleteLater();
        }
    }
    LiteApi::IBuild *build;
    QMenu           *buildMenu;
    QList<QAction*>  toolbarActions;
    QList<QAction*>  submenuActions;
};

LiteBuild::LiteBuild(LiteApi::IApplication *app, QObject *parent) :
    LiteApi::ILiteBuild(parent),
    m_liteApp(app),
    m_buildManager(new BuildManager(this)),
    m_build(0)
{
    m_bLockBuildRoot = false;
    m_bFirstRunOutput = false;
    m_nullMenu = new QMenu;
    if (m_buildManager->initWithApp(m_liteApp)) {
        m_buildManager->load(m_liteApp->resourcePath()+"/litebuild");
        m_liteApp->extension()->addObject("LiteApi.IBuildManager",m_buildManager);
    }    
    m_bProjectBuild = false;

    m_buildToolBar = m_liteApp->actionManager()->insertToolBar(ID_TOOLBAR_BUILD,tr("Build Toolbar"));
    m_liteApp->actionManager()->insertViewMenu(LiteApi::ViewMenuToolBarPos,m_buildToolBar->toggleViewAction());

    m_buildMenu = m_liteApp->actionManager()->loadMenu(ID_MENU_BUILD);
    //m_liteApp->actionManager()->insertViewMenu(LiteApi::ViewMenuToolBarPos,m_toolBar->toggleViewAction());

    LiteApi::IActionContext *actionContext = m_liteApp->actionManager()->getActionContext(this,"Build");

    m_configAct = new QAction(QIcon("icon:litebuild/images/config.png"),tr("Build Configuration..."),this);
    actionContext->regAction(m_configAct,"Config","");

    m_checkBoxLockBuild = new QCheckBox;

    m_buildToolBar->addWidget(m_checkBoxLockBuild);
    m_buildToolBar->addSeparator();

    m_process = new ProcessEx(this);
    m_terminateTimer.setSingleShot(true);
    m_killTimer.setSingleShot(true);
    connect(&m_terminateTimer, &QTimer::timeout, this, [this] {
        if (m_process->isStop()) return;
        m_killTimer.start(100);
        m_process->terminate();
    });
    connect(&m_killTimer, &QTimer::timeout, m_process, &QProcess::kill);

    m_output = new TextOutput(m_liteApp);
    m_output->setFilterTermColor(true);
    m_output->setTerminalInput(true);

    m_stopAct = new QAction(tr("Stop Action"),this);
    m_stopAct->setIcon(QIcon("icon:litebuild/images/stopaction.png"));
    actionContext->regAction(m_stopAct,"Stop","");

    m_clearAct = new QAction(tr("Clear Output"),this);
    m_clearAct->setIcon(QIcon("icon:images/cleanoutput.png"));
    actionContext->regAction(m_clearAct,"ClearOutput","");

    m_fmctxExecuteFileAct = new QAction(tr("Execute File"),this);
    connect(m_fmctxExecuteFileAct,SIGNAL(triggered()),this,SLOT(fmctxExecuteFile()));

    m_fmctxDebugFileAct = new QAction(tr("Debug File"),this);
    connect(m_fmctxDebugFileAct,SIGNAL(triggered()),this,SLOT(fmctxDebugFile()));

    m_fmctxGoLockBuildAct = new QAction(tr("Lock Build Path"),this);

    m_fmctxGoBuildConfigAct = new QAction(tr("Build Path Configuration"),this);

    m_fmctxGoToolMenu = new QMenu("Go Tool");
    m_fmctxNoGoToolMenu = new QMenu("Go Tool");

    m_fmctxGoBuildAct = new QAction("Go Build",this);
    m_fmctxGoBuildAct->setData("build $(BUILDARGS)");

    m_fmctxGoBuildAllAct = new QAction("Go Build All",this);
    m_fmctxGoBuildAllAct->setData("build $(BUILDARGS) ./...");

    m_fmctxGoInstallAct = new QAction("Go Install",this);
    m_fmctxGoInstallAct->setData("install $(INSTALLARGS)");

    m_fmctxGoInstallAllAct = new QAction("Go Install All",this);
    m_fmctxGoInstallAllAct->setData("install $(INSTALLARGS) ./...");

    m_fmctxGoTestAct = new QAction("Go Test",this);
    m_fmctxGoTestAct->setData("test $(TESTARGS)");

    m_fmctxGoTestAllAct = new QAction("Go Test All",this);
    m_fmctxGoTestAllAct->setData("test $(TESTARGS) ./...");

    m_fmctxGoCleanAct = new QAction("Go Clean",this);
    m_fmctxGoCleanAct->setData("clean -x");

    m_fmctxGoCleanAllAct = new QAction("Go Clean All",this);
    m_fmctxGoCleanAllAct->setData("clean -x ./...");


    m_fmctxGoVetAct = new QAction("Go Vet",this);
    m_fmctxGoVetAct->setData("vet $(VETARGS)");

    m_fmctxGoFmtAct = new QAction("GoFmt",this);

    m_fmctxGodocAct = new QAction(tr("View Package Documentation"),this);

    m_fmctxGoToolMenu->addAction(m_fmctxGoBuildAct);
    m_fmctxGoToolMenu->addAction(m_fmctxGoBuildAllAct);
    m_fmctxGoToolMenu->addSeparator();
    m_fmctxGoToolMenu->addAction(m_fmctxGoInstallAct);
    m_fmctxGoToolMenu->addAction(m_fmctxGoInstallAllAct);
    m_fmctxGoToolMenu->addSeparator();
    m_fmctxGoToolMenu->addAction(m_fmctxGoTestAct);
    m_fmctxGoToolMenu->addAction(m_fmctxGoTestAllAct);
    m_fmctxGoToolMenu->addSeparator();
    m_fmctxGoToolMenu->addAction(m_fmctxGoCleanAct);
    m_fmctxGoToolMenu->addAction(m_fmctxGoCleanAllAct);
    m_fmctxGoToolMenu->addSeparator();
    m_fmctxGoToolMenu->addAction(m_fmctxGoVetAct);
    m_fmctxGoToolMenu->addSeparator();
    m_fmctxGoToolMenu->addAction(m_fmctxGoFmtAct);

//    m_fmctxNoGoToolMenu->addAction(m_fmctxGoBuildAllAct);
    m_fmctxNoGoToolMenu->addAction(m_fmctxGoInstallAllAct);
    m_fmctxNoGoToolMenu->addAction(m_fmctxGoTestAllAct);
    m_fmctxNoGoToolMenu->addAction(m_fmctxGoCleanAllAct);

    connect(m_fmctxGoLockBuildAct,SIGNAL(triggered()),this,SLOT(fmctxGoLockBuild()));
    connect(m_fmctxGoBuildConfigAct,SIGNAL(triggered()),this,SLOT(fmctxGoBuildConfigure()));
    connect(m_fmctxGoBuildAct,SIGNAL(triggered()),this,SLOT(fmctxGoTool()));
    connect(m_fmctxGoBuildAllAct,SIGNAL(triggered()),this,SLOT(fmctxGoTool()));
    connect(m_fmctxGoInstallAct,SIGNAL(triggered()),this,SLOT(fmctxGoTool()));
    connect(m_fmctxGoInstallAllAct,SIGNAL(triggered()),this,SLOT(fmctxGoTool()));
    connect(m_fmctxGoTestAct,SIGNAL(triggered()),this,SLOT(fmctxGoTool()));
    connect(m_fmctxGoTestAllAct,SIGNAL(triggered()),this,SLOT(fmctxGoTool()));
    connect(m_fmctxGoCleanAct,SIGNAL(triggered()),this,SLOT(fmctxGoTool()));
    connect(m_fmctxGoCleanAllAct,SIGNAL(triggered()),this,SLOT(fmctxGoTool()));
    connect(m_fmctxGoVetAct,SIGNAL(triggered()),this,SLOT(fmctxGoTool()));

    connect(m_fmctxGoFmtAct,SIGNAL(triggered()),this,SLOT(fmctxGofmt()));
    connect(m_fmctxGodocAct,SIGNAL(triggered(bool)),this,SLOT(fmctxGodoc()));

    connect(m_stopAct,SIGNAL(triggered()),this,SLOT(stopAction()));
    connect(m_clearAct,SIGNAL(triggered()),m_output,SLOT(clear()));

    m_buildMenu->addAction(m_configAct);
    m_buildMenu->addSeparator();
    m_buildMenu->addAction(m_stopAct);
    m_buildMenu->addSeparator();

    applyOption(LITEBUILD_OPTION);
    m_outputAct = m_liteApp->toolWindowManager()->addToolWindow(Qt::BottomDockWidgetArea,
                                                                m_output,"BuildOutput",
                                                                tr("Build Output"),
                                                                false,
                                                                QList<QAction*>() << m_stopAct << m_clearAct);

    connect(m_liteApp->optionManager(),SIGNAL(applyOption(QString)),this,SLOT(applyOption(QString)));
    connect(m_liteApp->editorManager(),SIGNAL(editorCreated(LiteApi::IEditor*)),this,SLOT(editorCreated(LiteApi::IEditor*)));
    connect(m_liteApp->editorManager(),SIGNAL(currentEditorChanged(LiteApi::IEditor*)),this,SLOT(currentEditorChanged(LiteApi::IEditor*)));
    connect(m_process,SIGNAL(extOutput(QByteArray,bool)),this,SLOT(extOutput(QByteArray,bool)));
    connect(m_process,SIGNAL(extFinish(bool,int,QString)),this,SLOT(extFinish(bool,int,QString)));
    connect(m_output,SIGNAL(dbclickEvent(QTextCursor)),this,SLOT(dbclickBuildOutput(QTextCursor)));
    connect(m_output,SIGNAL(enterText(QString)),this,SLOT(enterTextBuildOutput(QString)));
    connect(m_output,SIGNAL(tabText(QString)),this,SLOT(enterTextBuildOutput(QString)));
    connect(m_output,SIGNAL(keyUpdown(int)),this,SLOT(keyUpdownBuildOutput(int)));
    connect(m_configAct,SIGNAL(triggered()),this,SLOT(config()));
    connect(m_liteApp->fileManager(),SIGNAL(aboutToShowFolderContextMenu(QMenu*,LiteApi::FILESYSTEM_CONTEXT_FLAG,QFileInfo,QString)),this,SLOT(aboutToShowFolderContextMenu(QMenu*,LiteApi::FILESYSTEM_CONTEXT_FLAG,QFileInfo,QString)));
    connect(m_checkBoxLockBuild,SIGNAL(toggled(bool)),this,SLOT(lockBuildRoot(bool)));

    m_liteAppInfo.insert("LITEIDE_ROOT_PATH",m_liteApp->rootPath());
    m_liteAppInfo.insert("LITEIDE_APP_PATH",m_liteApp->applicationPath());
    m_liteAppInfo.insert("LITEIDE_RES_PATH",m_liteApp->resourcePath());
    m_liteAppInfo.insert("LITEIDE_PLUGIN_PATH",m_liteApp->pluginPath());
    m_liteAppInfo.insert("LITEIDE_TOOL_PATH",m_liteApp->toolPath());
    m_liteAppInfo.insert("LITEIDE_DEBUG_GCFLAGS","-gcflags=\"all=-N -l\"");

    m_liteApp->extension()->addObject("LiteApi.ILiteBuild",this);

    foreach(LiteApi::IBuild *build, m_buildManager->buildList()) {
        connect(build,SIGNAL(buildAction(LiteApi::IBuild*,LiteApi::BuildAction*)),this,SLOT(execBuildAction(LiteApi::IBuild*,LiteApi::BuildAction*)));
        QList<QAction*> actionList;
        foreach(QAction *act, build->actions()) {
            QMenu *subMenu = act->menu();
            if (subMenu) {
                actionList.append(subMenu->actions());
            } else {
                actionList.append(act);
            }
        }
        foreach(QAction *act, actionList) {
            QStringList shortcuts;
            foreach(QKeySequence key, act->shortcuts()) {
                shortcuts.append(key.toString());
            }
            actionContext->regAction(act,act->objectName(),shortcuts.join(";"));
        }
    }    

    connect(LiteApi::getEnvManager(m_liteApp), &LiteApi::IEnvManager::currentEnvChanged,
            this, &LiteBuild::currentEnvChanged);
}

LiteBuild::~LiteBuild()
{
    qDeleteAll(m_buildBarInfoMap);
    cancelPendingBuild();
    disconnect(m_process, nullptr, this, nullptr);
    if (!m_process->isStop()) m_process->kill();
    delete m_output;
    if (!m_nullMenu->parent()) {
        delete m_nullMenu;
    }
    delete m_fmctxGoToolMenu;
    delete m_fmctxNoGoToolMenu;
}

bool LiteBuild::execGoCommand(const QStringList &args, const QString &workDir, bool waitFinish)
{
    cancelPendingBuild();
    m_process->stopAndWait(100,2000);
    m_process->setWorkingDirectory(workDir);
    QProcessEnvironment env = LiteApi::getGoEnvironment(m_liteApp);
    QString gocmd = FileUtil::lookupGoBin("go",m_liteApp,env,false);
    if (gocmd.isEmpty()) {
        return false;
    }
    this->execCommand(gocmd,args.join(" "),workDir);
    if (!waitFinish) {
        return true;
    }
    if (!m_process->waitForFinished(30000)) {
        m_process->kill();
        return false;
    }
    return m_process->exitCode() == 0;
}


QString LiteBuild::envValue(LiteApi::IBuild *build, const QString &value)
{
    QString buildFilePath;
    if (m_buildRootPath.isEmpty()) {
        LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
        if (editor) {
            QString filePath = editor->filePath();
            if (!filePath.isEmpty()) {
                buildFilePath = QFileInfo(filePath).path();
            }
        }
    } else {
        buildFilePath = m_buildRootPath;
    }

    QMap<QString,QString> env = buildEnvMap(build,buildFilePath);
    QProcessEnvironment sysenv = LiteApi::getGoEnvironment(m_liteApp);
    return this->envToValue(value,env,sysenv);
}

QString LiteBuild::buildPathEnvValue(IBuild *build, const QString &buildFilePath, const QString &value)
{
    if (!build) {
        return value;
    }

    QMap<QString,QString> env = buildEnvMap(build,buildFilePath);
    QProcessEnvironment sysenv = LiteApi::getGoEnvironment(m_liteApp);
    return this->envToValue(value,env,sysenv);

}

QString LiteBuild::envToValue(const QString &value,const QMap<QString,QString> &liteEnv,const QProcessEnvironment &env)
{
    QString v = value;
    QMapIterator<QString,QString> i(liteEnv);
    while(i.hasNext()) {
        i.next();
        v.replace("$("+i.key()+")",i.value());
    }
    const QRegularExpression rx("\\$\\((\\w+)\\)", QRegularExpression::UseUnicodePropertiesOption);
    QStringList list;
    auto variables = rx.globalMatch(v);
    while (variables.hasNext()) {
        list << variables.next().captured(1);
    }

    foreach (QString str, list) {
         if (env.contains(str)) {
            v.replace("$("+str+")",env.value(str));
        }
    }
    return v;
}

QString LiteBuild::buildTag() const
{
    return m_buildRootPath;
}

LiteApi::IBuildManager *LiteBuild::buildManager() const
{
    return m_buildManager;
}

void LiteBuild::appendOutput(const QString &str, const QBrush &brush, bool active, bool updateExistsTextColor)
{
    if (updateExistsTextColor) {
        m_output->updateExistsTextColor();
    }
    if (active) {
        m_outputAct->setChecked(true);
    }
    m_output->append(str,brush);
}

void LiteBuild::config()
{
    if (!m_build) {
        return;
    }

    BuildConfigDialog dlg(m_liteApp, m_liteApp->mainWindow());
    dlg.setBuild(m_build,m_buildRootPath);

    dlg.exec();
}

void LiteBuild::aboutToShowFolderContextMenu(QMenu *menu, LiteApi::FILESYSTEM_CONTEXT_FLAG flag, const QFileInfo &info,const QString &context)
{
    m_fmctxInfo = info;
    if (flag == LiteApi::FILESYSTEM_FILES) {
        QString cmd = FileUtil::lookPathInDir(info.fileName(),info.path());
        if (!cmd.isEmpty()) {
            QAction *act = 0;
            if (!menu->actions().isEmpty()) {
                act = menu->actions().at(0);
            }
            menu->insertAction(act,m_fmctxExecuteFileAct);
            bool hasGo = false;
            foreach(QFileInfo info, QDir(info.path()).entryInfoList(QDir::Files)) {
                if (info.suffix() == "go") {
                    hasGo = true;
                    break;
                }
            }
            if (hasGo) {
                menu->insertAction(act,m_fmctxDebugFileAct);
            }
            menu->insertSeparator(act);
        }
    } else if (flag == LiteApi::FILESYSTEM_FOLDER || flag == LiteApi::FILESYSTEM_ROOTFOLDER) {
#ifdef Q_OS_MAC
        if (m_fmctxInfo.isBundle()) {
            return;
        }
#endif
        bool hasGo = false;
        bool hasTest = false;
        foreach(QFileInfo info, QDir(info.filePath()).entryInfoList(QDir::Files)) {
            if (info.fileName().endsWith("_test.go")) {
                hasGo = true;
                hasTest = true;
                break;
            }
            if (info.suffix() == "go") {
                hasGo = true;
            }
        }
        if (hasGo) {
            QAction *act = 0;
            if (!menu->actions().isEmpty()) {
                act = menu->actions().at(0);
            }
            menu->insertAction(act,m_fmctxGoLockBuildAct);
            menu->insertAction(act,m_fmctxGoBuildConfigAct);
            menu->insertSeparator(act);            
            //m_fmctxGoTestAct->setEnabled(hasTest);
            menu->insertMenu(act,m_fmctxGoToolMenu);

            LiteApi::IGolangDoc *doc = LiteApi::findExtensionObject<LiteApi::IGolangDoc*>(m_liteApp,"LiteApi.IGolangDoc");
            if (doc) {
                menu->insertSeparator(act);
                menu->insertAction(act,m_fmctxGodocAct);
            }
            menu->insertSeparator(act);
        } else {
            QAction *act = 0;
            if (!menu->actions().isEmpty()) {
                act = menu->actions().at(0);
            }
            menu->insertSeparator(act);
            menu->insertMenu(act,m_fmctxNoGoToolMenu);
        }
    }
}

void LiteBuild::fmctxExecuteFile()
{
    QString cmd = FileUtil::lookPathInDir(m_fmctxInfo.fileName(),m_fmctxInfo.path());
    if (!cmd.isEmpty()) {
        runAfterStop([this, cmd, directory = m_fmctxInfo.path()] {
            execCommand(cmd, {}, directory, true, true, false);
        });
    }
}

void LiteBuild::fmctxDebugFile()
{
    QString cmd = FileUtil::lookPathInDir(m_fmctxInfo.fileName(),m_fmctxInfo.path());
    if (!cmd.isEmpty()) {
        LiteApi::ILiteDebug *debug = LiteApi::getLiteDebug(m_liteApp);
        if (debug) {
            debug->startDebug(m_fmctxInfo.fileName(),"",m_fmctxInfo.path());
        }
    }
}

void LiteBuild::fmctxGoLockBuild()
{
    QString buildPath = m_fmctxInfo.filePath();
    this->lockBuildRootByMimeType(buildPath,"text/x-gosrc");
}

void LiteBuild::fmctxGoBuildConfigure()
{
    QString buildPath = m_fmctxInfo.filePath();
    //this->lockBuildRootByMimeType(buildPath,"text/x-gosrc");

    LiteApi::IBuild *build = m_buildManager->findBuild("text/x-gosrc");
    if (!build) {
        m_liteApp->appendLog("LiteBuild","not found LiteApi::IBuild interface by mime type text/x-gosrc");
        return;
    }

    BuildConfigDialog dlg(m_liteApp, m_liteApp->mainWindow());
    dlg.setBuild(build,buildPath);

    dlg.exec();
}

void LiteBuild::fmctxGoTool()
{
    QAction *act = (QAction*)sender();
    if (!act) {
        return;
    }
    LiteApi::IBuild *build = m_buildManager->findBuild("text/x-gosrc");
    if (!build) {
        m_liteApp->appendLog("litebuild","not found LiteApi::IBuild interface by mime type text/x-gosrc",true);
        return;
    }


    QString args = act->data().toString();
    QMap<QString,QString> env = buildEnvMap(build,m_fmctxInfo.filePath());
    QProcessEnvironment sysenv = LiteApi::getGoEnvironment(m_liteApp);
    QString cmd = FileUtil::lookupGoBin("go",m_liteApp,sysenv,false);
    args = this->envToValue(args,env,sysenv);

    if (!cmd.isEmpty() && m_liteApp->editorManager()->saveAllEditors()) {
        runAfterStop([this, cmd, args, directory = m_fmctxInfo.filePath()] {
            execCommand(cmd, args, directory, true, true, true, false);
        });
    }
}

void LiteBuild::fmctxGofmt()
{
    const QString directory = m_fmctxInfo.filePath();
    const auto env = LiteApi::getCustomGoEnvironment(m_liteApp, directory);
    const QString gofmt = FileUtil::lookupGoSdkBin("gofmt", env);
    if (gofmt.isEmpty()) {
        m_liteApp->appendLog("LiteBuild", "Cannot find gofmt in the Go SDK or PATH", true);
        return;
    }

    if (!m_liteApp->editorManager()->saveAllEditors()) {
        return;
    }
    runAfterStop([this, gofmt, directory] {
        execCommand(gofmt, "-l -w .", directory, true, true, true, false);
    });
}

void LiteBuild::fmctxGodoc()
{
    QString path = m_fmctxInfo.filePath();
    LiteApi::IGolangDoc *doc = LiteApi::findExtensionObject<LiteApi::IGolangDoc*>(m_liteApp,"LiteApi.IGolangDoc");
    if (doc) {
        QUrl url;
        url.setScheme("pdoc");
        url.setPath(path);
        doc->openUrl(url);
        doc->activeBrowser();
    }
}

void LiteBuild::applyOption(const QString &option)
{
    if (option == LITEBUILD_OPTION) {
        auto *settings = m_liteApp->settings();
        m_bOutputAutoClear = settings->value(LITEBUILD_OUTPUTAUTOCLEAR, true).toBool();
        m_output->setLineWrap(settings->value(LITEBUILD_OUTPUTLINEWRAP, false).toBool());
        m_output->setAutoPosCursor(settings->value(LITEBUILD_OUTPUTAUTOPOSCURSOR, true).toBool());
    }
}

void LiteBuild::lockBuildRoot(bool b)
{
    m_bLockBuildRoot = b;
    if (!b) {
        this->currentEditorChanged(m_liteApp->editorManager()->currentEditor());
    }
}

bool LiteBuild::isLockBuildRoot() const
{
    return m_bLockBuildRoot;
}

QString LiteBuild::currentBuildPath() const
{
    return m_buildRootPath;
}

void LiteBuild::currentEnvChanged(LiteApi::IEnv*)
{
    m_process->setProcessEnvironment(LiteApi::getGoEnvironment(m_liteApp));
}

QMap<QString,QString> LiteBuild::liteideEnvMap() const
{
    QMap<QString,QString> env = m_liteAppInfo;
    env.insert(m_buildInfo);
    env.insert(m_editorInfo);
    return env;
}

LiteApi::TargetInfo LiteBuild::getTargetInfo()
{
    LiteApi::TargetInfo info;
    if (!m_build) {
        return info;
    }
    QList<BuildTarget*> lists = m_build->targetList();
    if (!lists.isEmpty()) {
        BuildTarget *target = lists.first();

        QMap<QString,QString> env = buildEnvMap(m_build,m_buildRootPath);
        QProcessEnvironment sysenv = LiteApi::getGoEnvironment(m_liteApp);
        info.buildRootPath = m_buildRootPath;
        info.targetName = this->envToValue(target->cmd(),env,sysenv);
        info.debugName = this->envToValue(target->debug(),env,sysenv);
        info.buildArgs = this->envToValue(target->buildArgs(),env,sysenv);
        info.targetArgs = this->envToValue(target->args(),env,sysenv);
        info.targetWorkDir = this->envToValue(target->work(),env,sysenv);
    }
    return info;
}

struct GoBuildArguments
{
    QStringList packageFlags;
    bool hasOperands = false;
};

static std::optional<GoBuildArguments> parseGoBuildArguments(const QStringList &arguments);

QMap<QString,QString> LiteBuild::buildEnvMap(LiteApi::IBuild *build, const QString &buildFilePath) const
{
    QMap<QString,QString> env = liteideEnvMap();
    if (!build) {
        return env;
    }
    QString customkey;
    if (!buildFilePath.isEmpty()) {
        customkey = "litebuild-custom/"+buildFilePath;
    }
    QString configkey = "litebuild-config/"+build->id();
    foreach(LiteApi::BuildConfig *cf, build->configList()) {
        QString name = cf->name();
        QString value = cf->value();
        if (!configkey.isEmpty()) {
            value = m_liteApp->settings()->value(configkey+"#"+cf->id(),value).toString();
        }
        QMapIterator<QString,QString> m(env);
        while(m.hasNext()) {
            m.next();
            value.replace("$("+m.key()+")",m.value());
        }
        env.insert(name,value);
    }
    foreach(LiteApi::BuildCustom *cf, build->customList()) {
        QString name = cf->name();
        QString value = cf->value();
        QString sharedValue = cf->sharedValue();
        bool hasShared = cf->hasShared();
        if (!customkey.isEmpty()) {
            value = m_liteApp->settings()->value(customkey+"#"+cf->id(),value).toString();
            hasShared = m_liteApp->settings()->value(customkey+"#"+cf->id()+"#shared",hasShared).toBool();
        }
        QMapIterator<QString,QString> m(env);
        while(m.hasNext()) {
            m.next();
            value.replace("$("+m.key()+")",m.value());
            if (hasShared) {
                sharedValue.replace("$("+m.key()+")",m.value());
            }
        }
        if (cf->isEscaped()) {
            if (value.contains(" ")) {
                value = "\""+value+"\"";
            }
        }
        if (hasShared && !sharedValue.isEmpty()) {
            if (name == "BUILDARGS" && (build->mimeType() == "text/x-gosrc" || build->mimeType() == "text/x-gomod")) {
                const auto arguments = parseGoBuildArguments(QProcess::splitCommand(value));
                if (arguments && arguments->hasOperands) {
                    // The Go command reads flags before the package or file operands.
                    env.insert(name, sharedValue + ' ' + value);
                    continue;
                }
            }
            value += " "+sharedValue;
        }
        env.insert(name,value);
    }
    return env;
}

QMap<QString,QString> LiteBuild::buildEnvMap() const
{
    return buildEnvMap(m_build,m_buildRootPath);
}

void LiteBuild::loadEditorInfo(const QString &filePath)
{
    m_editorInfo.clear();
    if (filePath.isEmpty()) {
        return;
    }
    QFileInfo info(filePath);
    m_editorInfo.insert("EDITOR_FILE_PATH",info.filePath());
    m_editorInfo.insert("EDITOR_FILE_NAME",info.fileName());
    m_editorInfo.insert("EDITOR_FILE_BASENAME",info.baseName());
    m_editorInfo.insert("EDITOR_FILE_SUFFIX",info.suffix());
    m_editorInfo.insert("EDITOR_DIR_PATH",info.path());
    m_editorInfo.insert("EDITOR_DIR_NAME",QFileInfo(info.path()).fileName());
    m_editorInfo.insert("EDITOR_DIR_BASENAME",QFileInfo(info.path()).baseName());
}

void LiteBuild::loadBuildPath(const QString &buildPath, const QString &buildName, const QString &buildInfo)
{
    m_buildInfo.clear();
    m_buildRootPath = buildPath;
    if (buildName.isEmpty()) {
        m_checkBoxLockBuild->setEnabled(false);
        m_checkBoxLockBuild->setText("");
        m_checkBoxLockBuild->setToolTip("");
    } else {
        m_checkBoxLockBuild->setEnabled(true);
        m_checkBoxLockBuild->setText(buildName);
        m_checkBoxLockBuild->setToolTip(QString("%1 : %2").arg(tr("Lock Build")).arg(buildInfo));
    }
    emit buildPathChanged(buildPath);
    if (buildPath.isEmpty()) {
        return;
    }
    QFileInfo info(buildPath);
    m_buildInfo.insert("BUILD_DIR_PATH",info.filePath());
    m_buildInfo.insert("BUILD_DIR_NAME",info.fileName());
    m_buildInfo.insert("BUILD_DIR_BASENAME",info.baseName());
}

void LiteBuild::loadBuildType(const QString &mimeType)
{
    LiteApi::IBuild *build = m_buildManager->findBuild(mimeType);
    if (build == m_build) {
        return;
    }
    if (const auto *previous = m_buildBarInfoMap.value(m_buildMimeType)) {
        for (auto *action : previous->submenuActions) {
            m_liteApp->mainWindow()->removeAction(action);
        }
    }
    m_build = build;
    m_buildMimeType = mimeType;

    m_buildManager->setCurrentBuild(m_build);

    QMenu *menu = 0;
    BuildBarInfo *info = m_buildBarInfoMap.value(mimeType);
    if (info) {
        menu = info->buildMenu;
    }
    if (menu) {
#if defined(Q_OS_OSX)
        // dirty trick to show the correct build menu at the first time on Mac OS X
        m_buildMenu->setEnabled(false);
#endif
        m_buildMenu->menuAction()->setMenu(menu);
        // Submenu shortcuts belong to the window only while their build profile is active.
        m_liteApp->mainWindow()->addActions(info->submenuActions);
    } else {
        m_buildMenu->menuAction()->setMenu(m_nullMenu);
    }
    m_buildMenu->setEnabled(menu != 0);
    m_checkBoxLockBuild->setEnabled(m_build != 0);

    QMapIterator<QString,BuildBarInfo*> i(m_buildBarInfoMap);
    while(i.hasNext()) {
        i.next();
        bool visible = (i.key() == mimeType);
        foreach (QAction *act, i.value()->toolbarActions) {
            act->setVisible(visible);
        }
    }
}

void LiteBuild::editorCreated(LiteApi::IEditor *editor)
{
    if (!editor) {
        return;
    }
    IBuild *build = m_buildManager->findBuild(editor->mimeType());
    if (!build) {
        return;
    }
    if (!m_buildBarInfoMap.contains(build->mimeType())) {
        BuildBarInfo *info = new BuildBarInfo;
        QList<QAction*> actions = build->actions();
        QList<QAction*> acts;
        foreach (QAction *act, actions) {
            QMenu *subMenu = act->menu();
            if (subMenu) {
                for (auto *action : subMenu->actions()) {
                    if (!action->isSeparator()) {
                        info->submenuActions.append(action);
                    }
                }
                BuildAction *ba = build->findAction(subMenu->menuAction()->objectName());
                if (ba) {
                    QToolButton *btn = new QToolButton(m_buildToolBar);
                    btn->setIcon(subMenu->menuAction()->icon());
                    btn->setText(subMenu->title());
                    btn->setMenu(subMenu);
                    if (ba->isFolder()) {
                        btn->setPopupMode(QToolButton::InstantPopup);
                    } else {
                        btn->setPopupMode(QToolButton::MenuButtonPopup);
                        btn->setDefaultAction(subMenu->menuAction());
                    }
                    QAction *cb = m_buildToolBar->addWidget(btn);
                    acts.push_back(cb);
                }
            } else {
                QToolButton *btn = new QToolButton(m_buildToolBar);
                btn->setDefaultAction(act);
                QAction *cb = m_buildToolBar->addWidget(btn);
                acts.push_back(cb);
            }
        }
        QMenu *menu = new QMenu(m_buildMenu);
        for (auto *action : actions) {
            const auto *command = build->findAction(action->objectName());
            if (!command || !command->isFolder()) menu->addAction(action);
        }
        menu->addAction(m_stopAct);
        menu->addSeparator();
        menu->addAction(m_configAct);
        info->build = build;
        info->toolbarActions = acts;
        info->buildMenu = menu;
        foreach (QAction *act, acts) {
            act->setVisible(false);
        }
        m_buildBarInfoMap.insert(build->mimeType(),info);
    }
}

void LiteBuild::lockBuildRootByMimeType(const QString &path, const QString &mimeType)
{
    LiteApi::IBuild *build = m_buildManager->findBuild(mimeType);
    if (!build) {
        return;
    }
    if (build->lock() != "dir") {
        return;
    }
    m_bLockBuildRoot = true;
    m_checkBoxLockBuild->setChecked(true);
    QString buildPath;
    QString buildName;
    QString buildInfo;
    QFileInfo info(path);
    buildPath = info.filePath();
    buildName = info.fileName();
    buildInfo = QDir::toNativeSeparators(buildPath);
    loadBuildPath(buildPath,buildName,buildInfo);
    loadBuildType(mimeType);
}

void LiteBuild::currentEditorChanged(LiteApi::IEditor *editor)
{
    //check lock build file
    if (m_bLockBuildRoot) {
        if (m_build && m_build->lock() == "file") {
            return;
        }
    }
    if (editor) {
        loadEditorInfo(editor->filePath());
    } else {
        loadEditorInfo("");
    }
    //check lock build dir
    if (m_bLockBuildRoot) {
        if (m_build && m_build->lock() == "dir") {
            return;
        }
    }
    QString mimeType;
    if (editor) {
        mimeType = editor->mimeType();
    }
    QString buildPath;
    QString buildName;
    QString buildInfo;
    if (editor && !editor->filePath().isEmpty()) {
        LiteApi::IBuild *build = m_buildManager->findBuild(mimeType);
        if (build) {
            QFileInfo info(editor->filePath());
            if (build->lock() == "dir") {
                buildPath = info.path();
                buildName = QFileInfo(info.path()).fileName();
                buildInfo = QDir::toNativeSeparators(buildPath);
            } else if (build->lock() == "file") {
                buildName = info.fileName();
                buildPath = info.path();
                buildInfo = QDir::toNativeSeparators(info.filePath());
            }
        } else {
            QFileInfo info(editor->filePath());
            buildPath = info.path();
        }
    }
    loadBuildPath(buildPath,buildName,buildInfo);
    loadBuildType(mimeType);
}

namespace {

struct BuildOutputLocation : QTextBlockUserData {
    QString file;
    int line;
    int column;
};

const QRegularExpression defaultDiagnosticPattern(
    QStringLiteral(R"(^[ \t]*((?:[a-zA-Z]:)?[^: \t\r\n][^:\r\n]*):(\d+)\b)"),
    QRegularExpression::UseUnicodePropertiesOption);


}

void LiteBuild::beginBuildOutput()
{
    const QString codec = TextCodec::streamEncoding(m_process->userData(ID_CODEC).toString());
    m_stdout = {};
    m_stdout.decoder = std::make_unique<TextCodec::Decoder>(codec);
    m_stderr = {};
    m_stderr.decoder = std::make_unique<TextCodec::Decoder>(codec);
    const QString pattern = m_process->userData(ID_REGEXP).toString();
    m_diagnosticPattern = pattern.isEmpty() ? defaultDiagnosticPattern
        : QRegularExpression(pattern, QRegularExpression::UseUnicodePropertiesOption);
    m_interactiveOutput = !m_output->isReadOnly();
    m_lastInteractiveError = false;
}

void LiteBuild::extOutput(const QByteArray &data, bool bError)
{
    if (data.isEmpty()) return;
    if (m_pendingGoBuild && !bError) {
        m_pendingGoBuild->packageInfo.append(data);
        return;
    }

    if (m_bFirstRunOutput && m_process->userData(ID_ACTIVATEOUTPUT_CHECK).toBool()) {
        m_outputAct->setChecked(true);
    }
    m_bFirstRunOutput = false;

    auto &stream = bError ? m_stderr : m_stdout;
    QString text = stream.decoder->decode(data);
    if (text.isEmpty()) return;
    if (stream.endedWithCarriageReturn && text.startsWith('\n')) text.remove(0, 1);
    if (text.isEmpty()) {
        stream.endedWithCarriageReturn = false;
        return;
    }
    stream.endedWithCarriageReturn = text.endsWith('\r');
    text.replace("\r\n", "\n");
    text.replace('\r', '\n');
    text.replace(QChar::ParagraphSeparator, '\n');

    if (m_interactiveOutput) {
        // Display prompts immediately, including prompts without a line ending.
        m_lastInteractiveError = bError;
        appendBuildOutput(text, bError);
        return;
    }

    const qsizetype end = text.lastIndexOf('\n') + 1;
    if (end) {
        stream.pending.append(QStringView(text).left(end));
        appendBuildOutput(stream.pending, bError);
        stream.pending.clear();
    }
    stream.pending.append(QStringView(text).mid(end));
}

void LiteBuild::appendBuildOutput(const QString &text, bool error)
{
    if (text.isEmpty()) return;
    m_output->append(text);
    if (!m_diagnosticPattern.isValid() || m_diagnosticPattern.captureCount() < 2) return;

    const bool markErrors = m_process->userData(ID_NAVIGATE).toBool()
        && (error || m_process->userData(ID_TAKEALL).toBool());
    const auto type = error ? LiteApi::EditorNavigateError : LiteApi::EditorNavigateWarning;
    const QDir workDir(m_process->workingDirectory());
    auto block = m_output->document()->lastBlock().previous();

    // Bound the scan to completed lines, even when Qt trims old output.
    const qsizetype lines = text.count('\n');
    for (qsizetype i = 0; i < lines && block.isValid(); ++i, block = block.previous()) {
        if (block.userData()) continue;
        const QString message = block.text();
        const auto match = m_diagnosticPattern.match(message);
        if (!match.hasMatch()) continue;

        const int line = match.captured(2).toInt();
        if (line <= 0) continue;
        const QString path = workDir.absoluteFilePath(QDir::fromNativeSeparators(match.captured(1)));
        if (!QFileInfo(path).isFile()) continue;

        // Existing custom patterns may capture just the path and line.
        static const QRegularExpression columnPattern(QStringLiteral(R"(^:(\d+)\b)"));
        const auto columnMatch = columnPattern.match(QStringView(message).mid(match.capturedEnd(2)));
        const int column = columnMatch.captured(1).toInt();
        auto *location = new BuildOutputLocation;
        location->file = QDir::cleanPath(path);
        location->line = line - 1;
        location->column = qMax(0, column - 1);
        block.setUserData(location);

        if (markErrors) {
            auto *editor = m_liteApp->editorManager()->findEditor(location->file, true);
            if (auto *liteEditor = LiteApi::getLiteEditor(editor)) {
                const QString action = m_process->userData(ID_ACTIONID).toString();
                liteEditor->setNavigateHead(type, action + (error ? " Error" : " Export"));
                liteEditor->insertNavigateMark(location->line, type, message, LITEBUILD_TAG);
            }
        }
    }
}

void LiteBuild::finishBuildOutput()
{
    for (auto *stream : {&m_stdout, &m_stderr}) {
        if (stream->decoder) stream->pending.append(stream->decoder->finish());
        if (!stream->pending.isEmpty()) {
            stream->pending.append('\n');
            appendBuildOutput(stream->pending, stream == &m_stderr);
        }
        *stream = {};
    }
    if (m_interactiveOutput && !m_output->document()->lastBlock().text().isEmpty()) {
        appendBuildOutput(QStringLiteral("\n"), m_lastInteractiveError);
    }
}

static bool containsTestFile(const QJsonObject &package, const QString &filePath)
{
    const QDir directory(package.value("Dir").toString());
    const QFileInfo selected(filePath);
    for (const auto *key : {"TestGoFiles", "XTestGoFiles"}) {
        const QJsonArray files = package.value(key).toArray();
        for (const auto &file : files) {
            if (QFileInfo(directory, file.toString()) == selected) {
                return true;
            }
        }
    }
    return false;
}

static QString goModuleDirectory(const QString &path)
{
    QDir directory(path);
    do {
        if (QFileInfo(directory, "go.mod").isFile()) {
            return directory.absolutePath();
        }
    } while (directory.cdUp());
    return {};
}

static const QStringList goPackageValueFlags = {"-buildmode", "-compiler", "-installsuffix", "-mod",
                                               "-modfile", "-overlay", "-pkgdir", "-tags"};
static const QStringList goPackageSwitchFlags = {"-buildvcs", "-race", "-msan", "-asan", "-cover"};

static std::optional<GoBuildArguments> parseGoBuildArguments(const QStringList &arguments)
{
    static const QStringList buildValueFlags = {"-asmflags", "-covermode", "-coverpkg", "-gccgoflags",
                                                "-gcflags", "-ldflags", "-p", "-pgo", "-toolexec"};
    static const QStringList buildSwitchFlags = {"-a", "-json", "-trimpath", "-v", "-work", "-x"};
    GoBuildArguments parsed;
    for (int i = 0; i < arguments.size(); ++i) {
        const QString &argument = arguments.at(i);
        if (!argument.startsWith('-') || argument == "-" || argument == "--") {
            parsed.hasOperands = true;
            return parsed;
        }
        const int equals = argument.indexOf('=');
        QString name = argument.left(equals);
        if (name.startsWith("--")) {
            name.remove(0, 1);
        }
        const bool packageFlag = goPackageValueFlags.contains(name) || goPackageSwitchFlags.contains(name)
                                 || name == "-linkshared" || name == "-modcacherw";
        const bool takesValue = goPackageValueFlags.contains(name) || buildValueFlags.contains(name);
        if (!packageFlag && !takesValue && !buildSwitchFlags.contains(name)) {
            // Leave unsupported flags to the original build command.
            return std::nullopt;
        }
        if (packageFlag) {
            parsed.packageFlags.append(argument);
        }
        if (takesValue && equals < 0) {
            if (++i == arguments.size()) {
                return std::nullopt;
            }
            if (packageFlag) {
                parsed.packageFlags.append(arguments.at(i));
            }
        }
    }
    return parsed;
}

static QStringList goRunPackageListArguments(const QStringList &patterns, const QStringList &flags)
{
    return QStringList{"list", "-e", "-find", "-f",
                       "{{if eq .Name \"main\"}}{{.ImportPath}}{{end}}"} + flags + patterns;
}

void LiteBuild::extFinish(bool error,int exitCode, QString msg)
{
    finishBuildOutput();
    m_output->setReadOnly(true);

    if (m_process->userData(ID_ACTIVATEOUTPUT_CHECK).toBool()) {
        m_outputAct->setChecked(true);
    }

    m_terminateTimer.stop();
    m_killTimer.stop();
    if (m_afterStop) {
        auto action = std::move(m_afterStop);
        m_afterStop = {};
        m_pendingGoBuild.reset();
        action();
        return;
    }

    if (finishPackageDiscovery(error, exitCode, msg)) return;

    bool isCommand = m_process->userData(ID_INPUTTYPE).toInt() == INPUT_COMMAND;

    if (!isCommand && exitCode != 0) {
        error = true;
    }

    if (error) {
        m_output->appendTag(tr("Error: %1.").arg(msg)+"\n",true);
    } else {
        if (isCommand) {
            m_output->appendTag(tr("Command exited with code %1.").arg(exitCode)+"\n");
        } else {
            m_output->appendTag(tr("Success: %1.").arg(msg)+"\n");
        }
    }

    if (!error && !m_task.remaining.isEmpty()) {
        const QString next = m_task.remaining.takeFirst();
        execAction(m_task.mime, next);
    } else {
        m_task = {};
    }
}

bool LiteBuild::finishPackageDiscovery(bool &error, int exitCode, QString &msg)
{
    if (m_pendingGoBuild) {
        auto pending = std::move(*m_pendingGoBuild);
        m_pendingGoBuild.reset();
        if (pending.cancelled) {
            m_task = {};
            return true;
        }
        if (!error && exitCode == 0) {
            const QString go = m_process->program();
            const QString codec = m_process->userData(ID_CODEC).toString();
            if (pending.check == GoBuildCheck::TestFile) {
                const auto package = QJsonDocument::fromJson(pending.packageInfo);
                if (package.isObject() && containsTestFile(package.object(), pending.path)) {
                    m_process->setProcessEnvironment(pending.environment);
                    startBuildProcess(go, pending.arguments.join(' '), pending.arguments, codec);
                    return true;
                }
                msg = package.isObject() ? tr("the current test file is excluded by the Go build configuration")
                                         : ProcessEx::processErrorText(QProcess::ReadError);
            } else {
                const auto packages = QString::fromUtf8(pending.packageInfo).trimmed().split('\n', Qt::SkipEmptyParts);
                if (packages.isEmpty() && pending.check == GoBuildCheck::CurrentOrRootPackage) {
                    // Go resolves its working directory through symlinks. An absolute
                    // pattern using the editor's spelling can look outside the module.
                    const QString root = QDir(m_process->workingDirectory()).relativeFilePath(pending.path);
                    const auto listArguments = goRunPackageListArguments({root + "/..."}, pending.listFlags);
                    pending.check = GoBuildCheck::ModulePackages;
                    pending.packageInfo.clear();
                    m_process->setProcessEnvironment(pending.environment);
                    m_pendingGoBuild = std::move(pending);
                    startBuildProcess(go, listArguments.join(' '), listArguments, codec);
                    return true;
                }
                if (!packages.isEmpty()
                    && (pending.check == GoBuildCheck::CurrentOrRootPackage || packages.size() == 1)) {
                    pending.arguments.append(packages.constFirst().trimmed());
                    m_process->setProcessEnvironment(pending.environment);
                    startBuildProcess(go, pending.arguments.join(' '), pending.arguments, codec);
                    return true;
                }
                if (packages.isEmpty()) {
                    msg = tr("no runnable Go package was found in this module");
                } else {
                    msg = tr("multiple runnable Go packages were found. Open a Go file in the package to run");
                    m_output->appendTag(packages.join('\n') + '\n');
                }
            }
            error = true;
        }
    }

    return false;
}

bool LiteBuild::buildRunning() const
{
    return m_goToolchainQuery.isRunning() || !m_process->isStop();
}

void LiteBuild::cancelPendingBuild()
{
    m_goToolchainQuery.cancel();
    m_afterStop = {};
    m_task = {};
    if (m_pendingGoBuild) {
        m_pendingGoBuild->cancelled = true;
    }
}

void LiteBuild::stopAction()
{
    runAfterStop({});
}

void LiteBuild::runAfterStop(std::function<void()> action)
{
    cancelPendingBuild();
    if (m_process->isStop()) {
        if (action) action();
        return;
    }
    m_afterStop = std::move(action);
    if (m_terminateTimer.isActive() || m_killTimer.isActive()) return;
#ifdef Q_OS_WIN
    m_killTimer.start(100);
    m_process->terminate();
#else
    m_terminateTimer.start(200);
    SendProcessCtrlC(m_process);
#endif
}

void LiteBuild::execCommand(const QString &cmd1, const QString &args, const QString &workDir, bool updateExistsTextColor, bool activateOutputCheck, bool navigate, bool command)
{
    if (updateExistsTextColor) {
        m_output->updateExistsTextColor();
    }
    if (activateOutputCheck) {
        m_outputAct->setChecked(activateOutputCheck);
    }
    if (buildRunning()) {
        m_output->append(tr("A process is currently running.  Stop the current action first.")+"\n",Qt::red);
        return;
    }
    m_task = {};
    QProcessEnvironment sysenv = LiteApi::getCustomGoEnvironment(m_liteApp,workDir);
    QString cmd = cmd1.trimmed();
    m_output->setReadOnly(false);
    m_process->setEnvironment(sysenv.toStringList());
    m_process->setUserData(ID_CODEC,"utf-8");
    m_process->setUserData(ID_INPUTTYPE,command ? INPUT_COMMAND: INPUT_ACTION);
    m_process->setUserData(ID_NAVIGATE,navigate);
    m_process->setUserData(ID_REGEXP, QString());
    m_process->setUserData(ID_ACTIONID, QString());
    m_process->setUserData(ID_TAKEALL, false);
    m_process->setUserData(ID_ACTIVATEOUTPUT_CHECK,activateOutputCheck);
    QString shell = FileUtil::lookPathInDir(cmd,workDir);
    if (shell.isEmpty()) {
        shell = FileUtil::lookPath(cmd,sysenv,false);
    }
    if (!shell.isEmpty()) {
        cmd = shell;
    }
    m_workDir = workDir;
    m_process->setWorkingDirectory(workDir);
    m_output->appendTag(QString("%1 %2 [%3]\n")
                         .arg(cmd).arg(args).arg(workDir));
    m_bFirstRunOutput = true;
    beginBuildOutput();
    m_process->startEx(cmd,args);
}

void LiteBuild::execBuildAction(LiteApi::IBuild *build, LiteApi::BuildAction *action)
{
    submitBuildTask(build, action->task().isEmpty() ? QStringList{action->id()} : action->task(),
                    action->isKillOld());
}

void LiteBuild::buildTask(IBuild *build, bool killOld, const QStringList &taskList)
{
    QStringList task;
    for (const QString &id : taskList) {
        auto *action = build->findAction(id);
        if (!action) continue;
        if (!action->task().isEmpty()) {
            task.append(action->task());
        } else if (!action->cmd().isEmpty()) {
            task.append(action->id());
        }
    }
    submitBuildTask(build, std::move(task), killOld);
}

void LiteBuild::submitBuildTask(LiteApi::IBuild *build, QStringList actions, bool killOld)
{
    if (actions.isEmpty()) return;
    if (buildRunning() && !killOld) {
        m_outputAct->setChecked(true);
        m_output->append(tr("A process is currently running.  Stop the current action first.") + "\n", Qt::red);
        return;
    }

    const auto *editor = m_liteApp->editorManager()->currentEditor();
    const QString editorPath = editor ? editor->filePath() : QString();
    const QString directory = !editorPath.isEmpty() && !m_bLockBuildRoot ? QFileInfo(editorPath).path()
                                                                        : m_buildRootPath;
    BuildTask task{build->mimeType(), editorPath, std::move(actions), directory, buildEnvMap(build, directory)};
    auto launch = [this, task = std::move(task)]() mutable {
        if (m_bOutputAutoClear) m_output->clear();
        m_output->updateExistsTextColor(true);
        m_outputAct->setChecked(true);
        m_task = std::move(task);
        m_process->setUserData(ID_ACTIVATEOUTPUT_CHECK, true);
        const QString id = m_task.remaining.takeFirst();
        execAction(m_task.mime, id);
    };
    if (buildRunning()) {
        m_output->append(tr("Killing current process...") + "\n");
        runAfterStop(std::move(launch));
    } else {
        launch();
    }
}

static QStringList goFileTestListArguments(const QStringList &testArguments)
{
    // go list shares the build context with go test, but does not accept test binary flags.
    QStringList listArguments = {"list", "-find", "-json=Dir,TestGoFiles,XTestGoFiles"};
    for (int i = 0; i < testArguments.size(); ++i) {
        const QString &argument = testArguments.at(i);
        if (argument == "-args" || argument == "--args" || argument == "--") {
            break;
        }
        const int equals = argument.indexOf('=');
        QString name = equals < 0 ? argument : argument.left(equals);
        if (name.startsWith("--")) {
            name.remove(0, 1);
        }
        if (name == "-C" || goPackageValueFlags.contains(name)) {
            QStringList flag{argument};
            if (equals < 0 && i + 1 < testArguments.size()) {
                flag.append(testArguments.at(++i));
            }
            if (name == "-C") {
                listArguments = QStringList{"list"} + flag + listArguments.mid(1);
            } else {
                listArguments.append(flag);
            }
        } else if (goPackageSwitchFlags.contains(name)) {
            listArguments.append(argument);
        }
    }
    listArguments.append(".");
    return listArguments;
}

static QString goTestFilePattern(const QString &helper, const QString &filePath, QString &error)
{
    QProcess parser;
    parser.start(helper, {QStringLiteral("test-pattern"), filePath});
    // The helper only parses the local file and never invokes the Go toolchain.
    if (!parser.waitForFinished(1000) || parser.exitStatus() != QProcess::NormalExit) {
        error = parser.errorString();
        return {};
    }
    if (parser.exitCode() != 0) {
        error = QString::fromUtf8(parser.readAllStandardError()).trimmed();
        return {};
    }
    return QString::fromUtf8(parser.readAllStandardOutput()).trimmed();
}

void LiteBuild::execAction(const QString &mime, const QString &id)
{
    if (buildRunning()) {
        return;
    }

    LiteApi::IBuild *build = m_buildManager->findBuild(mime);
    if (!build) {
        return;
    }

    LiteApi::BuildAction *ba = build->findAction(id);
    if (!ba) {
        return;
    }

    const QString editorPath = m_task.editorPath;
    LiteApi::IEditor *editor = editorPath.isEmpty() ? nullptr
                                                   : m_liteApp->editorManager()->findEditor(editorPath, true);
    bool saved = true;
    if (ba->save() == "project" || ba->save() == "editor") {
        saved = !editor || m_liteApp->editorManager()->saveEditor(editor);
        if (saved && ba->save() == "project") {
            saved = m_liteApp->projectManager()->saveProject();
        }
    } else if (ba->save() == "all") {
        saved = m_liteApp->editorManager()->saveAllEditors();
    }
    if (!saved) {
        m_task = {};
        return;
    }

    const QString buildFilePath = m_task.directory;
    BuildActionRequest request{mime, id, editorPath, m_task.variables,
                               LiteApi::getProjectGoEnvironment(m_liteApp, buildFilePath)};
    const auto launch = [this, request](const QProcessEnvironment &environment) mutable {
        request.environment = environment;
        launchBuildAction(request);
    };
    if (!m_goToolchainQuery.start(m_liteApp, buildFilePath, request.environment, launch)) {
        launchBuildAction(request);
    }
}

void LiteBuild::launchBuildAction(const BuildActionRequest &request)
{
    LiteApi::IBuild *build = m_buildManager->findBuild(request.mime);
    LiteApi::BuildAction *ba = build ? build->findAction(request.id) : nullptr;
    if (!ba) {
        m_task = {};
        return;
    }
    const QString codec = ba->codec();
    const auto &env = request.variables;
    const auto &sysenv = request.environment;
    const auto &editorPath = request.editorPath;

    QString cmd = this->envToValue(ba->cmd(),env,sysenv);
    QString args = this->envToValue(ba->args(),env,sysenv);

    m_workDir = this->envToValue(build->work(),env,sysenv);
    QString work = ba->work();
    if (!work.isEmpty()) {
        m_workDir = this->envToValue(work,env,sysenv);
    }

//    if (!QFileInfo(cmd).exists()) {
//        QString findCmd = FileUtil::lookPathInDir(cmd,m_workDir);
//        if (!findCmd.isEmpty()) {
//            cmd = findCmd;
//        }
//    }
    QStringList commandArguments;
    QStringList fileTestListArguments;
#ifdef Q_OS_WIN
    bool openConsole = false;
#endif
    const bool isFileTest = ba->func() == "go-test-file";
    const bool isTerminalRun = ba->func() == "go-run-terminal";
    const bool isMacTerminalRun = ba->func() == "go-open-mac-terminal" && cmd == "/usr/bin/open"
        && QProcess::splitCommand(envToValue("$(LITEIDE_EXECOPT)", env, sysenv)) == QStringList{"-a", "Terminal"};
    QString helper;
    if (isFileTest || isTerminalRun || isMacTerminalRun) {
        helper = FileUtil::findExecute(m_liteApp->applicationPath() + "/liteide-go");
        if (helper.isEmpty()) {
            appendOutput(QStringLiteral("liteide-go: ") + qt_error_string(ENOENT) + '\n', Qt::red, true, true);
            return;
        }
    }
    if (isFileTest) {
        cmd = FileUtil::lookupGoBin(envToValue("$(GO)", env, sysenv), m_liteApp, sysenv, false);
        if (cmd.isEmpty()) {
            appendOutput(tr("Could not find the Go executable.") + '\n', Qt::red, true, true);
            return;
        }
        QString error;
        const QString pattern = goTestFilePattern(helper, editorPath, error);
        if (pattern.isEmpty()) {
            appendOutput(error + '\n', Qt::red, true, true);
            return;
        }
        m_workDir = QFileInfo(editorPath).absolutePath();
        commandArguments = QProcess::splitCommand(envToValue("$(TESTARGS)", env, sysenv));
        fileTestListArguments = goFileTestListArguments(commandArguments);
        int end = commandArguments.size();
        for (int i = 0; i < commandArguments.size(); ++i) {
            const QString &arg = commandArguments.at(i);
            if (arg == "-args" || arg == "--args" || arg == "--") {
                end = i;
                break;
            }
        }
        commandArguments.insert(end, "-run=" + pattern);
        commandArguments.prepend(QStringLiteral("test"));
        args = commandArguments.join(' ');
    } else if (isTerminalRun) {
        const auto terminalOptions = QProcess::splitCommand(envToValue("$(LITEIDE_EXECOPT)", env, sysenv));
        const auto targetArguments = QProcess::splitCommand(envToValue("$(TARGETNAME) $(TARGETARGS)", env, sysenv));
        commandArguments = terminalOptions;
        commandArguments.append(helper);
#ifdef Q_OS_WIN
        // Start the bundled console program directly for the default cmd.exe launcher.
        // This keeps target arguments out of shell parsing.
        if (QFileInfo(cmd).completeBaseName().compare("cmd", Qt::CaseInsensitive) == 0
            && terminalOptions == QStringList{QStringLiteral("/C")}) {
            cmd = helper;
            commandArguments.clear();
            openConsole = true;
        }
#endif
        commandArguments.append(QStringLiteral("run-terminal"));
        commandArguments.append(targetArguments);
        args = commandArguments.join(' ');
    } else if (isMacTerminalRun) {
        cmd = helper;
        commandArguments = QProcess::splitCommand(envToValue("$(TARGETNAME) $(TARGETARGS)", env, sysenv));
        commandArguments.prepend(QStringLiteral("open-mac-terminal"));
        args = commandArguments.join(' ');
    }

    QString shell;
    if (ba->cmd() == "$(GO)") {
        shell = FileUtil::lookupGoBin(cmd,m_liteApp,sysenv,false);
    } else {
        if (cmd.startsWith("\"") && cmd.endsWith("\"")) {
            cmd = cmd.mid(1,cmd.length()-2).trimmed();
        }
        shell = FileUtil::lookPathInDir(cmd,m_workDir);
    }
    if (shell.isEmpty()) {
        shell = FileUtil::lookPath(cmd,sysenv,false);
    }
    if (!shell.isEmpty()) {
        cmd = shell;
    }

//    if (cmd.indexOf("$(") >= 0 || args.indexOf("$(") >= 0 || m_workDir.isEmpty()) {
//        m_output->appendTag(tr("> Could not parse action '%1'").arg(ba->id())+"\n");
//        m_task = {};
//        return;
//    }


    m_process->setUserData(ID_REGEXP, envToValue(ba->regex(), env, sysenv));

    if (ba->isOutput() && ba->isReadline()) {
        m_output->setReadOnly(false);
    } else {
        m_output->setReadOnly(true);
    }

//    if (ba->func() == "debug") {
//        LiteApi::ILiteDebug *debug = LiteApi::getLiteDebug(m_liteApp);
//        if (debug) {
//            debug->startDebug(cmd,args,work);
//        }
//        return;
//    }

    m_process->setEnvironment(sysenv.toStringList());
    m_process->setUserData(ID_NAVIGATE,ba->isNavigate());
    m_process->setUserData(ID_ACTIONID,ba->id());
    m_process->setUserData(ID_TAKEALL,ba->isTakeall());

    if (ba->isNavigate()) {
        foreach(LiteApi::IEditor *editor, m_liteApp->editorManager()->editorList()) {
            LiteApi::ILiteEditor *liteEditor = LiteApi::getLiteEditor(editor);
            if (liteEditor) {
                liteEditor->clearAllNavigateMark(LiteApi::EditorNavigateBad);
                liteEditor->setNavigateHead(LiteApi::EditorNavigateNormal,"Normal");
            }
        }
    }

    args = args.trimmed();

    //run debug cmd
    if (ba->isDebug()) {
        LiteApi::ILiteDebug *debug = LiteApi::getLiteDebug(m_liteApp);
        if (debug) {
            debug->startDebug(cmd,args,m_workDir);
        }
        return;
    }


    if (!ba->isOutput()) {
        QProcess process;
        process.setProgram(cmd);
        process.setArguments(commandArguments.isEmpty() ? QProcess::splitCommand(args) : commandArguments);
#ifdef Q_OS_WIN
        if (openConsole) {
            process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *arguments) {
                arguments->flags &= ~(DETACHED_PROCESS | CREATE_NO_WINDOW);
                arguments->flags |= CREATE_NEW_CONSOLE;
                arguments->startupInfo->dwFlags &= ~STARTF_USESTDHANDLES;
            });
        }
#endif
        process.setWorkingDirectory(m_workDir);
        process.setProcessEnvironment(sysenv);
        const bool b = process.startDetached();
        m_output->appendTag(QString("%1 %2 [%3]\n")
                             .arg(QDir::cleanPath(cmd)).arg(args).arg(m_workDir));
        m_output->appendTag(b?tr("Started process successfully"):tr("Failed to start process")+"\n");
    } else if (!fileTestListArguments.isEmpty()) {
        m_pendingGoBuild = PendingGoBuild{GoBuildCheck::TestFile, editorPath, commandArguments, sysenv, {}, {}};
        startBuildProcess(cmd, fileTestListArguments.join(' '), fileTestListArguments, codec);
    } else {
        if (ba->func() == "go-build-for-run" && sysenv.value("GO111MODULE") != "off") {
            const auto buildArgs = QProcess::splitCommand(envToValue("$(BUILDARGS)", env, sysenv));
            const auto parsed = parseGoBuildArguments(buildArgs);
            const QString module = parsed && !parsed->hasOperands ? goModuleDirectory(m_workDir) : QString();
            if (!module.isEmpty()) {
                QStringList patterns{"."};
                const QString root = QDir(m_workDir).relativeFilePath(module);
                if (root != ".") {
                    patterns.append(root);
                }
                const auto listArguments = goRunPackageListArguments(patterns, parsed->packageFlags);
                m_pendingGoBuild = PendingGoBuild{GoBuildCheck::CurrentOrRootPackage, module,
                                                 QProcess::splitCommand(args), sysenv, {}, parsed->packageFlags};
                startBuildProcess(cmd, listArguments.join(' '), listArguments, codec);
                return;
            }
        }
        startBuildProcess(cmd, args, commandArguments, codec);
    }
}

void LiteBuild::startBuildProcess(const QString &cmd, const QString &args,
                                  const QStringList &commandArguments, const QString &codec)
{
    m_process->setUserData(ID_CODEC,codec);
    m_process->setUserData(ID_INPUTTYPE,INPUT_ACTION);

    m_process->setWorkingDirectory(m_workDir);
    m_output->appendTag(QString("%1 %2 [%3]\n")
                        .arg(QDir::cleanPath(cmd)).arg(args).arg(m_workDir));
    m_bFirstRunOutput = true;
    beginBuildOutput();
    if (commandArguments.isEmpty()) {
        m_process->startEx(cmd,args);
    } else {
#ifdef Q_OS_WIN
        m_process->setNativeArguments({});
#endif
        m_process->start(cmd, commandArguments);
    }
}

void LiteBuild::enterTextBuildOutput(QString text)
{
    if (m_process->isStop()) {
        return;
    }
    const QString codec = TextCodec::streamEncoding(m_process->userData(ID_CODEC).toString());
    QByteArray input;
    if (!TextCodec::encode(codec, text, input)) {
        m_liteApp->appendLog("LiteBuild", QString("Cannot encode input as %1").arg(codec), true);
        return;
    }
    m_process->write(input);
}

void LiteBuild::keyUpdownBuildOutput(int key)
{
    if (m_process->isStop()) {
        return;
    }
    if (key == Qt::Key_Up) {
        char buf[] = {0x1b,0x5b,0x41};
        m_process->write(buf,3);
    } else if (key == Qt::Key_Down) {
        char buf[] = {0x1b,0x5b,0x42};
        m_process->write(buf,3);
    }
}


void LiteBuild::dbclickBuildOutput(const QTextCursor &cur)
{
    const auto *location = dynamic_cast<const BuildOutputLocation *>(cur.block().userData());
    if (!location) return;
    const QString file = location->file;
    const int line = location->line;
    int column = location->column;
    const bool goSource = file.endsWith(QStringLiteral(".go"), Qt::CaseInsensitive);
    if (!LiteApi::gotoLine(m_liteApp, file, line, goSource ? 0 : column, true, true)) return;
    if (goSource && column > 0) {
        auto *editor = m_liteApp->editorManager()->currentEditor();
        if (const auto *plain = LiteApi::getPlainTextEdit(editor)) {
            // Go diagnostics count UTF-8 bytes while the editor uses UTF-16 positions.
            const QByteArray bytes = plain->textCursor().block().text().toUtf8();
            column = QString::fromUtf8(QByteArrayView(bytes).left(column)).size();
            LiteApi::getTextEditor(editor)->gotoLine(line, column, true);
        }
    }

    QTextCursor lineCur = cur;
    lineCur.select(QTextCursor::LineUnderCursor);
    m_output->setTextCursor(lineCur);
}
