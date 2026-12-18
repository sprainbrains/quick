#ifndef DIALOGFOLDERMODEL_H
#define DIALOGFOLDERMODEL_H

#include <QSortFilterProxyModel>

class DialogsModel;

class DialogFolderModel : public QSortFilterProxyModel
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

    Q_INVOKABLE void refreshFilter();

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

signals:
    void sourceChanged();
    void folderIndexChanged();

private:
    DialogsModel *_source;
    int _folderIndex;
};

#endif // DIALOGFOLDERMODEL_H
