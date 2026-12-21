// Runs inside the packaged IDE against the local protocol fixture in assistant.py.
#include "liteapi/liteapi.h"
#include "liteapi/liteids.h"

#include <QAction>
#include <QCheckBox>
#include <QClipboard>
#include <QFileDialog>
#include <QListWidget>
#include <QTemporaryDir>
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFontComboBox>
#include <QInputMethodEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QScreen>
#include <QSlider>
#include <QTabBar>
#include <QSpinBox>
#include <QKeyEvent>
#include <QTextBrowser>
#include <QTimer>
#include <QTreeWidget>
#include <QToolButton>
#include <QWheelEvent>
#include <functional>

namespace {
// Observe the geometry Qt actually paints without querying the document,
// which would force lazy text layout to finish and mask intermediate frames.
class FirstPagePaint : public QObject
{
public:
    explicit FirstPagePaint(QWidget *page) { page->installEventFilter(this); }
    int height = -1;

    bool eventFilter(QObject *page, QEvent *event) override
    {
        if (event->type() == QEvent::Paint && height < 0)
            height = static_cast<QWidget *>(page)->height();
        return false;
    }
};

bool waitUntil(const std::function<bool()> &condition)
{
    QElapsedTimer timeout;
    timeout.start();
    while (!condition() && timeout.elapsed() < 5000) {
        QEventLoop loop;
        QTimer::singleShot(10, &loop, &QEventLoop::quit);
        loop.exec();
    }
    return condition();
}

QPushButton *button(QWidget *parent, const char *label)
{
    for (auto *control : parent->findChildren<QPushButton *>()) {
        if (control->text() == QCoreApplication::translate("AssistantPanel", label) ||
            control->accessibleName() == QCoreApplication::translate("AssistantPanel", label))
            return control;
    }
    return nullptr;
}
}

