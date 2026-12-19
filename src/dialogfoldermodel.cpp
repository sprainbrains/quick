#include "dialogfoldermodel.h"

#include "dialogsmodel.h"

#include <algorithm>

DialogFolderModel::DialogFolderModel(QObject *parent)
    : QAbstractListModel(parent)
    , _source(0)
    , _folderIndex(-1)
    , _rows()
    , _pendingMove(false)
    , _moveDest(-1)
    , _moveProxyStart(-1)
    , _moveProxyCount(0)
{
#if QT_VERSION < 0x050000
    setRoleNames(roleNames());
#endif
}

QObject* DialogFolderModel::source() const
{
    return _source;
}

void DialogFolderModel::setSource(QObject *source)
{
    DialogsModel *model = dynamic_cast<DialogsModel *>(source);
    if (_source == model)
        return;

    if (_source) {
        _source->disconnect(this);
    }

    _source = model;

    if (_source) {
        connect(_source, SIGNAL(rowsInserted(QModelIndex,int,int)),
                this, SLOT(onSourceRowsInserted(QModelIndex,int,int)));
        connect(_source, SIGNAL(rowsRemoved(QModelIndex,int,int)),
                this, SLOT(onSourceRowsRemoved(QModelIndex,int,int)));
        connect(_source, SIGNAL(rowsAboutToBeMoved(QModelIndex,int,int,QModelIndex,int)),
                this, SLOT(onSourceRowsAboutToBeMoved(QModelIndex,int,int,QModelIndex,int)));
        connect(_source, SIGNAL(rowsMoved(QModelIndex,int,int,QModelIndex,int)),
                this, SLOT(onSourceRowsMoved(QModelIndex,int,int,QModelIndex,int)));
        connect(_source, SIGNAL(dataChanged(QModelIndex,QModelIndex,QVector<int>)),
                this, SLOT(onSourceDataChanged(QModelIndex,QModelIndex,QVector<int>)));
        connect(_source, SIGNAL(layoutAboutToBeChanged(QList<QPersistentModelIndex>,QAbstractItemModel::LayoutChangeHint)),
                this, SLOT(onSourceLayoutAboutToBeChanged()));
        connect(_source, SIGNAL(layoutChanged(QList<QPersistentModelIndex>,QAbstractItemModel::LayoutChangeHint)),
                this, SLOT(onSourceLayoutChanged()));
        connect(_source, SIGNAL(modelReset()), this, SLOT(onSourceReset()));
        connect(_source, SIGNAL(statusChanged()), this, SLOT(refreshFilter()));
        connect(_source, SIGNAL(destroyed(QObject*)), this, SLOT(onSourceDestroyed(QObject*)));
    }

    rebuildRows();
    emit sourceChanged();
}

int DialogFolderModel::folderIndex() const
{
    return _folderIndex;
}

void DialogFolderModel::setFolderIndex(int folderIndex)
{
    if (_folderIndex == folderIndex)
        return;
    _folderIndex = folderIndex;
    emit folderIndexChanged();
    rebuildRows();
}

bool DialogFolderModel::acceptRow(qint32 sourceRow) const
{
    if (!_source || _folderIndex < 0)
        return true;
    return _source->folderContains(sourceRow, _folderIndex);
}

static QVector<int> mapSourceRows(const QVector<int> &rows, int start, int end, int destinationRow)
{
    const int movedCount = end - start + 1;
    const int newStart = destinationRow > end ? destinationRow - movedCount : destinationRow;
    QVector<int> mapped;
    mapped.reserve(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        int r = rows.at(i);
        if (r >= start && r <= end) {
            r = newStart + (r - start);
        } else if (destinationRow > end) {
            if (r > end && r < destinationRow)
                r -= movedCount;
        } else if (destinationRow <= start) {
            if (r >= destinationRow && r < start)
                r += movedCount;
        }
        mapped.append(r);
    }
    return mapped;
}

QVector<int> DialogFolderModel::filteredRows() const
{
    QVector<int> result;
    if (!_source)
        return result;

    const int count = _source->rowCount();
    result.reserve(count);
    if (_folderIndex < 0 || _source->isDefaultFolder(_folderIndex)) {
        for (int i = 0; i < count; ++i) {
            if (acceptRow(i))
                result.append(i);
        }
        return result;
    }

    QList<QPair<int, int> > pinned;
    QVector<int> rest;
    rest.reserve(count);
    for (int i = 0; i < count; ++i) {
        if (!acceptRow(i))
            continue;
        const qint32 rank = _source->folderPinnedRank(i, _folderIndex);
        if (rank >= 0)
            pinned.append(qMakePair(rank, i));
        else
            rest.append(i);
    }
    std::sort(pinned.begin(), pinned.end());
    result.reserve(pinned.size() + rest.size());
    for (int i = 0; i < pinned.size(); ++i)
        result.append(pinned.at(i).second);
    result += rest;
    return result;
}

