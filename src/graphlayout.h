#pragma once

#include <QObject>
#include <QVariantList>
#include <QVector>

// Where the notes go in the graph: they push each other away, links pull them
// together, and it settles down over time. Worked out here rather than in QML
// because every note is compared with the ones around it, many times over.
class GraphLayout : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    // starts from these places; edges are [[from, to]]
    Q_INVOKABLE void start(const QVariantList &x, const QVariantList &y, const QVariantList &edges);
    // moves on by at least one step, and by more if they fit in the time;
    // returns how much movement is left (0 when settled)
    Q_INVOKABLE qreal step(qreal alpha, int dragging, int milliseconds);
    Q_INVOKABLE void place(int node, qreal x, qreal y);
    // the places as arrays of doubles
    Q_INVOKABLE QByteArray xs() const { return bytes(m_x); }
    Q_INVOKABLE QByteArray ys() const { return bytes(m_y); }

private:
    static QByteArray bytes(const QVector<double> &v)
    {
        return QByteArray(reinterpret_cast<const char *>(v.constData()), v.size() * qsizetype(sizeof(double)));
    }
    void tick(qreal alpha, int dragging);

    QVector<double> m_x, m_y, m_vx, m_vy;
    QVector<QPair<int, int>> m_edges;
};
