#include "dialogsmodel.h"

#include "tlschema.h"
#include <QMutexLocker>
#include <QColor>
#include <QDateTime>
#include "messageutil.h"

static void mergeGlobalPeers(TgList &target, const TgList &source)
{
    for (qint32 i = 0; i < source.size(); ++i) {
        const TgObject peer = source[i].toMap();
        bool found = false;
        for (qint32 j = 0; j < target.size(); ++j) {
            const TgObject existing = target[j].toMap();
            if (TgClient::commonPeerType(existing) == TgClient::commonPeerType(peer)
                    && TgClient::getPeerId(existing) == TgClient::getPeerId(peer)) {
                target[j] = peer;
                found = true;
                break;
            }
        }
        if (!found)
            target.append(peer);
    }
}

static TgObject findGlobalPeer(const TgObject &peer)
{
    for (qint32 i = 0; i < globalUsers().size(); ++i) {
        const TgObject candidate = globalUsers()[i].toMap();
        if (TgClient::peersEqual(candidate, peer))
            return candidate;
    }
    for (qint32 i = 0; i < globalChats().size(); ++i) {
        const TgObject candidate = globalChats()[i].toMap();
        if (TgClient::peersEqual(candidate, peer))
            return candidate;
    }
    return TgObject();
}

static TgObject findGlobalPeerById(qint64 peerId)
{
    for (qint32 i = 0; i < globalUsers().size(); ++i) {
        const TgObject candidate = globalUsers()[i].toMap();
        if (TgClient::getPeerId(candidate) == peerId)
            return candidate;
    }
    for (qint32 i = 0; i < globalChats().size(); ++i) {
        const TgObject candidate = globalChats()[i].toMap();
        if (TgClient::getPeerId(candidate) == peerId)
            return candidate;
    }
    return TgObject();
}

static TgObject findPeerForMessage(TgObject message, TgObject fallbackPeer)
{
    TgObject fromId = message["from_id"].toMap();
    TgObject sender = findGlobalPeer(fromId);
    if (ID(sender) == 0 && ID(fromId) != 0 && TgClient::peersEqual(fromId, fallbackPeer))
        sender = fallbackPeer;
    if (ID(sender) == 0 && ID(fromId) == 0)
        sender = fallbackPeer;
    return sender;
}

static TgObject makePeerFromSender(const TgObject &sender)
{
    TgObject fromId;
    if (TgClient::isChannel(sender)) {
        ID_PROPERTY(fromId) = TLType::PeerChannel;
        fromId["channel_id"] = TgClient::getPeerId(sender);
    } else if (TgClient::isChat(sender)) {
        ID_PROPERTY(fromId) = TLType::PeerChat;
        fromId["chat_id"] = TgClient::getPeerId(sender);
    } else if (TgClient::isUser(sender)) {
        ID_PROPERTY(fromId) = TLType::PeerUser;
        fromId["user_id"] = TgClient::getPeerId(sender);
    }
    return fromId;
}

//TODO archived chats

DialogsModel::DialogsModel(QObject *parent)
    : QAbstractListModel(parent)
    , _mutex(QMutex::Recursive)
    , _dialogs()
    , _client(0)
    , _userId(0)
    , _requestId(0)
    , _offsets()
    , _avatarDownloader(0)
    , _folders(0)
    , _lastPinnedIndex(-1)
{
#if QT_VERSION < 0x050000
    setRoleNames(roleNames());
#endif
}

void DialogsModel::setFolders(QObject *model)
{
    QMutexLocker lock(&_mutex);

    if (_folders) {
        _folders->disconnect(this);
    }

    _folders = dynamic_cast<FoldersModel*>(model);
    foldersChanged(_folders ? _folders->folders() : QList<TgObject>());

    if (!_folders) return;

    connect(_folders, SIGNAL(foldersChanged(QList<TgObject>)), this, SLOT(foldersChanged(QList<TgObject>)));
}

QObject* DialogsModel::folders() const
{
    return _folders;
}