void DialogFolderModel::syncRows(const QVector<int> &newRows)
{
    if (newRows == _rows)
        return;

    // Remove rows that are no longer displayed.
    for (int i = _rows.size() - 1; i >= 0; --i) {
        if (newRows.contains(_rows.at(i)))
            continue;
        beginRemoveRows(QModelIndex(), i, i);
        _rows.removeAt(i);
        endRemoveRows();
    }

    // If the remaining rows are no longer in the desired order (for example
    // pinned order changed), it is safer to rebuild than to display a wrong
    // order. This only happens when folder definitions change.
    int check = 0;
    for (int i = 0; i < newRows.size() && check < _rows.size(); ++i) {
        if (newRows.at(i) == _rows.at(check))
            ++check;
    }
    if (check != _rows.size()) {
        beginResetModel();
        _rows = newRows;
        endResetModel();
        return;
    }

    // Insert missing rows at their position relative to already displayed rows.
    for (int i = 0; i < newRows.size(); ++i) {
        const int sourceRow = newRows.at(i);
        if (indexOfSourceRow(sourceRow) >= 0)
            continue;

        int pos = _rows.size();
        for (int j = i + 1; j < newRows.size(); ++j) {
            const int existing = indexOfSourceRow(newRows.at(j));
            if (existing >= 0) {
                pos = existing;
                break;
            }
        }
        beginInsertRows(QModelIndex(), pos, pos);
        _rows.insert(pos, sourceRow);
        endInsertRows();
    }
}

void DialogFolderModel::rebuildRows()
{
    const QVector<int> newRows = filteredRows();
    if (newRows == _rows)
        return;

    beginResetModel();
    _rows = newRows;
    endResetModel();
}

void DialogFolderModel::refreshFilter()
{
    if (!_source) {
        if (!_rows.isEmpty()) {
            beginResetModel();
            _rows.clear();
            endResetModel();
        }
        return;
    }

    syncRows(filteredRows());
}

int DialogFolderModel::indexOfSourceRow(qint32 sourceRow) const
{
    // _rows is not sorted by source row for non-default folders: pinned chats
    // come first (ordered by pinned rank), followed by the rest. Do not use
    // binary search here or dataChanged for arbitrary rows is lost.
    for (int i = 0; i < _rows.size(); ++i) {
        if (_rows.at(i) == int(sourceRow))
            return i;
    }
    return -1;
}

int DialogFolderModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    return _rows.size();
}

QVariant DialogFolderModel::data(const QModelIndex &index, int role) const
{
    if (!_source || !index.isValid() || index.row() < 0 || index.row() >= _rows.size())
        return QVariant();

    const qint32 sourceRow = _rows.at(index.row());
    if (role == DialogsModel::pinnedRoleId())
        return _source->isFolderPinned(sourceRow, _folderIndex);

    return _source->data(_source->index(sourceRow), role);
}

QHash<int, QByteArray> DialogFolderModel::roleNames() const
{
    // QML queries roleNames when the model object is created, which happens
    // before the source property is assigned. Roles must therefore be
    // available without the source model.
    return DialogsModel::dialogRoleNames();
}

void DialogFolderModel::onSourceRowsInserted(const QModelIndex &parent, int first, int last)
{
    Q_UNUSED(parent);
    if (!_source || first < 0 || last < first)
        return;

    const int count = last - first + 1;
    for (int i = 0; i < _rows.size(); ++i) {
        if (_rows[i] >= first)
            _rows[i] += count;
    }
    syncRows(filteredRows());
}

void DialogFolderModel::onSourceRowsRemoved(const QModelIndex &parent, int first, int last)
{
    Q_UNUSED(parent);
    if (first < 0 || last < first)
        return;

    // Accepted rows from a removed source range are contiguous in the proxy.
    int proxyFirst = -1;
    int proxyLast = -1;
    for (int i = 0; i < _rows.size(); ++i) {
        if (_rows.at(i) >= first && _rows.at(i) <= last) {
            if (proxyFirst < 0)
                proxyFirst = i;
            proxyLast = i;
        } else if (proxyFirst >= 0) {
            break;
        }
    }

    if (proxyFirst >= 0) {
        beginRemoveRows(QModelIndex(), proxyFirst, proxyLast);
        _rows.remove(proxyFirst, proxyLast - proxyFirst + 1);
        endRemoveRows();
    }

    const int count = last - first + 1;
    for (int i = 0; i < _rows.size(); ++i) {
        if (_rows.at(i) > last)
            _rows[i] -= count;
    }
}

