#include "dialogfoldermodel.h"

#include "dialogsmodel.h"

DialogFolderModel::DialogFolderModel(QObject *parent)
    : QSortFilterProxyModel(parent)
    , _source(0)
    , _folderIndex(-1)
{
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
    _source = model;
    setSourceModel(model);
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
    invalidateFilter();
}

void DialogFolderModel::refreshFilter()
{
    invalidateFilter();
}

bool DialogFolderModel::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    Q_UNUSED(sourceParent);
    if (!_source || _folderIndex < 0)
        return true;
    return _source->folderContains(sourceRow, _folderIndex);
}