void DialogsModel::foldersChanged(QList<TgObject> folders)
{
    QMutexLocker lock(&_mutex);

    for (qint32 i = 0; i < _dialogs.size(); ++i) {
        TgObject row = _dialogs[i];

        TgList dialogFolders;

        for (qint32 j = 0; j < folders.size(); ++j) {
            if (FoldersModel::matchesFilter(folders[j], qDeserialize(row["peerBytes"].toByteArray()).toMap())) {
                dialogFolders << j;
            }
        }

        row["folders"] = dialogFolders;

        _dialogs[i] = row;

        emit dataChanged(index(i), index(i));
    }
}

void DialogsModel::resetState()
{
    if (!_dialogs.isEmpty()) {
        beginRemoveRows(QModelIndex(), 0, _dialogs.size() - 1);
        _dialogs.clear();
        endRemoveRows();
    }

    _requestId = 0;
    _offsets = TgObject();
    _offsets["_start"] = true;
    _lastPinnedIndex = -1;
}

QHash<int, QByteArray> DialogsModel::roleNames() const
{
    static QHash<int, QByteArray> roles;

    if (!roles.isEmpty())
        return roles;

    roles[TitleRole] = "title";
    roles[ThumbnailColorRole] = "thumbnailColor";
    roles[ThumbnailTextRole] = "thumbnailText";
    roles[AvatarRole] = "avatar";
    roles[MessageTimeRole] = "messageTime";
    roles[MessageTextRole] = "messageText";
    roles[TooltipRole] = "tooltip";
    roles[PeerBytesRole] = "peerBytes";
    roles[MessageSenderNameRole] = "messageSenderName";
    roles[MessageSenderColorRole] = "messageSenderColor";

    return roles;
}

void DialogsModel::setClient(QObject *client)
{
    QMutexLocker lock(&_mutex);

    if (_client) {
        _client->disconnect(this);
    }

    _client = dynamic_cast<TgClient*>(client);
    _userId = 0;

    resetState();

    if (!_client) return;

    connect(_client, SIGNAL(authorized(TgLongVariant)), this, SLOT(authorized(TgLongVariant)));
    connect(_client, SIGNAL(messagesDialogsResponse(TgObject,TgLongVariant)), this, SLOT(messagesGetDialogsResponse(TgObject,TgLongVariant)));
    connect(_client, SIGNAL(gotUpdate(TgObject,TgLongVariant,TgList,TgList,qint32,qint32,qint32)), this, SLOT(gotUpdate(TgObject,TgLongVariant,TgList,TgList,qint32,qint32,qint32)));
    connect(_client, SIGNAL(gotMessageUpdate(TgObject,TgLongVariant)), this, SLOT(gotMessageUpdate(TgObject,TgLongVariant)));
}

QObject* DialogsModel::client() const
{
    return _client;
}

void DialogsModel::setAvatarDownloader(QObject *avatarDownloader)
{
    QMutexLocker lock(&_mutex);

    if (_avatarDownloader) {
        _avatarDownloader->disconnect(this);
    }

    _avatarDownloader = dynamic_cast<AvatarDownloader*>(avatarDownloader);

    if (!_avatarDownloader) return;

    connect(_avatarDownloader, SIGNAL(avatarDownloaded(TgLongVariant,QString)), this, SLOT(avatarDownloaded(TgLongVariant,QString)));
}

QObject* DialogsModel::avatarDownloader() const
{
    return _avatarDownloader;
}

int DialogsModel::rowCount(const QModelIndex &parent) const
{
    return _dialogs.size();
}

QVariant DialogsModel::data(const QModelIndex &index, int role) const
{
    if (index.row() < 0 || index.row() >= _dialogs.size())
        return QVariant();

    return _dialogs[index.row()][roleNames()[role]];
}

bool DialogsModel::canFetchMoreDownwards() const
{
    return _client && _client->isAuthorized() && !_requestId.toLongLong() && !_offsets.isEmpty();
}