QByteArray verifyAssistant(LiteApi::IApplication *app)
{
    auto *window = app->mainWindow();
    const auto action = [app]() -> QAction * {
        auto *menu = app->actionManager()->loadMenu(ID_MENU_VIEW);
        for (auto *entry : menu->actions()) {
            if (entry->objectName() == "AiAssistant" && entry->isVisible())
                return entry;
        }
        return nullptr;
    };
    const auto restored = qEnvironmentVariable("LITEIDE_ASSISTANT_RESTORE");
    if (!restored.isEmpty()) {
        if (!action()) return "assistant unavailable after restart";
        action()->setChecked(true);
        auto *panel = window->findChild<QWidget *>("assistantPanel");
        if (!panel) return "assistant did not reopen";
        auto *provider = panel->findChild<QComboBox *>("assistantConnection");
        auto *model = panel->findChild<QComboBox *>("assistantModel");
        if (!provider || !model || provider->currentData() != restored) return "provider not restored on startup";
        if (restored == "chatgpt") {
            if (!waitUntil([&] { return button(panel, "Sign in with ChatGPT")->isVisible(); }))
                return "saved ChatGPT connection did not start";
            provider->setCurrentIndex(provider->findData("deepseek"));
        }
        if (!waitUntil([&] { return model->currentData() == "deepseek-flash"; }))
            return "DeepSeek connection did not start";
        if (restored == "deepseek") {
            if (provider->findData("configured") < 0) return "missing Codex default";
            provider->setCurrentIndex(provider->findData("configured"));
            if (!waitUntil([&] { return provider->currentData() == "chatgpt" && provider->toolTip() == "test"; }))
                return "could not return to Codex configuration";
        }
        return {};
    }
    if (action()) return "missing executable should hide the panel";
    bool settingsOk = false;
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog) return;
        auto *path = dialog->findChild<QLineEdit *>("assistantExecutable");
        auto *key = dialog->findChild<QLineEdit *>("assistantKey");
        auto *tree = dialog->findChild<QTreeWidget *>("navigation");
        auto *buttons = dialog->findChild<QDialogButtonBox *>();
        if (!path || !key || !tree || !buttons || !tree->currentItem() || tree->currentItem()->parent()) {
            dialog->reject();
            return;
        }
        if (qEnvironmentVariable("LITEIDE_ASSISTANT_LOCALE") == "zh_CN") {
            const auto chineseHeading = [](QLineEdit *field, const QString &text) {
                for (auto *label : field->parentWidget()->findChildren<QLabel *>())
                    if (label->buddy() == field && label->text() == text) return true;
                return false;
            };
            if (tree->currentItem()->text(0) != QStringLiteral("AI 助手") ||
                tree->findItems(QStringLiteral("常规"), Qt::MatchExactly).isEmpty() ||
                !chineseHeading(path, QStringLiteral("Codex 可执行文件")) ||
                !chineseHeading(key, QStringLiteral("DeepSeek API 密钥"))) {
                dialog->reject();
                return;
            }
        }
        path->setText(qEnvironmentVariable("LITEIDE_ASSISTANT_FIXTURE"));
        buttons->button(QDialogButtonBox::Ok)->click();
        settingsOk = true;
    });
    app->optionManager()->exec("option/assistant");
    if (!settingsOk) return "AI Assistant settings did not open at the top level";
    if (!action()) return "applying executable did not activate panel";
    if (QFile::exists(qEnvironmentVariable("LITEIDE_ASSISTANT_TRACE"))) return "app-server started before opening the panel";
    auto *edge = window->findChild<QTabBar *>("rightPanelTabs");
    if (!edge || !edge->isVisible()) return "Collapsed assistant tab is unavailable";
    edge->tabBarClicked(0);
    auto *panel = window->findChild<QWidget *>("assistantPanel");
    if (!panel || !waitUntil([&] { return panel->isVisible() && !edge->isVisible(); }))
        return "panel did not open";
    auto *folderAction = app->actionManager()->actionInfo("ToolWindow_Folders");
    auto *folders = window->findChild<QTabBar *>("leftPanelTabs");
    if (!folders || !folderAction || !folderAction->action) return "Folder panel action missing";
    folderAction->action->setChecked(false);
    if (!panel->isVisible() || !folders->isVisible()) return "Collapsing folders also closed the assistant";
    action()->trigger();
    if (!edge->isVisible() || !folders->isVisible()) return "Collapsed side tabs missing";
    edge->tabBarClicked(0);
    if (!panel->isVisible() || !folders->isVisible()) return "Reopening the assistant also opened folders";
    app->toolWindowManager()->moveToolWindow(Qt::RightDockWidgetArea, Qt::LeftDockWidgetArea, action(), false);
    if (folders->count() != 2 || !folders->isVisible() || edge->isVisible() || !panel->isVisible())
        return "Assistant did not share the left sidebar";
    folders->tabBarClicked(0);
    if (panel->isVisible()) return "Folder tab did not switch away from the assistant";
    folders->tabBarClicked(1);
    if (!panel->isVisible() || window->findChild<QWidget *>("assistantPanel") != panel)
        return "Switching sidebar tabs lost the assistant instance";
    auto *provider = panel->findChild<QComboBox *>("assistantConnection");
    auto *model = panel->findChild<QComboBox *>("assistantModel");
    auto *speed = panel->findChild<QToolButton *>("assistantSpeed");
    auto *picker = panel->findChild<QToolButton *>("assistantModelPicker");
    auto *popup = panel->findChild<QFrame *>("assistantModelPopup");
    auto *composer = panel->findChild<QFrame *>("assistantComposer");
    auto *add = panel->findChild<QToolButton *>("assistantAttachButton");
    auto *history = panel->findChild<QScrollArea *>("assistantHistory");
    auto *effort = panel->findChild<QSlider *>("assistantEffort");
    auto *reviewer = panel->findChild<QComboBox *>("assistantReviewer");
    const auto reply = [panel]() { return panel->findChild<QTextBrowser *>("assistantReply"); };
    const auto containsReply = [panel](const QString &text) {
        for (auto *view : panel->findChildren<QTextBrowser *>("assistantReply"))
            if (view->toPlainText().contains(text)) return true;
        return false;
    };
    auto *prompt = panel->findChild<QPlainTextEdit *>("assistantPrompt");
    if (!picker || !popup || !composer || !add || !provider || !model || !speed || !history || !effort || !reviewer || !prompt) return "missing controls";
    const auto hasStatus = [panel](const QString &message) {
        for (auto *label : panel->findChildren<QLabel *>())
            if (label->isVisible() && label->text().contains(message)) return true;
        return false;
    };
    if (!waitUntil([&] { return hasStatus("test initialization failure"); })) return "startup error missing from panel";
    button(panel, "Connect")->click();
    if (!waitUntil([&] { return model->count() == 2 && picker->isEnabled(); })) return "missing model picker";
    auto *send = button(panel, "Send");
    if (!send || popup->isVisible()) return "unexpected initial toolbar";
    const auto singleRow = [&] {
        int lastRight = -1;
        const int center = send->geometry().center().y();
        for (QWidget *control : QList<QWidget *>{add, reviewer, picker, send}) {
            const auto rect = control->geometry();
            if (!control->isVisible() || !composer->rect().contains(rect) ||
                rect.height() != send->height() || qAbs(rect.center().y() - center) > 1 ||
                rect.left() <= lastRight) return false;
            lastRight = rect.right();
        }
        return true;
    };
    if (!waitUntil(singleRow)) return "composer controls do not fit in one row";
    if (add->size() != send->size() || add->width() != add->height()) return "composer button sizes differ";
    if (provider->itemText(provider->findData("deepseek")) != "DeepSeek") return "unexpected DeepSeek label";
    for (auto *selector : {provider, reviewer}) {
        const int initialIndex = selector->currentIndex();
        selector->showPopup();
        auto *list = selector->view();
        if (!waitUntil([&] { return list->isVisible(); })) return "selector list did not open";
        int longest = 0;
        for (int i = 0; i < selector->count(); ++i) {
            longest = qMax(longest, list->fontMetrics().horizontalAdvance(selector->itemText(i)));
            const int height = list->visualRect(selector->model()->index(i, 0)).height();
            if (height < list->fontMetrics().height() || height > list->fontMetrics().height() + 6)
                return "selector rows clip text or have excessive padding";
        }
        if (list->viewport()->width() < longest ||
            list->window()->width() > qMax(selector->width(), longest + 20))
            return "selector popup clips text or reserves an empty column";
        QKeyEvent dismiss(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(list, &dismiss);
        if (list->isVisible() || selector->currentIndex() != initialIndex) return "cannot dismiss selector list";
    }
    const int initialReviewer = reviewer->currentIndex();
    for (int i = 0; i < reviewer->count(); ++i) {
        reviewer->setCurrentIndex(i);
        QApplication::processEvents();
        const int extra = reviewer->width() - reviewer->fontMetrics().horizontalAdvance(reviewer->currentText());
        if (extra < 8 || extra > 28) return "approval selector does not fit its current label";
    }
    reviewer->setCurrentIndex(initialReviewer);
    const int narrowWidth = add->width() + reviewer->sizeHint().width() + send->width() +
                            picker->minimumSizeHint().width() + 45;
    composer->setFixedWidth(narrowWidth);
    QApplication::processEvents();
    if (!singleRow() || picker->width() >= picker->sizeHint().width() ||
        !picker->accessibleName().contains(model->currentText())) return "narrow composer lost model or actions";
    composer->setMinimumWidth(0);
    composer->setMaximumWidth(QWIDGETSIZE_MAX);
    QApplication::processEvents();
    picker->click();
    if (!popup->isVisible() || !speed->isVisible() || !effort->isVisible()) return "model popup missing controls";
    auto *level = popup->findChild<QLabel *>("assistantEffortLevel");
    const auto inPopup = [popup](QWidget *control) { return QRect(control->mapTo(popup, QPoint()), control->size()); };
    if (!level || inPopup(model).right() >= inPopup(speed).left() ||
        qAbs(inPopup(model).center().y() - inPopup(speed).center().y()) > 1 ||
        inPopup(effort).top() <= inPopup(model).bottom() || inPopup(effort).right() >= inPopup(level).left() ||
        qAbs(inPopup(effort).center().y() - inPopup(level).center().y()) > 1)
        return "model popup controls do not fit in two rows";
    const int twoRowHeight = popup->height();
    if (provider->findData("default") >= 0 || provider->currentData() != "chatgpt" ||
        reviewer->currentData() != "auto_review" || effort->value() != 0 || effort->maximum() != 2 ||
        !speed->isChecked()) return "Codex settings did not resolve to concrete choices";
    model->setCurrentIndex(1);
    if (speed->isVisible() || effort->isVisible() || level->isVisible() || popup->height() >= twoRowHeight ||
        reviewer->findData("user") >= 0)
        return "unsupported controls for model";
    model->setCurrentIndex(0);
    if (effort->value() != 0 || reviewer->findData("user") < 0) return "missing model or approval defaults";
    QKeyEvent end(QEvent::KeyPress, Qt::Key_End, Qt::NoModifier);
    QApplication::sendEvent(effort, &end);
    if (!picker->text().contains(QCoreApplication::translate("AssistantPanel", "Maximum")))
        return "reasoning slider did not update the toolbar";
    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(popup, &escape);
    if (popup->isVisible()) return "Escape did not dismiss model popup";
    auto *attachments = panel->findChild<QListWidget *>("assistantAttachments");
    if (add->menu() || !add->isEnabled() || !attachments) return "expected direct attachment button";
    QImage picture(24, 24, QImage::Format_RGB32);
    picture.fill(Qt::blue);
    QApplication::clipboard()->setImage(picture);
    prompt->paste();
    if (attachments->count() != 1) return "clipboard screenshot not attached";
    model->setCurrentIndex(1);
    if (!add->isEnabled() || button(panel, "Send")->isEnabled()) return "image accepted by text-only model";
    model->setCurrentIndex(0);
    picker->click();
    if (effort->value() != 2) return "effort lost on model switch";
    speed->click();
    if (picker->text().contains(QStringLiteral("⚡"))) return "fast indicator stuck on";
    speed->click();
    if (!picker->text().contains(QStringLiteral("⚡"))) return "missing fast indicator";
    popup->hide();
    reviewer->setCurrentIndex(reviewer->findData("user"));
    emit reviewer->activated(reviewer->currentIndex());
    const auto pressEnter = [prompt](Qt::Key key, Qt::KeyboardModifiers modifiers, bool repeat = false) {
        QKeyEvent press(QEvent::KeyPress, key, modifiers, QStringLiteral("\r"), repeat);
        QApplication::sendEvent(prompt, &press);
    };
    prompt->setFocus();
    prompt->setPlainText("draft");
    prompt->moveCursor(QTextCursor::End);
    pressEnter(Qt::Key_Return, Qt::NoModifier);
    if (prompt->toPlainText() != "draft\n" || !send->isEnabled()) return "Enter did not insert a newline";
    pressEnter(Qt::Key_Return, Qt::ControlModifier);
    pressEnter(Qt::Key_Return, Qt::ShiftModifier, true);
    QInputMethodEvent composing(QStringLiteral("ni"), {});
    QApplication::sendEvent(prompt, &composing);
    pressEnter(Qt::Key_Return, Qt::ShiftModifier);
    if (!send->isEnabled()) return "assistant sent a draft during editing";
    QInputMethodEvent endComposition;
    QApplication::sendEvent(prompt, &endComposition);
    prompt->setPlainText("review");
    pressEnter(Qt::Key_Return, Qt::ShiftModifier);
    const auto nextTurnHint = QCoreApplication::translate("AssistantPanel", "Changes apply to the next turn.");
    if (!picker->isEnabled() || !reviewer->isEnabled() || !picker->toolTip().contains(nextTurnHint) ||
        !reviewer->toolTip().contains(nextTurnHint) || provider->isEnabled())
        return "next-turn settings are unavailable while opening the first turn";
    model->setCurrentIndex(model->findData("gpt-other"));
    reviewer->setCurrentIndex(reviewer->findData("auto_review"));
    emit reviewer->activated(reviewer->currentIndex());
    const auto pending = [panel](const QString &id) -> QDialog * {
        for (auto *box : panel->findChildren<QDialog *>("assistantApproval")) {
            if (box->isVisible() && box->property("requestId").toString() == id) return box;
        }
        return nullptr;
    };
    const auto fits = [](QDialog *box) {
        auto *buttons = box->findChild<QDialogButtonBox *>();
        if (!buttons || !box->screen()->availableGeometry().contains(box->frameGeometry())) return false;
        for (auto role : {QDialogButtonBox::No, QDialogButtonBox::Yes}) {
            auto *button = buttons->button(role);
            if (!button || !button->isVisible() || !button->isEnabled() ||
                !box->rect().contains(QRect(button->mapTo(box, QPoint()), button->size()))) return false;
        }
        return buttons->button(QDialogButtonBox::No)->isDefault();
    };
    const auto checkPreview = [&](QDialog *box, const QString &start, const QString &middle, const QString &end) {
        auto *view = box->findChild<QPlainTextEdit *>("assistantApprovalDetails");
        auto *full = box->findChild<QCheckBox *>();
        if (!fits(box) || !view || !view->isReadOnly() || !full || !full->isVisible() || full->isChecked()) return false;
        const QString preview = view->toPlainText();
        if (!preview.contains(start) || !preview.contains("…") || preview.contains(middle) || !preview.endsWith(end))
            return false;
        const auto size = box->size();
        full->click();
        if (!waitUntil([&] { return view->verticalScrollBar()->maximum() > 0; }) || box->size() != size ||
            !fits(box) || !view->toPlainText().contains(middle) || !view->toPlainText().endsWith(end)) return false;
        full->click();
        return view->toPlainText() == preview && box->size() == size && fits(box);
    };
    if (!waitUntil([&] { return pending("command"); })) return "missing command approval";
    QToolButton *liveTool = nullptr;
    if (!waitUntil([&] {
        liveTool = history->findChild<QToolButton *>("assistantActivity");
        return liveTool && liveTool->isVisible();
    }) || history->findChild<QToolButton *>("assistantActivityGroup"))
        return "tool calls were grouped before the turn finished";
    auto *approval = pending("command");
    const auto commandCwd = QFileInfo(app->editorManager()->currentEditor()->filePath()).absolutePath();
    if (!checkPreview(approval, commandCwd + "\ngo test ./...", "<literal>", " -v")) {
        const auto frame = approval->frameGeometry();
        const auto screen = approval->screen()->availableGeometry();
        return QString("invalid command approval (%1,%2 %3x%4 on %5x%6)")
            .arg(frame.x()).arg(frame.y()).arg(frame.width()).arg(frame.height()).arg(screen.width()).arg(screen.height()).toUtf8();
    }
    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QApplication::sendEvent(approval, &enter);
    if (!waitUntil([&] { return pending("edit"); })) return "missing proposed file diff";
    auto *edit = pending("edit");
    if (!checkPreview(edit, "+example", "+middle", "+last line")) return "invalid long file approval";
    edit->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Yes)->click();
    if (!waitUntil([&] { return pending("perm"); })) return "missing permission prompt";
    auto *permissions = pending("perm");
    auto *details = permissions->findChild<QPlainTextEdit *>();
    if (!fits(permissions) || !details || !details->toPlainText().contains("network") || permissions->findChild<QCheckBox *>())
        return "invalid short permission approval";
    QKeyEvent dismissPermission(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(permissions, &dismissPermission);
    if (!waitUntil([&] { return containsReply("hello world") && provider->isEnabled() && button(panel, "View changes")->isVisible(); }))
        return "streamed reply or diff missing";
    bool diffOk = false;
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (dialog) {
            auto *diff = dialog->findChild<QPlainTextEdit *>();
            diffOk = diff && diff->toPlainText() == "test.diff";
            dialog->accept();
        }
    });
    button(panel, "View changes")->click();
    if (!diffOk) return "aggregate diff did not open";
    if (attachments->count() || !history->findChild<QLabel *>("assistantSentImage")) return "missing sent thumbnail";
    if (!reply() || panel->findChildren<QTextBrowser *>("assistantReply").size() != 1)
        return "duplicate assistant message";
    const auto bold = reply()->document()->find("hello world");
    if (bold.isNull() || bold.charFormat().fontWeight() < QFont::Bold || reply()->toPlainText().contains("**"))
        return "Markdown did not render";
    emit reply()->anchorClicked(QUrl("main.go#L2"));
    auto *editor = LiteApi::getTextEditor(app->editorManager()->currentEditor());
    if (!editor || editor->textCursor().blockNumber() != 1) return "reply source link did not navigate";
    const auto insertSelection = [prompt] {
        bool offered = false;
        QTimer::singleShot(0, [&offered] {
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            if (!menu) return;
            for (auto *item : menu->actions()) {
                if (item->text() == QCoreApplication::translate("AssistantPanel", "Insert editor selection")) {
                    offered = true;
                    item->trigger();
                    break;
                }
            }
            menu->close();
        });
        emit prompt->customContextMenuRequested(prompt->cursorRect().center());
        return offered;
    };
    if (insertSelection()) return "selection command offered with no selection";
    auto *source = LiteApi::getPlainTextEdit(app->editorManager()->currentEditor());
    auto cursor = source->textCursor();
    cursor.select(QTextCursor::LineUnderCursor);
    source->setTextCursor(cursor);
    if (!insertSelection() || !prompt->toPlainText().contains("main.go\nfunc main() {}"))
        return "source selection not inserted from prompt menu";
    auto *group = history->findChild<QToolButton *>("assistantActivityGroup");
    const auto groupTitle = QCoreApplication::translate("AssistantTranscript", "Tool calls (%1, %2 failed)").arg(2).arg(1);
    if (!group || group->isChecked() || group->text() != groupTitle) return "tool call summary is missing or expanded";
    const auto tools = group->parentWidget()->findChildren<QToolButton *>("assistantActivity");
    if (tools.size() != 2 || tools.first() != liveTool || !tools.last()->text().endsWith("false") ||
        tools.first()->isVisible() || tools.last()->isVisible())
        return "completed tool group lost the call order or left a call visible";
    // The page can be taller than its contents. Check the next row and the
    // clicked button directly, including when the view was following the bottom.
    const auto replyTop = [&] { return reply()->mapTo(history->widget(), QPoint()).y(); };
    const auto screenY = [history](QWidget *widget) { return widget->mapTo(history->viewport(), QPoint()).y(); };
    auto *scroll = history->verticalScrollBar();
    scroll->setValue(scroll->maximum());
    const int groupY = screenY(group);
    const int collapsedTop = replyTop();
    group->click();
    auto *toggle = tools.first();
    if (!toggle->isVisible() || toggle->isChecked()) return "tool output should be collapsed";
    const int groupTop = replyTop();
    if (groupTop <= collapsedTop || screenY(group) != groupY)
        return "expanding the tool group left stale rows or moved its button";
    if (toggle->parentWidget()->findChild<QTextBrowser *>()) return "collapsed tool output was rendered";
    const int toggleY = screenY(toggle);
    FirstPagePaint firstPaint(history->widget());
    toggle->click();
    auto *output = toggle->parentWidget()->findChild<QTextBrowser *>();
    if (!output || !output->isVisible() || !output->toPlainText().contains("tool output")) return "tool output missing";
    const int expandedTop = replyTop();
    if (expandedTop <= groupTop || screenY(toggle) != toggleY)
        return "expanding a tool call left stale rows or moved its button";
    if (!waitUntil([&] { return firstPaint.height >= 0; }) || firstPaint.height != history->widget()->height() ||
        replyTop() != expandedTop || screenY(toggle) != toggleY)
        return "long tool output changed layout after expansion";
    toggle->click();
    if (toggle->isChecked() || output->isVisible()) return "collapsing a tool call did not hide its output";
    if (replyTop() != groupTop || screenY(toggle) != toggleY)
        return "collapsing a tool call was not laid out before repaint";
    toggle->click();
    if (!output->isVisible() || replyTop() != expandedTop)
        return "reopening a tool call did not restore the transcript layout";
    group->click();
    if (toggle->isVisible() || output->isVisible()) return "collapsing the tool group did not hide its calls";
    if (replyTop() != collapsedTop || screenY(group) != groupY)
        return "collapsing the tool group did not restore the transcript layout";
    group->click();
    if (!toggle->isVisible() || !output->isVisible()) return "reopening the tool group lost the expanded output";
    if (replyTop() != expandedTop || screenY(group) != groupY)
        return "reopening the tool group did not restore the transcript layout";
    if (prompt->font().pointSize() != 14) return "saved assistant font size was not loaded";
    const int chatSize = 9;
    QString chatFamily;
    bool fontSaved = false;
    bool fontColumnsAligned = false;
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog) return;
        auto *size = dialog->findChild<QSpinBox *>("assistantFontSize");
        auto *family = dialog->findChild<QFontComboBox *>("assistantFontFamily");
        auto *buttons = dialog->findChild<QDialogButtonBox *>();
        if (!size || !family || !size->isVisible() || !family->isVisible() || !buttons) {
            dialog->reject();
            return;
        }
        fontColumnsAligned = true;
        for (const auto *name : {"editorFontGroup", "outputFontGroup", "terminalFontGroup"}) {
            auto *group = dialog->findChild<QWidget *>(name);
            if (!group) continue;
            auto *font = group->findChild<QComboBox *>(QStringLiteral("fontComboBox"));
            if (!font) font = group->findChild<QComboBox *>(QStringLiteral("familyComboBox"));
            auto *pointSize = group->findChild<QComboBox *>(QStringLiteral("sizeComboBox"));
            if (!font || !pointSize || font->width() != family->width() || pointSize->width() != size->width() ||
                font->mapTo(dialog, QPoint()).x() != family->mapTo(dialog, QPoint()).x() ||
                pointSize->mapTo(dialog, QPoint()).x() != size->mapTo(dialog, QPoint()).x()) {
                fontColumnsAligned = false;
                break;
            }
        }
        family->setCurrentIndex((family->currentIndex() + 1) % family->count());
        chatFamily = family->currentFont().family();
        size->setValue(chatSize);
        buttons->button(QDialogButtonBox::Ok)->click();
        fontSaved = true;
    });
    const auto draft = prompt->toPlainText();
    app->optionManager()->exec("appearance/assistantfont");
    if (fontSaved && !fontColumnsAligned) return "font family and size columns are misaligned";
    if (!fontSaved || prompt->font().pointSize() != chatSize || prompt->font().family() != chatFamily ||
        prompt->toPlainText() != draft ||
        !reply() || reply()->document()->defaultFont().pointSize() != chatSize ||
        output->document()->defaultFont().pointSize() != chatSize || !toggle->isChecked())
        return "assistant font did not apply to the open conversation";
    toggle->click();
    if (model->currentData() != "gpt-other" || reviewer->currentData() != "auto_review" ||
        picker->toolTip().contains(nextTurnHint) || reviewer->toolTip().contains(nextTurnHint))
        return "queued settings were lost or still marked pending after the turn";
    prompt->setPlainText("wait");
    const auto sendSize = send->size();
    pressEnter(Qt::Key_Enter, Qt::ShiftModifier | Qt::KeypadModifier);
    auto *stop = button(panel, "Stop");
    if (!stop || !waitUntil([&] { return stop->isVisible() && stop->isEnabled(); })) return "cannot interrupt turn";
    if (stop->size() != sendSize || stop->height() != reviewer->height()) return "stop button size differs from the composer controls";
    if (!picker->isEnabled() || !reviewer->isEnabled()) return "next-turn settings are unavailable during the reply";
    picker->click();
    model->setCurrentIndex(model->findData("gpt-test"));
    if (!popup->isVisible() || !effort->isVisible() || !effort->isEnabled())
        return "reasoning effort is not editable for the next turn";
    effort->setValue(effort->minimum() + 1);
    if (!speed->isEnabled() || !speed->isChecked()) return "speed cannot be changed for the next turn";
    speed->click();
    popup->hide();
    reviewer->setCurrentIndex(reviewer->findData("never"));
    emit reviewer->activated(reviewer->currentIndex());
    prompt->setPlainText("  \n");
    prompt->paste();
    if (send->isEnabled() || send->isVisible() || add->isEnabled() || attachments->count())
        return "empty steer or attachment allowed";
    prompt->setPlainText("补充说明");
    if (!send->isEnabled() || !send->isVisible() || !stop->isVisible() || button(panel, "Add to current turn") != send)
        return "missing text steering controls";
    pressEnter(Qt::Key_Return, Qt::ShiftModifier);
    pressEnter(Qt::Key_Return, Qt::ShiftModifier);
    if (!waitUntil([&] { return containsReply("steered reply") && prompt->toPlainText().isEmpty(); }))
        return "steer did not update the running turn";
    int steers = 0;
    for (auto *view : history->findChildren<QTextBrowser *>("assistantUserMessage"))
        if (view->toPlainText() == "补充说明") ++steers;
    if (steers != 1 || provider->isEnabled() || !stop->isEnabled()) return "steer duplicated or ended the turn";
    prompt->setPlainText("more");
    send->click();
    prompt->setPlainText("reject");
    if (!waitUntil([&] { return send->isEnabled() && containsReply("more received") && scroll->maximum() > 0; }) ||
        prompt->toPlainText() != "reject") return "steer acknowledgement overwrote a new draft";
    scroll->setSliderDown(true);
    const int middle = scroll->maximum() / 2;
    scroll->setSliderPosition(middle);
    send->click();
    if (!waitUntil([&] { return send->isEnabled() && hasStatus("steer unsupported"); }) ||
        prompt->toPlainText() != "reject") return "rejected steer lost the draft or error";
    // Give the normal streaming timer time to fire while the scroll thumb is held.
    QEventLoop drag;
    QTimer::singleShot(120, &drag, &QEventLoop::quit);
    drag.exec();
    if (containsReply("stream tail") || scroll->value() != middle) return "stream changed during scrollbar drag";
    const int beforeFlush = scroll->maximum();
    firstPaint.height = -1;
    scroll->setSliderDown(false);
    if (!waitUntil([&] { return firstPaint.height >= 0 && containsReply("stream tail") && scroll->maximum() > beforeFlush; }) ||
        scroll->value() != middle) return "releasing the scrollbar lost text or moved the reading position";
    if (firstPaint.height != history->widget()->height()) return "streamed reply painted a partial layout";
    prompt->setPlainText("late");
    send->click();
    if (send->isEnabled() || !stop->isEnabled()) return "cannot stop while steering";
    scroll->setSliderDown(true);
    scroll->setSliderPosition(scroll->maximum());
    stop->click();
    prompt->setPlainText("next draft");
    if (send->isEnabled() || stop->isEnabled()) return "stop allowed more requests";
    if (!waitUntil([&] { return provider->isEnabled(); })) return "turn did not stop";
    if (containsReply("final paragraph")) return "turn completion interrupted the drag";
    const int beforeFinal = scroll->maximum();
    scroll->setSliderDown(false);
    if (!waitUntil([&] {
        return containsReply("final paragraph") && scroll->maximum() > beforeFinal && scroll->value() == scroll->maximum();
    }))
        return "releasing at the bottom lost the final message or stopped following";
    if (!send->isEnabled() || prompt->toPlainText() != "next draft" || !hasStatus("turn already completed"))
        return "late steer lost the draft or error";
    for (auto *view : history->findChildren<QTextBrowser *>("assistantUserMessage"))
        if (view->toPlainText() == "reject" || view->toPlainText() == "late") return "failed steer in transcript";
    prompt->clear();
    QTemporaryDir directory;
    const QString filename = directory.filePath("file image.png");
    if (!picture.save(filename)) return "cannot create picture fixture";
    const auto chooseFile = [add](const QString &path) {
        QTimer::singleShot(0, [path] {
            if (auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget())) {
                dialog->selectFile(path);
                static_cast<QDialog *>(dialog)->accept();
            }
        });
        add->click();
    };
    chooseFile(filename);
    if (attachments->count() != 1 || attachments->item(0)->text() != "file image.png") return "file image not attached";
    prompt->paste();
    if (attachments->count() != 2) return "cannot attach multiple images";
    panel->findChild<QToolButton *>("assistantRemoveAttachment")->click();
    if (attachments->count() != 1 || !button(panel, "Send")->isEnabled()) return "cannot remove or send image alone";
    button(panel, "Send")->click();
    if (!waitUntil([&] { return containsReply("picture received") && provider->isEnabled(); })) return "image-only turn failed";
    auto *recent = panel->findChild<QTreeWidget *>("assistantSessions");
    auto *fresh = panel->findChild<QToolButton *>("assistantNewChat");
    if (!recent || !fresh || provider->toolTip() != "test") return "missing history or account tooltip";
    for (auto *label : panel->findChildren<QLabel *>())
        if (label->isVisible() && label->text().contains("ChatGPT test")) return "persistent account row";
    fresh->click();
    if (!waitUntil([&] { return recent->isVisible() && recent->topLevelItemCount() == 1; })) return "recent chats missing";
    emit recent->itemActivated(recent->topLevelItem(0), 0);
    if (!waitUntil([&] { return provider->isEnabled(); })) return "failed resume locked panel";
    auto *more = button(panel, "Show more");
    if (!more || !more->isVisible()) return "missing older chats";
    more->click();
    if (!waitUntil([&] { return recent->topLevelItemCount() == 2; })) return "older chats missing";
    emit recent->itemActivated(recent->topLevelItem(1), 0);
    if (!waitUntil([&] { return containsReply("restored answer") && provider->isEnabled(); })) return "resume failed";
    int resumedReplies = 0;
    for (auto *message : history->findChildren<QTextBrowser *>("assistantReply")) {
        if (message->toPlainText() == "resuming reply") ++resumedReplies;
    }
    if (resumedReplies != 1 || containsReply("stale delta"))
        return "history and live events produced an incomplete, duplicated, or stale reply";
    auto *restoredGroup = history->findChild<QToolButton *>("assistantActivityGroup");
    if (!restoredGroup || restoredGroup->isChecked()) return "restored tool calls were not collapsed";
    auto *question = history->findChild<QTextBrowser *>("assistantUserMessage");
    if (!question || question->toPlainText() != "restored question" ||
        question->document()->defaultFont().pointSize() != chatSize) return "restored message text or font differs";
    if (button(history, "Show more") || containsReply("older history"))
        return "resume showed the older-history button or loaded an additional page";
    prompt->setPlainText("continue");
    button(panel, "Send")->click();
    if (!waitUntil([&] { return containsReply("continued") && button(panel, "Stop")->isEnabled(); }))
        return "could not continue before loading older history";
    const bool shortHistory = qEnvironmentVariable("LITEIDE_ASSISTANT_SHORT_HISTORY") == "1";
    if ((scroll->maximum() == scroll->minimum()) != shortHistory)
        return "unexpected scroll range in the history fixture";
    scroll->setValue(scroll->minimum());
    const auto wheel = [question](int delta) {
        auto *view = question->viewport();
        const auto position = view->rect().center();
        QWheelEvent event(QPointF(position), QPointF(view->mapToGlobal(position)), {}, QPoint(0, delta),
                          Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(view, &event);
    };
    if (shortHistory) {
        wheel(-120);
        QEventLoop loop;
        QTimer::singleShot(50, &loop, &QEventLoop::quit);
        loop.exec();
        if (containsReply("older history")) return "scrolling down loaded older history";
    }
    const int anchor = question->mapTo(history->viewport(), QPoint()).y();
    wheel(120);
    if (!waitUntil([&] { return containsReply("continued reply") && provider->isEnabled(); })) return "could not continue";
    if (!waitUntil([&] { return containsReply("older history"); }))
        return "scrolling up did not load the older history";
    const auto restoredAnchor = [&] { return question->mapTo(history->viewport(), QPoint()).y(); };
    if (!waitUntil([&] {
        const int target = scroll->value() + restoredAnchor() - anchor;
        return qAbs(scroll->value() - qBound(scroll->minimum(), target, scroll->maximum())) <= 3;
    })) {
        return QStringLiteral("loading older history moved the message from %1 to %2 (scroll %3 of %4)")
            .arg(anchor).arg(restoredAnchor()).arg(scroll->value()).arg(scroll->maximum()).toUtf8();
    }
    if (containsReply("duplicate page turn")) return "overlapping history was displayed twice";
    const auto historyGroups = history->findChildren<QToolButton *>("assistantActivityGroup");
    if (historyGroups.size() != 2 || historyGroups.first()->isChecked() || historyGroups.last()->isChecked())
        return "older tool calls were not collapsed separately";
    const QString first = QFileInfo(app->editorManager()->currentEditor()->filePath()).absolutePath();
    const QString second = QFileInfo(first + "/../Other project").canonicalFilePath();
    app->fileManager()->addFolderList(first);
    app->fileManager()->addFolderList(second);
    auto *projectPicker = panel->findChild<QComboBox *>("assistantProject");
    auto selectProject = [projectPicker](const QString &path) {
        projectPicker->showPopup();
        int index = projectPicker->findData(path);
        projectPicker->hidePopup();
        if (index < 0) return false;
        projectPicker->setCurrentIndex(index);
        emit projectPicker->activated(index);
        return true;
    };
    app->fileManager()->openEditor(second + "/main.go");
    if (!projectPicker || projectPicker->currentData() != first) return "changing editor switched assistant project";
    prompt->setPlainText("unsent draft");
    QTimer::singleShot(0, [] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            box->button(QMessageBox::Cancel)->click();
    });
    if (!selectProject(second) || projectPicker->currentData() != first || prompt->toPlainText() != "unsent draft")
        return "cancelling a project switch lost the draft or project";
    prompt->clear();
    QElapsedTimer switchTime;
    switchTime.start();
    if (!selectProject(second) || !selectProject(first) || !selectProject(second))
        return "could not switch project";
    if (switchTime.elapsed() >= 400)
        return "project switching blocked while stopping Codex";
    if (!waitUntil([&] { return recent->parentWidget()->isVisible() && add->isEnabled(); }))
        return "the last project switch did not connect";
    if (pending("obsolete-approval"))
        return "approval from the previous connection appeared after switching";
    if (recent->topLevelItemCount() || containsReply("continued reply")) return "history leaked into another project";
    app->fileManager()->openEditor(first + "/main.go");
    prompt->setPlainText("project B");
    button(panel, "Send")->click();
    if (!waitUntil([&] { return containsReply("B reply") && provider->isEnabled(); })) return "wrong project for new chat";
    if (!selectProject(first) || !waitUntil([&] { return recent->isVisible() && recent->topLevelItemCount() > 0; }))
        return "could not return to initial project";
    QElapsedTimer keyTime;
    keyTime.start();
    provider->setCurrentIndex(provider->findData("deepseek"));
    if (keyTime.elapsed() >= 500) return "reading the stored key blocked the interface";
    const auto credentialTraceContains = [](const QByteArray &marker) {
        QFile trace(qEnvironmentVariable("LITEIDE_ASSISTANT_TRACE"));
        return trace.open(QIODevice::ReadOnly) && trace.readAll().contains(marker);
    };
    if (!waitUntil([&] { return credentialTraceContains("\"credentialLookup\": \"started\""); }))
        return "DeepSeek did not request the stored key";
    provider->setCurrentIndex(provider->findData("chatgpt"));
    if (!waitUntil([&] { return credentialTraceContains("\"credentialLookup\": \"finished\"") &&
                              button(panel, "Sign in with ChatGPT")->isVisible(); }))
        return "the late credential lookup interfered with the new connection";
    provider->setCurrentIndex(provider->findData("deepseek"));
    if (!waitUntil([&] { return model->findData("deepseek-v4-pro") >= 0; })) return "DeepSeek models missing";
    picker->click();
    if (speed->isVisible() || !effort->isVisible() || containsReply("hello world")) return "cross-provider state leak";
    popup->hide();
    if (model->currentData() != "deepseek-flash") return "wrong initial DeepSeek model";
    if (!add->isEnabled()) return "Flash vision unavailable";
    prompt->paste();
    const QDir project(QFileInfo(app->editorManager()->currentEditor()->filePath()).absolutePath());
    const auto sourcePath = project.filePath("lib/example.go");
    chooseFile(sourcePath);
    if (attachments->count() != 2) return "mixed attachments not accepted";
    prompt->setPlainText("flash");
    button(panel, "Send")->click();
    if (!waitUntil([&] { return containsReply("flash reply") && provider->isEnabled(); })) return "Flash turn failed";
    model->setCurrentIndex(model->findData("deepseek-v4-pro"));
    effort->setValue(effort->minimum());
    if (!add->isEnabled()) return "text-only model has no file picker";
    chooseFile(filename);
    chooseFile(project.filePath("binary.dat"));
    if (attachments->count()) return "text-only model accepted image or binary";
    chooseFile(sourcePath);
    chooseFile(project.filePath("../build output.log"));
    if (attachments->count() != 2 || !button(panel, "Send")->isEnabled()) return "text-only attachment turn unavailable";
    button(panel, "Send")->click();
    if (!waitUntil([&] { return containsReply("deep reply") && provider->isEnabled(); })) return "DeepSeek turn failed";
    if (history->findChildren<QLabel *>("assistantSentFile").count() != 3) return "sent file labels missing";
    provider->setCurrentIndex(provider->findData("chatgpt"));
    if (!waitUntil([&] { return button(panel, "Sign in with ChatGPT")->isVisible(); })) return "missing sign-in entry";
    button(panel, "Sign in with ChatGPT")->click();
    if (!waitUntil([&] {
        for (auto *label : panel->findChildren<QLabel *>())
            if (label->text().contains("login fixture")) return true;
        return false;
    })) return "login error did not reach panel";
    return {};
}
