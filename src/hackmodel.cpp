#include "hackmodel.h"

#include <algorithm>
#include <cmath>

static const QStringList kDifficulties{"Newcomer", "Beginner", "Casual", "Vanilla", "Intermediate", "Advanced", "Veteran", "Expert", "Master", "Grandmaster"};

void sortHacks(const Catalog &catalog, QVector<int> *rows, const QString &order) {
    const auto &h = catalog.hacks;
    const auto by = [&](auto key) {
        std::stable_sort(rows->begin(), rows->end(), [&](int a, int b) { return key(h[a]) > key(h[b]); });
    };
    if (order == "new") by([](const Hack &x) { return x.date; });
    else if (order == "name") std::stable_sort(rows->begin(), rows->end(), [&](int a, int b) { return h[a].title.compare(h[b].title, Qt::CaseInsensitive) < 0; });
    else if (order == "rated")
        // Pull scores with few votes toward the middle, or one friend's five
        // stars would beat a hundred players' 4.8.
        by([](const Hack &x) { const int n = x.votes ? x.votes : (x.rating > 0 ? 4 : 0); return (x.rating * n + 3.0 * 8) / (n + 8); });
    else by([](const Hack &x) { return x.downloads; });
}

HackModel::HackModel(const Catalog *catalog, QObject *parent) : QAbstractListModel(parent), m_catalog(catalog) {
    // Several filters often change together, and typing changes one quickly.
    m_later.setSingleShot(true);
    m_later.setInterval(40);
    connect(&m_later, &QTimer::timeout, this, &HackModel::refresh);
    connect(this, &HackModel::filterChanged, &m_later, qOverload<>(&QTimer::start));
}

void HackModel::refresh() {
    const QStringList words = m_query.toLower().split(' ', Qt::SkipEmptyParts);
    const int game = m_game.isEmpty() ? -1 : m_catalog->gameIndex(m_game);
    QVector<int> rows;
    QHash<QString, int> types, levels;
    for (int i = 0; i < m_catalog->hacks.size(); ++i) {
        const Hack &h = m_catalog->hacks[i];
        if (!m_game.isEmpty() && h.game != game) continue;
        if (!std::all_of(words.begin(), words.end(), [&](const QString &w) { return h.hay.contains(w); })) continue;
        const QStringList kinds = h.type.split(QStringLiteral(", "), Qt::SkipEmptyParts);
        for (const QString &k : kinds) ++types[k];
        if (!h.difficulty.isEmpty()) ++levels[h.difficulty];
        if (!m_type.isEmpty() && !kinds.contains(m_type)) continue;
        if (!m_difficulty.isEmpty() && h.difficulty != m_difficulty) continue;
        if (m_oneClick && !h.oneClick()) continue;
        if (m_finished && (h.demo || h.type == "Demo" || h.type == "Incomplete")) continue;
        rows << i;
    }
    sortHacks(*m_catalog, &rows, m_sort);
    beginResetModel();
    m_rows = rows;
    m_types = types.keys();
    std::sort(m_types.begin(), m_types.end(), [&](const QString &a, const QString &b) { return types[a] > types[b]; });
    m_types = m_types.mid(0, 10);
    m_difficulties.clear();
    for (const QString &d : kDifficulties) if (levels.contains(d)) m_difficulties << d;
    endResetModel();
    emit countChanged();
}

QVariant HackModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_rows.size()) return {};
    const Hack &h = m_catalog->hacks[m_rows[index.row()]];
    switch (role) {
    case IdRole: return h.id;
    case TitleRole: return h.title;
    case AuthorRole: return h.author;
    case DifficultyRole: return h.difficulty;
    case TypeRole: return h.type;
    case RatingRole: return h.rating;
    case DownloadsRole: return h.downloads;
    case DateRole: return h.date;
    case GameRole: return m_catalog->games[h.game].id;
    case HasShotRole: return !h.shots.isEmpty();
    case WebRole: return !h.oneClick();
    case BestRole: return h.best;
    }
    return {};
}

QHash<int, QByteArray> HackModel::roleNames() const {
    return {{IdRole, "hackId"}, {TitleRole, "title"}, {AuthorRole, "author"}, {DifficultyRole, "difficulty"}, {TypeRole, "kind"}, {RatingRole, "rating"},
            {DownloadsRole, "downloads"}, {DateRole, "date"}, {GameRole, "gameId"}, {HasShotRole, "hasShot"}, {WebRole, "web"}, {BestRole, "best"}};
}