void DialogsModel::fetchMoreDownwards()
{
    QMutexLocker lock(&_mutex);

    _requestId = _client->messagesGetDialogsWithOffsets(_offsets, 40);
}

void DialogsModel::authorized(TgLongVariant userId)
{
    QMutexLocker lock(&_mutex);

    if (_userId != userId) {
        resetState();
        _userId = userId;
        fetchMoreDownwards();
    }
}

void DialogsModel::messagesGetDialogsResponse(TgObject data, TgLongVariant messageId)
{
    QMutexLocker lock(&_mutex);

    if (_requestId != messageId) {
        return;
    }

    _requestId = 0;

    switch (GETID(data)) {
    case TLType::MessagesDialogs:
    case TLType::MessagesDialogsNotModified:
        _offsets = TgObject();
        break;
    case TLType::MessagesDialogsSlice:
        _offsets = TgClient::getDialogsOffsets(data);
        break;
    }

    TgList dialogsList = data["dialogs"].toList();
    TgList messagesList = data["messages"].toList();
    TgList usersList = data["users"].toList();
    TgList chatsList = data["chats"].toList();

    mergeGlobalPeers(globalUsers(), usersList);
    mergeGlobalPeers(globalChats(), chatsList);

    if (dialogsList.isEmpty()) {
        _offsets = TgObject();
        return;
    }

    QList<TgObject> dialogsRows;
    dialogsRows.reserve(dialogsList.size());

    QList<TgObject> folders;
    if (_folders)
        folders = _folders->folders();

    for (qint32 i = 0; i < dialogsList.size(); ++i) {
        TgObject lastDialog = dialogsList[i].toMap();

        if (lastDialog["pinned"].toBool()) {
            _lastPinnedIndex = qMax(_lastPinnedIndex, _dialogs.size() + i);
        }

        TgObject lastDialogPeer = lastDialog["peer"].toMap();
        TgInt lastMessageId = lastDialog["top_message"].toInt();

        TgObject lastMessage;
        TgObject lastPeer;

        for (qint32 j = messagesList.size() - 1; j >= 0; --j) {
            TgObject message = messagesList[j].toMap();
            if (TgClient::peersEqual(message["peer_id"].toMap(), lastDialogPeer)
                    && message["id"].toInt() == lastMessageId) {
                lastMessage = message;
                break;
            }
        }

        if (TgClient::isUser(lastDialogPeer)) for (qint32 j = 0; j < usersList.size(); ++j) {
            TgObject peer = usersList[j].toMap();
            if (TgClient::peersEqual(peer, lastDialogPeer)) {
                lastPeer = peer;
                break;
            }
        }
        if (TgClient::isChat(lastDialogPeer)) for (qint32 j = 0; j < chatsList.size(); ++j) {
            TgObject peer = chatsList[j].toMap();
            if (TgClient::peersEqual(peer, lastDialogPeer)) {
                lastPeer = peer;
                break;
            }
        }

        TgObject fromId = lastMessage["from_id"].toMap();
        TgObject messageSender;

        if (TgClient::isUser(fromId)) for (qint32 j = 0; j < usersList.size(); ++j) {
            TgObject peer = usersList[j].toMap();
            if (TgClient::peersEqual(peer, fromId)) {
                messageSender = peer;
                break;
            }
        }
        if (TgClient::isChat(fromId)) for (qint32 j = 0; j < chatsList.size(); ++j) {
            TgObject peer = chatsList[j].toMap();
            if (TgClient::peersEqual(peer, fromId)) {
                messageSender = peer;
                break;
            }
        }

        dialogsRows.append(createRow(lastDialog, lastPeer, lastMessage, messageSender, folders, usersList, chatsList));
    }

    beginInsertRows(QModelIndex(), _dialogs.size(), _dialogs.size() + dialogsRows.size() - 1);
    _dialogs.append(dialogsRows);
    endInsertRows();

    if (_avatarDownloader) {
        for (qint32 i = 0; i < usersList.size(); ++i) {
            _avatarDownloader->downloadAvatar(usersList[i].toMap());
        }
        for (qint32 i = 0; i < chatsList.size(); ++i) {
            _avatarDownloader->downloadAvatar(chatsList[i].toMap());
        }
    }

    if (canFetchMoreDownwards())
        fetchMoreDownwards();
}

