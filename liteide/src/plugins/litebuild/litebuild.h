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
// Module: litebuild.h
// Creator: visualfc <visualfc@gmail.com>

#ifndef LITEBUILD_H
#define LITEBUILD_H

#include "liteapi/liteapi.h"
#include "liteenvapi/liteenvapi.h"
#include "liteenvapi/gotoolchainquery.h"
#include "litebuildapi/litebuildapi.h"
#include <QTextCursor>
#include <QTimer>
#include <functional>
#include <QRegularExpression>
#include <memory>
#include <optional>

#define LITEBUILD_TAG "lightbuild/navtag"

class BuildManager;
class QComboBox;
class ProcessEx;
class TextOutput;
class QLabel;
class QCheckBox;
namespace TextCodec { class Decoder; }

struct BuildBarInfo;
class LiteBuild : public LiteApi::ILiteBuild
{
    Q_OBJECT
public:
    explicit LiteBuild(LiteApi::IApplication *app, QObject *parent = 0);
    virtual ~LiteBuild();
public:
    virtual QString buildTag() const;
    virtual QMap<QString,QString> buildEnvMap() const;
    virtual QMap<QString,QString> liteideEnvMap() const;
    virtual LiteApi::TargetInfo getTargetInfo();
    virtual QString envValue(LiteApi::IBuild *build, const QString &value);
    virtual QString buildPathEnvValue(LiteApi::IBuild *build, const QString &buildFilePath, const QString &value);
    virtual LiteApi::IBuildManager *buildManager() const;
    virtual void appendOutput(const QString &str, const QBrush &brush, bool active, bool updateExistsTextColor = true);
    virtual void execCommand(const QString &cmd, const QString &args, const QString &workDir,bool updateExistsTextColor = true, bool activateOutputCheck = true, bool navigate = true, bool command = true);
    virtual bool execGoCommand(const QStringList &args, const QString &workDir, bool waitFinish);
    QMap<QString,QString> buildEnvMap(LiteApi::IBuild *build, const QString &buildTag) const;
public:
    QString envToValue(const QString &value,const QMap<QString,QString> &liteEnv,const QProcessEnvironment &env);
    void loadEditorInfo(const QString &filePath);
    void loadBuildPath(const QString &buildPath, const QString &buildName, const QString &buildInfo);
    void loadBuildType(const QString &mimeType);
    bool isLockBuildRoot() const;
    QString currentBuildPath() const;
    void lockBuildRootByMimeType(const QString &path, const QString &mimeType);
signals:
    void buildPathChanged(const QString &buildPath);
public slots:
    void currentEnvChanged(LiteApi::IEnv*);
    void editorCreated(LiteApi::IEditor *editor);
    void currentEditorChanged(LiteApi::IEditor*);
    void execBuildAction(LiteApi::IBuild*,LiteApi::BuildAction*);
    void buildTask(LiteApi::IBuild *build, bool killOld, const QStringList &taskList);
    void execAction(const QString &mime,const QString &id);
    void extOutput(const QByteArray &output,bool bError);
    void extFinish(bool error,int exitCode, QString msg);
    void stopAction();
    void dbclickBuildOutput(const QTextCursor &cur);
    void enterTextBuildOutput(QString);
    void keyUpdownBuildOutput(int key);
    void config();
    void aboutToShowFolderContextMenu(QMenu *menu, LiteApi::FILESYSTEM_CONTEXT_FLAG flag, const QFileInfo &info, const QString &context);
    void fmctxExecuteFile();
    void fmctxDebugFile();
    void fmctxGoLockBuild();
    void fmctxGoBuildConfigure();
    void fmctxGoTool();
    void fmctxGofmt();
    void fmctxGodoc();
    void applyOption(const QString &option);
    void lockBuildRoot(bool b);
private:
    enum class GoBuildCheck { TestFile, CurrentOrRootPackage, ModulePackages };
    struct PendingGoBuild {
        GoBuildCheck check;
        QString path;
        QStringList arguments;
        QProcessEnvironment environment;
        QByteArray packageInfo;
        QStringList listFlags;
        bool cancelled = false;
    };
    struct BuildActionRequest {
        QString mime;
        QString id;
        QString editorPath;
        QMap<QString,QString> variables;
        QProcessEnvironment environment;
    };
    struct BuildTask {
        QString mime;
        QString editorPath;
        QStringList remaining;
        QString directory;
        QMap<QString,QString> variables;
    };

    struct OutputStream {
        std::unique_ptr<TextCodec::Decoder> decoder;
        QString pending;
        bool endedWithCarriageReturn = false;
    };

    void beginBuildOutput();
    void appendBuildOutput(const QString &text, bool error);
    void finishBuildOutput();
    void launchBuildAction(const BuildActionRequest &request);
    void cancelPendingBuild();
    void runAfterStop(std::function<void()> action);
    void submitBuildTask(LiteApi::IBuild *build, QStringList actions, bool killOld);
    bool buildRunning() const;
    bool finishPackageDiscovery(bool &error, int exitCode, QString &message);
    void startBuildProcess(const QString &cmd, const QString &args,
                           const QStringList &commandArguments, const QString &codec);
    std::optional<PendingGoBuild> m_pendingGoBuild;
    BuildTask m_task;
    std::function<void()> m_afterStop;
    QTimer m_terminateTimer;
    QTimer m_killTimer;
    LiteApi::GoToolchainQuery m_goToolchainQuery;
    OutputStream m_stdout;
    OutputStream m_stderr;
    QRegularExpression m_diagnosticPattern;
    bool m_interactiveOutput = false;
    bool m_lastInteractiveError = false;

protected:
    QMenu *m_nullMenu;
    LiteApi::IApplication   *m_liteApp;
    BuildManager    *m_buildManager;
    LiteApi::IBuild *m_build;
    QToolBar    *m_buildToolBar;
    QMenu       *m_buildMenu;
    QMap<QString,BuildBarInfo*> m_buildBarInfoMap;
    QString m_workDir;
    ProcessEx *m_process;
    TextOutput *m_output;
    QAction     *m_configAct;
    QAction     *m_stopAct;
    QAction     *m_clearAct;
    QAction     *m_outputAct;
    QMenu       *m_fmctxGoToolMenu;
    QMenu       *m_fmctxNoGoToolMenu;
    QAction     *m_fmctxExecuteFileAct;
    QAction     *m_fmctxDebugFileAct;
    QAction     *m_fmctxGoLockBuildAct;
    QAction     *m_fmctxGoBuildConfigAct;
    QAction     *m_fmctxGoBuildAct;
    QAction     *m_fmctxGoBuildAllAct;
    QAction     *m_fmctxGoInstallAct;
    QAction     *m_fmctxGoInstallAllAct;
    QAction     *m_fmctxGoTestAct;
    QAction     *m_fmctxGoTestAllAct;
    QAction     *m_fmctxGoCleanAct;
    QAction     *m_fmctxGoCleanAllAct;
    QAction     *m_fmctxGoFmtAct;
    QAction     *m_fmctxGoVetAct;
    QAction     *m_fmctxGodocAct;
    QCheckBox   *m_checkBoxLockBuild;
    QFileInfo   m_fmctxInfo;
    QString     m_buildMimeType;
    QString     m_buildRootPath;
    bool        m_bOutputAutoClear;
    bool        m_bLockBuildRoot;
    bool        m_bProjectBuild;
    bool        m_bFirstRunOutput;
    QMap<QString,QString> m_liteAppInfo;
    QMap<QString,QString> m_editorInfo;
    QMap<QString,QString> m_buildInfo;
};

#endif // LITEBUILD_H
