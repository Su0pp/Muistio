#include "graphlayout.h"

#include <QElapsedTimer>
#include <QRandomGenerator>

#include <algorithm>
#include <cmath>
#include <numeric>

static const double kReach = 400; // notes further apart than this don't push each other

void GraphLayout::start(const QVariantList &x, const QVariantList &y, const QVariantList &edges)
{
    const int n = int(qMin(x.size(), y.size()));
    m_x.resize(n);
    m_y.resize(n);
    for (int i = 0; i < n; ++i) {
        m_x[i] = x[i].toDouble();
        m_y[i] = y[i].toDouble();
    }
    m_vx.fill(0, n);
    m_vy.fill(0, n);
    m_edges.clear();
    for (const QVariant &e : edges) {
        const QVariantList pair = e.toList();
        const int a = pair.value(0).toInt(), b = pair.value(1).toInt();
        if (pair.size() == 2 && a >= 0 && b >= 0 && a < n && b < n)
            m_edges.append({a, b});
    }
}

void GraphLayout::place(int node, qreal x, qreal y)
{
    if (node < 0 || node >= m_x.size())
        return;
    m_x[node] = x;
    m_y[node] = y;
}

qreal GraphLayout::step(qreal alpha, int dragging, int milliseconds)
{
    QElapsedTimer t;
    t.start();
    do {
        tick(alpha, dragging);
        alpha = dragging >= 0 ? qMax(alpha, 0.15) : alpha * 0.982;
        if (alpha < 0.008)
            return 0;
    } while (t.elapsed() * 2 < milliseconds && m_x.size() > 400); // small ones settle at their own pace
    return alpha;
}

void GraphLayout::tick(qreal a, int dragging)
{
    const int n = int(m_x.size());
    double *x = m_x.data(), *y = m_y.data(), *vx = m_vx.data(), *vy = m_vy.data();
    const auto push = [&](int i, int j) {
        double dx = x[i] - x[j], dy = y[i] - y[j];
        double d2 = dx * dx + dy * dy;
        if (d2 > kReach * kReach)
            return;
        if (d2 < 0.01) {
            dx = QRandomGenerator::global()->generateDouble() - 0.5;
            dy = QRandomGenerator::global()->generateDouble() - 0.5;
            d2 = 0.5;
        }
        const double f = 1400 * a / d2;
        vx[i] += dx * f;
        vy[i] += dy * f;
        vx[j] -= dx * f;
        vy[j] -= dy * f;
    };
    // sorted from left to right, so that only the ones within reach are compared
    QVector<int> order(n);
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [x](int p, int q) { return x[p] < x[q]; });
    const int *o = order.constData();
    for (int p = 0; p < n; ++p)
        for (int q = p + 1; q < n && x[o[q]] - x[o[p]] <= kReach; ++q)
            push(o[p], o[q]);
    // links
    for (const auto &e : std::as_const(m_edges)) {
        const int i = e.first, j = e.second;
        const double dx = x[j] - x[i], dy = y[j] - y[i];
        double d = std::sqrt(dx * dx + dy * dy);
        if (d == 0)
            d = 0.01;
        const double f = (d - 70) * 0.05 * a / d;
        vx[i] += dx * f;
        vy[i] += dy * f;
        vx[j] -= dx * f;
        vy[j] -= dy * f;
    }
    // towards the middle, slowing down
    for (int i = 0; i < n; ++i) {
        vx[i] = (vx[i] - x[i] * 0.012 * a) * 0.55;
        vy[i] = (vy[i] - y[i] * 0.012 * a) * 0.55;
        if (i == dragging) {
            vx[i] = vy[i] = 0;
            continue;
        }
        const double speed = std::sqrt(vx[i] * vx[i] + vy[i] * vy[i]);
        if (speed > 30) {
            vx[i] *= 30 / speed;
            vy[i] *= 30 / speed;
        }
        x[i] += vx[i];
        y[i] += vy[i];
    }
}