void DialogsModel::handleDialogMessage(TgObject &row, TgObject message, TgObject messageSender, TgList users, TgList chats)
{
    //TODO 12-hour format
    row["messageTime"] = QDateTime::fromTime_t(qMax(message["date"].toInt(), message["edit_date"].toInt())).toString("hh:mm");

    QString messageSenderName;

    row["messageOut"] = message["out"].toBool();

    if (message["out"].toBool()) {
        messageSenderName = tr("You");
    } else if (TgClient::isUser(messageSender)) {
        messageSenderName = messageSender["first_name"].toString();
    } else {
        messageSenderName = messageSender["title"].toString();
    }

    if (!messageSenderName.isEmpty()) {
        if (ID(message["action"].toMap()) == 0) {
            messageSenderName += ": ";
        } else {
            messageSenderName += " ";
        }
    }

    row["messageSenderName"] = messageSenderName;
    row["messageSenderColor"] = AvatarDownloader::userColor(messageSender["id"]);

    QString messageText = prepareDialogItemMessage(message["message"].toString(), message["entities"].toList());
    QString afterMessageText;
    if (GETID(message["media"].toMap()) != 0) {
        if (!messageText.isEmpty()) {
            afterMessageText += ", ";
        }

        //TODO attachment type
        afterMessageText += tr("Attachment");
    }
    messageText += afterMessageText;
    row["messageText"] = messageText;

    handleMessageAction(row, message, messageSender, users, chats);
}

TgObject DialogsModel::createRow(TgObject dialog, TgObject peer, TgObject message, TgObject messageSender, QList<TgObject> folders, TgList users, TgList chats)
{
    TgObject row;

    row["peer"] = peer;
    row["pinned"] = dialog["pinned"].toBool();
    row["silent"] = dialog["notify_settings"].toMap()["silent"].toBool();
    row["topMessageId"] = dialog["top_message"].toInt();

    TgObject inputPeer = peer;
    inputPeer.unite(dialog);
    ID_PROPERTY(inputPeer) = ID_PROPERTY(peer);
    row["peerBytes"] = qSerialize(inputPeer);

    TgList dialogFolders;

    for (qint32 j = 0; j < folders.size(); ++j) {
        if (FoldersModel::matchesFilter(folders[j], inputPeer)) {
            dialogFolders << j;
        }
    }

    row["folders"] = dialogFolders;

    //TODO typing status
    if (TgClient::isUser(peer)) {
        row["title"] = QString(peer["first_name"].toString() + " " + peer["last_name"].toString());
        row["tooltip"] = tr("user"); //TODO last seen and online
    } else {
        row["title"] = peer["title"].toString();

        QString tooltip = TgClient::isChannel(peer) ? tr("channel") : tr("chat");
        if (!peer["participants_count"].isNull()) {
            QString count = peer["participants_count"].toString();
            tooltip = TgClient::isChannel(peer) ? tr("%1 subscribers").arg(count) : tr("%1 members").arg(count);
        }

        row["tooltip"] = tooltip;
    }

    row["thumbnailColor"] = AvatarDownloader::userColor(peer["id"].toLongLong());
    row["thumbnailText"] = AvatarDownloader::getAvatarText(row["title"].toString());
    row["avatar"] = "";
    row["photoId"] = peer["photo"].toMap()["photo_id"];

    handleDialogMessage(row, message, messageSender, users, chats);

    return row;
}

