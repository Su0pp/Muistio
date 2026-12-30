#include "keymap.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QSet>

Keymap::Keymap(QObject *parent)
    : QObject(parent)
    , m_settings(QStringLiteral("Muistio"), QStringLiteral("Muistio"))
{
    QString group;
    const auto add = [&](const char *id, const QString &title, const QStringList &defaults = {}, bool editor = false) {
        m_actions << Action{QString::fromLatin1(id), group, title, defaults, editor};
    };
    group = tr("Notes");
    add("newNote", tr("New note"), {"Ctrl+N"});
    add("newFolder", tr("New folder"), {"Ctrl+Shift+N"});
    add("fromTemplate", tr("New note from a template"), {"Ctrl+Alt+N"});
    add("today", tr("Today's daily note"), {"Ctrl+Shift+D"});
    add("previousDaily", tr("Previous daily note"));
    add("nextDaily", tr("Next daily note"));
    add("capture", tr("Quick capture"));
    add("rename", tr("Rename note"), {"F2"});
    add("save", tr("Save now (it also autosaves)"), {"Ctrl+S"});
    add("history", tr("Note history"), {"Ctrl+Shift+H"});
    add("export", tr("Export as PDF or HTML"), {"Ctrl+Shift+S"});
    add("move", tr("Move note to another folder"));
    add("pin", tr("Pin or unpin note"));
    add("copyLink", tr("Copy link to note"));
    add("reveal", tr("Show note in the sidebar"));
    add("trashNote", tr("Move note to the trash"));
    add("openTrash", tr("Open the trash"));

    group = tr("Finding");
    add("palette", tr("Command palette"), {"Ctrl+P"});
    add("switcher", tr("Quick switcher"), {"Ctrl+O"});
    add("find", tr("Find in note"), {"Ctrl+F"});
    add("replace", tr("Replace in note"), {"Ctrl+H"});
    add("search", tr("Search all notes"), {"Ctrl+Shift+F"});
    add("tags", tr("Tags"));
    add("tasks", tr("All tasks"), {"Ctrl+Shift+T"});
    add("graph", tr("Graph view"), {"Ctrl+G"});

    group = tr("Tabs & view");
    add("newTab", tr("New tab"), {"Ctrl+T"});
    add("closeTab", tr("Close tab"), {"Ctrl+W"});
    add("nextTab", tr("Next tab"), {"Ctrl+Tab", "Ctrl+PgDown"});
    add("previousTab", tr("Previous tab"), {"Ctrl+Shift+Tab", "Ctrl+PgUp"});
    add("toggleRead", tr("Switch between editing and reading"), {"Ctrl+E"});
    add("split", tr("Split view"), {"Ctrl+Shift+E"});
    add("live", tr("Live preview"));
    add("source", tr("Source mode"));
    add("read", tr("Reading view"));
    add("sidebar", tr("Show or hide the sidebar"), {"Ctrl+\\"});
    add("links", tr("Links panel"), {"Ctrl+Shift+B"});
    add("outline", tr("Outline panel"), {"Ctrl+Shift+O"});
    add("localGraph", tr("Local graph panel"));
    add("hideDone", tr("Hide or show finished tasks"), {"Ctrl+Shift+K"});
    add("foldAll", tr("Collapse all headings"));
    add("unfoldAll", tr("Expand all headings"));

    group = tr("Editing");
    add("bold", tr("Bold"), {"Ctrl+B"}, true);
    add("italic", tr("Italic"), {"Ctrl+I"}, true);
    add("strike", tr("Strikethrough"), {}, true);
    add("highlight", tr("Highlight"), {}, true);
    add("code", tr("Inline code"), {}, true);
    add("checkbox", tr("Add or tick a checkbox"), {"Ctrl+Return"}, true);
    add("due", tr("Set a task's due date"), {"Ctrl+D"});
    add("moveUp", tr("Move line or list item up"), {"Alt+Up"}, true);
    add("moveDown", tr("Move line or list item down"), {"Alt+Down"}, true);
    add("pastePlain", tr("Paste as plain text"), {"Ctrl+Shift+V"}, true);
    add("callout", tr("Insert callout, or change its type"));
    add("table", tr("Insert table"));
    add("insertTemplate", tr("Insert template"));
    add("insertDate", tr("Insert today's date"));
    add("insertTime", tr("Insert the current time"));

    group = tr("Muistio");
    add("settings", tr("Settings"), {"Ctrl+,"});
    add("shortcuts", tr("Keyboard shortcuts"));
    add("help", tr("Cheatsheet"), {"F1", "Ctrl+/"});
    add("spell", tr("Turn spell check on or off"));
    add("quit", tr("Quit"), {"Ctrl+Q"});

    const QJsonObject saved = QJsonDocument::fromJson(m_settings.value(QStringLiteral("shortcuts")).toString().toUtf8()).object();
    for (auto it = saved.begin(); it != saved.end(); ++it) {
        QStringList list;
        const QJsonArray written = it.value().toArray();
        for (const QJsonValue &v : written) // as Qt writes it, in case it was edited by hand
            if (const QString s = QKeySequence(v.toString()).toString(QKeySequence::PortableText); !s.isEmpty())
                list << s;
        m_custom.insert(it.key(), list);
    }
    rebuild();
}

