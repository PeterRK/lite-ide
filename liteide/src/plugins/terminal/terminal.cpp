/**************************************************************************
** This file is part of LiteIDE
**
** Copyright (c) 2011-2020 LiteIDE. All rights reserved.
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
// Module: terminal.cpp
// Creator: visualfc <visualfc@gmail.com>

#include "terminal.h"
#include "terminal_global.h"
#include "../liteapp/liteapp_global.h"
#include "vterm/vtermwidget.h"
#include "vterm/vtermcolor.h"
#include "liteenvapi/liteenvapi.h"
#include <QTabWidget>
#include <QFileInfo>
#include <QDir>
#include <QTime>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>
#include <QToolBar>
#include <QActionGroup>
#include <QTemporaryFile>
#include <QRegularExpression>
#include <QApplication>
#include <QStandardPaths>
//lite_memory_check_begin
#if defined(WIN32) && defined(_MSC_VER) &&  defined(_DEBUG)
     #define _CRTDBG_MAP_ALLOC
     #include <stdlib.h>
     #include <crtdbg.h>
     #define DEBUG_NEW new( _NORMAL_BLOCK, __FILE__, __LINE__ )
     #define new DEBUG_NEW
#endif
//lite_memory_check_end

#ifdef Q_OS_WIN
static Command makeCommand(const QString &name, const QString &path, const QStringList &args = QStringList(), const QStringList &loginArgs = QStringList())
{
    Command cmd;
    cmd.name = name;
    cmd.path = path;
    cmd.args = args;
    cmd.loginArgs = loginArgs;
    return cmd;
}

static QString checkFile(const QStringList &dirList, const QString &filePath)
{
    foreach (QString root, dirList) {
        QFileInfo info(root,filePath);
        if (info.isFile() && info.isExecutable()) {
            return QDir::toNativeSeparators(info.filePath());
        }
    }
    return QString();
}

static QStringList pathDirectories(const QProcessEnvironment &env)
{
    QStringList dirs;
    const QStringList entries = env.value("PATH").split(QDir::listSeparator(), Qt::SkipEmptyParts);
    for (QString dir : entries) {
        dir = dir.trimmed();
        if (dir.size() > 2 && dir.startsWith('"') && dir.endsWith('"')) {
            dir = dir.mid(1, dir.size() - 2);
        }
        if (!dir.isEmpty()) dirs.append(dir);
    }
    return dirs;
}

static QString findExecutableInPath(const QString &name, const QProcessEnvironment &env)
{
    const auto paths = pathDirectories(env);
    if (paths.isEmpty()) return {};
    const QString found = QStandardPaths::findExecutable(name, paths);
    return found.isEmpty() ? QString() : QDir::toNativeSeparators(found);
}

static QString GetWindowGitBash()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    QStringList dirList;
    dirList << env.value("ProgramW6432","C:\\Program Files");
    dirList << env.value("ProgramFiles","C:\\Program Files");
    return checkFile(dirList,"Git\\bin\\bash.exe");
}

static QString GetWindowPwsh()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    QString pwsh = findExecutableInPath(QStringLiteral("pwsh.exe"), env);
    if (!pwsh.isEmpty()) {
        return pwsh;
    }
    QStringList dirList;
    dirList << env.value("ProgramFiles","C:\\Program Files");
    dirList << env.value("ProgramW6432","C:\\Program Files");
    dirList << env.value("LOCALAPPDATA");
    foreach (const QString &relative, QStringList() << "PowerShell\\7\\pwsh.exe"
                                                     << "PowerShell\\7-preview\\pwsh.exe"
                                                     << "Microsoft\\WindowsApps\\pwsh.exe") {
        pwsh = checkFile(dirList, relative);
        if (!pwsh.isEmpty()) {
            return pwsh;
        }
    }
    return QString();
}

static QString GetWindowPowerShell()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString inPath = findExecutableInPath(QStringLiteral("powershell.exe"), env);
    if (!inPath.isEmpty()) {
        return inPath;
    }
    QStringList dirList;
    dirList << env.value("windir","C:\\Windows");
    return checkFile(dirList,"System32\\WindowsPowerShell\\v1.0\\powershell.exe");
}

static QString GetWindowsShell()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString inPath = findExecutableInPath(QStringLiteral("cmd.exe"), env);
    if (!inPath.isEmpty()) {
        return inPath;
    }
    const QString windir = env.value("windir","C:\\Windows");
    return checkFile(QStringList() << windir, "System32\\cmd.exe");
}
#endif

static QStringList GetUnixShellList()
{
    QFile f("/etc/shells");
    if (!f.open(QFile::ReadOnly)) {
        return QStringList();
    }
    QStringList shells;
    QString ar = QString::fromUtf8(f.readAll());
    foreach (QString line, ar.split("\n")) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith("#")) {
            continue;
        }
        int pos = line.indexOf("#");
        if (pos > 0) {
            line = line.left(pos).trimmed();
        }
        shells << line;
    }
    return  shells;
}

Terminal::Terminal(LiteApi::IApplication *app, QObject *parent) : LiteApi::ITerminal(parent),
    m_liteApp(app)
{
    qRegisterMetaType<TabInfoData>("TabInfoData");

    m_widget = new QWidget;
    m_tab = new LiteTabWidget(QSize(16,16));
    m_tab->tabBar()->setTabsClosable(true);
    m_tab->tabBar()->setElideMode(Qt::ElideNone);


    QVBoxLayout *layout = new QVBoxLayout(m_widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_tab->tabBarWidget());
    layout->addWidget(m_tab->stackedWidget());

    m_newTabAct = new QAction(tr("New"),this);
    m_newTabAct->setToolTip(tr("Open a new terminal"));
    connect(m_newTabAct,SIGNAL(triggered()),this,SLOT(newTerminal()));
    m_closeAllTabAct = new QAction(tr("CloseAll"),this);
    m_closeAllTabAct->setToolTip(tr("Close all terminal"));
    connect(m_closeAllTabAct,SIGNAL(triggered()),this,SLOT(closeAllTab()));
#ifndef Q_OS_WIN
    m_loadEnvAct = new QAction(QIcon("icon:images/reload.png"),tr("LoadEnv"),this);
    m_loadEnvAct->setToolTip(tr("Current terminal load environment from LiteIDE"));
    connect(m_loadEnvAct,SIGNAL(triggered()),this,SLOT(tabLoadEnv()));
#endif

    QList<QAction*> actions;
    m_filterMenu = new QMenu(tr("Filter"));
    m_filterMenu->setIcon(QIcon("icon:images/filter.png"));
#ifdef Q_OS_WIN
    QString bash = GetWindowGitBash();
    QString pwsh = GetWindowPwsh();
    QString powershell = GetWindowPowerShell();
    QString shell = GetWindowsShell();
    if (!pwsh.isEmpty()) {
        m_cmdList.append(makeCommand("pwsh",pwsh));
    }
    if (!powershell.isEmpty()) {
        m_cmdList.append(makeCommand("powershell",powershell));
    }
    if (!shell.isEmpty()) {
        m_cmdList.append(makeCommand("cmd",shell));
    }
    if (!bash.isEmpty()) {
        m_cmdList.append(makeCommand("bash",bash));
    }
#else
    QStringList shellList = GetUnixShellList();
    shellList.prepend("/bin/bash");
    shellList.append("/bin/sh");
    shellList.removeDuplicates();
    foreach (QString shell, shellList) {
        QFileInfo info(shell);
        if (!info.isAbsolute() || !info.isFile() || !info.isExecutable()) {
            continue;
        }
        Command cmd;
        cmd.name = info.fileName();
        cmd.path = info.filePath();
        cmd.loginArgs << "-l";
        m_cmdList << cmd;
    }
#endif
    m_curName = m_cmdList.isEmpty() ? QString() : m_cmdList[0].name;
    const QString savedCommand = m_liteApp->settings()->value(TERMINAL_CURCMD).toString();
    foreach (const Command &cmd, m_cmdList) {
        if (cmd.name == savedCommand) {
            m_curName = savedCommand;
            break;
        }
    }
    m_loginMode = m_liteApp->settings()->value(TERMINAL_LOGINSHELL,false).toBool();
#ifdef Q_OS_WIN
    m_loginMode = false;
#endif

    if (m_cmdList.isEmpty()) {
        m_newTabAct->setEnabled(false);
        layout->addWidget(new QLabel(tr("No executable shell found."), m_widget));
    } else {
        m_newTabAct->setText(tr("New")+" ["+m_curName+"]");
    }

#ifndef Q_OS_WIN
    m_loginModeAct = new QAction(tr("Login Mode (shell --login)"),this);
    m_loginModeAct->setCheckable(true);
    m_loginModeAct->setChecked(m_loginMode);
    m_filterMenu->addAction(m_loginModeAct);
    connect(m_loginModeAct,SIGNAL(toggled(bool)),this,SLOT(toggledLoginMode(bool)));
#endif

    if (m_cmdList.size() > 1) {
        QActionGroup *group = new QActionGroup(this);
        foreach (Command cmd, m_cmdList) {
            QString info = cmd.name+"\t"+cmd.path;
            if (!cmd.args.isEmpty()) {
                info += " "+cmd.args.join(" ");
            }
            QAction *act = new QAction(info,this);
            act->setData(cmd.name);
            act->setCheckable(true);
            act->setToolTip(cmd.path);
            if (m_curName == cmd.name) {
                act->setChecked(true);
            }
            group->addAction(act);
        }
        connect(group,SIGNAL(triggered(QAction*)),this,SLOT(triggeredCmd(QAction*)));
        m_filterMenu->addSeparator();
        m_filterMenu->addActions(group->actions());
        actions << m_filterMenu->menuAction();
    }

    actions << m_newTabAct;
#ifndef Q_OS_WIN
    m_loadEnvAct->setEnabled(!m_cmdList.isEmpty());
    actions << m_loadEnvAct;
#endif

    m_listMenu = new QMenu;
    m_listGroup = new QActionGroup(this);
    m_tab->setListMenu(m_listMenu);
    connect(m_listMenu,SIGNAL(aboutToShow()),this,SLOT(aboutToShowListMenu()));
    connect(m_listGroup,SIGNAL(triggered(QAction*)),this,SLOT(triggeredListAction(QAction*)));


    m_toolWindowAct = m_liteApp->toolWindowManager()->addToolWindow(Qt::BottomDockWidgetArea,m_widget,"Terminal",tr("Terminal"),true,actions);
    connect(m_toolWindowAct,SIGNAL(toggled(bool)),this,SLOT(visibilityChanged(bool)));
    connect(m_tab,SIGNAL(tabCloseRequested(int)),this,SLOT(tabCloseRequested(int)));
    connect(m_tab,SIGNAL(currentChanged(int)),this,SLOT(tabCurrentChanged(int)));

    applyOption(OPTION_TERMIANL);

    connect(m_liteApp,SIGNAL(loaded()),this,SLOT(appLoaded()));
    connect(m_liteApp->optionManager(),SIGNAL(applyOption(QString)),this,SLOT(applyOption(QString)));

    m_liteApp->extension()->addObject("LiteApi.ITerminal",this);

    qApp->installEventFilter(this);

}

#ifdef Q_OS_MAC
static QMap<QString,QString> getProcessWorkDirList(const QStringList &pids)
{
    QMap<QString,QString> kv;
    QProcess p;
    p.start("lsof",QStringList() << "-a" << "-p" << pids.join(",") << "-d" << "cwd" << "-Fn");
    if (!p.waitForStarted(1000)) {
        return kv;
    }
    if (!p.waitForFinished(3000)) {
        p.kill();
        return kv;
    }
    QByteArray ar = p.readAllStandardOutput();
    QStringList lines = QString::fromUtf8(ar).split("\n",Qt::SkipEmptyParts);
//    p4153
//    fcwd
//    n/Users/vfc
    QString pid;
    for (const auto &line : lines) {
        if (line.startsWith('p')) pid = line.mid(1);
        else if (!pid.isEmpty() && line.startsWith("n/")) kv[pid] = line.mid(1);
    }
    return kv;
}
#elif defined(Q_OS_WIN)
static QMap<QString,QString> getProcessWorkDirList(const QStringList &pids)
{
    QMap<QString,QString> kv;
    return kv;
}
#else
static QMap<QString,QString> getProcessWorkDirList(const QStringList &pids)
{
    QMap<QString,QString> kv;
    if (QDir("/proc").exists()) {
        foreach (QString pid, pids) {
            QFileInfo info("/proc/"+pid+"/cwd");
            if (info.isSymLink()) {
                kv[pid] = info.symLinkTarget();
            }
        }
    } else {
//        pwdx 9194 9947
//        9194: /home/my
//        9947: /home/my
        QProcess p;
        p.start("pwdx",pids);
        if (!p.waitForStarted(1000)) {
            return kv;
        }
        if (!p.waitForFinished(3000)) {
            p.kill();
            return kv;
        }
        QByteArray ar = p.readAllStandardOutput();
        QStringList lines = QString::fromUtf8(ar).split("\n",Qt::SkipEmptyParts);
        for (const auto &line : lines) {
            const auto separator = line.indexOf(": /");
            if (separator > 0) kv[line.left(separator)] = line.mid(separator + 2);
        }
    }
    return kv;
}
#endif


Terminal::~Terminal()
{
    m_liteApp->settings()->beginGroup("terminal/tabs");
    if (!m_cmdList.isEmpty()) m_liteApp->settings()->remove("");
    QStringList pids;
    for (int i = 0; i < m_tab->count(); i++) {
        TabInfoData data = m_tab->tabData(i).value<TabInfoData>();
        if (!data.pid.isEmpty()) {
            pids << data.pid;
        }
    }
    // check pid
    QMap<QString,QString> kv;
    if (!pids.isEmpty()) kv = getProcessWorkDirList(pids);
    for (int i = 0; i < m_tab->count(); i++) {
        QString key = QString("%1").arg(i);
        TabInfoData data = m_tab->tabData(i).value<TabInfoData>();
        data.title = m_tab->tabBar()->tabText(i);
        if (!data.pid.isEmpty()) {
            QString dir = kv[data.pid];
            if (!dir.isEmpty()) {
                data.dir = dir;
                data.title = makeTitle(QFileInfo(dir).fileName());
            }
        }
        m_liteApp->settings()->setValue(key,QVariant::fromValue(data));
    }

    m_liteApp->settings()->endGroup();

    closeAllTab();

    m_listMenu->clear();
    delete m_listMenu;
    delete m_filterMenu;
    qDeleteAll(m_listGroup->actions());
    delete m_listGroup;
    delete m_tab;
    delete m_widget;
}

void Terminal::openDefaultTerminal(const QString &workDir)
{
    m_toolWindowAct->setChecked(true);
    if (m_cmdList.isEmpty()) return;

    QString dir = QDir::cleanPath(QDir::fromNativeSeparators(workDir));

    for (int i = 0; i < m_tab->count(); i++) {
        TabInfoData data = m_tab->tabData(i).value<TabInfoData>();
        QString pwd = getTabCurrentWorkDir(i); // check current work dir is same
        if (data.dir == dir && pwd == dir && data.cmd == m_curName) {
            if (!data.open) {
                m_tab->setCurrentIndex(i);
                return;
            } else {
                VTermWidget *widget = (VTermWidget*)m_tab->widget(i);
                if (widget && widget->process()->processList() == 1) {
                    m_tab->setCurrentIndex(i);
                    widget->setFocus();
                    return;
                }
            }
        }
    }


    QString cmdName = m_curName;
    dir = QDir::toNativeSeparators(workDir);
    VTermWidget *term = new VTermWidget(m_liteApp, m_terminalFont, m_widget);

    QString title = makeTitle(QFileInfo(dir).fileName());
    int index = m_tab->addTab(term,title,dir);
    m_tab->setCurrentIndex(index);
    openTerminal(index,term,cmdName,m_loginMode,dir);
}

void Terminal::appLoaded()
{
    if (m_cmdList.isEmpty()) return;
    m_liteApp->settings()->beginGroup("terminal/tabs");
    foreach(QString key,m_liteApp->settings()->childKeys()) {
        TabInfoData data = m_liteApp->settings()->value(key).value<TabInfoData>();
        if (!data.cmd.isEmpty() && !data.title.isEmpty()) {
            VTermWidget *widget = new VTermWidget(m_liteApp,m_terminalFont, m_widget);
            int index = m_tab->addTab(widget,data.title,QDir::toNativeSeparators(data.dir));
            data.open = false;
            m_tab->setTabData(index,QVariant::fromValue(data));
        }
    }
    m_liteApp->settings()->endGroup();
    if (m_tab->count() >= 1) {
        m_tab->setCurrentIndex(m_tab->count()-1);
    }
}

void Terminal::aboutToShowListMenu()
{
    m_listMenu->clear();
    QList<QAction*> actions = m_listGroup->actions();
    qDeleteAll(actions);

    for (int i = 0; i < m_tab->count(); i++) {
        TabInfoData data = m_tab->tabData(i).value<TabInfoData>();
        QString info;
        if (data.login) {
            info = QString("%1\t[%2 --login]").arg(m_tab->tabText(i),data.cmd);
        } else {
            info = QString("%1\t[%2]").arg(m_tab->tabText(i),data.cmd);
        }
        QAction *act = new QAction(info,m_listGroup);
        act->setData(i);
        act->setCheckable(true);
        m_listGroup->addAction(act);
        if (m_tab->currentIndex() == i) {
            act->setChecked(true);
        }
    }
    m_listMenu->addActions(m_listGroup->actions());
    if (m_tab->count() > 0) {
        m_listMenu->addSeparator();
        m_listMenu->addAction(m_closeAllTabAct);
    }
}

void Terminal::triggeredListAction(QAction *act)
{
    int index = act->data().toInt();
    m_tab->setCurrentIndex(index);
}

void Terminal::updateFont()
{
    QString fontFamily = m_liteApp->settings()->value(TERMINAL_FAMILY,TERMINAL_FAMILY_DEFAULT).toString();
    int fontSize = m_liteApp->settings()->value(TERMINAL_FONTSIZE,12).toInt();
    int fontZoom = m_liteApp->settings()->value(TERMINAL_FONTZOOM,100).toInt();
    bool antialias = m_liteApp->settings()->value(TERMINAL_ANTIALIAS,true).toBool();


    if (!QFontDatabase::hasFamily(fontFamily)) {
        fontFamily = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
    }
    m_terminalFont.setFamily(fontFamily);
    m_terminalFont.setPointSize(fontSize*fontZoom/100.0);
    if (antialias) {
        m_terminalFont.setStyleStrategy(QFont::PreferAntialias);
    } else {
        m_terminalFont.setStyleStrategy(QFont::NoAntialias);
    }
}


Command Terminal::lookupCommand(const QString &name)
{
    foreach(Command cmd, m_cmdList) {
        if (cmd.name == name) {
            return  cmd;
        }
    }
    return m_cmdList.value(0);
}

void Terminal::openTerminal(int index, VTermWidget *term, const QString &cmdName, bool login, const QString &workdir)
{
    Command cmd = lookupCommand(cmdName);
    if (cmd.path.isEmpty()) return;

    term->setFocus();
    term->updateGeometry();

    connect(term,SIGNAL(titleChanged(QString)),this,SLOT(termTitleChanged(QString)));
    connect(term,SIGNAL(exited()),this,SLOT(termExited()));
    connect(term,SIGNAL(started()),this,SLOT(termStarted()));

    // check valid or home
    QString dir;
    if (QDir(workdir).exists()) {
        dir = workdir;
    } else {
        dir = QDir::homePath();
    }
    dir = QDir::cleanPath(dir);

    QString info;
    QString attr;
    if (!cmd.loginArgs.isEmpty()) {
        if (login) {
            attr = "login shell";
        } else {
            attr = "non-login shell";
        }
    } else {
        login = false;
        attr = "open shell";
    }
    info = QString("%1: %2 [%3] in %4").arg(QTime::currentTime().toString("hh:mm:ss")).arg(attr).arg(cmd.path).arg(dir);

    term->inputWrite(term_color(info,TERM_COLOR_DEFAULT,TERM_COLOR_DEFAULT,TERM_ATTR_BOLD).toUtf8());
    term->inputWrite("\r\n");
    if (login) {
        term->inputWrite(term_color("Warning, the Login Shell Go environment may be different from LiteIDE.",TERM_COLOR_RED,TERM_COLOR_DEFAULT,TERM_ATTR_BOLD).toUtf8());
        term->inputWrite("\r\n");
        term->inputWrite(term_color("Please use LoadEnv action to load environment from LiteIDE if need.",TERM_COLOR_RED,TERM_COLOR_DEFAULT,TERM_ATTR_BOLD).toUtf8());
        term->inputWrite("\r\n");
    }

    QStringList args = cmd.args;
    QProcessEnvironment env;
    if (login) {
        args.append(cmd.loginArgs);
        env = QProcessEnvironment::systemEnvironment();
    } else {
        env = LiteApi::getGoEnvironment(m_liteApp);
    }

    term->start(cmd.path,args,dir,env.toStringList());
    if (!term->isStarted()) {
        const auto message = tr("Could not start shell %1").arg(cmd.path);
        term->inputWrite((message + "\r\n" + term->process()->lastError() + "\r\n").toUtf8());
        m_tab->setTabData(index, QVariant());
        return;
    }

    TabInfoData data;
    data.cmd = cmd.name;
    data.dir = QDir::fromNativeSeparators(dir);
    data.login = login;
    data.open = true;
    data.pid = QString("%1").arg(term->process()->pid());

    m_tab->setTabData(index,QVariant::fromValue(data));
}

QString Terminal::makeTitle(const QString &baseName) const
{
    bool rename = false;
    int index = 0;
    for (int i = 0; i < m_tab->count(); i++) {
        QString name = m_tab->tabText(i);
        if (name == baseName) {
            rename = true;
            index++;
        }
        if (name.startsWith(baseName+" (")) {
            index++;
        }
    }
    if (!rename) {
        return baseName;
    }
    return QString("%1 (%2)").arg(baseName).arg(index);
}

QString Terminal::getTabCurrentWorkDir(int index) const
{
    TabInfoData data = m_tab->tabData(index).value<TabInfoData>();
    if (!data.open) {
        return data.dir;
    }
    VTermWidget *widget = static_cast<VTermWidget*>(m_tab->widget(index));
    QString pid = QString("%1").arg(widget->process()->pid());
    QMap<QString,QString> kv = getProcessWorkDirList(QStringList() << pid);
    QString dir = kv[pid];
    if (!dir.isEmpty()) {
        return dir;
    }
    return data.dir;
}

bool Terminal::eventFilter(QObject *obj, QEvent *e)
{
    if (e->type() == QEvent::ShortcutOverride && qApp->focusWidget() == m_tab->currentWidget() &&
        static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) {
        e->accept();
    }
    return QObject::eventFilter(obj,e);
}

void Terminal::newTerminal()
{
    if (m_cmdList.isEmpty()) return;
    QString cmdName = m_curName;
    QString dir;
    LiteApi::IEditor *editor = m_liteApp->editorManager()->currentEditor();
    if (editor && !editor->filePath().isEmpty()) {
        dir = QFileInfo(editor->filePath()).path();
    }
    if (dir.isEmpty()) {
        dir = QDir::homePath();
    }
    dir = QDir::toNativeSeparators(dir);
    QString title = makeTitle(QFileInfo(dir).fileName());
    VTermWidget *term = new VTermWidget(m_liteApp, m_terminalFont, m_widget);
    int index = m_tab->addTab(term,title,QDir::toNativeSeparators(dir));

    m_tab->setCurrentIndex(index);
    openTerminal(index,term,cmdName,m_loginMode,dir);
}

void Terminal::tabLoadEnv()
{
    int index = m_tab->currentIndex();
    if (index >= 0) {
        this->loadEnv(index);
    }
}

void Terminal::visibilityChanged(bool b)
{
    if (!b) {
        return;
    }
    if (m_tab->count() == 0) {
        newTerminal();
    }
    QWidget *widget = m_tab->currentWidget();
    if (widget) {
        widget->setFocus();
    }
    //deploy load
    tabCurrentChanged(m_tab->currentIndex());
}

void Terminal::termExited()
{
    VTermWidget *widget = static_cast<VTermWidget*>(sender());
    int index = m_tab->indexOf(widget);
    if (index >= 0) {
        m_tab->removeTab(index);
    }
    widget->deleteLater();
}

void Terminal::termStarted()
{
//    VTermWidget *widget = static_cast<VTermWidget*>(sender());
//    int index = m_tab->indexOf(widget);
//    if (index >= 0) {
//        this->loadEnv(index);
//    }
}

void Terminal::loadEnv(int index)
{
    VTermWidget *widget = static_cast<VTermWidget*>(m_tab->widget(index));
    if (!widget || !widget->isStarted() || widget->process()->processList() > 1) {
        return;
    }
    // Treat paths and values as literal data, including quotes and dollar signs.
    const auto quote = [](QString value) {
        return "'" + value.replace('\'', "'\\''").toUtf8() + "'";
    };
    QTemporaryFile file;
    if (!file.open()) return;
    const auto path = quote(file.fileName());
    QByteArray script = "/bin/rm -f " + path + "\necho 'Loading environment from LiteIDE.'\n";
    const auto env = LiteApi::getGoEnvironment(m_liteApp);
    static const QRegularExpression validKey(QStringLiteral("\\A[A-Za-z_][A-Za-z_0-9]*\\z"));
    for (const auto &key : env.keys()) {
        if (validKey.match(key).hasMatch())
            script += "export " + key.toUtf8() + "=" + quote(env.value(key)) + "\n";
    }
    if (file.write(script) != script.size() || !file.flush()) return;
    file.close();
    const auto shell = m_tab->tabData(index).value<TabInfoData>().cmd;
    const QByteArray command = (shell == "sh" || shell == "dash" ? ". " : "source ") + path + "\n";
    if (widget->process()->write(command) == command.size()) file.setAutoRemove(false);
}

void Terminal::termTitleChanged(QString title)
{
    VTermWidget *widget = static_cast<VTermWidget*>(sender());
    int index = m_tab->indexOf(widget);
    if (index >= 0) {
        m_tab->setTabToolTip(index,title);
    }
}

void Terminal::tabCloseRequested(int index)
{
    VTermWidget *widget = static_cast<VTermWidget*>(m_tab->widget(index));
    m_tab->removeTab(index);
    if (widget) {
        this->disconnect(widget,0,this,0);
        widget->deleteLater();
    }
}

void Terminal::tabCurrentChanged(int index)
{
    //deploy load
    if (!m_widget->isVisible()) {
        return;
    }
    TabInfoData data = m_tab->tabData(index).value<TabInfoData>();
    if (data.cmd.isEmpty()) {
        return;
    }
    if (data.open) {
        VTermWidget *term = static_cast<VTermWidget*>(m_tab->widget(index));
        term->setFocus();
        return;
    }
    VTermWidget *term = static_cast<VTermWidget*>(m_tab->widget(index));
    openTerminal(index,term,data.cmd,data.login,data.dir);
}

void Terminal::closeAllTab()
{
    for (int i = m_tab->count()-1; i >= 0; i--) {
        VTermWidget *widget = static_cast<VTermWidget*>(m_tab->widget(i));
        m_tab->removeTab(i);
        if (widget) {
            disconnect(widget,0,this,0);
            widget->deleteLater();
        }
    }
}

void Terminal::triggeredCmd(QAction *act)
{
    m_curName = act->data().toString();
    m_liteApp->settings()->setValue(TERMINAL_CURCMD,m_curName);
    m_newTabAct->setText(tr("New")+ " ["+m_curName+"]");
}



void Terminal::toggledLoginMode(bool checked)
{
    m_loginMode = checked;
    m_liteApp->settings()->setValue(TERMINAL_LOGINSHELL,m_loginMode);
}

void Terminal::applyOption(const QString &opt)
{
    if (opt == OPTION_TERMIANL) {
        updateFont();
    }
}
