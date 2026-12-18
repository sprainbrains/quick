#ifndef FOLDERSMODEL_H
#define FOLDERSMODEL_H

#include <QAbstractListModel>
#include <QVariant>
#include <QMutex>
#include <QSet>
#include <QVector>
#include <QHash>
#include "tgclient.h"

class FoldersModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QObject* client READ client WRITE setClient)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)

private:
    QMutex _mutex;
    QList<TgObject> _folders;

    TgClient* _client;
    TgLongVariant _userId;

    TgLongVariant _requestId;
    bool _loading;
    int _revision;
    int _matcherRevision;
    QList<QSet<quint64> > _includeSets;
    QList<QSet<quint64> > _excludeSets;
    QList<TgObject> _compiledFilters;
    QList<QHash<quint64, qint32> > _pinnedRanks;
    QVector<int> _unreadCounts;
    void rebuildMatchers();

    enum FolderRoles {
        TitleRole = Qt::UserRole + 1,
        IconRole,
        FolderIndexRole,
        UnreadCountRole
    };

    void setLoading(bool loading);
    QString cacheFilePath() const;
    void loadCache(qint64 userId);
    void saveCache();
    void seedDefaultFolder();

public:
    explicit FoldersModel(QObject *parent = 0);
    void resetState();

    QHash<int, QByteArray> roleNames() const;

    void setClient(QObject *client);
    QObject* client() const;

    int count() const;
    bool loading() const;
    int revision() const;

    int rowCount(const QModelIndex& parent = QModelIndex()) const;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const;

    TgObject createRow(TgObject filter);
    QList<TgObject> folders();
    const QList<TgObject> &foldersRef() const;

signals:
    void foldersChanged(QList<TgObject> folders);
    void countChanged();
    void loadingChanged();
    void revisionChanged();

public slots:
    void authorized(TgLongVariant userId);
    void messagesGetDialogFiltersResponse(TgVector data, TgLongVariant messageId);
    void handleDisconnected();
    void handleUpdate(TgObject update, TgLongVariant messageId, TgList users, TgList chats, qint32 date, qint32 seq, qint32 seqStart);
    Q_INVOKABLE void clearCache();

    void refresh();

    bool canFetchMoreDownwards() const;
    void fetchMoreDownwards();

    static bool matchesFilter(TgObject filter, TgObject peer);
    bool matchesFilterIndex(qint32 folderIndex, TgObject peer);
    qint32 pinnedRank(qint32 folderIndex, TgObject peer);
    void setUnreadCounts(const QVector<int> &counts);

};

#endif // FOLDERSMODEL_H
