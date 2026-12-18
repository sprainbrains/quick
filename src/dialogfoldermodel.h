#ifndef DIALOGFOLDERMODEL_H
#define DIALOGFOLDERMODEL_H

#include <QAbstractListModel>
#include <QVector>

class DialogsModel;

class DialogFolderModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QObject* source READ source WRITE setSource)
    Q_PROPERTY(int folderIndex READ folderIndex WRITE setFolderIndex)

public:
    explicit DialogFolderModel(QObject *parent = 0);

    QObject* source() const;
    void setSource(QObject *source);
    int folderIndex() const;
    void setFolderIndex(int folderIndex);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void refreshFilter();

signals:
    void sourceChanged();
    void folderIndexChanged();

private slots:
    void onSourceRowsInserted(const QModelIndex &parent, int first, int last);
    void onSourceRowsRemoved(const QModelIndex &parent, int first, int last);
    void onSourceRowsAboutToBeMoved(const QModelIndex &parent, int start, int end,
                                    const QModelIndex &destinationParent, int destinationRow);
    void onSourceRowsMoved(const QModelIndex &parent, int start, int end,
                           const QModelIndex &destinationParent, int destinationRow);
    void onSourceDataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight,
                             const QVector<int> &roles);
    void onSourceLayoutAboutToBeChanged();
    void onSourceLayoutChanged();
    void onSourceReset();
    void onSourceDestroyed(QObject *object);

private:
    bool acceptRow(qint32 sourceRow) const;
    QVector<int> filteredRows() const;
    void rebuildRows();
    void syncRows(const QVector<int> &newRows);
    int indexOfSourceRow(qint32 sourceRow) const;

    DialogsModel *_source;
    int _folderIndex;
    QVector<int> _rows;

    bool _pendingMove;
    int _moveDest;
    int _moveProxyStart;
    int _moveProxyCount;
};

#endif // DIALOGFOLDERMODEL_H
