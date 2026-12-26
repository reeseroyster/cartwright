// The list behind the Browse grid: the catalog, filtered and sorted.
#pragma once
#include <QAbstractListModel>
#include <QTimer>

#include "catalog.h"

class HackModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString game MEMBER m_game NOTIFY filterChanged)
    Q_PROPERTY(QString query MEMBER m_query NOTIFY filterChanged)
    Q_PROPERTY(QString sort MEMBER m_sort NOTIFY filterChanged)
    Q_PROPERTY(QString difficulty MEMBER m_difficulty NOTIFY filterChanged)
    Q_PROPERTY(QString type MEMBER m_type NOTIFY filterChanged)
    Q_PROPERTY(bool oneClickOnly MEMBER m_oneClick NOTIFY filterChanged)
    Q_PROPERTY(bool finishedOnly MEMBER m_finished NOTIFY filterChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QStringList types READ types NOTIFY countChanged)
    Q_PROPERTY(QStringList difficulties READ difficulties NOTIFY countChanged)
public:
    enum Role { IdRole = Qt::UserRole + 1, TitleRole, AuthorRole, DifficultyRole, TypeRole, RatingRole, DownloadsRole, DateRole, GameRole, HasShotRole, WebRole, BestRole };
    HackModel(const Catalog *catalog, QObject *parent);
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return int(m_rows.size()); }
    QStringList types() const { return m_types; }
    QStringList difficulties() const { return m_difficulties; }
    Q_INVOKABLE QString idAt(int row) const { return row >= 0 && row < m_rows.size() ? m_catalog->hacks[m_rows[row]].id : QString(); }
    void refresh();
signals:
    void filterChanged();
    void countChanged();
private:
    const Catalog *m_catalog;
    QVector<int> m_rows;
    QStringList m_types, m_difficulties;
    QString m_game, m_query, m_sort = QStringLiteral("popular"), m_difficulty, m_type;
    bool m_oneClick = false, m_finished = false;
    QTimer m_later;
};

// Best first for one kind of order. Shared with the shelves on Home.
void sortHacks(const Catalog &catalog, QVector<int> *rows, const QString &order);
