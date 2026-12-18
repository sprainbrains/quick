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
    for (int i = 0; i < count; ++i) {
        if (acceptRow(i))
            result.append(i);
    }
    return result;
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

    const QVector<int> newRows = filteredRows();
    if (newRows == _rows)
        return;

    // Apply removals then insertions so the list view keeps its position even
    // when one folder's membership changes.
    // New rows are sorted source indices; old _rows are also sorted.
    for (int i = _rows.size() - 1; i >= 0; --i) {
        if (std::binary_search(newRows.constBegin(), newRows.constEnd(), _rows.at(i)))
            continue;
        beginRemoveRows(QModelIndex(), i, i);
        _rows.removeAt(i);
        endRemoveRows();
    }

    for (int i = 0; i < newRows.size(); ++i) {
        const int sourceRow = newRows.at(i);
        if (std::binary_search(_rows.constBegin(), _rows.constEnd(), sourceRow))
            continue;

        const int pos = int(std::lower_bound(_rows.constBegin(), _rows.constEnd(), sourceRow)
                            - _rows.constBegin());
        beginInsertRows(QModelIndex(), pos, pos);
        _rows.insert(pos, sourceRow);
        endInsertRows();
    }
}

int DialogFolderModel::indexOfSourceRow(qint32 sourceRow) const
{
    const QVector<int>::const_iterator it = std::lower_bound(_rows.constBegin(), _rows.constEnd(), int(sourceRow));
    if (it == _rows.constEnd() || *it != sourceRow)
        return -1;
    return int(it - _rows.constBegin());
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

    return _source->data(_source->index(_rows.at(index.row())), role);
}

QHash<int, QByteArray> DialogFolderModel::roleNames() const
{
    if (_source)
        return _source->roleNames();
    return QAbstractListModel::roleNames();
}

void DialogFolderModel::onSourceRowsInserted(const QModelIndex &parent, int first, int last)
{
    Q_UNUSED(parent);
    if (!_source || first < 0 || last < first)
        return;

    const int count = last - first + 1;

    // Existing source rows at/after the insertion point shift by count.
    for (int i = 0; i < _rows.size(); ++i) {
        if (_rows[i] >= first)
            _rows[i] += count;
    }

    QVector<int> accepted;
    accepted.reserve(count);
    for (int row = first; row <= last; ++row) {
        if (acceptRow(row))
            accepted.append(row);
    }

    if (accepted.isEmpty())
        return;

    int proxyPos = 0;
    while (proxyPos < _rows.size() && _rows.at(proxyPos) < accepted.first())
        ++proxyPos;

    beginInsertRows(QModelIndex(), proxyPos, proxyPos + accepted.size() - 1);
    for (int i = 0; i < accepted.size(); ++i)
        _rows.insert(proxyPos + i, accepted.at(i));
    endInsertRows();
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

    _pendingMove = false;
    _moveDest = -1;
    _moveProxyStart = -1;
    _moveProxyCount = 0;

    if (!_source || start < 0 || end < start || destinationRow < 0
            || (destinationRow >= start && destinationRow <= end)
            || destinationRow > _source->rowCount())
        return;

    // Count moved rows accepted by this folder.
    QVector<int> proxyPositions;
    for (int sourceRow = start; sourceRow <= end; ++sourceRow) {
        if (!acceptRow(sourceRow))
            continue;
        const int p = indexOfSourceRow(sourceRow);
        if (p >= 0)
            proxyPositions.append(p);
    }

    if (proxyPositions.isEmpty())
        return;

    // Accepted moved rows form a contiguous block in the proxy list.
    const int proxyStart = proxyPositions.first();
    const int proxyCount = proxyPositions.size();

    // Insertion position among the remaining proxy rows. destinationRow is
    // expressed in pre-move source coordinates.
    int targetProxy = 0;
    for (int i = 0; i < _rows.size(); ++i) {
        const int sourceRow = _rows.at(i);
        if (sourceRow >= start && sourceRow <= end)
            continue;
        if (sourceRow < destinationRow)
            targetProxy = i + 1;
        else
            break;
    }

    // Destination right next to the moved block does not reorder proxy rows.
    if (destinationRow == start || destinationRow == end + 1)
        return;
    if (targetProxy >= proxyStart && targetProxy <= proxyStart + proxyCount)
        return;

    // beginMoveRows destinationChild is in pre-removal proxy coordinates.
    int proxyDest = targetProxy;
    if (targetProxy > proxyStart + proxyCount)
        proxyDest += proxyCount;

    _pendingMove = true;
    _moveProxyStart = proxyStart;
    _moveProxyCount = proxyCount;
    _moveDest = proxyDest;
}

void DialogFolderModel::onSourceRowsMoved(const QModelIndex &parent, int start, int end,
                                          const QModelIndex &destinationParent, int destinationRow)
{
    Q_UNUSED(parent);
    Q_UNUSED(destinationParent);

    if (_pendingMove) {
        _pendingMove = false;

        const int proxyStart = _moveProxyStart;
        const int proxyCount = _moveProxyCount;
        const int proxyDest = _moveDest;

        if (proxyStart >= 0 && proxyCount > 0) {
            if (beginMoveRows(QModelIndex(), proxyStart, proxyStart + proxyCount - 1,
                              QModelIndex(), proxyDest)) {
                QVector<int> moved;
                moved.reserve(proxyCount);
                for (int i = 0; i < proxyCount; ++i)
                    moved.append(_rows.takeAt(proxyStart));

                int insertAt = proxyDest;
                if (proxyDest > proxyStart)
                    insertAt -= proxyCount;
                if (insertAt < 0)
                    insertAt = 0;
                if (insertAt > _rows.size())
                    insertAt = _rows.size();
                for (int i = 0; i < moved.size(); ++i)
                    _rows.insert(insertAt + i, moved.at(i));

                endMoveRows();
                _rows = mapSourceRows(_rows, start, end, destinationRow);
                return;
            } else {
                // Recompute the filtered list if the proxy move was rejected.
                const QVector<int> newRows = filteredRows();
                if (newRows != _rows) {
                    beginResetModel();
                    _rows = newRows;
                    endResetModel();
                }
                return;
            }
        }
    }

    // Source row indices changed even for rows we did not move in the proxy.
    _rows = mapSourceRows(_rows, start, end, destinationRow);
}

void DialogFolderModel::onSourceDataChanged(const QModelIndex &topLeft,
                                            const QModelIndex &bottomRight,
                                            const QVector<int> &roles)
{
    Q_UNUSED(roles);
    if (!_source || !topLeft.isValid() || !bottomRight.isValid())
        return;

    for (int sourceRow = topLeft.row(); sourceRow <= bottomRight.row(); ++sourceRow) {
        const int proxyRow = indexOfSourceRow(sourceRow);
        if (proxyRow >= 0)
            emit dataChanged(index(proxyRow), index(proxyRow));
    }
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