void DialogsModel::avatarDownloaded(TgLongVariant photoId, QString filePath)
{
    QMutexLocker lock(&_mutex);

    for (qint32 i = 0; i < _dialogs.size(); ++i) {
        TgObject dialog = _dialogs[i];

        if (dialog["photoId"] != photoId) {
            continue;
        }

        dialog["avatar"] = filePath;
        _dialogs[i] = dialog;

        emit dataChanged(index(i), index(i));
        break;
    }
}

void DialogsModel::refresh()
{
    resetState();
    fetchMoreDownwards();
}

bool DialogsModel::inFolder(qint32 index, qint32 folderIndex)
{
    QMutexLocker lock(&_mutex);

    if (index < 0 || index >= _dialogs.size())
        return false;

    if (!_folders || folderIndex < 0)
        return true;

    return _dialogs[index]["folders"].toList().contains(folderIndex);
}

void DialogsModel::gotMessageUpdate(TgObject update, TgLongVariant messageId)
{
    QMutexLocker lock(&_mutex);

    if (!_client)
        return;

    TgObject peerId;
    TgObject fromId;
    qint64 fromIdNumeric = 0;
    bool messageOut = update["out"].toBool();

    switch (ID(update)) {
    case TLType::UpdateShortSentMessage:
    {
        // Synthetic update from MessagesModel for our outgoing message.
        if (ID(update["peer_id"].toMap()) == 0)
            return;
        peerId = update["peer_id"].toMap();
        fromIdNumeric = _client->getUserId().toLongLong();
        messageOut = true;
        break;
    }
    case TLType::UpdateShortMessage:
    {
        ID_PROPERTY(peerId) = TLType::PeerUser;
        peerId["user_id"] = update["user_id"];
        fromIdNumeric = messageOut ? _client->getUserId().toLongLong() : update["user_id"].toLongLong();
        break;
    }
    case TLType::UpdateShortChatMessage:
    {
        ID_PROPERTY(peerId) = TLType::PeerChat;
        peerId["chat_id"] = update["chat_id"];
        fromIdNumeric = update["from_id"].toLongLong();
        break;
    }
    default:
        return;
    }

    qint32 rowIndex = -1;
    for (qint32 i = 0; i < _dialogs.size(); ++i) {
        if (TgClient::peersEqual(_dialogs[i]["peer"].toMap(), peerId)) {
            rowIndex = i;
            break;
        }
    }

    if (rowIndex == -1) {
        if (_offsets.isEmpty())
            refresh();
        return;
    }

    TgObject sender = findGlobalPeerById(fromIdNumeric);
    if (ID(sender) == 0 && ID(peerId) == TLType::PeerUser && !messageOut)
        sender = _dialogs[rowIndex]["peer"].toMap();
    fromId = makePeerFromSender(sender);

    update["peer_id"] = peerId;
    update["from_id"] = fromId;
    update["out"] = messageOut;

    _dialogs[rowIndex]["topMessageId"] = update["id"].toInt();
    handleDialogMessage(_dialogs[rowIndex], update, sender, globalUsers(), globalChats());
    emit dataChanged(index(rowIndex), index(rowIndex));

    prepareNotification(_dialogs[rowIndex]);

    if (_dialogs[rowIndex]["pinned"].toBool()) {
        return;
    }

    if (beginMoveRows(QModelIndex(), rowIndex, rowIndex, QModelIndex(), _lastPinnedIndex + 1)) {
        _dialogs.insert(_lastPinnedIndex + 1, _dialogs.takeAt(rowIndex));
        endMoveRows();
    }
}

