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
#include <utility>
#include "litebuild_global.h"
#include "buildmanager.h"
#include "build.h"
#include "liteapi/liteapi.h"
#include "liteapi/liteutil.h"
#include "liteapi/liteids.h"
#include "golangdocapi/golangdocapi.h"
#include "fileutil/fileutil.h"
#include "processex/processex.h"
#include "textoutput/textoutput.h"
#include <QScopedValueRollback>
#include "litedebugapi/litedebugapi.h"
#include "liteeditorapi/liteeditorapi.h"
#include "qtc_texteditor/basetextdocumentlayout.h"
#include <utility>
#include <QToolBar>
#include <QComboBox>
#include <QAction>
#include <QMenu>
#include <QDir>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QTextBlock>
#include "textcodec/textcodec.h"
#include <QProcessEnvironment>
#include <QLabel>
#include <QCheckBox>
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

LiteBuild::LiteBuild(LiteApi::IApplication *app, QObject *parent) :
    LiteApi::ILiteBuild(parent),
    m_liteApp(app),
    m_buildManager(new BuildManager(this)),
    m_build(0)
{
    m_bLockBuildRoot = false;
    m_bFirstRunOutput = false;
    if (m_buildManager->initWithApp(m_liteApp)) {
        m_buildManager->load(m_liteApp->resourcePath()+"/litebuild");
        m_liteApp->extension()->addObject("LiteApi.IBuildManager",m_buildManager);
    }

    m_buildToolBar = m_liteApp->actionManager()->insertToolBar(ID_TOOLBAR_BUILD,tr("Build Toolbar"));
    m_liteApp->actionManager()->insertViewMenu(LiteApi::ViewMenuToolBarPos,m_buildToolBar->toggleViewAction());

    m_buildMenu = m_liteApp->actionManager()->loadMenu(ID_MENU_BUILD);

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

    m_stopAct = new QAction(tr("Stop"),this);
    m_stopAct->setIcon(QIcon("icon:litebuild/images/stopaction.png"));
    actionContext->regAction(m_stopAct,"Stop","Ctrl+F2");

    m_clearAct = new QAction(tr("Clear Output"),this);
    m_clearAct->setIcon(QIcon("icon:images/cleanoutput.png"));
    actionContext->regAction(m_clearAct,"ClearOutput","");

    m_fmctxExecuteFileAct = new QAction(tr("Execute File"),this);
    connect(m_fmctxExecuteFileAct,SIGNAL(triggered()),this,SLOT(fmctxExecuteFile()));

    m_fmctxDebugFileAct = new QAction(tr("Debug File"),this);
    connect(m_fmctxDebugFileAct,SIGNAL(triggered()),this,SLOT(fmctxDebugFile()));

    m_fmctxGoLockBuildAct = new QAction(tr("Lock Build Path"),this);

    m_fmctxGoBuildConfigAct = new QAction(tr("Build Path Configuration"),this);

    m_fmctxGodocAct = new QAction(tr("View Package Documentation"),this);

    connect(m_fmctxGoLockBuildAct,SIGNAL(triggered()),this,SLOT(fmctxGoLockBuild()));
    connect(m_fmctxGoBuildConfigAct,SIGNAL(triggered()),this,SLOT(fmctxGoBuildConfigure()));
    connect(m_fmctxGodocAct,SIGNAL(triggered(bool)),this,SLOT(fmctxGodoc()));

    connect(m_stopAct,SIGNAL(triggered()),this,SLOT(stopAction()));
    connect(m_clearAct,SIGNAL(triggered()),m_output,SLOT(clear()));

    m_buildMenu->setEnabled(false);
    m_checkBoxLockBuild->setEnabled(false);

    applyOption(LITEBUILD_OPTION);
    m_outputAct = m_liteApp->toolWindowManager()->addToolWindow(Qt::BottomDockWidgetArea,
                                                                m_output,"BuildOutput",
                                                                tr("Build Output"),
                                                                false,
                                                                QList<QAction*>() << m_stopAct << m_clearAct);

    connect(m_liteApp->optionManager(),SIGNAL(applyOption(QString)),this,SLOT(applyOption(QString)));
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

    // A shortcut belongs to one command, even when several profiles implement it.
    for (auto *build : m_buildManager->buildList()) {
        for (const auto *command : build->actionList()) {
            const auto id = command->id();
            if (command->isHidden() || m_buildActions.contains(id)) continue;
            auto *action = new QAction(Build::actionLabel(id), this);
            action->setObjectName(id);
            if (!command->img().isEmpty()) action->setIcon(QIcon(command->img()));
            actionContext->regAction(action, id, command->key());
            connect(action, &QAction::triggered, this, [this, id] {
                auto *command = m_build ? m_build->findAction(id) : nullptr;
                if (command && !command->isHidden()) execBuildAction(m_build, command);
            });
            m_buildActions.insert(id, action);
        }
    }
}

