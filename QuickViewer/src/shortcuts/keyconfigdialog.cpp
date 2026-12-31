// Adapted from qactionmanager, Copyright (c) 2017, KATO Kanryu.
// BSD-2-Clause, see ../qactionmanager/LICENSE.
#include <QtWidgets>
#include <iterator>

#include "keyconfigdialog.h"
#include "shortcutbutton.h"
#include "ui_keyconfigdialog.h"

static int recordedKey(const QKeyEvent &event)
{
    auto modifiers = event.modifiers() & ~Qt::GroupSwitchModifier;
    // Shift can be part of typing a symbol on the current keyboard layout.
    const auto text = event.text();
    if (!text.isEmpty() && text.front().isPrint() && !text.front().isLetterOrNumber() && !text.front().isSpace())
        modifiers &= ~Qt::ShiftModifier;
    return QKeyCombination(modifiers, Qt::Key(event.key())).toCombined();
}

ShortcutButton::ShortcutButton(QWidget *parent)
    : QPushButton(parent)
    , m_key{}
{
    setToolTip(ShortcutButton::tr("Click and enter a new shortcut key.", "Gray text to be displayed on LineEdit to input the shortcut key"));
    setCheckable(true);
    m_checkedText = ShortcutButton::tr("Stop Recording", "Button for canceling shortcut key input");
    m_uncheckedText = ShortcutButton::tr("Record", "Button for starting entering the shortcut key");
    updateText();
    connect(this, &ShortcutButton::toggled, this, &ShortcutButton::handleToggleChange);
}

QSize ShortcutButton::sizeHint() const
{
    // Keep Save in place when the recording label changes.
    const auto metrics = fontMetrics();
    const auto width = qMax(metrics.horizontalAdvance(m_checkedText), metrics.horizontalAdvance(m_uncheckedText));
    QStyleOptionButton option;
    initStyleOption(&option);
    const auto size = style()->sizeFromContents(QStyle::CT_PushButton, &option, {width, metrics.height()}, this);
    return size.expandedTo(QPushButton::sizeHint());
}

bool ShortcutButton::eventFilter(QObject *obj, QEvent *evt)
{
    if (evt->type() == QEvent::ShortcutOverride) {
        evt->accept();
        return true;
    }
    if (evt->type() == QEvent::KeyRelease || evt->type() == QEvent::Shortcut)
        return true;
    if (evt->type() == QEvent::MouseButtonPress && obj->isWidgetType() && obj != this) {
        // Finish capture, then let the original click reach Save, OK or the next row.
        setChecked(false);
        return false;
    }
    if (evt->type() == QEvent::KeyPress) {
        const auto &event = *static_cast<QKeyEvent *>(evt);
        const auto key = event.key();
        if (m_keyNum >= std::ssize(m_key) || event.isAutoRepeat() || key == Qt::Key_unknown || key == Qt::Key_Control
                || key == Qt::Key_Shift || key == Qt::Key_Meta || key == Qt::Key_Alt || key == Qt::Key_AltGr)
            return true;
        m_key[m_keyNum++] = recordedKey(event);
        evt->accept();
        emit keySequenceChanged(QKeySequence(m_key[0], m_key[1], m_key[2], m_key[3]));
        if (m_keyNum == std::ssize(m_key))
            setChecked(false);
        return true;
    }
    return QPushButton::eventFilter(obj, evt);
}

void ShortcutButton::updateText()
{
    setText(isChecked() ? m_checkedText : m_uncheckedText);
}

void ShortcutButton::handleToggleChange(bool recording)
{
    updateText();
    m_keyNum = 0;
    m_key.fill(0);
    if (recording) {
        if (qApp->focusWidget())
            qApp->focusWidget()->clearFocus();
        qApp->installEventFilter(this);
    } else {
        qApp->removeEventFilter(this);
    }
}

KeyConfigDialog::KeyConfigDialog(Manager &active, QWidget *parent, Commit commit)
    : ShortcutDialog(active, parent, std::move(commit))
{
    ui.frameMouseOptions->hide();
    ui.addSequenceButton->hide();
    auto *header = ui.treeWidget->headerItem();
    header->setText(0, tr("Group", "Group of the Action to be registered with the shortcut key"));
    header->setText(1, tr("Description", "Title of the column that displays the meaning of the action to be registered with the shortcut key"));
    header->setText(2, tr("CurrentShortcut", "Title of the column of the content of the shortcut key registered for Action"));

    connect(ui.recordButton, &ShortcutButton::keySequenceChanged, this, [this](const QKeySequence &key) {
        edit(key);
    });
    connect(ui.shortcutEdit, &QLineEdit::textEdited, this, [this](const QString &text) {
        const auto key = QKeySequence::fromString(text, QKeySequence::PortableText);
        for (int i = 0; i < key.count(); ++i) {
            if (key[i].key() == Qt::Key_unknown) {
                rejectInput(tr("Invalid key sequence.", "Message when rejecting input contents of inappropriate shortcut key"));
                return;
            }
        }
        updateBinding(key);
    });
}