void DialogsModel::gotUpdate(TgObject update, TgLongVariant messageId, TgList users, TgList chats, qint32 date, qint32 seq, qint32 seqStart)
{
    QMutexLocker lock(&_mutex);

    if (!_client)
        return;

    mergeGlobalPeers(globalUsers(), users);
    mergeGlobalPeers(globalChats(), chats);

    switch (ID(update)) {
    case TLType::UpdateNewMessage:
    case TLType::UpdateNewChannelMessage:
    {
        TgObject message = update["message"].toMap();

        qint32 rowIndex = -1;
        for (qint32 i = 0; i < _dialogs.size(); ++i) {
            if (TgClient::peersEqual(_dialogs[i]["peer"].toMap(), message["peer_id"].toMap())) {
                rowIndex = i;
                break;
            }
        }

        if (rowIndex == -1) {
            if (_offsets.isEmpty())
                refresh();
            return;
        }

        TgObject sender = findPeerForMessage(message, _dialogs[rowIndex]["peer"].toMap());
        bool messageOut = message["out"].toBool();
        if (!messageOut) {
            TgObject fromId = message["from_id"].toMap();
            if (TgClient::isUser(fromId) && TgClient::getPeerId(fromId) == _client->getUserId())
                messageOut = true;
        }
        if (!messageOut && ID(sender) != 0 && TgClient::getPeerId(sender) == _client->getUserId())
            messageOut = true;
        message["out"] = messageOut;

        _dialogs[rowIndex]["topMessageId"] = message["id"].toInt();
        handleDialogMessage(_dialogs[rowIndex], message, sender, globalUsers(), globalChats());
        emit dataChanged(index(rowIndex), index(rowIndex));

        prepareNotification(_dialogs[rowIndex]);

        if (_dialogs[rowIndex]["pinned"].toBool()) {
            return;
        }

        if (beginMoveRows(QModelIndex(), rowIndex, rowIndex, QModelIndex(), _lastPinnedIndex + 1)) {
            _dialogs.insert(_lastPinnedIndex + 1, _dialogs.takeAt(rowIndex));
            endMoveRows();
        }

        break;
    }
    case TLType::UpdateEditMessage:
    case TLType::UpdateEditChannelMessage:
    {
        TgObject message = update["message"].toMap();

        qint32 rowIndex = -1;
        for (qint32 i = 0; i < _dialogs.size(); ++i) {
            if (TgClient::peersEqual(_dialogs[i]["peer"].toMap(), message["peer_id"].toMap())) {
                rowIndex = i;
                break;
            }
        }

        if (rowIndex == -1)
            return;
        if (_dialogs[rowIndex]["topMessageId"].toInt() != message["id"].toInt())
            return;

        TgObject sender = findPeerForMessage(message, _dialogs[rowIndex]["peer"].toMap());
        message["out"] = message["out"].toBool();
        handleDialogMessage(_dialogs[rowIndex], message, sender, globalUsers(), globalChats());
        emit dataChanged(index(rowIndex), index(rowIndex));
        break;
    }
    case TLType::UpdateDeleteMessages:
    {
        TgList ids = update["messages"].toList();
        for (qint32 i = 0; i < _dialogs.size(); ++i) {
            const int topMessageId = _dialogs[i]["topMessageId"].toInt();
            for (qint32 j = 0; j < ids.size(); ++j) {
                if (ids[j].toInt() == topMessageId) {
                    refresh();
                    return;
                }
            }
        }
        break;
    }
    case TLType::UpdateDeleteChannelMessages:
    {
        TgList ids = update["messages"].toList();
        const qint64 channelId = update["channel_id"].toLongLong();
        for (qint32 i = 0; i < _dialogs.size(); ++i) {
            TgObject peer = _dialogs[i]["peer"].toMap();
            if (!TgClient::isChannel(peer) || TgClient::getPeerId(peer) != channelId)
                continue;
            const int topMessageId = _dialogs[i]["topMessageId"].toInt();
            for (qint32 j = 0; j < ids.size(); ++j) {
                if (ids[j].toInt() == topMessageId) {
                    refresh();
                    return;
                }
            }
        }
        break;
    }
    }
}

void DialogsModel::prepareNotification(TgObject row)
{
    if (row["messageOut"].toBool())
        return;

    emit sendNotification(TgClient::getPeerId(row["peer"].toMap()).toLongLong(),
                          row["title"].toString(),
                          row["messageSenderName"].toString(),
                          row["messageText"].toString(),
                          row["silent"].toBool());
}