LiteBuild::~LiteBuild()
{
    cancelPendingBuild();
    disconnect(m_process, nullptr, this, nullptr);
    if (!m_process->isStop()) m_process->kill();
    delete m_output;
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

LiteApi::IBuild *LiteBuild::currentBuild() const
{
    return m_build;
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

QPair<LiteApi::IBuild *, QString> LiteBuild::configurationTarget() const
{
    if (!m_configFolder.isEmpty())
        return {m_buildManager->findBuild("text/x-gosrc"), m_configFolder};
    return {m_build, m_buildRootPath};
}

void LiteBuild::config()
{
    m_liteApp->optionManager()->exec(LITEBUILD_CONFIG_OPTION);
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
        const QDir directory(info.filePath());
        const bool hasGo = !directory.entryList({QStringLiteral("*.go")}, QDir::Files).isEmpty();
        if (hasGo || QFileInfo(directory.filePath(QStringLiteral("go.mod"))).isFile()) {
            QAction *before = menu->actions().value(0);
            menu->insertAction(before, m_fmctxGoLockBuildAct);
            menu->insertAction(before, m_fmctxGoBuildConfigAct);
            if (hasGo && LiteApi::findExtensionObject<LiteApi::IGolangDoc*>(m_liteApp, "LiteApi.IGolangDoc")) {
                menu->insertAction(before, m_fmctxGodocAct);
            }
            menu->insertSeparator(before);
        }
    }
}

void LiteBuild::fmctxExecuteFile()
{
    QString cmd = FileUtil::lookPathInDir(m_fmctxInfo.fileName(),m_fmctxInfo.path());
    if (!cmd.isEmpty()) {
        runAfterStop([this, cmd, directory = m_fmctxInfo.path()] {
            runExecutable(cmd, directory);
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
    const QScopedValueRollback folder(m_configFolder, m_fmctxInfo.filePath());
    config();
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

QMap<QString,QString> LiteBuild::liteideEnvMap() const
{
    QMap<QString,QString> env = m_liteAppInfo;
    env.insert(m_buildInfo);
    env.insert(m_editorInfo);
    return env;
}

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
                const auto flags = GoPackages::BuildArguments::parse(QProcess::splitCommand(value));
                if (flags && !flags->operands.isEmpty()) {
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
    for (auto *action : std::as_const(m_buildActions)) m_buildToolBar->removeAction(action);
    for (auto *menu : std::as_const(m_buildSubmenus)) menu->clear();
    m_buildMenu->clear();
    m_build = build;
    m_buildMenu->setEnabled(build != nullptr);
    m_checkBoxLockBuild->setEnabled(build != nullptr);
    if (!build) return;

    const auto commands = build->actionList();
    for (const auto *command : commands) {
        if (command->isHidden() || !command->isPrimary()) continue;
        auto *action = m_buildActions.value(command->id());
        m_buildToolBar->addAction(action);
        m_buildMenu->addAction(action);
    }
    m_buildMenu->addAction(m_stopAct);
    m_buildMenu->addSeparator();

    // Menu-only commands stay off the toolbar.
    for (const auto *command : commands) {
        if (!command->isHidden() && !command->isPrimary() && command->menu() == "main")
            m_buildMenu->addAction(m_buildActions.value(command->id()));
    }
    m_buildMenu->addSeparator();

    // Reuse the same menus across profiles, in the order groups first appear.
    for (const auto *command : commands) {
        if (command->isHidden() || command->isPrimary() || command->menu() == "main") continue;
        const QString group = command->menu();
        auto &menu = m_buildSubmenus[group];
        if (!menu) {
            menu = new QMenu(group.isEmpty() ? tr("More Commands") : Build::actionLabel(group), m_buildMenu);
            menu->setObjectName(group);
        }
        if (menu->isEmpty()) {
            if (group == "RunOptions")
                m_buildMenu->insertMenu(m_stopAct, menu);
            else
                m_buildMenu->addMenu(menu);
        }
        menu->addAction(m_buildActions.value(command->id()));
    }
    m_buildMenu->addSeparator();
    m_buildMenu->addAction(m_configAct);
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
        const auto columnMatch = columnPattern.matchView(QStringView(message).mid(match.capturedEnd(2)));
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

static QByteArray outputFingerprint(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(FileUtil::fileIdentity(path).toUtf8());
    hash.addData(QByteArrayView("\0", 1));
    if (!hash.addData(&file)) return {};
    return hash.result();
}

bool LiteBuild::finishGoOutput(QString &error)
{
    const bool cleaning = !m_task.cleanOutput.isEmpty();
    const QString &path = cleaning ? m_task.cleanOutput : m_task.buildOutput;
    if (path.isEmpty()) return true;

    // go clean handles the default executable. Only extend it to a custom
    // file we built in this directory, never to an arbitrary configured path.
    const QFileInfo info(path);
    if (!info.isFile() || info.isSymLink() || !FileUtil::isUnderDirectory(path, m_workDir)) return true;
    const QDir directory(m_workDir);
    const auto defaultName = directory.dirName() + m_process->processEnvironment().value("GOEXE");
    if (info.absoluteDir() == directory && info.fileName() == defaultName) return true;

    auto *settings = m_liteApp->settings();
    const QString key = "litebuild-output/" + FileUtil::fileIdentity(m_task.directory);
    if (!cleaning) {
        settings->setValue(key, outputFingerprint(path));
        return true;
    }
    const auto expected = settings->value(key).toByteArray();
    if (expected.isEmpty() || expected != outputFingerprint(path)) {
        m_output->appendTag(tr("Kept unverified build output: %1").arg(path) + '\n');
        return true;
    }
    QFile file(path);
    if (!file.remove()) {
        error = tr("Could not remove %1: %2").arg(path, file.errorString());
        return false;
    }
    settings->remove(key);
    return true;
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

    if (!isCommand && !error && !finishGoOutput(msg)) error = true;
    if (error) {
        m_output->appendTag(tr("Error: %1.").arg(msg)+"\n",true);
    } else {
        if (isCommand) {
            m_output->appendTag(tr("Command exited with code %1.").arg(exitCode)+"\n");
        } else {
            if (!m_task.buildOutput.isEmpty() && QFileInfo(m_task.buildOutput).isFile()) {
                m_output->appendTag(tr("Build output: %1").arg(m_task.buildOutput) + '\n');
            }
            m_output->appendTag(tr("Success: %1.").arg(msg)+"\n");
        }
    }

    if (!error && !m_task.remaining.isEmpty()) {
        startNextAction();
    } else {
        m_task = {};
    }
}

bool LiteBuild::finishPackageDiscovery(bool &error, int exitCode, QString &msg)
{
    if (!m_pendingGoBuild) return false;
    auto pending = std::exchange(m_pendingGoBuild, std::nullopt);
    if (pending->cancelled) {
        m_task = {};
        return true;
    }
    if (error || exitCode != 0) return false;

    using Result = GoPackages::Query::Result;
    const auto result = pending->query.resolve(pending->packageInfo);
    switch (result) {
    case Result::Ready:
    case Result::ListAgain: {
        const auto arguments = pending->query.arguments();
        const auto go = m_process->program();
        const auto codec = m_process->userData(ID_CODEC).toString();
        if (!pending->query.buildTarget().isEmpty()) {
            m_task.buildOutput = pending->query.buildTarget();
        }
        if (result == Result::ListAgain) {
            pending->packageInfo.clear();
            m_pendingGoBuild = std::move(pending);
        }
        startBuildProcess(go, arguments.join(' '), arguments, codec);
        return true;
    }
    case Result::Excluded:
        msg = tr("the current test file is excluded by the Go build configuration");
        break;
    case Result::Invalid:
        msg = ProcessEx::processErrorText(QProcess::ReadError);
        break;
    case Result::Missing:
        msg = tr("no runnable Go package was found in this module");
        break;
    case Result::Ambiguous:
        msg = tr("multiple runnable Go packages were found. Open a Go file in the package to run");
        m_output->appendTag(QString::fromUtf8(pending->packageInfo).trimmed() + '\n');
        break;
    }
    error = true;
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

void LiteBuild::runExecutable(const QString &cmd, const QString &workDir)
{
    m_output->updateExistsTextColor();
    m_outputAct->setChecked(true);
    if (buildRunning()) {
        m_output->append(tr("A process is currently running.  Stop the current action first.")+"\n",Qt::red);
        return;
    }
    m_task = {};
    const auto environment = LiteApi::getGoEnvironmentForDirectory(m_liteApp, workDir);
    m_output->setReadOnly(false);
    m_process->setProcessEnvironment(environment);
    m_process->setUserData(ID_CODEC, "utf-8");
    m_process->setUserData(ID_INPUTTYPE, INPUT_COMMAND);
    m_process->setUserData(ID_NAVIGATE, false);
    m_process->setUserData(ID_REGEXP, QString());
    m_process->setUserData(ID_ACTIONID, QString());
    m_process->setUserData(ID_TAKEALL, false);
    m_process->setUserData(ID_ACTIVATEOUTPUT_CHECK, true);
    m_workDir = workDir;
    m_process->setWorkingDirectory(workDir);
    m_output->appendTag(QString("%1 [%2]\n").arg(cmd, workDir));
    m_bFirstRunOutput = true;
    beginBuildOutput();
    m_process->startEx(cmd, QStringList());
}

void LiteBuild::execBuildAction(LiteApi::IBuild *build, LiteApi::BuildAction *action)
{
    submitBuildTask(build, action->task().isEmpty() ? QStringList{action->id()} : action->task(),
                    action->isKillOld());
}

void LiteBuild::submitBuildTask(LiteApi::IBuild *build, QStringList actions, bool killOld)
{
    if (actions.isEmpty()) return;
    if (buildRunning() && !killOld) {
        m_outputAct->setChecked(true);
        m_output->append(tr("A process is currently running.  Stop the current action first.") + "\n", Qt::red);
        return;
    }

    // Save the inputs for the entire task before stopping an active run or clearing its log.
    auto *editors = m_liteApp->editorManager();
    auto *editor = editors->currentEditor();
    bool saveAll = false;
    bool saveCurrent = false;
    for (const auto &id : actions) {
        const auto *step = build->findAction(id);
        if (!step) return;
        saveAll |= step->save() == "all";
        saveCurrent |= step->save() == "editor" || step->save() == "project";
    }
    if (saveAll) {
        if (!editors->saveAllEditors()) return;
    } else if (saveCurrent && editor && !editors->saveEditor(editor)) {
        return;
    }

    const QString editorPath = editor ? editor->filePath() : QString();
    const QString directory = !editorPath.isEmpty() && !m_bLockBuildRoot ? QFileInfo(editorPath).path()
                                                                        : m_buildRootPath;
    BuildTask task{build->mimeType(), editorPath, std::move(actions), directory, buildEnvMap(build, directory), {}, {}};
    auto launch = [this, task = std::move(task)]() mutable { startTask(std::move(task)); };
    if (buildRunning()) {
        m_output->append(tr("Killing current process...") + "\n");
        runAfterStop(std::move(launch));
    } else {
        launch();
    }
}

void LiteBuild::startTask(BuildTask task)
{
    if (m_bOutputAutoClear) m_output->clear();
    m_output->updateExistsTextColor(true);
    m_outputAct->setChecked(true);
    m_task = std::move(task);
    m_process->setUserData(ID_ACTIVATEOUTPUT_CHECK, true);
    startNextAction();
}

void LiteBuild::startNextAction()
{
    BuildActionRequest request{m_task.mime, m_task.remaining.takeFirst(), m_task.editorPath,
                               m_task.variables, LiteApi::getGoEnvironment(m_liteApp)};
    const auto launch = [this, request](const QProcessEnvironment &environment) mutable {
        request.environment = environment;
        launchBuildAction(request);
    };
    if (!m_goToolchainQuery.start(m_liteApp, m_task.directory, request.environment, launch)) {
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

    QStringList commandArguments;
    std::optional<GoPackages::Query> query;
#ifdef Q_OS_WIN
    bool openConsole = false;
#endif
    const bool isFileTest = ba->func() == "go-test-file";
    const bool isTerminalRun = ba->func() == "go-run-terminal";
    const bool isMacTerminalRun = ba->func() == "go-open-mac-terminal" && cmd == "/usr/bin/open"
        && QProcess::splitCommand(envToValue("$(LITEIDE_EXECOPT)", env, sysenv)) == QStringList{"-a", "Terminal"};
    const bool buildForRun = ba->func() == "go-build-for-run";
    const bool runTerminal = isTerminalRun || ba->func() == "go-open-mac-terminal";
    const bool runTarget = ba->cmd() == "$(TARGETNAME)" || runTerminal;
    QStringList targetArguments;
    const bool clean = ba->func() == "go-clean";
    m_task.buildOutput.clear();
    m_task.cleanOutput.clear();
    if (ba->func() == "go-build" || buildForRun || runTarget || clean) {
        if (!runTarget && !clean) commandArguments = QProcess::splitCommand(args);
        const auto flags = GoPackages::BuildArguments::parse(commandArguments.isEmpty()
            ? QProcess::splitCommand(envToValue("$(BUILDARGS)", env, sysenv))
            : commandArguments.mid(1));
        const bool explicitOutput = flags && !flags->output.isEmpty();
        QString name = envToValue("$(TARGETNAME)", env, sysenv);
        if (name.startsWith('"') && name.endsWith('"')) name = name.mid(1, name.size() - 2);
        // Apply -C once to the process directory so go list, build and clean agree.
        // Run keeps its own working directory, but resolves the same executable.
        QDir directory(m_task.directory);
        if (flags && !flags->directory.isEmpty()) {
            directory.setPath(directory.absoluteFilePath(flags->directory));
            if (!runTarget) m_workDir = directory.absolutePath();
        }
        const QFileInfo target(directory, explicitOutput ? flags->output : name);
        const QString path = target.absoluteFilePath();
        if (clean) {
            m_task.cleanOutput = path;
        } else if (runTarget) {
            if (!target.isFile()) {
                const QString message = target.isDir()
                    ? tr("The output path is a directory. Specify an executable file: %1").arg(path)
                    : tr("Executable not found: %1\nUse Build or Build and Run first.").arg(path);
                appendOutput(message + '\n', Qt::red, true, true);
                m_task = {};
                return;
            }
            if (runTerminal) {
                targetArguments = QStringList{path} + QProcess::splitCommand(envToValue("$(TARGETARGS)", env, sysenv));
            } else {
                cmd = path;
            }
        } else {
            if (flags && !flags->directory.isEmpty() && !commandArguments.isEmpty()) {
                commandArguments = QStringList{commandArguments.first()} + flags->arguments;
            }
            if (buildForRun || explicitOutput) m_task.buildOutput = path;
            if (buildForRun && !explicitOutput) {
                commandArguments.insert(1, "-o");
                commandArguments.insert(2, path);
            }
            if (buildForRun && flags) {
                query = GoPackages::Query::forRun(m_workDir, *flags, commandArguments);
            } else if (flags && !explicitOutput && flags->executableMode && flags->singlePackage()) {
                query = GoPackages::Query::forBuild(*flags, commandArguments, path);
            }
            args = commandArguments.join(' ');
        }
    }
    QString helper;
    if (isFileTest || isTerminalRun || isMacTerminalRun) {
        helper = FileUtil::findExecute(m_liteApp->applicationPath() + "/liteide-go");
        if (helper.isEmpty()) {
            appendOutput(QStringLiteral("liteide-go: ") + qt_error_string(ENOENT) + '\n', Qt::red, true, true);
            return;
        }
    }
    if (isFileTest) {
        QString error;
        const QString pattern = GoPackages::testPattern(helper, editorPath, error);
        if (pattern.isEmpty()) {
            if (error.isEmpty()) {
                m_output->appendTag(tr("No runnable tests in this file. Skipped. Use Run Benchmarks for benchmarks.") + '\n');
            } else {
                appendOutput(error + '\n', Qt::red, true, true);
            }
            m_task = {};
            return;
        }
        m_workDir = QFileInfo(editorPath).absolutePath();
        const auto flags = QProcess::splitCommand(envToValue("$(TESTARGS)", env, sysenv));
        query = GoPackages::Query::forTest(editorPath, flags, pattern);
    } else if (ba->func() == "go-run-file") {
        commandArguments = {"run", QFileInfo(editorPath).fileName()};
    } else if (isTerminalRun) {
        const auto terminalOptions = QProcess::splitCommand(envToValue("$(LITEIDE_EXECOPT)", env, sysenv));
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
        commandArguments = QStringList{"open-mac-terminal"} + targetArguments;
        args = commandArguments.join(' ');
    } else if (runTerminal) {
        commandArguments = QProcess::splitCommand(envToValue("$(LITEIDE_EXECOPT)", env, sysenv));
        commandArguments.append(targetArguments.first());
        args = commandArguments.join(' ');
    }

    if (ba->cmd() == "$(GO)") {
        cmd = FileUtil::lookupGoSdkBin(cmd, sysenv);
        if (cmd.isEmpty()) {
            appendOutput(tr("Could not find the Go executable.") + '\n', Qt::red, true, true);
            m_task = {};
            return;
        }
    } else {
        if (cmd.startsWith('"') && cmd.endsWith('"')) cmd = cmd.mid(1, cmd.size() - 2);
        QString shell = FileUtil::lookPathInDir(cmd, m_workDir);
        if (shell.isEmpty()) shell = FileUtil::lookPath(cmd, sysenv);
        if (!shell.isEmpty()) cmd = shell;
    }

    m_process->setUserData(ID_REGEXP, envToValue(ba->regex(), env, sysenv));

    if (ba->isOutput() && ba->isReadline()) {
        m_output->setReadOnly(false);
    } else {
        m_output->setReadOnly(true);
    }

    m_process->setProcessEnvironment(sysenv);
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
    } else {
        if (query) {
            commandArguments = query->arguments();
            args = commandArguments.join(' ');
            m_pendingGoBuild = PendingGoBuild{std::move(*query), {}};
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