QString Keymap::sequence(int key, int modifiers)
{
    switch (key) {
    case 0:
    case Qt::Key_unknown:
    case Qt::Key_Control:
    case Qt::Key_Shift:
    case Qt::Key_Alt:
    case Qt::Key_AltGr:
    case Qt::Key_Meta:
    case Qt::Key_Super_L:
    case Qt::Key_Super_R:
    case Qt::Key_Hyper_L:
    case Qt::Key_Hyper_R:
    case Qt::Key_CapsLock:
    case Qt::Key_NumLock:
    case Qt::Key_ScrollLock:
    case Qt::Key_Mode_switch:
    case Qt::Key_Multi_key:
        return {};
    default:
        break;
    }
    int mods = modifiers & int(Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier | Qt::MetaModifier);
    if (key == Qt::Key_Enter)
        key = Qt::Key_Return;
    if (key == Qt::Key_Backtab) {
        key = Qt::Key_Tab;
        mods |= Qt::ShiftModifier;
    }
    // Where "/" takes Shift to type (Shift+7 on Nordic keyboards), it's still
    // Ctrl+/: the Shift is part of the character. Qt's shortcuts see it so too.
    if (key < 0x01000000 && key != Qt::Key_Space && !QChar(key).isLetter())
        mods &= ~int(Qt::ShiftModifier);
    return QKeySequence(key | mods).toString(QKeySequence::PortableText);
}

QString Keymap::display(const QString &sequence)
{
    return QKeySequence(sequence).toString(QKeySequence::NativeText).replace(QLatin1String("Return"), QLatin1String("Enter"));
}

bool Keymap::editorOnly(const QString &id) const
{
    for (const Action &a : m_actions)
        if (a.id == id)
            return a.editor;
    return false;
}

QVariantMap Keymap::check(const QString &id, const QString &sequence) const
{
    // what text fields need to keep working
    static const QSet<QString> reserved{
        "Ctrl+C", "Ctrl+V", "Ctrl+X", "Ctrl+Z", "Ctrl+Shift+Z", "Ctrl+A", "Ctrl+Left", "Ctrl+Right", "Ctrl+Up", "Ctrl+Down",
        "Ctrl+Shift+Left", "Ctrl+Shift+Right", "Ctrl+Home", "Ctrl+End", "Ctrl+Shift+Home", "Ctrl+Shift+End",
        "Ctrl+Backspace", "Ctrl+Del", "Ctrl+Ins"};
    const QKeySequence seq(sequence);
    if (seq.isEmpty())
        return {{"problem", tr("That key can't be used")}};
    const auto combination = seq[0];
    const bool function = combination.key() >= Qt::Key_F1 && combination.key() <= Qt::Key_F35;
    if (!function && !(combination.keyboardModifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)))
        return {{"problem", tr("Add Ctrl, Alt or Super, or use a function key")}};
    if (reserved.contains(sequence))
        return {{"problem", tr("%1 is needed for editing text").arg(display(sequence))}};
    const QString owner = m_byKey.value(sequence);
    if (!owner.isEmpty() && owner != id)
        for (const Action &a : m_actions)
            if (a.id == owner)
                return {{"id", owner}, {"title", a.title}};
    return {};
}

