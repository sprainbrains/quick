#ifndef MESSAGEUTIL_H
#define MESSAGEUTIL_H

#include "tgstream.h"

TgList& globalUsers();
TgList& globalChats();
QString prepareDialogItemMessage(QString text, TgList entities);
QString messageToHtml(QString text, TgList entities);
QString formatMessageTime(qint32 timestamp);
void handleMessageAction(TgObject &row, TgObject message, TgObject sender, TgList users, TgList chats);

#endif // MESSAGEUTIL_H
