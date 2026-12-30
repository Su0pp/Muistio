#pragma once

#include <QHash>
#include <QObject>
#include <QSettings>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

// Keyboard shortcuts: what each does by default and what you've changed. Only
// the changes are saved, so new defaults still arrive with updates. Two actions
// never share a shortcut: yours comes before a default.
class Keymap : public QObject
{
    Q_OBJECT
    // id -> its shortcuts as Qt writes them, for Shortcut items
    Q_PROPERTY(QVariantMap keys READ keys NOTIFY changed)
    // id -> the first one as shown to people, or an empty string
    Q_PROPERTY(QVariantMap names READ names NOTIFY changed)
    // the same for the end of a tooltip: " (Ctrl+N)"
    Q_PROPERTY(QVariantMap hints READ hints NOTIFY changed)
    // everything there is: [{id, group, title, names, custom, editor}]
    Q_PROPERTY(QVariantList actions READ actions NOTIFY changed)
    Q_PROPERTY(bool customized READ customized NOTIFY changed)

public:
    explicit Keymap(QObject *parent = nullptr);

    QVariantMap keys() const { return m_keys; }
    QVariantMap names() const { return m_names; }
    QVariantMap hints() const { return m_hints; }
    QVariantList actions() const { return m_list; }
    bool customized() const { return !m_custom.isEmpty(); }

    // the shortcut a key press makes, or an empty string for modifiers alone
    Q_INVOKABLE static QString sequence(int key, int modifiers);
    Q_INVOKABLE static QString display(const QString &sequence);
    // the action for a key press, or an empty string
    Q_INVOKABLE QString find(int key, int modifiers) const { return m_byKey.value(sequence(key, modifiers)); }
    Q_INVOKABLE bool editorOnly(const QString &id) const;

    // whether an action can have a shortcut: {problem} says why not, and
    // {id, title} is the action that has it now
    Q_INVOKABLE QVariantMap check(const QString &id, const QString &sequence) const;
    // puts it in place of the one at `index`, or adds it with -1; takes it from
    // the action that had it
    Q_INVOKABLE void assign(const QString &id, int index, const QString &sequence);
    Q_INVOKABLE void remove(const QString &id, int index);
    Q_INVOKABLE void reset(const QString &id);
    Q_INVOKABLE void resetAll();

signals:
    void changed();

private:
    struct Action {
        QString id, group, title;
        QStringList defaults;
        bool editor = false; // only while typing in a note
    };
    void take(const QString &sequence, const QString &except);
    void setKeys(const QString &id, const QStringList &keys);
    void rebuild();
    void save();

    QSettings m_settings;
    QVector<Action> m_actions;
    QHash<QString, QStringList> m_custom;
    QHash<QString, QString> m_byKey;
    QVariantMap m_keys, m_names, m_hints;
    QVariantList m_list;
};