void Keymap::setKeys(const QString &id, const QStringList &keys)
{
    for (const Action &a : std::as_const(m_actions))
        if (a.id == id) {
            if (keys == a.defaults)
                m_custom.remove(id);
            else
                m_custom.insert(id, keys);
        }
}

void Keymap::take(const QString &sequence, const QString &except)
{
    for (const Action &a : std::as_const(m_actions)) {
        QStringList list = m_keys.value(a.id).toStringList();
        if (a.id != except && list.removeAll(sequence) > 0)
            setKeys(a.id, list);
    }
}

void Keymap::assign(const QString &id, int index, const QString &sequence)
{
    if (check(id, sequence).contains(QStringLiteral("problem")))
        return;
    take(sequence, id);
    QStringList list = m_keys.value(id).toStringList();
    if (index >= 0 && index < list.size())
        list[index] = sequence;
    else
        list << sequence;
    list.removeDuplicates();
    setKeys(id, list);
    save();
}

void Keymap::remove(const QString &id, int index)
{
    QStringList list = m_keys.value(id).toStringList();
    if (index < 0 || index >= list.size())
        return;
    list.removeAt(index);
    setKeys(id, list);
    save();
}

void Keymap::reset(const QString &id)
{
    for (const Action &a : std::as_const(m_actions))
        if (a.id == id)
            for (const QString &s : a.defaults)
                take(s, id); // back from whatever has it now
    m_custom.remove(id);
    save();
}

void Keymap::resetAll()
{
    m_custom.clear();
    save();
}

void Keymap::rebuild()
{
    m_keys.clear();
    m_names.clear();
    m_hints.clear();
    m_byKey.clear();
    m_list.clear();
    // your own come first, then the defaults nothing else uses
    QHash<QString, QStringList> all;
    for (const bool custom : {true, false})
        for (const Action &a : std::as_const(m_actions)) {
            if (m_custom.contains(a.id) != custom)
                continue;
            const QStringList wanted = custom ? m_custom.value(a.id) : a.defaults;
            for (const QString &s : wanted)
                if (!m_byKey.contains(s)) {
                    m_byKey.insert(s, a.id);
                    all[a.id] << s;
                }
        }
    for (const Action &a : std::as_const(m_actions)) {
        const QStringList list = all.value(a.id);
        QStringList shown;
        for (const QString &s : list)
            shown << display(s);
        m_keys.insert(a.id, list);
        m_names.insert(a.id, shown.value(0));
        m_hints.insert(a.id, shown.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(shown.first()));
        m_list << QVariantMap{{"id", a.id}, {"group", a.group}, {"title", a.title}, {"names", shown},
                              {"custom", m_custom.contains(a.id)}, {"editor", a.editor}};
    }
}

void Keymap::save()
{
    rebuild();
    if (m_custom.isEmpty()) {
        m_settings.remove(QStringLiteral("shortcuts"));
    } else {
        QJsonObject o;
        for (auto it = m_custom.cbegin(); it != m_custom.cend(); ++it)
            o.insert(it.key(), QJsonArray::fromStringList(it.value()));
        m_settings.setValue(QStringLiteral("shortcuts"), QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
    }
    emit changed();
}