void DialogFolderModel::onSourceRowsAboutToBeMoved(const QModelIndex &parent, int start, int end,
                                                   const QModelIndex &destinationParent, int destinationRow)
{
    Q_UNUSED(parent);
    Q_UNUSED(destinationParent);
    Q_UNUSED(start);
    Q_UNUSED(end);
    Q_UNUSED(destinationRow);
    _pendingMove = true;
}

void DialogFolderModel::onSourceRowsMoved(const QModelIndex &parent, int start, int end,
                                          const QModelIndex &destinationParent, int destinationRow)
{
    Q_UNUSED(parent);
    Q_UNUSED(destinationParent);

    _pendingMove = false;
    if (!_source || start < 0 || end < start)
        return;

    const QVector<int> mappedOld = mapSourceRows(_rows, start, end, destinationRow);
    const QVector<int> newRows = filteredRows();
    if (newRows == mappedOld) {
        _rows = mappedOld;
        return;
    }

    // Find the moved source rows' positions in the old display list.
    const int movedCount = end - start + 1;
    const int newStart = destinationRow > end ? destinationRow - movedCount : destinationRow;
    QVector<int> positions;
    for (int i = 0; i < mappedOld.size(); ++i) {
        if (mappedOld.at(i) >= newStart && mappedOld.at(i) < newStart + movedCount)
            positions.append(i);
    }

    if (!positions.isEmpty()) {
        bool contiguous = true;
        for (int i = 1; i < positions.size(); ++i) {
            if (positions.at(i) != positions.at(i - 1) + 1) {
                contiguous = false;
                break;
            }
        }
        if (contiguous) {
            const int proxyStart = positions.first();
            const int proxyCount = positions.size();
            int targetPos = -1;
            for (int i = 0; i < newRows.size(); ++i) {
                if (newRows.at(i) == newStart || (newRows.at(i) >= newStart && newRows.at(i) < newStart + movedCount)) {
                    targetPos = i;
                    break;
                }
            }
            if (targetPos >= 0) {
                int proxyDest = targetPos;
                if (targetPos > proxyStart)
                    proxyDest += proxyCount;
                if (proxyDest >= proxyStart && proxyDest <= proxyStart + proxyCount) {
                    _rows = newRows;
                    return;
                }
                if (beginMoveRows(QModelIndex(), proxyStart, proxyStart + proxyCount - 1,
                                  QModelIndex(), proxyDest)) {
                    QVector<int> moved;
                    moved.reserve(proxyCount);
                    for (int i = 0; i < proxyCount; ++i)
                        moved.append(_rows.takeAt(proxyStart));
                    int insertAt = proxyDest;
                    if (proxyDest > proxyStart)
                        insertAt -= proxyCount;
                    insertAt = qBound(0, insertAt, _rows.size());
                    for (int i = 0; i < moved.size(); ++i)
                        _rows.insert(insertAt + i, moved.at(i));
                    endMoveRows();
                    _rows = newRows;
                    return;
                }
            }
        }
    }

    syncRows(newRows);
}

void DialogFolderModel::onSourceDataChanged(const QModelIndex &topLeft,
                                            const QModelIndex &bottomRight,
                                            const QVector<int> &roles)
{
    if (!_source || !topLeft.isValid() || !bottomRight.isValid())
        return;

    bool membershipChanged = false;
    for (int sourceRow = topLeft.row(); sourceRow <= bottomRight.row(); ++sourceRow) {
        const int proxyRow = indexOfSourceRow(sourceRow);
        const bool present = proxyRow >= 0;
        // Accepted membership can change with unread counters, unread mark,
        // archive folder or muted flag (exclude_read/exclude_muted/
        // exclude_archived). Refresh the proxy filter in that case instead of
        // leaving stale rows visible (or missing) until the folder list is
        // rebuilt.
        if (present != acceptRow(sourceRow)) {
            membershipChanged = true;
            continue;
        }
        if (proxyRow >= 0)
            emit dataChanged(index(proxyRow), index(proxyRow), roles);
    }
    if (membershipChanged)
        refreshFilter();
}

void DialogFolderModel::onSourceLayoutAboutToBeChanged()
{
}

void DialogFolderModel::onSourceLayoutChanged()
{
    if (_pendingMove)
        return;

    const QVector<int> newRows = filteredRows();
    if (newRows != _rows) {
        beginResetModel();
        _rows = newRows;
        endResetModel();
    }
}

void DialogFolderModel::onSourceReset()
{
    _pendingMove = false;
    rebuildRows();
}

void DialogFolderModel::onSourceDestroyed(QObject *object)
{
    Q_UNUSED(object);
    _source = 0;
    if (!_rows.isEmpty()) {
        beginResetModel();
        _rows.clear();
        endResetModel();
    }
}
