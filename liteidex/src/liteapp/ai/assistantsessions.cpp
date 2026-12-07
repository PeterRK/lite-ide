#include "assistantpanel.h"
#include "assistantmodelpicker.h"
#include "assistantsettings.h"
#include "assistanttranscript.h"
#include "assistantattachments.h"

#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFileDialog>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <functional>

namespace {
class ProjectPicker : public QComboBox
{
public:
    std::function<void()> refresh;
    void showPopup() override
    {
        refresh();
        QComboBox::showPopup();
    }
};

QString projectPath(const QString &path)
{
    return path.isEmpty() ? QString() : QFileInfo(path).canonicalFilePath();
}
}

bool AssistantPanel::discardDraft()
{
    if (m_prompt->toPlainText().isEmpty() && !m_attachments->count()) return true;
    return QMessageBox::question(this, tr("New chat"), tr("Discard the unsent message?"),
                                 QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Discard;
}

void AssistantPanel::buildProjectPicker(QHBoxLayout *layout)
{
    auto *picker = new ProjectPicker;
    m_project = picker;
    picker->setObjectName("assistantProject");
    picker->setAccessibleName(tr("Select project folder"));
    picker->setMinimumContentsLength(5);
    picker->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    layout->addWidget(picker, 1);
    m_workspace = projectPath(workspace());
    picker->refresh = [this, picker] {
        const QSignalBlocker blocker(picker);
        picker->clear();
        auto folders = m_settings->app->fileManager()->folderList();
        folders << workspace() << m_workspace;
        QStringList paths;
        for (const auto &folder : folders) {
            const auto path = projectPath(folder);
            if (!path.isEmpty() && !paths.contains(path)) paths << path;
        }
        QStringList names;
        for (const auto &path : paths) names << QDir(path).dirName();
        for (int i = 0; i < paths.size(); ++i) {
            picker->addItem(names[i].isEmpty() || names.count(names[i]) > 1 ? paths[i] : names[i], paths[i]);
            picker->setItemData(i, QDir::toNativeSeparators(paths[i]), Qt::ToolTipRole);
        }
        picker->addItem(tr("Select project folder"));
        picker->setCurrentIndex(m_workspace.isEmpty() ? picker->count() - 1 : picker->findData(m_workspace));
        picker->setToolTip(QDir::toNativeSeparators(m_workspace));
    };
    picker->refresh();
    connect(picker, &QComboBox::activated, this, [this, picker](int index) {
        auto next = picker->itemData(index).toString();
        if (next.isEmpty()) next = projectPath(QFileDialog::getExistingDirectory(this, tr("Select project folder"), m_workspace));
        if (!next.isEmpty() && next != m_workspace && discardDraft()) {
            m_workspace = next;
            newConversation();
            openConnection();
        }
        picker->refresh();
    });
}

void AssistantPanel::buildSessionList(QVBoxLayout *layout)
{
    m_sessions = new QWidget;
    auto *rows = new QVBoxLayout(m_sessions);
    rows->setContentsMargins(4, 4, 4, 0);
    m_sessionTitle = new QLabel(tr("Recent chats"));
    rows->addWidget(m_sessionTitle);
    m_sessionList = new QTreeWidget;
    m_sessionList->setObjectName("assistantSessions");
    m_sessionList->setAccessibleName(tr("Recent chats"));
    m_sessionList->setColumnCount(2);
    m_sessionList->setHeaderHidden(true);
    m_sessionList->setFrameShape(QFrame::NoFrame);
    m_sessionList->setStyleSheet("QTreeWidget { border: none; background: transparent; }"
                                "QTreeWidget::item { padding: 3px 2px; }");
    m_sessionList->setRootIsDecorated(false);
    m_sessionList->setUniformRowHeights(true);
    m_sessionList->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_sessionList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_sessionList->header()->setStretchLastSection(false);
    m_sessionList->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_sessionList->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    rows->addWidget(m_sessionList);
    m_more = new QPushButton(tr("Show more"));
    m_more->setFlat(true);
    rows->addWidget(m_more, 0, Qt::AlignLeft);
    rows->addStretch();
    m_more->hide();
    m_sessions->hide();
    layout->addWidget(m_sessions, 1);
    connect(m_more, &QPushButton::clicked, this, [this] { listSessions(m_sessionCursor); });
    const auto open = [this](QTreeWidgetItem *item) {
        if (m_conversation.state() == AssistantConversation::Ready && item->flags().testFlag(Qt::ItemIsEnabled))
            resumeSession(item->data(0, Qt::UserRole).toString(), m_listWorkspace);
    };
    connect(m_sessionList, &QTreeWidget::itemClicked, this, open);
    connect(m_sessionList, &QTreeWidget::itemActivated, this, open);
}

void AssistantPanel::showTranscript()
{
    ++m_listGeneration;
    m_recent->setChecked(false);
    m_sessions->hide();
    m_history->show();
}

void AssistantPanel::listSessions(const QString &cursor)
{
    const QString folder = m_workspace;
    const int generation = ++m_listGeneration;
    if (cursor.isEmpty()) {
        m_sessionList->clear();
        m_listWorkspace = folder;
        m_sessionTitle->setText(tr("Recent chats"));
        m_sessionList->hide();
        m_sessionCursor.clear();
    }
    m_recent->setChecked(true);
    m_history->hide();
    m_sessions->show();
    m_more->hide();
    m_status->hide();
    if (folder.isEmpty()) {
        m_sessionTitle->setText(tr("No recent chats"));
        return;
    }
    QJsonObject params{{"cwd", folder}, {"modelProviders", QJsonArray{m_provider}},
                       {"sourceKinds", QJsonArray{"cli", "vscode", "appServer"}}, {"sortKey", "updated_at"}, {"limit", cursor.isEmpty() ? 3 : 30}};
    if (m_signedIn) params.insert("currentAccountOnly", true);
    if (!cursor.isEmpty()) params.insert("cursor", cursor);
    m_client.request("thread/list", params, [this, generation, folder](const QJsonObject &result, const QString &error) {
        if (generation != m_listGeneration) return;
        if (!error.isEmpty()) {
            showError(error);
            m_more->setVisible(!m_sessionCursor.isEmpty());
            return;
        }
        for (const auto &value : result.value("data").toArray()) {
            const auto thread = value.toObject();
            const auto id = thread.value("id").toString();
            if (id.isEmpty() || thread.value("modelProvider") != m_provider ||
                QDir(thread.value("cwd").toString()) != QDir(folder)) continue;
            auto title = thread.value("name").toString().simplified();
            if (title.isEmpty()) title = thread.value("preview").toString().simplified();
            if (title.isEmpty()) title = tr("New chat");
            const auto date = QDateTime::fromSecsSinceEpoch(thread.value("updatedAt").toInteger());
            const auto when = date.date() == QDate::currentDate() ? date.time().toString("HH:mm")
                                                                 : date.date().toString(Qt::ISODate);
            auto *item = new QTreeWidgetItem(m_sessionList, {title, when});
            item->setToolTip(0, title);
            item->setData(0, Qt::UserRole, id);
            if (id == m_conversation.thread()) m_sessionList->setCurrentItem(item);
            if (thread.value("status").toObject().value("type") == "active")
                item->setDisabled(true);
        }
        const int count = m_sessionList->topLevelItemCount();
        m_sessionTitle->setText(count ? tr("Recent chats") : tr("No recent chats"));
        m_sessionList->setVisible(count > 0);
        m_sessionList->setMaximumHeight(count > 3 ? QWIDGETSIZE_MAX :
            count * m_sessionList->sizeHintForRow(0) + 2 * m_sessionList->frameWidth() + 2);
        m_sessionCursor = result.value("nextCursor").toString();
        m_more->setVisible(!m_sessionCursor.isEmpty());
    });
}

void AssistantPanel::resumeSession(const QString &id, const QString &cwd)
{
    if (id.isEmpty() || cwd.isEmpty()) return;
    if (id == m_conversation.thread()) {
        showTranscript();
        updateControls();
        return;
    }
    if (!discardDraft()) return;
    m_conversation.resume();
    ++m_listGeneration;
    updateControls();
    m_client.request("thread/resume", {{"threadId", id}, {"cwd", cwd}, {"modelProvider", m_provider}},
                     [this, id, cwd](const QJsonObject &result, const QString &error) {
        const auto thread = result.value("thread").toObject();
        if (!error.isEmpty() || thread.value("id") != id || result.value("modelProvider") != m_provider ||
            QDir(result.value("cwd").toString()) != QDir(cwd)) {
            m_conversation.ready();
            showError(error.isEmpty() ? tr("Invalid response from Codex.") : error);
            updateControls();
            return;
        }
        if (!m_conversation.thread().isEmpty())
            m_client.request("thread/unsubscribe", {{"threadId", m_conversation.thread()}}, {});
        m_conversation.setThread(id);
        m_workspace = cwd;
        m_lastDiff.clear();
        m_fileChanges.clear();
        m_prompt->clear();
        m_attachments->clear();
        m_history->clear();
        m_status->hide();
        showTranscript();
        m_initialPolicy = result.value("approvalPolicy");
        m_selectedReviewer.clear();
        m_configuredReviewer = m_initialPolicy == "never" ? QStringLiteral("never") : result.value("approvalsReviewer").toString();
        if (m_configuredReviewer == "guardian_subagent") m_configuredReviewer = "auto_review";
        m_configuredEffort = result.value("reasoningEffort").toString(m_configuredEffort);
        m_configuredSpeed = result.value("serviceTier").toString();
        const auto model = result.value("model").toString();
        int index = m_model->findData(model);
        if (index < 0 && !model.isEmpty()) {
            m_model->addItem(model, model);
            index = m_model->count() - 1;
        }
        if (index >= 0) m_model->setCurrentIndex(index);
        m_picker->forgetEffort(model);
        updateModelControls();
        if (thread.value("historyMode") == "paginated") {
            loadSessionTurns();
            return;
        }
        restoreTurns(thread.value("turns").toArray());
        m_conversation.finishResume();
        updateControls();
    });
}

void AssistantPanel::loadSessionTurns(const QString &cursor)
{
    QJsonObject params{{"threadId", m_conversation.thread()}, {"sortDirection", "asc"}, {"itemsView", "full"}, {"limit", 30}};
    if (!cursor.isEmpty()) params.insert("cursor", cursor);
    m_client.request("thread/turns/list", params, [this](const QJsonObject &result, const QString &error) {
        if (error.isEmpty()) {
            restoreTurns(result.value("data").toArray());
            const auto next = result.value("nextCursor").toString();
            if (!next.isEmpty()) { loadSessionTurns(next); return; }
        } else {
            showError(error);
        }
        m_conversation.finishResume();
        updateControls();
    });
}

void AssistantPanel::restoreTurns(const QJsonArray &turns)
{
    for (const auto &entry : turns) {
        const auto turn = entry.toObject();
        for (const auto &value : turn.value("items").toArray()) {
            const auto item = value.toObject();
            if (item.value("type") == "userMessage") {
                QStringList lines;
                QList<QPair<QString, QIcon>> attachments;
                for (const auto &part : item.value("content").toArray()) {
                    const auto input = part.toObject();
                    if (input.value("type") == "text") lines << input.value("text").toString();
                    else if (input.value("type") == "image") attachments.append({tr("Image"), {}});
                    else if (input.value("type") == "localImage")
                        attachments.append({QFileInfo(input.value("path").toString()).fileName(), {}});
                }
                m_history->userMessage(lines.join('\n'), attachments);
            } else {
                notify("item/completed", {{"threadId", m_conversation.thread()}, {"item", item}});
            }
        }
        if (turn.value("status") == "inProgress") m_conversation.recordResumedTurn(turn.value("id").toString());
        else m_history->finishTurn();
    }
}
